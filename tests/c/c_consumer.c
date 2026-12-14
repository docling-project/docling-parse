/* SPDX-License-Identifier: MIT */

/* Plain-C consumer of the C ABI (plan §9.1): C99, include/ only, linked
 * against the shared library. Runs every row of <conformance>/slice.tsv, docinfo.tsv and
 * editor.tsv (4e.1: each of its rows reads the document through a dpdf_editor_t).
 *
 *   c_consumer <conformance dir> <asset dir> [locale]
 *
 * The assets come only through dpdf_set_resources_dir. With "locale" the rows
 * run under the environment's locale (ctest sets a comma-decimal one); the
 * fixture is read before, and the locale must be unchanged after (rule 5). */

#include <docling_pdf.h>
#include "../../src/capi/docling_pdf_private.h" /* render_export_case only (5b.1, L158) */

#include <ctype.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ROWS 1536
#define MAX_TOKENS 32
#define TOKEN_LEN 128
#define EXP_LEN 512 /* the expected field unsplit (4f.2: a get_fields entry) */
#define MAX_PAGES 8
#define MAX_RESULTS 32
#define MAX_EDITS 4
#define EDIT_TOKEN_LEN TOKEN_LEN /* 4f.1: an x+HEX XMP packet; 4f.2: a JSON token */

/* An edit of editor.tsv (4e.2): the op and its args, as the edit verb's args or a do=op:arg:... option. */
typedef struct {
    int n;
    char tok[MAX_TOKENS][EDIT_TOKEN_LEN];
    double num[MAX_TOKENS]; /* parsed before any setlocale */
} edit_t;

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
    char exp_raw[EXP_LEN]; /* the expected field unsplit, for text with spaces */
    double tol;
    int nopts; /* decode options: the name=value args, taken out of args */
    char opts[MAX_TOKENS][TOKEN_LEN];
    double optn[MAX_TOKENS]; /* their values as numbers, parsed before any setlocale */
    double optv[MAX_TOKENS][4]; /* a value a:b:c:d (crop, color_widgets) as numbers */
    int editor; /* a row of editor.tsv (4e.1): the document is read through a dpdf_editor_t */
    int nedits; /* the do= options (4e.2): edits applied after the open, in order */
    edit_t edits[MAX_EDITS];
    int has_then; /* the then= option (4e.2b, the view verb): an edit after the view is taken */
    edit_t then;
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

/* Moves the name=value args into opts (4b.2: a request's decode options on any verb). */
static void take_options(row_t* r)
{
    int i, n = 0;
    for (i = 0; i < r->nargs; ++i) {
        const char* eq = strchr(r->args[i], '=');
        int is_then = strncmp(r->args[i], "then=", 5) == 0;
        if (eq != NULL && (is_then || (strncmp(r->args[i], "do=", 3) == 0 && r->nedits < MAX_EDITS))) {
            edit_t* e = is_then ? &r->then : &r->edits[r->nedits++];
            r->has_then |= is_then;
            char value[TOKEN_LEN];
            char* tok;
            copy_token(value, eq + 1);
            for (tok = strtok(value, ":"); tok != NULL && e->n < MAX_TOKENS; tok = strtok(NULL, ":")) {
                snprintf(e->tok[e->n], EDIT_TOKEN_LEN, "%s", tok);
                e->num[e->n++] = strtod(tok, NULL);
            }
        } else if (eq != NULL) {
            const char* p = eq + 1;
            int k;
            copy_token(r->opts[r->nopts], r->args[i]);
            for (k = 0; k < 4; ++k) {
                char* end;
                r->optv[r->nopts][k] = strtod(p, &end);
                p = *end == ':' ? end + 1 : end;
            }
            r->optn[r->nopts++] = strtod(eq + 1, NULL);
        } else {
            if (n != i) {
                memcpy(r->args[n], r->args[i], TOKEN_LEN);
                r->argn[n] = r->argn[i];
            }
            ++n;
        }
    }
    r->nargs = n;
}

static int read_fixture(const char* path, int editor)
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
        if (strlen(fields[3]) >= EXP_LEN) { /* never cut silently: the row would check a prefix */
            fprintf(stderr, "%s:%d: the expected field is longer than %d bytes\n", path, lineno, EXP_LEN - 1);
            fclose(f);
            return 0;
        }
        r = &rows[nrows++];
        memset(r, 0, sizeof *r);
        r->line = lineno;
        r->editor = editor;
        copy_token(r->file, fields[0]);
        copy_token(r->verb, fields[1]);
        snprintf(r->exp_raw, sizeof r->exp_raw, "%s", fields[3]);
        r->nargs = split(fields[2], r->args, r->argn);
        take_options(r);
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
    case DPDF_ERR_OVER_LIMIT: return "over_limit";
    case DPDF_ERR_INVALID_EDIT: return "invalid_edit";
    case DPDF_ERR_STALE_HANDLE: return "stale_handle";
    case DPDF_ERR_WRITE: return "write";
    case DPDF_ERR_INVALID_ARGUMENT: return "invalid_argument";
    case DPDF_ERR_MISSING_CONTENT: return "missing_content";
    case DPDF_ERR_CLOSED: return "closed";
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
    if (isnan(want) ? !isnan(got) : !(fabs(got - want) <= tol)) { /* an expected nan matches a NaN */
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
    if (strcmp(name, "images") == 0) return DPDF_TABLE_IMAGES;
    if (strcmp(name, "widgets") == 0) return DPDF_TABLE_WIDGETS;
    if (strcmp(name, "hyperlinks") == 0) return DPDF_TABLE_HYPERLINKS;
    if (strcmp(name, "annotations") == 0) return DPDF_TABLE_ANNOTATIONS;
    if (strcmp(name, "timings") == 0) return DPDF_TABLE_TIMINGS;
    if (strcmp(name, "outline") == 0) return DPDF_TABLE_OUTLINE;
    if (strcmp(name, "info") == 0) return DPDF_TABLE_INFO;
    if (strcmp(name, "named_destinations") == 0) return DPDF_TABLE_NAMED_DESTINATIONS;
    if (strcmp(name, "open_destination") == 0) return DPDF_TABLE_OPEN_DESTINATION;
    if (strcmp(name, "attachments") == 0) return DPDF_TABLE_ATTACHMENTS;
    if (strcmp(name, "scripts") == 0) return DPDF_TABLE_SCRIPTS;
    return -1;
}

/* Is `s` a status name (an expected outcome rather than a value)? */
static int is_status_name(const char* s)
{
    dpdf_status codes[] = {DPDF_OK, DPDF_ERR_INVALID_ARGUMENT, DPDF_ERR_MISSING_CONTENT, DPDF_ERR_STALE_HANDLE,
                           DPDF_ERR_INTERNAL};
    size_t i;
    for (i = 0; i < sizeof codes / sizeof codes[0]; ++i) {
        if (strcmp(s, status_name(codes[i])) == 0) {
            return 1;
        }
    }
    return 0;
}

/* The render options (4c.1): name=value args that go to a render config, not to the request. */
static const char* const render_options[] = {
    "canvas_width",     "canvas_height",       "crop",          "format",
    "render_text",      "render_shapes",       "render_shadings", "render_non_rect_clip_masks",
    "render_soft_masks", "min_stroke_width",   "resolve_fonts", "use_embedded_fonts",
    "font_similarity_cutoff", "fit_glyph_bbox_to_target", "draw_text_bbox", "draw_text_basepoint",
    "display_widgets",  "color_widgets",       "glyph_bbox_cache_capacity"};

static int option_is(const char* opt, const char* name)
{
    size_t n = strlen(name);
    return strncmp(opt, name, n) == 0 && opt[n] == '=';
}

static int is_render_option(const char* opt)
{
    size_t i;
    for (i = 0; i < sizeof render_options / sizeof render_options[0]; ++i) {
        if (option_is(opt, render_options[i])) {
            return 1;
        }
    }
    return 0;
}

static int has_render_options(const row_t* r)
{
    int i;
    for (i = 0; i < r->nopts; ++i) {
        if (is_render_option(r->opts[i])) {
            return 1;
        }
    }
    return 0;
}

/* The editor options (4e.1): name=value args of editor.tsv that go to the editor's open, not to the
   request. edited=1: set_output_options(1, preserve, 0) after the open, which makes it edit mode. */
static const char* const editor_options[] = {"strict", "read_only", "preserve_page_labels", "edited", "password",
                                             "do"};

static int is_editor_option(const char* opt)
{
    size_t i;
    for (i = 0; i < sizeof editor_options / sizeof editor_options[0]; ++i) {
        if (option_is(opt, editor_options[i])) {
            return 1;
        }
    }
    return 0;
}

/* The parser option of a run row (5c part 1): it goes to dpdf_parser_create, not to the request. */
#define RELEASE_OPTION "release_native_memory_every_n_pages"

/* The value of editor option `name`, NULL when the row has none. */
static const char* editor_option(const row_t* r, const char* name)
{
    int i;
    for (i = 0; i < r->nopts; ++i) {
        if (option_is(r->opts[i], name)) {
            return strchr(r->opts[i], '=') + 1;
        }
    }
    return NULL;
}

static bool editor_flag(const row_t* r, const char* name, bool fallback)
{
    const char* value = editor_option(r, name);
    return value ? strcmp(value, "0") != 0 : fallback;
}

/* L338: what the system qpdf 11 cannot process is not tested against it. It recovers no file without a
   trailer (damaged_page.pdf, as B30) and has no page-tree /Resources repair warning, so a strict open of
   docinfo_damaged.pdf passes. The same condition as the Python and C++ runners. */
static bool qpdf11_cannot(const row_t* r)
{
    const char* qpdf = getenv("DOCLING_PDF_TEST_SYSTEM_QPDF");
    bool strict = editor_flag(r, "strict", false);
    return qpdf != NULL && strcmp(qpdf, "11") == 0 &&
           ((strcmp(r->file, "damaged_page.pdf") == 0 && !strict) ||
            (strcmp(r->file, "docinfo_damaged.pdf") == 0 && strict));
}

/* The row's DPDF_EDITOR_* flags (strict=, read_only=, preserve_page_labels=). */
static uint32_t editor_flags(const row_t* r)
{
    return (editor_flag(r, "strict", false) ? DPDF_EDITOR_STRICT : 0u) |
           (editor_flag(r, "read_only", false) ? DPDF_EDITOR_READ_ONLY : 0u) |
           (editor_flag(r, "preserve_page_labels", true) ? DPDF_EDITOR_PRESERVE_PAGE_LABELS : 0u);
}

/* A render config of the row's render options, scale args[scale_arg] unless it is "-" (or
   scale_arg < 0); the first failing status (*out NULL then). */
static dpdf_status make_render_config(const row_t* r, int scale_arg, dpdf_render_config_t** out,
                                      dpdf_error_t** err)
{
    int i, canvas = 0;
    int32_t width = 0, height = 0;
    dpdf_status s = dpdf_render_config_create(out, err);
    if (s == DPDF_OK && scale_arg >= 0 && strcmp(r->args[scale_arg], "-") != 0) {
        s = dpdf_render_config_set_scale(*out, r->argn[scale_arg], err);
    }
    for (i = 0; i < r->nopts && s == DPDF_OK; ++i) {
        const char* o = r->opts[i];
        const double* v = r->optv[i];
        bool on = v[0] != 0;
#define DPDF_RFLAG(option) else if (option_is(o, #option)) s = dpdf_render_config_set_##option(*out, on, err)
        if (!is_render_option(o)) {
        } else if (option_is(o, "canvas_width")) {
            width = (int32_t)v[0];
            canvas = 1;
        } else if (option_is(o, "canvas_height")) {
            height = (int32_t)v[0];
            canvas = 1;
        } else if (option_is(o, "crop")) {
            s = dpdf_render_config_set_crop(*out, v[0], v[1], v[2], v[3], err);
        } else if (option_is(o, "format")) {
            s = dpdf_render_config_set_format(*out, (int32_t)v[0], err);
        } else if (option_is(o, "min_stroke_width")) {
            s = dpdf_render_config_set_min_stroke_width(*out, v[0], err);
        } else if (option_is(o, "font_similarity_cutoff")) {
            s = dpdf_render_config_set_font_similarity_cutoff(*out, v[0], err);
        } else if (option_is(o, "color_widgets")) {
            s = dpdf_render_config_set_color_widgets(*out, (int32_t)v[0], (int32_t)v[1], (int32_t)v[2], err);
        } else if (option_is(o, "glyph_bbox_cache_capacity")) {
            s = dpdf_render_config_set_glyph_bbox_cache_capacity(*out, (int64_t)v[0], err);
        }
        DPDF_RFLAG(render_text);
        DPDF_RFLAG(render_shapes);
        DPDF_RFLAG(render_shadings);
        DPDF_RFLAG(render_non_rect_clip_masks);
        DPDF_RFLAG(render_soft_masks);
        DPDF_RFLAG(resolve_fonts);
        DPDF_RFLAG(use_embedded_fonts);
        DPDF_RFLAG(fit_glyph_bbox_to_target);
        DPDF_RFLAG(draw_text_bbox);
        DPDF_RFLAG(draw_text_basepoint);
        DPDF_RFLAG(display_widgets);
#undef DPDF_RFLAG
    }
    if (s == DPDF_OK && canvas) {
        s = dpdf_render_config_set_canvas_size(*out, width, height, err);
    }
    if (s != DPDF_OK) {
        dpdf_render_config_release(*out);
        *out = NULL;
    }
    return s;
}

/* The row's decode options on `request`; the first failing status. */
static dpdf_status apply_options(const row_t* r, dpdf_request_t* request, dpdf_error_t** err)
{
    static const char* const boxes[] = {"media", "crop", "bleed", "trim", "art"};
    dpdf_status s = DPDF_OK;
    int i, b;
    for (i = 0; i < r->nopts && s == DPDF_OK; ++i) {
        char name[TOKEN_LEN];
        const char* value = strchr(r->opts[i], '=') + 1;
        bool on = r->optn[i] != 0;
        copy_token(name, r->opts[i]);
        name[value - 1 - r->opts[i]] = '\0';
        if (is_render_option(r->opts[i]) || is_editor_option(r->opts[i]) || option_is(r->opts[i], RELEASE_OPTION)) {
            continue;
        }
#define DPDF_FLAG(option) else if (strcmp(name, #option) == 0) s = dpdf_request_set_##option(request, on, err)
        if (0) {
        }
        DPDF_FLAG(renderable);
        DPDF_FLAG(keep_shapes);
        DPDF_FLAG(keep_bitmaps);
        DPDF_FLAG(keep_clips);
        DPDF_FLAG(keep_char_cells);
        DPDF_FLAG(create_word_cells);
        DPDF_FLAG(create_line_cells);
        DPDF_FLAG(keep_glyphs);
        DPDF_FLAG(char_normalization);
        DPDF_FLAG(apply_actual_text);
        DPDF_FLAG(detect_occluded_text);
        DPDF_FLAG(remove_duplicate_cells);
        DPDF_FLAG(keep_image_bytes);
#undef DPDF_FLAG
        else if (strcmp(name, "page_boundary") == 0) {
            int32_t box = 0;
            for (b = 0; b < 5; ++b) {
                if (strcmp(value, boxes[b]) == 0) {
                    box = b + DPDF_BOX_MEDIA;
                }
            }
            s = dpdf_request_set_page_boundary(request, box, err);
        } else if (strcmp(name, "min_visible_clip_extent") == 0) {
            s = dpdf_request_set_min_visible_clip_extent(request, r->optn[i], err);
        } else if (strcmp(name, "max_num_lines") == 0) {
            s = dpdf_request_set_max_num_lines(request, (int32_t)r->optn[i], err);
        } else if (strcmp(name, "max_num_bitmaps") == 0) {
            s = dpdf_request_set_max_num_bitmaps(request, (int32_t)r->optn[i], err);
        } else {
            row_fail(r, "unknown option");
        }
    }
    return s;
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
    dpdf_editor_t* editor; /* an editor row: the pages are the editor's, no parser or run */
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
    dpdf_editor_release(d->editor);
    dpdf_source_release(d->source);
    memset(d, 0, sizeof *d);
}

/* A run of one request for every page of `doc`. */
static int start_all(const row_t* r, dpdf_parser_t* parser, uint64_t doc, bool renderable,
                     const dpdf_render_config_t* eager, dpdf_run_t** run)
{
    dpdf_error_t* err = NULL;
    dpdf_request_t* request = NULL;
    int started = ok(r, dpdf_request_create(doc, &request, &err), &err, "request_create") &&
                  ok(r, dpdf_request_set_renderable(request, renderable, &err), &err, "set_renderable") &&
                  ok(r, apply_options(r, request, &err), &err, "options") &&
                  ok(r, dpdf_request_set_eager_render(request, eager, &err), &err, "set_eager_render") &&
                  ok(r, dpdf_run_create(parser, (const dpdf_request_t* const*)&request, 1, run, &err), &err,
                     "run_create");
    dpdf_request_release(request);
    return started;
}

/* Token i of `e`, NULL for "-" (Python's None); _ in it is a space. */
static const char* edit_text(const edit_t* e, int i, char* buf, size_t size)
{
    char* c;
    if (i >= e->n || strcmp(e->tok[i], "-") == 0) {
        return NULL;
    }
    snprintf(buf, size, "%s", e->tok[i]);
    for (c = buf; *c; ++c) {
        *c = *c == '_' ? ' ' : *c;
    }
    return buf;
}

/* A source page view (4e.2c): file "self" is page page_no of `ed`, else of another editor on the fixture, released
   at once (the view keeps it); "!file": that editor's page list then changes (a blank page before page 1), so
   the view is stale. */
static dpdf_status source_view(dpdf_editor_t* ed, const char* file, int32_t page_no, dpdf_page_view_t** view,
                               dpdf_error_t** err)
{
    char path[2048];
    dpdf_source_t* source = NULL;
    dpdf_editor_t* other = NULL;
    dpdf_page_view_t* blank = NULL;
    int stale = file[0] == '!';
    dpdf_status s;
    if (strcmp(file, "self") == 0) {
        return dpdf_editor_get_page(ed, page_no, view, err);
    }
    snprintf(path, sizeof path, "%s/%s", conformance_dir, file + stale);
    s = dpdf_source_from_file(path, 0, NULL, 0, &source, err);
    if (s == DPDF_OK) {
        s = dpdf_editor_open(source, DPDF_EDITOR_PRESERVE_PAGE_LABELS, &other, err);
    }
    if (s == DPDF_OK) {
        s = dpdf_editor_get_page(other, page_no, view, err);
    }
    if (s == DPDF_OK && stale) {
        s = dpdf_editor_insert_blank_page(other, 1, 10, 10, &blank, err);
    }
    dpdf_page_view_release(blank);
    dpdf_editor_release(other);
    dpdf_source_release(source);
    return s;
}

/* A password token (4f.1): plain text (_ a space), t+HEX (text given by its UTF-8 bytes) or x+HEX (bytes);
   *kind 0 for plain text, whose bytes buf then holds too. Returns the byte count written to buf. */
static size_t password_token(const char* token, int32_t* kind, uint8_t* buf, size_t size)
{
    size_t n = 0;
    *kind = 0;
    if ((token[0] == 't' || token[0] == 'x') && token[1] == '+') {
        unsigned value = 0;
        *kind = token[0] == 't' ? DPDF_PASSWORD_TEXT : DPDF_PASSWORD_BYTES;
        for (token += 2; token[0] && token[1] && n < size && sscanf(token, "%2x", &value) == 1; token += 2) {
            buf[n++] = (uint8_t)value;
        }
        return n;
    }
    for (; token[n] && n < size; ++n) {
        buf[n] = (uint8_t)(token[n] == '_' ? ' ' : token[n]);
    }
    return n;
}

/* A source of the file at `path`, or of data[size] when path is NULL, with the password token (NULL or "-":
   none; plain text as DPDF_PASSWORD_TEXT). */
static dpdf_status token_source(const char* path, const uint8_t* data, size_t size, const char* token,
                                dpdf_source_t** source, dpdf_error_t** err)
{
    uint8_t buf[256];
    int32_t kind = 0;
    size_t n;
    if (token != NULL && strcmp(token, "-") == 0) {
        token = NULL;
    }
    n = token ? password_token(token, &kind, buf, sizeof buf) : 0;
    if (kind == 0) {
        kind = DPDF_PASSWORD_TEXT;
    }
    if (path == NULL) {
        return dpdf_source_from_bytes(data, size, kind, token ? buf : NULL, n, source, err);
    }
    return dpdf_source_from_file(path, kind, token ? buf : NULL, n, source, err);
}

/* A JSON token (4f.2): JSON text with ; for a comma, ~ for a colon and _ for a space (the TSV splits on spaces and
   commas, do= on colons, and a = makes an option); \u escapes give those characters. */
static const char* json_token(const char* token, char* buf, size_t size)
{
    size_t n = 0;
    for (; token[n] && n + 1 < size; ++n) {
        char c = token[n];
        buf[n] = c == ';' ? ',' : c == '~' ? ':' : c == '_' ? ' ' : c;
    }
    buf[n] = '\0';
    return buf;
}

/* A decimal number without the C locale (the rows may run under a comma-decimal one): [-]digits[.digits]. */
static double c_number(const char* t)
{
    double value = 0, scale = 1;
    int negative = *t == '-';
    t += negative;
    for (; *t >= '0' && *t <= '9'; ++t) {
        value = value * 10 + (*t - '0');
    }
    if (*t == '.') {
        for (++t; *t >= '0' && *t <= '9'; ++t) {
            value += (*t - '0') * (scale /= 10);
        }
    }
    return negative ? -value : value;
}

