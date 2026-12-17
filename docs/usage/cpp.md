# C++

The C++ interface is `docling_pdf.hpp`, a header-only layer over the [C interface](c.md) in namespace
`docling_pdf`. It needs C++20. It turns handles into classes that release themselves, columns into ranges and
error codes into exceptions; no exception crosses the library boundary.

## Build and link

<!-- not-final: packaging | C++ users build the library from a checkout; recheck when release archives, system packages or a CMake package file exist (packaging step) -->

Build and install the library from a checkout as for [C](c.md#build-and-link):

```sh
cmake -B build -DDOCLING_PDF_BUILD_PYTHON=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cmake --install build --config Release --prefix "$PREFIX"
```

`$PREFIX/include` then holds both headers, and `$PREFIX/lib` the library.
Compile with any C++20 compiler and link the library:

```sh
c++ -std=c++20 -o example example.cpp -I"$PREFIX/include" -L"$PREFIX/lib" -ldocling_pdf -Wl,-rpath,"$PREFIX/lib"
./example
```

In a CMake project, `find_package(DoclingPdf CONFIG REQUIRED)` with `CMAKE_PREFIX_PATH=$PREFIX` and
`target_link_libraries(example PRIVATE DoclingPdf::sdk)` carry the include path, the library and the C++20
requirement. Inside the docling-pdf CMake project itself, the target `docling_pdf_sdk` does the same.

The examples on this page were compiled with exactly this line (Apple clang, macOS) and run in a folder that
holds `report.pdf`, a three-page paper. The first call that creates a source or a parser checks that the header
and the library have the same interface version, and throws `InternalError` if not.

## Parse a document

```cpp
#include <docling_pdf.hpp>
#include <iostream>

namespace dp = docling_pdf;

int main()
{
    try {
        dp::Parser parser({.threads = 4});
        const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
        std::cout << parser.page_count(doc) << " pages\n";
        for (const dp::PageResult& result : parser.run({dp::PageRequest::all(doc)})) {
            if (!result) {
                std::cout << "page " << result.page_number() << " failed: " << result.error()->what() << '\n';
                continue;
            }
            const dp::Page page = result.page();
            const dp::CellTable words = page.cells(dp::CellKind::word_cells);
            const std::string text = page.text();
            std::cout << "page " << page.number() << ": " << words.size() << " words, "
                      << text.substr(0, text.find('\n')) << '\n';
        }
    } catch (const dp::Error& e) {
        std::cerr << "error " << static_cast<int>(e.category()) << ": " << e.what() << '\n';
        return 1;
    }
}
```

<!-- any-order -->
```text
3 pages
page 3: 582 words, 6. Conclusions
page 2: 813 words, Next, take each of these sections, and organize it on yet
page 1: 775 words, Whitesides' Group: Writing a Paper**
```

- `Source::from_file(path)` reads a file; `Source::from_bytes(bytes)` copies a buffer. Both take an optional
  `Password::text("...")` or `Password::bytes(...)`.
- `Parser(ParserOptions)` starts the workers: `threads`, `max_pending_results` and
  `release_native_memory_every_n_pages` ([threads](../concepts/threads-errors-memory.md#threads)).
- `PageRequest::all(doc)`, `pages(doc, {1, 3})` and `range(doc, 2, 5)` select pages (from 1). The last argument is
  a `DecodeOptions` with the [request options](../concepts/documents-and-pages.md#requests), for example
  `{.renderable = true}` or `{.create_word_cells = false}`.
- `parser.run({...})` returns a `Run`. A range-for yields each `PageResult` as the pages finish; `next()` returns
  `std::nullopt` at the end. A result is true for a page; `page()` throws the page's error otherwise, and
  `error()` returns it.

### Tables and columns

`page.cells(kind)`, `shapes()`, `images()`, `widgets()`, `hyperlinks()`, `annotations()` and `timings()` return
tables. Each field is a column: `Column<double>` for numbers, `TextColumn` for text, whose rows are
`std::string_view`:

```cpp
#include <docling_pdf.hpp>
#include <algorithm>
#include <iostream>

namespace dp = docling_pdf;

int main()
{
    dp::Parser parser;
    const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
    for (const dp::PageResult& result : parser.run({dp::PageRequest::pages(doc, {1})})) {
        const dp::CellTable lines = result.page().cells(dp::CellKind::line_cells);
        const dp::TextColumn text = lines.text();
        const dp::Column<double> y0 = lines.y0();
        for (std::size_t i = 0; i < 3; ++i) {
            std::cout << y0[i] << "  " << text[i] << '\n';
        }
        double lowest = y0[0];
        for (double y : y0) { // a column is a range
            lowest = std::min(lowest, y);
        }
        std::cout << lines.size() << " lines, the lowest at " << lowest << '\n';
    }
}
```

```text
692.259  Whitesides' Group: Writing a Paper**
653.918  By George M. Whitesides*
614.673  1. What is a Scientific Paper?
93 lines, the lowest at 27.8594
```

A column keeps its table alive, so it stays valid after the page and the table are gone. A `string_view` row
borrows from its column: keep the column while you use it. The cell columns are strided views; `as_span()` works
only on contiguous ones (the shape bounds, image pixels). [Spec §8](../api/spec.md#8-tables-and-columns) lists the
fields.

## Render a page

On a page of a renderable request, `page.render(scale)` returns an `Image`: `width()`, `height()` and `pixels()`,
the RGBA rows as a `Column<std::uint8_t>`. `page.crop(Rect{x0, y0, x1, y1}, scale)` renders a region, and
`page.render(RenderConfig{...})` takes more options:

```cpp
#include <docling_pdf.hpp>
#include <iostream>

namespace dp = docling_pdf;

int main()
{
    dp::Parser parser;
    const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
    const dp::DecodeOptions options{.renderable = true, .eager = dp::RenderConfig{.scale = 1.0}};
    for (const dp::PageResult& result : parser.run({dp::PageRequest::pages(doc, {1}, options)})) {
        const dp::Page page = result.page();
        const dp::Image full = page.render(1.0); // the eager image, rendered on the worker
        const dp::Image title = page.crop(dp::Rect{49, 690, 471, 717}, 2.0);
        const dp::Image canvas = page.render(dp::RenderConfig{.canvas_width = 300});
        std::cout << full.width() << 'x' << full.height() << ' ' << title.width() << 'x' << title.height() << ' '
                  << canvas.width() << 'x' << canvas.height() << '\n';
    }
}
```

```text
595x794 844x54 300x401
```

The [quick start](../getting_started/quickstart.md#render-a-page) writes the pixels to a file.
[Rendering](../concepts/rendering.md) explains eager and later renders and crops.

## Edit a document

`PdfEditor` opens a source, changes it and writes the result:

```cpp
#include <docling_pdf.hpp>
#include <iostream>

namespace dp = docling_pdf;

int main()
{
    dp::PdfEditor editor(dp::Source::from_file("report.pdf"));
    std::cout << editor.page_count() << " pages\n";
    const dp::Page first = editor.page(1);
    const std::string text = first.text();
    std::cout << text.substr(0, text.find('\n')) << '\n';
    editor.rotate_page(1, 90);
    editor.write_to_path("rotated-report.pdf");
}
```

```text
3 pages
Whitesides' Group: Writing a Paper**
```

`editor.page(n)` decodes page `n` of the current document now; the page is independent of the editor. The edits
are in [spec §11](../api/spec.md#11-pdfeditor), with the C++ names; the [Python editing guide](../editing.md)
describes what they do.

## Errors

Every failure throws an exception derived from `docling_pdf::Error` (a `std::exception`): `category()`, `what()`
and `page_number()`. Each category has its own type, so you can catch the ones you handle:

```cpp
#include <docling_pdf.hpp>
#include <iostream>

namespace dp = docling_pdf;

int main()
{
    dp::set_log_level(dp::LogLevel::fatal); // keep the library's own log lines off stderr
    for (const char* name : {"missing.pdf", "locked.pdf"}) {
        try {
            dp::Parser parser;
            parser.load(dp::Source::from_file(name));
        } catch (const dp::PasswordError& e) {
            std::cout << name << ": password needed (one given: " << std::boolalpha << e.password_supplied() << ")\n";
        } catch (const dp::IoError& e) {
            std::cout << name << ": " << e.what() << '\n';
        }
    }
    dp::Parser parser;
    const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
    for (const dp::PageResult& result : parser.run({dp::PageRequest::pages(doc, {1})})) {
        try {
            result.page().render(1.0);
        } catch (const dp::MissingContentError& e) {
            std::cout << e.what() << '\n';
        }
    }
}
```

```text
missing.pdf: could not open file: missing.pdf
locked.pdf: password needed (one given: false)
the page was parsed without renderable = true
```

The types are `PasswordError`, `DamagedError`, `UnsupportedError`, `IoError`, `UnknownError`, `OverLimitError`,
`InvalidEditError`, `StaleHandleError`, `WriteError`, `InvalidArgumentError`, `MissingContentError`,
`ClosedError`, `FatalError` and `InternalError` ([status codes](../concepts/threads-errors-memory.md#status-codes)).
The messages may change in any release.

## Threads and cancelling

A `Parser` and its `Run` are move-only and used by one thread at a time. `run.cancel()` and
`run.cancel_document(doc)` are the exception: another thread may call them while one thread iterates, and the
iteration then ends:

```cpp
#include <docling_pdf.hpp>
#include <iostream>
#include <thread>

namespace dp = docling_pdf;

int main()
{
    dp::Parser parser({.threads = 1, .max_pending_results = 1});
    const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
    dp::Run run = parser.run({dp::PageRequest::all(doc)});
    std::thread canceller([&run] { run.cancel(); });
    int read = 0;
    for (const dp::PageResult& result : run) {
        (void)result;
        ++read;
    }
    canceller.join();
    std::cout << std::boolalpha << (read < run.total()) << '\n';
}
```

```text
true
```

`Page`, the tables, columns and images are copyable handles (a copy shares the same object) and may be used by
any number of threads at once. [Threads, errors and memory](../concepts/threads-errors-memory.md) has the rules.

## Logging

`set_log_level(LogLevel::warning)` changes the level (the default is `error`), and
`set_log_callback([](dp::LogLevel level, std::string_view message) { ... })` sends the records to a function
instead of stderr; an empty function restores stderr. Set both once, at start-up. The callback runs on the thread
that logs, often a worker, and must not call the library.
