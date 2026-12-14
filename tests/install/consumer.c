/* SPDX-License-Identifier: MIT */

/* Built through pkg-config against an installed prefix: prints the version and the page count. */

#include <stdio.h>

#include <docling_pdf.h>

int main(int argc, char** argv)
{
    dpdf_parser_t* parser = NULL;
    dpdf_source_t* source = NULL;
    dpdf_error_t* err = NULL;
    uint64_t doc = 0;
    int32_t pages = 0;
    if (argc != 2 || dpdf_parser_create(1, 1, 0, &parser, &err) != DPDF_OK ||
        dpdf_source_from_file(argv[1], 0, NULL, 0, &source, &err) != DPDF_OK ||
        dpdf_parser_load(parser, source, &doc, &err) != DPDF_OK ||
        dpdf_parser_page_count(parser, doc, &pages, &err) != DPDF_OK) {
        fprintf(stderr, "%s\n", err ? dpdf_error_message(err) : "usage: c_consumer <pdf>");
        return 1;
    }
    printf("%s %d\n", dpdf_version(), (int)pages);
    dpdf_source_release(source);
    dpdf_parser_release(parser);
    return 0;
}