/* A list token (4f.2): items separated by '/', "-" none given (*count 0, returns 0), "none" Python's None (returns
   -1); else the item count. Numbers into nums, texts (in place, _ already a space) into items. */
static int list_token(char* token, double* nums, const char** items, int max)
{
    int n = 0;
    char* c;
    if (token == NULL) {
        return 0;
    }
    if (strcmp(token, "none") == 0) {
        return -1;
    }
    for (c = token; n < max; ++n) {
        char* end = strchr(c, '/');
        if (end) {
            *end = '\0';
        }
        if (nums) {
            nums[n] = c_number(c);
        }
        if (items) {
            items[n] = c;
        }
        if (!end) {
            return n + 1;
        }
        c = end + 1;
    }
    return n;
}

/* A value-set token (Q84) as its C number: names[i] is first + i (fold: in any case); "-" (NULL) is none (0);
   "#n" is the number n as given, to pass a number outside the set; another token is -1, outside every set. */
static int32_t set_value(const char* token, const char* const* names, int count, int32_t first, int fold)
{
    int i;
    size_t k;
    if (token == NULL) {
        return 0;
    }
    if (token[0] == '#') {
        return (int32_t)atoi(token + 1);
    }
    for (i = 0; i < count; ++i) {
        for (k = 0; token[k] != '\0' && names[i][k] != '\0'; ++k) {
            if ((fold ? tolower((unsigned char)token[k]) : token[k]) != names[i][k]) {
                break;
            }
        }
        if (token[k] == '\0' && names[i][k] == '\0') {
            return first + i;
        }
    }
    return -1;
}

static const char* const box_names[] = {"media", "crop", "bleed", "trim", "art"};
static const char* const layout_names[] = {"/SinglePage", "/OneColumn", "/TwoColumnLeft", "/TwoColumnRight",
                                           "/TwoPageLeft", "/TwoPageRight"};
static const char* const mode_names[] = {"/UseNone", "/UseOutlines", "/UseThumbs", "/FullScreen", "/UseOC",
                                         "/UseAttachments"};
static const char* const label_style_names[] = {"/D", "/R", "/r", "/A", "/a"};
static const char* const object_streams_names[] = {"preserve", "generate", "disable"};
static const char* const page_size_names[] = {"a3", "a4", "a5", "letter", "legal"};
static const char* const colorspace_names[] = {"gray", "rgb", "cmyk"};
static const char* const font_names[] = {"Helvetica", "Helvetica-Bold", "Helvetica-Oblique", "Helvetica-BoldOblique",
                                         "Times-Roman", "Times-Bold", "Times-Italic", "Times-BoldItalic", "Courier",
                                         "Courier-Bold", "Courier-Oblique", "Courier-BoldOblique"};
#define SET_VALUE(token, names, first) set_value(token, names, (int)(sizeof names / sizeof names[0]), first, 0)

/* A picture token (4f.2 (c)): w/h/colorspace/fill/jpeg/invert/alpha/dpix/dpiy/rotate; the samples (16 bytes of a
   JPEG's, else w x h x components) and the alpha ("-": none) are each one repeated byte; dpi "-": none. */
static void picture_token(char* token, dpdf_picture_t* p, uint8_t* samples, size_t size, uint8_t* alpha,
                          size_t alpha_size, double* dpi)
{
    const char* f[10] = {NULL};
    size_t n, components;
    list_token(token, NULL, f, 10);
    memset(p, 0, sizeof *p);
    p->struct_size = sizeof *p;
    p->width = atoi(f[0]);
    p->height = atoi(f[1]);
    p->colorspace = SET_VALUE(f[2], colorspace_names, DPDF_COLORSPACE_GRAY);
    components = strcmp(f[2], "gray") == 0 ? 1 : strcmp(f[2], "cmyk") == 0 ? 4 : 3;
    p->is_jpeg = atoi(f[4]) != 0;
    p->invert = atoi(f[5]) != 0;
    n = p->is_jpeg ? 16 : (size_t)(p->width > 0 ? p->width : 0) * (size_t)(p->height > 0 ? p->height : 0) * components;
    n = n < size ? n : size;
    memset(samples, atoi(f[3]), n);
    p->data = samples;
    p->data_size = n;
    if (strcmp(f[6], "-") != 0) {
        size_t m = (size_t)(p->width > 0 ? p->width : 0) * (size_t)(p->height > 0 ? p->height : 0);
        m = m < alpha_size ? m : alpha_size;
        memset(alpha, atoi(f[6]), m);
        p->alpha_or_null = alpha;
        p->alpha_size = m;
    }
    if (strcmp(f[7], "-") != 0) {
        dpi[0] = c_number(f[7]);
        dpi[1] = c_number(f[8]);
        p->dpi_or_null = dpi;
    }
    p->rotate = atoi(f[9]);
}

/* A typed outline item from texts[first ...]: title page url left top zoom color bold italic open ("-": not
   given, "none": None; color r/g/b). */
static void outline_item(const char* const* texts, int first, int count, dpdf_outline_item_t* item, double* numbers)
{
    static const uint32_t bits[] = {DPDF_OUTLINE_TITLE, DPDF_OUTLINE_PAGE,   DPDF_OUTLINE_URL,  DPDF_OUTLINE_LEFT,
                                    DPDF_OUTLINE_TOP,   DPDF_OUTLINE_ZOOM,   DPDF_OUTLINE_COLOR, DPDF_OUTLINE_BOLD,
                                    DPDF_OUTLINE_ITALIC, DPDF_OUTLINE_OPEN};
    const double** pointers[] = {&item->left_or_null, &item->top_or_null, &item->zoom_or_null};
    int i;
    memset(item, 0, sizeof *item);
    item->struct_size = sizeof *item;
    for (i = 0; i < 10 && first + i < count; ++i) {
        const char* t = texts[first + i];
        int none = t && strcmp(t, "none") == 0;
        if (t == NULL) {
            continue;
        }
        item->fields |= bits[i];
        if (none) {
            continue;
        }
        if (i == 0) {
            item->title = t;
        } else if (i == 1) {
            item->page_no = atoi(t);
        } else if (i == 2) {
            item->url_or_null = t;
        } else if (i <= 5) {
            numbers[i - 3] = c_number(t);
            *pointers[i - 3] = &numbers[i - 3];
        } else if (i == 6) {
            char color[64];
            snprintf(color, sizeof color, "%s", t);
            list_token(color, numbers + 3, NULL, 3);
            item->color_or_null = numbers + 3;
        } else {
            bool value = atoi(t) != 0;
            *(i == 7 ? &item->bold : i == 8 ? &item->italic : &item->is_open) = value;
        }
    }
}

/* DPDF_ENCRYPT_* of an algorithm name (the engine's), 99 for another name. */
static int32_t algorithm_of(const char* name)
{
    static const char* const names[] = {"RC4-40", "RC4-128", "AES-128", "AES-256-R5", "AES-256"};
    int i;
    for (i = 0; i < 5; ++i) {
        if (strcmp(name, names[i]) == 0) {
            return DPDF_ENCRYPT_RC4_40 + i;
        }
    }
    return 99;
}

/* Applies edit `e` (4e.2); *result: the number an edit returns (the page number of the view duplicate_page,
   insert_blank_page and insert_page return, 4e.2c; the count of update_form_field_values, remove_annotations and remove_javascript, remove_attachment
   1 or 0). "-" is the default: Python's None, before_page_no after the last page (C's 0, L102 D9). The ops:
     remove_page p clean detach_references | move_page p to | rotate_page p angle | set_page_rotation p angle
     set_page_box p box l b r t | scale_page p sx sy | scale_page_to p w h | transform_page p a b c d e f
     transfer_page_rotation_to_content p | duplicate_page p before | insert_blank_page before w h
     draw_text p text x y size font r g b (text: _ is a space, as in every text token)
     append file before import_outline outline_item [page ... | none]: no pages is every page, none is empty
     overlay_page p file source_page over fit crop expand [a b c d e f] (4e.2c: file and source_page name a
       view, source_view) | insert_page file source_page before ("-": add_page)
     set_output_options compress object_streams linearize
   4e.2b: add_metadata key value [key value ...] | set_xmp_metadata packet | set_page_layout name
     set_page_mode name | set_open_destination p | set_page_label first last style prefix start
     add_named_destination title p | remove_outline_item id | move_outline_item id parent index | clear_outline
     update_form_field_values flatten name value [name value ...] | set_need_appearances_writer state
     flatten_annotations | remove_form_field name | add_link p l b r t target | remove_annotations [subtype ...]
     add_attachment filename data description mime_type | remove_attachment name | add_js javascript name
     remove_javascript
   4f.1: set_xmp_metadata x+HEX (the bytes) | set_xmp_metadata_text token (plain text, _ a space, t+HEX or x+HEX)
     | encrypt algorithm user owner permissions (password tokens, owner "-": none; permissions decimal
     DPDF_PERMIT_* bits, "-": all) | remove_encryption
   4f.2: add_annotation p json | set_viewer_preferences json ("-": remove; json_token)
   4f.2 (b), "-" not given (Python's default or _UNSET), "none" Python's None, lists '/'-separated:
     add_outline_item title page url left top zoom color bold italic open parent (*result: the id; color r/g/b)
     update_outline_item id title page url left top zoom color bold italic open
     add_text_field p name l b r t value multiline font_size read_only required tooltip
     add_checkbox p name l b r t checked read_only required tooltip
     add_choice_field p name l b r t options value editable font_size read_only required tooltip
     add_radio_group p name states rects selected read_only required tooltip (rects: 4 numbers per state)
     add_signature_field p name l b r t required tooltip
     update_form_field name new_name rect read_only required tooltip options
   4f.2 (c), *result: the first new page's number (0: none):
     add_table_of_contents before title font size max_depth page_size (before "-": 1, Python's default; 0 after
       the last page; page_size a name or w/h)
     add_images before page_size margin dpi picture ... (picture_token; before "-": after the last page) */
static dpdf_status apply_edit(dpdf_editor_t* ed, const edit_t* e, int32_t* result, dpdf_error_t** err)
{
    const char* op = e->tok[0];
    const double* a = e->num;
    int32_t p = (int32_t)a[1], end = 0;
    dpdf_status s = DPDF_OK;
    dpdf_source_t* other = NULL;
    dpdf_page_view_t *view = NULL, *made = NULL;
    const char* texts[MAX_TOKENS] = {NULL};
    char bufs[MAX_TOKENS][EDIT_TOKEN_LEN];
    int i, n = 0;
    bool flag = false;
    for (i = 0; i < e->n; ++i) {
        texts[i] = edit_text(e, i, bufs[i], sizeof bufs[i]);
    }
    if (strcmp(op, "insert_blank_page") == 0) {
        s = dpdf_editor_page_count(ed, &end, err);
        end += 1;
    }
    if (s == DPDF_OK && strcmp(op, "append") == 0) {
        char path[2048];
        snprintf(path, sizeof path, "%s/%s", conformance_dir, e->tok[1]);
        s = dpdf_source_from_file(path, 0, NULL, 0, &other, err);
    }
    if (s == DPDF_OK && strcmp(op, "overlay_page") == 0) {
        s = source_view(ed, e->tok[2], (int32_t)a[3], &view, err);
    }
    if (s == DPDF_OK && strcmp(op, "insert_page") == 0) {
        s = source_view(ed, e->tok[1], (int32_t)a[2], &view, err);
    }
    if (s != DPDF_OK) {
    } else if (strcmp(op, "remove_page") == 0) {
        s = dpdf_editor_remove_page(ed, p, a[2] != 0, a[3] != 0, err);
    } else if (strcmp(op, "move_page") == 0) {
        s = dpdf_editor_move_page(ed, p, (int32_t)a[2], err);
    } else if (strcmp(op, "rotate_page") == 0) {
        s = dpdf_editor_rotate_page(ed, p, (int32_t)a[2], err);
    } else if (strcmp(op, "set_page_rotation") == 0) {
        s = dpdf_editor_set_page_rotation(ed, p, (int32_t)a[2], err);
    } else if (strcmp(op, "set_page_box") == 0) {
        s = dpdf_editor_set_page_box(ed, p, SET_VALUE(e->tok[2], box_names, DPDF_BOX_MEDIA), a[3], a[4], a[5], a[6],
                                     err);
    } else if (strcmp(op, "scale_page") == 0) {
        s = dpdf_editor_scale_page(ed, p, a[2], a[3], err);
    } else if (strcmp(op, "scale_page_to") == 0) {
        s = dpdf_editor_scale_page_to(ed, p, a[2], a[3], err);
    } else if (strcmp(op, "transform_page") == 0) {
        s = dpdf_editor_transform_page(ed, p, &a[2], err);
    } else if (strcmp(op, "transfer_page_rotation_to_content") == 0) {
        s = dpdf_editor_transfer_page_rotation_to_content(ed, p, err);
    } else if (strcmp(op, "duplicate_page") == 0) {
        s = dpdf_editor_duplicate_page(ed, p, texts[2] ? (int32_t)a[2] : 0, &made, err);
    } else if (strcmp(op, "insert_blank_page") == 0) {
        s = dpdf_editor_insert_blank_page(ed, strcmp(e->tok[1], "-") == 0 ? end : p, a[2], a[3], &made, err);
    } else if (strcmp(op, "insert_page") == 0) {
        s = texts[3] ? dpdf_editor_insert_page(ed, view, (int32_t)a[3], &made, err)
                     : dpdf_editor_add_page(ed, view, &made, err);
    } else if (strcmp(op, "draw_text") == 0) {
        s = dpdf_editor_draw_text(ed, p, texts[2], a[3], a[4], a[5],
                                  SET_VALUE(e->tok[6], font_names, DPDF_FONT_HELVETICA), a[7], a[8], a[9], err);
    } else if (strcmp(op, "append") == 0) {
        int32_t pages[MAX_TOKENS];
        int none = e->n > 5 && strcmp(e->tok[5], "none") == 0;
        for (i = 5; i < e->n && !none; ++i) {
            pages[n++] = (int32_t)a[i];
        }
        s = dpdf_editor_append(ed, other, n || none ? pages : NULL, (size_t)n, texts[2] ? (int32_t)a[2] : 0,
                               a[3] != 0, texts[4], err);
    } else if (strcmp(op, "overlay_page") == 0) {
        s = dpdf_editor_overlay_page(ed, p, view,
                                     (a[4] != 0 ? 0u : DPDF_OVERLAY_UNDER) | (a[5] != 0 ? DPDF_OVERLAY_FIT : 0u) |
                                         (a[6] != 0 ? DPDF_OVERLAY_CROP : 0u) | (a[7] != 0 ? DPDF_OVERLAY_EXPAND : 0u),
                                     e->n > 8 ? &a[8] : NULL, err);
    } else if (strcmp(op, "set_output_options") == 0) {
        s = dpdf_editor_set_output_options(ed, a[1] != 0,
                                           SET_VALUE(e->tok[2], object_streams_names, DPDF_OBJECT_STREAMS_PRESERVE),
                                           a[3] != 0, err);
    } else if (strcmp(op, "add_metadata") == 0 || strcmp(op, "update_form_field_values") == 0) {
        const char *names[MAX_TOKENS], *values[MAX_TOKENS];
        int first = strcmp(op, "add_metadata") == 0 ? 1 : 2;
        for (i = first; i + 1 < e->n; i += 2, ++n) {
            names[n] = texts[i];
            values[n] = texts[i + 1];
        }
        s = first == 1 ? dpdf_editor_add_metadata(ed, names, values, (size_t)n, err)
                       : dpdf_editor_update_form_field_values(ed, names, values, (size_t)n, a[1] != 0, result, err);
    } else if (strcmp(op, "set_xmp_metadata") == 0 && strncmp(e->tok[1], "x+", 2) == 0) { /* 4f.1: bytes */
        uint8_t packet[EDIT_TOKEN_LEN];
        int32_t kind = 0;
        size_t size = password_token(e->tok[1], &kind, packet, sizeof packet);
        s = dpdf_editor_set_xmp_metadata(ed, packet, size, err);
    } else if (strcmp(op, "set_xmp_metadata") == 0) {
        s = dpdf_editor_set_xmp_metadata(ed, (const uint8_t*)texts[1], texts[1] ? strlen(texts[1]) : 0, err);
    } else if (strcmp(op, "set_xmp_metadata_text") == 0) { /* 4f.1: a token, as a password's */
        uint8_t text[EDIT_TOKEN_LEN];
        int32_t kind = 0;
        size_t size = password_token(e->tok[1], &kind, text, sizeof text);
        s = dpdf_editor_set_xmp_metadata_text(ed, (const char*)text, size, err);
    } else if (strcmp(op, "set_page_layout") == 0) {
        s = dpdf_editor_set_page_layout(ed, SET_VALUE(texts[1], layout_names, DPDF_PAGE_LAYOUT_SINGLE_PAGE), err);
    } else if (strcmp(op, "set_page_mode") == 0) {
        s = dpdf_editor_set_page_mode(ed, SET_VALUE(texts[1], mode_names, DPDF_PAGE_MODE_USE_NONE), err);
    } else if (strcmp(op, "set_open_destination") == 0) {
        s = dpdf_editor_set_open_destination(ed, texts[1] ? p : 0, err);
    } else if (strcmp(op, "set_page_label") == 0) {
        s = dpdf_editor_set_page_label(ed, p, (int32_t)a[2],
                                       SET_VALUE(texts[3], label_style_names, DPDF_LABEL_STYLE_DECIMAL), texts[4],
                                       texts[5] ? (int32_t)a[5] : 1, err);
    } else if (strcmp(op, "add_named_destination") == 0) {
        s = dpdf_editor_add_named_destination(ed, texts[1], (int32_t)a[2], err);
    } else if (strcmp(op, "remove_outline_item") == 0) {
        s = dpdf_editor_remove_outline_item(ed, p, err);
    } else if (strcmp(op, "move_outline_item") == 0) {
        s = dpdf_editor_move_outline_item(ed, p, texts[2] ? (int32_t)a[2] : 0, texts[3] ? (int32_t)a[3] : -1, err);
    } else if (strcmp(op, "clear_outline") == 0) {
        s = dpdf_editor_clear_outline(ed, err);
    } else if (strcmp(op, "set_need_appearances_writer") == 0) {
        s = dpdf_editor_set_need_appearances_writer(ed, a[1] != 0, err);
    } else if (strcmp(op, "flatten_annotations") == 0) {
        s = dpdf_editor_flatten_annotations(ed, err);
    } else if (strcmp(op, "remove_form_field") == 0) {
        s = dpdf_editor_remove_form_field(ed, texts[1], err);
    } else if (strcmp(op, "add_link") == 0) {
        s = dpdf_editor_add_link(ed, p, &a[2], (int32_t)a[6], err);
    } else if (strcmp(op, "remove_annotations") == 0) {
        s = dpdf_editor_remove_annotations(ed, e->n > 1 ? texts + 1 : NULL, (size_t)(e->n - 1), result, err);
    } else if (strcmp(op, "add_attachment") == 0) {
        s = dpdf_editor_add_attachment(ed, texts[1], (const uint8_t*)texts[2], texts[2] ? strlen(texts[2]) : 0,
                                       texts[3], texts[4], err);
    } else if (strcmp(op, "remove_attachment") == 0) {
        s = dpdf_editor_remove_attachment(ed, texts[1], &flag, err);
        *result = flag ? 1 : 0;
    } else if (strcmp(op, "add_js") == 0) {
        s = dpdf_editor_add_js(ed, texts[1], texts[2], err);
    } else if (strcmp(op, "remove_javascript") == 0) {
        s = dpdf_editor_remove_javascript(ed, result, err);
    } else if (strcmp(op, "encrypt") == 0) {
        uint8_t user[256], owner[256];
        int32_t user_kind = 0, owner_kind = 0;
        size_t user_size = password_token(e->tok[2], &user_kind, user, sizeof user), owner_size = 0;
        int has_owner = strcmp(e->tok[3], "-") != 0;
        if (has_owner) {
            owner_size = password_token(e->tok[3], &owner_kind, owner, sizeof owner);
        }
        s = dpdf_editor_encrypt(ed, user_kind ? user_kind : DPDF_PASSWORD_TEXT, user, user_size,
                                owner_kind ? owner_kind : DPDF_PASSWORD_TEXT, has_owner ? owner : NULL, owner_size,
                                algorithm_of(e->tok[1]), strcmp(e->tok[4], "-") == 0 ? DPDF_PERMIT_ALL : (uint32_t)a[4],
                                err);
    } else if (strcmp(op, "remove_encryption") == 0) {
        s = dpdf_editor_remove_encryption(ed, err);
    } else if (strcmp(op, "add_annotation") == 0) { /* 4f.2 */
        char json[EDIT_TOKEN_LEN];
        s = dpdf_editor_add_annotation(ed, p, json_token(e->tok[2], json, sizeof json), NULL, err);
    } else if (strcmp(op, "set_viewer_preferences") == 0) {
        char json[EDIT_TOKEN_LEN];
        s = dpdf_editor_set_viewer_preferences(ed, texts[1] ? json_token(e->tok[1], json, sizeof json) : NULL, err);
    } else if (strcmp(op, "add_outline_item") == 0 || strcmp(op, "update_outline_item") == 0) { /* 4f.2 (b) */
        dpdf_outline_item_t item;
        double numbers[6];
        int add = op[0] == 'a';
        outline_item(texts, add ? 1 : 2, e->n, &item, numbers);
        s = add ? dpdf_editor_add_outline_item(ed, &item, texts[11] ? (int32_t)a[11] : 0, result, err)
                : dpdf_editor_update_outline_item(ed, p, &item, err);
    } else if (strcmp(op, "add_text_field") == 0) {
        s = dpdf_editor_add_text_field(ed, p, texts[2], &a[3], texts[7], a[8] != 0, texts[9] ? a[9] : 12,
                                       a[10] != 0, a[11] != 0, texts[12], err);
    } else if (strcmp(op, "add_checkbox") == 0) {
        s = dpdf_editor_add_checkbox(ed, p, texts[2], &a[3], a[7] != 0, a[8] != 0, a[9] != 0, texts[10], err);
    } else if (strcmp(op, "add_choice_field") == 0) {
        const char* options[MAX_TOKENS];
        n = list_token(texts[7] ? bufs[7] : NULL, NULL, options, MAX_TOKENS);
        s = dpdf_editor_add_choice_field(ed, p, texts[2], &a[3], options, (size_t)(n > 0 ? n : 0), texts[8],
                                         a[9] != 0, texts[10] ? a[10] : 12, a[11] != 0, a[12] != 0, texts[13], err);
    } else if (strcmp(op, "add_radio_group") == 0) {
        const char* states[MAX_TOKENS];
        double rects[4 * MAX_TOKENS];
        n = list_token(texts[3] ? bufs[3] : NULL, NULL, states, MAX_TOKENS);
        list_token(texts[4] ? bufs[4] : NULL, rects, NULL, 4 * MAX_TOKENS);
        s = dpdf_editor_add_radio_group(ed, p, texts[2], states, rects, (size_t)(n > 0 ? n : 0), texts[5],
                                        a[6] != 0, a[7] != 0, texts[8], err);
    } else if (strcmp(op, "add_signature_field") == 0) {
        s = dpdf_editor_add_signature_field(ed, p, texts[2], &a[3], a[7] != 0, texts[8], err);
    } else if (strcmp(op, "add_table_of_contents") == 0 || strcmp(op, "add_images") == 0) { /* 4f.2 (c) */
        dpdf_page_view_t** views = NULL;
        size_t count = 0;
        double dims[2] = {0, 0};
        dpdf_page_size_name name = DPDF_PAGE_SIZE_NONE;
        const double* size = NULL;
        int toc = op[4] == 't';
        int size_at = toc ? 6 : 2;
        if (texts[size_at] && strchr(texts[size_at], '/')) {
            list_token(bufs[size_at], dims, NULL, 2);
            size = dims;
        } else {
            name = set_value(texts[size_at], page_size_names, 5, DPDF_PAGE_SIZE_A3, 1);
        }
        if (toc) {
            int32_t depth = (int32_t)a[5];
            s = dpdf_editor_add_table_of_contents(ed, texts[1] ? p : 1, texts[2] ? texts[2] : "Contents",
                                                  texts[3] ? SET_VALUE(texts[3], font_names, DPDF_FONT_HELVETICA)
                                                           : DPDF_FONT_HELVETICA,
                                                  texts[4] ? a[4] : 11,
                                                  texts[5] ? &depth : NULL, name, size, &views,
                                                  &count, err);
        } else {
            dpdf_picture_t pictures[MAX_TOKENS];
            static uint8_t samples[MAX_TOKENS][4096], alphas[MAX_TOKENS][1024];
            double dpis[MAX_TOKENS][2], dpi = a[4];
            for (i = 5; i < e->n && n < MAX_TOKENS; ++i, ++n) {
                picture_token(bufs[i], &pictures[n], samples[n], sizeof samples[n], alphas[n], sizeof alphas[n],
                              dpis[n]);
            }
            s = dpdf_editor_add_images(ed, pictures, (size_t)n, texts[1] ? p : 0, name, size,
                                       texts[3] ? a[3] : 0, texts[4] ? &dpi : NULL, &views, &count, err);
        }
        if (s == DPDF_OK && count > 0) {
            s = dpdf_page_view_page_no(views[0], result, err);
        }
        dpdf_page_views_release(views, count);
    } else if (strcmp(op, "update_form_field") == 0) {
        dpdf_field_changes_t c;
        const char* options[MAX_TOKENS];
        memset(&c, 0, sizeof c);
        c.struct_size = sizeof c;
        if (texts[2]) {
            c.fields |= DPDF_FIELD_NAME, c.new_name = texts[2];
        }
        if (texts[3]) {
            c.fields |= DPDF_FIELD_RECT;
            list_token(bufs[3], c.rect, NULL, 4);
        }
        if (texts[4]) {
            c.fields |= DPDF_FIELD_READ_ONLY, c.read_only = a[4] != 0;
        }
        if (texts[5]) {
            c.fields |= DPDF_FIELD_REQUIRED, c.required = a[5] != 0;
        }
        if (texts[6]) {
            c.fields |= DPDF_FIELD_TOOLTIP, c.tooltip_or_null = strcmp(texts[6], "none") == 0 ? NULL : texts[6];
        }
        if (texts[7]) {
            n = list_token(bufs[7], NULL, options, MAX_TOKENS);
            c.fields |= DPDF_FIELD_OPTIONS, c.options = options, c.option_count = (size_t)(n > 0 ? n : 0);
        }
        s = dpdf_editor_update_form_field(ed, texts[1], &c, err);
    } else {
        s = DPDF_ERR_INTERNAL; /* an unknown op: no error object, the caller's ok() names it */
    }
    if (s == DPDF_OK && made != NULL) {
        s = dpdf_page_view_page_no(made, result, err);
    }
    dpdf_page_view_release(made);
    dpdf_page_view_release(view);
    dpdf_source_release(other);
    return s;
}

