#include <vita_https.h>
#include "net/http.h"
#include <stdlib.h>

int vita_https_perform(vita_https_client_t *c, const VitaHttpsRequest *req, VitaHttpsResponse *res) {
    (void)c;
    if (!req || !req->url) return -1;
    http_buf_t buf = {0};
    long status = 0;
    int ret = http_get(req->url, NULL, req->cancel_flag, &buf, &status);
    if (res) res->status_code = status;
    if (ret == 0 && buf.data && buf.len > 0 && req->write) {
        req->write(buf.data, buf.len, req->write_opaque);
    }
    http_buf_free(&buf);
    return ret;
}
