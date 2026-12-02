#ifndef VITA_HTTPS_SHIM_H
#define VITA_HTTPS_SHIM_H
#include <stddef.h>
#include <stdint.h>

typedef struct VitaHttpsClient VitaHttpsClient;
typedef VitaHttpsClient vita_https_client_t;

typedef struct {
    const char *user_agent;
    int connect_timeout_ms;
    int request_timeout_ms;
    int persistent_connection;
} VitaHttpsClientConfig;

typedef struct {
    void *opaque;
    int (*read)(void *opaque, void *buffer, size_t size);
    int64_t (*seek)(void *opaque, int64_t offset, int whence);
    void (*close)(void *opaque);
    int64_t size;
} VitaHttpsStream;

typedef struct {
    const char *method;
    const char *url;
    size_t (*write)(const void *data, size_t size, void *opaque);
    void *write_opaque;
    volatile int *cancel_flag;
} VitaHttpsRequest;

typedef struct {
    long status_code;
} VitaHttpsResponse;

static inline vita_https_client_t *vita_https_client_create(const VitaHttpsClientConfig *cfg) {
    (void)cfg;
    return (vita_https_client_t *)(uintptr_t)1;
}
static inline void vita_https_client_destroy(vita_https_client_t *c) { (void)c; }
static inline int vita_https_open_range_stream(vita_https_client_t *c, const char *url,
                                               volatile int *cancel_flag,
                                               VitaHttpsStream *out) {
    (void)c; (void)url; (void)cancel_flag; (void)out;
    return -1;
}
int vita_https_perform(vita_https_client_t *c, const VitaHttpsRequest *req,
                       VitaHttpsResponse *res);
#endif
