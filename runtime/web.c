/* A small web server for sites written in Plain: "when someone opens "/notes"".
 * Requests are received and answered in their own threads, so a slow visitor holds up no one; the rules
 * run one after another on requests that have fully arrived, so they never see each other's half-done
 * changes. Every visitor gets a cookie, and "their ..." is memory per visitor. */
#define GC_THREADS
#include <arpa/inet.h>
#include <gc.h>
#include <pthread.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <sys/socket.h>
#include <signal.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "json.h"

#ifndef MSG_NOSIGNAL /* macOS: a visitor who leaves mid-answer must not stop the site, so SIGPIPE is ignored instead */
#define MSG_NOSIGNAL 0
#define PL_IGNORE_SIGPIPE
#endif

void pl_users_setup(int n, const char **names, const char **descs);
void pl_use_user(long long id);
void pl_memory_save(void);
extern void (*pl_reply_hook)(const char *text);
char *pl_error_text(void);

static int server = -1, client = -1, left, handled;

/* requests that have fully arrived, oldest first; answers still being sent */
typedef struct Arrived {
    int fd;
    Buf req;
    struct Arrived *next;
} Arrived;
static Arrived *first_arrived, *last_arrived;
static int sending;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t arrived_cv = PTHREAD_COND_INITIALIZER, sent_cv = PTHREAD_COND_INITIALIZER;
static Buf req;                  /* the request the rules are working on */
static char *method, *path;
static char **keys, **vals;      /* form fields, from the query, the body and the path */
static int nfields;
static Buf page;
static int replies, status;
static char *location, *cookie;

char *pl_html(const char *s);
static const char *app = "site", *forced_type;
static char *files_dir;                 /* serve the files in the folder "public" */
static char *file_body;                 /* a file being sent: it may hold any bytes */
static size_t file_len;
static char *url_decode(const char *s, size_t n, int plus);

void pl_serve_files(const char *dir) { files_dir = pl_strdup(nz(dir)); }

/* the same table and rules as values.py: served_file */
static const char *file_type(const char *name) {
    static const char *types[][2] = {
        {"html", "text/html; charset=utf-8"}, {"htm", "text/html; charset=utf-8"}, {"css", "text/css; charset=utf-8"},
        {"js", "text/javascript; charset=utf-8"}, {"mjs", "text/javascript; charset=utf-8"}, {"json", "application/json"},
        {"txt", "text/plain; charset=utf-8"}, {"svg", "image/svg+xml"}, {"png", "image/png"}, {"jpg", "image/jpeg"},
        {"jpeg", "image/jpeg"}, {"gif", "image/gif"}, {"webp", "image/webp"}, {"avif", "image/avif"},
        {"ico", "image/x-icon"}, {"woff", "font/woff"}, {"woff2", "font/woff2"}, {"ttf", "font/ttf"},
        {"otf", "font/otf"}, {"pdf", "application/pdf"}, {"mp3", "audio/mpeg"}, {"mp4", "video/mp4"},
        {"webm", "video/webm"}, {"wasm", "application/wasm"}, {"webmanifest", "application/manifest+json"},
        {"xml", "application/xml"}};
    const char *base = strrchr(name, '/');
    const char *dot = strrchr(base ? base : name, '.');
    if (!dot) return "application/octet-stream";
    char ext[16];
    size_t n = strlen(dot + 1);
    if (n >= sizeof ext) return "application/octet-stream";
    for (size_t i = 0; i <= n; i++) ext[i] = (char)(dot[1 + i] >= 'A' && dot[1 + i] <= 'Z' ? dot[1 + i] + 32 : dot[1 + i]);
    for (size_t i = 0; i < sizeof types / sizeof types[0]; i++)
        if (!strcmp(ext, types[i][0])) return types[i][1];
    return "application/octet-stream";
}

