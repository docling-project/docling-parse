# The docling-pdf CLI: implementation report

The step's spec is `review/cli-scoping.md` rev 4.1 (L281–L283). Paths are repo-relative; `<repo>` is the checkout.

## A1

### What was built

- **Shared parts.**
  - `app/cli/selection.h`: the `--pages` grammar (§1.4). It covers `N`, `A-B` and `A-`. `0`, `B < A`, an empty
    item and anything else is `InvalidArgumentError` (status 20). `expand_selection` keeps the given order and
    repeats (for `append`, B). `read_pages` sorts and de-duplicates for the reads. A range past the document
    keeps only its first page past the end, so a huge range allocates nothing and the page is refused.
  - `app/cli/tables.h`: the TSV and JSON-lines writers (§1.7, §2.5).
    - Every table's field list is in the spec's §8 order, and each value is read by the dtype its column
      descriptor gives.
    - A finite double is written by `std::to_chars` (the shortest round-trip form). NaN and the infinities are
      `nan`/`inf`/`-inf` in TSV and `null` in JSON, also inside a span.
    - TSV escapes `\t`, `\n`, `\r` and `\\`. A span of doubles is a comma list in TSV and an array in JSON.
    - A U8 flag is `0`/`1` in TSV (as the column holds it) and `true`/`false` in JSON (§2.5).
    - `Columns` gives A2's page JSON its row objects (`put_row`, `put_json_rows`).
  - `app/cli/output.h`: the output-path check, the sinks, the per-file writer and the run window. See
    "Hand-over to A2".
  - `app/docling_pdf_cli.cpp`:
    - the option groups of §1.3 (Source, Parser, Decode, Global) under the API's names. A bool is `--x` and
      `--no-x`; the default-changing form is listed in `--help`, the other is accepted. Both at once is status 20.
    - errors: one stderr line, `docling-pdf: <category>: <message> (page N)`; the exit status is the
      `dpdf_status`. A cxxopts error is 20; a CLI write failure is 12 (`WriteError`); `bad_alloc` and other
      exceptions are 25.
    - password files, less one trailing `\n` or `\r\n`. An unreadable file is `io` (4), with no echo.
    - `wmain` on Windows: UTF-16 arguments become UTF-8, and stdout is set to binary.
- **Reads.**
  - `info` writes one JSON object, keyed by member name: `page_count`, `pdf_version`, `extension_level`,
    `encryption` (with the method names), `language`, `marked`, `page_layout`, `page_mode`, `viewer_preferences`
    (embedded as JSON), the six DocumentInfo tables as lists of row objects, and `page_label` (a list, page 1
    first). `xmp_text` and `structure_tree` appear only when `--fields` names them.
  - `geometry` writes one row per page (`page_number`, `width`, `height`, `rotation`, `user_unit`,
    `media.x0` … `art.y1`) as TSV or JSON lines.
  - `text --mode plain|layout` writes each page's text, with a form feed between pages.
  - `table --kind K [--fields …] [--file-type tsv|jsonl]` writes the table by its field names, `page_number` first.
  - `--help` (top level and per command) says experimental in v1. `--version` prints
    `docling-pdf <version()> (ABI <abi_version()>)`.
- **Build.** CMake target `docling-pdf`: `app/docling_pdf_cli.cpp`, linked against `docling_pdf_sdk` and `cxxopts`
  only (no zlib yet, no nlohmann/json). ctest has three tests:
  - `cli_version`: `--version`;
  - `cli_text`: `text tests/conformance/pages.pdf`;
  - `cli_writer`: `tests/cpp/test_cli_writer.cpp`, the shared writer with synthetic pages and no engine.
- **Tests.** `tests/test_unit_cli.py` runs the binary on `tests/conformance/` and compares it with the Python
  API:
  - `text` (four files, both modes) with `Page.text`;
  - `table`, every page kind, TSV and JSON lines, on four files, with every field (NaN rows on `annotations.pdf`);
  - `timings`: the steps only (Q148);
  - `geometry` with `Page.geometry` (crop and media);
  - `info` with `DocumentInfo`, including `--fields structure_tree,xmp_text`;
  - the refusals:
    - a wrong or missing password (1), and password files (`\n`, `\r\n`, none, a second newline kept);
    - a damaged file (2) and bad selections (20);
    - an output that is the input, directly, through a symbolic link, through a hard link, through `./`, and the
      input through a link (20, input unchanged, no file left);
    - an unwritable output (a folder, a missing folder: 12);
    - a run page error (`damaged_page.pdf` page 2: page 1 written, exit 2, no temporary file left) and a delivered
      page that fails (`--no-create-line-cells`: 21 per page);
    - syntax errors.

### Files

`app/docling_pdf_cli.cpp`, `app/cli/selection.h`, `app/cli/tables.h`, `app/cli/output.h`,
`tests/cpp/test_cli_writer.cpp`, `tests/test_unit_cli.py`, `CMakeLists.txt` (the target and three ctest entries).
About 1,400 lines of C++ (the reads and shared parts) and 210 + 470 lines of tests (ruff-formatted).

### Build and test

- Build: in `/tmp/cli/a1/build`, `cmake <repo> -DCMAKE_BUILD_TYPE=Release -DDOCLING_PDF_BUILD_C_API=ON
  -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DDOCLING_PDF_BUILD_PYTHON=ON -DPython_EXECUTABLE=<repo>/.venv/bin/python
  -Dnanobind_DIR=<repo>/.venv/lib/python3.15/site-packages/nanobind/cmake`, then `make -j10`.
- Package copy for the Python side: `/tmp/cli/a1/pkg.sh <repo>`, the same script as the upstream port's (the
  docling_pdf sources plus the build's `_native` and `libdocling_pdf`). The in-tree `docling_pdf/` was not touched.
- pytest: `DOCLING_PDF_CLI=/tmp/cli/a1/build/docling-pdf DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources
  PYTHONPATH=/tmp/cli/a1/pkg .venv/bin/pytest --import-mode=append tests/test_unit_cli.py`. Without
  `DOCLING_PDF_CLI` and with no `docling-pdf` on `PATH` the module is skipped (the binary is not in a wheel until
  Q147).
- ctest: `ctest -j6` in the build folder.
- pre-commit: `UV_NO_SYNC=1 uv run pre-commit run --all-files`.

### Counts