/* The row's editor on the fixture, opened with its editor options; the first failing status. */
static dpdf_status open_editor(const row_t* r, const char* password, dpdf_source_t** source, dpdf_editor_t** editor,
                               dpdf_error_t** err)
{
    char path[2048];
    dpdf_status s;
    int i;
    fixture_path(r, path, sizeof path);
    if (strcmp(r->file, "-") == 0) { /* 4e.2: an empty document, to assemble */
        s = dpdf_editor_create_empty(editor_flags(r), editor, err);
    } else {
        s = token_source(path, NULL, 0, password ? password : editor_option(r, "password"), source, err);
    }
    if (s == DPDF_OK && *source != NULL) {
        s = dpdf_editor_open(*source, editor_flags(r), editor, err);
    }
    if (s == DPDF_OK && editor_flag(r, "edited", false)) {
        s = dpdf_editor_set_output_options(*editor, true, DPDF_OBJECT_STREAMS_PRESERVE, false, err);
    }
    for (i = 0; i < r->nedits && s == DPDF_OK; ++i) {
        int32_t page_no = 0;
        s = apply_edit(*editor, &r->edits[i], &page_no, err);
    }
    return s;
}

/* An editor row's document: every page by dpdf_editor_page, with the row's decode options. */
static int open_editor_doc(const row_t* r, const char* password, bool renderable, doc_t* d)
{
    dpdf_error_t* err = NULL;
    dpdf_request_t* request = NULL;
    int32_t count = 0, i;
    int opened = ok(r, open_editor(r, password, &d->source, &d->editor, &err), &err, "editor_open") &&
                 ok(r, dpdf_editor_page_count(d->editor, &count, &err), &err, "editor_page_count") &&
                 ok(r, dpdf_request_create(0, &request, &err), &err, "request_create") &&
                 ok(r, dpdf_request_set_renderable(request, renderable, &err), &err, "set_renderable") &&
                 ok(r, apply_options(r, request, &err), &err, "options");
    for (i = 1; opened && i <= count && i <= MAX_PAGES; ++i) {
        opened = ok(r, dpdf_editor_page(d->editor, i, request, &d->pages[i], &err), &err, "editor_page");
        d->order[d->npages++] = i;
    }
    d->total = count;
    dpdf_request_release(request);
    if (!opened) {
        close_doc(d);
    }
    return opened;
}

/* The document's DocumentInfo: the editor's on an editor row. */
static dpdf_status doc_info(const doc_t* d, dpdf_document_info_t** info, dpdf_error_t** err)
{
    return d->editor ? dpdf_editor_info(d->editor, info, err) : dpdf_parser_document_info(d->parser, d->doc, info, err);
}

