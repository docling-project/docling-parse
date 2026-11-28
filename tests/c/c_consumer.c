/* SPDX-License-Identifier: MIT */

/* Plain-C consumer of the C ABI (plan §9.1): C99, include/ only, linked
 * against the shared library. Runs every row of <conformance>/slice.tsv.
 *
 *   c_consumer <conformance dir> <asset dir> [locale]
 *
 * The assets come only through dpdf_set_resources_dir. With "locale" the rows
 * run under the environment's locale (ctest sets a comma-decimal one); the
 * fixture is read before, and the locale must be unchanged after (rule 5). */

#include <docling_pdf.h>

#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ROWS 128
#define MAX_TOKENS 32
#define TOKEN_LEN 128
#define MAX_PAGES 8

typedef struct {
    int line;
    char file[TOKEN_LEN];
    char verb[TOKEN_LEN];
    int nargs;
    char args[MAX_TOKENS][TOKEN_LEN];
    double argn[MAX_TOKENS];
    int nexp;
    char exp[MAX_TOKENS][TOKEN_LEN];
    double expn[MAX_TOKENS];
    char exp_raw[TOKEN_LEN]; /* the expected field unsplit, for text with spaces */
    double tol;
} row_t;

static row_t rows[MAX_ROWS];
static int nrows = 0;
static char conformance_dir[1024];
static char asset_dir[1024];
static int failures = 0;

/* ---- fixture ------------------------------------------------------------ */

static void copy_token(char* dst, const char* src)
{
    size_t n = strlen(src);
    if (n >= TOKEN_LEN) {
        n = TOKEN_LEN - 1;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/* Splits `field` on spaces and commas; numbers are parsed here, before any setlocale. */
static int split(char* field, char out[][TOKEN_LEN], double* num)
{
    int n = 0;
    char* tok;
    if (strcmp(field, "-") == 0) {
        return 0;
    }
    for (tok = strtok(field, " ,"); tok != NULL && n < MAX_TOKENS; tok = strtok(NULL, " ,")) {
        copy_token(out[n], tok);
        num[n] = strtod(tok, NULL);
        ++n;
    }
    return n;
}

static int read_fixture(const char* path)
{
    char line[4096];
    int lineno = 0;
    FILE* f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "cannot open %s\n", path);
        return 0;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        char* fields[5];
        int nf = 0;
        char* p = line;
        row_t* r;
        double tol[MAX_TOKENS];
        char tolstr[MAX_TOKENS][TOKEN_LEN];
        ++lineno;
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '#' || line[0] == '\0') {
            continue;
        }
        /* tab-separated: file verb args expected tolerance */
        while (nf < 5) {
            fields[nf++] = p;
            p = strchr(p, '\t');
            if (p == NULL) {
                break;
            }
            *p++ = '\0';
        }
        if (nf != 5 || nrows == MAX_ROWS) {
            fprintf(stderr, "%s:%d: expected 5 tab-separated fields\n", path, lineno);
            fclose(f);
            return 0;
        }
        r = &rows[nrows++];
        memset(r, 0, sizeof *r);
        r->line = lineno;
        copy_token(r->file, fields[0]);
        copy_token(r->verb, fields[1]);
        copy_token(r->exp_raw, fields[3]);
        r->nargs = split(fields[2], r->args, r->argn);
        r->nexp = split(fields[3], r->exp, r->expn);
        r->tol = split(fields[4], tolstr, tol) ? tol[0] : 0.0;
    }
    fclose(f);
    return nrows > 0;
}

/* ---- helpers ------------------------------------------------------------ */

static void row_fail(const row_t* r, const char* what)
{
    fprintf(stderr, "FAIL line %d (%s %s): %s\n", r->line, r->file, r->verb, what);
    ++failures;
}