- pytest `tests/test_unit_cli.py`: 99 passed.
- ctest: 17 of 17 passed (the 14 before, plus `cli_version`, `cli_text` and `cli_writer`).
- pre-commit: all hooks passed.
- Not run: the full pytest suite, which runs once at the step's gate (L40).
- Checked by hand:
  - `text` on the 115-page `tests/data/cases/case_19.pdf` with `--threads 1` (two runs of 64) and `--threads 8`
    gives the same bytes, equal to the Python API's;
  - its peak resident memory was 54 MB with `--threads 1`;
  - strict warnings (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow`) are clean on the CLI and the writer test.

### Deviations and choices, with reasons

1. **A page past the document is refused by the CLI, not by `dpdf_run_create`.** §1.4 says "a page beyond the
   document is the API's to refuse". The category is the same (`invalid_argument`, 20). The CLI checks after the
   load because the request is split into runs of 64 × threads pages. A refusal from a later run would come after
   earlier pages had reached stdout. The batch mode (§2.6) has to check the same way.
2. **The field order is the spec's §8 order.** For cells and shapes, the order of the SDK header's accessors
   differs from the spec's tables. The spec is normative.
   - cells: spec `rendering_mode, left_to_right, text, x0 … y1`; header `x0 … y1` first.
   - shapes: spec `line_width, miter_limit, dash_phase, flatness, line_cap, line_join, dash_array`; header
     `line_width, miter_limit, line_cap, line_join, dash_phase, dash_array, flatness`.
3. **Numbers are written as `std::to_chars` writes them**, for example `72` and not `72.0`. Both read back as the
   same double (§1.7); the scoping's example shows `612.0` only as an illustration.
4. **U8 flags in TSV are `0`/`1`.** §1.7 does not say. §2.5 makes them `true`/`false` in JSON, which `table
   --file-type jsonl` follows too, so its rows equal the page JSON's.
5. **`geometry` takes `--file-type` but not `--fields`.** This follows §2.1's row (`--pages`, Parser, Decode) and
   §1.7's flat-table shape.
6. **`info`'s `page_label` is a list** under the member's name, page 1 first. `xmp` (the raw bytes) is not written:
   the JSON form is `xmp_text`, and only when named.
7. **`text` has no trailing newline.** §1.7 says the pages are "separated by a form feed", so a form feed goes
   between pages and not after the last one. A failed page writes nothing and no separator.
8. **Encryption methods are written by their member names** (`none`, `rc4`, `aes`, `aesv3`, `unknown`). A newer
   value keeps its number.
9. **The library's own log lines also reach stderr** (loguru `ERR|` lines on a damaged or locked file), beside
   the CLI's one-line message. The CLI keeps the API's default log level (§1.2, defaults are the API's);
   `--log-level fatal` silences them.
10. **No `install(TARGETS docling-pdf)`.** Where the binary ships is Q147, which is still open.

### Backlog candidates

- **Pre-existing:** the library's error messages name its internal document key. A wrong password reads
  `parsing of 1 from bytesio: invalid password`, and a page error `Error decoding page 2 of 1: …`, where `1` is
  the document id and not a page count. The CLI shows them as they are.
- **Introduced (known limits, not bugs):**
  - after a document-level failure mid-way (a fatal run), pages already written to **stdout** stay. A file output
    is removed whole.
  - SIGPIPE keeps its default, so `docling-pdf text … | head` ends the way it does for any Unix tool.
  - the Windows build (`wmain`, `_setmode`, `fs::path` from `u8string`) is written but not compiled here. The
    Windows VM route checks it at the step's gate (§6).
- **Upstream:** none found.

### Hand-over to A2

- **The build folder** is `/tmp/cli/a1/build` (Release, Python on), and the package copy is `/tmp/cli/a1/pkg`
  (`/tmp/cli/a1/pkg.sh <repo>` refreshes it). The in-tree `docling_pdf/` binaries are unchanged.
- **Sinks** (`app/cli/output.h`): `Sink` has `write`, `commit` and `discard`; `write` and `commit` throw
  `WriteError` (12).
  - `FileSink(path)` writes `.<name>.<random>.tmp` in the target's folder and renames it onto the target at
    `commit`. It follows a link as the target, refuses a folder (12), and removes the temporary file on `discard`
    or destruction.
  - `StdoutSink` writes to stdout.
  - `open_output("-" | path)` picks one of the two.
  - `write_file(path, bytes)` writes one whole file through a `FileSink`. This is `render`'s per-page PNG: each
    page's file is written and renamed on its own, with no page-order assembly (§2.6).
- **The per-file writer** is `PageOrderWriter(sink, sorted_pages, header, separator)`, for `text`, `table`, `page`
  and `geometry`.
  - `put(page, optional<string>)` may be called from any thread, in any order, and a page can come late.
  - `nullopt` is a failed page: it counts as done, writes nothing and gets no separator.
  - The header is written first, and the separator goes between written pages.
  - The sink is committed when the last selected page is put, which works across slices as well: give the writer
    every selected page of the file, not one slice's.
  - A sink failure discards the output and throws `WriteError`; later puts are ignored.
  - `discard()` (also the destructor) stops a file with no file left, so a stopped batch is cleaned up by
    destroying or discarding the writers.
  - `held()` gives the number of pages waiting for their turn.
- **The run window** is `RunWindow`.
  - `admit(run, pages)` blocks until every page of the runs before `run - 1` is done, so at most two runs are
    outstanding (rev 4.1). It returns false after `stop()`.
  - `done(run)` is called once per page, after its `put`, written or failed.
  - `outstanding()` gives the pages admitted and not yet done.
  - Number the runs 0, 1, 2, … over the whole batch: a run is a group, or one slice of an oversized file.
- **The single-file loop** is `read_pages_to_output` in `app/docling_pdf_cli.cpp`. It loads, resolves the
  selection, refuses a page past the end, then runs slices of 64 × threads pages through one `PageOrderWriter` and
  one `RunWindow`. It serializes on the reading thread and reports page failures sorted by page.
  - For `page`, pass a `PageSerializer` that writes the page's JSON line (`Columns` + `put_json_rows` per kind)
    with header `""` and separator `""`.
  - For `render`, write each page with `write_file`, not with a `PageOrderWriter`.
  - The batch replaces the loop with the two parsers and the writer pool, and uses `PageOrderWriter`, `RunWindow`
    and `FileSink` unchanged.
- **Helpers to reuse:**
  - `page_read_command_line` (the Selection-and-output, Source, Parser, Decode and Global groups) and `get_read`.
    `get_read` refuses more than one input today; the batch takes over there.
  - `single_input`, `refuse_output_over_inputs(output, inputs)` and `same_file(a, b)` (file identity or real
    path), which check every output against the whole input list.
  - `report(error, page)`, `status_of`, and `table_kinds()` / `table_fields(kind)`.
- **Left for A2:** `page`, `render`, `images`, the PNG writer (and `ZLIB::ZLIB` on the target), the writer pool, the
  batch mode (§2.6) with its measurement, and their tests. Per §5, A2's tests rerun the whole read set, single file
  and batch, and extend `cli_writer` with the pool and the batch stop.

## A2a

### What was built

- **`page`** writes the page JSON of §2.5, one line per page: `page_number`, `page_boundary` (the request's
  `PageBoundary` member name), `geometry` (`width`, `height`, `rotation`, `user_unit`, then `media` … `art` as
  `{x0, y0, x1, y1}`), and one list of row objects per table kind (Q145). Rows come from A1's `Columns` and
  `put_json_rows`, so a row object has every field of its table in the spec's §8 order, U8 flags as `true`/`false`
  and NaN as `null`, the same as `table --kind K --file-type jsonl`.
  - `--kind K,K` narrows the sections.
  - The default is every kind but `timings`, less the kinds a Decode switch turns off: `--no-keep-char-cells`,
    `--no-create-word-cells`, `--no-create-line-cells`, `--no-keep-shapes` and `--no-keep-bitmaps` drop
    `char_cells`, `word_cells`, `line_cells`, `shapes` and `images`.
  - A kind named in `--kind` whose switch is off is the API's `missing_content` on every page.
  - `--help` carries the `SegmentedPdfPage` map of §2.5.
- **`render IN -o DIR`** writes `<stem>-<page>.png` per page, zero-padded to the width of the page count. The pages
  are requested `renderable`, with `eager` set to the config, so they render on the parser's threads. With `--crop`
  there is no eager config, and each page is rendered after it arrives (§2.4). Both routes call
  `Page::render(config)`.
  - The Render group of §1.3 is complete, under the `RenderConfig` names (switches as A1's `add_switch`; `--crop`
    `x0,y0,x1,y1`; `--color-widgets` `r,g,b`).
  - Each PNG goes through A1's `write_file` (a temporary name, then a rename), each file on its own. There is no
    page-order assembly (rev 4.1).
- **`images IN -o DIR`** writes one file per `IMAGES` row, visible or not: `<stem>-<page>-<index>.png` from
  `decoded_image(i)`, or with `--encoded` the bytes of `encoded_image(i)` as `.jpeg|.jpx|.jbig2|.ccitt|.raw`. The
  request sets `keep_image_bytes` (§2.4).
  - An image that fails (for example `unsupported`), or that has no bytes (`missing_content`), is reported as
    `(page N, image I)` and skipped, and the others are written.
  - `--list` writes the table of §2.1 (`page_number`, `index`, `name`, `format`, `color_model`, `width`, `height`,
    `bits_per_component`, `box.x0` … `box.y1`, `size`) as TSV or JSON lines, to stdout or `-o FILE`.
  - `--help` gives the caveats on encoded bytes from §2.1.
- **The PNG writer** is `app/cli/png.h`, `encode_png(width, height, stride, pixels)`: 8-bit RGBA, filter 0 on each
  row, one deflate stream at zlib's default level, split into IDAT chunks of 1 GiB. It is about 85 lines. The
  target links `ZLIB::ZLIB` (§5).
- **Q149.** `--log-level` defaults to `fatal`, and `--help` says so. A1's tests did not depend on the old default.
- **The loop** (`run_page_read`) now hands each page to an output seam (see "Hand-over to A2b"). A1's
  `read_pages_to_output(read, header, separator, serializer)` keeps its signature and is now a thin wrapper.

### Files

- `app/cli/png.h` (new).
- `app/docling_pdf_cli.cpp`: `page`, `render`, `images`, the Render group, the output-folder helpers, the loop's
  seam and Q149.
- `CMakeLists.txt`: `ZLIB::ZLIB` on `docling-pdf`.
- `tests/test_unit_cli.py`.

### Build and test

- A1's build folder, `/tmp/cli/a1/build`, and its package copy are reused unchanged. The configure step is A1's,
  and the in-tree `docling_pdf/` was not touched. Scratch files are in `/tmp/cli/a2a`.
- The commands are A1's: pytest with `DOCLING_PDF_CLI`, `DOCLING_PDF_RESOURCES` and `PYTHONPATH=/tmp/cli/a1/pkg`,
  then `ctest -j6`, then pre-commit.

### Counts

- pytest `tests/test_unit_cli.py`: 142 passed (A1's 99 plus 43). The new tests:
  - `page` against the Python API's page data: four files, crop and media, with the row keys in the order of
    `table --kind K`. Also `--kind` and the default list under Decode switches.
  - `render` pixel for pixel against `Page.render(RenderConfig(...))` after arrival: five files and five configs
    (default, `--scale`, `--canvas-width`, `--crop`, render switches). The CLI's eager pixels equal the late
    render's.
  - `images` pixel for pixel against `decoded_image(i)`, and `--encoded` byte for byte against
    `encoded_image(i).bytes`, on four files. The per-image failures on `decoded.pdf` (`unsupported`, rows 1 and 2)
    are reported in order, the other images are written, and the exit status is 3.
  - `images --list` (TSV and JSON lines) against `EncodedImage`.
  - The refusals:
    - `page`, `render` and `images` refuse the input as `-o` (20).
    - `render` refuses a link in `DIR` named like one of its output files that points to the input, and `images`
      refuses a hard link of that kind (20, input unchanged).
    - `render --no-keep-shapes` is the API's 20, and no folder is made.
    - An `-o` that is a file is 12.
    - A damaged page leaves the other page's PNG (exit 2, no temporary file).
    - Syntax errors: a missing `-o DIR`, a bad `--crop` or `--color-widgets`, a `--file-type` other than `png`,
      both forms of a switch, `--list --encoded`, an unknown `--kind`.
  - Q149: a single stderr line by default, and the library's `ERR|` lines with `--log-level error`.
- ctest: 17 of 17 passed. `c_consumer`, `c_consumer_comma_locale` and `sdk_conformance` were run with `-j1`
  (see the backlog).
- pre-commit: all hooks passed. The repo's `locale-safe-numbers` hook bans `strtod`, so `--crop` and
  `--color-widgets` are parsed with `std::from_chars`.
- Strict warnings (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow`): none on the CLI.
- Checked by hand: `render` on the 115-page `tests/data/cases/case_19.pdf` gives the same PNG bytes with
  `--threads 1` and `--threads 8`. The runs took 5.0 s and 1.4 s, with a peak resident memory of 86 MB and 441 MB.
