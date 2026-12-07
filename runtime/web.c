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
#include <math.h>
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
char *pl_group_digits(const char *t);
char *pl_format_number(double x, int64_t n, int32_t whole, int32_t mode);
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
    ":root{--system:system-ui,-apple-system,\"Segoe UI\",Roboto,\"Helvetica Neue\",sans-serif;--font:var(--system);--se"
    "rif:ui-serif,\"Iowan Old Style\",\"Palatino Linotype\",Georgia,serif;--mono:ui-monospace,\"SF Mono\",\"JetBrains Mono"
    "\",Menlo,Consolas,monospace;--rounded:ui-rounded,\"SF Pro Rounded\",Nunito,var(--system);--text-xs:12px;--text-s:"
    "14px;--text-m:16px;--text-l:20px;--text-xl:28px;--text-2xl:34px;--space-1:4px;--space-2:8px;--space-3:12px;--s"
    "pace-4:16px;--space-5:20px;--space-6:24px;--space-8:32px;--space-10:40px;--space-12:48px;--radius-s:10px;--rad"
    "ius-m:14px;--radius-l:18px;--radius-full:999px;--shadow-1:0 1px 2px rgba(0,0,0,.06);--shadow-2:0 10px 30px rgb"
    "a(0,0,0,.22);--ease:cubic-bezier(.2,.8,.2,1);--fast:120ms;--slow:240ms;--sidebar:248px;--content:1040px;--colu"
    "mn:560px;--field:520px}*{box-sizing:border-box}body{margin:0;font:var(--text-m)/1.5 var(--font);background:var"
    "(--bg);color:var(--fg);-webkit-font-smoothing:antialiased;text-rendering:optimizeLegibility}body.dark{--bg:#0b"
    "0b0d;--fg:#f4f4f5;--muted:#a1a1aa;--card:#17171b;--line:#2a2a30;--soft:#1f1f24;color-scheme:dark}body.light{--"
    "bg:#f5f6f8;--fg:#111827;--muted:#6b7280;--card:#ffffff;--line:#e5e7eb;--soft:#eef0f3;color-scheme:light}main{m"
    "ax-width:var(--column);margin:0 auto;padding:28px 18px 104px}h1{font-size:var(--text-xl);line-height:1.2;margi"
    "n:var(--space-1) 0 var(--space-5);letter-spacing:-.01em}h2{font-size:13px;text-transform:uppercase;letter-spac"
    "ing:.08em;color:var(--muted);margin:28px 0 10px}p{margin:0 0 var(--space-3)}.card,.stat,.ring{background:var(-"
    "-card);border:1px solid var(--line);border-radius:var(--radius-l);box-shadow:var(--shadow-1)}.card{padding:14p"
    "x var(--space-4);margin:0 0 10px;display:flex;flex-wrap:wrap;gap:2px 14px;align-items:baseline}.card strong{fl"
    "ex:1 1 100%;font-size:17px}.card span{color:var(--muted);font-size:var(--text-s)}.card span:last-child:not(:nt"
    "h-child(2)){margin-left:auto;color:var(--accent);font-weight:600}.ring{display:flex;align-items:center;gap:22p"
    "x;padding:18px var(--space-5);margin:0 0 var(--space-3)}.ring svg{width:116px;height:116px;transform:rotate(-9"
    "0deg);flex:none}.ring circle{fill:none;stroke-width:12}.ring .track{stroke:var(--line)}.ring .done{stroke:var("
    "--accent);stroke-linecap:round}.ring b{display:block;font-size:32px;line-height:1.1}.ring small{color:var(--mu"
    "ted);font-size:15px}.ring span{display:block;color:var(--muted);font-size:var(--text-s);margin-top:6px}.stat{d"
    "isplay:flex;justify-content:space-between;align-items:baseline;gap:var(--space-3);padding:14px var(--space-4);"
    "margin:0 0 10px}.stat span{color:var(--muted)}.stat b{font-size:var(--text-l);text-align:right;font-variant-nu"
    "meric:tabular-nums}label{display:block;color:var(--muted);font-size:var(--text-s);margin:0 0 14px}input,select"
    "{display:block;width:100%;margin-top:6px;padding:13px 14px;font:inherit;color:var(--fg);background:var(--card)"
    ";border:1px solid var(--line);border-radius:var(--radius-m);outline:none;appearance:none;transition:border-col"
    "or var(--fast) var(--ease),box-shadow var(--fast) var(--ease)}select{padding-right:40px;background-repeat:no-r"
    "epeat;background-size:5px 5px;background-image:linear-gradient(45deg,transparent 50%,var(--muted) 50%),linear-"
    "gradient(135deg,var(--muted) 50%,transparent 50%);background-position:calc(100% - 21px) 52%,calc(100% - 16px) "
    "52%}input:focus,select:focus{border-color:var(--accent);box-shadow:0 0 0 3px color-mix(in srgb,var(--accent) 2"
    "5%,transparent)}button{display:block;width:100%;margin:10px 0 14px;padding:15px;font:inherit;font-weight:650;c"
    "olor:var(--ink);background:var(--accent);border:0;border-radius:var(--radius-l);cursor:pointer;transition:tran"
    "sform var(--fast) var(--ease),filter var(--fast) var(--ease)}button:hover{filter:brightness(1.06)}button:activ"
    "e{transform:scale(.99)}:focus-visible{outline:2px solid var(--accent);outline-offset:2px}img{max-width:100%;bo"
    "rder-radius:var(--radius-l);display:block;margin:0 0 var(--space-3)}a.link{display:inline-block;color:var(--ac"
    "cent);margin:0 0 var(--space-3)}.popup{position:fixed;left:50%;top:var(--space-4);transform:translateX(-50%);b"
    "ackground:var(--accent);color:var(--ink);padding:10px 18px;border-radius:var(--radius-full);font-weight:600;bo"
    "x-shadow:var(--shadow-2);animation:popup 3.5s forwards;z-index:3;white-space:nowrap}@keyframes popup{0%,85%{op"
    "acity:1}100%{opacity:0;visibility:hidden}}nav.bar{position:fixed;left:0;right:0;bottom:0;z-index:2;display:fle"
    "x;justify-content:center;gap:var(--space-1);background:var(--card);border-top:1px solid var(--line);padding:8p"
    "x 8px calc(8px + env(safe-area-inset-bottom))}nav.bar .brand{display:none}nav.bar a{flex:1;max-width:180px;tex"
    "t-align:center;padding:10px 4px;color:var(--muted);text-decoration:none;font-size:var(--text-s);border-radius:"
    "var(--radius-s);transition:background var(--fast) var(--ease),color var(--fast) var(--ease)}nav.bar a:hover{co"
    "lor:var(--fg)}nav.bar a.here{color:var(--accent);font-weight:650;background:var(--bg)}.badge{--b:var(--muted);"
    "display:inline-flex;align-items:center;gap:6px;padding:2px 10px 2px 8px;border-radius:var(--radius-full);font-"
    "size:13px;font-weight:600;line-height:20px;white-space:nowrap;color:color-mix(in srgb,var(--b) 72%,var(--fg));"
    "background:color-mix(in srgb,var(--b) 16%,transparent)}.badge::before{content:\"\";width:6px;height:6px;border-r"
    "adius:50%;background:var(--b)}.card .badge{align-self:center}.table{margin:0 0 var(--space-4)}.table .search{m"
    "argin:0 0 var(--space-3);max-width:320px}.table .scroll{overflow-x:auto;background:var(--card);border:1px soli"
    "d var(--line);border-radius:var(--radius-l);box-shadow:var(--shadow-1)}.table table{width:100%;border-collapse"
    ":collapse;font-size:15px}.table th,.table td{padding:12px var(--space-4);text-align:left;white-space:nowrap}.t"
    "able th{border-bottom:1px solid var(--line);background:var(--soft);position:sticky;top:0}.table th button{all:"
    "unset;cursor:pointer;font-size:var(--text-xs);font-weight:600;letter-spacing:.06em;text-transform:uppercase;co"
    "lor:var(--muted)}.table th button:focus-visible{outline:2px solid var(--accent);outline-offset:4px;border-radi"
    "us:4px}.table th[aria-sort] button{color:var(--fg)}.table th[aria-sort=ascending] button::after{content:\" \\219"
    "1\"}.table th[aria-sort=descending] button::after{content:\" \\2193\"}.table td{border-bottom:1px solid var(--line"
    ")}.table tbody tr:last-child td{border-bottom:0}.table tbody tr:hover td{background:var(--soft)}.table .num{te"
    "xt-align:right;font-variant-numeric:tabular-nums}.table .none{color:var(--muted);padding:var(--space-3) var(--"
    "space-4)}body.light{--c1:#257de0;--c2:#f47230;--c3:#00b894;--c4:#f2a600;--c5:#ee7fac;--c6:#008a17;--c7:#6a4ce2"
    ";--c8:#ec4647}body.dark{--c1:#338ced;--c2:#e76624;--c3:#00a888;--c4:#d28e05;--c5:#e24d8b;--c6:#0aac23;--c7:#98"
    "87ef;--c8:#eb6263}.c1{--c:var(--c1)}.c2{--c:var(--c2)}.c3{--c:var(--c3)}.c4{--c:var(--c4)}.c5{--c:var(--c5)}.c"
    "6{--c:var(--c6)}.c7{--c:var(--c7)}.c8{--c:var(--c8)}.chart{margin:0 0 var(--space-4);padding:var(--space-5);ba"
    "ckground:var(--card);border:1px solid var(--line);border-radius:var(--radius-l);box-shadow:var(--shadow-1);fon"
    "t-size:var(--text-s)}.chart figcaption{margin:0 0 var(--space-4);font-size:15px;font-weight:650;color:var(--fg"
    ")}.chart-none{margin:0;padding:var(--space-6) 0;text-align:center;color:var(--muted)}.bars{display:grid;grid-t"
    "emplate-columns:fit-content(40%) minmax(0,1fr) max-content;gap:10px 14px;align-items:center}.bars>div{display:"
    "contents}.bars span:first-child{color:var(--muted);overflow-wrap:anywhere}.bars .track{display:flex;height:14p"
    "x;border-left:1px solid var(--line)}.bars i{display:block;background:var(--accent);border-radius:0 4px 4px 0}."
    "bars b{font-weight:600;text-align:right;font-variant-numeric:tabular-nums}.line .plot{position:relative;height"
    ":200px;margin-top:var(--space-4)}.line svg{display:block;width:100%;height:100%;overflow:visible}.line line{st"
    "roke:var(--line);stroke-width:1;vector-effect:non-scaling-stroke}.line polyline{fill:none;stroke:var(--accent)"
    ";stroke-width:2;stroke-linejoin:round;stroke-linecap:round;vector-effect:non-scaling-stroke}.line .area{fill:v"
    "ar(--accent);opacity:.1}.marks{position:absolute;inset:0}.tick{position:absolute;left:0;transform:translateY(-"
    "100%);padding-bottom:2px;font-size:var(--text-xs);line-height:1.3;color:var(--muted);font-variant-numeric:tabu"
    "lar-nums}.end,.hit i{position:absolute;width:10px;height:10px;margin:-5px 0 0 -5px;border-radius:50%;backgroun"
    "d:var(--accent);box-shadow:0 0 0 2px var(--card)}.hit{position:absolute;top:0;bottom:0;transform:translateX(-5"
    "0%)}.hit::before{content:\"\";position:absolute;left:50%;top:0;bottom:0;border-left:1px solid var(--muted);opaci"
    "ty:.5}.hit i{left:50%;top:var(--y);z-index:1}.hit::before,.hit i,.tip{display:none}.hit:hover::before,.hit:hov"
    "er i,.hit:hover .tip{display:block}.tip{position:absolute;left:50%;top:var(--y);z-index:2;transform:translate("
    "-50%,calc(-100% - 12px));padding:5px 10px;border-radius:var(--radius-s);background:var(--fg);color:var(--bg);f"
    "ont-size:var(--text-xs);white-space:nowrap;pointer-events:none;box-shadow:var(--shadow-2)}.end + .hit .tip{tra"
    "nsform:translate(-12px,calc(-100% - 12px))}.hit:last-child .tip{transform:translate(calc(-100% + 12px),calc(-1"
    "00% - 12px))}.xs{position:relative;height:18px;margin-top:var(--space-2);font-size:var(--text-xs);color:var(--"
    "muted)}.xs span{position:absolute;top:0;transform:translateX(-50%);white-space:nowrap}.xs span:first-child:not"
    "(:last-child){transform:none}.xs span:last-child:not(:first-child){transform:translateX(-100%)}.sr{position:ab"
    "solute;width:1px;height:1px;overflow:hidden;clip-path:inset(50%);white-space:nowrap}.pie{display:flex;flex-wra"
    "p:wrap;align-items:center;justify-content:center;gap:var(--space-4) var(--space-8)}.donut{position:relative;wi"
    "dth:148px;height:148px;flex:none}.donut svg{width:100%;height:100%;transform:rotate(-90deg)}.donut circle{fill"
    ":none;stroke:var(--c);stroke-width:6}.total{position:absolute;inset:0;display:flex;flex-direction:column;align"
    "-items:center;justify-content:center;padding:0 30px;text-align:center;line-height:1.2}.total b{font-size:17px;"
    "font-weight:650}.total small{color:var(--muted);font-size:var(--text-xs);margin-top:2px}.legend{flex:1 1 220px"
    ";max-width:420px;display:grid;gap:var(--space-2);margin:0;padding:0;list-style:none}.legend li{display:grid;gr"
    "id-template-columns:10px minmax(0,1fr) auto 3.2em;gap:10px;align-items:center}.legend i{width:10px;height:10px"
    ";border-radius:3px;background:var(--c)}.legend span{overflow-wrap:anywhere}.legend b{font-weight:600;font-vari"
    "ant-numeric:tabular-nums}.legend small{color:var(--muted);text-align:right;font-variant-numeric:tabular-nums}b"
    "ody.cards-glass{background:radial-gradient(60rem 40rem at 0% -10%,color-mix(in srgb,var(--accent) 28%,transpar"
    "ent),transparent 70%),radial-gradient(50rem 40rem at 100% 0%,color-mix(in srgb,var(--accent) 10%,transparent),"
    "transparent 70%),var(--bg);background-attachment:fixed}.cards-glass .card,.cards-glass .stat,.cards-glass .rin"
    "g,.cards-glass .chart,.cards-glass .table .scroll,.cards-glass nav.bar,.cards-glass input,.cards-glass select{"
    "background-color:color-mix(in srgb,var(--card) 58%,transparent);border-color:color-mix(in srgb,var(--fg) 11%,t"
    "ransparent);-webkit-backdrop-filter:blur(20px) saturate(1.5);backdrop-filter:blur(20px) saturate(1.5)}.cards-g"
    "lass .table th{background:color-mix(in srgb,var(--soft) 50%,transparent)}.cards-outlined .card,.cards-outlined"
    " .stat,.cards-outlined .ring,.cards-outlined .chart,.cards-outlined .table .scroll{background:transparent;box-"
    "shadow:none}.cards-flat .card,.cards-flat .stat,.cards-flat .ring,.cards-flat .chart,.cards-flat .table .scrol"
    "l{background:var(--soft);border-color:transparent;box-shadow:none}body.sharp{--radius-s:4px;--radius-m:6px;--r"
    "adius-l:8px}.compact main{padding-top:20px}.compact h1{margin-bottom:var(--space-3)}.compact h2{margin:20px 0 "
    "8px}.compact .card,.compact .stat{padding:10px 14px;margin-bottom:8px}.compact .ring,.compact .chart{padding:v"
    "ar(--space-3) var(--space-4)}.compact .table th,.compact .table td{padding:8px 12px}.compact input,.compact se"
    "lect{padding:9px 12px}.compact label{margin-bottom:10px}.compact button{padding-top:10px;padding-bottom:10px}."
    "compact .row,.compact .cols{gap:var(--space-2)}.spacious h2{margin:40px 0 14px}.spacious .card,.spacious .stat"
    "{padding:20px 22px;margin-bottom:14px}.spacious .chart{padding:var(--space-6)}.spacious .table th,.spacious .t"
    "able td{padding:16px 20px}.spacious .row,.spacious .cols{gap:var(--space-6)}.row,.cols{display:grid;gap:var(--"
    "space-3);margin:0 0 var(--space-3)}.row{grid-template-columns:repeat(auto-fit,minmax(min(100%,150px),1fr))}.co"
    "ls{grid-template-columns:minmax(0,1fr)}.row>*,.cols>*{margin:0;min-width:0}.row>.stat{flex-direction:column;al"
    "ign-items:flex-start;gap:2px}.row>.stat b{font-size:26px;line-height:1.2;text-align:left}.row>button{align-sel"
    "f:end}@media (min-width:600px){main{max-width:720px;padding:36px 28px 112px}.cols-2,.cols-3,.cols-4{grid-templ"
    "ate-columns:repeat(2,minmax(0,1fr))}}@media (min-width:960px){body.has-nav{padding-left:var(--sidebar)}main{ma"
    "x-width:var(--content);padding:48px 48px 64px}body.wide main{max-width:none}h1{font-size:var(--text-2xl);margi"
    "n-bottom:var(--space-6)}label{max-width:var(--field)}button{width:auto;min-width:180px;padding:13px 28px}.row "
    "label,.cols label{max-width:none}.row>button,.cols>button{width:100%}.cols-3{grid-template-columns:repeat(3,mi"
    "nmax(0,1fr))}.cols-4{grid-template-columns:repeat(4,minmax(0,1fr))}.row,.cols{gap:var(--space-4)}nav.bar{top:0"
    ";right:auto;width:var(--sidebar);flex-direction:column;justify-content:flex-start;gap:2px;padding:var(--space-"
    "6) var(--space-3);border-top:0;border-right:1px solid var(--line)}nav.bar .brand{display:block;font-size:17px;"
    "font-weight:700;letter-spacing:-.01em;color:var(--fg);padding:0 14px var(--space-5)}nav.bar a{flex:none;max-wi"
    "dth:none;text-align:left;padding:10px 14px;font-size:15px}nav.bar a.here{background:var(--soft)}}@media (prefe"
    "rs-reduced-motion:reduce){*,*::before,*::after{transition-duration:1ms !important}}";