/* the file for this request from the served folder; 1 if there is one */
static int serve_file(void) {
    if (!files_dir || strcmp(method, "GET") || path[0] != '/') return 0;
    char *rel = url_decode(path + 1, strlen(path + 1), 0);
    if (strchr(rel, '\\') || strstr(rel, "//") || rel[0] == '.' || strstr(rel, "/.")) return 0;
    Buf full = {0};
    buf_puts(&full, files_dir);
    buf_putc(&full, '/');
    buf_puts(&full, rel);
    char *name = buf_take(&full);
    struct stat st;
    if (!*rel || rel[strlen(rel) - 1] == '/' || (stat(name, &st) == 0 && S_ISDIR(st.st_mode))) {
        Buf b = {0};
        buf_puts(&b, name);
        buf_puts(&b, "/index.html");
        name = buf_take(&b);
    }
    char real_dir[PATH_MAX], real_file[PATH_MAX];
    if (!realpath(files_dir, real_dir) || !realpath(name, real_file)) return 0;
    size_t d = strlen(real_dir);
    if (strncmp(real_file, real_dir, d) || real_file[d] != '/') return 0;   /* a link that leads out of the folder */
    if (stat(real_file, &st) || !S_ISREG(st.st_mode) || st.st_size > 64LL * 1024 * 1024) return 0;
    FILE *f = fopen(real_file, "rb");
    if (!f) return 0;
    char *data = GC_MALLOC_ATOMIC((size_t)st.st_size + 1);
    size_t got = fread(data, 1, (size_t)st.st_size, f);
    fclose(f);
    file_body = data, file_len = got;
    forced_type = file_type(name);
    return 1;
}

static int named;      /* the app is called "...": that name, not the file's */
void pl_web_name(const char *name) { if (!named) app = pl_strdup(name); }
void pl_app_name(const char *name) { app = pl_strdup(name); named = 1; }

/* what makes the site installable on a phone's home screen (values.py: app_manifest, app_icon) */
static void app_files(void) {
    if (serve_file()) return;
    if (!strcmp(path, "/manifest.webmanifest")) {
        buf_puts(&page, "{\"name\": ");
        json_text(&page, app);
        buf_puts(&page, ", \"short_name\": ");
        json_text(&page, app);
        buf_puts(&page, ", \"start_url\": \"/\", \"display\": \"standalone\", \"background_color\": \"#ffffff\", "
                        "\"theme_color\": \"#2a5bd7\", \"icons\": [{\"src\": \"/icon.svg\", \"sizes\": \"any\", "
                        "\"type\": \"image/svg+xml\"}]}");
        forced_type = "application/manifest+json";
    } else if (!strcmp(path, "/icon.svg")) {
        char first[8] = "P";
        size_t n = 1;
        if (*app) {
            n = 1;
            while (((unsigned char)app[n] & 0xC0) == 0x80) n++;   /* one whole letter */
            memcpy(first, app, n);
            first[n] = 0;
            if (n == 1 && first[0] >= 'a' && first[0] <= 'z') first[0] = (char)(first[0] - 32);
        }
        buf_puts(&page, "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\"><rect width=\"100\" "
                        "height=\"100\" rx=\"22\" fill=\"#2a5bd7\"/><text x=\"50\" y=\"68\" font-size=\"56\" "
                        "text-anchor=\"middle\" fill=\"#fff\" font-family=\"sans-serif\">");
        buf_puts(&page, pl_html(first));
        buf_puts(&page, "</text></svg>");
        forced_type = "image/svg+xml";
    } else {
        status = 404;
        buf_puts(&page, "Not found");
    }
}

static void add_field(const char *k, const char *v) {
    char **k2 = GC_MALLOC((nfields + 1) * sizeof *k2), **v2 = GC_MALLOC((nfields + 1) * sizeof *v2);
    if (nfields) {
        memcpy(k2, keys, nfields * sizeof *k2);
        memcpy(v2, vals, nfields * sizeof *v2);
    }
    keys = k2, vals = v2;
    for (int i = 0; i < nfields; i++)
        if (!strcmp(keys[i], k)) {
            vals[i] = pl_strdup(v);    /* a later one wins, like the interpreter's dict */
            return;
        }
    keys[nfields] = pl_strdup(k);
    vals[nfields++] = pl_strdup(v);
}