static const char* status_name(dpdf_status s)
{
    switch (s) {
    case DPDF_OK: return "ok";
    case DPDF_ERR_PASSWORD: return "password";
    case DPDF_ERR_DAMAGED: return "damaged";
    case DPDF_ERR_UNSUPPORTED: return "unsupported";
    case DPDF_ERR_IO: return "io";
    case DPDF_ERR_UNKNOWN: return "unknown";
    case DPDF_ERR_INVALID_ARGUMENT: return "invalid_argument";
    case DPDF_ERR_MISSING_CONTENT: return "missing_content";
    case DPDF_ERR_CLOSED: return "closed";
    case DPDF_ERR_CANCELLED: return "cancelled";
    case DPDF_ERR_FATAL: return "fatal";
    case DPDF_ERR_INTERNAL: return "internal";
    default: return "?";
    }
}

/* Compares a status with the row's expected name; the error must agree with it.
   `errp`, not the error: read here, after the call that fills it (argument order is unspecified). */
static void expect_status(const row_t* r, dpdf_status s, dpdf_error_t** errp)
{
    char msg[512];
    dpdf_error_t* err = *errp;
    if (strcmp(status_name(s), r->exp[0]) != 0) {
        snprintf(msg, sizeof msg, "status %s, expected %s (%s)", status_name(s), r->exp[0],
                 err ? dpdf_error_message(err) : "no error");
        row_fail(r, msg);
    } else if (s != DPDF_OK && (err == NULL || dpdf_error_category(err) != s ||
                                dpdf_error_message(err)[0] == '\0')) {
        row_fail(r, "the error does not match the status");
    }
    dpdf_error_release(err);
}

static int ok(const row_t* r, dpdf_status s, dpdf_error_t** errp, const char* call)
{
    char msg[512];
    dpdf_error_t* err = errp ? *errp : NULL; /* NULL: a call without err */
    if (s == DPDF_OK) {
        return 1;
    }
    snprintf(msg, sizeof msg, "%s: %s: %s", call, status_name(s), err ? dpdf_error_message(err) : "");
    row_fail(r, msg);
    dpdf_error_release(err);
    return 0;
}

static void expect_near(const row_t* r, double got, double want, double tol)
{
    char msg[256];
    if (!(fabs(got - want) <= tol)) {
        snprintf(msg, sizeof msg, "%.6f, expected %.6f +- %g", got, want, tol);
        row_fail(r, msg);
    }
}

static int32_t table_kind(const char* name)
{
    if (strcmp(name, "char") == 0) return DPDF_TABLE_CHAR_CELLS;
    if (strcmp(name, "word") == 0) return DPDF_TABLE_WORD_CELLS;
    if (strcmp(name, "line") == 0) return DPDF_TABLE_LINE_CELLS;
    if (strcmp(name, "shapes") == 0) return DPDF_TABLE_SHAPES;
    return -1;
}

static void fixture_path(const row_t* r, char* out, size_t size)
{
    snprintf(out, size, "%s/%s", conformance_dir, r->file);
}

/* One document, parsed to the end of its run. */
typedef struct {
    dpdf_source_t* source;
    dpdf_parser_t* parser;
    dpdf_run_t* run;
    uint64_t doc;
    int64_t total;
    int npages;
    int32_t order[MAX_PAGES];
    dpdf_page_t* pages[MAX_PAGES + 1]; /* by 1-based page number */
} doc_t;

static void close_doc(doc_t* d)
{
    int i;
    for (i = 0; i <= MAX_PAGES; ++i) {
        dpdf_page_release(d->pages[i]);
    }
    dpdf_run_release(d->run);
    dpdf_parser_release(d->parser);
    dpdf_source_release(d->source);
    memset(d, 0, sizeof *d);
}