static const char APP_JS[] =
    "(function () {\ndocument.querySelectorAll(\"[data-table]\").forEach(function (box) {\nvar table = box.querySelecto"
    "r(\"table\"), body = table.tBodies[0], rows = [].slice.call(body.rows);\nvar heads = [].slice.call(table.tHead.ro"
    "ws[0].cells), by = -1, dir = 1;\nvar value = function (row, i) {\nvar cell = row.cells[i];\nreturn cell.className"
    " == \"num\" ? parseFloat(cell.textContent.replace(/,/g, \"\")) : cell.textContent.toLowerCase();\n};\nheads.forEach("
    "function (th, i) {\nif (rows.length && rows.every(function (r) { return r.cells[i].className == \"num\"; })) th.c"
    "lassName = \"num\";\nth.querySelector(\"button\").addEventListener(\"click\", function () {\ndir = by == i ? -dir : 1;"
    "\nby = i;\nheads.forEach(function (h) { h.removeAttribute(\"aria-sort\"); });\nth.setAttribute(\"aria-sort\", dir == "
    "1 ? \"ascending\" : \"descending\");\nrows.sort(function (a, b) {\nvar x = value(a, i), y = value(b, i);\nreturn (x <"
    " y ? -1 : x > y ? 1 : 0) * dir;\n});\nrows.forEach(function (r) { body.appendChild(r); });\n});\n});\nvar search = "
    "box.querySelector(\".search\"), none = box.querySelector(\".none\");\nif (rows.length > 5) {\nsearch.hidden = false;"
    "\nsearch.addEventListener(\"keydown\", function (e) { if (e.key == \"Enter\") e.preventDefault(); });\nsearch.addEve"
    "ntListener(\"input\", function () {\nvar words = search.value.toLowerCase().trim(), shown = 0;\nrows.forEach(funct"
    "ion (r) {\nr.hidden = words != \"\" && r.textContent.toLowerCase().indexOf(words) < 0;\nif (!r.hidden) shown++;\n})"
    ";\nnone.hidden = shown > 0;\n});\n}\n});\n})();";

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