- Not run: the full pytest suite, which runs at the step's gate (L40).

### Deviations and choices, with reasons

1. **The output folder is checked by name prefix.** Before the load, every file already in `DIR` named
   `<stem>-<digit>…` must not be the input (§1.7). For `images` the index range is known only after a page is
   decoded, so an exact list of names cannot be checked "before anything is written". The prefix covers every name
   both commands write. A new file cannot be the input.
2. **Outputs are opened after the first run is made**, for every read (A1's too). Before, the writer (a temporary
   file, or the TSV header on stdout) was opened before `dpdf_run_create`. Now a request the API refuses (`render`
   without shapes) leaves no file and no folder. The bytes written are unchanged.
3. **A `write` error raised by a serializer stops the command.** `images` writes its files while it reads a page.
   The loop rethrows the `write` category instead of counting it as a page failure: a file the CLI cannot write is
   12, which stops the command (§1.8, §2.6). A read never raises that category.
4. **The page JSON's sections follow the spec's order** (§8), whatever the order of `--kind`. A kind given twice is
   one section.
5. **`--file-type`**: `render` and `images` take `png` only (Q139), and `images --list` takes `tsv|jsonl`.
   `--list --encoded` is refused (20), since `--list` writes no files.
6. **`--color-widgets`** takes integers. The API checks the range.
7. **A failed image is reported as `(page N, image I)`**, the same as the page form of §1.8 with the image's row
   index.

### Output differences for the owner

None. Rendered pages equal the Python API's `render()` pixel for pixel, on the eager route and with `--crop`.
Decoded images equal `decoded_image()`, and encoded bytes equal `encoded_image().bytes` byte for byte.

### Backlog candidates

- **Pre-existing:** `c_consumer`, `c_consumer_comma_locale` and `sdk_conformance` all write
  `dpdf-write-row.pdf` in the build folder (the `write_path` rows, 4f.3). Under `ctest -j6` they can collide, and
  one fails at `slice.pdf write_path`. This happened in both full parallel runs here. They pass when run one at a time.
- **Introduced (a known limit, not a bug):** a single-file `render` with many threads holds up to one slice
  (64 × threads pages) of eager images while the reading thread compresses PNGs: 441 MB at `--threads 8` on 115
  pages. That is the §1.7 bound, and A2b's writer pool takes the compression off the reading thread.
- **Upstream:** none found.

## Hand-over to A2b

