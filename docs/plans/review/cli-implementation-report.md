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