/* a word in a colored pill; its color comes from the app's "a badge saying ... is green" (values.py: badge) */
static void put_badge(Buf *b, const char *s) {
    buf_puts(b, "<b class=\"badge\" data-v=\"");
    put_html(b, s);
    buf_puts(b, "\">");
    put_html(b, s);
    buf_puts(b, "</b>");
}

/* a number as a table shows it, to put on the right: 12, -3.5, 1,200 (values.py: is_numeral) */
static int is_numeral(const char *s) {
    if (*s == '+' || *s == '-') s++;
    if (*s < '0' || *s > '9') return 0;
    while ((*s >= '0' && *s <= '9') || *s == ',') s++;
    if (*s == '.') {
        s++;
        if (*s < '0' || *s > '9') return 0;
        while (*s >= '0' && *s <= '9') s++;
    }
    return *s == 0;
}

/* ── charts (values.py: chart): each point is the text "label<tab>value"; points with the same label are added up ── */

typedef struct {
    const char *label, *tail;   /* the label, and the words after the number (the name of money) */
    double v;
    int places;                 /* the places the number was written with, to write sums of money the same way */
} Point;

/* the number a chart's value starts with, and the words after it: "1,999.50 dollars" -> 1999.5, " dollars" */
static void chart_number(const char *text, Point *p) {
    size_t n = strlen(text), k = 0;
    char *t = pl_alloc_text(n + 1);
    for (size_t i = 0; i < n; i++)
        if (text[i] != ',') t[k++] = text[i];
    t[k] = 0;
    const char *q = t;
    p->v = 0.0, p->tail = "", p->places = 0;
    if (*q == '-') q++;
    if (*q < '0' || *q > '9') return;
    while (*q >= '0' && *q <= '9') q++;
    if (*q == '.' && q[1] >= '0' && q[1] <= '9') {
        const char *d = ++q;
        while (*q >= '0' && *q <= '9') q++;
        p->places = (int)(q - d);
    }
    if (*q == 'e' && (q[1] == '+' || q[1] == '-') && q[2] >= '0' && q[2] <= '9') {
        q += 2;
        while (*q >= '0' && *q <= '9') q++;
    }
    char *num = pl_alloc_text((size_t)(q - t) + 1);
    memcpy(num, t, (size_t)(q - t));
    num[q - t] = 0;
    p->v = strtod(num, NULL);
    p->tail = q;
}

