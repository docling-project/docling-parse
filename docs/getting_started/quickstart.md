# Quick start

The same three tasks in each language: read the text of every page, read the words of a page with their boxes,
and render a page. The examples open `report.pdf`, a three-page paper; any PDF with text works.

[Installation](installation.md) shows how to get docling-pdf for each language. The
[usage guides](../usage/index.md) go further.

## Read the text of every page

Pages arrive in the order they finish, so the order can differ from the page order and from run to run. Each
result names its page.

=== "Python"

    ```python
    import docling_pdf as dp

    with dp.Parser() as parser:
        doc = parser.load(dp.Source.from_file("report.pdf"))
        for result in parser.run([dp.PageRequest.all(doc)]):
            page = result.page
            print(f"--- page {page.number}")
            print(page.text())
    ```

=== "C"

    ```c
    #include <docling_pdf.h>
    #include <stdio.h>
    #include <stdlib.h>

    /* err is a pointer to the error, so it is read only after the call has set it. */
    static void check(dpdf_status status, dpdf_error_t** err)
    {
        if (status != DPDF_OK) {
            fprintf(stderr, "error %d: %s\n", (int)status, dpdf_error_message(*err));
            exit(1);
        }
    }

    int main(void)
    {
        dpdf_error_t* err = NULL;
        dpdf_source_t* source = NULL;
        dpdf_parser_t* parser = NULL;
        dpdf_request_t* request = NULL;
        dpdf_run_t* run = NULL;
        uint64_t doc = 0;
        int failed = 0;

        check(dpdf_source_from_file("report.pdf", 0, NULL, 0, &source, &err), &err);
        check(dpdf_parser_create(4, 32, 0, &parser, &err), &err);
        check(dpdf_parser_load(parser, source, &doc, &err), &err);
        check(dpdf_request_create(doc, &request, &err), &err);
        const dpdf_request_t* requests[] = {request};
        check(dpdf_run_create(parser, requests, 1, &run, &err), &err);

        for (;;) {
            int32_t state = 0, page_number = 0;
            dpdf_page_t* page = NULL;
            check(dpdf_run_next(run, &state, &doc, &page_number, &page, &err), &err);
            if (state == DPDF_RUN_PAGE_ERROR) { /* the call succeeded, err says why the page failed */
                fprintf(stderr, "page %d failed: %s\n", (int)page_number, dpdf_error_message(err));
                dpdf_error_release(err);
                err = NULL;
                failed = 1;
                continue; /* the run goes on with the other pages */
            }
            if (state != DPDF_RUN_PAGE) {
                break; /* DPDF_RUN_DONE or DPDF_RUN_CANCELLED */
            }
            dpdf_span_t text;
            check(dpdf_page_text(page, DPDF_TEXT_PLAIN, &text, &err), &err);
            printf("--- page %d\n%.*s\n", (int)page_number, (int)text.length, (const char*)text.data);
            dpdf_page_release(page);
        }

        dpdf_run_release(run);
        dpdf_request_release(request);
        dpdf_parser_release(parser);
        dpdf_source_release(source);
        return failed;
    }
    ```

=== "C++"

    ```cpp
    #include <docling_pdf.hpp>
    #include <iostream>

    namespace dp = docling_pdf;

    int main()
    {
        dp::Parser parser;
        const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
        for (const dp::PageResult& result : parser.run({dp::PageRequest::all(doc)})) {
            const dp::Page page = result.page();
            std::cout << "--- page " << page.number() << '\n' << page.text() << '\n';
        }
    }
    ```

=== "Rust"

    ```rust
    use docling_pdf::{PageRequest, Parser, ParserOptions, Source, TextMode};

    fn main() -> docling_pdf::Result<()> {
        let parser = Parser::new(ParserOptions::default())?;
        let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
        for result in parser.run(&[PageRequest::all(doc)])? {
            let page = result?.into_page()?;
            println!("--- page {}\n{}", page.number(), page.text(TextMode::Plain)?);
        }
        Ok(())
    }
    ```

=== "Command line"

    <!-- not-final: cli | the command line is experimental; recheck the commands and output when it is declared stable (1.0) -->

    The experimental `docling-pdf` command is not included yet. It is added later, together with the release packages.

    ```console
    $ docling-pdf text report.pdf | head -4
    Whitesides' Group: Writing a Paper**
    By George M. Whitesides*
    1. What is a Scientific Paper?
    A paper is an organized description of hypotheses, data and
    ```

    The command line writes the pages in page order.