static int open_doc(const row_t* r, int32_t threads, bool renderable, const dpdf_render_config_t* eager,
                    doc_t* d)
{
    char path[2048];
    dpdf_error_t* err = NULL;
    memset(d, 0, sizeof *d);
    /* `info encryption <password | ->` (4d.2) reads an encrypted document */
    const char* password = strcmp(r->verb, "info") == 0 && r->nargs > 1 && strcmp(r->args[0], "encryption") == 0 &&
                                   strcmp(r->args[1], "-") != 0
                               ? r->args[1]
                               : NULL;
    if (r->editor) {
        return open_editor_doc(r, password, renderable, d); /* `eager` is refused on the editor route */
    }
    fixture_path(r, path, sizeof path);
    if (!ok(r, token_source(path, NULL, 0, password, &d->source, &err), &err, "source_from_file") ||
        !ok(r, dpdf_parser_create(threads, 4, editor_option(r, RELEASE_OPTION) ? atoi(editor_option(r, RELEASE_OPTION)) : 0,
                                  &d->parser, &err),
            &err, "parser_create") ||
        !ok(r, dpdf_parser_load(d->parser, d->source, &d->doc, &err), &err, "parser_load") ||
        !start_all(r, d->parser, d->doc, renderable, eager, &d->run) ||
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

/* "doc" in the page column: the table is the document's DocumentInfo table (4d.1). */
static int is_doc(const row_t* r)
{
    return r->nargs > 0 && strcmp(r->args[0], "doc") == 0;
}

/* A table of a new DocumentInfo, which is released at once: the table retains it. */
static dpdf_status info_table(const doc_t* d, const char* name, dpdf_table_t** table, dpdf_error_t** err)
{
    dpdf_document_info_t* info = NULL;
    dpdf_status s = doc_info(d, &info, err);
    if (s == DPDF_OK) {
        s = dpdf_document_info_table(info, table_kind(name), table, err);
    }
    dpdf_document_info_release(info);
    return s;
}

static dpdf_table_t* table_of(const row_t* r, doc_t* d)
{
    dpdf_error_t* err = NULL;
    dpdf_table_t* table = NULL;
    dpdf_page_t* page;
    if (is_doc(r)) {
        return ok(r, info_table(d, r->args[1], &table, &err), &err, "document_info_table") ? table : NULL;
    }
    page = page_of(r, d, 0);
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

/* ---- requests and runs (4a.2) ------------------------------------------- */

/* A request for `doc` from the selection tokens args[at..end): all | range a b | pages a b ...
   Returns the first failing status (*out NULL then). */
static dpdf_status make_request(const row_t* r, int at, int end, uint64_t doc, bool renderable,
                                dpdf_request_t** out, dpdf_error_t** err)
{
    dpdf_status s = dpdf_request_create(doc, out, err);
    if (s == DPDF_OK && at < end && strcmp(r->args[at], "range") == 0) {
        s = dpdf_request_set_range(*out, (int32_t)r->argn[at + 1], (int32_t)r->argn[at + 2], err);
    } else if (s == DPDF_OK && at < end && strcmp(r->args[at], "pages") == 0) {
        int32_t pages[MAX_TOKENS];
        int i;
        for (i = at + 1; i < end; ++i) {
            pages[i - at - 1] = (int32_t)r->argn[i];
        }
        s = dpdf_request_set_pages(*out, pages, (size_t)(end - at - 1), err);
    }
    if (s == DPDF_OK) {
        s = dpdf_request_set_renderable(*out, renderable, err);
    }
    if (s == DPDF_OK) {
        s = apply_options(r, *out, err);
    }
    if (s != DPDF_OK) {
        dpdf_request_release(*out);
        *out = NULL;
    }
    return s;
}

/* A run over requests made from the args, split at "/"; the first failing status. */
static dpdf_status start_run(const row_t* r, dpdf_parser_t* parser, uint64_t doc, dpdf_run_t** run,
                             dpdf_error_t** err)
{
    dpdf_request_t* requests[4] = {NULL, NULL, NULL, NULL};
    dpdf_status s = DPDF_OK;
    int n = 0, at = 0, i;
    while (s == DPDF_OK && at < r->nargs && n < 4) {
        int end = at;
        while (end < r->nargs && strcmp(r->args[end], "/") != 0) {
            ++end;
        }
        s = make_request(r, at, end, doc, false, &requests[n++], err);
        at = end + 1;
    }
    if (s == DPDF_OK) {
        s = dpdf_run_create(parser, (const dpdf_request_t* const*)requests, (size_t)n, run, err);
    }
    for (i = 0; i < n; ++i) {
        dpdf_request_release(requests[i]);
    }
    return s;
}

/* A parser with `path` loaded once; the row file when path is NULL. */
static int open_parser(const row_t* r, int32_t threads, int32_t pending, dpdf_source_t** source,
                       dpdf_parser_t** parser, uint64_t* doc)
{
    char path[2048];
    dpdf_error_t* err = NULL;
    fixture_path(r, path, sizeof path);
    *source = NULL;
    *parser = NULL;
    if (ok(r, dpdf_source_from_file(path, 0, NULL, 0, source, &err), &err, "source_from_file") &&
        ok(r, dpdf_parser_create(threads, pending, 0, parser, &err), &err, "parser_create") &&
        ok(r, dpdf_parser_load(*parser, *source, doc, &err), &err, "parser_load")) {
        return 1;
    }
    dpdf_parser_release(*parser);
    dpdf_source_release(*source);
    return 0;
}

static int cmp_int(const void* a, const void* b)
{
    return *(const int32_t*)a - *(const int32_t*)b;
}

/* Reads `run` to its end: the pages' numbers (sorted, L62: no order is promised) and the last
   state. Every result must name `doc` (0 = any) and match its page. */
static int32_t drain(const row_t* r, dpdf_run_t* run, uint64_t doc, int32_t* pages, int* n)
{
    *n = 0;
    for (;;) {
        int32_t state = 0, page_number = 0, number = 0;
        uint64_t got = 0;
        dpdf_page_t* page = NULL;
        dpdf_error_t* err = NULL;
        dpdf_status s = dpdf_run_next(run, &state, &got, &page_number, &page, &err);
        if (s != DPDF_OK || state != DPDF_RUN_PAGE) {
            dpdf_error_release(err);
            qsort(pages, (size_t)*n, sizeof *pages, cmp_int);
            return s == DPDF_OK ? state : DPDF_RUN_FATAL;
        }
        if ((doc != 0 && got != doc) || dpdf_page_number(page, &number) != DPDF_OK || number != page_number ||
            *n == MAX_RESULTS) {
            row_fail(r, "unexpected run result");
        } else {
            pages[(*n)++] = page_number;
        }
        dpdf_page_release(page);
    }
}

static const char* state_name(int32_t state)
{
    switch (state) {
    case DPDF_RUN_PAGE: return "page";
    case DPDF_RUN_PAGE_ERROR: return "page_error";
    case DPDF_RUN_DONE: return "done";
    case DPDF_RUN_FATAL: return "fatal";
    case DPDF_RUN_CANCELLED: return "cancelled";
    default: return "?";
    }
}

static void expect_state(const row_t* r, int32_t got, const char* want)
{
    char msg[128];
    if (strcmp(state_name(got), want) != 0) {
        snprintf(msg, sizeof msg, "state %s, expected %s", state_name(got), want);
        row_fail(r, msg);
    }
}

/* The sorted pages against the expected numbers from exp[from]. */
static void expect_pages(const row_t* r, const int32_t* pages, int n, int from)
{
    int i;
    if (n != r->nexp - from) {
        row_fail(r, "page count of the run");
        return;
    }
    for (i = 0; i < n; ++i) {
        expect_near(r, pages[i], r->expn[from + i], 0);
    }
}

/* Records delivered to the log callback, by level. */
static int log_counts[4];
static void count_log(void* user_data, int32_t level, const char* message)
{
    (void)user_data;
    (void)message;
    if (level >= DPDF_LOG_INFO && level <= DPDF_LOG_FATAL) {
        ++log_counts[level];
    }
}

/* The page count of the row's file through dpdf_page_count (the log rows' trigger). */
static dpdf_status count_pages(const row_t* r, const char* password, int32_t* count, dpdf_error_t** err)
{
    char path[2048];
    dpdf_source_t* source = NULL;
    dpdf_status s;
    fixture_path(r, path, sizeof path);
    s = token_source(path, NULL, 0, password, &source, err);
    if (s == DPDF_OK) {
        s = dpdf_page_count(source, count, err);
    }
    dpdf_source_release(source);
    return s;
}

/* The verbs of the request/run contract; 0 when `v` is none of them. */
static int run_contract_row(const row_t* r)
{
    const char* v = r->verb;
    dpdf_source_t* source = NULL;
    dpdf_parser_t* parser = NULL;
    dpdf_run_t* run = NULL;
    dpdf_run_t* second = NULL;
    dpdf_error_t* err = NULL;
    uint64_t doc = 0;
    int32_t pages[MAX_RESULTS];
    int n = 0;

    if (strcmp(v, "page_count_source") == 0) {
        int32_t count = 0;
        dpdf_status s = count_pages(r, r->nargs ? r->args[0] : NULL, &count, &err);
        if (r->exp[0][0] >= '0' && r->exp[0][0] <= '9') {
            if (ok(r, s, &err, "page_count")) {
                expect_near(r, count, r->expn[0], 0);
            }
        } else {
            expect_status(r, s, &err);
        }
        return 1;
    }
    if (strcmp(v, "log_callback") == 0) {
        int32_t count = 0;
        memset(log_counts, 0, sizeof log_counts);
        if (ok(r, dpdf_set_log_level(DPDF_LOG_ERROR, &err), &err, "set_log_level") &&
            ok(r, dpdf_set_log_callback(count_log, NULL, &err), &err, "set_log_callback")) {
            count_pages(r, NULL, &count, &err); /* fails: the error is logged */
            dpdf_error_release(err);
            err = NULL;
            if (log_counts[DPDF_LOG_ERROR] < 1 || log_counts[DPDF_LOG_INFO] + log_counts[DPDF_LOG_WARNING] != 0) {
                row_fail(r, "the callback did not get exactly the records at the level");
            }
            ok(r, dpdf_set_log_callback(NULL, NULL, &err), &err, "unset");
            ok(r, dpdf_set_log_level(DPDF_LOG_FATAL, &err), &err, "set_log_level"); /* no stderr noise */
            memset(log_counts, 0, sizeof log_counts);
            count_pages(r, NULL, &count, &err);
            dpdf_error_release(err);
            err = NULL;
            if (log_counts[DPDF_LOG_ERROR] != 0) {
                row_fail(r, "a record after the callback was unset");
            }
        }
        ok(r, dpdf_set_log_level(DPDF_LOG_FATAL, &err), &err, "set_log_level");
        return 1;
    }
    if (strcmp(v, "select") != 0 && strcmp(v, "select_error") != 0 && strcmp(v, "overlap") != 0 &&
        strcmp(v, "request_renderable") != 0 && strcmp(v, "second_run") != 0 &&
        strcmp(v, "load_during_run") != 0 && strcmp(v, "detached") != 0 && strcmp(v, "cancel_document") != 0 &&
        strcmp(v, "cancel_run") != 0 && strcmp(v, "unload") != 0 && strcmp(v, "view_after_unload") != 0 &&
        strcmp(v, "page_error") != 0 && strcmp(v, "info_after_unload") != 0) {
        return 0;
    }
    /* one worker and one pending result keep a run running until the rows consume it */
    if (!open_parser(r, 1, 1, &source, &parser, &doc)) {
        return 1;
    }

    if (strcmp(v, "select") == 0) {
        int64_t total = -1;
        if (ok(r, start_run(r, parser, doc, &run, &err), &err, "run_create") &&
            ok(r, dpdf_run_total(run, &total), NULL, "run_total")) {
            expect_state(r, drain(r, run, doc, pages, &n), "done");
            expect_pages(r, pages, n, 0);
            expect_near(r, (double)total, r->nexp, 0);
        }
    } else if (strcmp(v, "select_error") == 0 || strcmp(v, "overlap") == 0) {
        expect_status(r, start_run(r, parser, doc, &run, &err), &err);
    } else if (strcmp(v, "request_renderable") == 0) {
        /* two requests on one document: only the renderable one's page renders */
        dpdf_request_t* q[2] = {NULL, NULL};
        int i;
        for (i = 0; i < 2; ++i) {
            if (ok(r, dpdf_request_create(doc, &q[i], &err), &err, "request_create")) {
                int32_t page = (int32_t)r->argn[i];
                ok(r, dpdf_request_set_pages(q[i], &page, 1, &err), &err, "set_pages");
                ok(r, dpdf_request_set_renderable(q[i], i == 0, &err), &err, "set_renderable");
            }
        }
        if (ok(r, dpdf_run_create(parser, (const dpdf_request_t* const*)q, 2, &run, &err), &err, "run_create")) {
            for (i = 0; i < 2; ++i) {
                int32_t state = 0, page_number = 0;
                uint64_t got = 0;
                dpdf_page_t* page = NULL;
                dpdf_image_t* image = NULL;
                bool renderable = false;
                if (ok(r, dpdf_run_next(run, &state, &got, &page_number, &page, &err), &err, "run_next") &&
                    state == DPDF_RUN_PAGE) {
                    int which = page_number == (int32_t)r->argn[0] ? 0 : 1;
                    dpdf_status s = dpdf_page_render(page, 1.0, &image, &err);
                    dpdf_page_is_renderable(page, &renderable);
                    if (renderable != (which == 0) || strcmp(status_name(s), r->exp[which]) != 0) {
                        row_fail(r, "renderable is not the request's");
                    }
                    dpdf_error_release(err);
                    err = NULL;
                } else {
                    row_fail(r, "expected a page");
                }
                dpdf_image_release(image);
                dpdf_page_release(page);
            }
        }
        dpdf_request_release(q[0]);
        dpdf_request_release(q[1]);
    } else if (strcmp(v, "second_run") == 0) {
        if (start_all(r, parser, doc, false, NULL, &run)) {
            if (strcmp(r->args[0], "running") == 0) {
                /* a second run while the first can still deliver */
                {
                    dpdf_status s;
                    dpdf_request_t* q = NULL;
                    ok(r, dpdf_request_create(doc, &q, &err), &err, "request_create");
                    s = dpdf_run_create(parser, (const dpdf_request_t* const*)&q, 1, &second, &err);
                    dpdf_request_release(q);
                    expect_status(r, s, &err);
                }
            } else {
                /* after DONE: load between runs, then a retry run over both documents */
                uint64_t doc2 = 0;
                dpdf_request_t* q[2] = {NULL, NULL};
                expect_state(r, drain(r, run, doc, pages, &n), "done");
                if (ok(r, dpdf_parser_load(parser, source, &doc2, &err), &err, "load between runs") &&
                    ok(r, dpdf_request_create(doc, &q[0], &err), &err, "request_create") &&
                    ok(r, dpdf_request_create(doc2, &q[1], &err), &err, "request_create") &&
                    ok(r, dpdf_run_create(parser, (const dpdf_request_t* const*)q, 2, &second, &err), &err,
                       "second run")) {
                    expect_state(r, drain(r, second, 0, pages, &n), "done");
                    expect_pages(r, pages, n, 0);
                }
                dpdf_request_release(q[0]);
                dpdf_request_release(q[1]);
            }
        }
    } else if (strcmp(v, "load_during_run") == 0) {
        uint64_t doc2 = 0;
        if (start_all(r, parser, doc, false, NULL, &run)) {
            expect_status(r, dpdf_parser_load(parser, source, &doc2, &err), &err);
        }
    } else if (strcmp(v, "detached") == 0) {
        /* L62: a new run detaches the finished one; the old handle cannot touch the new run */
        int cancelled = strcmp(r->args[0], "next") == 0;
        if (start_all(r, parser, doc, false, NULL, &run)) {
            if (cancelled) {
                ok(r, dpdf_run_cancel(run, &err), &err, "cancel");
            }
            expect_state(r, drain(r, run, doc, pages, &n), cancelled ? "cancelled" : "done");
            if (start_all(r, parser, doc, false, NULL, &second)) {
                if (cancelled) {
                    int32_t state = 0, page_number = 0;
                    uint64_t got = 0;
                    dpdf_page_t* page = NULL;
                    ok(r, dpdf_run_next(run, &state, &got, &page_number, &page, &err), &err, "old next");
                    expect_state(r, state, r->exp[0]);
                } else if (strcmp(r->args[0], "cancel") == 0) {
                    ok(r, dpdf_run_cancel(run, &err), &err, "old cancel");
                    ok(r, dpdf_run_cancel_document(run, doc, &err), &err, "old cancel_document");
                } else {
                    dpdf_run_release(run);
                    run = NULL;
                }
                expect_state(r, drain(r, second, doc, pages, &n), "done");
                expect_pages(r, pages, n, cancelled);
            }
        }
    } else if (strcmp(v, "cancel_document") == 0) {
        /* two documents; one is cancelled before the first next: only the other's pages */
        uint64_t doc2 = 0;
        dpdf_request_t* q[2] = {NULL, NULL};
        if (ok(r, dpdf_parser_load(parser, source, &doc2, &err), &err, "parser_load") &&
            ok(r, dpdf_request_create(doc, &q[0], &err), &err, "request_create") &&
            ok(r, dpdf_request_create(doc2, &q[1], &err), &err, "request_create") &&
            ok(r, dpdf_run_create(parser, (const dpdf_request_t* const*)q, 2, &run, &err), &err, "run_create") &&
            ok(r, dpdf_run_cancel_document(run, doc, &err), &err, "cancel_document") &&
            ok(r, dpdf_run_cancel_document(run, doc, &err), &err, "repeated") &&
            ok(r, dpdf_run_cancel_document(run, 999, &err), &err, "unknown document")) {
            expect_state(r, drain(r, run, doc2, pages, &n), "done");
            expect_pages(r, pages, n, 0);
        }
        dpdf_request_release(q[0]);
        dpdf_request_release(q[1]);
    } else if (strcmp(v, "cancel_run") == 0) {
        if (start_all(r, parser, doc, false, NULL, &run) &&
            ok(r, dpdf_run_cancel(run, &err), &err, "cancel") && ok(r, dpdf_run_cancel(run, &err), &err, "repeated")) {
            expect_state(r, drain(r, run, doc, pages, &n), r->exp[0]);
            expect_state(r, drain(r, run, doc, pages, &n), r->exp[0]);
            ok(r, dpdf_run_cancel(run, &err), &err, "after the end");
            if (n != 0) {
                row_fail(r, "a page after cancel");
            }
        }
    } else if (strcmp(v, "unload") == 0) {
        int32_t count = 0;
        if (start_all(r, parser, doc, false, NULL, &run)) {
            if (strcmp(r->args[0], "done") == 0) {
                expect_state(r, drain(r, run, doc, pages, &n), "done");
                expect_status(r, dpdf_parser_unload(parser, doc, &err), &err);
                if (dpdf_parser_page_count(parser, doc, &count, &err) != DPDF_ERR_INVALID_ARGUMENT ||
                    dpdf_parser_unload(parser, doc, NULL) != DPDF_ERR_INVALID_ARGUMENT) {
                    row_fail(r, "the document is still loaded");
                }
            } else {
                /* pages outstanding; cancel, then unload (Docling's order) */
                expect_status(r, dpdf_parser_unload(parser, doc, &err), &err);
                ok(r, dpdf_run_cancel(run, &err), &err, "cancel");
                ok(r, dpdf_parser_unload(parser, doc, &err), &err, "unload after cancel");
            }
            dpdf_error_release(err);
        }
    } else if (strcmp(v, "view_after_unload") == 0) {
        /* a page taken before its document is unloaded still gives its tables */
        int32_t state = 0, page_number = 0;
        uint64_t got = 0;
        dpdf_page_t* page = NULL;
        dpdf_request_t* q = NULL;
        int32_t want = (int32_t)r->argn[0];
        if (ok(r, dpdf_request_create(doc, &q, &err), &err, "request_create") &&
            ok(r, dpdf_request_set_pages(q, &want, 1, &err), &err, "set_pages") &&
            ok(r, dpdf_run_create(parser, (const dpdf_request_t* const*)&q, 1, &run, &err), &err, "run_create") &&
            ok(r, dpdf_run_next(run, &state, &got, &page_number, &page, &err), &err, "run_next") && page != NULL) {
            dpdf_table_t* table = NULL;
            dpdf_column_t col, text;
            expect_state(r, drain(r, run, doc, pages, &n), "done");
            if (ok(r, dpdf_parser_unload(parser, doc, &err), &err, "unload") &&
                ok(r, dpdf_page_table(page, table_kind(r->args[1]), &table, &err), &err, "page_table") &&
                column_of(r, table, r->args[2], &col) && column_of(r, table, "text", &text)) {
                const dpdf_span_t* span = (const dpdf_span_t*)row_at(&text, 0);
                expect_near(r, *(const double*)row_at(&col, 0), r->expn[0], r->tol);
                if (span->length != (int64_t)strlen(r->exp[1]) ||
                    memcmp(span->data, r->exp[1], (size_t)span->length) != 0) {
                    row_fail(r, "text after unload");
                }
            }
            dpdf_table_release(table);
        }
        dpdf_page_release(page);
        dpdf_request_release(q);
    } else if (strcmp(v, "info_after_unload") == 0) {
        /* document_info while a run is running (4d.1, b2); its table outlives the info, the unload,
           the run, the parser and the source. Expected: row 0's title and page, the language. */
        dpdf_document_info_t* info = NULL;
        dpdf_document_info_t* gone = NULL;
        dpdf_table_t* table = NULL;
        dpdf_column_t title, page;
        dpdf_span_t language = {NULL, 0};
        bool has = false;
        if (start_all(r, parser, doc, false, NULL, &run) &&
            ok(r, dpdf_parser_document_info(parser, doc, &info, &err), &err, "document_info") &&
            ok(r, dpdf_document_info_language(info, &has, &language), NULL, "language") &&
            ok(r, dpdf_document_info_table(info, DPDF_TABLE_OUTLINE, &table, &err), &err, "document_info_table")) {
            if (!has || language.length != (int64_t)strlen(r->exp[2]) ||
                memcmp(language.data, r->exp[2], (size_t)language.length) != 0) {
                row_fail(r, "language during the run");
            }
            dpdf_document_info_release(info);
            info = NULL;
            expect_state(r, drain(r, run, doc, pages, &n), "done");
            if (ok(r, dpdf_parser_unload(parser, doc, &err), &err, "unload")) {
                if (dpdf_parser_document_info(parser, doc, &gone, &err) != DPDF_ERR_INVALID_ARGUMENT) {
                    row_fail(r, "document_info after unload");
                }
                dpdf_error_release(err);
                err = NULL;
            }
            dpdf_run_release(run);
            dpdf_parser_release(parser);
            dpdf_source_release(source);
            run = NULL;
            parser = NULL;
            source = NULL;
            if (column_of(r, table, "title", &title) && column_of(r, table, "page", &page)) {
                const dpdf_span_t* span = (const dpdf_span_t*)row_at(&title, 0);
                if (span->length != (int64_t)strlen(r->exp[0]) ||
                    memcmp(span->data, r->exp[0], (size_t)span->length) != 0) {
                    row_fail(r, "title after unload");
                }
                expect_near(r, *(const int32_t*)row_at(&page, 0), r->expn[1], 0);
            }
        }
        dpdf_document_info_release(gone);
        dpdf_document_info_release(info);
        dpdf_table_release(table);
    } else if (strcmp(v, "page_error") == 0) {
        /* the run goes on past a failed page; its error names the 1-based page. The failing
           (last) page's request comes first, then pages 1..n-1, which must all arrive (L67 (3)).
           Both with the row's decode options; page 1 fails alone. */
        int errors = 0;
        unsigned healthy = 0;
        const int32_t failing = (int32_t)r->argn[0];
        dpdf_request_t* requests[2] = {NULL, NULL};
        if (ok(r, dpdf_request_create(doc, &requests[0], &err), &err, "request_create") &&
            ok(r, dpdf_request_set_pages(requests[0], &failing, 1, &err), &err, "set_pages") &&
            ok(r, apply_options(r, requests[0], &err), &err, "options") &&
            (failing == 1 ||
             (ok(r, dpdf_request_create(doc, &requests[1], &err), &err, "request_create") &&
              ok(r, dpdf_request_set_range(requests[1], 1, failing - 1, &err), &err, "set_range") &&
              ok(r, apply_options(r, requests[1], &err), &err, "options"))) &&
            ok(r, dpdf_run_create(parser, (const dpdf_request_t* const*)requests, failing == 1 ? 1 : 2, &run, &err),
               &err, "run_create")) {
            for (;;) {
                int32_t state = 0, page_number = 0;
                uint64_t got = 0;
                dpdf_page_t* page = NULL;
                char needle[32];
                bool has_page = false;
                int32_t error_page = 0;
                if (!ok(r, dpdf_run_next(run, &state, &got, &page_number, &page, &err), &err, "run_next") ||
                    (state != DPDF_RUN_PAGE && state != DPDF_RUN_PAGE_ERROR)) {
                    break;
                }
                dpdf_page_release(page);
                if (state == DPDF_RUN_PAGE) {
                    healthy |= page_number > 0 && page_number < 32 ? 1u << page_number : 1u; /* bit 0: bad */
                    continue;
                }
                ++errors;
                snprintf(needle, sizeof needle, "page %d", (int)r->argn[0]);
                dpdf_error_page_number(err, &has_page, &error_page);
                if (page_number != (int32_t)r->argn[0] || !has_page || error_page != page_number ||
                    strcmp(status_name(dpdf_error_category(err)), r->exp[0]) != 0 ||
                    strstr(dpdf_error_message(err), needle) == NULL) {
                    row_fail(r, "page error");
                }
                dpdf_error_release(err);
                err = NULL;
            }
            if (errors != 1) {
                row_fail(r, "expected one page error");
            }
            if (healthy != (1u << failing) - 2u) { /* pages 1..n-1 */
                row_fail(r, "a healthy page is missing");
            }
        }
        dpdf_request_release(requests[0]);
        dpdf_request_release(requests[1]);
    }
    dpdf_run_release(second);
    dpdf_run_release(run);
    dpdf_parser_release(parser);
    dpdf_source_release(source);
    return 1;
}

/* ---- verbs -------------------------------------------------------------- */

/* ---- render config and eager render (4c.1) --------------------------------- */

static int same_pixels(const dpdf_image_t* a, const dpdf_image_t* b)
{
    const uint8_t *pa = NULL, *pb = NULL;
    size_t na = 0, nb = 0;
    int32_t wa = 0, ha = 0, wb = 0, hb = 0, f = 0;
    int64_t stride = 0;
    dpdf_image_info(a, &wa, &ha, &stride, &f);
    dpdf_image_info(b, &wb, &hb, &stride, &f);
    dpdf_image_pixels(a, &pa, &na);
    dpdf_image_pixels(b, &pb, &nb);
    return wa == wb && ha == hb && na == nb && (na == 0 || memcmp(pa, pb, na) == 0);
}

static const uint8_t* pixels_at(const dpdf_image_t* image)
{
    const uint8_t* px = NULL;
    size_t size = 0;
    dpdf_image_pixels(image, &px, &size);
    return px;
}

/* FNV-1a over `n` bytes: a value to compare before and after a release. */
static uint64_t checksum(const uint8_t* data, size_t n)
{
    uint64_t h = 1469598103934665603ull;
    size_t i;
    for (i = 0; i < n; ++i) {
        h = (h ^ data[i]) * 1099511628211ull;
    }
    return h;
}

static uint64_t image_checksum(const dpdf_image_t* image)
{
    const uint8_t* px = NULL;
    size_t size = 0;
    dpdf_image_pixels(image, &px, &size);
    return checksum(px, size);
}

static uint64_t encoded_checksum(const dpdf_encoded_image_t* image)
{
    const uint8_t* data = NULL;
    size_t size = 0;
    dpdf_encoded_image_bytes(image, &data, &size);
    return checksum(data, size);
}

/* Whether the page's TIMINGS has the step `step`. */
static int has_timing(const row_t* r, const dpdf_page_t* page, const char* step)
{
    dpdf_error_t* err = NULL;
    dpdf_table_t* table = NULL;
    dpdf_column_t col;
    int64_t i, n = 0, found = 0;
    if (ok(r, dpdf_page_table(page, DPDF_TABLE_TIMINGS, &table, &err), &err, "timings") &&
        column_of(r, table, "step", &col) && ok(r, dpdf_table_row_count(table, &n), NULL, "row_count")) {
        for (i = 0; i < n; ++i) {
            const dpdf_span_t* span = (const dpdf_span_t*)row_at(&col, i);
            found |= span->length == (int64_t)strlen(step) && memcmp(span->data, step, strlen(step)) == 0;
        }
    }
    dpdf_table_release(table);
    return (int)found;
}

/* A config of only a scale. */
static dpdf_render_config_t* scale_config(const row_t* r, double scale)
{
    dpdf_error_t* err = NULL;
    dpdf_render_config_t* config = NULL;
    if (ok(r, dpdf_render_config_create(&config, &err), &err, "render_config_create") &&
        !ok(r, dpdf_render_config_set_scale(config, scale, &err), &err, "set_scale")) {
        dpdf_render_config_release(config);
        config = NULL;
    }
    return config;
}

/* The render of `page` with `config`; NULL on failure. */
static dpdf_image_t* render_with(const row_t* r, const dpdf_page_t* page, const dpdf_render_config_t* config)
{
    dpdf_error_t* err = NULL;
    dpdf_image_t* image = NULL;
    ok(r, dpdf_page_render_with_config(page, config, &image, &err), &err, "render_with_config");
    return image;
}

/* Arg `i`, a scale, or WxH: a config of only that canvas size (the canvas form, L242). */
static dpdf_render_config_t* size_config(const row_t* r, int i)
{
    dpdf_error_t* err = NULL;
    dpdf_render_config_t* config = NULL;
    int w = 0, h = 0;
    if (sscanf(r->args[i], "%dx%d", &w, &h) != 2) {
        return scale_config(r, r->argn[i]);
    }
    if (ok(r, dpdf_render_config_create(&config, &err), &err, "render_config_create") &&
        !ok(r, dpdf_render_config_set_canvas_size(config, w, h, &err), &err, "set_canvas_size")) {
        dpdf_render_config_release(config);
        config = NULL;
    }
    return config;
}

/* eager page scale|- [options]: the request renders the page in the worker. The page renders the
   row's config as the eager image (the same buffer on every call) equal byte for byte to the
   render of a page without eager render, and a crop is cut from it; another option renders anew;
   TIMINGS has render_page only with the eager render. A status: the refusal by the setter or the run.
   render_after_eager page first then: A eager at `first` rendered at `then` against B eager at `then`, and C without
   eager rendered at `then` against B; finer or coarser, each equal (L236: a render at a scale is route-free). `first`
   or `then` WxH is the canvas form of that size, equal to the scale form of the same size (L242). */
static void render_row(const row_t* r)
{
    dpdf_error_t* err = NULL;
    doc_t a, b, c;
    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    memset(&c, 0, sizeof c);
    if (strcmp(r->verb, "eager") == 0 && is_status_name(r->exp[0])) {
        dpdf_source_t* source = NULL;
        dpdf_parser_t* parser = NULL;
        dpdf_request_t* request = NULL;
        dpdf_render_config_t* config = NULL;
        dpdf_run_t* run = NULL;
        uint64_t doc = 0;
        char path[2048];
        dpdf_status s;
        fixture_path(r, path, sizeof path);
        if (ok(r, dpdf_source_from_file(path, 0, NULL, 0, &source, &err), &err, "source_from_file") &&
            ok(r, dpdf_parser_create(1, 1, 0, &parser, &err), &err, "parser_create") &&
            ok(r, dpdf_parser_load(parser, source, &doc, &err), &err, "parser_load") &&
            ok(r, dpdf_request_create(doc, &request, &err), &err, "request_create") &&
            ok(r, dpdf_request_set_renderable(request, true, &err), &err, "set_renderable")) {
            s = apply_options(r, request, &err);
            if (s == DPDF_OK) {
                s = make_render_config(r, 1, &config, &err);
            }
            if (s == DPDF_OK) {
                s = dpdf_request_set_eager_render(request, config, &err);
            }
            if (s == DPDF_OK) {
                s = dpdf_run_create(parser, (const dpdf_request_t* const*)&request, 1, &run, &err);
            }
            expect_status(r, s, &err);
        }
        dpdf_run_release(run);
        dpdf_render_config_release(config);
        dpdf_request_release(request);
        dpdf_parser_release(parser);
        dpdf_source_release(source);
        return;
    }
    if (strcmp(r->verb, "eager") == 0) {
        dpdf_render_config_t *config = NULL, *other = NULL, *cropped = NULL;
        dpdf_image_t *first = NULL, *second = NULL, *plain = NULL, *changed = NULL, *cut_a = NULL, *cut_b = NULL;
        double w = 0, h = 0;
        if (ok(r, make_render_config(r, 1, &config, &err), &err, "render_config") &&
            ok(r, make_render_config(r, 1, &other, &err), &err, "render_config") &&
            ok(r, dpdf_render_config_set_min_stroke_width(other, 7.0, &err), &err, "set_min_stroke_width") &&
            ok(r, make_render_config(r, 1, &cropped, &err), &err, "render_config") &&
            open_doc(r, 2, true, config, &a) && open_doc(r, 2, true, NULL, &b)) {
            dpdf_page_t* pa = page_of(r, &a, 0);
            dpdf_page_t* pb = page_of(r, &b, 0);
            if (pa && pb && dpdf_page_size(pa, &w, &h) == DPDF_OK &&
                ok(r, dpdf_render_config_set_crop(cropped, w / 4, h / 4, 3 * w / 4, 3 * h / 4, &err), &err, "crop")) {
                first = render_with(r, pa, config);
                second = render_with(r, pa, config);
                plain = render_with(r, pb, config);
                changed = render_with(r, pa, other);
                cut_a = render_with(r, pa, cropped);
                cut_b = render_with(r, pb, cropped);
            }
            if (first && second && plain && changed && cut_a && cut_b) {
                int32_t iw = 0, ih = 0, format = 0;
                int64_t stride = 0;
                dpdf_image_info(first, &iw, &ih, &stride, &format);
                expect_near(r, iw, r->expn[0], 0);
                expect_near(r, ih, r->expn[1], 0);
                expect_near(r, (double)stride, r->expn[2], 0);
                if (pixels_at(first) != pixels_at(second)) {
                    row_fail(r, "render(cfg) is not the eager image");
                }
                if (!same_pixels(first, plain)) {
                    row_fail(r, "the eager image differs from a render without eager render");
                }
                if (pixels_at(changed) == pixels_at(first)) {
                    row_fail(r, "another option returned the eager image");
                }
                if (!same_pixels(cut_a, cut_b)) {
                    row_fail(r, "a crop of the eager image differs");
                }
                if (!has_timing(r, pa, "render_page") || has_timing(r, pb, "render_page")) {
                    row_fail(r, "render_page timing");
                }
            }
        }
        dpdf_image_release(first);
        dpdf_image_release(second);
        dpdf_image_release(plain);
        dpdf_image_release(changed);
        dpdf_image_release(cut_a);
        dpdf_image_release(cut_b);
        dpdf_render_config_release(config);
        dpdf_render_config_release(other);
        dpdf_render_config_release(cropped);
    } else {
        dpdf_render_config_t* coarse = size_config(r, 1);
        dpdf_render_config_t* fine = size_config(r, 2);
        dpdf_image_t *ia = NULL, *ib = NULL, *ic = NULL;
        if (coarse && fine && open_doc(r, 2, true, coarse, &a) && open_doc(r, 2, true, fine, &b) &&
            open_doc(r, 2, true, NULL, &c) && page_of(r, &a, 0) && page_of(r, &b, 0) && page_of(r, &c, 0)) {
            ia = render_with(r, page_of(r, &a, 0), fine);
            ib = render_with(r, page_of(r, &b, 0), fine);
            ic = render_with(r, page_of(r, &c, 0), fine);
        }
        if (ia && ib && ic) {
            if (strcmp(same_pixels(ia, ib) ? "equal" : "unequal", r->exp[0]) != 0) {
                row_fail(r, "eager at another scale, then rendered, against eager at that scale");
            }
            if (strcmp(same_pixels(ic, ib) ? "equal" : "unequal", r->exp[1]) != 0) {
                row_fail(r, "a render without eager render against eager at that scale");
            }
        }
        dpdf_image_release(ia);
        dpdf_image_release(ib);
        dpdf_image_release(ic);
        dpdf_render_config_release(coarse);
        dpdf_render_config_release(fine);
    }
    close_doc(&a);
    close_doc(&b);
    close_doc(&c);
}

/* timing_sum page scale|- (5c part 3, L231): the page of a run with an eager render at `scale` (- none). Its TIMINGS
   has page_total and make_page_decoder, every value is >= 0, and page_total >= the sum of the top-level steps
   make_page_decoder, decode_page, create_word_cells, create_line_cells and render_page. */
static void timing_sum_row(const row_t* r)
{
    static const char* const top[] = {"make_page_decoder", "decode_page", "create_word_cells", "create_line_cells",
                                      "render_page"};
    dpdf_error_t* err = NULL;
    dpdf_render_config_t* eager = strcmp(r->args[1], "-") == 0 ? NULL : scale_config(r, r->argn[1]);
    dpdf_table_t* table = NULL;
    dpdf_column_t step, seconds;
    doc_t d;
    dpdf_page_t* page;
    int64_t i, n = 0;
    double total = -1, sum = 0;
    int has_mpd = 0, negative = 0;
    size_t k;
    memset(&d, 0, sizeof d);
    if ((eager || strcmp(r->args[1], "-") == 0) && open_doc(r, 1, true, eager, &d) && (page = page_of(r, &d, 0)) &&
        ok(r, dpdf_page_table(page, DPDF_TABLE_TIMINGS, &table, &err), &err, "timings") &&
        column_of(r, table, "step", &step) && column_of(r, table, "seconds", &seconds) &&
        ok(r, dpdf_table_row_count(table, &n), NULL, "row_count")) {
        for (i = 0; i < n; ++i) {
            const dpdf_span_t* span = (const dpdf_span_t*)row_at(&step, i);
            const double value = *(const double*)row_at(&seconds, i);
            negative |= !(value >= 0);
            if (span->length == 10 && memcmp(span->data, "page_total", 10) == 0) {
                total = value;
            }
            for (k = 0; k < sizeof top / sizeof top[0]; ++k) {
                if (span->length == (int64_t)strlen(top[k]) && memcmp(span->data, top[k], strlen(top[k])) == 0) {
                    sum += value;
                    has_mpd |= k == 0;
                }
            }
        }
        if (total < 0 || !has_mpd) {
            row_fail(r, "page_total or make_page_decoder missing");
        } else if (negative) {
            row_fail(r, "a negative timing");
        } else if (total + 1e-9 < sum) { /* rounding of the summed doubles */
            row_fail(r, "page_total below the sum of the top-level steps");
        }
    }
    dpdf_table_release(table);
    dpdf_render_config_release(eager);
    close_doc(&d);
}

/* The bytes of the row's fixture file into `buffer`; the size, or 0. */
static size_t file_bytes(const row_t* r, uint8_t* buffer, size_t capacity)
{
    char path[2048];
    size_t size;
    FILE* f;
    fixture_path(r, path, sizeof path);
    f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    size = fread(buffer, 1, capacity, f);
    fclose(f);
    return size;
}

/* The trailer's /ID array [*id, *end) of written bytes (the last "/ID [" to its "]"; *id = *end = size without
   one): qpdf seeds it with the current second, so two writes differ in it once a second passes (4f.5 F1). */
static void id_span(const uint8_t* data, size_t size, size_t* id, size_t* end)
{
    size_t i;
    *id = size;
    for (i = 0; i + 5 <= size; ++i) {
        if (memcmp(data + i, "/ID [", 5) == 0) {
            *id = i;
        }
    }
    for (*end = *id; *end < size && data[*end] != ']'; ++*end) {
    }
    if (*end < size) {
        ++*end;
    }
}

/* Two writes equal without their /ID arrays. */
static bool same_without_id(const uint8_t* a, size_t na, const uint8_t* b, size_t nb)
{
    size_t ia, ea, ib, eb;
    id_span(a, na, &ia, &ea);
    id_span(b, nb, &ib, &eb);
    return ia == ib && na - ea == nb - eb && memcmp(a, b, ia) == 0 && memcmp(a + ea, b + eb, na - ea) == 0;
}

/* Scoping §3.6 (a): after a refused edit, the written bytes (without /ID) and the page count equal those of a
   second editor opened with the row's options and edits, without the refused one (writes are deterministic), and
   `held`, a view taken before the edit (NULL without pages), is not stale: the generation is unchanged. */
static void expect_unchanged(const row_t* r, dpdf_editor_t* editor, const dpdf_page_view_t* held)
{
    dpdf_error_t* err = NULL;
    dpdf_source_t *source = NULL, *got = NULL, *want = NULL;
    dpdf_editor_t* fresh = NULL;
    const uint8_t *a = NULL, *b = NULL;
    size_t na = 0, nb = 0;
    int32_t ca = -1, cb = -2;
    if (ok(r, open_editor(r, NULL, &source, &fresh, &err), &err, "editor_open") &&
        ok(r, dpdf_editor_to_bytes(editor, &got, &err), &err, "to_bytes") &&
        ok(r, dpdf_editor_to_bytes(fresh, &want, &err), &err, "to_bytes") &&
        ok(r, dpdf_source_bytes(got, &a, &na), NULL, "source_bytes") &&
        ok(r, dpdf_source_bytes(want, &b, &nb), NULL, "source_bytes") &&
        ok(r, dpdf_editor_page_count(editor, &ca, &err), &err, "page_count") &&
        ok(r, dpdf_editor_page_count(fresh, &cb, &err), &err, "page_count") &&
        (!same_without_id(a, na, b, nb) || ca != cb)) {
        row_fail(r, "a refused edit changed the document");
    }
    if (held && dpdf_page_view_page_no(held, &ca, &err) != DPDF_OK) {
        dpdf_error_release(err);
        row_fail(r, "a refused edit made a view stale");
    }
    dpdf_source_release(want);
    dpdf_source_release(got);
    dpdf_editor_release(fresh);
    dpdf_source_release(source);
}

/* The verbs of editor.tsv (4e.1) that need the editor itself; 0 when `v` is none of them.
     editor_open: the status of the open with the row's editor options
     editor_empty: create_empty; expected: page count, is_modified, the page count of to_bytes
     editor_page n [eager]: the status of page(n) with the row's decode options (eager: an eager render)
     edit op args (apply_edit): the status, then is_modified, then `unchanged` (expect_unchanged) or the
       returned page number
     is_modified: 0 | 1
     output source|to_bytes: the pages and has_password of the source it returns, and file (the
       fixture's bytes) | rewritten; source shares its bytes (the input's when reading, to_bytes's when editing)
     raw get_object id depth | trailer depth | root_object depth: a substring of the JSON text | a status
     editor_lifetime page table field: value and text of row 0, the page's render, the info's version and
       the source's bytes, all unchanged after the editor and everything else is released
     4e.2b: read get_fields | get_attachment name | has_form | has_xfa | has_form_on_page p: a substring of the
       text (JSON, attachment bytes) | 0 or 1 | a status; 4e.2c: get_pages_showing_field name: the views' page
       numbers, read after the editor is released | a status
     view p what: get_page(p) (its status when refused), then the then= edit, then (except for get_page_no) the
       editor is released and the view read: page_no | rotation | user_unit (a number) | box name (left bottom right top) | annotations (a
       substring) | get_page_no (the editor's) | get_page_no_other (another editor's) | a status
     4f.2: annotate p json: add_annotation's created annotation (a substring) | a status
     4f.1: reopen open|append password: to_bytes() as a new source with the password token ("-": none), opened by
       an editor (ok, its page count, the /R and /P it reads) or appended to an empty editor (ok, the page count) |
       a status */
/* DPDF_BOX_* of a box name, 0 for another name. */
static int32_t box_kind(const char* name)
{
    static const char* const boxes[] = {"media", "crop", "bleed", "trim", "art"};
    int b;
    for (b = 0; b < 5; ++b) {
        if (strcmp(name, boxes[b]) == 0) {
            return b + DPDF_BOX_MEDIA;
        }
    }
    return 0;
}

static void expect_text(const row_t* r, dpdf_status s, dpdf_error_t** err, const char* text, size_t size)
{
    char got[TOKEN_LEN];
    if (is_status_name(r->exp[0])) {
        expect_status(r, s, err);
    } else if (ok(r, s, err, r->verb)) {
        size_t n = strlen(r->exp_raw), i;
        for (i = 0; i + n <= size && memcmp(text + i, r->exp_raw, n) != 0; ++i) {
        }
        if (i + n > size) {
            snprintf(got, sizeof got, "%.*s", (int)(size < TOKEN_LEN - 1 ? size : TOKEN_LEN - 1), text);
            row_fail(r, got);
        }
    }
}

static int editor_row(const row_t* r)
{
    const char* v = r->verb;
    dpdf_error_t* err = NULL;
    dpdf_source_t *source = NULL, *out = NULL, *other = NULL;
    dpdf_editor_t* editor = NULL;
    if (strcmp(v, "editor_open") == 0) {
        expect_status(r, open_editor(r, NULL, &source, &editor, &err), &err);
    } else if (strcmp(v, "editor_empty") == 0) {
        int32_t count = -1, written = -1;
        bool modified = false;
        if (ok(r, dpdf_editor_create_empty(editor_flags(r), &editor, &err), &err,
               "create_empty") &&
            ok(r, dpdf_editor_page_count(editor, &count, &err), &err, "page_count") &&
            ok(r, dpdf_editor_is_modified(editor, &modified), NULL, "is_modified") &&
            ok(r, dpdf_editor_to_bytes(editor, &out, &err), &err, "to_bytes") &&
            ok(r, dpdf_page_count(out, &written, &err), &err, "page_count of to_bytes")) {
            expect_near(r, count, r->expn[0], 0);
            expect_near(r, modified ? 1 : 0, r->expn[1], 0);
            expect_near(r, written, r->expn[2], 0);
        }
    } else if (strcmp(v, "editor_page") == 0) {
        dpdf_request_t* request = NULL;
        dpdf_render_config_t* eager = NULL;
        dpdf_page_t* page = NULL;
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open") &&
            ok(r, dpdf_request_create(0, &request, &err), &err, "request_create")) {
            dpdf_status s = apply_options(r, request, &err);
            if (s == DPDF_OK && r->nargs > 1 && strcmp(r->args[1], "eager") == 0 &&
                (eager = scale_config(r, 1.0)) != NULL) {
                s = dpdf_request_set_eager_render(request, eager, &err);
            }
            if (s == DPDF_OK) {
                s = dpdf_editor_page(editor, (int32_t)r->argn[0], request, &page, &err);
                if ((s == DPDF_OK) != (page != NULL)) {
                    row_fail(r, "out handle does not match the status");
                }
            }
            expect_status(r, s, &err);
        }
        dpdf_page_release(page);
        dpdf_render_config_release(eager);
        dpdf_request_release(request);
    } else if (strcmp(v, "edit") == 0) {
        bool modified = false;
        edit_t e;
        int i;
        int32_t page_no = 0;
        dpdf_page_view_t* held = NULL;
        memset(&e, 0, sizeof e);
        for (i = 0; i < r->nargs; ++i) {
            snprintf(e.tok[i], EDIT_TOKEN_LEN, "%s", r->args[i]);
            e.num[i] = r->argn[i];
        }
        e.n = r->nargs;
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open")) {
            const bool unchanged = r->nexp > 2 && strcmp(r->exp[2], "unchanged") == 0;
            int32_t count = 0;
            dpdf_status s;
            if (unchanged && ok(r, dpdf_editor_page_count(editor, &count, &err), &err, "page_count") && count > 0) {
                ok(r, dpdf_editor_get_page(editor, 1, &held, &err), &err, "get_page");
            }
            s = apply_edit(editor, &e, &page_no, &err);
            if (s == DPDF_ERR_INTERNAL && err == NULL) {
                row_fail(r, "unknown edit");
            }
            expect_status(r, s, &err);
            if (ok(r, dpdf_editor_is_modified(editor, &modified), NULL, "is_modified")) {
                expect_near(r, modified ? 1 : 0, r->expn[1], 0);
            }
            if (unchanged) {
                expect_unchanged(r, editor, held);
            } else if (r->nexp > 2) {
                expect_near(r, page_no, r->expn[2], 0);
            }
        }
        dpdf_page_view_release(held);
    } else if (strcmp(v, "annotate") == 0) { /* 4f.2: add_annotation's created annotation */
        char json[TOKEN_LEN];
        char* created = NULL;
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open")) {
            dpdf_status s = dpdf_editor_add_annotation(editor, (int32_t)r->argn[0],
                                                       json_token(r->args[1], json, sizeof json), &created, &err);
            expect_text(r, s, &err, created, created ? strlen(created) : 0);
        }
        dpdf_text_release(created);
    } else if (strcmp(v, "read") == 0) {
        const char* what = r->args[0];
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open")) {
            if (strcmp(what, "get_fields") == 0 || strcmp(what, "get_attachment") == 0) {
                char* json = NULL;
                uint8_t* data = NULL;
                size_t size = 0;
                dpdf_status s = strcmp(what, "get_fields") == 0
                                    ? dpdf_editor_get_fields(editor, &json, &err)
                                    : dpdf_editor_get_attachment(editor, r->args[1], &data, &size, &err);
                if (json != NULL) {
                    size = strlen(json);
                }
                expect_text(r, s, &err, json ? json : (const char*)data, size);
                dpdf_text_release(json);
                dpdf_bytes_release(data);
            } else if (strcmp(what, "get_pages_showing_field") == 0) {
                dpdf_page_view_t** views = NULL;
                size_t count = 0, i;
                dpdf_status s = dpdf_editor_get_pages_showing_field(editor, r->args[1], &views, &count, &err);
                if (is_status_name(r->exp[0])) {
                    expect_status(r, s, &err);
                } else if (ok(r, s, &err, what)) {
                    dpdf_editor_release(editor); /* the views keep it */
                    editor = NULL;
                    if ((int)count != r->nexp) {
                        row_fail(r, "view count");
                    }
                    for (i = 0; i < count && (int)i < r->nexp; ++i) {
                        int32_t n = 0;
                        if (ok(r, dpdf_page_view_page_no(views[i], &n, &err), &err, "page_no")) {
                            expect_near(r, n, r->expn[i], 0);
                        }
                    }
                }
                dpdf_page_views_release(views, count);
            } else {
                bool has = false;
                dpdf_status s = strcmp(what, "has_form") == 0  ? dpdf_editor_has_form(editor, &has, &err)
                                : strcmp(what, "has_xfa") == 0 ? dpdf_editor_has_xfa(editor, &has, &err)
                                                               : dpdf_editor_has_form_on_page(
                                                                     editor, (int32_t)r->argn[1], &has, &err);
                if (is_status_name(r->exp[0])) {
                    expect_status(r, s, &err);
                } else if (ok(r, s, &err, what)) {
                    expect_near(r, has ? 1 : 0, r->expn[0], 0);
                }
            }
        }
    } else if (strcmp(v, "view") == 0) {
        const char* what = r->args[1];
        dpdf_page_view_t* view = NULL;
        dpdf_editor_t* another = NULL;
        dpdf_source_t* another_source = NULL;
        int32_t result = 0;
        dpdf_status got = DPDF_OK;
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open") &&
            (got = dpdf_editor_get_page(editor, (int32_t)r->argn[0], &view, &err)) != DPDF_OK) {
            expect_status(r, got, &err); /* get_page itself refused */
        } else if (view != NULL && (!r->has_then || ok(r, apply_edit(editor, &r->then, &result, &err), &err, "then"))) {
            dpdf_status s;
            int32_t number = 0;
            double value = 0, bounds[4] = {0, 0, 0, 0};
            char* json = NULL;
            if (strcmp(what, "get_page_no") == 0) {
                s = dpdf_editor_get_page_no(editor, view, &number, &err);
            } else if (strcmp(what, "get_page_no_other") == 0) {
                s = open_editor(r, NULL, &another_source, &another, &err);
                s = s == DPDF_OK ? dpdf_editor_get_page_no(another, view, &number, &err) : s;
            } else {
                dpdf_editor_release(editor); /* the view retains its editor */
                editor = NULL;
                s = strcmp(what, "page_no") == 0    ? dpdf_page_view_page_no(view, &number, &err)
                    : strcmp(what, "rotation") == 0 ? dpdf_page_view_rotation(view, &number, &err)
                    : strcmp(what, "user_unit") == 0 ? dpdf_page_view_user_unit(view, &value, &err)
                    : strcmp(what, "box") == 0
                        ? dpdf_page_view_box(view, box_kind(r->args[2]), bounds, &err)
                        : dpdf_page_view_annotations(view, &json, &err);
            }
            if (strcmp(what, "annotations") == 0) {
                expect_text(r, s, &err, json, json ? strlen(json) : 0);
            } else if (is_status_name(r->exp[0])) {
                expect_status(r, s, &err);
            } else if (ok(r, s, &err, what)) {
                int k;
                if (strcmp(what, "box") == 0) {
                    for (k = 0; k < 4; ++k) {
                        expect_near(r, bounds[k], r->expn[k], r->tol);
                    }
                } else {
                    expect_near(r, strcmp(what, "user_unit") == 0 ? value : number, r->expn[0], r->tol);
                }
            }
            dpdf_text_release(json);
        }
        dpdf_page_view_release(view);
        dpdf_editor_release(another);
        dpdf_source_release(another_source);
    } else if (strcmp(v, "is_modified") == 0) {
        bool modified = false;
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open") &&
            ok(r, dpdf_editor_is_modified(editor, &modified), NULL, "is_modified")) {
            expect_near(r, modified ? 1 : 0, r->expn[0], 0);
        }
    } else if (strcmp(v, "output") == 0) {
        static uint8_t file[1 << 16];
        size_t file_size = file_bytes(r, file, sizeof file);
        int to_bytes = strcmp(r->args[0], "to_bytes") == 0;
        bool modified = false, has_password = false;
        const uint8_t *data = NULL, *shared = NULL;
        size_t size = 0, shared_size = 0;
        int32_t pages = -1;
        dpdf_status counted = DPDF_OK;
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open") &&
            ok(r, (to_bytes ? dpdf_editor_to_bytes : dpdf_editor_source)(editor, &out, &err), &err, r->args[0]) &&
            ok(r, dpdf_source_bytes(out, &data, &size), NULL, "source_bytes") &&
            ok(r, dpdf_source_has_password(out, &has_password), NULL, "has_password")) {
            counted = dpdf_page_count(out, &pages, &err);
            if (to_bytes) {
                /* L204 (5): bytes only; an encrypted output needs the password, which source() has */
                if (has_password) {
                    row_fail(r, "to_bytes carries a password");
                }
                has_password = counted == DPDF_ERR_PASSWORD;
                if (has_password) {
                    dpdf_error_release(err);
                    err = NULL;
                    dpdf_source_release(other);
                    other = NULL;
                    counted = dpdf_editor_source(editor, &other, &err);
                    if (counted == DPDF_OK) {
                        counted = dpdf_page_count(other, &pages, &err);
                    }
                }
            }
        }
        if (out != NULL && ok(r, counted, &err, "page_count") &&
            ok(r, dpdf_editor_is_modified(editor, &modified), NULL, "is_modified")) {
            char got[TOKEN_LEN];
            int same_file = file_size > 0 && size == file_size && memcmp(data, file, size) == 0;
            snprintf(got, sizeof got, "%d %d %s", (int)pages, has_password ? 1 : 0, same_file ? "file" : "rewritten");
            if (strcmp(got, r->exp_raw) != 0) {
                row_fail(r, got);
            }
            if (!to_bytes) {
                /* shared, not copied (b9) */
                if (modified) {
                    ok(r, dpdf_editor_to_bytes(editor, &other, &err), &err, "to_bytes");
                }
                if (ok(r, dpdf_source_bytes(modified ? other : source, &shared, &shared_size), NULL, "source_bytes") &&
                    (shared != data || shared_size != size)) {
                    row_fail(r, "source() copies the bytes");
                }
            }
        }
    } else if (strcmp(v, "digest") == 0) {
        /* 4f.2: the page count and FNV-1a 64 of to_bytes without the trailer's /ID array (random per write);
           written uncompressed and without object streams, as the zlib build's deflate output differs (W2) */
        const uint8_t* data = NULL;
        size_t size = 0, i, id = 0, id_end = 0;
        int32_t pages = -1;
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open") &&
            ok(r, dpdf_editor_set_output_options(editor, false, DPDF_OBJECT_STREAMS_DISABLE, false, &err), &err,
               "set_output_options") &&
            ok(r, dpdf_editor_to_bytes(editor, &out, &err), &err, "to_bytes") &&
            ok(r, dpdf_source_bytes(out, &data, &size), NULL, "source_bytes") &&
            ok(r, dpdf_page_count(out, &pages, &err), &err, "page_count")) {
            char got[TOKEN_LEN];
            unsigned long long h = 0xcbf29ce484222325ULL;
            for (i = 0; i + 5 <= size; ++i) {
                if (memcmp(data + i, "/ID [", 5) == 0) {
                    id = i;
                }
            }
            for (id_end = id; id && id_end < size && data[id_end] != ']'; ++id_end) {
            }
            for (i = 0; i < size; ++i) {
                if (!id || i < id || i > id_end) {
                    h = (h ^ data[i]) * 0x100000001b3ULL;
                }
            }
            snprintf(got, sizeof got, "%d %016llx", (int)pages, h);
            if (strcmp(got, r->exp_raw) != 0) {
                row_fail(r, got);
            }
        }
    } else if (strcmp(v, "raw") == 0) {
        char* json = NULL;
        int32_t depth = (int32_t)r->argn[r->nargs - 1];
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open")) {
            dpdf_status s = strcmp(r->args[0], "get_object") == 0
                                ? dpdf_editor_get_object(editor, (int32_t)r->argn[1], depth, &json, &err)
                            : strcmp(r->args[0], "trailer") == 0 ? dpdf_editor_trailer(editor, depth, &json, &err)
                                                                 : dpdf_editor_root_object(editor, depth, &json, &err);
            if ((s == DPDF_OK) != (json != NULL)) {
                row_fail(r, "out text does not match the status");
            }
            if (is_status_name(r->exp[0])) {
                expect_status(r, s, &err);
            } else if (ok(r, s, &err, r->args[0]) && strstr(json, r->exp_raw) == NULL) {
                row_fail(r, json);
            }
        }
        dpdf_text_release(json);
    } else if (strcmp(v, "reopen") == 0) {
        dpdf_editor_t* again = NULL;
        dpdf_document_info_t* info = NULL;
        const uint8_t* data = NULL;
        size_t size = 0;
        int open = strcmp(r->args[0], "open") == 0;
        int parse = strcmp(r->args[0], "parse") == 0; /* 5c: the page count and a parser load (ok, pages) */
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open") &&
            ok(r, dpdf_editor_to_bytes(editor, &out, &err), &err, "to_bytes") &&
            ok(r, dpdf_source_bytes(out, &data, &size), NULL, "source_bytes")) {
            dpdf_status s = token_source(NULL, data, size, r->args[1], &other, &err);
            int32_t pages = 0;
            if (s == DPDF_OK && parse) {
                dpdf_parser_t* parser = NULL;
                uint64_t doc = 0;
                s = dpdf_page_count(other, &pages, &err);
                if (s == DPDF_OK) {
                    s = dpdf_parser_create(1, 1, 0, &parser, &err);
                }
                if (s == DPDF_OK) {
                    s = dpdf_parser_load(parser, other, &doc, &err);
                }
                dpdf_parser_release(parser);
            } else if (s == DPDF_OK) {
                s = open ? dpdf_editor_open(other, DPDF_EDITOR_PRESERVE_PAGE_LABELS, &again, &err)
                         : dpdf_editor_create_empty(DPDF_EDITOR_PRESERVE_PAGE_LABELS, &again, &err);
            }
            if (s == DPDF_OK && !open && !parse) {
                s = dpdf_editor_append(again, other, NULL, 0, 0, true, NULL, &err);
            }
            if (s != DPDF_OK || is_status_name(r->exp_raw)) {
                expect_status(r, s, &err);
            } else if (parse) {
                char got[TOKEN_LEN];
                snprintf(got, sizeof got, "ok %d", (int)pages);
                if (strcmp(got, r->exp_raw) != 0) {
                    row_fail(r, got);
                }
            } else {
                char got[TOKEN_LEN];
                bool encrypted = false;
                int32_t v[6] = {0};
                if (ok(r, dpdf_editor_page_count(again, &pages, &err), &err, "page_count") &&
                    ok(r, dpdf_editor_info(again, &info, &err), &err, "info") &&
                    ok(r, dpdf_document_info_encryption(info, &encrypted, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]),
                       NULL, "encryption")) {
                    if (open) {
                        snprintf(got, sizeof got, "ok %d %d %d", (int)pages, (int)v[0], (int)v[2]);
                    } else {
                        snprintf(got, sizeof got, "ok %d", (int)pages);
                    }
                    if (strcmp(got, r->exp_raw) != 0) {
                        row_fail(r, got);
                    }
                }
            }
        }
        dpdf_document_info_release(info);
        dpdf_editor_release(again);
    } else if (strcmp(v, "write_path") == 0) {
        /* 4f.3: write_to_path to a target (new, replace: over a file; dir, missing, empty: refused), then the file
           read back with the password token (ok, pages) */
        const char* file = "dpdf-write-row.pdf"; /* in the working directory */
        const char* t = r->args[0];
        const char* target = strcmp(t, "dir") == 0       ? "."
                             : strcmp(t, "missing") == 0 ? "dpdf-no-such-dir/out.pdf"
                             : strcmp(t, "empty") == 0   ? ""
                                                         : file;
        int32_t pages = 0;
        remove(file);
        if (strcmp(t, "replace") == 0) {
            FILE* f = fopen(file, "wb");
            if (f == NULL || fputs("original", f) < 0 || fclose(f) != 0) {
                row_fail(r, "cannot create the file to replace");
            }
        }
        if (ok(r, open_editor(r, NULL, &source, &editor, &err), &err, "editor_open")) {
            dpdf_status s = dpdf_editor_write_to_path(editor, target, &err);
            if (s == DPDF_OK) {
                s = token_source(target, NULL, 0, r->args[1], &other, &err);
            }
            if (s == DPDF_OK) {
                s = dpdf_page_count(other, &pages, &err);
            }
            if (s != DPDF_OK || is_status_name(r->exp_raw)) {
                expect_status(r, s, &err);
            } else {
                char got[TOKEN_LEN];
                snprintf(got, sizeof got, "ok %d", (int)pages);
                if (strcmp(got, r->exp_raw) != 0) {
                    row_fail(r, got);
                }
            }
        }
        remove(file);
    } else if (strcmp(v, "editor_lifetime") == 0) {
        doc_t d;
        dpdf_table_t* table = NULL;
        dpdf_column_t col, text;
        dpdf_render_config_t* config = scale_config(r, 1.0);
        dpdf_page_t* page = NULL;
        dpdf_image_t *image = NULL, *again = NULL;
        dpdf_document_info_t* info = NULL;
        dpdf_span_t version = {NULL, 0};
        int32_t level = 0;
        const uint8_t* data = NULL;
        size_t size = 0;
        if (config && open_doc(r, 1, true, NULL, &d)) {
            page = page_of(r, &d, 0);
            table = table_of(r, &d);
            if (page && table && column_of(r, table, r->args[2], &col) && column_of(r, table, "text", &text) &&
                (image = render_with(r, page, config)) != NULL &&
                ok(r, doc_info(&d, &info, &err), &err, "editor_info") &&
                ok(r, dpdf_editor_source(d.editor, &out, &err), &err, "editor_source") &&
                ok(r, dpdf_source_bytes(out, &data, &size), NULL, "source_bytes")) {
                uint64_t image_sum = image_checksum(image), bytes_sum = checksum(data, size);
                char version_text[TOKEN_LEN];
                const dpdf_span_t* span;
                dpdf_document_info_version(info, &version, &level);
                snprintf(version_text, sizeof version_text, "%.*s", (int)version.length, (const char*)version.data);
                dpdf_page_retain(page);
                close_doc(&d); /* the editor, its source and the other pages go */
                span = (const dpdf_span_t*)row_at(&text, 0);
                expect_near(r, *(const double*)row_at(&col, 0), r->expn[0], r->tol);
                if (span->length != (int64_t)strlen(r->exp[1]) ||
                    memcmp(span->data, r->exp[1], (size_t)span->length) != 0) {
                    row_fail(r, "text after release");
                }
                again = render_with(r, page, config);
                if (again == NULL || image_checksum(again) != image_sum) {
                    row_fail(r, "render after release");
                }
                if (!ok(r, dpdf_document_info_version(info, &version, &level), NULL, "version") ||
                    version.length != (int64_t)strlen(version_text) ||
                    memcmp(version.data, version_text, (size_t)version.length) != 0) {
                    row_fail(r, "info after release");
                }
                if (checksum(data, size) != bytes_sum) {
                    row_fail(r, "source bytes after release");
                }
                dpdf_page_release(page);
            }
            close_doc(&d);
        }
        dpdf_image_release(image);
        dpdf_image_release(again);
        dpdf_document_info_release(info);
        dpdf_table_release(table);
        dpdf_render_config_release(config);
    } else {
        return 0;
    }
    dpdf_source_release(other);
    dpdf_source_release(out);
    dpdf_editor_release(editor);
    dpdf_source_release(source);
    return 1;
}