/* a value as a chart writes it: 1,240, 2.5; money with its places and name: 19.90 dollars */
static void put_chart_text(Buf *b, double v, const char *tail, int places) {
    char tmp[512];
    if (!*tail) {               /* 1,240.0 -> 1,240; -0 -> 0 */
        char *s = pl_format_number(v, 0, 0, 0);
        size_t n = strlen(s);
        if (n >= 2 && !strcmp(s + n - 2, ".0")) s[n - 2] = 0;
        put_html(b, strcmp(s, "-0") ? s : "0");
        return;
    }
    snprintf(tmp, sizeof tmp, "%.*f", places, v);
    char *s = tmp;
    if (*s == '-' && strspn(s, "-0.") == strlen(s)) s++;       /* -0.00 -> 0.00 */
    put_html(b, pl_group_digits(s));
    put_html(b, tail);
}

static void put_num(Buf *b, const char *format, double v) {
    char tmp[512];
    snprintf(tmp, sizeof tmp, format, v);
    buf_puts(b, tmp);
}

static int64_t chart_points(List *l, Point **out) {
    Point *ps = pl_alloc((size_t)(l->len + 1) * sizeof(Point));
    int64_t n = 0;
    for (int64_t i = 0; i < l->len; i++) {
        const char *text = part(l, i), *tab = strrchr(text, '\t');
        char *label;
        if (tab) {
            label = pl_alloc_text((size_t)(tab - text) + 1);
            memcpy(label, text, (size_t)(tab - text));
            label[tab - text] = 0;
        } else label = (char *)text;
        Point p;
        chart_number(tab ? tab + 1 : "", &p);
        int64_t j = 0;
        while (j < n && strcmp(ps[j].label, label)) j++;
        if (j < n) ps[j].v += p.v;
        else {
            p.label = label;
            ps[n++] = p;
        }
    }
    *out = ps;
    return n;
}