static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static char *url_decode(const char *s, size_t n, int plus) {
    Buf b = {0};
    buf_puts(&b, "");
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '%' && i + 2 < n && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
            buf_putc(&b, (char)(hex(s[i + 1]) * 16 + hex(s[i + 2])));
            i += 2;
        } else buf_putc(&b, plus && s[i] == '+' ? ' ' : s[i]);
    }
    return buf_take(&b);
}

static void add_form(const char *s) {
    while (s && *s) {
        const char *end = strchr(s, '&');
        size_t n = end ? (size_t)(end - s) : strlen(s);
        const char *eq = memchr(s, '=', n);
        if (n) {
            if (eq) add_field(url_decode(s, eq - s, 1), url_decode(eq + 1, n - (eq - s) - 1, 1));
            else add_field(url_decode(s, n, 1), "");
        }
        s = end ? end + 1 : NULL;
    }
}

static void *accept_loop(void *unused);

static void on_reply(const char *text) {
    if (replies++) buf_putc(&page, '\n');
    buf_puts(&page, text);
}

void pl_web_start(int n, const char **names, const char **descs) {
    pl_users_setup(n, names, descs);
    pl_reply_hook = on_reply;
    const char *p = getenv("PORT"), *e = getenv("PLAIN_WEB_EXIT_AFTER");
    left = e ? atoi(e) : 0;
    server = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons(p && *p ? atoi(p) : 8080);
    a.sin_addr.s_addr = htonl(left ? INADDR_LOOPBACK : INADDR_ANY);
    if (bind(server, (struct sockaddr *)&a, sizeof a) || listen(server, 64)) {
        fprintf(stderr, "I can't open port %d for the site. Is something else using it?\n", ntohs(a.sin_port));
        exit(1);
    }
    socklen_t len = sizeof a;
    getsockname(server, (struct sockaddr *)&a, &len);
#ifdef PL_IGNORE_SIGPIPE
    signal(SIGPIPE, SIG_IGN);
#endif
    fprintf(stderr, "The site is running at http://localhost:%d\n", ntohs(a.sin_port));
    pthread_t t;
    pthread_create(&t, NULL, accept_loop, NULL);
    pthread_detach(t);
}

static void send_all(int fd, const char *s, size_t n) {
    while (n) {
        ssize_t w = send(fd, s, n, MSG_NOSIGNAL);
        if (w <= 0) return;
        s += w, n -= (size_t)w;
    }
}