static void run_row(const row_t* r)
{
    doc_t d;
    dpdf_error_t* err = NULL;
    dpdf_render_config_t* eager_config = NULL; /* view_after_release's eager render */
    const char* v = r->verb;

    if (strcmp(v, "abi_version") == 0) {
        if (dpdf_abi_version() != (uint32_t)r->expn[0] || DPDF_ABI_VERSION != dpdf_abi_version()) {
            row_fail(r, "abi version");
        }
        return;
    }
    if (strcmp(v, "version") == 0) {
        if (strcmp(dpdf_version(), r->exp[0]) != 0) {
            row_fail(r, dpdf_version());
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
            if (!ok(r, dpdf_parser_create(1, 1, 0, &parser, &err), &err, "parser_create")) {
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
        dpdf_status s = dpdf_parser_create((int32_t)r->argn[0], (int32_t)r->argn[1], (int32_t)r->argn[2], &parser,
                                                  &err);
        if ((s == DPDF_OK) != (parser != NULL)) {
            row_fail(r, "out handle does not match the status");
        }
        dpdf_parser_release(parser);
        expect_status(r, s, &err);
        return;
    }
    if (run_contract_row(r)) {
        return;
    }
    if (r->editor && editor_row(r)) {
        return;
    }
    if (strcmp(v, "load_error") == 0) {
        char path[2048];
        dpdf_source_t* source = NULL;
        dpdf_parser_t* parser = NULL;
        uint64_t doc = 0;
        fixture_path(r, path, sizeof path);
        if (ok(r, token_source(path, NULL, 0, r->nargs ? r->args[0] : NULL, &source, &err), &err,
               "source_from_file") &&
            ok(r, dpdf_parser_create(1, 1, 0, &parser, &err), &err, "parser_create")) {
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
        if (ok(r, dpdf_source_from_file(path, 0, NULL, 0, &source, &err), &err, "source_from_file") &&
            ok(r, dpdf_parser_create(1, 1, 0, &parser, &err), &err, "parser_create") &&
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
        if (ok(r, dpdf_source_from_bytes(buffer, size, 0, NULL, 0, &source, &err), &err, "source_from_bytes")) {
            memset(buffer, 0, size);
            if (ok(r, dpdf_parser_create(1, 1, 0, &parser, &err), &err, "parser_create") &&
                ok(r, dpdf_parser_load(parser, source, &doc, &err), &err, "parser_load") &&
                ok(r, dpdf_parser_page_count(parser, doc, &count, &err), &err, "page_count")) {
                expect_near(r, count, r->expn[0], 0);
            }
        }
        dpdf_parser_release(parser);
        dpdf_source_release(source);
        return;
    }

    if (strcmp(v, "eager") == 0 || strcmp(v, "render_after_eager") == 0) {
        render_row(r);
        return;
    }
    if (strcmp(v, "timing_sum") == 0) {
        timing_sum_row(r);
        return;
    }

    /* the verbs below read a fully parsed document; view_after_release's is rendered eagerly */
    {
        int32_t threads = (strcmp(v, "run_order") == 0) ? (int32_t)r->argn[0] : 2;
        bool renderable = strcmp(v, "render_unrenderable") != 0;
        if (strcmp(v, "view_after_release") == 0) {
            eager_config = scale_config(r, 1.0);
        }
        if (strcmp(v, "crop") == 0 && strcmp(r->args[1], "-") != 0) {
            eager_config = scale_config(r, r->argn[1]); /* crop's eager render */
        }
        if (!open_doc(r, threads, renderable, eager_config, &d)) {
            dpdf_render_config_release(eager_config);
            return;
        }
    }

    if (strcmp(v, "run_total") == 0) {
        expect_near(r, (double)d.total, r->expn[0], 0);
    } else if (strcmp(v, "run_order") == 0) {
        int i;
        qsort(d.order, (size_t)d.npages, sizeof d.order[0], cmp_int); /* no order is promised (L62) */
        if (d.npages != r->nexp) {
            row_fail(r, "page count of the run");
        }
        for (i = 0; i < d.npages && i < r->nexp; ++i) {
            expect_near(r, d.order[i], r->expn[i], 0);
        }
    } else if (strcmp(v, "rows") == 0 && is_status_name(r->exp[0])) {
        /* the table cannot be opened: content switched off (4b.2), a kind of the other owner (4d.1) */
        dpdf_page_t* page = is_doc(r) ? NULL : page_of(r, &d, 0);
        dpdf_table_t* table = NULL;
        if (is_doc(r)) {
            expect_status(r, info_table(&d, r->args[1], &table, &err), &err);
        } else if (page) {
            expect_status(r, dpdf_page_table(page, table_kind(r->args[1]), &table, &err), &err);
        }
        dpdf_table_release(table);
    } else if (strcmp(v, "rows") == 0) {
        dpdf_table_t* table = table_of(r, &d);
        int64_t n = -1;
        if (table && ok(r, dpdf_table_row_count(table, &n), NULL, "row_count")) {
            expect_near(r, (double)n, r->expn[0], 0);
        }
        dpdf_table_release(table);
    } else if (strcmp(v, "text") == 0) {
        /* field `text` unless args[3] names one; row `*` is any row; `-` expects "" */
        dpdf_table_t* table = table_of(r, &d);
        dpdf_column_t col;
        int any = strcmp(r->args[2], "*") == 0;
        int64_t i = any ? 0 : (int64_t)r->argn[2];
        const char* want = strcmp(r->exp_raw, "-") == 0 ? "" : r->exp_raw;
        if (table && column_of(r, table, r->nargs > 3 ? r->args[3] : "text", &col)) {
            int found = 0;
            int64_t k;
            for (k = any ? 0 : i; col.dtype == DPDF_DTYPE_SPAN_UTF8 && k < col.length && !found; ++k) {
                const dpdf_span_t* span = (const dpdf_span_t*)row_at(&col, k);
                found = span->length == (int64_t)strlen(want) && memcmp(span->data, want, (size_t)span->length) == 0;
                if (!any) {
                    break;
                }
            }
            if (!found) {
                row_fail(r, "text");
            }
        }
        dpdf_table_release(table);
    } else if (strcmp(v, "info") == 0) {
        /* a DocumentInfo scalar (4d.1): language (the text | absent), xmp (the byte count and the first
           four bytes in hex | absent), marked (0 | 1); unknown_doc, call: the status of document_info for
           another document id, for this one (L97). 4d.2:
           version (version, extension level), encryption (encrypted, R, V, P, the three methods),
           page_label n (the label | status), page_layout, page_mode, viewer_preferences (text | absent);
           4f.1: xmp_text (the byte count, then the first 48 bytes of the text | absent); 5b.1: structure_tree
           (the same) */
        dpdf_document_info_t* info = NULL;
        if (strcmp(r->args[0], "unknown_doc") == 0) {
            expect_status(r, dpdf_parser_document_info(d.parser, d.doc + 1, &info, &err), &err);
        } else if (strcmp(r->args[0], "call") == 0) {
            expect_status(r, doc_info(&d, &info, &err), &err);
        } else if (strcmp(r->args[0], "page_label") == 0 && is_status_name(r->exp[0])) {
            dpdf_span_t span = {NULL, 0};
            if (ok(r, doc_info(&d, &info, &err), &err, "document_info")) {
                expect_status(r, dpdf_document_info_page_label(info, (int32_t)r->argn[1], &span, &err), &err);
            }
        } else if (ok(r, doc_info(&d, &info, &err), &err, "document_info")) {
            char got[TOKEN_LEN] = "absent";
            bool has = false;
            dpdf_span_t span = {NULL, 0};
            dpdf_status (*optional_text)(const dpdf_document_info_t*, bool*, dpdf_span_t*) =
                strcmp(r->args[0], "page_layout") == 0          ? dpdf_document_info_page_layout
                : strcmp(r->args[0], "page_mode") == 0          ? dpdf_document_info_page_mode
                : strcmp(r->args[0], "viewer_preferences") == 0 ? dpdf_document_info_viewer_preferences
                                                                : NULL;
            if (optional_text) {
                if (ok(r, optional_text(info, &has, &span), NULL, r->args[0]) && has) {
                    snprintf(got, sizeof got, "%.*s", (int)span.length, (const char*)span.data);
                }
            } else if (strcmp(r->args[0], "version") == 0) {
                int32_t level = -1;
                if (ok(r, dpdf_document_info_version(info, &span, &level), NULL, "version")) {
                    snprintf(got, sizeof got, "%.*s %d", (int)span.length, (const char*)span.data, (int)level);
                }
            } else if (strcmp(r->args[0], "encryption") == 0) {
                int32_t v[7] = {-1, -1, -1, -1, -1, -1, -1};
                if (ok(r, dpdf_document_info_encryption(info, &has, &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]), NULL,
                       "encryption")) {
                    snprintf(got, sizeof got, "%d %d %d %d %d %d %d", has ? 1 : 0, (int)v[1], (int)v[2], (int)v[3],
                             (int)v[4], (int)v[5], (int)v[6]);
                }
            } else if (strcmp(r->args[0], "page_label") == 0) {
                if (ok(r, dpdf_document_info_page_label(info, (int32_t)r->argn[1], &span, &err), &err, "page_label")) {
                    snprintf(got, sizeof got, "%.*s", (int)span.length, (const char*)span.data);
                }
            } else if (strcmp(r->args[0], "language") == 0) {
                if (ok(r, dpdf_document_info_language(info, &has, &span), NULL, "language") && has) {
                    snprintf(got, sizeof got, "%.*s", (int)span.length, (const char*)span.data);
                }
            } else if (strcmp(r->args[0], "xmp") == 0) {
                const uint8_t* b = NULL;
                size_t size = 0;
                if (ok(r, dpdf_document_info_xmp(info, &has, &b, &size), NULL, "xmp") && has) {
                    if (size < 4) {
                        snprintf(got, sizeof got, "%u", (unsigned)size);
                    } else {
                        snprintf(got, sizeof got, "%u %02x%02x%02x%02x", (unsigned)size, b[0], b[1], b[2], b[3]);
                    }
                }
            } else if (strcmp(r->args[0], "xmp_text") == 0 || strcmp(r->args[0], "structure_tree") == 0) {
                /* 4f.1: the byte count, the first 48 bytes; 5b.1: structure_tree the same */
                dpdf_status (*read)(const dpdf_document_info_t*, bool*, dpdf_span_t*) =
                    strcmp(r->args[0], "xmp_text") == 0 ? dpdf_document_info_xmp_text
                                                        : dpdf_document_info_structure_tree;
                if (ok(r, read(info, &has, &span), NULL, r->args[0]) && has) {
                    snprintf(got, sizeof got, "%u %.*s", (unsigned)span.length,
                             (int)(span.length < 48 ? span.length : 48), (const char*)span.data);
                }
            } else if (strcmp(r->args[0], "marked") == 0) {
                if (ok(r, dpdf_document_info_marked(info, &has), NULL, "marked")) {
                    snprintf(got, sizeof got, "%d", has ? 1 : 0);
                }
            }
            if (strcmp(got, r->exp_raw) != 0) {
                row_fail(r, got);
            }
        }
        dpdf_document_info_release(info);
    } else if (strcmp(v, "geometry") == 0) {
        dpdf_page_t* page = page_of(r, &d, 0);
        const char* what = r->args[1];
        static const char* const boxes[] = {"media", "crop", "bleed", "trim", "art"};
        double got[4] = {0, 0, 0, 0};
        int n = 0, b;
        for (b = 0; b < 5 && page; ++b) {
            if (strcmp(what, boxes[b]) == 0) {
                n = ok(r, dpdf_page_box(page, b + DPDF_BOX_MEDIA, &got[0], &got[1], &got[2], &got[3], &err), &err,
                       "page_box") ? 4 : -1;
            }
        }
        if (page && n == 0) {
            int32_t rotation = 0;
            if (strcmp(what, "size") == 0) {
                n = dpdf_page_size(page, &got[0], &got[1]) == DPDF_OK ? 2 : -1;
            } else if (strcmp(what, "rotation") == 0) {
                n = dpdf_page_rotation(page, &rotation) == DPDF_OK ? 1 : -1;
                got[0] = rotation;
            } else if (strcmp(what, "user_unit") == 0) {
                n = dpdf_page_user_unit(page, &got[0]) == DPDF_OK ? 1 : -1;
            }
        }
        if (page && n != r->nexp) {
            row_fail(r, "geometry");
        } else {
            for (b = 0; b < n; ++b) {
                expect_near(r, got[b], r->expn[b], r->tol);
            }
        }
    } else if (strcmp(v, "user_space") == 0) {
        /* page rect|point from|to|round values: the converters (5c part 2); round is from(to(v)) */
        dpdf_page_t* page = page_of(r, &d, 0);
        const int point = strcmp(r->args[1], "point") == 0;
        const char* how = r->args[2];
        const double* a = &r->argn[3];
        double in[4], out[4];
        int b;
        for (b = 0; b < 4; ++b) {
            in[b] = point ? a[b % 2] : a[b];
        }
        if (page && strcmp(how, "from") != 0 &&
            ok(r, dpdf_page_to_user_space(page, in[0], in[1], in[2], in[3], &out[0], &out[1], &out[2], &out[3], &err),
               &err, "to_user_space")) {
            memcpy(in, out, sizeof in);
        }
        if (page && strcmp(how, "to") != 0 &&
            ok(r, dpdf_page_from_user_space(page, in[0], in[1], in[2], in[3], &out[0], &out[1], &out[2], &out[3],
                                            &err), &err, "from_user_space")) {
            memcpy(in, out, sizeof in);
        }
        if (page && r->nexp != (point ? 2 : 4)) {
            row_fail(r, "user_space");
        } else if (page) {
            for (b = 0; b < r->nexp; ++b) {
                expect_near(r, in[b], r->expn[b], r->tol);
            }
        }
    } else if (strcmp(v, "annotations") == 0) {
        /* page -> index:subtype of each row of the annotation table (5c part 2, L195 (4), L199). Also checked: the
           editor view's table has the same rows by index with the same raw rect; the page-frame rect is
           from_user_space of the raw rect (NaN when it has a NaN); each widget and link row's `annotation` names a
           row of that subtype with its box */
        dpdf_page_t* page = page_of(r, &d, 0);
        dpdf_source_t* vsource = NULL;
        dpdf_editor_t* veditor = NULL;
        dpdf_page_view_t* view = NULL;
        dpdf_table_t *table = NULL, *vtable = NULL;
        static const char* const raw[] = {"rect_x0", "rect_y0", "rect_x1", "rect_y1"};
        static const char* const box[] = {"x0", "y0", "x1", "y1"};
        static const char* const subsets[] = {"widgets", "/Widget", "hyperlinks", "/Link"};
        dpdf_column_t index, vindex, subtype, vsubtype, rect[4], vrect[4], frame[4], probe;
        char got[EXP_LEN] = "";
        int64_t n = 0, vn = -1, i;
        int b, s, ready = page &&
            (d.editor || ok(r, open_editor(r, NULL, &vsource, &veditor, &err), &err, "editor_open")) &&
            ok(r, dpdf_editor_get_page(d.editor ? d.editor : veditor, (int32_t)r->argn[0], &view, &err), &err,
               "get_page") &&
            ok(r, dpdf_page_table(page, DPDF_TABLE_ANNOTATIONS, &table, &err), &err, "page_table") &&
            ok(r, dpdf_page_view_annotation_table(view, &vtable, &err), &err, "view_annotation_table") &&
            dpdf_table_row_count(table, &n) == DPDF_OK && dpdf_table_row_count(vtable, &vn) == DPDF_OK &&
            column_of(r, table, "index", &index) && column_of(r, vtable, "index", &vindex) &&
            column_of(r, table, "subtype", &subtype) && column_of(r, vtable, "subtype", &vsubtype);
        for (b = 0; b < 4 && ready; ++b) {
            ready = column_of(r, table, raw[b], &rect[b]) && column_of(r, vtable, raw[b], &vrect[b]) &&
                    column_of(r, table, box[b], &frame[b]);
        }
        if (ready && dpdf_table_column(vtable, "x0", &probe, &err) == DPDF_OK) {
            row_fail(r, "the view's table has a page-frame box");
        }
        dpdf_error_release(err);
        err = NULL;
        if (ready && vn != n) {
            row_fail(r, "the view's row count");
            ready = 0;
        }
        for (i = 0; ready && i < n; ++i) {
            const dpdf_span_t* st = (const dpdf_span_t*)row_at(&subtype, i);
            const dpdf_span_t* vst = (const dpdf_span_t*)row_at(&vsubtype, i);
            double in[4], want[4], out[4];
            int nan = 0;
            size_t len = strlen(got);
            snprintf(got + len, sizeof got - len, "%s%d:%.*s", i ? " " : "", *(const int32_t*)row_at(&index, i),
                     (int)st->length, (const char*)st->data);
            if (*(const int32_t*)row_at(&vindex, i) != *(const int32_t*)row_at(&index, i) ||
                vst->length != st->length || memcmp(vst->data, st->data, (size_t)st->length) != 0) {
                row_fail(r, "the view's row differs");
            }
            for (b = 0; b < 4; ++b) {
                in[b] = *(const double*)row_at(&rect[b], i);
                nan |= isnan(in[b]);
                expect_near(r, *(const double*)row_at(&vrect[b], i), in[b], 0);
            }
            if (nan) {
                want[0] = want[1] = want[2] = want[3] = NAN;
            } else if (!ok(r, dpdf_page_from_user_space(page, in[0], in[1], in[2], in[3], &want[0], &want[1],
                                                        &want[2], &want[3], &err), &err, "from_user_space")) {
                break;
            }
            for (b = 0; b < 4; ++b) {
                out[b] = *(const double*)row_at(&frame[b], i);
                expect_near(r, out[b], want[b], 0);
            }
        }
        for (s = 0; ready && s < 4; s += 2) {
            dpdf_table_t* part = NULL;
            dpdf_column_t at, pbox[4];
            int64_t pn = 0, k, j;
            int fine = ok(r, dpdf_page_table(page, table_kind(subsets[s]), &part, &err), &err, "page_table") &&
                       dpdf_table_row_count(part, &pn) == DPDF_OK && column_of(r, part, "annotation", &at);
            for (b = 0; b < 4 && fine; ++b) {
                fine = column_of(r, part, box[b], &pbox[b]);
            }
            for (k = 0; fine && k < pn; ++k) {
                int32_t a = *(const int32_t*)row_at(&at, k);
                for (j = 0; j < n && *(const int32_t*)row_at(&index, j) != a; ++j) {
                }
                if (a < 0) { /* the page's /Annot key, not its /Annots */
                    continue;
                } else if (j == n) {
                    row_fail(r, "a subset row names no annotation row");
                } else {
                    const dpdf_span_t* st = (const dpdf_span_t*)row_at(&subtype, j);
                    if (st->length != (int64_t)strlen(subsets[s + 1]) ||
                        memcmp(st->data, subsets[s + 1], (size_t)st->length) != 0) {
                        row_fail(r, "a subset row names a row of another subtype");
                    }
                    for (b = 0; b < 4; ++b) {
                        expect_near(r, *(const double*)row_at(&pbox[b], k), *(const double*)row_at(&frame[b], j), 0);
                    }
                }
            }
            dpdf_table_release(part);
        }
        if (ready && strcmp(got, strcmp(r->exp_raw, "-") == 0 ? "" : r->exp_raw) != 0) {
            row_fail(r, got);
        }
        dpdf_table_release(table);
        dpdf_table_release(vtable);
        dpdf_page_view_release(view);
        dpdf_editor_release(veditor);
        dpdf_source_release(vsource);
    } else if (strcmp(v, "f64") == 0 || strcmp(v, "i32") == 0 || strcmp(v, "u8") == 0 || strcmp(v, "i64") == 0) {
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
            } else if (strcmp(v, "i64") == 0 && col.dtype == DPDF_DTYPE_I64) {
                expect_near(r, (double)*(const int64_t*)row_at(&col, i), r->expn[0], 0);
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
    } else if (strcmp(v, "axis_box") == 0) {
        /* every row's box is ordered; a cell's box is the bounds of its four corners (5c part 1, B74).
           Expected: the row count */
        static const char* const fields[] = {"x0", "y0", "x1", "y1", "r_x0", "r_y0", "r_x1", "r_y1",
                                             "r_x2", "r_y2", "r_x3", "r_y3"};
        const int n = table_kind(r->args[1]) <= DPDF_TABLE_LINE_CELLS ? 12 : 4;
        dpdf_table_t* table = table_of(r, &d);
        dpdf_column_t col[12];
        int k, have = table != NULL;
        for (k = 0; k < n && have; ++k) {
            have = column_of(r, table, fields[k], &col[k]);
        }
        if (have) {
            int64_t i;
            for (i = 0; i < col[0].length; ++i) {
                double v[12];
                for (k = 0; k < n; ++k) {
                    v[k] = *(const double*)row_at(&col[k], i);
                }
                if (v[0] > v[2] || v[1] > v[3]) {
                    row_fail(r, "an inverted box");
                    break;
                }
                if (n == 12 && (v[0] != fmin(fmin(v[4], v[6]), fmin(v[8], v[10])) ||
                                v[1] != fmin(fmin(v[5], v[7]), fmin(v[9], v[11])) ||
                                v[2] != fmax(fmax(v[4], v[6]), fmax(v[8], v[10])) ||
                                v[3] != fmax(fmax(v[5], v[7]), fmax(v[9], v[11])))) {
                    row_fail(r, "the box is not the bounds of the corners");
                    break;
                }
            }
            expect_near(r, (double)col[0].length, r->expn[0], 0);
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
        if (page && is_status_name(r->exp[0])) {
            expect_status(r, dpdf_page_intersects(page, r->argn[2], r->argn[3], r->argn[4], r->argn[5], mask, &hit,
                                                  &err), &err);
        } else if (page && ok(r, dpdf_page_intersects(page, r->argn[2], r->argn[3], r->argn[4], r->argn[5], mask,
                                                      &hit, &err), &err, "intersects")) {
            expect_near(r, hit ? 1 : 0, r->expn[0], 0);
        }
    } else if (strcmp(v, "page_text") == 0) {
        /* read after the run, parser and source are released: the text is the page's (closure item 3) */
        dpdf_page_t* page = page_of(r, &d, 0);
        int32_t mode = strcmp(r->args[1], "plain") == 0    ? DPDF_TEXT_PLAIN
                       : strcmp(r->args[1], "layout") == 0 ? DPDF_TEXT_LAYOUT
                                                           : 9;
        dpdf_span_t span = {NULL, 0};
        dpdf_status s;
        if (page) {
            dpdf_page_retain(page);
            close_doc(&d);
            s = dpdf_page_text(page, mode, &span, &err);
            if (is_status_name(r->exp[0])) {
                expect_status(r, s, &err);
            } else if (ok(r, s, &err, "page_text")) {
                char want[TOKEN_LEN];
                size_t n = 0, k;
                for (k = 0; r->exp_raw[k] != '\0'; ++k) { /* the expected text with \n for a newline */
                    if (r->exp_raw[k] == '\\' && r->exp_raw[k + 1] == 'n') {
                        want[n++] = '\n';
                        ++k;
                    } else {
                        want[n++] = r->exp_raw[k];
                    }
                }
                if (span.length != (int64_t)n || memcmp(span.data, want, n) != 0) {
                    row_fail(r, "page text");
                }
            }
            dpdf_page_release(page);
        }
    } else if (strcmp(v, "shape_lines") == 0 || strcmp(v, "connected_bounds") == 0) {
        /* the boxes x0 y0 x1 y1, ... of a box table, or the expected status */
        dpdf_page_t* page = page_of(r, &d, 0);
        dpdf_table_t* table = NULL;
        dpdf_status s = DPDF_OK;
        if (page && v[0] == 's') {
            s = dpdf_page_shape_lines(page, r->argn[1] != 0, r->argn[2] != 0, r->argn[3], &table, &err);
        } else if (page) {
            s = dpdf_page_connected_shape_bounds(page, r->argn[1], &table, &err);
        }
        if (page && r->nexp > 0 && is_status_name(r->exp[0])) {
            expect_status(r, s, &err);
        } else if (page && ok(r, s, &err, v)) {
            static const char* const fields[] = {"x0", "y0", "x1", "y1"};
            dpdf_column_t col[4];
            int64_t n = -1, i;
            int b, got = ok(r, dpdf_table_row_count(table, &n), NULL, "row_count");
            for (b = 0; b < 4 && got; ++b) {
                got = column_of(r, table, fields[b], &col[b]);
                if (got && (col[b].dtype != DPDF_DTYPE_F64 || col[b].stride != (int64_t)sizeof(double))) {
                    row_fail(r, "not a contiguous f64 column");
                }
            }
            if (got && n * 4 != r->nexp) {
                row_fail(r, "box count");
            } else if (got) {
                for (i = 0; i < n; ++i) {
                    for (b = 0; b < 4; ++b) {
                        expect_near(r, *(const double*)row_at(&col[b], i), r->expn[4 * i + b], r->tol);
                    }
                }
            }
        }
        dpdf_table_release(table);
    } else if (strcmp(v, "decoded_image") == 0) {
        /* page index (5c part 2, L195 (5)) -> width height and the FNV-1a 64 of the pixels ("-": not compared) */
        dpdf_page_t* page = page_of(r, &d, 0);
        dpdf_image_t* image = NULL;
        dpdf_status s = page ? dpdf_page_decoded_image(page, (size_t)r->argn[1], &image, &err) : DPDF_OK;
        if (page && (is_status_name(r->exp[0]) || strcmp(r->exp[0], "unsupported") == 0)) {
            expect_status(r, s, &err);
        } else if (page && ok(r, s, &err, "decoded_image")) {
            int32_t w = 0, h = 0, format = 0;
            int64_t stride = 0;
            char hex[32];
            dpdf_image_info(image, &w, &h, &stride, &format);
            expect_near(r, w, r->expn[0], 0);
            expect_near(r, h, r->expn[1], 0);
            const uint8_t* px = NULL;
            size_t size = 0, i;
            uint64_t fnv = 0xcbf29ce484222325ull; /* FNV-1a 64 (checksum() above is only a before/after value) */
            dpdf_image_pixels(image, &px, &size);
            for (i = 0; i < size; ++i) {
                fnv = (fnv ^ px[i]) * 0x100000001b3ull;
            }
            snprintf(hex, sizeof hex, "%016llx", (unsigned long long)fnv);
            if (format != DPDF_PIXEL_RGBA8 || stride != (int64_t)w * 4 ||
                (strcmp(r->exp[2], "-") != 0 && strcmp(r->exp[2], hex) != 0)) {
                row_fail(r, hex);
            }
        }
        dpdf_image_release(image);
    } else if (strcmp(v, "crop") == 0) {
        /* page eager|- scale x0 y0 x1 y1 (5c part 2, L194): dpdf_page_crop twice, each byte-equal to
           dpdf_page_render_with_config(scale, crop) -> width height stride */
        dpdf_page_t* page = page_of(r, &d, 0);
        dpdf_image_t *a = NULL, *b = NULL, *c = NULL;
        dpdf_render_config_t* config = NULL;
        dpdf_status s = DPDF_OK;
        if (page) {
            s = dpdf_page_crop(page, r->argn[3], r->argn[4], r->argn[5], r->argn[6], r->argn[2], &a, &err);
        }
        if (page && is_status_name(r->exp[0])) {
            expect_status(r, s, &err);
        } else if (page && ok(r, s, &err, "crop") && (config = scale_config(r, r->argn[2])) != NULL &&
                   ok(r, dpdf_page_crop(page, r->argn[3], r->argn[4], r->argn[5], r->argn[6], r->argn[2], &b, &err),
                      &err, "crop") &&
                   ok(r, dpdf_render_config_set_crop(config, r->argn[3], r->argn[4], r->argn[5], r->argn[6], &err),
                      &err, "set_crop") &&
                   (c = render_with(r, page, config)) != NULL) {
            int32_t w = 0, h = 0, format = 0;
            int64_t stride = 0;
            if (!same_pixels(a, c) || !same_pixels(b, c)) {
                row_fail(r, "crop differs from render(crop=)");
            }
            dpdf_image_info(a, &w, &h, &stride, &format);
            expect_near(r, w, r->expn[0], 0);
            expect_near(r, h, r->expn[1], 0);
            expect_near(r, (double)stride, r->expn[2], 0);
        }
        dpdf_image_release(a);
        dpdf_image_release(b);
        dpdf_image_release(c);
        dpdf_render_config_release(config);
    } else if (strcmp(v, "render") == 0 || strcmp(v, "pixel") == 0) {
        /* with render options through a render config (4c.1), else dpdf_page_render(scale) */
        dpdf_page_t* page = page_of(r, &d, 0);
        dpdf_image_t* image = NULL;
        dpdf_render_config_t* config = NULL;
        dpdf_status s = DPDF_OK;
        if (page && has_render_options(r)) {
            s = make_render_config(r, 1, &config, &err);
            if (s == DPDF_OK) {
                s = dpdf_page_render_with_config(page, config, &image, &err);
            }
            dpdf_render_config_release(config);
        } else if (page) {
            s = dpdf_page_render(page, r->argn[1], &image, &err);
        }
        if (page && is_status_name(r->exp[0])) {
            expect_status(r, s, &err);
        } else if (page && ok(r, s, &err, "render")) {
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
    } else if (strcmp(v, "encoded_name") == 0) {
        /* 4f.1: page, IMAGES row -> the image's resource name */
        dpdf_page_t* page = page_of(r, &d, 0);
        dpdf_encoded_image_t* image = NULL;
        dpdf_span_t name = {NULL, 0};
        if (page && ok(r, dpdf_page_encoded_image(page, (size_t)r->argn[1], &image, &err), &err, "encoded_image") &&
            ok(r, dpdf_encoded_image_name(image, &name), NULL, "name")) {
            char got[TOKEN_LEN];
            snprintf(got, sizeof got, "%.*s", (int)name.length, (const char*)name.data);
            if (strcmp(got, r->exp_raw) != 0) {
                row_fail(r, got);
            }
        }
        dpdf_encoded_image_release(image);
    } else if (strcmp(v, "encoded") == 0) {
        /* page, IMAGES row -> format, colour model, width, height, bits per component, byte count
           (within the tolerance), the first bytes in hex; the box is the IMAGES row's (4c.2) */
        static const char* const formats[] = {"?", "jpeg", "jpx", "jbig2", "ccitt", "raw"};
        static const char* const models[] = {"?", "gray", "rgb", "cmyk", "bilevel", "other"};
        dpdf_page_t* page = page_of(r, &d, 0);
        dpdf_encoded_image_t* image = NULL;
        dpdf_status s = DPDF_OK;
        size_t count = 0;
        if (page) {
            s = dpdf_page_encoded_image_count(page, &count, &err);
            if (s == DPDF_OK) {
                s = dpdf_page_encoded_image(page, (size_t)r->argn[1], &image, &err);
            }
        }
        if (page && is_status_name(r->exp[0])) {
            expect_status(r, s, &err);
        } else if (page && ok(r, s, &err, "encoded_image")) {
            int32_t format = 0, model = 0, w = 0, h = 0, bpc = 0;
            double box[4] = {0, 0, 0, 0};
            const uint8_t* data = NULL;
            size_t size = 0, k;
            char hex[16] = "";
            static const char* const fields[] = {"x0", "y0", "x1", "y1"};
            dpdf_table_t* table = NULL;
            int64_t rows = -1;
            int b;
            dpdf_encoded_image_info(image, &format, &model, &w, &h, &bpc, &box[0], &box[1], &box[2], &box[3]);
            dpdf_encoded_image_bytes(image, &data, &size);
            for (k = 0; k < size && k < 4; ++k) {
                snprintf(hex + 2 * k, 3, "%02x", data[k]);
            }
            if (format < 1 || format > 5 || model < 1 || model > 5 || strcmp(formats[format], r->exp[0]) != 0 ||
                strcmp(models[model], r->exp[1]) != 0) {
                row_fail(r, "format or colour model");
            }
            expect_near(r, w, r->expn[2], 0);
            expect_near(r, h, r->expn[3], 0);
            expect_near(r, bpc, r->expn[4], 0);
            expect_near(r, (double)size, r->expn[5], r->tol);
            if (strcmp(hex, r->exp[6]) != 0) {
                row_fail(r, "first bytes");
            }
            if (ok(r, dpdf_page_table(page, DPDF_TABLE_IMAGES, &table, &err), &err, "images") &&
                ok(r, dpdf_table_row_count(table, &rows), NULL, "row_count")) {
                if ((size_t)rows != count) {
                    row_fail(r, "count is not the IMAGES row count");
                }
                for (b = 0; b < 4; ++b) {
                    dpdf_column_t col;
                    if (column_of(r, table, fields[b], &col)) {
                        expect_near(r, box[b], *(const double*)row_at(&col, (int64_t)r->argn[1]), 0);
                    }
                }
            }
            dpdf_table_release(table);
        }
        dpdf_encoded_image_release(image);
    } else if (strcmp(v, "view_after_release") == 0) {
        /* the column stays valid while its table is retained, after everything else is gone; so do
           the eager image, a crop of it and (with keep_image_bytes) an encoded image's bytes (4c.2) */
        dpdf_table_t* table = table_of(r, &d);
        dpdf_column_t col, text;
        dpdf_render_config_t* cropped = scale_config(r, 1.0);
        dpdf_image_t *image = NULL, *cut = NULL;
        dpdf_encoded_image_t* encoded = NULL;
        int keep = 0, i;
        for (i = 0; i < r->nopts; ++i) {
            keep |= option_is(r->opts[i], "keep_image_bytes") && r->optn[i] != 0;
        }
        if (table && cropped && column_of(r, table, r->args[2], &col) && column_of(r, table, "text", &text) &&
            ok(r, dpdf_render_config_set_crop(cropped, 0, 0, 100, 100, &err), &err, "crop") &&
            (image = render_with(r, page_of(r, &d, 0), eager_config)) != NULL &&
            (cut = render_with(r, page_of(r, &d, 0), cropped)) != NULL &&
            (!keep || ok(r, dpdf_page_encoded_image(page_of(r, &d, 0), 0, &encoded, &err), &err, "encoded_image"))) {
            const dpdf_span_t* span;
            uint64_t image_sum = image_checksum(image), cut_sum = image_checksum(cut);
            uint64_t encoded_sum = encoded ? encoded_checksum(encoded) : 0;
            dpdf_image_t* again = render_with(r, page_of(r, &d, 0), eager_config);
            if (again == NULL || pixels_at(again) != pixels_at(image)) {
                row_fail(r, "not the eager image");
            }
            dpdf_image_release(again);
            close_doc(&d);
            span = (const dpdf_span_t*)row_at(&text, 0);
            expect_near(r, *(const double*)row_at(&col, 0), r->expn[0], r->tol);
            if (span->length != (int64_t)strlen(r->exp[1]) ||
                memcmp(span->data, r->exp[1], (size_t)span->length) != 0) {
                row_fail(r, "text after release");
            }
            dpdf_table_release(table); /* it co-owns the page content: the images must not need it */
            table = NULL;
            if (image_checksum(image) != image_sum || image_checksum(cut) != cut_sum) {
                row_fail(r, "pixels after release");
            }
            if (encoded && encoded_checksum(encoded) != encoded_sum) {
                row_fail(r, "encoded bytes after release");
            }
        }
        dpdf_encoded_image_release(encoded);
        dpdf_image_release(image);
        dpdf_image_release(cut);
        dpdf_render_config_release(cropped);
        dpdf_table_release(table);
    } else {
        row_fail(r, "unknown verb");
    }
    close_doc(&d);
    dpdf_render_config_release(eager_config);
}

/* A2 (L60): before any dpdf_set_log_level the level is ERROR: an INFO record is not delivered,
   an ERROR record is. */
static void default_level_case(void)
{
    row_t r;
    int32_t count = 0;
    dpdf_error_t* err = NULL;
    memset(&r, 0, sizeof r);
    snprintf(r.verb, sizeof r.verb, "default log level");
    if (!ok(&r, dpdf_set_log_callback(count_log, NULL, &err), &err, "set_log_callback")) {
        return;
    }
    snprintf(r.file, sizeof r.file, "slice.pdf"); /* the load logs at INFO */
    ok(&r, count_pages(&r, NULL, &count, &err), &err, "page_count");
    if (log_counts[DPDF_LOG_INFO] != 0) {
        row_fail(&r, "an INFO record at the default level");
    }
    snprintf(r.file, sizeof r.file, "not_a_pdf.bin");
    count_pages(&r, NULL, &count, &err);
    dpdf_error_release(err);
    err = NULL;
    if (log_counts[DPDF_LOG_ERROR] < 1) {
        row_fail(&r, "no ERROR record at the default level");
    }
    ok(&r, dpdf_set_log_callback(NULL, NULL, &err), &err, "unset");
}

/* 5c part 1 (L205 (5)): release_native_memory_every_n_pages reaches the engine. Each release logs one INFO
   record; a fresh parser over pages.pdf (5 pages) releases floor(5 / n) times, none at 0. A value that is
   checked and then dropped logs none. The message is not a contract; only its prefix is matched. */
static int release_records;
static void count_release(void* user_data, int32_t level, const char* message)
{
    (void)user_data;
    (void)level;
    if (strncmp(message, "released native memory", 22) == 0) {
        ++release_records;
    }
}

static void release_case(void)
{
    static const int every[] = {0, 1, 2, 5};
    size_t i;
    dpdf_error_t* err = NULL;
    for (i = 0; i < sizeof every / sizeof every[0]; ++i) {
        row_t r;
        doc_t d;
        memset(&r, 0, sizeof r);
        snprintf(r.verb, sizeof r.verb, "release count %d", every[i]);
        snprintf(r.file, sizeof r.file, "pages.pdf");
        snprintf(r.opts[0], sizeof r.opts[0], RELEASE_OPTION "=%d", every[i]);
        r.nopts = 1;
        release_records = 0;
        if (!ok(&r, dpdf_set_log_level(DPDF_LOG_INFO, &err), &err, "set_log_level") ||
            !ok(&r, dpdf_set_log_callback(count_release, NULL, &err), &err, "set_log_callback")) {
            return;
        }
        if (open_doc(&r, 2, false, NULL, &d)) {
            close_doc(&d); /* the last release joins the workers, so every page's release is counted */
            if (release_records != (every[i] ? 5 / every[i] : 0)) {
                char what[64];
                snprintf(what, sizeof what, "%d release records", release_records);
                row_fail(&r, what);
            }
        }
        ok(&r, dpdf_set_log_callback(NULL, NULL, &err), &err, "unset");
        ok(&r, dpdf_set_log_level(DPDF_LOG_FATAL, &err), &err, "set_log_level");
    }
    /* the count restarts with every run (L213 (1)): one parser, two runs, n = 3 releases 1 + 1 times;
       counting across the runs would give floor(10 / 3) = 3 */
    {
        row_t r;
        doc_t d;
        int32_t pages[MAX_RESULTS];
        int n = 0;
        memset(&r, 0, sizeof r);
        snprintf(r.verb, sizeof r.verb, "release count per run");
        snprintf(r.file, sizeof r.file, "pages.pdf");
        snprintf(r.opts[0], sizeof r.opts[0], RELEASE_OPTION "=3");
        r.nopts = 1;
        release_records = 0;
        if (!ok(&r, dpdf_set_log_level(DPDF_LOG_INFO, &err), &err, "set_log_level") ||
            !ok(&r, dpdf_set_log_callback(count_release, NULL, &err), &err, "set_log_callback")) {
            return;
        }
        if (open_doc(&r, 2, false, NULL, &d)) {
            dpdf_run_release(d.run);
            d.run = NULL;
            if (start_all(&r, d.parser, d.doc, false, NULL, &d.run)) {
                expect_state(&r, drain(&r, d.run, d.doc, pages, &n), "done");
            }
            close_doc(&d);
            if (release_records != 2) {
                char what[64];
                snprintf(what, sizeof what, "%d release records", release_records);
                row_fail(&r, what);
            }
        }
        ok(&r, dpdf_set_log_callback(NULL, NULL, &err), &err, "unset");
        ok(&r, dpdf_set_log_level(DPDF_LOG_FATAL, &err), &err, "set_log_level");
    }
}

/* 5c part 2 (L194): dpdf_page_crop's slot. Each slot render logs one INFO record: on slice.pdf page 1, two crops at
   3 render once, one at 2 replaces the slot (2), another at 2 reuses it, and after dpdf_page_release_render_cache
   one at 2 renders again (3). With an eager render at 1 a crop at 1 is cut from the eager image (no record). */
static int slot_records;
static void count_slot(void* user_data, int32_t level, const char* message)
{
    (void)user_data;
    (void)level;
    if (strncmp(message, "rendered the crop slot", 22) == 0) {
        ++slot_records;
    }
}

static void crop_count_case(void)
{
    static const double scales[] = {3, 3, 2, 2, 0, 2}; /* 0: release the slot */
    static const int want[] = {1, 1, 2, 2, 2, 3};
    int eager;
    dpdf_error_t* err = NULL;
    for (eager = 0; eager < 2; ++eager) {
        row_t r;
        doc_t d;
        dpdf_render_config_t* config = NULL;
        dpdf_page_t* page;
        size_t i;
        memset(&r, 0, sizeof r);
        snprintf(r.verb, sizeof r.verb, eager ? "crop count eager" : "crop count");
        snprintf(r.file, sizeof r.file, "slice.pdf");
        r.nargs = 1;
        r.argn[0] = 1;
        slot_records = 0;
        if (!ok(&r, dpdf_set_log_level(DPDF_LOG_INFO, &err), &err, "set_log_level") ||
            !ok(&r, dpdf_set_log_callback(count_slot, NULL, &err), &err, "set_log_callback")) {
            return;
        }
        if (eager) {
            config = scale_config(&r, 1.0);
        }
        if ((!eager || config) && open_doc(&r, 2, true, config, &d)) {
            if ((page = page_of(&r, &d, 0)) != NULL) {
                for (i = 0; i < (eager ? 1 : sizeof scales / sizeof scales[0]); ++i) {
                    dpdf_image_t* image = NULL;
                    if (eager) {
                        ok(&r, dpdf_page_crop(page, 100, 500, 300, 600, 1.0, &image, &err), &err, "crop");
                    } else if (scales[i] == 0) {
                        dpdf_page_release_render_cache(page);
                    } else {
                        ok(&r, dpdf_page_crop(page, 100, 500, 300, 600, scales[i], &image, &err), &err, "crop");
                    }
                    dpdf_image_release(image);
                    if (slot_records != (eager ? 0 : want[i])) {
                        char what[64];
                        snprintf(what, sizeof what, "step %d: %d slot renders", (int)i, slot_records);
                        row_fail(&r, what);
                    }
                }
            }
            close_doc(&d);
        }
        dpdf_render_config_release(config);
        ok(&r, dpdf_set_log_callback(NULL, NULL, &err), &err, "unset");
        ok(&r, dpdf_set_log_level(DPDF_LOG_FATAL, &err), &err, "set_log_level");
    }
    dpdf_page_release_render_cache(NULL); /* ignored */
}

/* 4f.2 (b): what the C++ types cannot express, so no row: an outline item without DPDF_OUTLINE_TITLE, a NULL
   item, unknown DPDF_OUTLINE_* and DPDF_FIELD_* bits; each INVALID_ARGUMENT with the document unchanged. */
static void typed_spec_case(void)
{
    row_t r;
    char path[2048];
    dpdf_error_t* err = NULL;
    dpdf_source_t* source = NULL;
    dpdf_editor_t* editor = NULL;
    dpdf_outline_item_t item;
    dpdf_field_changes_t changes;
    dpdf_page_view_t* view = NULL;
    dpdf_page_view_t** views = NULL;
    size_t count = 0;
    struct {
        dpdf_picture_t p;
        double later_member; /* as a later header's larger struct */
    } picture, pictures[2];
    const uint8_t sample = 128;
    int32_t id = 0;
    bool modified = true;
    memset(&r, 0, sizeof r);
    memset(&item, 0, sizeof item);
    memset(&changes, 0, sizeof changes);
    memset(&picture, 0, sizeof picture);
    item.struct_size = sizeof item;
    changes.struct_size = sizeof changes;
    picture.p.struct_size = sizeof picture.p;
    picture.p.width = picture.p.height = 1;
    picture.p.colorspace = DPDF_COLORSPACE_GRAY;
    picture.p.data = &sample;
    picture.p.data_size = 1;
    snprintf(r.verb, sizeof r.verb, "typed spec");
    snprintf(r.exp[0], sizeof r.exp[0], "invalid_argument");
    snprintf(path, sizeof path, "%s/editor.pdf", conformance_dir);
    if (ok(&r, dpdf_source_from_file(path, 0, NULL, 0, &source, &err), &err, "source") &&
        ok(&r, dpdf_editor_open(source, DPDF_EDITOR_PRESERVE_PAGE_LABELS, &editor, &err), &err, "editor_open")) {
        dpdf_editor_t* other = NULL;
        /* 5c: an unknown bit of the editor flags, and STRICT for an empty document */
        expect_status(&r, dpdf_editor_open(source, DPDF_EDITOR_PRESERVE_PAGE_LABELS | 0x8u, &other, &err), &err);
        err = NULL;
        expect_status(&r, dpdf_editor_create_empty(DPDF_EDITOR_STRICT, &other, &err), &err);
        err = NULL;
        if (other != NULL) {
            row_fail(&r, "a refused editor flags word gave an editor");
            dpdf_editor_release(other);
        }
        /* 5c (IC1): an unknown bit of the overlay flags */
        if (ok(&r, dpdf_editor_get_page(editor, 1, &view, &err), &err, "get_page")) {
            expect_status(&r, dpdf_editor_overlay_page(editor, 1, view, 0x10u, NULL, &err), &err);
            err = NULL;
            dpdf_page_view_release(view);
        }
        item.title = "X"; /* given, but DPDF_OUTLINE_TITLE is not set */
        expect_status(&r, dpdf_editor_add_outline_item(editor, &item, 0, &id, &err), &err);
        err = NULL;
        expect_status(&r, dpdf_editor_add_outline_item(editor, NULL, 0, &id, &err), &err);
        err = NULL;
        item.fields = DPDF_OUTLINE_TITLE | 0x400u;
        expect_status(&r, dpdf_editor_add_outline_item(editor, &item, 0, &id, &err), &err);
        err = NULL;
        item.fields = 0x400u;
        expect_status(&r, dpdf_editor_update_outline_item(editor, 1, &item, &err), &err);
        err = NULL;
        changes.fields = DPDF_FIELD_REQUIRED | 0x40u;
        expect_status(&r, dpdf_editor_update_form_field(editor, "agree", &changes, &err), &err);
        err = NULL;
        /* Q85: a struct_size less than sizeof, on inputs that are valid otherwise */
        item.fields = DPDF_OUTLINE_TITLE;
        item.struct_size = sizeof item - 1;
        expect_status(&r, dpdf_editor_add_outline_item(editor, &item, 0, &id, &err), &err);
        err = NULL;
        expect_status(&r, dpdf_editor_update_outline_item(editor, 1, &item, &err), &err);
        err = NULL;
        changes.fields = DPDF_FIELD_REQUIRED;
        changes.struct_size = 0;
        expect_status(&r, dpdf_editor_update_form_field(editor, "agree", &changes, &err), &err);
        err = NULL;
        pictures[0] = picture;
        pictures[0].p.struct_size = sizeof picture.p - 1;
        expect_status(&r, dpdf_editor_add_images(editor, &pictures[0].p, 1, 0, DPDF_PAGE_SIZE_NONE, NULL, 0, NULL,
                                                 &views, &count, &err), &err);
        err = NULL;
        if (ok(&r, dpdf_editor_is_modified(editor, &modified), NULL, "is_modified") && modified) {
            row_fail(&r, "a refused typed spec modified the document");
        }
        /* Q85: a larger struct_size (a later header's members) is walked at its stride, read up to the known ones */
        picture.p.struct_size = sizeof picture;
        pictures[0] = pictures[1] = picture;
        if (ok(&r, dpdf_editor_add_images(editor, &pictures[0].p, 2, 0, DPDF_PAGE_SIZE_NONE, NULL, 0, NULL, &views,
                                          &count, &err), &err, "add_images, a larger struct_size") &&
            count != 2) {
            row_fail(&r, "a larger struct_size did not give two pages");
        }
        dpdf_page_views_release(views, count);
    }
    dpdf_editor_release(editor);
    dpdf_source_release(source);
}

static size_t count_of(const dpdf_span_t* text, const char* needle)
{
    size_t n = 0, at, len = strlen(needle);
    for (at = 0; at + len <= (size_t)text->length; ++at) {
        n += memcmp((const char*)text->data + at, needle, len) == 0;
    }
    return n;
}

/* 5b.1 (L158): the private render export, no row (Python's corpus harness checks the shapes against the
   legacy export). images.pdf: page 1 is a 256 x 256 grey /DCTDecode image (PNG-encoded), page 2 four more;
   the export is cached on the page and outlives the run, parser and source; NULL and a page that is not
   renderable are refused. */
static void render_export_case(void)
{
    row_t r;
    doc_t d;
    dpdf_error_t* err = NULL;
    dpdf_span_t instructions = {NULL, 0}, bitmaps = {NULL, 0}, again = {NULL, 0};
    const dpdf_span_t* buffers = NULL;
    const dpdf_span_t* buffers_again = NULL;
    int64_t count = -1, count_again = -1;
    dpdf_page_t* page = NULL;
    int n;
    memset(&r, 0, sizeof r);
    snprintf(r.verb, sizeof r.verb, "render export");
    snprintf(r.file, sizeof r.file, "images.pdf");
    snprintf(r.exp[0], sizeof r.exp[0], "invalid_argument");
    expect_status(&r, dpdf_private_page_render_export(NULL, &instructions, &bitmaps, &buffers, &count, &err), &err);
    if (!open_doc(&r, 1, true, NULL, &d)) {
        return;
    }
    expect_status(&r, dpdf_private_page_render_export(d.pages[1], &instructions, &bitmaps, NULL, &count, &err), &err);
    for (n = 2; n >= 1; --n) {
        if (!ok(&r, dpdf_private_page_render_export(d.pages[n], &instructions, &bitmaps, &buffers, &count, &err), &err,
                "render_export")) {
            break;
        }
        if (count < 2 || count % 2 != 0 || (size_t)count != 2 * count_of(&bitmaps, "\"raw_data\":null") ||
            count_of(&bitmaps, "\"encoded_data\":null") * 2 != (size_t)count ||
            count_of(&instructions, "\"type\":\"bitmap\"") * 2 != (size_t)count ||
            count_of(&instructions, "{\"instructions\":[") != 1 || count_of(&instructions, "\"size_instruction\":") != 1) {
            row_fail(&r, "the export's rows and buffers disagree");
        }
    }
    if (count >= 2 && (buffers[0].length != 256 * 256 || buffers[1].length < 8 ||
                       memcmp(buffers[1].data, "\x89PNG", 4) != 0)) {
        row_fail(&r, "page 1: not the 256 x 256 grey samples and their PNG");
    }
    page = d.pages[1];
    dpdf_page_retain(page);
    close_doc(&d); /* the run, parser, source and the other pages go */
    if (ok(&r, dpdf_private_page_render_export(page, &again, &bitmaps, &buffers_again, &count_again, &err), &err,
           "render_export again") &&
        (again.data != instructions.data || buffers_again != buffers || count_again != count ||
         memcmp(buffers[0].data, buffers_again[0].data, (size_t)buffers[0].length) != 0)) {
        row_fail(&r, "a second call did not return the cached export");
    }
    dpdf_page_release(page);
    if (open_doc(&r, 1, false, NULL, &d)) {
        snprintf(r.exp[0], sizeof r.exp[0], "missing_content");
        expect_status(&r, dpdf_private_page_render_export(d.pages[1], &instructions, &bitmaps, &buffers, &count, &err),
                      &err);
        close_doc(&d);
    }
}

int main(int argc, char** argv)
{
    char fixture[2048];
    char saved_locale[256] = "";
    dpdf_error_t* err = NULL;
    int i, skipped = 0;

    if (argc < 3) {
        fprintf(stderr, "usage: c_consumer <conformance dir> <asset dir> [locale]\n");
        return 2;
    }
    snprintf(conformance_dir, sizeof conformance_dir, "%s", argv[1]);
    snprintf(asset_dir, sizeof asset_dir, "%s", argv[2]);
    snprintf(fixture, sizeof fixture, "%s/slice.tsv", conformance_dir);
    if (!read_fixture(fixture, 0)) {
        return 1;
    }
    /* the DocumentInfo rows (4d.1): C and C++ only, until Python and Rust run them (4d.3, 4d.4) */
    snprintf(fixture, sizeof fixture, "%s/docinfo.tsv", conformance_dir);
    if (!read_fixture(fixture, 0)) {
        return 1;
    }
    /* the editor rows (4e.1): C and C++ only, until Python and Rust run them (4e.3, 4e.4) */
    snprintf(fixture, sizeof fixture, "%s/editor.tsv", conformance_dir);
    if (!read_fixture(fixture, 1)) {
        return 1;
    }
    /* the 4f editor rows (4f.1): C and C++ only, until Python and Rust run them (4f.4, 4f.5) */
    snprintf(fixture, sizeof fixture, "%s/editor4f.tsv", conformance_dir);
    if (!read_fixture(fixture, 1)) {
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

    default_level_case();
    if (dpdf_set_log_level(DPDF_LOG_FATAL, &err) != DPDF_OK ||
        dpdf_set_resources_dir(asset_dir, &err) != DPDF_OK) {
        fprintf(stderr, "setup failed: %s\n", err ? dpdf_error_message(err) : "");
        dpdf_error_release(err);
        return 1;
    }

    for (i = 0; i < nrows; ++i) {
        if (qpdf11_cannot(&rows[i])) {
            printf("skip line %d (%s %s): qpdf 11 cannot process it (L338)\n", rows[i].line, rows[i].file,
                   rows[i].verb);
            ++skipped;
            continue;
        }
        run_row(&rows[i]);
    }
    typed_spec_case();
    render_export_case();
    release_case();
    crop_count_case();

    if (saved_locale[0] != '\0' && strcmp(setlocale(LC_ALL, NULL), saved_locale) != 0) {
        fprintf(stderr, "FAIL: the locale changed to %s\n", setlocale(LC_ALL, NULL));
        ++failures;
    }
    printf("%d rows, %d skipped, %d failures%s\n", nrows, skipped, failures,
           saved_locale[0] ? " (comma-decimal locale)" : "");
    return failures == 0 ? 0 : 1;
}
