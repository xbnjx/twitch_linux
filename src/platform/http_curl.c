#include "net/http.h"
#include "log.h"
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>

typedef void CURL;
typedef struct curl_slist curl_slist;
typedef int CURLcode;

#define CURLE_OK 0
#define CURLOPT_URL            10002
#define CURLOPT_HTTPHEADER     10023
#define CURLOPT_POSTFIELDS     10015
#define CURLOPT_POSTFIELDSIZE  60
#define CURLOPT_CUSTOMREQUEST  10036
#define CURLOPT_WRITEFUNCTION  20011
#define CURLOPT_WRITEDATA      10001
#define CURLOPT_FOLLOWLOCATION 52
#define CURLOPT_TIMEOUT        13
#define CURLOPT_CONNECTTIMEOUT 78
#define CURLOPT_USERAGENT      10018
#define CURLOPT_NOPROGRESS     43
#define CURLOPT_XFERINFOFUNCTION 20219
#define CURLOPT_XFERINFODATA   10057
#define CURLOPT_CAINFO         10065
#define CURLINFO_RESPONSE_CODE 0x200002

static void *s_curl_lib = NULL;
static CURLcode (*pcurl_global_init)(long flags);
static void (*pcurl_global_cleanup)(void);
static CURL *(*pcurl_easy_init)(void);
static void (*pcurl_easy_cleanup)(CURL *curl);
static CURLcode (*pcurl_easy_setopt)(CURL *curl, int option, ...);
static CURLcode (*pcurl_easy_perform)(CURL *curl);
static CURLcode (*pcurl_easy_getinfo)(CURL *curl, int info, ...);
static curl_slist *(*pcurl_slist_append)(curl_slist *list, const char *string);
static void (*pcurl_slist_free_all)(curl_slist *list);
static char *(*pcurl_easy_escape)(CURL *handle, const char *string, int length);
static void (*pcurl_free)(void *ptr);

void http_buf_free(http_buf_t *buf) {
    if (!buf) return;
    free(buf->data);
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

int http_init(void) {
    if (s_curl_lib) return 0;
    s_curl_lib = dlopen("libcurl.so.4", RTLD_LAZY);
    if (!s_curl_lib) s_curl_lib = dlopen("libcurl-gnutls.so.4", RTLD_LAZY);
    if (!s_curl_lib) {
        vt_log("http_init: failed to load libcurl.so.4");
        return -1;
    }

    #define LOAD_SYM(name) p##name = dlsym(s_curl_lib, #name); if (!p##name) return -1
    LOAD_SYM(curl_global_init);
    LOAD_SYM(curl_global_cleanup);
    LOAD_SYM(curl_easy_init);
    LOAD_SYM(curl_easy_cleanup);
    LOAD_SYM(curl_easy_setopt);
    LOAD_SYM(curl_easy_perform);
    LOAD_SYM(curl_easy_getinfo);
    LOAD_SYM(curl_slist_append);
    LOAD_SYM(curl_slist_free_all);
    LOAD_SYM(curl_easy_escape);
    LOAD_SYM(curl_free);
    #undef LOAD_SYM

    pcurl_global_init(3 /* CURL_GLOBAL_ALL */);
    return 0;
}

void http_shutdown(void) {
    if (pcurl_global_cleanup) pcurl_global_cleanup();
    if (s_curl_lib) {
        dlclose(s_curl_lib);
        s_curl_lib = NULL;
    }
}

int http_connected(void) {
    return s_curl_lib != NULL;
}

static size_t write_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    http_buf_t *buf = (http_buf_t *)userdata;
    size_t bytes = size * nmemb;
    if (buf->len + bytes + 1 > buf->cap) {
        size_t new_cap = (buf->cap == 0) ? 4096 : buf->cap * 2;
        while (new_cap < buf->len + bytes + 1) new_cap *= 2;
        char *nb = (char *)realloc(buf->data, new_cap);
        if (!nb) return 0;
        buf->data = nb;
        buf->cap = new_cap;
    }
    memcpy(buf->data + buf->len, ptr, bytes);
    buf->len += bytes;
    buf->data[buf->len] = '\0';
    return bytes;
}

static int xfer_cb(void *clientp, long long dltotal, long long dlnow, long long ultotal, long long ulnow) {
    (void)dltotal; (void)dlnow; (void)ultotal; (void)ulnow;
    volatile int *cancel_flag = (volatile int *)clientp;
    return (cancel_flag && *cancel_flag) ? 1 : 0;
}