Every program prints the same text (the first lines of each page shown):

<!-- any-order -->
```text
--- page 3
6. Conclusions
In the outline, summarize the conclusions of the paper as a
...
--- page 1
Whitesides' Group: Writing a Paper**
By George M. Whitesides*
1. What is a Scientific Paper?
...
--- page 2
Next, take each of these sections, and organize it on yet
...
```

## Read the words of a page

A page holds its content as tables. The word table has one row per word: its text, its box and more
([the cell kinds](../concepts/documents-and-pages.md#cells)). Coordinates are in PDF points, with the origin at the
bottom-left corner of the page.

=== "Python"

    ```python
    import docling_pdf as dp

    with dp.Parser() as parser:
        doc = parser.load(dp.Source.from_file("report.pdf"))
        for result in parser.run([dp.PageRequest.pages(doc, [1])]):
            for word in result.page.cells(dp.CellKind.word_cells):
                print(f"{word.text:12} {word.x0:7.2f} {word.y0:7.2f} {word.x1:7.2f} {word.y1:7.2f}")
    ```

=== "C"

    ```c
    #include <docling_pdf.h>
    #include <stdio.h>
    #include <stdlib.h>

    /* err is a pointer to the error, so it is read only after the call has set it. */
    static void check(dpdf_status status, dpdf_error_t** err)
    {
        if (status != DPDF_OK) {
            fprintf(stderr, "error %d: %s\n", (int)status, dpdf_error_message(*err));
            exit(1);
        }
    }

    /* Row i of a column is at data + i * stride. */
    static const void* row(const dpdf_column_t* column, int64_t i)
    {
        return (const char*)column->data + i * column->stride;
    }

    int main(void)
    {
        dpdf_error_t* err = NULL;
        dpdf_source_t* source = NULL;
        dpdf_parser_t* parser = NULL;
        dpdf_request_t* request = NULL;
        dpdf_run_t* run = NULL;
        uint64_t doc = 0;
        const int32_t first_page[] = {1};

        check(dpdf_source_from_file("report.pdf", 0, NULL, 0, &source, &err), &err);
        check(dpdf_parser_create(4, 32, 0, &parser, &err), &err);
        check(dpdf_parser_load(parser, source, &doc, &err), &err);
        check(dpdf_request_create(doc, &request, &err), &err);
        check(dpdf_request_set_pages(request, first_page, 1, &err), &err);
        const dpdf_request_t* requests[] = {request};
        check(dpdf_run_create(parser, requests, 1, &run, &err), &err);

        int32_t state = 0, page_number = 0;
        dpdf_page_t* page = NULL;
        check(dpdf_run_next(run, &state, &doc, &page_number, &page, &err), &err);
        if (state == DPDF_RUN_PAGE_ERROR) { /* the call succeeded, err says why the page failed */
            fprintf(stderr, "page %d failed: %s\n", (int)page_number, dpdf_error_message(err));
            exit(1);
        }
        if (state == DPDF_RUN_PAGE) {
            dpdf_table_t* words = NULL;
            dpdf_column_t text, x0, y0, x1, y1;
            check(dpdf_page_table(page, DPDF_TABLE_WORD_CELLS, &words, &err), &err);
            check(dpdf_table_column(words, "text", &text, &err), &err);
            check(dpdf_table_column(words, "x0", &x0, &err), &err);
            check(dpdf_table_column(words, "y0", &y0, &err), &err);
            check(dpdf_table_column(words, "x1", &x1, &err), &err);
            check(dpdf_table_column(words, "y1", &y1, &err), &err);
            for (int64_t i = 0; i < text.length; ++i) {
                const dpdf_span_t* word = row(&text, i);
                printf("%-12.*s %7.2f %7.2f %7.2f %7.2f\n", (int)word->length, (const char*)word->data,
                       *(const double*)row(&x0, i), *(const double*)row(&y0, i),
                       *(const double*)row(&x1, i), *(const double*)row(&y1, i));
            }
            dpdf_table_release(words);
            dpdf_page_release(page);
        }

        dpdf_run_release(run);
        dpdf_request_release(request);
        dpdf_parser_release(parser);
        dpdf_source_release(source);
        return 0;
    }
    ```

=== "C++"

    ```cpp
    #include <docling_pdf.hpp>
    #include <cstdio>

    namespace dp = docling_pdf;

    int main()
    {
        dp::Parser parser;
        const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
        for (const dp::PageResult& result : parser.run({dp::PageRequest::pages(doc, {1})})) {
            const dp::CellTable words = result.page().cells(dp::CellKind::word_cells);
            const dp::TextColumn text = words.text();
            const dp::Column<double> x0 = words.x0(), y0 = words.y0(), x1 = words.x1(), y1 = words.y1();
            for (std::size_t i = 0; i < words.size(); ++i) {
                std::printf("%-12.*s %7.2f %7.2f %7.2f %7.2f\n", static_cast<int>(text[i].size()), text[i].data(),
                            x0[i], y0[i], x1[i], y1[i]);
            }
        }
    }
    ```

=== "Rust"

    ```rust
    use docling_pdf::{CellKind, PageRequest, Parser, ParserOptions, Source};

    fn main() -> docling_pdf::Result<()> {
        let parser = Parser::new(ParserOptions::default())?;
        let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
        for result in parser.run(&[PageRequest::pages(doc, &[1])])? {
            let words = result?.into_page()?.cells(CellKind::WordCells)?;
            let (text, x0, y0, x1, y1) = (words.text()?, words.x0()?, words.y0()?, words.x1()?, words.y1()?);
            for i in 0..words.len() {
                let (a, b, c, d) = (x0.get(i).unwrap(), y0.get(i).unwrap(), x1.get(i).unwrap(), y1.get(i).unwrap());
                println!("{:12} {a:7.2} {b:7.2} {c:7.2} {d:7.2}", text.get(i)?);
            }
        }
        Ok(())
    }
    ```

=== "Command line"

    <!-- not-final: cli | the command line is experimental; recheck the commands and output when it is declared stable (1.0) -->

    The experimental `docling-pdf` command is not included yet. It is added later, together with the release packages.

    ```console
    $ docling-pdf table report.pdf --pages 1 --kind word_cells --fields text,x0,y0,x1,y1 | head -4
    page_number	text	x0	y0	x1	y1
    1	Whitesides'	49.6063	697.8629877999999	175.40953660000008	715.9202727999999
    1	Group:	183.7183783600001	692.5080687999999	261.53905006000014	715.9202727999999
    1	Writing	269.8478918200001	692.2590028	352.85162698	715.9202727999999
    ```

The programs print one line per word:

```text
Whitesides'    49.61  697.86  175.41  715.92
Group:        183.72  692.51  261.54  715.92
Writing       269.85  692.26  352.85  715.92
a             361.25  697.99  373.71  710.22
Paper**       382.00  692.51  470.47  715.47
...
```

## Render a page

A page is rendered only when its request asks for it (`renderable`): parsing alone is faster. The scale is in
multiples of 72 pixels per inch, so scale 2 renders an A4 page at 144 pixels per inch. The image is RGBA, 8 bits
per channel, rows from top to bottom.

=== "Python"

    ```python
    import docling_pdf as dp

    with dp.Parser() as parser:
        doc = parser.load(dp.Source.from_file("report.pdf"))
        for result in parser.run([dp.PageRequest.pages(doc, [1], renderable=True)]):
            image = result.page.render(2.0)
            image.to_pil().save("page-1.png")
            print(image.width, image.height)
    ```

=== "C"

    ```c
    #include <docling_pdf.h>
    #include <stdio.h>
    #include <stdlib.h>

    /* err is a pointer to the error, so it is read only after the call has set it. */
    static void check(dpdf_status status, dpdf_error_t** err)
    {
        if (status != DPDF_OK) {
            fprintf(stderr, "error %d: %s\n", (int)status, dpdf_error_message(*err));
            exit(1);
        }
    }

    int main(void)
    {
        dpdf_error_t* err = NULL;
        dpdf_source_t* source = NULL;
        dpdf_parser_t* parser = NULL;
        dpdf_request_t* request = NULL;
        dpdf_run_t* run = NULL;
        uint64_t doc = 0;
        const int32_t first_page[] = {1};

        check(dpdf_source_from_file("report.pdf", 0, NULL, 0, &source, &err), &err);
        check(dpdf_parser_create(4, 32, 0, &parser, &err), &err);
        check(dpdf_parser_load(parser, source, &doc, &err), &err);
        check(dpdf_request_create(doc, &request, &err), &err);
        check(dpdf_request_set_pages(request, first_page, 1, &err), &err);
        check(dpdf_request_set_renderable(request, true, &err), &err);
        const dpdf_request_t* requests[] = {request};
        check(dpdf_run_create(parser, requests, 1, &run, &err), &err);

        int32_t state = 0, page_number = 0;
        dpdf_page_t* page = NULL;
        check(dpdf_run_next(run, &state, &doc, &page_number, &page, &err), &err);
        if (state == DPDF_RUN_PAGE_ERROR) { /* the call succeeded, err says why the page failed */
            fprintf(stderr, "page %d failed: %s\n", (int)page_number, dpdf_error_message(err));
            exit(1);
        }
        if (state == DPDF_RUN_PAGE) {
            dpdf_image_t* image = NULL;
            int32_t width = 0, height = 0, format = 0;
            int64_t stride = 0;
            const uint8_t* pixels = NULL;
            size_t size = 0;
            check(dpdf_page_render(page, 2.0, &image, &err), &err);
            dpdf_image_info(image, &width, &height, &stride, &format);
            dpdf_image_pixels(image, &pixels, &size);
            /* A PAM file: a short header, then the RGBA rows. */
            FILE* out = fopen("page-1.pam", "wb");
            fprintf(out, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", (int)width,
                    (int)height);
            fwrite(pixels, 1, size, out);
            fclose(out);
            printf("%d %d\n", (int)width, (int)height);
            dpdf_image_release(image);
            dpdf_page_release(page);
        }

        dpdf_run_release(run);
        dpdf_request_release(request);
        dpdf_parser_release(parser);
        dpdf_source_release(source);
        return 0;
    }
    ```

=== "C++"

    ```cpp
    #include <docling_pdf.hpp>
    #include <fstream>
    #include <iostream>

    namespace dp = docling_pdf;

    int main()
    {
        dp::Parser parser;
        const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
        for (const dp::PageResult& result : parser.run({dp::PageRequest::pages(doc, {1}, {.renderable = true})})) {
            const dp::Image image = result.page().render(2.0);
            const dp::Column<std::uint8_t> pixels = image.pixels();
            // A PAM file: a short header, then the RGBA rows.
            std::ofstream out("page-1.pam", std::ios::binary);
            out << "P7\nWIDTH " << image.width() << "\nHEIGHT " << image.height()
                << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
            out.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
            std::cout << image.width() << ' ' << image.height() << '\n';
        }
    }
    ```

=== "Rust"

    ```rust
    use docling_pdf::{PageRequest, Parser, ParserOptions, Source};
    use std::io::Write;

    fn main() -> Result<(), Box<dyn std::error::Error>> {
        let parser = Parser::new(ParserOptions::default())?;
        let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
        for result in parser.run(&[PageRequest::pages(doc, &[1]).renderable(true)])? {
            let image = result?.into_page()?.render(2.0)?;
            // A PAM file: a short header, then the RGBA rows.
            let mut out = std::fs::File::create("page-1.pam")?;
            write!(out, "P7\nWIDTH {}\nHEIGHT {}\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n",
                   image.width(), image.height())?;
            out.write_all(image.pixels())?;
            println!("{} {}", image.width(), image.height());
        }
        Ok(())
    }
    ```

=== "Command line"

    <!-- not-final: cli | the command line is experimental; recheck the commands and output when it is declared stable (1.0) -->

    The experimental `docling-pdf` command is not included yet. It is added later, together with the release packages.

    ```console
    $ docling-pdf render report.pdf --pages 1 --scale 2 -o pages/
    $ ls pages
    report-1.png
    ```

The programs print the image size in pixels:

```text
1190 1588
```

Python saves a PNG file through Pillow (`pip install "docling-pdf[pil]"`). C, C++ and Rust have no image encoder of their own here, so the examples
write the pixels as a PAM file: a short header and the raw RGBA rows. ImageMagick, for example, converts it
(`magick page-1.pam page-1.png`).

## Next steps

- [Concepts](../concepts/index.md): documents, pages, requests and results; coordinates; text; rendering; threads,
  errors and memory.
- The usage guides: [Python](../usage/python.md), [C](../usage/c.md), [C++](../usage/cpp.md),
  [Rust](../usage/rust.md) and the [command line](../usage/cli.md).
- [Editing PDFs](../editing.md) (Python).
- The [API specification](../api/spec.md), the full reference for every language.