static int open_doc(const row_t* r, int32_t threads, bool renderable, doc_t* d)
{
    char path[2048];
    dpdf_error_t* err = NULL;
    memset(d, 0, sizeof *d);
    fixture_path(r, path, sizeof path);
    if (!ok(r, dpdf_source_from_file(path, NULL, &d->source, &err), &err, "source_from_file") ||
        !ok(r, dpdf_parser_create(threads, 4, renderable, &d->parser, &err), &err, "parser_create") ||
        !ok(r, dpdf_parser_load(d->parser, d->source, &d->doc, &err), &err, "parser_load") ||
        !ok(r, dpdf_run_create(d->parser, &d->run, &err), &err, "run_create") ||
        !ok(r, dpdf_run_total(d->run, &d->total), NULL, "run_total")) {
        close_doc(d);
        return 0;
    }
    for (;;) {
        int32_t state = 0, page_number = 0, number = 0;
        uint64_t doc = 0;
        dpdf_page_t* page = NULL;
        if (!ok(r, dpdf_run_next(d->run, &state, &doc, &page_number, &page, &err), &err, "run_next")) {
            close_doc(d);
            return 0;
        }
        if (state == DPDF_RUN_DONE) {
            return 1;
        }
        if (state != DPDF_RUN_PAGE || doc != d->doc || page_number < 1 || page_number > MAX_PAGES ||
            dpdf_page_number(page, &number) != DPDF_OK || number != page_number) {
            row_fail(r, "unexpected run result");
            dpdf_error_release(err);
            dpdf_page_release(page);
            close_doc(d);
            return 0;
        }
        d->order[d->npages++] = page_number;
        d->pages[page_number] = page;
    }
}

static dpdf_page_t* page_of(const row_t* r, doc_t* d, int index)
{
    int n = (int)r->argn[index];
    if (n < 1 || n > MAX_PAGES || d->pages[n] == NULL) {
        row_fail(r, "no such page");
        return NULL;
    }
    return d->pages[n];
}

static dpdf_table_t* table_of(const row_t* r, doc_t* d)
{
    dpdf_error_t* err = NULL;
    dpdf_table_t* table = NULL;
    dpdf_page_t* page = page_of(r, d, 0);
    if (page == NULL || !ok(r, dpdf_page_table(page, table_kind(r->args[1]), &table, &err), &err, "page_table")) {
        return NULL;
    }
    return table;
}

static int column_of(const row_t* r, const dpdf_table_t* table, const char* field, dpdf_column_t* col)
{
    dpdf_error_t* err = NULL;
    return ok(r, dpdf_table_column(table, field, col, &err), &err, "table_column");
}

static const void* row_at(const dpdf_column_t* col, int64_t i)
{
    return (const char*)col->data + i * col->stride;
}

/* ---- verbs -------------------------------------------------------------- */