- **Build:** `/tmp/cli/a1/build` (A1's configure; `make -j10 docling-pdf`), package copy `/tmp/cli/a1/pkg`. The
  in-tree `docling_pdf/` is unchanged.
- **The loop's seam** (`app/docling_pdf_cli.cpp`) is
  `run_page_read(read, OpenOutputs open, PageSerializer serialize, Failures& failures)`:
  - `PageSerializer(page, page_number) -> std::string` is the per-page work (serializing, rendering, PNG
    compression). It throws `dp::Error` to fail that page. For `text`, `table`, `page`, `geometry` and `render` it
    reads only the page and the command's options (captured as const), so it can move to the writer threads.
  - `OpenOutputs(count, sorted_pages) -> PagePut` is called once per file, after the load, the page check and the
    first `parser.run`.
  - `PagePut(page_number, optional<bytes>)` is where a page goes; `nullopt` means it failed.
    - For `text`, `table`, `page` and `geometry` it is `PageOrderWriter::put`, which may be called from any thread.
    - For `render` it is `write_file(dir / page_file_stem(input, count, n) + ".png")`. Each page is independent.
      `FileSink` takes a random temporary name under a mutex, so it is safe from several threads.
  - `Failures` is a `std::map<(page, image or -1), dp::Error>`, reported in key order. The batch puts the input's
    position first and ranks by it (§2.6).
- **What each of the five batch commands sets up** is inside `command_<name>` today: header, separator,
  serializer, and the decode changes (`render` sets `renderable` and `eager`). The batch needs the same setup for
  each input. Lift each command's setup into a value (header, separator, serializer, file-per-page or ordered) that
  the single-file path and the batch both call, so the bytes stay the same (§2.6 (d)).
- **`render`'s file names** come from `page_file_stem(input, count, page)`. The folder check is `output_folder(read)`
  (by prefix, before the load), and the folder is made by `make_folder(dir)` once the input is loaded. In a batch,
  `dir` is the input's mirrored folder.
- **`images` is not batched.** Its serializer writes the files and adds per-image failures to `failures` on the
  reading thread. That is not thread-safe, and it does not need to be.
- **A `write` error from a serializer or a put stops the command:** the loop rethrows it. The batch's stop
  (cancel, drain, join, discard) goes there.
- **Left:** the writer pool, the batch mode (§2.6) and its measurement, the batch tests of §5, and `cli_writer`'s
  pool and batch-stop cases.

## A2b

### What was built

- **The writer pool** is `WriterPool(threads)` in `app/cli/output.h`. Tasks run on its threads in the order they are
  posted, and a task never waits for the engine.
  - The first task that throws fails the pool. The tasks still queued are dropped, later posts are ignored, and
    `finish()` rethrows the exception. The destructor drops what is queued and joins.
  - With 0 threads a task runs inline. `images` uses this, because its serializer writes files and adds to
    `failures` on the reading thread.
  - `post_page` (`app/docling_pdf_cli.cpp`) is one page's task. It serializes the page, releases it, puts the
    bytes, then calls `RunWindow::done`. A page failure goes to the failure list. A write error stops the window, so
    the reader stops too: it cancels the run, and `finish()` rethrows.
  - The single-file reads use it as well: `run_page_read` takes a writer count.
  - The writer count is `min(cores − threads, threads)`, at least 1. With the default `--threads 4` on a 16-core
    machine that is 4.
- **The batch mode** (§2.6): `text`, `table`, `page`, `geometry` and `render`.
  - It is taken for two or more inputs or for a folder. One file is the single-file command, unchanged.
  - Each command's setup is now a `ReadOutput` value: header, separator, the batch file's extension, one file or a
    file per page, and the serializer. `run_read(read, output)` takes the single-file route or `run_batch`, so both
    routes use the same serializer.
  - `batch_inputs` builds the complete list before anything is written:
    - files or folders, not both (20). A folder gives its `.pdf` files (any case) in path order, and with
      `--recursive` those of its sub-folders. A link to a file is taken; a link to a folder is not followed.
    - refused with 20, before anything is written:
      - the same file reached twice, compared by file identity or real path. Only files of one size are compared,
        so the check is not quadratic.
      - two inputs that would write one output path. Paths that differ only by ASCII case count as one.
      - two folder arguments with the same name.
      - an `-o` that is, or is inside, an input folder.
      - an existing file that a batch output would replace and that is an input. For `render` the check uses the
        name prefix, as A2a's `output_folder` does.
  - Outputs go under `-o DIR`, which is required. The folder argument's name and its sub-folders are mirrored; a
    file argument writes directly into `DIR`. The file names are the single-file command's: `<stem>.txt`, `.tsv`
    or `.jsonl`, and `<stem>-<page>.png`.
  - **Groups.**
    - A loader (`std::async`) loads the next group on the other parser while the reading thread runs the current
      one. The two parsers take turns, and each is used by one thread at a time.
    - Each `Source` is released after its load. `--pages` is resolved per file once it is loaded. A page beyond
      the file, or no page selected, is that file's `invalid_argument`, and the file is skipped.
    - A group closes at 64 × threads selected pages or 64 MiB of files. It is run in slices of at most 64 × threads
      pages, and each slice is one run with one request per file.
    - Runs are numbered over the whole batch and pass through one `RunWindow`, so at most two runs are outstanding.
    - The group's documents are unloaded after its last slice.
  - **Writing.**
    - Each file's output opens once its first slice's run is made: A1's `PageOrderWriter` over a `FileSink`, or for
      `render` one `write_file` per page.
    - Pages are serialized and written on the pool.
  - **Failures.**
    - They are kept by (input, page) and reported in that order, as
      `docling-pdf: <category>: <message> (<path>)` or `(<path>, page N)`.
    - A file that cannot be written, a run that cannot start and a fatal run all stop the batch. No new run starts,
      the running one is cancelled, the loader is waited for, and the pool drops its queue and joins. The
      unfinished writers are then destroyed, which removes their temporary files. Finished files stay.
    - The exit status is the category of the first failure in input order (Q140), chosen after the join.
  - `--help` of the five commands describes the batch mode, its bounds and its writer threads. `--recursive` is in
    their "Selection and output" group.
- No library change.

### Files

- `app/cli/output.h`: `WriterPool`.
- `app/docling_pdf_cli.cpp`: `post_page`, `writer_threads`, `ReadOutput`, `run_read`, `batch_inputs`,
  `InputIndex`, `run_batch`, the batch help, and `report` with a path.
- `tests/cpp/test_cli_writer.cpp`: two pool cases.
- `tests/test_unit_cli.py`: 17 batch tests.

### Build and test

- A1's build folder `/tmp/cli/a1/build` and package copy `/tmp/cli/a1/pkg` are reused, with A1's configure. Scratch
  files are in `/tmp/cli/a2b`. The in-tree `docling_pdf/` was not touched.
- The commands are A1's: pytest with `DOCLING_PDF_CLI`, `DOCLING_PDF_RESOURCES` and `PYTHONPATH=/tmp/cli/a1/pkg`;
  `ctest -j1`; pre-commit.
- The sanitizer builds of the writer test were compiled by hand in `/tmp/cli/a2b`: `c++ -std=gnu++20 -g -O1
  -fsanitize=thread` (and `address,undefined`), with `-Iinclude -Iexternals/include -Iapp
  tests/cpp/test_cli_writer.cpp -ldocling_pdf`.

### Counts

- pytest `tests/test_unit_cli.py`: 159 passed (A2a's 142 plus 17). The new tests:
  - byte equality with the single-file command:
    - `text`, `table` (TSV, and `shapes` as JSON lines), `page` and `geometry` on five files given as arguments;
    - `render` on a folder of five files.
  - several groups and a sliced file, byte equal: `--threads 1`, three small files and a 70-page file that pypdf
    builds in the test, for `text` and `table`. The 70-page file closes the first group and runs in two slices.
  - refusals:
    - files and folders mixed, no `-o DIR`, and `images` with several inputs;
    - two inputs to one output path (two file arguments of one name, two names that differ only in case, two
      folders of one name, and `render`);
    - the same file reached twice (two arguments, a link, a hard link, overlapping folders);
    - an `-o` inside or equal to an input folder;
    - an existing output that is a hard link to an input, for `text` and for `render`'s page files.
  - a damaged page, a locked file and a file that is not a PDF among good ones: reported in input order with their
    paths, the others written byte equal, exit 2.
  - `--recursive`, with a trailing `/` on the folder argument.
  - one `--pages 2-3` over files of 2, 3 and 5 pages: the short file is 20 and skipped, the others equal the
    single-file command.
  - a password that opens one locked file, leaves an unlocked file readable, and fails another locked file (1).
  - a folder link that is not followed, and a file link that is followed.
  - an unwritable output folder stops the batch:
    - exit 12, the first folder's finished file stays, byte equal, and no temporary file is left.
    - With `--threads 1` the first folder's runs (0 and 1) are done before the failing folder's first run (4) is
      admitted, so the result does not depend on timing.
    - Also an `-o` that is a file (12).
  - the `timings` exception (Q148): `table --kind timings` and `page --kind timings,word_cells`. The rows and steps
    match, the rest of the page JSON is equal, and the durations are not compared.
- `cli_writer`: two new cases with synthetic pages and no engine.
  - The pool over two files: one file's 20 pages in three slices, then the other's 12, in runs of 8 posted
    shuffled into slow sinks. Both files come out in page order, at most two runs are outstanding, and the batch
    ends.
  - A batch of three files that stops on a sink failing at its second write. One file is finished, one is half
    written. The pool fails and ignores later posts, the window is stopped, and `finish()` rethrows `WriteError`.
    The finished file stays, and no temporary or unfinished file is left.
- Parallel loop, once: `cli_writer` 100 times in the Release build and 100 times in a build that checks for data
  races, at 8 at a time; then 100 times in a build that checks memory use (no use of freed memory, no undefined
  behaviour). No failure, and no report from either check.
- ctest: 17 of 17 passed, run serially.
- pre-commit: all hooks passed.
- Strict warnings (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow`): none on the CLI or the writer test.
- Not run: the full pytest suite, which runs at the step's gate (L40).

### The measurement

The sample is `tests/data/cases` (18 files) and the first 32 files of `tests/data/regression` in name order: 50 files,
153 MB, 886 pages. It includes a 90 MB one-page file (`case_10.pdf`) and the 115-page `case_19.pdf`.

- The machine is an arm64 Mac with 16 cores. A Spotlight indexer used about two cores during the run.
- The batch is `docling-pdf <cmd> <sample> -o <out>`. The loop is one `docling-pdf <cmd> <file> -o …` per file.
- Both use the defaults: 4 parser threads. The batch adds 4 writer threads and one loader thread; a single-file run
  has 4 writer threads too.
- The peak memory is the batch's maximum resident set size, and for the loop the largest of its runs.
- Wall time is for all 50 files.
- The loop's output equals the batch's for both commands (`diff -r`).

| Command | Batch: time | Batch: peak memory | Loop: time | Loop: peak memory |
|---|---|---|---|---|
| `text` | 9.4 s | 971 MiB | 12.6 s | 572 MiB |
| `render` | 11.6 s | 1,209 MiB | 18.1 s | 578 MiB |

- **Time.** The batch is 25 % faster for `text` and 36 % faster for `render`.
- **Memory.** The batch's peak is about twice the largest single run's.
  - The largest single run is `case_10.pdf` on its own (571 MiB).
  - In the batch, the other parser's group is loaded and two runs of pages are held, on top of that file.
  - Without `case_10.pdf` the batch's `text` peak was 627 MiB. With `--threads 1` (groups and runs of 64 pages)
    it was 353 MiB.
- **The byte bound.** With a 256 MiB bound the batch peaks were 1,045 MiB (`text`) and 1,398 MiB (`render`).
  - That is little more than at 64 MiB, because the largest file and the runs set the peak, not the bound.
  - 64 MiB was kept as the lower risk: a group of many middle-sized files cannot hold 256 MiB of documents.
- **Single-file `render`.** On `case_19.pdf` with `--threads 8` it now takes 0.77 s with a peak of 204 MB. A2a
  measured 1.4 s and 441 MB, when PNG compression ran on the reading thread. With `--threads 1`: 4.9 s and 88 MB
  (one writer), as before.

### Deviations and choices, with reasons

1. **A group closes after the file that reaches a bound,** not before it. A file's page count is known only after
   it is loaded on a parser, and moving it to the other parser would mean loading it again.
   - A group past the page bound runs in slices of 64 × threads pages, so every run stays within §1.7's bound and
     at most two runs are outstanding (rev 4.1).
   - So a file larger than the page bound is sliced on one parser, as §2.6 says, but it can share its first slice
     with the smaller files loaded before it.
   - The byte bound is checked before the load, so a file larger than 64 MiB always starts its own group.
2. **The byte bound is 64 MiB,** set from the measurement above.
3. **The writer count is `min(cores − threads, threads)`, at least 1.** §2.6 asks for "at most `--threads`" and a
   budget against the machine. Only one count was measured (4 writers beside 4 parser threads).
4. **Output paths that differ only by ASCII case count as one.** On a case-insensitive file system (the macOS and
   Windows defaults), `a/Report.pdf` and `b/report.pdf` would write one file. On a case-sensitive one this refuses a
   batch that could have run.
5. **Two folder arguments with the same name are refused outright,** even when none of their files would collide.
   §2.6 names "two folders of the same name" as a case of one output path.
6. **A failure of the batch itself is ranked with its input.** That is the file that could not be written, or the
   first file of the run that failed. The exit status is the first failure's in input order (Q140), so a stopped
   batch can exit with an earlier file's category, for example 2, rather than 12. The message for the stop is
   always printed.
7. **In a batch, a file that selects no page (a PDF with no pages) is `invalid_argument` and skipped,** as §2.6 says.
   The single-file command writes the header only (A1). That is the only case where a batch writes no file and the
   single-file command writes one.
8. **`--recursive` with file arguments is accepted and does nothing.**
9. **Messages in a batch end with `(<path>)` or `(<path>, page N)`,** so "reported with its path" (§2.6) keeps
   §1.8's one-line form.

### Output differences for the owner

None. Every batch output tested equals the single-file output byte for byte, apart from the `timings` durations
(Q148). This holds for the five commands, the 50-file sample (`text` and `render`), and the sliced and multi-group
batches.

### Backlog candidates

- **Introduced (known limits, not bugs):**
  - the batch's peak memory is about twice the largest single run's on the sample (see the measurement). It is
    bounded by the two runs and the two parsers' groups. If that is too much, smaller bounds or one parser are the
    levers.
  - when a batch stops, `render` pages already written stay. Each is a complete file, and §1.7 renames each on its
    own.
  - a folder that cannot be read during the walk (for example a sub-folder without permission) stops the batch with
    `io` before anything is written, rather than being skipped.
- **Pre-existing:** the `dpdf-write-row.pdf` collision of `c_consumer`, `c_consumer_comma_locale` and
  `sdk_conformance` under `ctest -j` (A2a). ctest was run serially.
- **Upstream:** none found.

## Hand-over to B

- **Build:** `/tmp/cli/a1/build` (A1's configure; `make -j10 docling-pdf cli_writer`), package copy `/tmp/cli/a1/pkg`
  (`/tmp/cli/a1/pkg.sh <repo>`). The in-tree `docling_pdf/` is unchanged.
- **Edits are not batched** (§2.6), so B uses none of the batch's parts.
  - Parse the command line with `CommandLine(command, summary, "IN")`, plus `add_source`, `add_global` and the
    edit's own options.
  - Take the input with `single_input(r)`, and the password with `get_password(r, "password")`.
    `get_password(r, name)` reads any `--<name>` / `--<name>-file` pair, so it serves the `append` sources' options
    too (§2.2).
  - Do not call `get_read(r, true)`: its second argument switches the batch on.
  - Add the edit to `commands[]` and to `print_usage`.
- **Outputs:**
  - `refuse_output_over_inputs(output, inputs)` checks the output against the input and every `append` source
    (20), before anything is opened.
  - An edit writes through the API's `write_to_path`, which is atomic (§11 *Writing to a path*). `--in-place` is
    that call on the input. `open_output("-")` and `StdoutSink` are there if an edit ever writes to stdout. The
    writer pool and `PageOrderWriter` are not needed.
- **Errors:**
  - throw `dp::Error` subclasses. `run()` reports one line and returns `status_of(e)`.
  - a CLI write failure is `dp::WriteError` (12).
  - `report(e, page, image, file)` adds `(file, page N)` if a message ever needs a path.
- **Selections:** `remove-page` uses `parse_selection` and `expand_selection` (given order, repeats kept), and
  `append` uses them for a source's `--pages`. `read_pages` (sorted, de-duplicated) is for the reads.
- **Tests:** `tests/test_unit_cli.py`. The helpers `cli(...)`, `folder_of(...)` and `no_temporary_files(...)` are
  there to reuse. Edits compare by page count and the conformance rows' `digest` (§5).

## B

### What was built

- **A selection of no page fails alike in both routes (L287).** The single-file page reads (`text`, `table`, `page`,
  `geometry`, `render`, `images`) now fail a PDF without pages with `invalid_argument` (20), "no page is selected",
  before any output is opened, as the batch does (§2.6). Before, they wrote the header only and exited 0. `info` is
  not a page read and still prints `page_count` 0. Committed on its own.
- **The edits (§2.2, Q137, Q144)** on the SDK's `PdfEditor`, each with the Editor group (`--strict`,
  `--no-preserve-page-labels`), the Output group (`--no-compress-streams`, `--object-streams`, `--linearize`; the
  editor's `set_output_options` is called only when one of them is given, so the API's defaults stay otherwise),
  the Source and Global groups:
  - `append IN SOURCE [source options] …`: opens `IN` as the editor (Q142, C9) and calls `append` once per source in
    the given order. The source options (`--pages`, `--password`, `--password-file`, `--before-page-no`,
    `--no-import-outline`, `--outline-item`) are split from the command line by hand (`split_append`) before cxxopts
    reads each part: each belongs to the nearest source before it; before the first source only `--password` /
    `--password-file` may appear (they open `IN`), any other is refused (20); one given twice for a source is
    refused (20). The command-wide options may appear anywhere; which of them take a value is read from the cxxopts
    option list, so a value such as `-o out.pdf` is never taken for a source. `--` ends the options. A source's
    `--pages` is `page_nos` in the given order, repeats kept (`expand_selection` on the source's page count); a page
    past a source is the API's `invalid_edit` (10). Every source option's syntax is checked before any file is
    opened.
  - `remove-page IN (--pages SEL | --keep SEL)`: exactly one of the two (20 otherwise), `--clean`,
    `--no-detach-references`. The pages are sorted and de-duplicated and removed from the highest down; a selection
    that removes every page is refused (20; the API itself allows it); with `--pages` a page past the document is the
    API's refusal (20, before anything is removed, since the highest goes first); with `--keep` it is refused by the
    CLI with the reads' message (20), since no API call names it.
  - `remove-encryption IN`: `remove_encryption()`, the input opened by its `--password`.
  - **Encrypted input (Q144, C11):** `append` and `remove-page` open the editor, then refuse an input whose
    `info().encryption().encrypted` is set (20; the message names `remove-encryption`). This also catches a file
    with an empty user password, which opens without `--password`. A wrong or missing password is the API's
    `password` (1). An encrypted `append` *source* is accepted with its own `--password`, as §2.2 says.
- **The output rules (§1.7, Q142).** An edit writes exactly one of `-o OUT` and `--in-place` (20 otherwise; `-o -`
  is refused, an edit writes a file). `-o` is refused when it is the input or any `append` source, by real path and
  by file identity, so also through a symbolic or hard link (A1's `refuse_output_over_inputs`), before any file is
  opened. The file is written by `write_to_path` (a temporary file in the target's folder, then a rename), so a
  failed edit leaves the target as it was and no input changes unless `--in-place` is given. `--in-place` through a
  link replaces the file the link names; the link stays a link (`write_to_path` follows it).
- `--help`: the top-level usage lists the three edits; every command's `--help` says "Experimental in v1" (A1's
  text). `append --help` says where the source options go and that order matters.
- **README:** a section "Command-line tool (experimental)" after "PDF reading and editing": no stability promise in
  v1 (Q143), one example per command (each run once on the fixtures), the edits' output rule, the batch mode in two
  lines, the `--log-level fatal` default (Q149), and the `SegmentedPdfPage` map of the page JSON (Q145/C12), with
  the same rows as `page --help`, which already had the map (A2a). Nothing else in the README was changed (L209);
  it says only that the binary is the CMake target `docling-pdf`, no packaging (part C).

### Files

- `app/docling_pdf_cli.cpp`: the no-page check in `run_page_read`; `edit_command_line`, `get_edit_output`,
  `open_editor`, `write_edit`, `command_remove_encryption`, `command_remove_page`, `split_append`,
  `parse_append_source`, `append_options`, `command_append`; three entries in `commands[]` (the usage column widened).
- `tests/test_unit_cli.py`: `test_no_page_fails_alike` and the edit tests.
- `README.md`: the CLI section.

### Build and test

- A1's build folder `/tmp/cli/a1/build` and package copy `/tmp/cli/a1/pkg` are reused (`make -j10`). Scratch files
  are in `/tmp/cli/b`. The in-tree `docling_pdf/` was not touched.
- pytest with `DOCLING_PDF_CLI=/tmp/cli/a1/build/docling-pdf`, `DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources`
  and `PYTHONPATH=/tmp/cli/a1/pkg`, `--import-mode=append tests/test_unit_cli.py`; `ctest -j1`; pre-commit.

### Counts

- pytest `tests/test_unit_cli.py`: 174 passed (A2b's 159 plus 15). The new tests:
  - `test_no_page_fails_alike`: a PDF without pages (written by the Python editor) is 20 for `text`, `geometry`,
    `page` and `table`, alone (no output file) and in a batch beside `pages.pdf` (only `pages`' output written);
    `render` and `images` alike, no output folder made.
  - `test_edit` (8 cases): each edit's output by page count and the conformance rows' digest (FNV-1a 64 of the
    bytes without the trailer's `/ID`, written with `--no-compress-streams --object-streams disable`, as
    `tests/conformance/editor4f.tsv` and `test_unit_native_conformance.py` do) against the Python editor on the same
    input with the same calls: `append` of one source; `append` of three sources with `--pages 2,1,1`,
    `--outline-item` (non-ASCII), `--before-page-no`, `--pages 2-` and `--no-import-outline`; `append` of an
    encrypted source with its `--password` and `--no-preserve-page-labels`; `remove-page --pages 4,2,4`,
    `--keep 2-3 --clean`, `--pages 1 --no-detach-references` (a file with links); `remove-encryption` of an RC4
    and of an AES-256 file with a non-ASCII password (the output is not encrypted). No temporary file is left.
  - `test_edit_output_options`: without Output options the digest equals the Python editor's default output;
    `--linearize` writes a linearized file.
  - `test_edit_refusals`: 16 command lines that are 20 (no selection, both selections, every page in two spellings,
    `--keep` past the document, page 0, the API's page past the document, no source, three misplaced source options,
    a source option twice, a bad source selection, `--import-outline` with `--no-import-outline`, a bad
    `--object-streams`, `--strict` with `--no-strict`); no output, `-o -`, and `-o` with `--in-place` (20); a page
    past a source (10, the API's); a wrong or missing password for `IN` and a wrong one for a source (1). No output
    file and no temporary file is left.
  - `test_edit_encrypted_input_refused`: `append` and `remove-page` refuse `encrypted.pdf` opened by its password and
    a file with an empty user password (20, the message names `remove-encryption` and echoes no password);
    `remove-encryption` then opens the way, and `append --in-place` on its output works.
  - `test_edit_output_is_input`: `-o` as the input, a symbolic link to it, a hard link to it and a `./` spelling, for
    the three edits; `-o` as an `append` source and a link to one; an input given through a link with `-o` its target.
    All 20, every file unchanged, no file added.
  - `test_edit_in_place`: without `--in-place` neither the input nor a source changes; an existing output file is
    replaced; `--in-place` replaces the input (equal to the `-o` output of the same edit) and not the source;
    `--in-place` through a link replaces the file it names and keeps the link; a failed `--in-place` edit leaves the
    input; `--` before a source named `-x.pdf`.
  - `test_edit_help`: the usage and each edit's `--help` say experimental.
- ctest: 17 of 17 passed, run serially (B124).
- pre-commit: all hooks passed.
- Strict warnings (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow`): none on the CLI.
- Not run: the full pytest suite (the step's gate, L40).

### Deviations and choices, with reasons

- **`-o -` is refused for an edit** (20). §1.7 makes `-` stdout for "commands that print", and the edits are not
  among them; writing a PDF to stdout was not asked for. It is a small addition later (`to_bytes` into A1's
  `StdoutSink`) if wanted.
- **`--keep` past the document is the CLI's refusal** (20, the reads' message): no API call takes the kept pages, so
  nothing else could refuse it; `--pages` past the document stays the API's.
- **The encrypted-input check is made after the editor is opened** (with the input's password, if given): whether
  a file is encrypted is known only then. So it is not "before any file is opened", unlike the syntax checks (§1.8);
  it still comes before any edit or write.
- **Sources are not refused when they equal `IN`**, also with `--in-place` (`append a.pdf a.pdf --in-place`): reading
  a file twice is no harm, and `write_to_path` replaces the input only at the end. Whether the rename over a file the
  library has opened works on Windows is a check for the VM (below).
- **The Output options are set only when one is given** (the API's defaults otherwise, §1.2); then all three are
  passed, the ones not given at the API's defaults.
- **`remove-encryption` on an unencrypted input** writes a copy (the API accepts it); no CLI refusal was added,
  §1.9's list has none.

### Output differences for the owner

None: every edit's digest equals the Python editor's on the same input and calls.

### Backlog candidates

- (pre-existing, minor) The `SegmentedPdfPage` map is held twice, in `page --help` and in the README; nothing tests
  that they agree. A test could compare them if the map changes again.
- (introduced, minor) `split_append` decides which command-wide options take a value from cxxopts' option list; an
  abbreviated long option (cxxopts has none) or a future option with an optional value would need the same care.

## Hand-over to C and the gate

- **Build:** `/tmp/cli/a1/build` (A1's configure; `make -j10 docling-pdf cli_writer`), package copy
  `/tmp/cli/a1/pkg` (`/tmp/cli/a1/pkg.sh <repo>`). Rebuild both if `/tmp` was wiped. The in-tree `docling_pdf/` is
  unchanged.
- **The CLI's full test set:**
  - `tests/test_unit_cli.py` (174 tests): `DOCLING_PDF_CLI=<binary> DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources
    PYTHONPATH=<package copy> pytest --import-mode=append tests/test_unit_cli.py`. Without `DOCLING_PDF_CLI` (or
    `docling-pdf` on `PATH`) the module is skipped, so part C's packaged binary must be on `PATH` or named there in
    the gate's run. Several tests make symbolic and hard links (on Windows symbolic links need the privilege or
    developer mode); the batch tests use pypdf.
  - ctest `cli_version`, `cli_text`, `cli_writer`, run serially (B124).
- **What the Windows VM run must cover** (the Windows code is compiled only there):
  - `wmain`: a non-ASCII input path and a non-ASCII password argument reach the library as UTF-8 (`text` on a copy
    of a fixture under a non-ASCII name; `remove-encryption password_aes256.pdf --password ﬁx`); a non-ASCII
    `--outline-item`.
  - binary stdout: `text` and `table` on stdout keep `\n` (no `\r\n`) and the form feed; `page` JSON lines likewise.
  - the edits' rename over an existing file: `-o` over an existing output, `--in-place` over the input the editor
    opened (also `append a.pdf a.pdf --in-place`), and a refused edit leaving the target and no temporary file;
    `render` and `images` replacing existing page files.
  - the output-is-input check by file identity (volume and file index) through a hard link and a symbolic link.

## C

Part C packages the CLI as Q147 was answered (L284): a native install and the wheel. The Windows work stopped
part-way on the owner's decision (L293); what was deferred is listed below.

### What was built

- **Native install** (`1d52bc4`). In a build without Python, `cmake --install` writes `pdf_resources` beside the
  installed library (`lib/`, and `bin/` on Windows where the DLL goes), and `docling-pdf` into `bin/` with the run
  path `@loader_path/../lib` / `$ORIGIN/../lib`. So the installed CLI finds the library and its resources with
  `DOCLING_PDF_RESOURCES` unset, also after the prefix is moved. `src/resources.h` is unchanged. Two ctests check
  it (only in a build without Python, where the install rules exist): `cli_install` installs the build into
  `<build>/cli_install` (a fixture), and `cli_installed_text` runs the installed binary's `text` with
  `DOCLING_PDF_RESOURCES` empty.
- **Link fix for glibc before 2.34** (`1d52bc4`, needed for the wheel). The manylinux_2_28 wheel build failed to link
  `docling-pdf` (`pthread_create`, the writer pool's threads) and `run_scaling.exe` (`dladdr`, from loguru). The
  CLI and `cli_writer` now link `Threads::Threads`, and `run_scaling.exe` links `${CMAKE_DL_LIBS}`.
- **Wheel** (`6d9ae58`). The Python build installs `docling-pdf` into `docling_pdf/` beside the library, with the
  run path `@loader_path` / `$ORIGIN` (the same as `_native`). `package-data` lists `docling-pdf` and
  `docling-pdf.exe`, and `.gitignore` ignores both in-tree. `[project.scripts] docling-pdf =
  "docling_pdf._cli:main"`. `docling_pdf/_cli.py` is 17 lines: on POSIX it `os.execv`s the binary, and on Windows it
  runs it with `subprocess.call` on the same stdin/stdout/stderr, then `sys.exit`s with its status.
- **Windows DLL finder** (`6d9ae58`, **not compiled**, L293). MSVC links `/DELAYLOAD:docling_pdf.dll` with
  `delayimp`. At the start of `wmain`, before any `dpdf_*` call, the CLI runs
  `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS)` and then `AddDllDirectory` on its own folder and on
  `..\docling_pdf.libs` when that folder exists. This is the combination the probe ran.
- **Tests and README** (`6d9ae58`). `tests/test_unit_cli_entry_point.py` runs `docling_pdf._cli.main` in a
  subprocess. It checks `--version` against the package version, checks that `text` on `pages.pdf` equals the
  binary's own output, and checks that a missing file's non-zero status passes through. It is skipped when the
  package holds no binary. The subprocess runs from the package's parent folder, so that `-c` imports the same
  package and not one in the current folder. The docstring of `tests/test_unit_cli.py` no longer says the binary is
  not in the wheel. The README's CLI section now says how to get the CLI: `pip install` puts it on `PATH`, the
  package binary can be called directly, and it gives the native-install command and layout.

### Files

`CMakeLists.txt`, `app/docling_pdf_cli.cpp` (`wmain`), `docling_pdf/_cli.py` (new), `pyproject.toml`, `.gitignore`,
`tests/test_unit_cli_entry_point.py` (new), `tests/test_unit_cli.py` (docstring), `README.md`.

### Results per platform

- **macOS arm64, native install** (build `/tmp/cli/c/native`, `-DDOCLING_PDF_BUILD_PYTHON=OFF
  -DDOCLING_PDF_BUILD_THREADED_TESTS=ON`, `cmake --install` into `/tmp/cli/c/prefix`):
  - Layout: `bin/docling-pdf`, `lib/libdocling_pdf.dylib`, `lib/pdf_resources/` and `include/`. The binary's only
    `LC_RPATH` is `@loader_path/../lib`.
  - With `DOCLING_PDF_RESOURCES` unset, `--version`, `text` and `info` work. After the prefix is moved, and through
    a symbolic link to `bin/docling-pdf` from another folder, they still work and `text` gives the same bytes.
  - With `pdf_resources` renamed away, the CLI exits 4 with `asset folder not found: <prefix>/lib/pdf_resources`.
  - ctest, run serially: 19 of 19 passed, including `cli_install` and `cli_installed_text`.
- **macOS arm64, wheel** (CPython 3.13, `uv build --wheel`, then `delocate-wheel --require-archs arm64` as the CI
  runs it):
  - In the zip the binary keeps mode `rwxr-xr-x`, and `entry_points.txt` holds the console script.
  - delocate treats the binary like `_native`. It rewrites `@rpath/libdocling_pdf.dylib` to
    `@loader_path/libdocling_pdf.dylib` and deletes the `@loader_path` rpath. It copies no `.dylibs`, and the
    signature stays valid.
  - The repaired wheel is 11.27 MB. The binary adds 0.85 MB raw, 0.29 MB compressed (L288).
  - In a fresh venv, with `DOCLING_PDF_RESOURCES` unset, the console script's `--version` and `text` work (form
    feeds kept), and a missing file's exit status 4 passes through.
  - `tests/test_unit_cli.py` with `tests/test_unit_cli_entry_point.py`, with `DOCLING_PDF_CLI` set to the package
    binary: 175 passed. `tests/test_unit_cli.py` through the console script on `PATH`: 174 passed.
- **Linux aarch64, wheel** (container `quay.io/pypa/manylinux_2_28_aarch64`, `docker run --memory 6g`, CPython 3.12,
  `pip wheel .`, then `auditwheel repair`):
  - The first build failed to link (see the link fix above); after the fix it builds.
  - The repaired wheel is tagged `manylinux_2_26_aarch64.manylinux_2_28_aarch64` and is 12.17 MB. The binary is
    0.49 MB compressed.
  - auditwheel grafts nothing (no `docling_pdf.libs`; `libz.so.1` is in the policy). It leaves the binary as it
    was: `RUNPATH $ORIGIN`, `NEEDED libdocling_pdf.so`.
  - In a fresh venv, with `DOCLING_PDF_RESOURCES` unset, the console script's `--version` and `text` and the
    package binary's `info` work.
  - `tests/test_unit_cli.py` with the entry point test, with `DOCLING_PDF_CLI` set to the binary: 174 passed,
    1 skipped. `tests/test_unit_cli.py` through the console script: 173 passed, 1 skipped. The skip is
    `test_batch_unwritable_output_stops`, which skips when run as root. The container and the image were removed
    afterwards.
- **A1's build** `/tmp/cli/a1/build` (Python ON) after both commits: ctest 17 of 17 passed, run serially. With the
  native build's binary and the in-tree package, `tests/test_unit_cli.py` 174 passed. pre-commit passed at both
  commits.
- **The hand-over list, on macOS**: `/tmp/cli/c/wincheck.py` is a scratch script, not committed, meant for the VM.
  On macOS, run on the native binary, all its checks pass:
  - non-ASCII input and output paths, non-ASCII `append` paths and `--outline-item`, the `ﬁx` password and a wrong
    password (1);
  - no `\r\n` on stdout for `text`, `table`, `page`, `geometry` and `info`, and the form feeds kept;
  - `-o` over an existing file, `--in-place` over the open input, `append x.pdf x.pdf --in-place`, a refused
    `--in-place` that leaves the input, and no temporary file left;
  - `render` and `images` run twice into the same folder;
  - `-o` refused through a symbolic link and through a hard link, and `--in-place` through a symbolic link
    keeping the link.

  This proves nothing about Windows.

### Windows: stopped, deferred to packaging and 5d (L293)

**Before the stop**, as SYSTEM through the VM's command runner (user-account behaviour is not covered), only
this ran:

- the sources went to the VM;
- one wheel build ran: VS 2022 Build Tools, ARM64, CPython 3.13, zlib-ng static, `pip wheel . --no-build-isolation`.
  It **failed in the library before the CLI was compiled**: `src/parse/page_item_sanitators/cells.h(1669)`, error
  C2513 at `const bool near = …`. `<windows.h>` defines `near` as an empty macro, and `src/capi/docling_pdf.cpp`
  includes it (through `src/resources.h`). The line came with `fe13378`, the port of upstream #503 and #516. This
  is pre-existing and not fixed here (a library change, and Windows work stopped); see the backlog.

Then the VM was cleaned: the work folder in the VM user's profile and `C:\Windows\Temp\cli-c` were removed (checked
gone). The VM was left running.

**Deferred**, item by item. None of these was compiled or run on Windows:

1. The CLI's Windows build: `wmain`, `_setmode` binary stdout, the delay-load link (`/DELAYLOAD`, `delayimp`) and
   the DLL finder. This needs the `near` fix first.
2. `wmain`: a non-ASCII input path, a non-ASCII password (`remove-encryption password_aes256.pdf --password ﬁx`) and
   a non-ASCII `--outline-item` reach the library as UTF-8.
3. Binary stdout: `text`, `table` and `page` on stdout keep `\n` (no `\r\n`) and the form feed.
4. The edits' rename over an existing file: `-o` over an existing output; `--in-place` over the input the editor has
   open, also `append a.pdf a.pdf --in-place`; a refused edit leaving the target and no temporary file; `render`
   and `images` replacing existing page files.
5. The output-is-input check by file identity (volume and file index) through a hard link and a symbolic link.
6. The delvewheel-repaired wheel (`delvewheel repair --ignore-existing --with-mangle`, as the CI runs it):
   whether delvewheel leaves `docling-pdf.exe` alone. Then whether it starts from the wheel layout, with its own
   folder and the renamed runtime in `docling_pdf.libs`, both called directly and through `Scripts\docling-pdf.exe`.
   Then `tests/test_unit_cli.py` and `tests/test_unit_cli_entry_point.py` against both.
7. A machine without the Visual C++ runtime (probe). The exe itself imports `MSVCP140`/`VCRUNTIME140`, which load
   before `wmain`, and delvewheel vendors only the DLL's renamed `MSVCP140`. The finder's
   `LOAD_LIBRARY_SEARCH_DEFAULT_DIRS` also drops `PATH` from the delay-loaded DLL's search.
8. The native install on Windows: `bin\docling-pdf.exe`, `bin\docling_pdf.dll` and `bin\pdf_resources\`, and the
   ctests `cli_install` and `cli_installed_text` (with `${CMAKE_EXECUTABLE_SUFFIX}` and `--config $<CONFIG>`).
9. The console script on Windows: the exit status passes through; Ctrl+C.

### Deviations and choices, with reasons

- **The link fix is outside the CLI's own code.** `run_scaling.exe`'s missing `dl` is older than the CLI step
  (`928a236`), but it blocked the manylinux wheel build, so it was fixed (L42: it blocks). The CLI's missing
  `Threads` came in with A2b's writer pool. Both are link lines only, with no library change. The CI's Linux wheels
  at the previous HEAD would have failed the same way.
- **The native-install check is a ctest, not a manual check.** It is six lines, and it guards the `pdf_resources`
  rule, which nothing else exercises. It exists only in builds without Python, so A1's build (Python ON) does not
  run it.
- **The entry point test is its own module.** `tests/test_unit_cli.py` is skipped as a whole without a binary, and
  this test must run whenever the package holds one.
- **The finder also adds its own folder**, although `LOAD_LIBRARY_SEARCH_DEFAULT_DIRS` already includes the
  application folder. It is one line, and it keeps the exact combination the probe ran.
- **The in-tree `docling_pdf/` was rebuilt.** The `pyproject.toml` change made `uv run` (for ruff and pre-commit)
  re-sync the editable project. That rebuilt `_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` from the
  current sources and installed `docling_pdf/docling-pdf`, which is now ignored by git. The fresh build was kept,
  since it matches the `.venv`'s new `docling-pdf` console script. The previous two files are in
  `/tmp/cli/c/intree-backup`.
- **Windows** stopped by L293; see above.

### Backlog candidates

- (pre-existing, **blocks every MSVC build of the library**) `cells.h:1669` names a variable `near`, which
  `<windows.h>` defines as a macro. The fix is a rename. It came with `fe13378` (an upstream port), so it is
  probably upstream's too.
- (pre-existing, minor) The Linux `libdocling_pdf.so` keeps a `RUNPATH` to the build's `externals/lib`, an absolute
  build path. auditwheel leaves it alone, since every dependency is found. It is harmless but leaks the build
  folder's name into the wheel.
- (introduced, minor) The console script gives a Python traceback in two cases: when the package has no binary (a
  `FileNotFoundError`), and on Windows when Ctrl+C reaches Python as well (`KeyboardInterrupt`).
- (introduced, minor, unverified) If the delay-loaded DLL is not found, the process ends with `0xC06D007E` and no
  message of ours.
- (introduced, minor) In a dev venv whose console script exists but whose package has no binary (an editable build
  from before this change), `tests/test_unit_cli.py` finds `docling-pdf` on `PATH`, so it does not skip, and it
  fails. Rebuilding the package fixes it.

## Hand-over to the gate

- **Builds:**
  - `/tmp/cli/c/native`: no Python, threaded tests, ctest 19, including the native-install tests.
  - `/tmp/cli/a1/build`: Python ON, ctest 17.
  - `/tmp/cli/c/repaired-mac`: the delocated macOS wheel (cp313).
  - `/tmp/cli/c/venv-mac`: a venv with that wheel, pytest, pytest-xdist, pypdf and huggingface-hub.
  - `/tmp/cli/c/linux/repaired`: the auditwheel-repaired Linux aarch64 wheel (cp312).
  - The in-tree `docling_pdf/` holds a fresh build that includes the binary (see Deviations).
- **Still to run:**
  - the full pytest suite (L40);
  - the CLI tests: `DOCLING_PDF_CLI=<binary>`, or the console script on `PATH`, plus
    `tests/test_unit_cli_entry_point.py`;
  - ctest serially (B124).
  - Note: the first `uv run` after this change re-syncs the project, which rebuilds it (about 3 minutes).
- **Not for the gate (L293):** every Windows item above goes to the packaging steps and 5d. Tell the external review
  that the Windows code (`wmain`, binary stdout, the delay-load and DLL finder, and `_cli.py`'s Windows branch) has
  not been compiled or run.

## Gate

macOS arm64, Apple clang, the in-tree `.venv` (CPython 3.15). HEAD at the start: `61a63ca`. Scratch and logs in
`/tmp/cli/gate/`. Each check ran once (L40), nothing beside the suite.

### The `near` fix (L294)

`a1d93f9` renames the local `near` in `src/parse/page_item_sanitators/cells.h` (the line-run merge of #503/#516) to
`close_enough`. `<windows.h>` defines `near` and `far` as empty macros. A grep of `src/` and `app/` for `near` or
`far` used as a name found no other one (the rest are comments and log strings). The rename changes no code: the
rebuilt binaries have the same sizes.

- Rebuilt after the fix: the in-tree `docling_pdf/` (`BUILD_THREADS=10 UV_NO_SYNC=1 uv run python local_build.py`,
  which installs `_native`, `libdocling_pdf.dylib` and `docling-pdf` into `docling_pdf/`), `/tmp/cli/c/native` and
  `/tmp/cli/a1/build` (`cmake --build … -j10`). No warning from `src/`.
- Tests on the fix: the text-cell and right-to-left run tests (`test_regression_cell_contraction`,
  `test_unit_actual_text`, `_invisible_text_cells`, `_rotated_cell_contraction`, `_rtl_digits`, `_rtl_line_runs`,
  `_rtl_logical_order`, `_zero_width_glyphs`, `_zero_width_non_joiner`): 75 passed. The parse regression ran in the
  suite below.
- **Windows was not built** (L293), so the fix is not proven on MSVC; it goes with the Windows checks to the
  packaging steps and 5d.

### Results, against the upstream port's gate (`8e2a0d1`)

| Check | Result | Baseline | Change |
|---|---|---|---|
| `UV_NO_SYNC=1 DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources uv run pytest tests -p no:cacheprovider -q -rfEs --junitxml=…` (the console script `docling-pdf` on `PATH` through `uv run`, so the CLI tests ran) | **3,008 passed / 69 failed / 30 skipped**, 10 min 32 s, at `a1d93f9` | 2,897 / 2 / 30 | +178 tests; 67 new failures, below |
| the same, after the two test fixes below (not rerun in full; derived, and the touched modules rerun) | **3,075 passed / 2 failed / 30 skipped** | 2,897 / 2 / 30 | +178 passed |
| ctest, serial, `/tmp/cli/c/native` (no Python, threaded tests) | **19/19** (with `cli_install`, `cli_installed_text`) | 19/19 (C) | — |
| ctest, serial, `/tmp/cli/a1/build` (Python ON) | **17/17** | 17/17 (C) | — |
| C runner, comma-locale C runner, C++ runner (in ctest) | **1,289 rows, 0 failures** each (C++ "+ closed") | 1,289 | — |
| `UV_NO_SYNC=1 uv run pre-commit run --all-files` (after the last commit) | all hooks pass, no file changed | pass | — |
| `cargo test` | not run: `git diff --stat f196216..HEAD -- rust/` is empty | 30 | — |

**The +178 tests:** `test_unit_cli.py` 174 and `test_unit_cli_entry_point.py` 1 (this step), and 3 from the upstream
port's review fix-ups after its gate (`365364f`: one conformance test, 1,318 with the 26 skipped rows; `5458838` and
`d175b42`: `test_unit_text_visibility_cost.py`, 2).

**The 2 failures** are the known launcher-cache tests in `test_unit_performance_report.py` (`[compatible-…]`,
`[after-sync-…]`), as at every gate since 5c part 3: pre-existing (environment).

**The 30 skips** are the baseline's: 26 C/C++-only conformance rows, the opt-in editor parity corpus run, the Arabic
fallback-face case, the Linux ACL test (`setfacl`) and the `/proc` VmRSS test. No CLI test skipped.

### Failures the CLI step introduced, both fixed in its tests

1. **67 failures in `test_unit_cli.py`** (56 `test_table`, 8 `test_page`, 3 `test_info`): `TypeError:
   docling_pdf._native.CellIterator: no constructor defined!`. The helper `columns()` calls every public name of a
   table's class. nanobind's `make_iterator` adds the iterator class (`CellIterator`, …) to the table class the first
   time a table of that kind is iterated in the process. So the module passed alone (as in parts A1 to C) and failed
   in the full suite, after earlier modules had iterated tables. Fix `93ea365`: `columns()` skips names that are
   classes. Check: `tests/test_unit_[a-c]*.py` (suite order) 48 failed before the fix, 326 passed after; then
   `tests/test_regression_*.py tests/test_unit_[a-c]*.py` (the full suite's order up to the CLI module): 485 passed,
   1 skipped, 1 failed, the next item.
2. **`test_edit_in_place`, flaky** (in that rerun only): it compared the bytes of an `append` written with `-o` and
   the same `append` written `--in-place`. qpdf seeds the trailer's `/ID` with the current time in seconds, so the two
   differ when the runs straddle a second. Fix `1e6ef18`: compare them with the module's `digest()`, which drops the
   `/ID`, as the edit conformance tests do. Check: two `append`s 1.2 s apart differ in bytes and have equal digests;
   `test_unit_cli.py` with `test_unit_cli_entry_point.py`: 175 passed; pre-commit passed.

Neither is a product bug. No library or CLI code changed besides the rename.

### Not run

- **Windows** (L293): no MSVC build, so neither the `near` fix nor the CLI's Windows code (`wmain`, binary stdout, the
  delay-load and DLL finder, `_cli.py`'s Windows branch) was compiled or run. The list in "Windows: stopped" above
  goes to the packaging steps and 5d.
- Linux: part C's manylinux wheel run is the only one; not rerun at the gate (the fixes since are a rename and two
  test changes).
- The full suite was not rerun after the test fixes (L40); the modules they touch were, in the suite's order.
- `cargo test` (no Rust change), the timing benchmark (not beside the suite), the route matrix and the bindgen drift
  check (no render, header or binding change in this step).

### Backlog candidate (L42: not fixed)

- (pre-existing, minor) Every edit's output gets a time-seeded `/ID`, so the same edit run twice is not
  byte-identical unless the runs fall in the same second. A deterministic `/ID` (qpdf's `setDeterministicID`) would
  make CLI and editor outputs reproducible; this is a product choice for the owner.

## Fix-up after the external review

The review `cli-external-review-codex.md` (REQUEST CHANGES) was validated in `cli-external-review-validation.md`
(L297). Applied: findings 1–8 and README findings (a) and (d), all introduced. Not applied: 9 (wrong: `windows-vm` is
the prescribed placeholder), (b) (pre-existing library wording, B128) and (c) (by design, L284). Two commits.

**Output paths (findings 1, 2, 4, a).**
- `render` and `images` fold letter case in the `-o DIR` preflight. Each page file is then checked against the input
  by the file system's own lookup (`write_file` takes the input), so a link in another case or Unicode form cannot
  replace the input. Before, `render report.pdf -o out` with a link `out/REPORT-1.png -> report.pdf` overwrote the
  PDF with exit 0.
- `FileSink::commit` refuses a second output of one command onto one file (status 20). The set it checks holds
  canonical paths, and the canonical path of an existing file is its on-disk spelling, so links, Unicode case and
  NFC/NFD forms all count. Before, two inputs `ä.pdf` in NFC and NFD lost one output with exit 0. The set is
  process-wide, which is enough for one command per process.
- An existing `-o` target that is not a regular file (a FIFO, `/dev/null`) is refused with status 20 and a message
  naming `-o -` (host decision). Before, the rename replaced it; as root it would have replaced `/dev/null`.
- The temporary name comes from `std::random_device` for each file instead of a seeded `mt19937_64`, whose names can
  be predicted after 312 have been seen.

**The rest (findings 3, 5, 6, 7, 8, d).**
- 3: `WriterPool::stop()` drops the queued tasks, joins, and rethrows the first task's exception. When the reader
  stops on a failed pool, the batch calls it, so a writer exception that is not a `dp::Error` (out of memory) is
  ranked and reported. Before, it was lost and the batch could exit 0.
- 5: if a writer thread cannot start, the pool joins the threads already started and rethrows (status 25), instead of
  calling `std::terminate`.
- 6: `--scale`, `--min-visible-clip-extent`, `--min-stroke-width` and `--font-similarity-cutoff` are read whole and
  locale-free with `number_list` (`0.1oops` and `1,5` are now 20).
- 7: the edits' Output options are parsed in `get_edit_output`, before the input is opened (status 20, not `io` or
  `password`). `set_output_options` is still applied after the edit.
- 8: `report()` escapes `\n`, `\r`, `\t` and other control bytes (`\xNN`), so a message stays one line. Backslashes
  are kept, so Windows paths stay readable.
- (d): `table --fields` accepts `page_number`. It is always the first column, so naming it changes nothing.

**Tests.**
- `test_render_refusals`: case and Unicode-form links, single file and batch.
- `test_batch_one_output_path_refused`: planted links; NFC and NFD names.
- New `test_output_not_a_regular_file`: a FIFO and `/dev/null`.
- `test_syntax_errors`: numbers; edit options on a missing or locked input.
- New `test_message_is_one_line`.
- `test_table_nan_and_fields`: `page_number`.
- `cli_writer`: a second write onto one file; an output that is the input; `stop()` rethrows a non-`dp::Error`.

All the new pytest cases fail on the binary before the fix-up. 4 and 5 were checked by reading.

**Verification (L40).**
- Build `/tmp/cli/a1/build` (`make docling-pdf cli_writer`), no warning.
- `tests/test_unit_cli.py` with `test_unit_cli_entry_point.py`: 176 passed, 1 skipped (the entry-point test, which
  needs the binary in the package copy).
- `cli_writer`: 100 runs, 10 in parallel, no failure.
- ctest serial: 17/17.
- pre-commit: green.
- The full suite was not rerun.

## Second fix-up (the fix-up check)

The read-only check `cli-fixup-check-codex.md` (REQUEST CHANGES, 3 findings) was validated against `c481485`, with
a rebuilt binary on macOS (case-insensitive file system) and, for the letter-case cases, a case-sensitive APFS disk
image as a stand-in for Linux. One commit.

| Finding | Class | Introduced by | Reproduced on `c481485` |
|---|---|---|---|
| 1: batch `render` replaces another input | LEGITIMATE (data loss) | the CLI step; the fix-up closed it only for a file's own input | `render d1/ä.pdf d2/victim.pdf --pages 1 -o out`, with a link `out/Ä-1.png -> ../d2/victim.pdf`: exit 0, `victim.pdf` became a PNG |
| 2: `--fields page_number` writes broken rows | LEGITIMATE | the fix-up | `{"page_number":1,}` (not JSON); TSV `page_number`, then `1\t` (two columns) |
| 3: edits refuse a non-regular `-o` with 12 | LEGITIMATE-MINOR | the CLI step (B); the library's refusal is older | `append`, `remove-page`, `remove-encryption -o /dev/null` or a FIFO: 12, the FIFO stays |

**1.** Batch page-order files (`text`, `table`, `page`, `geometry`) were already safe: their preflight checks each
actual output path against the whole batch by the file system's lookup (`out/ä.txt` linked to another input was
refused, 20). Single-file outputs have one input, so `write_file`'s check is complete. Only batch `render` was open:
its write checked only its own input, and its preflight matched the folder's names to the stems by an ASCII fold.
Fixed:
- each batch page file is checked against every input (the batch's `InputIndex`) before it is written;
- both preflights (`output_folder` for one file, `batch_inputs` for a batch) now ask the file system instead of
  folding names: a file in the output folder is refused if it is an input and `<stem>-<digit>...` of an input there
  names it (`output_name_of`). So they fold non-ASCII case and Unicode forms exactly where the file system does, and
  not at all where it does not.
- The last point also fixes a fix-up defect the check missed: on a case-sensitive file system the ASCII fold refused
  `render case.pdf` with an unrelated link `CASE-2.png -> case.pdf` (20), and `test_render_refusals` expects 0 there,
  so it failed on the case-sensitive image (and would on Linux) with `c481485`.
- With the preflight switched off, the write-time check alone refused the reproduction (20, `victim.pdf` unchanged).

**2.** `put_page_rows` writes the separator after `page_number` only when another column follows.

**3.** Aligned: it is three lines and the same user error then has one status. `get_edit_output` refuses an existing
`-o` that is not a regular file (a FIFO, a device, a folder) with 20, before the editor opens. The message is
`the output X is not a regular file`, without the reads' `-o -` hint, since the edits refuse `-o -` (L289).
`--in-place` is unchanged (its target is the input, which must load as a PDF).

**Tests** (each fails on `c481485` and passes after):
- `test_render_refusals`: a batch of `d1/<stem>.pdf` and `d2/victim.pdf` with a link `<STEM>-1.png -> victim.pdf`,
  ASCII and non-ASCII case: both PDFs unchanged (20 where the file system folds, else 0).
- `test_table_nan_and_fields`: `--fields page_number`, single file and batch, TSV and JSONL: every TSV row has one
  column and every JSON line parses to `{"page_number": N}`.
- `test_output_not_a_regular_file`: the three edits with a FIFO and `/dev/null`: 20 and the new message; the FIFO stays.

**Verification (L40).**
- Build `/tmp/cli/a1/build`, no warning. `output.h` and the writer pool were not touched, so no `cli_writer` loop.
- `tests/test_unit_cli.py` with `test_unit_cli_entry_point.py`: 177 passed; `tests/test_unit_cli.py` on the
  case-sensitive image: 176 passed.
- ctest serial: 17/17. pre-commit: green.
- The in-tree `docling_pdf/` binaries rebuilt from this commit with `local_build.py`. The full suite was not rerun.