/* the step between the lines of a chart: 1, 2, 2.5 or 5 times a power of ten, at least raw */
static double nice_step(double raw) {
    double mag = 1.0;
    while (mag * 10 <= raw && mag < 1e300) mag *= 10;
    while (mag > raw && mag > 1e-300) mag /= 10;
    static const double ms[] = {1, 2, 2.5, 5};
    for (int i = 0; i < 4; i++)
        if (ms[i] * mag >= raw) return ms[i] * mag;
    return 10 * mag;
}

static void bar_chart(Buf *b, Point *ps, int64_t n) {
    double top = ps[0].v;
    for (int64_t i = 1; i < n; i++)
        if (ps[i].v > top) top = ps[i].v;
    buf_puts(b, "<div class=\"bars\">");
    for (int64_t i = 0; i < n; i++) {
        double w = top > 0 && ps[i].v > 0 ? ps[i].v / top * 100 : 0;
        buf_puts(b, "<div><span>");
        put_html(b, ps[i].label);
        buf_puts(b, "</span><span class=\"track\">");
        if (w > 0) put_num(b, "<i style=\"width:max(4px,%.2f%%)\"></i>", w);
        buf_puts(b, "</span><b>");
        put_chart_text(b, ps[i].v, ps[i].tail, ps[i].places);
        buf_puts(b, "</b></div>");
    }
    buf_puts(b, "</div>");
}