static void run_row(const row_t* r)
{
    doc_t d;
    dpdf_error_t* err = NULL;
    const char* v = r->verb;

    if (strcmp(v, "abi_version") == 0) {
        if (dpdf_abi_version() != (uint32_t)r->expn[0] || DPDF_ABI_VERSION != dpdf_abi_version()) {
            row_fail(r, "abi version");
        }
        return;
    }
    if (strcmp(v, "log_level") == 0) {
        expect_status(r, dpdf_set_log_level((int32_t)r->argn[0], &err), &err);
        return;
    }
    if (strcmp(v, "resources_dir") == 0) {
        char path[2048];
        dpdf_parser_t* parser = NULL;
        if (strcmp(r->args[0], "late") == 0) {
            /* after a parser exists, even the right folder is refused */
            if (!ok(r, dpdf_parser_create(1, 1, false, &parser, &err), &err, "parser_create")) {
                return;
            }
            dpdf_parser_release(parser);
            snprintf(path, sizeof path, "%s", asset_dir);
        } else {
            snprintf(path, sizeof path, "%s/%s", conformance_dir, r->args[0]);
        }
        expect_status(r, dpdf_set_resources_dir(path, &err), &err);
        return;
    }
    if (strcmp(v, "parser_create") == 0) {
        dpdf_parser_t* parser = NULL;
        dpdf_status s = dpdf_parser_create((int32_t)r->argn[0], (int32_t)r->argn[1], false, &parser, &err);
        if ((s == DPDF_OK) != (parser != NULL)) {
            row_fail(r, "out handle does not match the status");
        }
        dpdf_parser_release(parser);
        expect_status(r, s, &err);
        return;
    }
    if (strcmp(v, "load_error") == 0) {
        char path[2048];
        dpdf_source_t* source = NULL;
        dpdf_parser_t* parser = NULL;
        uint64_t doc = 0;
        fixture_path(r, path, sizeof path);
        if (ok(r, dpdf_source_from_file(path, NULL, &source, &err), &err, "source_from_file") &&
            ok(r, dpdf_parser_create(1, 1, false, &parser, &err), &err, "parser_create")) {
            expect_status(r, dpdf_parser_load(parser, source, &doc, &err), &err);
        }
        dpdf_parser_release(parser);
        dpdf_source_release(source);
        return;
    }
    if (strcmp(v, "page_count") == 0) {
        char path[2048];
        dpdf_source_t* source = NULL;
        dpdf_parser_t* parser = NULL;
        uint64_t doc = 0;
        int32_t count = 0;
        fixture_path(r, path, sizeof path);
        if (ok(r, dpdf_source_from_file(path, NULL, &source, &err), &err, "source_from_file") &&
            ok(r, dpdf_parser_create(1, 1, false, &parser, &err), &err, "parser_create") &&
            ok(r, dpdf_parser_load(parser, source, &doc, &err), &err, "parser_load") &&
            ok(r, dpdf_parser_page_count(parser, doc, &count, &err), &err, "page_count")) {
            expect_near(r, count, r->expn[0], 0);
        }
        dpdf_parser_release(parser);
        dpdf_source_release(source);
        return;
    }
    if (strcmp(v, "source_bytes") == 0) {
        /* from_bytes copies: the caller's buffer may go before the load */
        char path[2048];
        static char buffer[1 << 16];
        size_t size;
        FILE* f;
        dpdf_source_t* source = NULL;
        dpdf_parser_t* parser = NULL;
        uint64_t doc = 0;
        int32_t count = 0;
        fixture_path(r, path, sizeof path);
        f = fopen(path, "rb");
        if (f == NULL) {
            row_fail(r, "cannot open the fixture");
            return;
        }
        size = fread(buffer, 1, sizeof buffer, f);
        fclose(f);
        if (ok(r, dpdf_source_from_bytes(buffer, size, NULL, &source, &err), &err, "source_from_bytes")) {
            memset(buffer, 0, size);
            if (ok(r, dpdf_parser_create(1, 1, false, &parser, &err), &err, "parser_create") &&
                ok(r, dpdf_parser_load(parser, source, &doc, &err), &err, "parser_load") &&
                ok(r, dpdf_parser_page_count(parser, doc, &count, &err), &err, "page_count")) {
                expect_near(r, count, r->expn[0], 0);
            }
        }
        dpdf_parser_release(parser);
        dpdf_source_release(source);
        return;
    }

    /* the verbs below read a fully parsed document */
    {
        int32_t threads = (strcmp(v, "run_order") == 0) ? (int32_t)r->argn[0] : 2;
        bool renderable = strcmp(v, "render_unrenderable") != 0;
        if (!open_doc(r, threads, renderable, &d)) {
            return;
        }
    }

    if (strcmp(v, "run_total") == 0) {
        expect_near(r, (double)d.total, r->expn[0], 0);
    } else if (strcmp(v, "run_order") == 0) {
        int i;
        if (d.npages != r->nexp) {
            row_fail(r, "page count of the run");
        }
        for (i = 0; i < d.npages && i < r->nexp; ++i) {
            expect_near(r, d.order[i], r->expn[i], 0);
        }
    } else if (strcmp(v, "rows") == 0) {
        dpdf_table_t* table = table_of(r, &d);
        int64_t n = -1;
        if (table && ok(r, dpdf_table_row_count(table, &n), NULL, "row_count")) {
            expect_near(r, (double)n, r->expn[0], 0);
        }
        dpdf_table_release(table);
    } else if (strcmp(v, "text") == 0) {
        dpdf_table_t* table = table_of(r, &d);
        dpdf_column_t col;
        int64_t i = (int64_t)r->argn[2];
        if (table && column_of(r, table, "text", &col)) {
            const dpdf_span_t* span = (const dpdf_span_t*)row_at(&col, i);
            if (col.dtype != DPDF_DTYPE_SPAN_UTF8 || i >= col.length ||
                span->length != (int64_t)strlen(r->exp_raw) ||
                memcmp(span->data, r->exp_raw, (size_t)span->length) != 0) {
                row_fail(r, "text");
            }
        }
        dpdf_table_release(table);
    } else if (strcmp(v, "f64") == 0 || strcmp(v, "i32") == 0 || strcmp(v, "u8") == 0) {
        dpdf_table_t* table = table_of(r, &d);
        dpdf_column_t col;
        int64_t i = (int64_t)r->argn[2];
        if (table && column_of(r, table, r->args[3], &col)) {
            if (i >= col.length) {
                row_fail(r, "row out of range");
            } else if (strcmp(v, "f64") == 0 && col.dtype == DPDF_DTYPE_F64) {
                expect_near(r, *(const double*)row_at(&col, i), r->expn[0], r->tol);
            } else if (strcmp(v, "i32") == 0 && col.dtype == DPDF_DTYPE_I32) {
                expect_near(r, *(const int32_t*)row_at(&col, i), r->expn[0], 0);
            } else if (strcmp(v, "u8") == 0 && col.dtype == DPDF_DTYPE_U8) {
                expect_near(r, *(const uint8_t*)row_at(&col, i), r->expn[0], 0);
            } else {
                row_fail(r, "dtype");
            }
        }
        dpdf_table_release(table);
    } else if (strcmp(v, "column") == 0) {
        /* every row of a multi-row f64 column through its stride */
        dpdf_table_t* table = table_of(r, &d);
        dpdf_column_t col;
        if (table && column_of(r, table, r->args[2], &col)) {
            int64_t i;
            if (col.dtype != DPDF_DTYPE_F64 || col.length != r->nexp || col.length < 2 ||
                col.stride <= (int64_t)sizeof(double) || col.stride % (int64_t)sizeof(double) != 0) {
                row_fail(r, "not a multi-row, non-unit-stride f64 column");
            } else {
                for (i = 0; i < col.length; ++i) {
                    expect_near(r, *(const double*)row_at(&col, i), r->expn[i], r->tol);
                }
            }
        }
        dpdf_table_release(table);
    } else if (strcmp(v, "points") == 0) {
        dpdf_table_t* table = table_of(r, &d);
        dpdf_column_t col;
        int64_t i = (int64_t)r->argn[2];
        if (table && column_of(r, table, r->args[3], &col)) {
            const dpdf_span_t* span = (const dpdf_span_t*)row_at(&col, i);
            int64_t k;
            if (col.dtype != DPDF_DTYPE_SPAN_F64 || i >= col.length || span->length != r->nexp) {
                row_fail(r, "point list");
            } else {
                for (k = 0; k < span->length; ++k) {
                    expect_near(r, ((const double*)span->data)[k], r->expn[k], r->tol);
                }
            }
        }
        dpdf_table_release(table);
    } else if (strcmp(v, "bad_field") == 0) {
        dpdf_table_t* table = table_of(r, &d);
        dpdf_column_t col;
        if (table) {
            expect_status(r, dpdf_table_column(table, r->args[2], &col, &err), &err);
        }
        dpdf_table_release(table);
    } else if (strcmp(v, "intersects") == 0) {
        dpdf_page_t* page = page_of(r, &d, 0);
        uint32_t mask = strcmp(r->args[1], "chars") == 0    ? DPDF_CONTENT_CHARS
                        : strcmp(r->args[1], "shapes") == 0 ? DPDF_CONTENT_SHAPES
                        : strcmp(r->args[1], "bitmaps") == 0 ? DPDF_CONTENT_BITMAPS
                                                            : 0u;
        bool hit = false;
        if (page && ok(r, dpdf_page_intersects(page, r->argn[2], r->argn[3], r->argn[4], r->argn[5], mask,
                                               &hit, &err), &err, "intersects")) {
            expect_near(r, hit ? 1 : 0, r->expn[0], 0);
        }
    } else if (strcmp(v, "render") == 0 || strcmp(v, "pixel") == 0) {
        dpdf_page_t* page = page_of(r, &d, 0);
        dpdf_image_t* image = NULL;
        if (page && ok(r, dpdf_page_render(page, r->argn[1], &image, &err), &err, "render")) {
            int32_t w = 0, h = 0, format = 0;
            int64_t stride = 0;
            const uint8_t* px = NULL;
            size_t size = 0;
            dpdf_image_info(image, &w, &h, &stride, &format);
            dpdf_image_pixels(image, &px, &size);
            if (format != DPDF_PIXEL_RGBA8 || size != (size_t)(stride * h)) {
                row_fail(r, "image layout");
            } else if (v[0] == 'r') {
                expect_near(r, w, r->expn[0], 0);
                expect_near(r, h, r->expn[1], 0);
                expect_near(r, (double)stride, r->expn[2], 0);
            } else {
                int x = (int)r->argn[2], y = (int)r->argn[3], c;
                if (x < 0 || y < 0 || x >= w || y >= h) {
                    row_fail(r, "pixel out of range");
                } else {
                    for (c = 0; c < 4; ++c) {
                        expect_near(r, px[y * stride + x * 4 + c], r->expn[c], r->tol);
                    }
                }
            }
        }
        dpdf_image_release(image);
    } else if (strcmp(v, "render_unrenderable") == 0) {
        dpdf_page_t* page = page_of(r, &d, 0);
        dpdf_image_t* image = NULL;
        bool renderable = true;
        if (page) {
            if (dpdf_page_is_renderable(page, &renderable) != DPDF_OK || renderable) {
                row_fail(r, "is_renderable");
            }
            expect_status(r, dpdf_page_render(page, r->argn[1], &image, &err), &err);
        }
        dpdf_image_release(image);
    } else if (strcmp(v, "view_after_release") == 0) {
        /* the column stays valid while its table is retained, after everything else is gone */
        dpdf_table_t* table = table_of(r, &d);
        dpdf_column_t col, text;
        if (table && column_of(r, table, r->args[2], &col) && column_of(r, table, "text", &text)) {
            const dpdf_span_t* span;
            close_doc(&d);
            span = (const dpdf_span_t*)row_at(&text, 0);
            expect_near(r, *(const double*)row_at(&col, 0), r->expn[0], r->tol);
            if (span->length != (int64_t)strlen(r->exp[1]) ||
                memcmp(span->data, r->exp[1], (size_t)span->length) != 0) {
                row_fail(r, "text after release");
            }
        }
        dpdf_table_release(table);
    } else {
        row_fail(r, "unknown verb");
    }
    close_doc(&d);
}

