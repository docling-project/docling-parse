# Concepts

These pages explain how docling-pdf works, the same in every language. The usage guides show the calls in
[Python](../usage/python.md), [C](../usage/c.md), [C++](../usage/cpp.md), [Rust](../usage/rust.md) and on the
[command line](../usage/cli.md).

- [Documents and pages](documents-and-pages.md): sources, parsers and documents; requests, runs and results;
  pages numbered from 1; coordinates and page boxes; the cell kinds and the other page tables.
- [Text](text.md): plain and layout text, the text clean-up, duplicate removal, clipped text and hidden text.
- [Rendering](rendering.md): renderable pages, scale and canvas size, rendering now or on the worker, crops,
  images in a page, and fonts.
- [Threads, errors and memory](threads-errors-memory.md): worker threads and cancelling, who may call what,
  errors and status codes, memory and ownership, and logging.

The [API specification](../api/spec.md) is the full reference: every call in every language, with its
parameters and errors.