static void line_chart(Buf *b, Point *ps, int64_t n) {
    double lo = ps[0].v, hi = ps[0].v;     /* a line shows change, so it need not start at 0 (bars do) */
    for (int64_t i = 1; i < n; i++) {
        if (ps[i].v < lo) lo = ps[i].v;
        if (ps[i].v > hi) hi = ps[i].v;
    }
    if (hi == lo) lo = lo - 1, hi = hi + 1;
    double step = nice_step((hi - lo) / 4);
    lo = floor(lo / step) * step, hi = ceil(hi / step) * step;
    int compact = (lo < 0 ? -lo : lo) >= 10000 || (hi < 0 ? -hi : hi) >= 10000;
    double *xs = pl_alloc((size_t)n * sizeof(double)), *ys = pl_alloc((size_t)n * sizeof(double));
    for (int64_t i = 0; i < n; i++) {
        xs[i] = n == 1 ? 300.0 : (double)(i * 600) / (double)(n - 1);
        ys[i] = (hi - ps[i].v) / (hi - lo) * 200;
    }
    int64_t count = (int64_t)((hi - lo) / step + 0.5) + 1;
    Buf line = {0};
    buf_puts(&line, "");
    for (int64_t i = 0; i < n; i++) {
        if (i) buf_puts(&line, " ");
        put_num(&line, "%.2f", xs[i]);
        buf_puts(&line, ",");
        put_num(&line, "%.2f", ys[i]);
    }
    buf_puts(b, "<div class=\"line\"><div class=\"plot\"><svg viewBox=\"0 0 600 200\" "
                "preserveAspectRatio=\"none\" aria-hidden=\"true\">");
    for (int64_t k = 0; k < count; k++) {
        double y = (hi - (lo + (double)k * step)) / (hi - lo) * 200;
        put_num(b, "<line x1=\"0\" x2=\"600\" y1=\"%.2f\"", y);
        put_num(b, " y2=\"%.2f\"/>", y);
    }
    put_num(b, "<path class=\"area\" d=\"M%.2f,200.00", xs[0]);
    for (int64_t i = 0; i < n; i++) {
        put_num(b, "L%.2f", xs[i]);
        put_num(b, ",%.2f", ys[i]);
    }
    put_num(b, "L%.2f,200.00Z\"/><polyline points=\"", xs[n - 1]);
    buf_puts(b, line.p);
    buf_puts(b, "\"/></svg><div class=\"marks\" aria-hidden=\"true\">");
    for (int64_t k = 0; k < count; k++) {
        double t = lo + (double)k * step;
        put_num(b, "<span class=\"tick\" style=\"top:%.2f%%\">", (hi - t) / (hi - lo) * 100);
        if (compact) put_html(b, pl_format_number(t, 0, 0, 3));
        else put_chart_text(b, t, "", 0);
        buf_puts(b, "</span>");
    }
    put_num(b, "<i class=\"end\" style=\"left:%.2f%%", xs[n - 1] / 6);
    put_num(b, ";top:%.2f%%\"></i>", ys[n - 1] / 2);
    double width = n == 1 ? 100.0 : 100.0 / (double)(n - 1);
    for (int64_t i = 0; i < n; i++) {
        put_num(b, "<span class=\"hit\" style=\"left:%.2f%%", xs[i] / 6);
        put_num(b, ";width:%.2f%%", width);
        put_num(b, ";--y:%.2f%%\"><i></i><span class=\"tip\">", ys[i] / 2);
        put_html(b, ps[i].label);
        buf_puts(b, " <b>");
        put_chart_text(b, ps[i].v, ps[i].tail, ps[i].places);
        buf_puts(b, "</b></span></span>");
    }
    buf_puts(b, "</div></div><div class=\"xs\" aria-hidden=\"true\">");
    int64_t shown[3] = {0, (n - 1) / 2, n - 1}, m = n == 1 ? 1 : n >= 3 ? 3 : 2;
    if (n == 2) shown[1] = 1;
    for (int64_t j = 0; j < m; j++) {
        put_num(b, "<span style=\"left:%.2f%%\">", xs[shown[j]] / 6);
        put_html(b, ps[shown[j]].label);
        buf_puts(b, "</span>");
    }
    buf_puts(b, "</div><table class=\"sr\">");
    for (int64_t i = 0; i < n; i++) {
        buf_puts(b, "<tr><th>");
        put_html(b, ps[i].label);
        buf_puts(b, "</th><td>");
        put_chart_text(b, ps[i].v, ps[i].tail, ps[i].places);
        buf_puts(b, "</td></tr>");
    }
    buf_puts(b, "</table></div>");
}

