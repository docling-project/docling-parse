/* A libFuzzer target on the C ABI (plan 4.6): the input is one PDF file's bytes.
 *
 * Parser route: the bytes as a source, loaded into a one-thread parser; the document info; the first few pages
 * decoded renderable, every page table read, and a small render. Editor route: the same source opened in the
 * editor, page 1 decoded, the document written to bytes.
 *
 * Built only with -DDOCLING_PDF_BUILD_FUZZERS=ON and clang; the recipe is in docs/development/testing.md. The
 * assets come from DOCLING_PDF_RESOURCES. */
#include <stddef.h>
#include <stdint.h>

#include "docling_pdf.h"

#define MAX_PAGES 4

static void drop(dpdf_error_t** err)
{
    dpdf_error_release(*err);
    *err = NULL;
}

int LLVMFuzzerInitialize(int* argc, char*** argv)
{
    (void)argc;
    (void)argv;
    dpdf_error_t* err = NULL;
    dpdf_set_log_level(DPDF_LOG_FATAL, &err); /* the logs of a damaged file are not findings */
    drop(&err);
    return 0;
}

static void read_page(dpdf_page_t* page, const dpdf_render_config_t* config)
{
    dpdf_error_t* err = NULL;
    for (int32_t kind = DPDF_TABLE_CHAR_CELLS; kind <= DPDF_TABLE_HYPERLINKS; ++kind) {
        dpdf_table_t* table = NULL;
        if (dpdf_page_table(page, kind, &table, &err) == DPDF_OK) {
            int64_t rows = 0;
            dpdf_table_row_count(table, &rows);
            dpdf_table_release(table);
        }
        drop(&err);
    }
    dpdf_image_t* image = NULL;
    if (dpdf_page_render_with_config(page, config, &image, &err) == DPDF_OK) {
        dpdf_image_release(image);
    }
    drop(&err);
}

static void parse(const dpdf_source_t* source, const dpdf_render_config_t* config)
{
    dpdf_error_t* err = NULL;
    dpdf_parser_t* parser = NULL;
    dpdf_request_t* request = NULL;
    dpdf_run_t* run = NULL;
    uint64_t doc = 0;
    if (dpdf_parser_create(1, 2, 0, &parser, &err) != DPDF_OK) {
        drop(&err);
        return;
    }
    if (dpdf_parser_load(parser, source, &doc, &err) == DPDF_OK) {
        dpdf_document_info_t* info = NULL;
        if (dpdf_parser_document_info(parser, doc, &info, &err) == DPDF_OK) {
            dpdf_document_info_release(info);
        }
        drop(&err);
        if (dpdf_request_create(doc, &request, &err) == DPDF_OK &&
            dpdf_request_set_range(request, 1, MAX_PAGES, &err) == DPDF_OK &&
            dpdf_request_set_renderable(request, true, &err) == DPDF_OK &&
            dpdf_run_create(parser, (const dpdf_request_t* const*)&request, 1, &run, &err) == DPDF_OK) {
            for (;;) {
                int32_t state = 0;
                int32_t page_number = 0;
                uint64_t got = 0;
                dpdf_page_t* page = NULL;
                dpdf_status s = dpdf_run_next(run, &state, &got, &page_number, &page, &err);
                drop(&err);
                if (s != DPDF_OK || (state != DPDF_RUN_PAGE && state != DPDF_RUN_PAGE_ERROR)) {
                    break;
                }
                if (page != NULL) {
                    read_page(page, config);
                    dpdf_page_release(page);
                }
            }
        }
        drop(&err);
    }
    drop(&err);
    dpdf_run_release(run);
    dpdf_request_release(request);
    dpdf_parser_release(parser);
}

static void edit(const dpdf_source_t* source)
{
    dpdf_error_t* err = NULL;
    dpdf_editor_t* editor = NULL;
    if (dpdf_editor_open(source, 0, &editor, &err) != DPDF_OK) {
        drop(&err);
        return;
    }
    dpdf_page_t* page = NULL;
    if (dpdf_editor_page(editor, 1, NULL, &page, &err) == DPDF_OK) {
        dpdf_page_release(page);
    }
    drop(&err);
    dpdf_source_t* written = NULL;
    if (dpdf_editor_to_bytes(editor, &written, &err) == DPDF_OK) {
        dpdf_source_release(written);
    }
    drop(&err);
    dpdf_editor_release(editor);
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    dpdf_error_t* err = NULL;
    dpdf_source_t* source = NULL;
    if (dpdf_source_from_bytes(data, size, DPDF_PASSWORD_TEXT, NULL, 0, &source, &err) != DPDF_OK) {
        drop(&err);
        return 0;
    }
    dpdf_render_config_t* config = NULL;
    /* a small fixed canvas, so a hostile page size does not make a huge image */
    if (dpdf_render_config_create(&config, &err) == DPDF_OK &&
        dpdf_render_config_set_canvas_size(config, 64, 0, &err) == DPDF_OK) {
        parse(source, config);
    }
    drop(&err);
    dpdf_render_config_release(config);
    edit(source);
    dpdf_source_release(source);
    return 0;
}
