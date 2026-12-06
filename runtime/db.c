/* SQLite: "run the query "..." on "app.db" with a and b and remember the rows as rows". */
#define PL_WITH_SQLITE
#include "libs.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "json.h"

/* values: one slot per "?" in the query; descs: their type codes, separated by commas */
static int have_sqlite;
static void db_start(void) { have_sqlite = pl_load_sqlite(); }

char *pl_db_query(const char *db, const char *sql, List *values, const char *descs) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, db_start);
    if (!have_sqlite) pl_fail_kind("database", PL_NO_SQLITE);
    sqlite3 *h;
    sqlite3_stmt *st = NULL;
    char err[1024];
    if (sqlite3_open(nz(db), &h) != SQLITE_OK) {
        snprintf(err, sizeof err, "%s", sqlite3_errmsg(h));
        sqlite3_close(h);
        pl_fail_kind("database", "The database said: %s.", err);
    }
    if (sqlite3_prepare_v2(h, nz(sql), -1, &st, NULL) != SQLITE_OK) goto failed;
    const char *d = descs;
    for (int64_t i = 0; i < pl_list_len(values); i++) {
        int64_t v = values->items[i];
        int k = (int)i + 1;
        if (*d == 's') sqlite3_bind_text(st, k, nz((const char *)(intptr_t)v), -1, SQLITE_TRANSIENT);
        else if (*d == 'f') {
            double x;
            memcpy(&x, &v, sizeof x);
            sqlite3_bind_double(st, k, x);
        } else if (*d == 'C') sqlite3_bind_double(st, k, (double)v / pl_money_scale(d));
        else sqlite3_bind_int64(st, k, *d == 'b' ? (v != 0) : v);
        d = pl_skip_desc(d);
        if (*d == ',') d++;
    }
    Buf b = {0};
    buf_putc(&b, '[');
    int rows = 0, rc;
    while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
        buf_puts(&b, rows++ ? ", {" : "{");
        int n = sqlite3_column_count(st);
        for (int c = 0; c < n; c++) {
            if (c) buf_puts(&b, ", ");
            json_text(&b, sqlite3_column_name(st, c));
            buf_puts(&b, ": ");
            switch (sqlite3_column_type(st, c)) {
            case SQLITE_INTEGER: {
                char tmp[32];
                snprintf(tmp, sizeof tmp, "%lld", (long long)sqlite3_column_int64(st, c));
                buf_puts(&b, tmp);
                break;
            }
            case SQLITE_FLOAT: json_float(&b, sqlite3_column_double(st, c)); break;
            case SQLITE_TEXT: json_text(&b, (const char *)sqlite3_column_text(st, c)); break;
            default: buf_puts(&b, "null");
            }
        }
        buf_putc(&b, '}');
    }
    if (rc != SQLITE_DONE) goto failed;
    buf_putc(&b, ']');
    sqlite3_finalize(st);
    sqlite3_close(h);
    return buf_take(&b);
failed:
    snprintf(err, sizeof err, "%s", sqlite3_errmsg(h));
    sqlite3_finalize(st);
    sqlite3_close(h);
    pl_fail_kind("database", "The database said: %s.", err);
}