int main(int argc, char** argv)
{
    char fixture[2048];
    char saved_locale[256] = "";
    dpdf_error_t* err = NULL;
    int i;

    if (argc < 3) {
        fprintf(stderr, "usage: c_consumer <conformance dir> <asset dir> [locale]\n");
        return 2;
    }
    snprintf(conformance_dir, sizeof conformance_dir, "%s", argv[1]);
    snprintf(asset_dir, sizeof asset_dir, "%s", argv[2]);
    snprintf(fixture, sizeof fixture, "%s/slice.tsv", conformance_dir);
    if (!read_fixture(fixture)) {
        return 1;
    }

    if (argc > 3 && strcmp(argv[3], "locale") == 0) {
        const char* name = setlocale(LC_ALL, "");
        if (name == NULL || strcmp(localeconv()->decimal_point, ",") != 0) {
            fprintf(stderr, "no comma-decimal locale in the environment; skipping\n");
            return 77;
        }
        snprintf(saved_locale, sizeof saved_locale, "%s", name);
    }

    if (dpdf_set_log_level(DPDF_LOG_FATAL, &err) != DPDF_OK ||
        dpdf_set_resources_dir(asset_dir, &err) != DPDF_OK) {
        fprintf(stderr, "setup failed: %s\n", err ? dpdf_error_message(err) : "");
        dpdf_error_release(err);
        return 1;
    }

    for (i = 0; i < nrows; ++i) {
        run_row(&rows[i]);
    }

    if (saved_locale[0] != '\0' && strcmp(setlocale(LC_ALL, NULL), saved_locale) != 0) {
        fprintf(stderr, "FAIL: the locale changed to %s\n", setlocale(LC_ALL, NULL));
        ++failures;
    }
    printf("%d rows, %d failures%s\n", nrows, failures, saved_locale[0] ? " (comma-decimal locale)" : "");
    return failures == 0 ? 0 : 1;
}