#define CHART_COLORS 8      /* a pie shows at most this many slices; the rest are added up as "Other" */

static void pie_chart(Buf *b, Point *all, int64_t n) {
    Point *ps = pl_alloc((size_t)(n + 1) * sizeof(Point));
    int64_t k = 0;
    for (int64_t i = 0; i < n; i++) {           /* the positive ones, largest first (in order when the same) */
        if (!(all[i].v > 0)) continue;
        int64_t j = k;
        while (j > 0 && ps[j - 1].v < all[i].v) {
            ps[j] = ps[j - 1];
            j--;
        }
        ps[j] = all[i];
        k++;
    }
    if (k == 0) {
        buf_puts(b, "<p class=\"chart-none\">Nothing to show yet.</p>");
        return;
    }
    if (k > CHART_COLORS) {
        Point other = ps[CHART_COLORS - 1];
        other.label = "Other";
        other.v = 0;
        for (int64_t i = CHART_COLORS - 1; i < k; i++) other.v += ps[i].v;
        ps[CHART_COLORS - 1] = other;
        k = CHART_COLORS;
    }
    double total = 0, at = 0, gap = k > 1 ? 0.6 : 0.0;
    for (int64_t i = 0; i < k; i++) total += ps[i].v;
    buf_puts(b, "<div class=\"pie\"><div class=\"donut\"><svg viewBox=\"0 0 42 42\" aria-hidden=\"true\">");
    for (int64_t i = 0; i < k; i++) {
        double share = ps[i].v / total * 100, dash = share - gap > 0.2 ? share - gap : 0.2;
        char tmp[64];
        snprintf(tmp, sizeof tmp, "<circle class=\"c%d\"", (int)i + 1);
        buf_puts(b, tmp);
        put_num(b, " cx=\"21\" cy=\"21\" r=\"15.915\" stroke-dasharray=\"%.2f", dash);
        put_num(b, " %.2f\"", 100 - dash);
        put_num(b, " stroke-dashoffset=\"%.2f\"/>", 100 - at);
        at += share;
    }
    buf_puts(b, "</svg><div class=\"total\"><b>");
    if ((total < 0 ? -total : total) >= 100000) {        /* in short form, to fit in the ring */
        put_html(b, pl_format_number(total, 0, 0, 3));
        put_html(b, ps[0].tail);
    } else put_chart_text(b, total, ps[0].tail, ps[0].places);
    buf_puts(b, "</b><small>Total</small></div></div><ul class=\"legend\">");
    for (int64_t i = 0; i < k; i++) {
        char tmp[64];
        snprintf(tmp, sizeof tmp, "<li><i class=\"c%d\"></i><span>", (int)i + 1);
        buf_puts(b, tmp);
        put_html(b, ps[i].label);
        buf_puts(b, "</span><b>");
        put_chart_text(b, ps[i].v, ps[i].tail, ps[i].places);
        put_num(b, "</b><small>%.0f%%</small></li>", ps[i].v / total * 100);
    }
    buf_puts(b, "</ul></div>");
}

