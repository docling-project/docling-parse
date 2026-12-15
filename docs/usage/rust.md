# Rust

The Rust binding is two crates in the `rust/` folder of a checkout: `docling-pdf-sys`, the raw bindings to the
[C interface](c.md), and `docling-pdf`, the safe API on top. It has no other dependencies and needs Rust 1.75 or
newer.

## Build and link

<!-- not-final: packaging | the crates are not on crates.io yet and link a library built from a checkout; recheck the dependency line, DOCLING_PDF_LIB_DIR and the run-time path when the crates are published (packaging step) -->

The crates are not published yet. Build and install the library from a checkout as for [C](c.md#build-and-link):

```sh
cmake -B build -DDOCLING_PDF_BUILD_PYTHON=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cmake --install build --config Release --prefix "$PREFIX"
```

In your crate, depend on the safe crate by path:

```toml
[dependencies]
docling-pdf = { path = "<repo>/rust/docling-pdf" }
```

The build reads the library from the folder named by `DOCLING_PDF_LIB_DIR`, which must be set (the build stops
with a message naming it otherwise):

```sh
export DOCLING_PDF_LIB_DIR="$PREFIX/lib"
cargo run
```

<!-- not-final: packaging | workaround: a build.rs that adds the rpath, because the binding records the library's folder only for its own tests (rust/docling-pdf/build.rs); remove it when the crates find the library themselves (packaging step) -->
!!! warning "Workaround"
    The binding does not yet record where the library is for your program, so on macOS and Linux a `build.rs` in
    your crate adds that folder as the program's run-time search path:

    <!-- no-run: this is the build.rs of the example crate -->
    ```rust
    // build.rs: lets the program find libdocling_pdf at run time (macOS and Linux).
    fn main() {
        println!("cargo:rerun-if-env-changed=DOCLING_PDF_LIB_DIR");
        if let Ok(dir) = std::env::var("DOCLING_PDF_LIB_DIR") {
            println!("cargo:rustc-link-arg=-Wl,-rpath,{dir}");
        }
    }
    ```

    Without it, the program stops at start with a message that `libdocling_pdf` was not found.

The library finds its `pdf_resources` folder from its own folder (in `share/docling-pdf` of the same prefix), so
keep the installed tree together.

The examples on this page are `src/main.rs` of such a crate, built with `cargo run` on macOS and run in a folder
that holds `report.pdf`, a three-page paper.

## Parse a document

```rust
use docling_pdf::{CellKind, PageRequest, Parser, ParserOptions, Source, TextMode};

fn main() -> docling_pdf::Result<()> {
    let parser = Parser::new(ParserOptions::default())?;
    let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
    println!("{} pages", parser.page_count(doc)?);
    for result in parser.run(&[PageRequest::all(doc)])? {
        let result = result?; // an Err here: the run failed outside a page and is over
        match result.page() {
            Ok(page) => {
                let words = page.cells(CellKind::WordCells)?.len();
                let text = page.text(TextMode::Plain)?;
                println!("page {}: {words} words, {}", page.number(), text.lines().next().unwrap_or(""));
            }
            Err(e) => println!("page {} failed: {e}", result.page_number()),
        }
    }
    Ok(())
}
```

<!-- any-order -->
```text
3 pages
page 3: 582 words, 6. Conclusions
page 1: 775 words, Whitesides' Group: Writing a Paper**
page 2: 813 words, Next, take each of these sections, and organize it on yet
```

- `Source::from_file(path, None)` reads a file; `Source::from_bytes(&data, None)` copies a buffer. The second
  argument is an optional `Password::Text("...")` or `Password::Bytes(...)`.
- `Parser::new(ParserOptions { threads, max_pending_results, release_native_memory_every_n_pages })` starts the
  workers; `ParserOptions::default()` is 4, 32 and 0 ([threads](../concepts/threads-errors-memory.md#threads)).
- `PageRequest::all(doc)`, `pages(doc, &[1, 3])` and `range(doc, 2, 5)` select pages (from 1).
  `.renderable(true)`, `.eager(config)` and `.options(DecodeOptions { .. })` set the
  [request options](../concepts/documents-and-pages.md#requests).
- `parser.run(&requests)?` returns a `Run`, an iterator of `Result<PageResult>` in the order the pages finish.
  `result.page()` is `Ok(&Page)` or the page's `Err(&Error)`; `result.into_page()?` takes the page or returns the
  error.

### Tables and columns

`page.cells(kind)`, `shapes()`, `images()`, `widgets()`, `hyperlinks()`, `annotations()` and `timings()` return
tables. Each field is a column: `Column<f64>` for numbers (`get(i)`, `iter()`, `len()`), `TextColumn` for text,
whose rows are `Result<&str>`:

```rust
use docling_pdf::{CellKind, PageRequest, Parser, ParserOptions, Source};

fn main() -> docling_pdf::Result<()> {
    let parser = Parser::new(ParserOptions::default())?;
    let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
    for result in parser.run(&[PageRequest::pages(doc, &[1])])? {
        let lines = result?.into_page()?.cells(CellKind::LineCells)?;
        let (text, y0) = (lines.text()?, lines.y0()?);
        for i in 0..3 {
            println!("{:.3}  {}", y0.get(i).unwrap(), text.get(i)?);
        }
        let lowest = y0.iter().fold(f64::INFINITY, f64::min);
        println!("{} lines, the lowest at {lowest:.3}", lines.len());
    }
    Ok(())
}
```

```text
692.259  Whitesides' Group: Writing a Paper**
653.918  By George M. Whitesides*
614.673  1. What is a Scientific Paper?
93 lines, the lowest at 27.859
```

A column keeps its table alive, so it stays valid after the page and the table are dropped. A `&str` row or a
slice borrows from its column, so the compiler makes you keep the column while you use it. `as_slice()` is
`Some` only for contiguous columns (the shape bounds); the cell columns are strided views.
[Spec §8](../api/spec.md#8-tables-and-columns) lists the fields.

## Render a page

On a page of a renderable request, `page.render(scale)` returns an `Image`: `width()`, `height()` and
`pixels()`, the RGBA rows as `&[u8]`. `page.crop(rect, scale)` renders a region, and `page.render_with(&config)`
takes a `RenderConfig` with more options:

```rust
use docling_pdf::{PageRequest, Parser, ParserOptions, Rect, RenderConfig, Source};

fn main() -> docling_pdf::Result<()> {
    let parser = Parser::new(ParserOptions::default())?;
    let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
    let eager = RenderConfig { scale: Some(1.0), ..RenderConfig::default() };
    let request = PageRequest::pages(doc, &[1]).renderable(true).eager(eager);
    for result in parser.run(&[request])? {
        let page = result?.into_page()?;
        let full = page.render(1.0)?; // the eager image, rendered on the worker
        let title = page.crop(Rect { x0: 49.0, y0: 690.0, x1: 471.0, y1: 717.0 }, 2.0)?;
        let canvas = page.render_with(&RenderConfig { canvas_width: 300, ..RenderConfig::default() })?;
        println!("{}x{} {}x{} {}x{}", full.width(), full.height(), title.width(), title.height(),
                 canvas.width(), canvas.height());
    }
    Ok(())
}
```

```text
595x794 844x54 300x401
```

The [quick start](../getting_started/quickstart.md#render-a-page) writes the pixels to a file.
[Rendering](../concepts/rendering.md) explains eager and later renders and crops.

## Edit a document

`PdfEditor` opens a source, changes it and writes the result. Every editor call takes `&self`; the editor
serialises them with its own lock, so threads may share one editor:

```rust
use docling_pdf::{DecodeOptions, EditorOptions, PdfEditor, Source, TextMode};

fn main() -> docling_pdf::Result<()> {
    let editor = PdfEditor::open(&Source::from_file("report.pdf", None)?, EditorOptions::default())?;
    println!("{} pages", editor.page_count()?);
    let first = editor.page(1, DecodeOptions::default())?;
    println!("{}", first.text(TextMode::Plain)?.lines().next().unwrap_or(""));
    editor.rotate_page(1, 90)?;
    editor.write_to_path("rotated-report.pdf")?;
    Ok(())
}
```

```text
3 pages
Whitesides' Group: Writing a Paper**
```

`editor.page(n, options)` decodes page `n` of the current document now; the page is independent of the editor.
The edits are in [spec §11](../api/spec.md#11-pdfeditor); the [Python editing guide](../editing.md) describes what
they do.

## Errors

Every fallible call returns `docling_pdf::Result<T>`. An `Error` has `kind` (an `ErrorKind`), `message`,
`page_number` and, for a password error, `password_supplied`; it implements `std::error::Error`:

```rust
use docling_pdf::{set_log_level, ErrorKind, LogLevel, Parser, ParserOptions, Source};

fn main() -> docling_pdf::Result<()> {
    set_log_level(LogLevel::Fatal)?; // keep the library's own log lines off stderr
    let parser = Parser::new(ParserOptions::default())?;
    for name in ["missing.pdf", "locked.pdf"] {
        let loaded = Source::from_file(name, None).and_then(|source| parser.load(&source));
        match loaded {
            Ok(_) => println!("{name}: loaded"),
            Err(e) if e.kind == ErrorKind::Password => {
                println!("{name}: password needed (one given: {:?})", e.password_supplied)
            }
            Err(e) => println!("{name}: {:?}: {}", e.kind, e.message),
        }
    }
    Ok(())
}
```

```text
missing.pdf: Io: could not open file: missing.pdf
locked.pdf: password needed (one given: Some(false))
```

The kinds are the [status codes](../concepts/threads-errors-memory.md#status-codes): `Password`, `Damaged`,
`Unsupported`, `Io`, `Unknown`, `OverLimit`, `InvalidEdit`, `StaleHandle`, `Write`, `InvalidArgument`,
`MissingContent`, `Fatal` and `Internal`. The messages may change in any release.

## Threads and cancelling

`Parser` and `Run` are `Send` but not `Sync`: one thread uses them at a time. To stop a run from another thread,
take a `Canceller` from it; its `cancel()` ends the iteration:

```rust
use docling_pdf::{PageRequest, Parser, ParserOptions, Source};

fn main() -> docling_pdf::Result<()> {
    let options = ParserOptions { threads: 1, max_pending_results: 1, ..ParserOptions::default() };
    let parser = Parser::new(options)?;
    let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
    let mut run = parser.run(&[PageRequest::all(doc)])?;
    let canceller = run.canceller();
    let thread = std::thread::spawn(move || canceller.cancel());
    let read = (&mut run).count();
    thread.join().unwrap()?;
    println!("{}", (read as i64) < run.total());
    Ok(())
}
```

```text
true
```

`Page`, the tables, columns, `Image` and `PdfEditor` are `Send + Sync`, so any number of threads may use them at
once; a clone of a page is the same page. Dropping a `Run` cancels it.
[Threads, errors and memory](../concepts/threads-errors-memory.md) has the rules.

## Logging

`set_log_level(LogLevel::Warning)` changes the level (the default is `Error`), and
`set_log_callback(Some(Box::new(|level, message| ...)))` sends the records to a closure instead of stderr;
`None` restores stderr. Set both once, at start-up. The closure runs on the thread that logs, often a worker; a
panic in it is caught.
