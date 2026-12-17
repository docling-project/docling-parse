<p align="center">
  <img loading="lazy" alt="docling-pdf" src="assets/docling_pdf.png" width="30%" />
</p>

# docling-pdf

docling-pdf is a library and a command-line tool for PDF files. It parses PDFs: it gives the text, words, lines,
shapes and images of each page, each with its coordinates. It renders pages to images. It edits PDFs: pages,
outlines, forms, annotations, attachments and encryption.

The core is written in C++. You can use it from Python, C, C++ and Rust, and from the shell. Its biggest user is
[Docling](https://github.com/docling-project/docling), the document conversion toolkit.

docling-pdf is the successor of docling-parse. If you come from docling-parse, read the
[migration guide](migration/docling-parse.md).

## Key features

- **Fast.** Pages are parsed on worker threads, and one parser can work on many documents at once. See the
  [performance benchmarks](performance_benchmarks.md).
- **High-quality text and rendering.** Text comes with its font, its box and whether it is visible on the page.
  See the [quality benchmarks](quality_benchmarks.md).
- **Thread-safe and multi-threaded.** A parser decodes pages on its own worker threads. Pages, tables and images
  can be read and rendered from many threads at once, and a run can be cancelled from another thread. The rules
  are in [the API specification, §1.4](api/spec.md#14-threads-blocking-and-memory).
- **A permissive license.** docling-pdf is MIT licensed. The libraries it bundles have permissive licenses too
  (see [Licenses](licenses.md)).
- **Usable from Python, C, C++ and Rust today**, with one API that is the same in each language
  ([the API specification](api/spec.md)).

A [comparison with other PDF libraries](comparison.md) is being prepared.

**Scope.** docling-pdf reads PDFs that contain text. It does no text recognition (OCR): a scanned page gives no
text.

## Map of the docs

| Section | What you find there |
|---|---|
| [Installation](getting_started/installation.md) | pip, the native build with CMake, the Rust crates, system fonts |
| [Quick start](getting_started/quickstart.md) | A first program in each language |
| [Usage](usage/index.md) | Guides per language and for the command line, and the [editing guide](editing.md) |
| [Migration from docling-parse](migration/docling-parse.md) | The old Python names and their new ones |
| [Concepts](concepts/index.md) | Documents, pages, text, rendering, threads, errors and memory, the same in every language |
| [Reference](reference/index.md) | The [API specification](api/spec.md) and one page per language |
| [Versions and stability](stability.md) | What the 0.x versions promise |
| [Benchmarks](performance_benchmarks.md) | Speed and [quality](quality_benchmarks.md) measurements |
| [Licenses](licenses.md) | docling-pdf's license and the bundled libraries' |
| [FAQ](faq.md) | Common problems: missing fonts, scanned PDFs, passwords |
| [Development](development/index.md) | Set up a developer machine, build, test, benchmark, release |