static const char *find_ca_bundle(void) {
    static char cached[512] = {0};
    static int checked = 0;
    if (checked) return cached[0] ? cached : NULL;
    checked = 1;

    const char *env_vars[] = { "CURL_CA_BUNDLE", "SSL_CERT_FILE", NULL };
    for (int i = 0; env_vars[i]; i++) {
        const char *v = getenv(env_vars[i]);
        if (v && v[0] && access(v, R_OK) == 0) {
            snprintf(cached, sizeof(cached), "%s", v);
            return cached;
        }
    }
    const char *paths[] = {
        "/etc/ssl/certs/ca-certificates.crt",
        "/etc/pki/tls/certs/ca-bundle.crt",
        "/etc/ssl/ca-bundle.pem",
        "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",
        "/etc/ssl/cert.pem",
        NULL
    };
    for (int i = 0; paths[i]; i++) {
        if (access(paths[i], R_OK) == 0) {
            snprintf(cached, sizeof(cached), "%s", paths[i]);
            return cached;
        }
    }
    const char *bundled = getenv("TWITCH_CA_BUNDLE");
    if (bundled && bundled[0] && access(bundled, R_OK) == 0) {
        snprintf(cached, sizeof(cached), "%s", bundled);
        return cached;
    }
    const char *fallbacks[] = {
        "/usr/share/twitch-linux/ca-certificates.crt",
        "deps/common/ca-certificates.crt",
        NULL
    };
    for (int i = 0; i < 2; i++) {
        if (access(fallbacks[i], R_OK) == 0) {
            snprintf(cached, sizeof(cached), "%s", fallbacks[i]);
            return cached;
        }
    }
    return NULL;
}

static int perform_req(const char *method, const char *url, const char *content_type,
                       const void *body, size_t body_len,
                       const char *const *extra_headers,
                       volatile int *cancel_flag, http_buf_t *out, long *status) {
    if (!s_curl_lib || !url || !out) return -1;
    memset(out, 0, sizeof(*out));
    if (status) *status = 0;

    CURL *curl = pcurl_easy_init();
    if (!curl) return -1;

    curl_slist *headers = NULL;
    if (content_type && content_type[0]) {
        char ct[256];
        snprintf(ct, sizeof(ct), "Content-Type: %s", content_type);
        headers = pcurl_slist_append(headers, ct);
    }
    if (extra_headers) {
        for (int i = 0; extra_headers[i]; i++) {
            headers = pcurl_slist_append(headers, extra_headers[i]);
        }
    }

    pcurl_easy_setopt(curl, CURLOPT_URL, url);
    if (headers) pcurl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    pcurl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    pcurl_easy_setopt(curl, CURLOPT_WRITEDATA, out);
    pcurl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    pcurl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    pcurl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
    pcurl_easy_setopt(curl, CURLOPT_USERAGENT, "TwitchLinux/1.0");
    const char *ca = find_ca_bundle();
    if (ca) pcurl_easy_setopt(curl, CURLOPT_CAINFO, ca);

    if (cancel_flag) {
        pcurl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        pcurl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, xfer_cb);
        pcurl_easy_setopt(curl, CURLOPT_XFERINFODATA, (void *)cancel_flag);
    }

    if (strcmp(method, "POST") == 0) {
        pcurl_easy_setopt(curl, CURLOPT_POSTFIELDS, body ? body : "");
        pcurl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body_len);
    } else if (strcmp(method, "DELETE") == 0) {
        pcurl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");
    }

    CURLcode res = pcurl_easy_perform(curl);
    long code = 0;
    pcurl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    if (status) *status = code;

    if (headers) pcurl_slist_free_all(headers);
    pcurl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        http_buf_free(out);
        return -1;
    }
    return 0;
}

int http_post(const char *url, const char *content_type, const void *body,
              size_t body_len, const char *const *extra_headers,
              volatile int *cancel_flag, http_buf_t *out, long *status) {
    return perform_req("POST", url, content_type, body, body_len, extra_headers, cancel_flag, out, status);
}

int http_get(const char *url, const char *const *extra_headers,
             volatile int *cancel_flag, http_buf_t *out, long *status) {
    return perform_req("GET", url, NULL, NULL, 0, extra_headers, cancel_flag, out, status);
}

int http_delete(const char *url, const char *const *extra_headers,
                volatile int *cancel_flag, http_buf_t *out, long *status) {
    return perform_req("DELETE", url, NULL, NULL, 0, extra_headers, cancel_flag, out, status);
}

char *http_escape(const char *text) {
    if (!s_curl_lib || !text) return NULL;
    CURL *curl = pcurl_easy_init();
    if (!curl) return NULL;
    char *esc = pcurl_easy_escape(curl, text, 0);
    char *copy = esc ? strdup(esc) : NULL;
    if (esc) pcurl_free(esc);
    pcurl_easy_cleanup(curl);
    return copy;
}
