/* HTTP requests over libcurl: "fetch ... into page" and "send ... to ...". */
#define PL_WITH_CURL
#include "libs.h"
#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <time.h>

#include "plain_rt.h"

static size_t on_data(char *p, size_t size, size_t n, void *ud) {
    buf_put(ud, p, size * n);
    return size * n;
}

static int have_curl;

static void net_start(void) {
    have_curl = pl_load_curl();
    if (have_curl) curl_global_init(CURL_GLOBAL_DEFAULT);
}

static int header_destination(const char *url) {
    if (!strncmp(url, "https://", 8)) return 1;
    if (strncmp(url, "http://", 7)) return 0;
    const char *p = url + 7;
    if (!strncmp(p, "localhost", 9) || !strncmp(p, "127.0.0.1", 9)) p += 9;
    else return 0;
    if (*p == ':') {
        p++;
        size_t digits = strspn(p, "0123456789");
        if (!digits) return 0;
        p += digits;
    }
    return !*p || strchr("/?#", *p) != NULL;
}

static char *request(const char *url, const char *body, const char *type, long timeout, int attempts,
                     const char *name, const char *value) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, net_start);
    if (!have_curl) pl_fail_kind("network", PL_NO_CURL);
    url = nz(url);
    if (name) {
        if (!header_destination(url))
            pl_fail_kind("network", "A request with a custom header needs HTTPS or a loopback HTTP address.");
        for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
            if (*p < 32 || *p > 126) pl_fail_kind("network", "A request header value must use printable ASCII.");
        }
    }
    Buf resp = {0}, header = {0};
    CURL *c = curl_easy_init();
    if (!c) {
        if (name) pl_fail_kind("network", "I couldn't finish the request with a custom header.");
        pl_fail_kind("network", "I couldn't reach %s.", url);
    }
    struct curl_slist *h = NULL;
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, name ? 0L : 1L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &resp);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, timeout);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    if (body) {
        buf_puts(&header, "Content-Type: ");
        buf_puts(&header, type);
        h = curl_slist_append(NULL, header.p);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)strlen(body));
    }
    if (name) {
        header.n = 0;
        if (header.p) header.p[0] = 0;
        buf_puts(&header, name);
        buf_puts(&header, *value ? ": " : ";");
        buf_puts(&header, value);
        struct curl_slist *extended = curl_slist_append(h, header.p);
        if (!extended) {
            curl_slist_free_all(h);
            curl_easy_cleanup(c);
            pl_fail_kind("network", "I couldn't finish the request with a custom header.");
        }
        h = extended;
    }
    if (h) curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
    CURLcode rc;
    long status = 0;
    for (int attempt = 0; ; attempt++) {
        resp.n = 0;
        if (resp.p) resp.p[0] = 0;
        rc = curl_easy_perform(c);
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
        /* libcurl transient errors: proxy/host lookup, connect, interrupted transfer,
           timeout, empty response, send/receive failure, and an HTTP/2 stream reset. */
        int retry = rc == 0 ? status == 429 || (status >= 500 && status <= 599) :
                    rc == 5 || rc == 6 || rc == 7 || rc == 18 || rc == 28 ||
                    rc == 52 || rc == 55 || rc == 56 || rc == 92;
        if (!retry || attempt + 1 >= attempts) break;
        unsigned jitter;
        pl_random_bytes(&jitter, sizeof jitter);
        unsigned ms = (50 + jitter % 51) * (1u << attempt);
        struct timespec pause = {.tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * 1000000};
        while (nanosleep(&pause, &pause) < 0 && errno == EINTR) {}
    }
    curl_slist_free_all(h);
    curl_easy_cleanup(c);
    if (name) {
        if (rc != CURLE_OK) pl_fail_kind("network", "I couldn't finish the request with a custom header.");
        if (status >= 300) pl_fail_kind("network", "The request with a custom header failed with status %ld.", status);
    }
    if (rc != CURLE_OK) pl_fail_kind("network", "I couldn't reach %s.", url);
    if (status >= 400) pl_fail_kind("network", "The request to %s failed with status %ld.", url, status);
    return buf_take(&resp);
}

char *pl_fetch_with(const char *url, int64_t timeout, int64_t attempts) {
    return request(url, NULL, NULL, (long)timeout, (int)attempts, NULL, NULL);
}

char *pl_fetch_header(const char *url, int64_t timeout, int64_t attempts, const char *name, const char *value) {
    return request(url, NULL, NULL, (long)timeout, (int)attempts, name, value);
}

char *pl_fetch(const char *url) { return pl_fetch_with(url, 60, 1); }

/* json: 1 always JSON, 2 JSON if the text looks like it */
char *pl_post_header(const char *body, const char *url, int32_t json, int64_t timeout, int64_t attempts,
                     const char *name, const char *value) {
    body = nz(body);
    const char *p = body;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    int is_json = json == 1 || (json == 2 && (*p == '{' || *p == '['));
    return request(url, body, is_json ? "application/json" : "text/plain; charset=utf-8", (long)timeout, (int)attempts,
                   name, value);
}

char *pl_post_with(const char *body, const char *url, int32_t json, int64_t timeout, int64_t attempts) {
    return pl_post_header(body, url, json, timeout, attempts, NULL, NULL);
}

char *pl_post(const char *body, const char *url, int32_t json) { return pl_post_with(body, url, json, 60, 1); }
