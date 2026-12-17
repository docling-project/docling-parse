/* SPDX-License-Identifier: MIT */

/* docling-pdf C ABI: the single stable boundary (plan §3). Plain C99.
 * Status: UNFROZEN (DPDF_ABI_VERSION 0 in every 0.x release; within one 0.x
 * minor the rules of spec §1.6 apply); see docs/api/spec.md, the normative
 * description of every entry below. An entry marked PROVISIONAL may change
 * after the freeze (spec §1.6): a function's parameters only under a new
 * name, its behaviour with a release note. Every other entry is frozen with
 * ABI 1 (1.0.0). */

#ifndef DOCLING_PDF_H
#define DOCLING_PDF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#  if defined(DPDF_BUILDING)
#    define DPDF_API __declspec(dllexport)
#  else
#    define DPDF_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define DPDF_API __attribute__((visibility("default")))
#else
#  define DPDF_API
#endif

/* 0 = unfrozen: a wrapper requires dpdf_abi_version() == DPDF_ABI_VERSION. */
#define DPDF_ABI_VERSION 0

#ifdef __cplusplus
extern "C" {
#endif

/* ---- status codes (an int32_t, never an enum type) --------------------- */

typedef int32_t dpdf_status;

#define DPDF_OK                   0
/* load */
#define DPDF_ERR_PASSWORD         1
#define DPDF_ERR_DAMAGED          2
#define DPDF_ERR_UNSUPPORTED      3
#define DPDF_ERR_IO               4
#define DPDF_ERR_UNKNOWN          5
#define DPDF_ERR_OVER_LIMIT       6 /* a page over a cap (5c part 1) */
/* edit (4e; spec §11) */
#define DPDF_ERR_INVALID_EDIT    10
#define DPDF_ERR_STALE_HANDLE    11
#define DPDF_ERR_WRITE           12
/* general */
#define DPDF_ERR_INVALID_ARGUMENT 20
#define DPDF_ERR_MISSING_CONTENT  21
#define DPDF_ERR_CLOSED           22
/* 23: unused (a cancelled run ends quietly, with status OK) */
#define DPDF_ERR_FATAL            24
#define DPDF_ERR_INTERNAL         25

/* ---- enumerations ------------------------------------------------------- */

#define DPDF_LOG_INFO    0
#define DPDF_LOG_WARNING 1
#define DPDF_LOG_ERROR   2
#define DPDF_LOG_FATAL   3

#define DPDF_RUN_PAGE       1
#define DPDF_RUN_PAGE_ERROR 2
#define DPDF_RUN_DONE       3
#define DPDF_RUN_FATAL      4
#define DPDF_RUN_CANCELLED  5

#define DPDF_TABLE_CHAR_CELLS 1
#define DPDF_TABLE_WORD_CELLS 2
#define DPDF_TABLE_LINE_CELLS 3
#define DPDF_TABLE_SHAPES     4
#define DPDF_TABLE_IMAGES     5
#define DPDF_TABLE_WIDGETS    6
#define DPDF_TABLE_HYPERLINKS 7
/* TIMINGS (spec §8.6): seconds summed per step. A parser page also has make_page_decoder and page_total: the worker's
 * whole time on the page, from making its decoder to the end of its eager render, >= the sum of make_page_decoder,
 * decode_page, create_word_cells, create_line_cells and render_page. These six step names are frozen (Q100); every
 * other step name, and which steps a page has, is diagnostic and may change in any release. */
#define DPDF_TABLE_TIMINGS    8
/* DocumentInfo tables (dpdf_document_info_table; spec §8.7-§8.11). A destination's x, y are in the page frame on the
 * crop box (L202); its arguments stay in PDF user space, as stored. */
#define DPDF_TABLE_OUTLINE            9
#define DPDF_TABLE_INFO               10
#define DPDF_TABLE_NAMED_DESTINATIONS 11
#define DPDF_TABLE_OPEN_DESTINATION   12
#define DPDF_TABLE_ATTACHMENTS        13
#define DPDF_TABLE_SCRIPTS            14
/* A page table (dpdf_page_table) and the editor page view's (dpdf_page_view_annotation_table; spec §8.13): one row
 * per dictionary of the page's /Annots, keyed by its position (`index`); rect_* the /Rect in PDF user space as
 * stored, x0 ... y1 (the page table's only) the same rect in the page frame, ordered. */
#define DPDF_TABLE_ANNOTATIONS        15

/* A page box: dpdf_page_box, dpdf_page_view_box, dpdf_editor_set_page_box (/MediaBox ... /ArtBox). */
typedef int32_t dpdf_box;
#define DPDF_BOX_MEDIA 1
#define DPDF_BOX_CROP  2
#define DPDF_BOX_BLEED 3
#define DPDF_BOX_TRIM  4
#define DPDF_BOX_ART   5

#define DPDF_TEXT_PLAIN  1
#define DPDF_TEXT_LAYOUT 2

/* A cell's visibility column (spec §8.1): whether its glyphs leave ink on the page, and if not, why. An output
 * value set: it may grow (spec §1.6). */
#define DPDF_TEXT_VISIBILITY_PAINTED     0 /* filled and/or stroked */
#define DPDF_TEXT_VISIBILITY_INVISIBLE   1 /* Tr 3: neither filled nor stroked */
#define DPDF_TEXT_VISIBILITY_CLIP_ONLY   2 /* Tr 7: only added to the clip, never painted through */
#define DPDF_TEXT_VISIBILITY_CLIPPED_OUT 3 /* entirely outside the clip in force */
#define DPDF_TEXT_VISIBILITY_TRANSPARENT 4 /* every paint its mode uses has alpha 0 */
#define DPDF_TEXT_VISIBILITY_OCCLUDED    5 /* covered entirely by a later opaque paint */

#define DPDF_DTYPE_F64       1
#define DPDF_DTYPE_I32       2
#define DPDF_DTYPE_U8        3
#define DPDF_DTYPE_SPAN_UTF8 4
#define DPDF_DTYPE_SPAN_F64  5
#define DPDF_DTYPE_I64       6

#define DPDF_CONTENT_CHARS   1u
#define DPDF_CONTENT_SHAPES  2u
#define DPDF_CONTENT_BITMAPS 4u

#define DPDF_PIXEL_RGBA8 1

/* What the bytes of an encoded image are (spec §9). */
#define DPDF_IMAGE_FORMAT_JPEG  1
#define DPDF_IMAGE_FORMAT_JPX   2
#define DPDF_IMAGE_FORMAT_JBIG2 3
#define DPDF_IMAGE_FORMAT_CCITT 4
#define DPDF_IMAGE_FORMAT_RAW   5

#define DPDF_COLOR_MODEL_GRAY    1
#define DPDF_COLOR_MODEL_RGB     2
#define DPDF_COLOR_MODEL_CMYK    3
#define DPDF_COLOR_MODEL_BILEVEL 4
#define DPDF_COLOR_MODEL_OTHER   5

/* How a destination positions its page (the /Kind of [page /Kind args], spec §8.7). */
#define DPDF_DESTINATION_NONE    0 /* no destination array */
#define DPDF_DESTINATION_XYZ     1
#define DPDF_DESTINATION_FIT     2
#define DPDF_DESTINATION_FIT_H   3
#define DPDF_DESTINATION_FIT_V   4
#define DPDF_DESTINATION_FIT_R   5
#define DPDF_DESTINATION_FIT_B   6
#define DPDF_DESTINATION_FIT_BH  7
#define DPDF_DESTINATION_FIT_BV  8
#define DPDF_DESTINATION_UNKNOWN 9 /* a kind name the reader does not know, or none */

/* How an encrypted document's streams, strings and embedded files are encrypted (spec §5.1). */
#define DPDF_CRYPT_NONE    0
#define DPDF_CRYPT_RC4     1
#define DPDF_CRYPT_AES     2
#define DPDF_CRYPT_AESV3   3
#define DPDF_CRYPT_UNKNOWN 4

/* What a password is (4f.1, spec §4): UTF-8 text, prepared once when the source is made (SASLprep, then Latin-1,
 * then the raw UTF-8, each tried by every consumer only after a wrong password), or bytes, used as given. */
#define DPDF_PASSWORD_TEXT  1
#define DPDF_PASSWORD_BYTES 2

/* Output encryption (4f.1, spec §11): the engine's five algorithms, by the security revision they write. */
#define DPDF_ENCRYPT_RC4_40     1 /* R2 */
#define DPDF_ENCRYPT_RC4_128    2 /* R3 */
#define DPDF_ENCRYPT_AES_128    3 /* R4 */
#define DPDF_ENCRYPT_AES_256_R5 4 /* R5 (deprecated) */
#define DPDF_ENCRYPT_AES_256    5 /* R6 */

/* What the user password allows: the bits of /P (ISO 32000-1 table 22), as dpdf_document_info_encryption reports
 * them. Printing at full quality is PRINT | PRINT_HIGH_QUALITY, at low resolution PRINT alone. */
#define DPDF_PERMIT_PRINT              0x004u
#define DPDF_PERMIT_MODIFY             0x008u
#define DPDF_PERMIT_EXTRACT            0x010u
#define DPDF_PERMIT_ANNOTATE           0x020u
#define DPDF_PERMIT_FILL_FORMS         0x100u
#define DPDF_PERMIT_ACCESSIBILITY      0x200u
#define DPDF_PERMIT_ASSEMBLE           0x400u
#define DPDF_PERMIT_PRINT_HIGH_QUALITY 0x800u
#define DPDF_PERMIT_ALL                0xF3Cu

/* ---- editor value sets (Q84, spec §11) ------------------------------------ */

/* Each closed set of values an editor call takes is a typedef'd int32_t with the numbers below. A number outside
 * its set is DPDF_ERR_INVALID_ARGUMENT, as an unknown DPDF_BOX_* is for dpdf_page_box, before any change. A _NONE
 * value is Python's None. */

/* dpdf_editor_set_page_layout: the catalog's /PageLayout; NONE removes it. */
typedef int32_t dpdf_page_layout;
#define DPDF_PAGE_LAYOUT_NONE             0
#define DPDF_PAGE_LAYOUT_SINGLE_PAGE      1 /* /SinglePage */
#define DPDF_PAGE_LAYOUT_ONE_COLUMN       2 /* /OneColumn */
#define DPDF_PAGE_LAYOUT_TWO_COLUMN_LEFT  3 /* /TwoColumnLeft */
#define DPDF_PAGE_LAYOUT_TWO_COLUMN_RIGHT 4 /* /TwoColumnRight */
#define DPDF_PAGE_LAYOUT_TWO_PAGE_LEFT    5 /* /TwoPageLeft */
#define DPDF_PAGE_LAYOUT_TWO_PAGE_RIGHT   6 /* /TwoPageRight */

/* PROVISIONAL. dpdf_editor_set_page_mode: the catalog's /PageMode; NONE removes it (USE_NONE writes /UseNone). */
typedef int32_t dpdf_page_mode;
#define DPDF_PAGE_MODE_NONE            0
#define DPDF_PAGE_MODE_USE_NONE        1 /* /UseNone */
#define DPDF_PAGE_MODE_USE_OUTLINES    2 /* /UseOutlines */
#define DPDF_PAGE_MODE_USE_THUMBS      3 /* /UseThumbs */
#define DPDF_PAGE_MODE_FULL_SCREEN     4 /* /FullScreen */
#define DPDF_PAGE_MODE_USE_OC          5 /* /UseOC */
#define DPDF_PAGE_MODE_USE_ATTACHMENTS 6 /* /UseAttachments */

/* dpdf_editor_set_page_label: the numbering style (/S); NONE: the prefix alone. */
typedef int32_t dpdf_label_style;
#define DPDF_LABEL_STYLE_NONE        0
#define DPDF_LABEL_STYLE_DECIMAL     1 /* /D: 1, 2, 3 */
#define DPDF_LABEL_STYLE_ROMAN_UPPER 2 /* /R: I, II, III */
#define DPDF_LABEL_STYLE_ROMAN_LOWER 3 /* /r: i, ii, iii */
#define DPDF_LABEL_STYLE_ALPHA_UPPER 4 /* /A: A ... Z, AA */
#define DPDF_LABEL_STYLE_ALPHA_LOWER 5 /* /a: a ... z, aa */

/* PROVISIONAL. dpdf_editor_set_output_options: object streams in the written file. */
typedef int32_t dpdf_object_streams;
#define DPDF_OBJECT_STREAMS_PRESERVE 1 /* as the source has them */
#define DPDF_OBJECT_STREAMS_GENERATE 2 /* smaller files */
#define DPDF_OBJECT_STREAMS_DISABLE  3 /* none */

/* PROVISIONAL. dpdf_editor_add_table_of_contents, dpdf_editor_add_images: a named page size, width x height in
 * points; NONE: no name given. */
typedef int32_t dpdf_page_size_name;
#define DPDF_PAGE_SIZE_NONE   0
#define DPDF_PAGE_SIZE_A3     1 /* 841.89 x 1190.55 */
#define DPDF_PAGE_SIZE_A4     2 /* 595.28 x 841.89 */
#define DPDF_PAGE_SIZE_A5     3 /* 419.53 x 595.28 */
#define DPDF_PAGE_SIZE_LETTER 4 /* 612 x 792 */
#define DPDF_PAGE_SIZE_LEGAL  5 /* 612 x 1008 */

/* PROVISIONAL. dpdf_picture_t.colorspace: the colour space of an image's samples (the numbers of
 * DPDF_COLOR_MODEL_*). */
typedef int32_t dpdf_colorspace;
#define DPDF_COLORSPACE_GRAY 1 /* 1 component */
#define DPDF_COLORSPACE_RGB  2 /* 3 components */
#define DPDF_COLORSPACE_CMYK 3 /* 4 components */

/* PROVISIONAL. dpdf_editor_draw_text, dpdf_editor_add_table_of_contents: the standard Type 1 fonts the editor
 * writes (not Symbol or ZapfDingbats), by their /BaseFont names. */
typedef int32_t dpdf_standard_font;
#define DPDF_FONT_HELVETICA              1 /* Helvetica */
#define DPDF_FONT_HELVETICA_BOLD         2 /* Helvetica-Bold */
#define DPDF_FONT_HELVETICA_OBLIQUE      3 /* Helvetica-Oblique */
#define DPDF_FONT_HELVETICA_BOLD_OBLIQUE 4 /* Helvetica-BoldOblique */
#define DPDF_FONT_TIMES_ROMAN            5 /* Times-Roman */
#define DPDF_FONT_TIMES_BOLD             6 /* Times-Bold */
#define DPDF_FONT_TIMES_ITALIC           7 /* Times-Italic */
#define DPDF_FONT_TIMES_BOLD_ITALIC      8 /* Times-BoldItalic */
#define DPDF_FONT_COURIER                9 /* Courier */
#define DPDF_FONT_COURIER_BOLD          10 /* Courier-Bold */
#define DPDF_FONT_COURIER_OBLIQUE       11 /* Courier-Oblique */
#define DPDF_FONT_COURIER_BOLD_OBLIQUE  12 /* Courier-BoldOblique */

/* ---- handles (opaque; reference-counted unless marked) ------------------ */

typedef struct dpdf_error  dpdf_error_t; /* one owner, no retain: dpdf_error_release */
typedef struct dpdf_source dpdf_source_t;
typedef struct dpdf_parser dpdf_parser_t;
typedef struct dpdf_request dpdf_request_t; /* caller-owned, no retain */
typedef struct dpdf_run    dpdf_run_t;
typedef struct dpdf_page   dpdf_page_t;
typedef struct dpdf_table  dpdf_table_t;
typedef struct dpdf_image  dpdf_image_t;
typedef struct dpdf_render_config dpdf_render_config_t; /* caller-owned, no retain */
typedef struct dpdf_encoded_image dpdf_encoded_image_t;
typedef struct dpdf_document_info dpdf_document_info_t;
typedef struct dpdf_editor dpdf_editor_t;
typedef struct dpdf_page_view dpdf_page_view_t; /* Python's PdfEditorPage */

/* ---- descriptors (the only public structs) -------------------------------- */

/* One column of a table: row i is at (const char*)data + i * stride.
 * Valid while the table it came from is retained. */
typedef struct dpdf_column_t {
    const void* data;     /* first element; NULL when length == 0 */
    int64_t     length;   /* rows */
    int64_t     stride;   /* bytes between rows; a multiple of the element size */
    int32_t     dtype;    /* DPDF_DTYPE_* */
    int32_t     reserved; /* 0 */
} dpdf_column_t;

/* A span-dtype row: UTF-8 bytes (not NUL-terminated) or f64 elements. */
typedef struct dpdf_span_t {
    const void* data;
    int64_t     length;
} dpdf_span_t;

/* ---- lib ---------------------------------------------------------------- */

/* A log record: level is DPDF_LOG_*, message is UTF-8 and valid during the call only. */
typedef void (*dpdf_log_fn)(void* user_data, int32_t level, const char* message);

DPDF_API uint32_t dpdf_abi_version(void);
/* The library version, e.g. "0.1.0": a static UTF-8 string, never NULL. */
DPDF_API const char* dpdf_version(void);
/* Process-global; set it before creating parsers. The default is DPDF_LOG_ERROR. */
DPDF_API dpdf_status dpdf_set_log_level(int32_t level, dpdf_error_t** err);
/* Process-global. Records at or above the log level go to fn instead of stderr; NULL restores
 * stderr. Calls are serialised; fn must not call dpdf_ functions. After the call returns, the
 * previous fn is never called again. */
DPDF_API dpdf_status dpdf_set_log_callback(dpdf_log_fn fn_or_null, void* user_data,
                                           dpdf_error_t** err);
/* Process-global, startup only: refused once the assets are loaded. */
DPDF_API dpdf_status dpdf_set_resources_dir(const char* utf8_path, dpdf_error_t** err);
/* The page count of a source without loading it into a parser. */
DPDF_API dpdf_status dpdf_page_count(const dpdf_source_t* source, int32_t* count,
                                     dpdf_error_t** err);

/* ---- error -------------------------------------------------------------- */

DPDF_API dpdf_status dpdf_error_category(const dpdf_error_t* error);
DPDF_API const char* dpdf_error_message(const dpdf_error_t* error);
DPDF_API dpdf_status dpdf_error_page_number(const dpdf_error_t* error, bool* has_page,
                                            int32_t* page_number);
DPDF_API void dpdf_error_release(dpdf_error_t* error);

/* ---- source ------------------------------------------------------------- */

/* The file is read once, now; the bytes are copied once, now. password_or_null: none, or password_size bytes of
 * the DPDF_PASSWORD_* kind password_kind (both ignored when it is NULL); a NUL byte in it, and text that is not
 * UTF-8, is DPDF_ERR_INVALID_ARGUMENT, as no PDF reader takes one (4f.1, 5c). */
DPDF_API dpdf_status dpdf_source_from_file(const char* utf8_path, int32_t password_kind,
                                           const uint8_t* password_or_null, size_t password_size,
                                           dpdf_source_t** out, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_source_from_bytes(const void* data, size_t size, int32_t password_kind,
                                            const uint8_t* password_or_null, size_t password_size,
                                            dpdf_source_t** out, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_source_has_password(const dpdf_source_t* source, bool* has_password);
/* The source's bytes, valid while the source is retained. */
DPDF_API dpdf_status dpdf_source_bytes(const dpdf_source_t* source, const uint8_t** data, size_t* size);
DPDF_API void dpdf_source_retain(dpdf_source_t* source);
DPDF_API void dpdf_source_release(dpdf_source_t* source);

/* ---- parser ------------------------------------------------------------- */

/* release_native_memory_every_n_pages: 0 off; n > 0 returns freed heap memory to the system
 * (process-wide) after every n-th page the parser decodes, counted within each run
 * (the count restarts with every run). */
DPDF_API dpdf_status dpdf_parser_create(int32_t threads, int32_t max_pending_results,
                                        int32_t release_native_memory_every_n_pages,
                                        dpdf_parser_t** out, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_parser_load(dpdf_parser_t* parser, const dpdf_source_t* source,
                                      uint64_t* doc, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_parser_page_count(const dpdf_parser_t* parser, uint64_t doc,
                                            int32_t* count, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_parser_unload(dpdf_parser_t* parser, uint64_t doc, dpdf_error_t** err);
/* A snapshot of the document's document-level data, built now (no page is decoded); also
 * during a run and from another thread than the run's. It outlives the document, run and parser. */
DPDF_API dpdf_status dpdf_parser_document_info(const dpdf_parser_t* parser, uint64_t doc,
                                               dpdf_document_info_t** out, dpdf_error_t** err);
DPDF_API void dpdf_parser_retain(dpdf_parser_t* parser);
DPDF_API void dpdf_parser_release(dpdf_parser_t* parser);

/* ---- request ------------------------------------------------------------ */

/* Every page of `doc`, parse-only, until a setter changes it. Pages are 1-based. */
DPDF_API dpdf_status dpdf_request_create(uint64_t doc, dpdf_request_t** out, dpdf_error_t** err);
/* Pages first..last inclusive; a last beyond the document is clipped. */
DPDF_API dpdf_status dpdf_request_set_range(dpdf_request_t* request, int32_t first, int32_t last,
                                            dpdf_error_t** err);
/* These pages, sorted and de-duplicated; pages may be NULL when n == 0. */
DPDF_API dpdf_status dpdf_request_set_pages(dpdf_request_t* request, const int32_t* pages,
                                            size_t n, dpdf_error_t** err);
/* Keep what dpdf_page_render needs (embedded font programs, image samples). dpdf_run_create refuses it
 * with keep_shapes or keep_bitmaps off, or with all three cell switches off. */
DPDF_API dpdf_status dpdf_request_set_renderable(dpdf_request_t* request, bool renderable,
                                                 dpdf_error_t** err);
/* Decode options of the request's pages (spec §6.1); the defaults are in brackets. A table or
 * query of content that was switched off is DPDF_ERR_MISSING_CONTENT. */
/* [true] shapes: SHAPES, the shape queries, intersects with SHAPES; false refuses renderable. */
DPDF_API dpdf_status dpdf_request_set_keep_shapes(dpdf_request_t* request, bool keep,
                                                  dpdf_error_t** err);
/* [true] images: IMAGES, intersects with BITMAPS; false refuses renderable. */
DPDF_API dpdf_status dpdf_request_set_keep_bitmaps(dpdf_request_t* request, bool keep,
                                                   dpdf_error_t** err);
/* [true] clip paths for the cells' clip box, also when shapes are not kept. */
DPDF_API dpdf_status dpdf_request_set_keep_clips(dpdf_request_t* request, bool keep,
                                                 dpdf_error_t** err);
/* [true] CHAR_CELLS (chars are still built for words and lines). */
DPDF_API dpdf_status dpdf_request_set_keep_char_cells(dpdf_request_t* request, bool keep,
                                                      dpdf_error_t** err);
/* [true] WORD_CELLS and the LAYOUT text. */
DPDF_API dpdf_status dpdf_request_set_create_word_cells(dpdf_request_t* request, bool create,
                                                        dpdf_error_t** err);
/* [true] LINE_CELLS and the PLAIN text. */
DPDF_API dpdf_status dpdf_request_set_create_line_cells(dpdf_request_t* request, bool create,
                                                        dpdf_error_t** err);
/* [false] true: a glyph without a Unicode mapping reads GLYPH<...>, not U+FFFD. */
DPDF_API dpdf_status dpdf_request_set_keep_glyphs(dpdf_request_t* request, bool keep,
                                                  dpdf_error_t** err);
/* [true] fold typographic dashes and the minus sign to '-'. */
DPDF_API dpdf_status dpdf_request_set_char_normalization(dpdf_request_t* request, bool normalize,
                                                         dpdf_error_t** err);
/* [true] substitute /ActualText for the text it replaces. */
DPDF_API dpdf_status dpdf_request_set_apply_actual_text(dpdf_request_t* request, bool apply,
                                                        dpdf_error_t** err);
/* [true] mark text that a later opaque rectangle fill or unmasked image covers entirely as
 * DPDF_TEXT_VISIBILITY_OCCLUDED; needs keep_shapes or keep_clips (the clip in force). */
DPDF_API dpdf_status dpdf_request_set_detect_occluded_text(dpdf_request_t* request, bool detect,
                                                           dpdf_error_t** err);
/* [true] drop text drawn twice over itself. */
DPDF_API dpdf_status dpdf_request_set_remove_duplicate_cells(dpdf_request_t* request, bool remove,
                                                             dpdf_error_t** err);
/* [DPDF_BOX_CROP] the page frame's origin and extent: DPDF_BOX_CROP or DPDF_BOX_MEDIA. */
DPDF_API dpdf_status dpdf_request_set_page_boundary(dpdf_request_t* request, dpdf_box box,
                                                    dpdf_error_t** err);
/* [1e-3] a clip path at most this wide or high (finite, >= 0) does not clip an image. */
DPDF_API dpdf_status dpdf_request_set_min_visible_clip_extent(dpdf_request_t* request,
                                                              double extent, dpdf_error_t** err);
/* [-1: no cap] a page with more shape rows (subpaths, DPDF_TABLE_SHAPES) or image rows (DPDF_TABLE_IMAGES)
 * than the cap fails as a page error DPDF_ERR_OVER_LIMIT; >= 0 the cap, below -1 DPDF_ERR_INVALID_ARGUMENT. Without
 * keep_shapes (keep_bitmaps) the page has no such rows, so the cap never trips. */
DPDF_API dpdf_status dpdf_request_set_max_num_lines(dpdf_request_t* request, int32_t max, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_request_set_max_num_bitmaps(dpdf_request_t* request, int32_t max, dpdf_error_t** err);
/* [false] keep the image bytes for dpdf_page_encoded_image (also on a renderable request). */
DPDF_API dpdf_status dpdf_request_set_keep_image_bytes(dpdf_request_t* request, bool keep,
                                                       dpdf_error_t** err);
/* [none] Render the request's pages in the worker with `config` (copied; NULL clears it); a later
 * dpdf_page_render_with_config whose canvas size and options match returns that image. A crop is
 * refused here; dpdf_run_create refuses an eager render without renderable. */
DPDF_API dpdf_status dpdf_request_set_eager_render(dpdf_request_t* request,
                                                   const dpdf_render_config_t* config_or_null,
                                                   dpdf_error_t** err);
DPDF_API void dpdf_request_release(dpdf_request_t* request);

/* ---- render config (spec §7) ----------------------------------------------- */

/* Scale 1, the whole page, RGBA8 and the defaults in brackets, until a setter changes it. */
DPDF_API dpdf_status dpdf_render_config_create(dpdf_render_config_t** out, dpdf_error_t** err);
/* [unset] multiples of 72 ppi, finite and > 0 as a 32-bit float; a render refuses it with a
 * canvas size. */
DPDF_API dpdf_status dpdf_render_config_set_scale(dpdf_render_config_t* config, double scale,
                                                 dpdf_error_t** err);
/* [unset] the canvas in pixels (>= 0); 0 derives that side from the other and the page's
 * aspect; both 0 unsets it. */
DPDF_API dpdf_status dpdf_render_config_set_canvas_size(dpdf_render_config_t* config, int32_t width,
                                                       int32_t height, dpdf_error_t** err);
/* [none] the region of the image to keep, a box in the page frame (finite, x0 < x1, y0 < y1);
 * the whole page is rendered, then this region is copied out. */
DPDF_API dpdf_status dpdf_render_config_set_crop(dpdf_render_config_t* config, double x0, double y0,
                                                double x1, double y1, dpdf_error_t** err);
/* [DPDF_PIXEL_RGBA8] the only format. */
DPDF_API dpdf_status dpdf_render_config_set_format(dpdf_render_config_t* config, int32_t format,
                                                  dpdf_error_t** err);
/* Content: [true] text, [true] shapes, [true] shadings. */
DPDF_API dpdf_status dpdf_render_config_set_render_text(dpdf_render_config_t* config, bool on,
                                                       dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_render_shapes(dpdf_render_config_t* config, bool on,
                                                         dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_render_shadings(dpdf_render_config_t* config, bool on,
                                                           dpdf_error_t** err);
/* Fidelity: [true] non-rectangular clips, [true] soft masks, [1] the minimum stroke width in
 * pixels (finite, >= 0 as a 32-bit float), [true] system fonts by name, [true] embedded font
 * programs, [0.75] the font-name match cutoff (in [0, 1]), [false] glyph outlines fitted to the
 * glyph box. */
DPDF_API dpdf_status dpdf_render_config_set_render_non_rect_clip_masks(dpdf_render_config_t* config,
                                                                      bool on, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_render_soft_masks(dpdf_render_config_t* config, bool on,
                                                             dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_min_stroke_width(dpdf_render_config_t* config, double width,
                                                            dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_resolve_fonts(dpdf_render_config_t* config, bool on,
                                                         dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_use_embedded_fonts(dpdf_render_config_t* config, bool on,
                                                              dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_font_similarity_cutoff(dpdf_render_config_t* config,
                                                                  double cutoff, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_fit_glyph_bbox_to_target(dpdf_render_config_t* config,
                                                                    bool on, dpdf_error_t** err);
/* Debug overlays: [false] text boxes, [false] text base points, [false] widget boxes in
 * [0, 153, 255] (each channel in [0, 255]). */
DPDF_API dpdf_status dpdf_render_config_set_draw_text_bbox(dpdf_render_config_t* config, bool on,
                                                          dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_draw_text_basepoint(dpdf_render_config_t* config, bool on,
                                                               dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_display_widgets(dpdf_render_config_t* config, bool on,
                                                           dpdf_error_t** err);
DPDF_API dpdf_status dpdf_render_config_set_color_widgets(dpdf_render_config_t* config, int32_t r,
                                                         int32_t g, int32_t b, dpdf_error_t** err);
/* [65536] the most glyph boxes the render's glyph-box cache keeps (>= 0; 0: no cache). The cache reserves room for
 * that many entries when the render starts, so a value too large to reserve fails the render. No pixel changes. */
DPDF_API dpdf_status dpdf_render_config_set_glyph_bbox_cache_capacity(dpdf_render_config_t* config,
                                                                     int64_t capacity, dpdf_error_t** err);
DPDF_API void dpdf_render_config_release(dpdf_render_config_t* config);

/* ---- run ---------------------------------------------------------------- */

/* n >= 1 requests; the run copies them, so they may be released afterwards. */
DPDF_API dpdf_status dpdf_run_create(dpdf_parser_t* parser,
                                     const dpdf_request_t* const* requests, size_t n,
                                     dpdf_run_t** out, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_run_total(const dpdf_run_t* run, int64_t* total);
/* The next page of the run in *state: DPDF_RUN_PAGE (*page set), DPDF_RUN_DONE or DPDF_RUN_CANCELLED (status
 * DPDF_OK), DPDF_RUN_FATAL (status DPDF_ERR_FATAL). A failed page is DPDF_RUN_PAGE_ERROR with status DPDF_OK, and
 * the run goes on: *err (if err is not NULL) is a new error the caller releases, the page's category (DAMAGED,
 * UNSUPPORTED, IO, OVER_LIMIT, INTERNAL, UNKNOWN) with its 1-based page number; *page is NULL. */
DPDF_API dpdf_status dpdf_run_next(dpdf_run_t* run, int32_t* state, uint64_t* doc,
                                   int32_t* page_number, dpdf_page_t** page,
                                   dpdf_error_t** err);
/* From any thread, also while another thread is inside dpdf_run_next on this run. */
DPDF_API dpdf_status dpdf_run_cancel(dpdf_run_t* run, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_run_cancel_document(dpdf_run_t* run, uint64_t doc, dpdf_error_t** err);
DPDF_API void dpdf_run_retain(dpdf_run_t* run);
DPDF_API void dpdf_run_release(dpdf_run_t* run);

/* ---- page --------------------------------------------------------------- */

DPDF_API dpdf_status dpdf_page_number(const dpdf_page_t* page, int32_t* page_number);
DPDF_API dpdf_status dpdf_page_is_renderable(const dpdf_page_t* page, bool* renderable);
/* A DPDF_BOX_* page box in the page frame: after /Rotate, origin at the bottom-left corner of the page_boundary
 * box (the crop box then reads 0 0 width height; a larger media box can go negative; L197). */
DPDF_API dpdf_status dpdf_page_box(const dpdf_page_t* page, dpdf_box box, double* x0, double* y0,
                                   double* x1, double* y1, dpdf_error_t** err);
/* A rect (a point: x0 == x1, y0 == y1) of PDF user space mapped into the page frame the page was decoded with
 * (from), or a page frame rect back to PDF user space (to); the result is ordered (x0 <= x1, y0 <= y1). */
DPDF_API dpdf_status dpdf_page_from_user_space(const dpdf_page_t* page, double x0, double y0, double x1, double y1,
                                               double* out_x0, double* out_y0, double* out_x1, double* out_y1,
                                               dpdf_error_t** err);
DPDF_API dpdf_status dpdf_page_to_user_space(const dpdf_page_t* page, double x0, double y0, double x1, double y1,
                                             double* out_x0, double* out_y0, double* out_x1, double* out_y1,
                                             dpdf_error_t** err);
/* The size of the page frame (the page_boundary box, the crop box by default, after /Rotate). */
DPDF_API dpdf_status dpdf_page_size(const dpdf_page_t* page, double* width, double* height);
/* The /Rotate the decoder applied: 0, 90, 180 or 270. */
DPDF_API dpdf_status dpdf_page_rotation(const dpdf_page_t* page, int32_t* degrees);
/* /UserUnit, 1 when the page has none. */
DPDF_API dpdf_status dpdf_page_user_unit(const dpdf_page_t* page, double* user_unit);
DPDF_API dpdf_status dpdf_page_table(const dpdf_page_t* page, int32_t kind,
                                     dpdf_table_t** out, dpdf_error_t** err);
/* dpdf_page_render_with_config with only the scale set. */
DPDF_API dpdf_status dpdf_page_render(const dpdf_page_t* page, double scale,
                                      dpdf_image_t** out, dpdf_error_t** err);
/* The eager image when the canvas size and every option match it, else a render; with a crop,
 * a copy of that region. */
DPDF_API dpdf_status dpdf_page_render_with_config(const dpdf_page_t* page,
                                                  const dpdf_render_config_t* config,
                                                  dpdf_image_t** out, dpdf_error_t** err);
/* The pixels of dpdf_page_render_with_config at `scale` with the crop x0 y0 x1 y1 (page frame) and the page's
 * eager render options (the defaults without an eager render). At the eager canvas size it is cut from the eager
 * image; at another scale the page is rendered once into the page's one slot and cut from it, and later crops at
 * that scale reuse it; a crop at a new scale replaces it (L194). The slot holds width x height x 4 bytes until
 * dpdf_page_release_render_cache or the page's last release (Q72). Thread-safe; two threads at two scales re-render
 * in turn. */
DPDF_API dpdf_status dpdf_page_crop(const dpdf_page_t* page, double x0, double y0, double x1, double y1,
                                    double scale, dpdf_image_t** out, dpdf_error_t** err);
/* Frees dpdf_page_crop's slot (an image cut from it is a copy and stays); NULL is ignored. */
DPDF_API void dpdf_page_release_render_cache(const dpdf_page_t* page);
DPDF_API dpdf_status dpdf_page_intersects(const dpdf_page_t* page, double x0, double y0,
                                          double x1, double y1, uint32_t content_mask,
                                          bool* out, dpdf_error_t** err);
/* The page text in a DPDF_TEXT_* mode, built once per mode; owned by the page. */
DPDF_API dpdf_status dpdf_page_text(const dpdf_page_t* page, int32_t mode, dpdf_span_t* out,
                                    dpdf_error_t** err);
/* Axis-aligned stroked segments as a box table (fields x0, y0, x1, y1). */
DPDF_API dpdf_status dpdf_page_shape_lines(const dpdf_page_t* page, bool horizontal, bool vertical,
                                           double tolerance, dpdf_table_t** out,
                                           dpdf_error_t** err);
/* The bounds of groups of visible shapes that touch within tolerance, as a box table. */
DPDF_API dpdf_status dpdf_page_connected_shape_bounds(const dpdf_page_t* page, double tolerance,
                                                      dpdf_table_t** out, dpdf_error_t** err);
/* The number of encoded images: the IMAGES row count. Needs keep_image_bytes (else MISSING_CONTENT); the count to
 * loop over dpdf_page_decoded_image with is the IMAGES table's dpdf_table_row_count. */
DPDF_API dpdf_status dpdf_page_encoded_image_count(const dpdf_page_t* page, size_t* count,
                                                   dpdf_error_t** err);
/* The image of IMAGES row `index`, its bytes built now and owned by the new handle. */
DPDF_API dpdf_status dpdf_page_encoded_image(const dpdf_page_t* page, size_t index,
                                             dpdf_encoded_image_t** out, dpdf_error_t** err);
/* IMAGES row `index` decoded now at its stored resolution into an RGBA8 image (straight alpha: its soft mask or
 * /Mask; a stencil in its fill colour), through the renderer's colour step; nothing is cached. Needs keep_bitmaps
 * and renderable or keep_image_bytes; `index` runs to the IMAGES table's row count. UNSUPPORTED for 16 bits per
 * component (B95) and /Lab; DAMAGED when the samples do not decode. */
DPDF_API dpdf_status dpdf_page_decoded_image(const dpdf_page_t* page, size_t index, dpdf_image_t** out,
                                             dpdf_error_t** err);
DPDF_API void dpdf_page_retain(dpdf_page_t* page);
DPDF_API void dpdf_page_release(dpdf_page_t* page);

/* ---- table -------------------------------------------------------------- */

DPDF_API dpdf_status dpdf_table_row_count(const dpdf_table_t* table, int64_t* rows);
DPDF_API dpdf_status dpdf_table_column(const dpdf_table_t* table, const char* field,
                                       dpdf_column_t* out, dpdf_error_t** err);
DPDF_API void dpdf_table_retain(dpdf_table_t* table);
DPDF_API void dpdf_table_release(dpdf_table_t* table);

/* ---- image -------------------------------------------------------------- */

DPDF_API dpdf_status dpdf_image_info(const dpdf_image_t* image, int32_t* width, int32_t* height,
                                     int64_t* stride, int32_t* format);
DPDF_API dpdf_status dpdf_image_pixels(const dpdf_image_t* image, const uint8_t** data,
                                       size_t* size);
DPDF_API void dpdf_image_retain(dpdf_image_t* image);
DPDF_API void dpdf_image_release(dpdf_image_t* image);

/* ---- encoded image ------------------------------------------------------- */

/* DPDF_IMAGE_FORMAT_*, DPDF_COLOR_MODEL_*, the size in samples, the bits per component and
 * the placement box (the IMAGES row's x0, y0, x1, y1). */
DPDF_API dpdf_status dpdf_encoded_image_info(const dpdf_encoded_image_t* image, int32_t* format,
                                             int32_t* color_model, int32_t* width, int32_t* height,
                                             int32_t* bits_per_component, double* x0, double* y0,
                                             double* x1, double* y1);
/* Valid while the image is retained; size 0 (data NULL) when no bytes could be made. */
DPDF_API dpdf_status dpdf_encoded_image_bytes(const dpdf_encoded_image_t* image,
                                              const uint8_t** data, size_t* size);
/* The resource name the page draws the image under (Python's PdfImage.name; 4f.1). Owned by the image. */
DPDF_API dpdf_status dpdf_encoded_image_name(const dpdf_encoded_image_t* image, dpdf_span_t* name);
DPDF_API void dpdf_encoded_image_retain(dpdf_encoded_image_t* image);
DPDF_API void dpdf_encoded_image_release(dpdf_encoded_image_t* image);

/* ---- document info (spec §5.1) ------------------------------------------------ */

/* The catalog's /Lang; has_language false (span NULL, 0) when there is none. Owned by the info. */
DPDF_API dpdf_status dpdf_document_info_language(const dpdf_document_info_t* info, bool* has_language,
                                                 dpdf_span_t* language);
/* The /Metadata stream's bytes, the raw XMP packet (L87); has_xmp false (NULL, 0) when there is none. */
DPDF_API dpdf_status dpdf_document_info_xmp(const dpdf_document_info_t* info, bool* has_xmp,
                                            const uint8_t** data, size_t* size);
/* The XMP packet as UTF-8 text (4f.1): decoded by its BOM (UTF-8, UTF-16, UTF-32), else by its XML declaration
 * (UTF-8/16/32, ISO-8859-1, ASCII under Python's codec names), else as UTF-8; an invalid sequence reads as one
 * U+FFFD per maximal invalid subpart (Python's errors="replace"). has_xmp false (NULL, 0) when there is none.
 * Owned by the info. */
DPDF_API dpdf_status dpdf_document_info_xmp_text(const dpdf_document_info_t* info, bool* has_xmp,
                                                 dpdf_span_t* text);
/* /MarkInfo /Marked of a document with a structure tree; false without one. */
DPDF_API dpdf_status dpdf_document_info_marked(const dpdf_document_info_t* info, bool* marked);
/* The header's PDF version ("1.7") and the extension level (0 when none). Owned by the info. */
DPDF_API dpdf_status dpdf_document_info_version(const dpdf_document_info_t* info, dpdf_span_t* pdf_version,
                                                int32_t* extension_level);
/* The /Encrypt parameters as stored: /R, /V, the raw signed /P and DPDF_CRYPT_* methods; all 0 (NONE)
 * when the document is not encrypted. */
DPDF_API dpdf_status dpdf_document_info_encryption(const dpdf_document_info_t* info, bool* encrypted,
                                                   int32_t* revision, int32_t* version, int32_t* permissions,
                                                   int32_t* stream_method, int32_t* string_method,
                                                   int32_t* file_method);
/* The label of 1-based page `page` as a viewer shows it ("1", "2", ... without /PageLabels). */
DPDF_API dpdf_status dpdf_document_info_page_label(const dpdf_document_info_t* info, int32_t page,
                                                   dpdf_span_t* label, dpdf_error_t** err);
/* The catalog's /PageLayout and /PageMode names ("/OneColumn"); has false (NULL, 0) when not a name. */
DPDF_API dpdf_status dpdf_document_info_page_layout(const dpdf_document_info_t* info, bool* has_layout,
                                                    dpdf_span_t* layout);
DPDF_API dpdf_status dpdf_document_info_page_mode(const dpdf_document_info_t* info, bool* has_mode,
                                                  dpdf_span_t* mode);
/* The catalog's /ViewerPreferences as JSON text (the legacy editor's bounded view); has false without one. */
DPDF_API dpdf_status dpdf_document_info_viewer_preferences(const dpdf_document_info_t* info,
                                                           bool* has_preferences, dpdf_span_t* json);
/* The structure tree (/StructTreeRoot) as compact JSON text in the legacy get_structure shape (5b.1, L159);
 * has_structure false (NULL, 0) without one. Owned by the info. */
DPDF_API dpdf_status dpdf_document_info_structure_tree(const dpdf_document_info_t* info, bool* has_structure,
                                                       dpdf_span_t* json);
/* A DPDF_TABLE_* DocumentInfo kind (OUTLINE ... SCRIPTS); a page table kind is refused. The table retains
 * the info. */
DPDF_API dpdf_status dpdf_document_info_table(const dpdf_document_info_t* info, int32_t kind,
                                              dpdf_table_t** out, dpdf_error_t** err);
DPDF_API void dpdf_document_info_retain(dpdf_document_info_t* info);
DPDF_API void dpdf_document_info_release(dpdf_document_info_t* info);

/* ---- editor (spec §11) ----------------------------------------------------- */

/* The flags of dpdf_editor_open (5c): STRICT: a file that needed repairs is DPDF_ERR_DAMAGED; READ_ONLY: every
 * edit is DPDF_ERR_INVALID_EDIT; PRESERVE_PAGE_LABELS: an edit keeps /PageLabels. The usual set is
 * DPDF_EDITOR_PRESERVE_PAGE_LABELS; an unknown bit is DPDF_ERR_INVALID_ARGUMENT. */
#define DPDF_EDITOR_STRICT               0x1u
#define DPDF_EDITOR_READ_ONLY            0x2u
#define DPDF_EDITOR_PRESERVE_PAGE_LABELS 0x4u

/* Opens `source` (its bytes are shared, not copied) with DPDF_EDITOR_* flags. Load errors as dpdf_parser_load,
 * which tries the source's password candidates as the open does (DPDF_PASSWORD_TEXT). */
DPDF_API dpdf_status dpdf_editor_open(const dpdf_source_t* source, uint32_t flags, dpdf_editor_t** out,
                                      dpdf_error_t** err);
/* An empty document (no pages); flags: 0 or DPDF_EDITOR_PRESERVE_PAGE_LABELS, any other bit
 * DPDF_ERR_INVALID_ARGUMENT. */
DPDF_API dpdf_status dpdf_editor_create_empty(uint32_t flags, dpdf_editor_t** out, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_page_count(const dpdf_editor_t* editor, int32_t* count, dpdf_error_t** err);
/* True once the editor works on its own copy of the document (also after a refused first edit, B43). */
DPDF_API dpdf_status dpdf_editor_is_modified(const dpdf_editor_t* editor, bool* modified);
/* Page `page_number` (1-based) of the current document, decoded now under the editor's lock with the
 * decode options of `options_or_null` (its document and selection are ignored; NULL: the defaults);
 * an eager render is refused. The page holds nothing of the editor. */
DPDF_API dpdf_status dpdf_editor_page(const dpdf_editor_t* editor, int32_t page_number,
                                      const dpdf_request_t* options_or_null, dpdf_page_t** out,
                                      dpdf_error_t** err);
/* The DocumentInfo of the current document (spec §5.1); an edited one reports the output encryption. */
DPDF_API dpdf_status dpdf_editor_info(const dpdf_editor_t* editor, dpdf_document_info_t** out,
                                      dpdf_error_t** err);
/* The interchange value (L204 (5)): the bytes the document can be parsed from, the opened source while unmodified,
 * else the written current state (shared, not copied), with the password that opens them (the output user
 * password; none when it is empty or the output is unencrypted). */
DPDF_API dpdf_status dpdf_editor_source(const dpdf_editor_t* editor, dpdf_source_t** out, dpdf_error_t** err);
/* The current state written as a complete PDF (always a rewrite): the serialization, bytes only (L204 (5)). The
 * handle carries no password (read it with dpdf_source_bytes); an encrypted output loads from dpdf_editor_source,
 * or from a new source with the password. */
DPDF_API dpdf_status dpdf_editor_to_bytes(const dpdf_editor_t* editor, dpdf_source_t** out, dpdf_error_t** err);
/* to_bytes's document written to the file `utf8_path` (UTF-8; wide on Windows), atomically (4f.3, spec §11): links
 * followed; a target that is not a regular file or has several hard links is refused; the bytes go to a temporary
 * sibling with the target's owner, mode and ACL (Windows: DACL and owner), flushed, then renamed over the target
 * unless it changed meanwhile. Any failure is DPDF_ERR_WRITE and leaves the target unchanged and no temporary file;
 * an empty path is DPDF_ERR_INVALID_ARGUMENT. */
DPDF_API dpdf_status dpdf_editor_write_to_path(const dpdf_editor_t* editor, const char* utf8_path, dpdf_error_t** err);
/* object_streams: a DPDF_OBJECT_STREAMS_* value. An edit (the editor then works on its copy). */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_set_output_options(dpdf_editor_t* editor, bool compress_streams,
                                                    dpdf_object_streams object_streams, bool linearize,
                                                    dpdf_error_t** err);
/* A bounded JSON view (depth 1..32) of object `object_id` (>= 1), the trailer, the catalog: UTF-8,
 * NUL-terminated, owned by the caller (dpdf_text_release). */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_get_object(const dpdf_editor_t* editor, int32_t object_id, int32_t depth,
                                            char** json, dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_trailer(const dpdf_editor_t* editor, int32_t depth, char** json,
                                         dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_root_object(const dpdf_editor_t* editor, int32_t depth, char** json,
                                             dpdf_error_t** err);
DPDF_API void dpdf_text_release(char* text);

/* Page edits (4e.2; spec §11): today's Python PdfEditor names. Page numbers are 1-based and resolved at
 * the call; one outside 1 … page_count (insertion: 1 … page_count + 1, which appends) is
 * DPDF_ERR_INVALID_ARGUMENT. What the engine refuses is DPDF_ERR_INVALID_EDIT; a read_only editor
 * refuses every edit. A refused edit leaves the written bytes and the page count unchanged. */
DPDF_API dpdf_status dpdf_editor_remove_page(dpdf_editor_t* editor, int32_t page_no, bool clean,
                                             bool detach_references, dpdf_error_t** err);
/* to_page_no: the page's position afterwards. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_move_page(dpdf_editor_t* editor, int32_t page_no, int32_t to_page_no,
                                           dpdf_error_t** err);
/* Clockwise, a multiple of 90: rotate_page adds to the page's rotation, set_page_rotation sets it. */
DPDF_API dpdf_status dpdf_editor_rotate_page(dpdf_editor_t* editor, int32_t page_no, int32_t angle,
                                             dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_set_page_rotation(dpdf_editor_t* editor, int32_t page_no, int32_t angle,
                                                   dpdf_error_t** err);
/* box: a DPDF_BOX_* value. */
DPDF_API dpdf_status dpdf_editor_set_page_box(dpdf_editor_t* editor, int32_t page_no, dpdf_box box,
                                              double left, double bottom, double right, double top,
                                              dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_scale_page(dpdf_editor_t* editor, int32_t page_no, double sx, double sy,
                                            dpdf_error_t** err);
/* Scales the page so that its media box gets this size in points. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_scale_page_to(dpdf_editor_t* editor, int32_t page_no, double width,
                                               double height, dpdf_error_t** err);
/* ctm: a b c d e f, applied to the content and annotations (the boxes stay). */
DPDF_API dpdf_status dpdf_editor_transform_page(dpdf_editor_t* editor, int32_t page_no, const double ctm[6],
                                                dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_transfer_page_rotation_to_content(dpdf_editor_t* editor, int32_t page_no,
                                                                   dpdf_error_t** err);
/* The copy goes before before_page_no (0: after the last page, under the lock); *out is a view of it (4e.2c),
 * released by dpdf_page_view_release. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_duplicate_page(dpdf_editor_t* editor, int32_t page_no, int32_t before_page_no,
                                                dpdf_page_view_t** out, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_insert_blank_page(dpdf_editor_t* editor, int32_t before_page_no, double width,
                                                   double height, dpdf_page_view_t** out, dpdf_error_t** err);
/* A copy of the view's page (a view of this or another editor; STALE_HANDLE once that editor's page list
 * changed) before before_page_no, or after the last (add_page, under the lock); *out is a view of the copy. */
DPDF_API dpdf_status dpdf_editor_insert_page(dpdf_editor_t* editor, const dpdf_page_view_t* page,
                                             int32_t before_page_no, dpdf_page_view_t** out, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_add_page(dpdf_editor_t* editor, const dpdf_page_view_t* page,
                                          dpdf_page_view_t** out, dpdf_error_t** err);
/* text: UTF-8, Latin text in a DPDF_FONT_* font; baseline at (x, y); r, g, b in 0 … 1. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_draw_text(dpdf_editor_t* editor, int32_t page_no, const char* text, double x,
                                           double y, double size, dpdf_standard_font font, double r, double g,
                                           double b, dpdf_error_t** err);
/* Copies pages of `source` (its own password, tried as dpdf_editor_open's) before before_page_no (0: after the last page, resolved under
 * the editor's lock): page_nos_or_null (1-based in the source, repeats allowed; NULL: every page, count
 * ignored; count 0: nothing). import_outline: the source's bookmarks to a copied page; outline_item_or_null:
 * a new top-level bookmark above them. */
DPDF_API dpdf_status dpdf_editor_append(dpdf_editor_t* editor, const dpdf_source_t* source,
                                        const int32_t* page_nos_or_null, size_t count, int32_t before_page_no,
                                        bool import_outline, const char* outline_item_or_null,
                                        dpdf_error_t** err);
/* The flags of dpdf_editor_overlay_page (5c, IC1); 0: over the page, placed with the ctm, not clipped, the media
 * box kept. UNDER: under the page's content; FIT: fitted to the page (not with a ctm); CROP: clipped to the source
 * page's crop box; EXPAND: the media box grows to hold it. An unknown bit is DPDF_ERR_INVALID_ARGUMENT. */
#define DPDF_OVERLAY_UNDER  0x1u
#define DPDF_OVERLAY_FIT    0x2u
#define DPDF_OVERLAY_CROP   0x4u
#define DPDF_OVERLAY_EXPAND 0x8u

/* Draws the page of source_page (a view of this or another editor, as insert_page) on page page_no as vector
 * content, with DPDF_OVERLAY_* flags: fitted (DPDF_OVERLAY_FIT), or placed with ctm_or_null (a b c d e f; NULL:
 * identity; not with DPDF_OVERLAY_FIT). */
DPDF_API dpdf_status dpdf_editor_overlay_page(dpdf_editor_t* editor, int32_t page_no,
                                              const dpdf_page_view_t* source_page, uint32_t flags,
                                              const double* ctm_or_null, dpdf_error_t** err);

/* Document edits (4e.2b; spec §11), today's Python names; NULL for an _or_null argument is Python's None. */
/* /Info entries: keys[i] ("Title" or "/Title") gets values[i]; a NULL value removes the entry. */
DPDF_API dpdf_status dpdf_editor_add_metadata(dpdf_editor_t* editor, const char* const* keys,
                                              const char* const* values, size_t count, dpdf_error_t** err);
/* The XMP packet's bytes; NULL removes the /Metadata stream. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_set_xmp_metadata(dpdf_editor_t* editor, const uint8_t* packet_or_null,
                                                  size_t size, dpdf_error_t** err);
/* The XMP packet as UTF-8 text (4f.1, Python's str form): a leading U+FEFF is dropped and the text is written in
 * the encoding its XML declaration names (UTF-8 without one; UTF-16 and UTF-32 with a little-endian BOM).
 * INVALID_ARGUMENT: text that is not UTF-8, another declared encoding, a character the encoding cannot hold. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_set_xmp_metadata_text(dpdf_editor_t* editor, const char* text, size_t size,
                                                       dpdf_error_t** err);
/* A DPDF_PAGE_LAYOUT_* value; set_page_mode: a DPDF_PAGE_MODE_* value. */
DPDF_API dpdf_status dpdf_editor_set_page_layout(dpdf_editor_t* editor, dpdf_page_layout layout,
                                                 dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_set_page_mode(dpdf_editor_t* editor, dpdf_page_mode mode, dpdf_error_t** err);
/* Opens the document at page page_no, fitted; page_no 0 (Python's None) removes the open action. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_set_open_destination(dpdf_editor_t* editor, int32_t page_no, dpdf_error_t** err);
/* Labels pages first_page_no ... last_page_no: style a DPDF_LABEL_STYLE_* value, numbered from start (>= 1;
 * Python's None is 1). Pages after the range keep their labels. */
DPDF_API dpdf_status dpdf_editor_set_page_label(dpdf_editor_t* editor, int32_t first_page_no, int32_t last_page_no,
                                                dpdf_label_style style, const char* prefix_or_null,
                                                int32_t start, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_add_named_destination(dpdf_editor_t* editor, const char* title, int32_t page_no,
                                                       dpdf_error_t** err);
/* Outline items by id (the OUTLINE table's object column). move: under parent (0: the top level) at the
 * 0-based index among its new siblings (negative: last); its children move with it. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_remove_outline_item(dpdf_editor_t* editor, int32_t item_id, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_move_outline_item(dpdf_editor_t* editor, int32_t item_id, int32_t parent,
                                                   int32_t index, dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_clear_outline(dpdf_editor_t* editor, dpdf_error_t** err);
/* Typed outline items (4f.2, L111), today's Python add_outline_item and update_outline_item. `fields` is the set
 * of DPDF_OUTLINE_* members given (another bit: INVALID_ARGUMENT); a NULL pointer or page_no 0 given is Python's
 * None. add: a member not given takes Python's default (no page, url, position or color; not bold or italic;
 * open), the title is required; *item_id is the new item's id, the last child of parent (0: the top level).
 * update: only the members given change; a page or url given replaces the target (both None: no target), and
 * left/top/zoom need it. The item opens page_no (1-based), fitted, or at left/top/zoom (a NULL one keeps the
 * viewer's), or url; not both (INVALID_ARGUMENT), and a position needs a page (INVALID_ARGUMENT). color: r, g, b
 * in 0 ... 1 (else INVALID_ARGUMENT); None is the viewer's default. is_open false shows its children folded. */
#define DPDF_OUTLINE_TITLE 0x001u
#define DPDF_OUTLINE_PAGE 0x002u
#define DPDF_OUTLINE_URL 0x004u
#define DPDF_OUTLINE_LEFT 0x008u
#define DPDF_OUTLINE_TOP 0x010u
#define DPDF_OUTLINE_ZOOM 0x020u
#define DPDF_OUTLINE_COLOR 0x040u
#define DPDF_OUTLINE_BOLD 0x080u
#define DPDF_OUTLINE_ITALIC 0x100u
#define DPDF_OUTLINE_OPEN 0x200u
typedef struct dpdf_outline_item_t
{
  uint32_t struct_size; /* sizeof(dpdf_outline_item_t), set by the caller; less: INVALID_ARGUMENT (Q85) */
  uint32_t fields;           /* DPDF_OUTLINE_* bits */
  const char* title;         /* UTF-8 */
  int32_t page_no;           /* 1-based; 0: None */
  const char* url_or_null;
  const double* left_or_null;
  const double* top_or_null;
  const double* zoom_or_null;
  const double* color_or_null; /* 3 values */
  bool bold;
  bool italic;
  bool is_open;
} dpdf_outline_item_t;
DPDF_API dpdf_status dpdf_editor_add_outline_item(dpdf_editor_t* editor, const dpdf_outline_item_t* item,
                                                  int32_t parent, int32_t* item_id, dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_update_outline_item(dpdf_editor_t* editor, int32_t item_id,
                                                     const dpdf_outline_item_t* changes, dpdf_error_t** err);

/* Forms: values[i] for field names[i] (fully qualified, or an unambiguous partial name); a checkbox takes
 * "true", "false" or a state, a radio group a state or "/Off". flatten: the widgets become page content.
 * *updated: the number of fields set. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_update_form_field_values(dpdf_editor_t* editor, const char* const* names,
                                                          const char* const* values, size_t count, bool flatten,
                                                          int32_t* updated, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_set_need_appearances_writer(dpdf_editor_t* editor, bool state, dpdf_error_t** err);
/* Paints every visible annotation, form widgets included, into its page and removes it. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_flatten_annotations(dpdf_editor_t* editor, dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_remove_form_field(dpdf_editor_t* editor, const char* name, dpdf_error_t** err);
/* New form fields (4f.2, L111), today's Python add_* methods; Python's defaults are font_size 12, read_only,
 * required, multiline, editable and checked false. name: new in the form, no period; rect: left, bottom, right,
 * top on page page_no. A text field and a choice field show value_or_null (NULL: none) in Helvetica at
 * font_size; a choice field lists options[0 ... count - 1], and its value must be one of them unless editable; a
 * checkbox's on state is "/Yes". A radio group has one button per state, states[i] over rects[4i ... 4i + 3]
 * (states distinct: else INVALID_ARGUMENT), selected_or_null (NULL: none) on. A signature field is empty and not
 * read-only. What the form refuses (a used name, an unknown value) is INVALID_EDIT. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_add_text_field(dpdf_editor_t* editor, int32_t page_no, const char* name,
                                                const double rect[4], const char* value_or_null, bool multiline,
                                                double font_size, bool read_only, bool required,
                                                const char* tooltip_or_null, dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_add_checkbox(dpdf_editor_t* editor, int32_t page_no, const char* name,
                                              const double rect[4], bool checked, bool read_only, bool required,
                                              const char* tooltip_or_null, dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_add_choice_field(dpdf_editor_t* editor, int32_t page_no, const char* name,
                                                  const double rect[4], const char* const* options, size_t count,
                                                  const char* value_or_null, bool editable, double font_size,
                                                  bool read_only, bool required, const char* tooltip_or_null,
                                                  dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_add_radio_group(dpdf_editor_t* editor, int32_t page_no, const char* name,
                                                 const char* const* states, const double* rects, size_t count,
                                                 const char* selected_or_null, bool read_only, bool required,
                                                 const char* tooltip_or_null, dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_add_signature_field(dpdf_editor_t* editor, int32_t page_no, const char* name,
                                                     const double rect[4], bool required,
                                                     const char* tooltip_or_null, dpdf_error_t** err);
/* PROVISIONAL: the DPDF_FIELD_* bits and dpdf_field_changes_t. Changes the members of form field `name` given in
 * `fields` (DPDF_FIELD_* bits; another: INVALID_ARGUMENT), as today's Python update_form_field: new_name renames
 * its last name part; rect moves or resizes a field with one widget; tooltip_or_null NULL removes the tooltip;
 * options[0 ... option_count - 1] replace a choice field's. */
#define DPDF_FIELD_NAME 0x01u
#define DPDF_FIELD_RECT 0x02u
#define DPDF_FIELD_READ_ONLY 0x04u
#define DPDF_FIELD_REQUIRED 0x08u
#define DPDF_FIELD_TOOLTIP 0x10u
#define DPDF_FIELD_OPTIONS 0x20u
typedef struct dpdf_field_changes_t
{
  uint32_t struct_size; /* sizeof(dpdf_field_changes_t), set by the caller; less: INVALID_ARGUMENT (Q85) */
  uint32_t fields; /* DPDF_FIELD_* bits */
  const char* new_name;
  double rect[4];
  bool read_only;
  bool required;
  const char* tooltip_or_null;
  const char* const* options;
  size_t option_count;
} dpdf_field_changes_t;
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_update_form_field(dpdf_editor_t* editor, const char* name,
                                                   const dpdf_field_changes_t* changes, dpdf_error_t** err);

/* Contents pages and images (4f.2, b11, b12), today's Python add_table_of_contents and add_image. Both insert
 * before before_page_no (0: after the last page) and return views of the new pages, in order: an array of *count
 * views owned by the caller (dpdf_page_views_release; none: NULL and 0). A page size is a name (page_size_name, a
 * DPDF_PAGE_SIZE_* value) or page_size[0 ... 1] (width, height in points, finite and positive), not both
 * (INVALID_ARGUMENT); neither (DPDF_PAGE_SIZE_NONE and NULL) is Python's None. */
/* The outline as linked contents pages: every bookmark (deeper than *max_depth_or_null left out; NULL: none) a
 * line indented by its depth, with its page's label on the right; title (Python's "Contents") above, in a
 * DPDF_FONT_* font (Python's Helvetica) at size (Python's 11). Characters outside WinAnsi are "?"; long titles are
 * cut with U+2026. The pages take the page size given, else that of the page they precede (the last, at the end),
 * else A4. No outline: no pages, before the size and page size are checked (as Python). */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_add_table_of_contents(dpdf_editor_t* editor, int32_t before_page_no,
                                                       const char* title, dpdf_standard_font font, double size,
                                                       const int32_t* max_depth_or_null,
                                                       dpdf_page_size_name page_size_name,
                                                       const double* page_size_or_null, dpdf_page_view_t*** views,
                                                       size_t* count, dpdf_error_t** err);
/* PROVISIONAL. An image prepared for a page (Python's _pdf_images.Picture; no decoding here): width x height pixels in
 * colorspace (a DPDF_COLORSPACE_* value); data a JPEG file (is_jpeg) or width x height x components samples; invert:
 * samples stored inverted (Adobe CMYK JPEG); alpha_or_null width x height opacity samples; dpi_or_null its x and y
 * resolution (NULL, or not finite and positive: 72); rotate the clockwise page rotation that shows it upright. */
typedef struct dpdf_picture_t
{
  uint32_t struct_size; /* sizeof(dpdf_picture_t), set by the caller; less: INVALID_ARGUMENT (Q85) */
  int32_t width;
  int32_t height;
  dpdf_colorspace colorspace;
  const uint8_t* data;
  size_t data_size;
  bool is_jpeg;
  bool invert;
  const uint8_t* alpha_or_null;
  size_t alpha_size;
  const double* dpi_or_null;
  int32_t rotate;
} dpdf_picture_t;
/* One page per picture, in one edit (all or none). Without a page size a page is its image at dpi_or_null (else
 * the picture's resolution, else 72) plus margin on every side; with one the image is centred and scaled to fill
 * the page inside the margin. Python's defaults: margin 0, dpi None. No pictures: no pages, before the margin and
 * dpi are checked (as Python). INVALID_ARGUMENT: a margin not finite and nonnegative, a dpi not finite and
 * positive, a margin that leaves no room, a colorspace outside DPDF_COLORSPACE_*; what the engine refuses in a
 * picture (its sizes) is INVALID_EDIT. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_add_images(dpdf_editor_t* editor, const dpdf_picture_t* pictures, size_t count,
                                            int32_t before_page_no, dpdf_page_size_name page_size_name,
                                            const double* page_size_or_null, double margin,
                                            const double* dpi_or_null, dpdf_page_view_t*** views,
                                            size_t* view_count, dpdf_error_t** err);

/* JSON dictionaries (4f.2, L111; docs/api/schemas/pdf-dictionary.v1.schema.json): a JSON object (UTF-8,
 * NUL-terminated) keyed by PDF name ("/Subtype" or "Subtype"), written as PDF syntax as today's Python writes a
 * dict: a string starting with "/" is a name, except as the value of a text key (/Contents, /URI, /T, ...); other
 * strings, null, booleans, numbers, arrays and objects are their PDF counterparts. Text that is not such an object
 * is DPDF_ERR_INVALID_ARGUMENT, before any change. set_viewer_preferences replaces /ViewerPreferences (NULL removes
 * it). add_annotation adds an annotation to page_no ("/Subtype" and "/Rect" required: DPDF_ERR_INVALID_EDIT
 * without); *created_or_null (NULL: not read) is the created annotation as JSON text (dpdf_text_release), in the
 * shape of dpdf_page_view_annotations. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_set_viewer_preferences(dpdf_editor_t* editor, const char* json_or_null,
                                                        dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_add_annotation(dpdf_editor_t* editor, int32_t page_no, const char* json,
                                                char** created_or_null, dpdf_error_t** err);

/* Annotations: a link over rect (left, bottom, right, top) on page_no to page target_page_no. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_add_link(dpdf_editor_t* editor, int32_t page_no, const double rect[4],
                                          int32_t target_page_no, dpdf_error_t** err);
/* Removes, from every page (one page per lock, as Python), the annotations of these subtypes ("/Link" or
 * "Link"); NULL or count 0: all but form widgets ("/Widget" removes widgets and their emptied fields). */
DPDF_API dpdf_status dpdf_editor_remove_annotations(dpdf_editor_t* editor, const char* const* subtypes_or_null,
                                                    size_t count, int32_t* removed, dpdf_error_t** err);

/* Attachments: embeds data under filename, replacing one of that name. */
DPDF_API dpdf_status dpdf_editor_add_attachment(dpdf_editor_t* editor, const char* filename, const uint8_t* data,
                                                size_t size, const char* description_or_null,
                                                const char* mime_type_or_null, dpdf_error_t** err);
/* *removed false: there was none. */
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_remove_attachment(dpdf_editor_t* editor, const char* name, bool* removed,
                                                   dpdf_error_t** err);
/* The content of the attachment `name`, owned by the caller (dpdf_bytes_release). */
DPDF_API dpdf_status dpdf_editor_get_attachment(const dpdf_editor_t* editor, const char* name, uint8_t** data,
                                                size_t* size, dpdf_error_t** err);
DPDF_API void dpdf_bytes_release(uint8_t* data);

/* Output encryption (4f.1): everything written from now on (to_bytes, source) is encrypted with `algorithm`
 * (DPDF_ENCRYPT_*). The user password opens the document (empty: anyone may); the owner password (NULL: the user
 * password) grants everything. Each is user_size / owner_size bytes of a DPDF_PASSWORD_* kind: text is prepared
 * for the algorithm (AES-256 revisions SASLprep and UTF-8, earlier ones Latin-1, else UTF-8), bytes are used as
 * given. permissions: DPDF_PERMIT_* bits, what the user password allows (reported, not enforced). Without this
 * call the output is unencrypted, whatever the source was. */
DPDF_API dpdf_status dpdf_editor_encrypt(dpdf_editor_t* editor, int32_t user_kind, const uint8_t* user_password,
                                         size_t user_size, int32_t owner_kind, const uint8_t* owner_password_or_null,
                                         size_t owner_size, int32_t algorithm, uint32_t permissions,
                                         dpdf_error_t** err);
/* The output is written unencrypted again. */
DPDF_API dpdf_status dpdf_editor_remove_encryption(dpdf_editor_t* editor, dpdf_error_t** err);

/* Scripts: a document-level script (stored, never run); *removed: scripts and scripted actions removed. */
DPDF_API dpdf_status dpdf_editor_add_js(dpdf_editor_t* editor, const char* javascript, const char* name_or_null,
                                        dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_remove_javascript(dpdf_editor_t* editor, int32_t* removed, dpdf_error_t** err);

/* Form reads: the fields by fully qualified name as JSON text (dpdf_text_release), today's shape with
 * 1-based "pages" (L99 Q26); whether there is an AcroForm, an XFA form, a field widget on page_no. */
DPDF_API dpdf_status dpdf_editor_get_fields(const dpdf_editor_t* editor, char** json, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_has_form(const dpdf_editor_t* editor, bool* has_form, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_editor_has_xfa(const dpdf_editor_t* editor, bool* has_xfa, dpdf_error_t** err);
/* PROVISIONAL. */
DPDF_API dpdf_status dpdf_editor_has_form_on_page(const dpdf_editor_t* editor, int32_t page_no, bool* has_form,
                                                  dpdf_error_t** err);

/* Page views (Python's get_page -> PdfEditorPage; L99 Q22): the page with this number now. A view retains its
 * editor; every read is live, under the editor's lock, without decoding the page. Once the page list changes
 * (a page removed or moved, one inserted before the last; pages added after the last change nothing), every
 * read of the view is DPDF_ERR_STALE_HANDLE. */
DPDF_API dpdf_status dpdf_editor_get_page(const dpdf_editor_t* editor, int32_t page_no, dpdf_page_view_t** out,
                                          dpdf_error_t** err);
/* Views of the pages showing the field `name` (fully qualified), in page order: an array of *count views owned
 * by the caller, released with dpdf_page_views_release; no such field is DPDF_ERR_INVALID_ARGUMENT. */
DPDF_API dpdf_status dpdf_editor_get_pages_showing_field(const dpdf_editor_t* editor, const char* name,
                                                         dpdf_page_view_t*** views, size_t* count,
                                                         dpdf_error_t** err);
/* Releases each view and the array. */
DPDF_API void dpdf_page_views_release(dpdf_page_view_t** views, size_t count);
/* The view's page number in `editor`; a view of another editor is DPDF_ERR_INVALID_ARGUMENT. */
DPDF_API dpdf_status dpdf_editor_get_page_no(const dpdf_editor_t* editor, const dpdf_page_view_t* view,
                                             int32_t* page_no, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_page_view_page_no(const dpdf_page_view_t* view, int32_t* page_no, dpdf_error_t** err);
/* A DPDF_BOX_* box as stored on the page, in PDF user space (inherited and defaulted as PDF says): left, bottom,
 * right, top. */
DPDF_API dpdf_status dpdf_page_view_box(const dpdf_page_view_t* view, dpdf_box box, double bounds[4],
                                        dpdf_error_t** err);
/* Clockwise /Rotate: 0, 90, 180 or 270; /UserUnit (1 when absent). */
DPDF_API dpdf_status dpdf_page_view_rotation(const dpdf_page_view_t* view, int32_t* rotation, dpdf_error_t** err);
DPDF_API dpdf_status dpdf_page_view_user_unit(const dpdf_page_view_t* view, double* user_unit, dpdf_error_t** err);
/* The page's annotations as JSON text (dpdf_text_release), today's shape: one object per annotation keyed by
 * PDF name; "index" is its position in /Annots (the annotation table's index); a link into the document has
 * "page", its 1-based target (L99 Q26). */
DPDF_API dpdf_status dpdf_page_view_annotations(const dpdf_page_view_t* view, char** json, dpdf_error_t** err);
/* The page's DPDF_TABLE_ANNOTATIONS table, read now from the live page: index, subtype and the raw rect_* (PDF user
 * space), the rows of dpdf_page_table's on the same file, without the page-frame x0 ... y1. Owns its rows. */
DPDF_API dpdf_status dpdf_page_view_annotation_table(const dpdf_page_view_t* view, dpdf_table_t** out,
                                                     dpdf_error_t** err);
DPDF_API void dpdf_page_view_retain(dpdf_page_view_t* view);
DPDF_API void dpdf_page_view_release(dpdf_page_view_t* view);

DPDF_API void dpdf_editor_retain(dpdf_editor_t* editor);
DPDF_API void dpdf_editor_release(dpdf_editor_t* editor);

#ifdef __cplusplus
}
#endif

#endif /* DOCLING_PDF_H */