/* a whole request: the head, and as much body as Content-Length says (a visitor gets 15 seconds) */
static void *read_request(void *arg) {
    Arrived *a = arg;
    struct timeval limit = {15, 0};
    setsockopt(a->fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    setsockopt(a->fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
    char chunk[8192];
    char *end = NULL;
    while (!end) {
        ssize_t got = recv(a->fd, chunk, sizeof chunk, 0);
        if (got <= 0) break;
        buf_put(&a->req, chunk, (size_t)got);
        end = strstr(a->req.p, "\r\n\r\n");
    }
    if (!end) {
        close(a->fd);
        return NULL;
    }
    size_t head = (size_t)(end - a->req.p) + 4, want = 0;
    for (char *p = a->req.p; p < end; p = strstr(p, "\r\n") + 2) {
        if (!strncasecmp(p, "Content-Length:", 15)) want = strtoul(p + 15, NULL, 10);
        if (!strstr(p, "\r\n")) break;
    }
    while (a->req.n < head + want) {
        ssize_t got = recv(a->fd, chunk, sizeof chunk, 0);
        if (got <= 0) break;
        buf_put(&a->req, chunk, (size_t)got);
    }
    pthread_mutex_lock(&mu);
    if (last_arrived) last_arrived->next = a;
    else first_arrived = a;
    last_arrived = a;
    pthread_cond_signal(&arrived_cv);
    pthread_mutex_unlock(&mu);
    return NULL;
}

static void *accept_loop(void *unused) {
    (void)unused;
    for (;;) {
        int fd = accept(server, NULL, NULL);
        if (fd < 0) continue;
        Arrived *a = GC_MALLOC_UNCOLLECTABLE(sizeof *a);
        a->fd = fd;
        pthread_t t;
        if (pthread_create(&t, NULL, read_request, a) == 0) pthread_detach(t);
        else close(fd);
    }
    return NULL;
}

typedef struct {
    int fd;
    Buf head;
    char *body;
    size_t n;
} Answer;

static void *send_answer(void *arg) {
    Answer *w = arg;
    send_all(w->fd, w->head.p, w->head.n);
    send_all(w->fd, w->body, w->n);
    close(w->fd);
    GC_FREE(w);
    pthread_mutex_lock(&mu);
    sending--;
    pthread_cond_broadcast(&sent_cv);
    pthread_mutex_unlock(&mu);
    return NULL;
}

static const char *content_type(const char *body) {
    while (*body == ' ' || *body == '\t' || *body == '\r' || *body == '\n') body++;
    if (*body == '<') return "text/html; charset=utf-8";
    if (*body == '{' || *body == '[') return "application/json";
    return "text/plain; charset=utf-8";
}

static void respond(void) {
    if (client < 0) return;
    const char *body = page.p ? page.p : "";
    const char *reason = status == 200 ? "OK" : status == 303 ? "See Other" : status == 404 ? "Not Found" : "Internal Server Error";
    Answer *w = GC_MALLOC_UNCOLLECTABLE(sizeof *w);
    w->fd = client;
    Buf h = {0};
    char line[160];
    snprintf(line, sizeof line, "HTTP/1.1 %d %s\r\n", status, reason);
    buf_puts(&h, line);
    if (cookie) {
        buf_puts(&h, "Set-Cookie: plain_id=");
        buf_puts(&h, cookie);
        buf_puts(&h, "; Path=/; HttpOnly; SameSite=Lax\r\n");
    }
    if (status == 303) {
        buf_puts(&h, "Location: ");
        buf_puts(&h, location);
        buf_puts(&h, "\r\n");
    } else {
        buf_puts(&h, "Content-Type: ");
        buf_puts(&h, forced_type ? forced_type : status == 200 ? content_type(body) : "text/plain; charset=utf-8");
        buf_puts(&h, "\r\n");
    }
    size_t n = status == 303 ? 0 : file_body ? file_len : strlen(body);
    snprintf(line, sizeof line, "Content-Length: %zu\r\nConnection: close\r\n\r\n", n);
    buf_puts(&h, line);
    w->head = h;
    w->body = status == 303 ? pl_strdup("") : file_body ? file_body : pl_strdup(body);
    w->n = n;
    pthread_mutex_lock(&mu);
    sending++;
    pthread_mutex_unlock(&mu);
    pthread_t t;
    if (pthread_create(&t, NULL, send_answer, w) == 0) pthread_detach(t);
    else send_answer(w);
    client = -1;
    pl_memory_save();
}

/* Finish the last request (404 if no rule answered it), then wait for the next one. */
int pl_web_next(void) {
    if (client >= 0) {
        if (!handled) {
            page.n = 0;
            if (page.p) page.p[0] = 0;
            app_files();
        }
        respond();
        if (left && --left == 0) {
            pthread_mutex_lock(&mu);        /* let the last answers reach their visitors */
            while (sending) pthread_cond_wait(&sent_cv, &mu);
            pthread_mutex_unlock(&mu);
            return 0;
        }
    }
    for (;;) {
        pthread_mutex_lock(&mu);
        while (!first_arrived) pthread_cond_wait(&arrived_cv, &mu);
        Arrived *a = first_arrived;
        first_arrived = a->next;
        if (!first_arrived) last_arrived = NULL;
        pthread_mutex_unlock(&mu);
        client = a->fd;
        req = a->req;
        GC_FREE(a);
        char *end = strstr(req.p, "\r\n\r\n");
        size_t head = (size_t)(end - req.p) + 4, want = 0;
        for (char *p = req.p; p < end; p = strstr(p, "\r\n") + 2) {
            if (!strncasecmp(p, "Content-Length:", 15)) want = strtoul(p + 15, NULL, 10);
            if (!strstr(p, "\r\n")) break;
        }
        /* request line */
        char *sp = strchr(req.p, ' '), *sp2 = sp ? strchr(sp + 1, ' ') : NULL;
        if (!sp || !sp2) {
            close(client);
            client = -1;
            continue;
        }
        method = pl_alloc_text((size_t)(sp - req.p) + 1);
        memcpy(method, req.p, (size_t)(sp - req.p));
        method[sp - req.p] = 0;
        char *target = pl_alloc_text((size_t)(sp2 - sp));
        memcpy(target, sp + 1, (size_t)(sp2 - sp - 1));
        target[sp2 - sp - 1] = 0;
        char *q = strchr(target, '?');
        if (q) *q = 0;
        path = target;
        nfields = 0;
        keys = vals = NULL;
        if (q) add_form(q + 1);
        char *body = pl_alloc_text(want + 1);
        memcpy(body, req.p + head, req.n - head < want ? req.n - head : want);
        body[req.n - head < want ? req.n - head : want] = 0;
        add_form(body);
        /* the visitor */
        long long id = 0;
        cookie = NULL;
        for (char *p = req.p; p && p < end; p = strstr(p, "\r\n") ? strstr(p, "\r\n") + 2 : NULL) {
            if (strncasecmp(p, "Cookie:", 7)) continue;
            char *c = strstr(p, "plain_id=");
            if (c && c < end) id = strtoll(c + 9, NULL, 10);
        }
        if (id <= 0) {
            pl_random_bytes(&id, sizeof id);              /* from the system's secure source: not guessable */
            id &= 0x3FFFFFFFFFFFFFFFLL;
            if (!id) id = 1;
            char tmp[32];
            snprintf(tmp, sizeof tmp, "%lld", id);
            cookie = pl_strdup(tmp);
        }
        pl_use_user(id);
        page.n = 0;
        if (page.p) page.p[0] = 0;
        replies = 0, status = 200, handled = 0, location = NULL, forced_type = NULL;
        file_body = NULL, file_len = 0;
        return 1;
    }
}

/* when someone opens "/notes/{id}" */
int32_t pl_web_is(const char *m, const char *pattern) {
    if (strcmp(m, method)) return 0;
    const char *p = pattern, *x = path;
    while (*p == '/') p++;
    while (*x == '/') x++;
    char **nk = NULL, **nv = NULL;
    int n = 0;
    for (;;) {
        const char *pe = strchr(p, '/'), *xe = strchr(x, '/');
        size_t pn = pe ? (size_t)(pe - p) : strlen(p), xn = xe ? (size_t)(xe - x) : strlen(x);
        if (pn > 2 && p[0] == '{' && p[pn - 1] == '}') {
            if (!xn) return 0;
            char **k2 = GC_MALLOC((n + 1) * sizeof *k2), **v2 = GC_MALLOC((n + 1) * sizeof *v2);
            if (n) memcpy(k2, nk, n * sizeof *k2), memcpy(v2, nv, n * sizeof *v2);
            nk = k2, nv = v2;
            char *k = pl_alloc_text(pn - 1);
            memcpy(k, p + 1, pn - 2);
            k[pn - 2] = 0;
            nk[n] = k;
            nv[n++] = url_decode(x, xn, 0);
        } else if (pn != xn || strncmp(p, x, pn)) return 0;
        if (!pe && !xe) break;
        if (!pe || !xe) {
            /* a trailing slash on one side only */
            const char *rest = pe ? pe + 1 : xe + 1;
            if (*rest) return 0;
            break;
        }
        p = pe + 1, x = xe + 1;
    }
    for (int i = 0; i < n; i++) add_field(nk[i], nv[i]);
    handled = 1;
    return 1;
}

char *pl_form_value(const char *name) {
    for (int i = 0; i < nfields; i++)
        if (!strcmp(keys[i], nz(name))) return vals[i];
    return pl_strdup("");
}

char *pl_request_path(void) { return pl_strdup(path); }

void pl_redirect(const char *where) { location = pl_strdup(where); status = 303; }

/* a rule failed: tell the visitor, keep serving */
void pl_web_error(void) {
    handled = 1;
    status = 500;
    fprintf(stderr, "%s, line %d:\n%s\n", pl_file, pl_line, pl_error_text());
    page.n = 0;
    buf_puts(&page, "Something went wrong: ");
    buf_puts(&page, pl_error_text());
}

/* ── apps: how the parts of a screen are drawn (values.py: app_piece, byte for byte the same) ── */

static const char APP_CSS[] =
    "*{box-sizing:border-box}body{margin:0;font:16px/1.5 system-ui,-apple-system,'Segoe UI',Roboto,sans-serif;bac"
    "kground:var(--bg);color:var(--fg);-webkit-font-smoothing:antialiased}body.dark{--bg:#0b0b0d;--fg:#f4f4f5;--m"
    "uted:#a1a1aa;--card:#17171b;--line:#2a2a30}body.light{--bg:#f5f6f8;--fg:#111827;--muted:#6b7280;--card:#ffff"
    "ff;--line:#e5e7eb}main{max-width:560px;margin:0 auto;padding:28px 18px 104px}h1{font-size:28px;line-height:1"
    ".2;margin:4px 0 20px;letter-spacing:-.01em}h2{font-size:13px;text-transform:uppercase;letter-spacing:.08em;c"
    "olor:var(--muted);margin:28px 0 10px}p{margin:0 0 12px}.card,.stat,.ring{background:var(--card);border:1px s"
    "olid var(--line);border-radius:18px}.card{padding:14px 16px;margin:0 0 10px;display:flex;flex-wrap:wrap;gap:"
    "2px 14px;align-items:baseline}.card strong{flex:1 1 100%;font-size:17px}.card span{color:var(--muted);font-s"
    "ize:14px}.card span:last-child:not(:nth-child(2)){margin-left:auto;color:var(--accent);font-weight:600}.ring"
    "{display:flex;align-items:center;gap:22px;padding:18px 20px;margin:0 0 12px}.ring svg{width:116px;height:116"
    "px;transform:rotate(-90deg);flex:none}.ring circle{fill:none;stroke-width:12}.ring .track{stroke:var(--line)"
    "}.ring .done{stroke:var(--accent);stroke-linecap:round}.ring b{display:block;font-size:32px;line-height:1.1}"
    ".ring small{color:var(--muted);font-size:15px}.ring span{display:block;color:var(--muted);font-size:14px;mar"
    "gin-top:6px}.stat{display:flex;justify-content:space-between;align-items:baseline;gap:12px;padding:14px 16px"
    ";margin:0 0 10px}.stat span{color:var(--muted)}.stat b{font-size:20px;text-align:right}label{display:block;c"
    "olor:var(--muted);font-size:14px;margin:0 0 14px}input,select{display:block;width:100%;margin-top:6px;paddin"
    "g:13px 14px;font:inherit;color:var(--fg);background:var(--card);border:1px solid var(--line);border-radius:1"
    "4px;outline:none;appearance:none}input:focus,select:focus{border-color:var(--accent)}button{display:block;wi"
    "dth:100%;margin:10px 0 14px;padding:15px;font:inherit;font-weight:650;color:var(--ink);background:var(--acce"
    "nt);border:0;border-radius:16px;cursor:pointer}button:active{transform:scale(.99)}img{max-width:100%;border-"
    "radius:18px;display:block;margin:0 0 12px}a.link{display:inline-block;color:var(--accent);margin:0 0 12px}.p"
    "opup{position:fixed;left:50%;top:16px;transform:translateX(-50%);background:var(--accent);color:var(--ink);p"
    "adding:10px 18px;border-radius:999px;font-weight:600;box-shadow:0 8px 30px rgba(0,0,0,.25);animation:popup 3"
    ".5s forwards;z-index:2;white-space:nowrap}@keyframes popup{0%,85%{opacity:1}100%{opacity:0;visibility:hidden"
    "}}nav.bar{position:fixed;left:0;right:0;bottom:0;display:flex;justify-content:center;gap:4px;background:var("
    "--card);border-top:1px solid var(--line);padding:8px 8px calc(8px + env(safe-area-inset-bottom))}nav.bar a{f"
    "lex:1;max-width:180px;text-align:center;padding:10px 4px;color:var(--muted);text-decoration:none;font-size:1"
    "4px;border-radius:12px}nav.bar a.here{color:var(--accent);font-weight:650;background:var(--bg)}";

static const char *part(List *l, int64_t i) { return i < l->len ? nz((const char *)(intptr_t)l->items[i]) : ""; }

static void put_html(Buf *b, const char *s) { buf_puts(b, pl_html(s)); }

/* a number written in text, as the ring reads it (0 if it is none) */
static double number_of(const char *s) {
    while (*s == ' ' || *s == '\t') s++;
    const char *p = s;
    if (*p == '+' || *p == '-') p++;
    if (*p < '0' || *p > '9') return 0.0;
    while (*p >= '0' && *p <= '9') p++;
    if (*p == '.' && p[1] >= '0' && p[1] <= '9') {
        p++;
        while (*p >= '0' && *p <= '9') p++;
    }
    char *num = pl_alloc_text((size_t)(p - s) + 1);
    memcpy(num, s, (size_t)(p - s));
    num[p - s] = 0;
    return strtod(num, NULL);
}

char *pl_app_piece(const char *kind, List *l) {
    Buf b = {0};
    buf_puts(&b, "");
    kind = nz(kind);
    if (!strcmp(kind, "page start")) {
        buf_puts(&b, "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
                     "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><title>");
        put_html(&b, part(l, 1));
        buf_puts(&b, " \xc2\xb7 ");
        put_html(&b, part(l, 0));
        buf_puts(&b, "</title><link rel=\"manifest\" href=\"/manifest.webmanifest\"><link rel=\"icon\" href=\"/icon.svg\"><style>");
        buf_puts(&b, APP_CSS);
        buf_puts(&b, "</style><style>:root{--accent:");
        put_html(&b, part(l, 3));
        buf_puts(&b, ";--ink:");
        put_html(&b, part(l, 4));
        buf_puts(&b, "}</style>");
        if (*part(l, 7)) {
            buf_puts(&b, "<link rel=\"stylesheet\" href=\"");
            put_html(&b, part(l, 7));
            buf_puts(&b, "\">");
        }
        buf_puts(&b, "</head><body class=\"");
        put_html(&b, part(l, 2));
        buf_puts(&b, "\"><main>");
        if (*part(l, 6)) {
            buf_puts(&b, "<div class=\"popup\" role=\"status\">");
            put_html(&b, part(l, 6));
            buf_puts(&b, "</div>");
        }
        buf_puts(&b, "<form method=\"post\" action=\"");
        put_html(&b, part(l, 5));
        buf_puts(&b, "\"><input type=\"hidden\" name=\"_back\" value=\"");
        put_html(&b, part(l, 5));
        buf_puts(&b, "\">");
    } else if (!strcmp(kind, "page end")) {
        int64_t n = atoll(part(l, 1));
        buf_puts(&b, "</form></main>");
        if (n > 0) {
            buf_puts(&b, "<nav class=\"bar\">");
            for (int64_t i = 0; i < n; i++) {
                buf_puts(&b, "<a href=\"");
                put_html(&b, part(l, 2 + n + i));
                buf_puts(&b, "\"");
                if (!strcmp(part(l, 2 + n + i), part(l, 0))) buf_puts(&b, " class=\"here\"");
                buf_puts(&b, ">");
                put_html(&b, part(l, 2 + i));
                buf_puts(&b, "</a>");
            }
            buf_puts(&b, "</nav>");
        }
        buf_puts(&b, "</body></html>");
    } else if (!strcmp(kind, "heading") || !strcmp(kind, "title") || !strcmp(kind, "text")) {
        const char *tag = kind[0] == 'h' ? "h1" : kind[1] == 'i' ? "h2" : "p";
        buf_puts(&b, "<"), buf_puts(&b, tag), buf_puts(&b, ">");
        put_html(&b, part(l, 0));
        buf_puts(&b, "</"), buf_puts(&b, tag), buf_puts(&b, ">");
    } else if (!strcmp(kind, "card")) {
        buf_puts(&b, "<div class=\"card\">");
        if (l->len) {
            buf_puts(&b, "<strong>");
            put_html(&b, part(l, 0));
            buf_puts(&b, "</strong>");
            for (int64_t i = 1; i < l->len; i++) {
                buf_puts(&b, "<span>");
                put_html(&b, part(l, i));
                buf_puts(&b, "</span>");
            }
        }
        buf_puts(&b, "</div>");
    } else if (!strcmp(kind, "ring")) {
        double v = number_of(part(l, 0)), t = number_of(part(l, 1));
        int64_t done = t <= 0 ? 0 : (int64_t)(v / t * 1000);
        if (done < 0) done = 0;
        if (done > 1000) done = 1000;
        int64_t dash = done * 32673 / 1000;
        char tmp[64];
        snprintf(tmp, sizeof tmp, "%lld.%02lld", (long long)(dash / 100), (long long)(dash % 100));
        buf_puts(&b, "<div class=\"ring\"><svg viewBox=\"0 0 120 120\"><circle class=\"track\" cx=\"60\" cy=\"60\" r=\"52\"/>"
                     "<circle class=\"done\" cx=\"60\" cy=\"60\" r=\"52\" stroke-dasharray=\"");
        buf_puts(&b, tmp);
        buf_puts(&b, " 326.73\"/></svg><div><b>");
        put_html(&b, part(l, 0));
        buf_puts(&b, "</b><small>/ ");
        put_html(&b, part(l, 1));
        buf_puts(&b, "</small>");
        if (*part(l, 2)) {
            buf_puts(&b, "<span>");
            put_html(&b, part(l, 2));
            buf_puts(&b, "</span>");
        }
        buf_puts(&b, "</div></div>");
    } else if (!strcmp(kind, "stat")) {
        buf_puts(&b, "<div class=\"stat\"><span>");
        put_html(&b, part(l, 0));
        buf_puts(&b, "</span><b>");
        put_html(&b, part(l, 1));
        buf_puts(&b, "</b></div>");
    } else if (!strcmp(kind, "picture")) {
        buf_puts(&b, "<img src=\"");
        put_html(&b, part(l, 0));
        buf_puts(&b, "\" alt=\"\">");
    } else if (!strcmp(kind, "link")) {
        buf_puts(&b, "<a class=\"link\" href=\"");
        put_html(&b, part(l, 1));
        buf_puts(&b, "\">");
        put_html(&b, part(l, 0));
        buf_puts(&b, "</a>");
    } else if (!strcmp(kind, "button")) {
        buf_puts(&b, "<button type=\"submit\" formaction=\"");
        put_html(&b, part(l, 1));
        buf_puts(&b, "\">");
        put_html(&b, part(l, 0));
        buf_puts(&b, "</button>");
    } else if (!strcmp(kind, "text box") || !strcmp(kind, "number box") || !strcmp(kind, "decimal box")) {
        const char *value = part(l, 2);
        const char *typ = kind[0] == 't' ? "" : kind[0] == 'n' ? " type=\"number\" inputmode=\"numeric\""
                                                               : " type=\"number\" inputmode=\"decimal\" step=\"any\"";
        if (kind[0] != 't' && (!strcmp(value, "0") || !strcmp(value, "0.0"))) value = "";   /* an empty box */
        buf_puts(&b, "<label>");
        put_html(&b, part(l, 0));
        buf_puts(&b, "<input name=\"");
        put_html(&b, part(l, 1));
        buf_puts(&b, "\"");
        buf_puts(&b, typ);
        buf_puts(&b, " value=\"");
        put_html(&b, value);
        buf_puts(&b, "\"></label>");
    } else if (!strcmp(kind, "choice")) {
        buf_puts(&b, "<label>");
        put_html(&b, part(l, 0));
        buf_puts(&b, "<select name=\"");
        put_html(&b, part(l, 1));
        buf_puts(&b, "\">");
        for (int64_t i = 3; i < l->len; i++) {
            buf_puts(&b, strcmp(part(l, i), part(l, 2)) ? "<option>" : "<option selected>");
            put_html(&b, part(l, i));
            buf_puts(&b, "</option>");
        }
        buf_puts(&b, "</select></label>");
    }
    return buf_take(&b);
}