static void chart(Buf *b, const char *kind, List *l) {
    Point *ps;
    int64_t n = chart_points(l, &ps), finite = 1;
    for (int64_t i = 0; i < n; i++)
        if (!isfinite(ps[i].v)) finite = 0;
    if (n == 0 || !finite) buf_puts(b, "<p class=\"chart-none\">Nothing to show yet.</p>");
    else if (kind[0] == 'b') bar_chart(b, ps, n);
    else if (kind[0] == 'l') line_chart(b, ps, n);
    else pie_chart(b, ps, n);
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
        buf_puts(&b, "}");
        buf_puts(&b, part(l, 8));
        buf_puts(&b, "</style>");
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
            buf_puts(&b, "<nav class=\"bar\" aria-label=\"Screens\">");
            if (*part(l, 2 + 2 * n)) {
                buf_puts(&b, "<b class=\"brand\">");
                put_html(&b, part(l, 2 + 2 * n));
                buf_puts(&b, "</b>");
            }
            for (int64_t i = 0; i < n; i++) {
                buf_puts(&b, "<a href=\"");
                put_html(&b, part(l, 2 + n + i));
                buf_puts(&b, "\"");
                if (!strcmp(part(l, 2 + n + i), part(l, 0))) buf_puts(&b, " class=\"here\" aria-current=\"page\"");
                buf_puts(&b, ">");
                put_html(&b, part(l, 2 + i));
                buf_puts(&b, "</a>");
            }
            buf_puts(&b, "</nav>");
        }
        buf_puts(&b, "<script>");
        buf_puts(&b, APP_JS);
        buf_puts(&b, "</script></body></html>");
    } else if (!strcmp(kind, "table start")) {
        buf_puts(&b, "<div class=\"table\" data-table><input type=\"search\" class=\"search\" placeholder=\"Search\" "
                     "aria-label=\"Search the table\" hidden><div class=\"scroll\"><table><thead><tr>");
        for (int64_t i = 0; i < l->len; i++) {
            buf_puts(&b, "<th scope=\"col\"><button type=\"button\">");
            put_html(&b, part(l, i));
            buf_puts(&b, "</button></th>");
        }
        buf_puts(&b, "</tr></thead><tbody>");
    } else if (!strcmp(kind, "table row")) {
        const char *kinds = part(l, 0);
        buf_puts(&b, "<tr>");
        for (int64_t i = 1; i < l->len; i++) {
            if ((size_t)(i - 1) < strlen(kinds) && kinds[i - 1] == 'b') {
                buf_puts(&b, "<td>");
                put_badge(&b, part(l, i));
            } else {
                buf_puts(&b, is_numeral(part(l, i)) ? "<td class=\"num\">" : "<td>");
                put_html(&b, part(l, i));
            }
            buf_puts(&b, "</td>");
        }
        buf_puts(&b, "</tr>");
    } else if (!strcmp(kind, "table end")) {
        buf_puts(&b, "</tbody></table></div><p class=\"none\" hidden>Nothing matches the search.</p></div>");
    } else if (!strcmp(kind, "group start")) {
        buf_puts(&b, "<div class=\"");
        put_html(&b, part(l, 0));
        buf_puts(&b, "\">");
    } else if (!strcmp(kind, "group end")) {
        buf_puts(&b, "</div>");
    } else if (!strcmp(kind, "heading") || !strcmp(kind, "title") || !strcmp(kind, "text")) {
        const char *tag = kind[0] == 'h' ? "h1" : kind[1] == 'i' ? "h2" : "p";
        buf_puts(&b, "<"), buf_puts(&b, tag), buf_puts(&b, ">");
        put_html(&b, part(l, 0));
        buf_puts(&b, "</"), buf_puts(&b, tag), buf_puts(&b, ">");
    } else if (!strcmp(kind, "card")) {
        const char *kinds = part(l, 0);
        buf_puts(&b, "<div class=\"card\">");
        for (int64_t i = 1; i < l->len; i++) {
            if ((size_t)(i - 1) < strlen(kinds) && kinds[i - 1] == 'b') {
                put_badge(&b, part(l, i));
                continue;
            }
            buf_puts(&b, i == 1 ? "<strong>" : "<span>");
            put_html(&b, part(l, i));
            buf_puts(&b, i == 1 ? "</strong>" : "</span>");
        }
        buf_puts(&b, "</div>");
    } else if (!strcmp(kind, "badge")) {
        put_badge(&b, part(l, 0));
    } else if (!strcmp(kind, "bar chart") || !strcmp(kind, "line chart") || !strcmp(kind, "pie chart")) {
        chart(&b, kind, l);
    } else if (!strcmp(kind, "chart start")) {
        buf_puts(&b, "<figure class=\"chart\">");
        if (*part(l, 0)) {
            buf_puts(&b, "<figcaption>");
            put_html(&b, part(l, 0));
            buf_puts(&b, "</figcaption>");
        }
    } else if (!strcmp(kind, "chart end")) {
        buf_puts(&b, "</figure>");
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
