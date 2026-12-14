# C

The C interface is one header, `docling_pdf.h`, and one shared library, `libdocling_pdf`. It is plain C99 and is
the base of every other binding. The C++, Python and Rust bindings are built on it.

## Build and link

<!-- not-final: packaging | C users build the library from a checkout; recheck when release archives or system packages exist (packaging step), and the per-minor library file name (L290 (b)) -->

There are no prebuilt C packages yet: build the library from a checkout with CMake and install it into a folder of
your choice ([installation](../getting_started/installation.md)):

```sh
cmake -B build -DDOCLING_PDF_BUILD_PYTHON=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cmake --install build --config Release --prefix "$PREFIX"
```

`$PREFIX` then holds `include/docling_pdf.h`, `lib/libdocling_pdf` (`.so` on Linux, `.dylib` on macOS; `lib64` on
some Linux systems) and `share/docling-pdf/pdf_resources`, the fonts and encodings the library reads at start-up. On
Windows the DLL is in `bin`. The [installation](../getting_started/installation.md#native-build-with-cmake) lists
the whole tree.

Compile and link a program against it. The `rpath` lets the program find the library when it runs:

```sh
cc -std=c99 -o example example.c -I"$PREFIX/include" -L"$PREFIX/lib" -ldocling_pdf -Wl,-rpath,"$PREFIX/lib"
./example
```

`pkg-config --cflags --libs docling-pdf`, with `PKG_CONFIG_PATH=$PREFIX/lib/pkgconfig`, gives the `-I`, `-L` and
`-l` flags (not the rpath). If `$PREFIX` contains a space, freedesktop pkg-config 0.29 also needs
`--define-prefix`; pkgconf needs nothing.

The library finds `share/docling-pdf/pdf_resources` from its own folder. To keep it elsewhere, set the
`DOCLING_PDF_RESOURCES` environment variable or call `dpdf_set_resources_dir` before the first parser.

The examples on this page were compiled with exactly this line on macOS and run in a folder that holds
`report.pdf`, a three-page paper.

## The rules of the interface

- **Status codes.** Every call that can fail returns a `dpdf_status`: `DPDF_OK` (0) or an error code. Its last
  parameter is `dpdf_error_t** err`: on failure it receives an error with the message, which you release with
  `dpdf_error_release`. Pass `NULL` if you only need the code. The codes are in
  [status codes](../concepts/threads-errors-memory.md#status-codes).
- **Handles.** Sources, parsers, runs, pages, tables and images are reference-counted: a call that creates one
  returns it with one reference, `dpdf_<type>_retain` adds one, `dpdf_<type>_release` drops one. Releasing
  `NULL` does nothing. Requests, render configs and errors have one owner and only a `release`.
- **Views.** A column, a text span or image pixels point into the handle they came from and are valid while it
  is retained. Strings in tables are `dpdf_span_t` (`data`, `length`), UTF-8 and **not** NUL-terminated.
- **Pages** are numbered from 1; table rows from 0.

## Parse a document

This program prints the number of words and the first line of each page. It reports a failed page and goes on,
and it releases every handle on every path:

```c
#include <docling_pdf.h>
#include <stdio.h>
#include <string.h>

static int report(dpdf_error_t* err)
{
    fprintf(stderr, "error %d: %s\n", (int)dpdf_error_category(err), dpdf_error_message(err));
    dpdf_error_release(err);
    return 1;
}

int main(void)
{
    dpdf_error_t* err = NULL;
    dpdf_source_t* source = NULL;
    dpdf_parser_t* parser = NULL;
    dpdf_request_t* request = NULL;
    dpdf_run_t* run = NULL;
    uint64_t doc = 0;
    int status = 1;

    if (dpdf_source_from_file("report.pdf", 0, NULL, 0, &source, &err) != DPDF_OK ||
        dpdf_parser_create(4, 32, 0, &parser, &err) != DPDF_OK ||
        dpdf_parser_load(parser, source, &doc, &err) != DPDF_OK ||
        dpdf_request_create(doc, &request, &err) != DPDF_OK) {
        goto done;
    }
    const dpdf_request_t* requests[] = {request};
    if (dpdf_run_create(parser, requests, 1, &run, &err) != DPDF_OK) {
        goto done;
    }
    for (;;) {
        int32_t state = 0, page_number = 0;
        dpdf_page_t* page = NULL;
        if (dpdf_run_next(run, &state, &doc, &page_number, &page, &err) != DPDF_OK) {
            goto done; /* DPDF_RUN_FATAL: the run failed outside a page and is over */
        }
        if (state == DPDF_RUN_DONE || state == DPDF_RUN_CANCELLED) {
            break;
        }
        if (state == DPDF_RUN_PAGE_ERROR) { /* status OK, err set; the run goes on */
            fprintf(stderr, "page %d failed: %s\n", (int)page_number, dpdf_error_message(err));
            dpdf_error_release(err);
            err = NULL;
            continue;
        }
        dpdf_table_t* words = NULL;
        int64_t count = 0;
        dpdf_span_t text;
        if (dpdf_page_table(page, DPDF_TABLE_WORD_CELLS, &words, &err) == DPDF_OK &&
            dpdf_table_row_count(words, &count) == DPDF_OK &&
            dpdf_page_text(page, DPDF_TEXT_PLAIN, &text, &err) == DPDF_OK) {
            const char* end = memchr(text.data, '\n', (size_t)text.length);
            int first = end ? (int)(end - (const char*)text.data) : (int)text.length;
            printf("page %d: %lld words, %.*s\n", (int)page_number, (long long)count, first,
                   (const char*)text.data);
        }
        dpdf_table_release(words);
        dpdf_page_release(page); /* the text span belonged to the page: done with it too */
        if (err != NULL) {
            goto done;
        }
    }
    status = 0;

done:
    if (err != NULL) {
        status = report(err);
    }
    dpdf_run_release(run);
    dpdf_request_release(request);
    dpdf_parser_release(parser);
    dpdf_source_release(source);
    return status;
}
```

<!-- any-order -->
```text
page 3: 582 words, 6. Conclusions
page 1: 775 words, Whitesides' Group: Writing a Paper**
page 2: 813 words, Next, take each of these sections, and organize it on yet
```

Pages arrive in the order they finish. `dpdf_run_next` blocks until the next page is ready and gives its state:
`DPDF_RUN_PAGE` (a page), `DPDF_RUN_PAGE_ERROR` (a failed page), `DPDF_RUN_DONE`, `DPDF_RUN_CANCELLED` or
`DPDF_RUN_FATAL`. The source and the request may be released as soon as the load and the run are created; the
run keeps what it needs.

### Requests

`dpdf_request_create(doc, ...)` selects every page. `dpdf_request_set_pages` and `dpdf_request_set_range` select
some, and one `dpdf_request_set_<option>` call per [request option](../concepts/documents-and-pages.md#requests)
sets what to compute: `dpdf_request_set_renderable(request, true, &err)` for a page you want to render,
`dpdf_request_set_create_word_cells(request, false, &err)` to skip the words, and so on. A run copies its
requests, so a request may be released or reused after `dpdf_run_create`.

### Columns

`dpdf_table_column(table, field, &column, &err)` fills a `dpdf_column_t`: `data`, `length` (rows), `stride`
(bytes from one row to the next) and `dtype`. The cell columns are views over the stored cells, so they are
strided: row `i` is at `(const char*)column.data + i * column.stride`. The
[quick start](../getting_started/quickstart.md#read-the-words-of-a-page) reads the words of a page this way;
[spec §8](../api/spec.md#8-tables-and-columns) lists every field with its type.

## Render a page

On a page from a renderable request, `dpdf_page_render(page, scale, &image, &err)` renders the whole page;
`dpdf_image_info` gives its size and `dpdf_image_pixels` its RGBA rows. `dpdf_page_crop` renders a region, and
`dpdf_page_render_with_config` takes a `dpdf_render_config_t` with more options. The
[quick start](../getting_started/quickstart.md#render-a-page) has a complete program that writes the pixels to a
file, and [rendering](../concepts/rendering.md) explains the options.

## Edit a document

An editor opens a source, changes it and writes the result. This program turns page 1 and writes a copy:

```c
#include <docling_pdf.h>
#include <stdio.h>

int main(void)
{
    dpdf_error_t* err = NULL;
    dpdf_source_t* source = NULL;
    dpdf_editor_t* editor = NULL;
    int32_t pages = 0;
    int status = 1;

    if (dpdf_source_from_file("report.pdf", 0, NULL, 0, &source, &err) == DPDF_OK &&
        dpdf_editor_open(source, DPDF_EDITOR_PRESERVE_PAGE_LABELS, &editor, &err) == DPDF_OK &&
        dpdf_editor_page_count(editor, &pages, &err) == DPDF_OK &&
        dpdf_editor_rotate_page(editor, 1, 90, &err) == DPDF_OK &&
        dpdf_editor_write_to_path(editor, "rotated-report.pdf", &err) == DPDF_OK) {
        printf("%d pages, page 1 turned\n", (int)pages);
        status = 0;
    }
    if (err != NULL) {
        fprintf(stderr, "error %d: %s\n", (int)dpdf_error_category(err), dpdf_error_message(err));
        dpdf_error_release(err);
    }
    dpdf_editor_release(editor);
    dpdf_source_release(source);
    return status;
}
```

```text
3 pages, page 1 turned
```

`dpdf_editor_write_to_path` writes the whole file to a temporary file beside the target and then renames it, so
a failed write leaves the target as it was. `dpdf_editor_page(editor, n, NULL, &page, &err)` decodes one page of
the current document, the same `dpdf_page_t` a run gives. The editor's calls are in
[spec §11](../api/spec.md#11-pdfeditor); the [Python editing guide](../editing.md) describes what they do.

## Errors

The error codes are grouped by what failed: a load (`DPDF_ERR_PASSWORD`, `DPDF_ERR_DAMAGED`, ...), an edit
(`DPDF_ERR_INVALID_EDIT`, ...) or a call (`DPDF_ERR_INVALID_ARGUMENT`, `DPDF_ERR_MISSING_CONTENT`). An error that
names a page has its number:

```c
#include <docling_pdf.h>
#include <stdio.h>

int main(void)
{
    dpdf_error_t* err = NULL;
    dpdf_source_t* source = NULL;
    dpdf_set_log_level(DPDF_LOG_FATAL, NULL); /* keep the library's own log lines off stderr */
    if (dpdf_source_from_file("missing.pdf", 0, NULL, 0, &source, &err) != DPDF_OK) {
        bool has_page = false;
        int32_t page = 0;
        dpdf_error_page_number(err, &has_page, &page);
        printf("%d %s (names a page: %d)\n", (int)dpdf_error_category(err), dpdf_error_message(err), (int)has_page);
        dpdf_error_release(err);
    }
    dpdf_source_release(source);
    return 0;
}
```

```text
4 could not open file: missing.pdf (names a page: 0)
```

The messages may change in any release; tell errors apart by their code.

## Threads and cancelling

A parser and its runs are used by one thread at a time. `dpdf_run_cancel` and `dpdf_run_cancel_document` are the
exception: any thread may call them, also while another thread waits in `dpdf_run_next`, which then returns
`DPDF_RUN_CANCELLED`. Pages, tables and images may be read by any number of threads at once.
[Threads, errors and memory](../concepts/threads-errors-memory.md) has the rules.

## Logging

The library logs to stderr at level `DPDF_LOG_ERROR`. `dpdf_set_log_level(level, &err)` changes the level and
`dpdf_set_log_callback(fn, user_data, &err)` sends the records to `fn(user_data, level, message)` instead. Set
both once, at start-up. The callback runs on the thread that logs, often a worker; it must not call the library
and must not wait for a lock that a thread calling the library may hold.
