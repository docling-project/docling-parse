# Step 4f.5 implementation report: the Rust crate for 4f.1–4f.3

Inputs: `LEDGER.md` L116 (1) (4f.5 = scoping's 4f.4: Rust), L117 (3) (the Rust runner reads `editor4f.tsv`), L110–L122,
L99–L108 (L106: 4e.4's Rust editor, D1, D2), L40, L42, L60, L63, L70; `review/step4e4-implementation-report.md` (how the
crates are built and checked), the 4f.1–4f.4 reports (the C surface, the Python shapes); `include/docling_pdf.h`,
`include/docling_pdf.hpp` (the C++ names and shapes Rust mirrors), `tests/cpp/test_sdk_conformance.cpp` (the runner
Rust follows). Base `f420f8e` (branch `main`, tree clean). Route: macOS arm64, Homebrew rustup toolchains 1.100.1 and
1.75.0; one short `ubuntu:noble` arm64 container for bindgen only (removed). **MSVC, Linux: not verified in 4f.5.**

**Verdict: done.** The Rust crate binds every C addition of 4f.1–4f.3. The bindings are regenerated with the pinned
generator: **197 `dpdf_*` functions**, equal to the header's 197 `DPDF_API` declarations and to the 197 symbols
`libdocling_pdf.dylib` exports (sorted name lists identical); the 4e.4 header regenerates the committed 4e.4 bindings
byte for byte. The Rust runner reads `editor4f.tsv` after the other three files: **all 1018 rows pass** on both
toolchains (268 of them new to Rust), and a ten-group wrapper bite fails 55 `editor4f.tsv` rows, every group caught.
No library code changed. One pre-existing test flake found and fixed in the Rust runner (F1, backlog B52 for the
other runners); one defect of 4f.1's C layer reported, not fixed (F2). No user decision is needed.

## 1. Commits (`f420f8e..`, this report last)

| Commit | Subject |
|---|---|
| `5d8d9a6` (a) | chore: regenerate the Rust bindings for the 4f.1–4f.3 C ABI with bindgen 0.66.1 (197 functions) |
| `9c88833` (b) | feat: the crate binds 4f.1–4f.3; the runner reads `editor4f.tsv`; `unchanged` without `/ID`; a non-UTF-8 path test |
| `5a55409` (c) | docs: spec Rust column for the 4f calls, §1.10 input shapes, §10, the header |
| (last) | docs: this report |

All as the configured user (Christoph Auer) with `-s` and the `Co-Authored-By` trailer (`git log --format` checked).
Checks per commit: (a) the 4e.4 crate over the new bindings, `cargo +1.100.1 test --locked` passed (750 rows); (b)
both toolchains, fmt, clippy (§5); (c) text only, pre-commit on the file.

`git diff --numstat f420f8e 5a55409`: 8 files, +1963/−54: `bindings.rs` +630 (generated); `editor.rs` +662/−15,
`run.rs` +68/−1, `page.rs` +17, `info.rs` +7, `lib.rs` +7/−2; `tests/conformance.rs` +540/−13; `docs/api/spec.md`
+32/−23.

Not touched: `include/`, `src/` (C ABI, C++ SDK, engine, `native.cpp`), `app/`, the Python package, the Python editor
and compat modules, `tests/conformance/*` (no row or fixture change), the C, C++ and Python runners, `native_memory.h`,
`release_native_memory_every_n_pages`, `do_thread_safe`, the renderer, the parser/renderer split. Deleted: nothing
(the two `unsafe` blocks of `get_pages_showing_field` moved into the shared `take_views`, which the TOC and image
calls also use).

## 2. Bindings (`docling-pdf-sys`)

`bindgen.sh` unchanged, run in one `ubuntu:noble` arm64 container (`docker run --memory 4g --memory-swap 4g`, apt
`bindgen` 0.66.1, `rustfmt` 1.7.0, `libclang-dev`) over a scratch copy under `$HOME` holding both the current header
and the header of `7f79bb9` (4e.4's generation). Container (`docker rm`) and scratch directory removed; `docker ps -a`
empty.

- **Drift, both ways:** the old header's output `cmp`-equals the committed `bindings.rs`; the new one adds 630 lines and
  removes none: 20 new `pub fn dpdf_*` (177 → 197), the structs `dpdf_outline_item_t`, `dpdf_field_changes_t`,
  `dpdf_picture_t` (with bindgen's 3 layout tests) and the `DPDF_PASSWORD_*`, `DPDF_ENCRYPT_*`, `DPDF_PERMIT_*`,
  `DPDF_OUTLINE_*`, `DPDF_FIELD_*` constants.
- **The set, three ways:** `pub fn dpdf_` names of `bindings.rs`; the `DPDF_API … dpdf_x(` names of the header; `nm -gU`
  `_dpdf_*` of `/tmp/step3b1/build-native/libdocling_pdf.dylib` (rebuilt first: it predated `de241c4`, 4f.3's W1 fix).
  197 each, sorted lists identical.

## 3. The safe crate (`docling-pdf`): what was wrapped

Names are the C++ SDK's, which are today's Python names (L99 Q22); 1-based pages; every fallible call a `Result`; every
editor call `&self` (L106 D2); C++'s defaulted parameters explicit, Python's defaults in the doc comments (4e.4 D3).

| 4f addition | Rust |
|---|---|
| text and bytes passwords (4f.1) | `Password<'a>::{Text(&str), Bytes(&[u8])}` (`Copy`); `Source::from_file_with_password(path, Password)`, `Source::from_bytes_with_password(&[u8], Password)`. The old `from_file`/`from_bytes(…, Option<&str>)` stay (text, as C: their doc now says an editor prepares it) |
| `encrypt`, `remove_encryption` | `encrypt(user: Password, owner: Option<Password>, EncryptionAlgorithm, permissions: u32)`; `EncryptionAlgorithm::{Rc4_40, Rc4_128, Aes128, Aes256R5, Aes256}` (`repr(i32)`, the C values); crate constants `PERMIT_PRINT`, `_MODIFY`, `_EXTRACT`, `_ANNOTATE`, `_FILL_FORMS`, `_ACCESSIBILITY`, `_ASSEMBLE`, `_PRINT_HIGH_QUALITY`, `PERMIT_ALL` (`u32`, b7) |
| output password on `source()`/`to_bytes()` | no API change: the returned `Source` carries it (docs updated) |
| XMP text read / write (b6) | `DocumentInfo::xmp_text() -> Option<String>` (a copy, as `language()` and C++); `PdfEditor::set_xmp_metadata_text(&str)` (C++'s name; the bytes form stays `set_xmp_metadata(Option<&[u8]>)`) |
| `EncodedImage.name` (b8) | `EncodedImage::name() -> String` (a copy; bytes that are not UTF-8 read as U+FFFD, F2) |
| JSON dictionaries (L111) | `set_viewer_preferences(Option<&str>)`, `add_annotation(page_no, &str) -> String` (F5: the created annotation). No serde |
| typed outline | `OutlineItem { title, page_no, url, left, top, zoom, color: Option<[f64; 3]>, bold, italic, is_open }` (`Default` = Python's); `add_outline_item(&OutlineItem, parent: Option<i32>) -> i32`; `OutlineChanges` with `Option<Option<T>>` for the members Python's `None` clears (outer `None` = not given, Python's `...`/`_UNSET`; `Default` = nothing given); `update_outline_item(id, &OutlineChanges)` |
| typed forms | `add_text_field`, `add_checkbox`, `add_choice_field(options: &[&str])`, `add_radio_group(buttons: &[(&str, Rect)])` (order kept; repeated states expressible, unlike Python's dict), `add_signature_field`; `FieldChanges { new_name, rect, read_only, required, tooltip: Option<Option<String>>, options }`, `update_form_field(name, &FieldChanges)` |
| contents pages, images (b11, b12) | `add_table_of_contents(before_page_no: i32, title, font, size, max_depth: Option<i32>, page_size: Option<PageSize>) -> Vec<PdfEditorPage>`; `PageSize::{Name(&str), Points(f64, f64)}`; `Picture<'a> { width, height, colorspace: &'a str, data: &'a [u8], is_jpeg, invert, alpha: Option<&'a [u8]>, dpi: Option<[f64; 2]>, rotate }` (borrows its samples: no copy, U2; `Default` an empty `"rgb"` picture); `add_images(&[Picture], before_page_no: Option<i32>, page_size, margin, dpi: Option<f64>) -> Vec<PdfEditorPage>` |
| `write_to_path` (4f.3) | `write_to_path(impl AsRef<Path>)`; a path that is not UTF-8 is `InvalidArgument` before the C call (the crate's `c_path`, as `Source::from_file`), documented; an empty path is C's `InvalidArgument` |

Counts: 20 C functions, one Rust function each (18 methods of `PdfEditor`, `DocumentInfo` and `EncodedImage`, 2
`Source` constructors); new public types: `Password`,
`EncryptionAlgorithm`, `OutlineItem`, `OutlineChanges`, `FieldChanges`, `PageSize`, `Picture`; 9 constants. `PdfEditor`
stays `Send + Sync`, not `Clone`; the new value types are plain data (auto traits). The C++ shapes are followed where
they matter: `Some(0)` for an optional page number is `InvalidArgument` (`absent`, as C++), `add_outline_item` sends
every `DPDF_OUTLINE_*` bit, the update calls send exactly the given bits, `add_table_of_contents`' `before_page_no` is
a plain `i32` as in C++ (Python's default 1).

`unsafe`: 8 new blocks, each with its own `// SAFETY:` comment, and one `unsafe fn take_views` with a `# Safety`
section (the views array of a successful call: each reference moves into a `PdfEditorPage`, the array alone is
released, as C++). The other new C calls go through 4e.4's `c_call!` macro (one comment for all).

## 4. Tests

- **Conformance runner** (`tests/conformance.rs`): reads `editor4f.tsv` after `editor.tsv`, with editor routing
  (`editor` for every `editor*.tsv`). As C++'s runner: password tokens (`t+HEX` text, `x+HEX` bytes; plain text through
  the old constructors) on `password=`, `info encryption`, `reopen`, `write_path` and `encrypt`; JSON tokens; the typed
  outline and form ops; contents pages; pictures (owned samples, borrowed `Picture`s); `set_xmp_metadata x+HEX` and
  `set_xmp_metadata_text`; `remove_encryption`; `info xmp_text`; the verbs `annotate`, `reopen`, `write_path`,
  `digest`, `encoded_name`; `output … to_bytes` of an encrypted output reads the page count through `source()`.
  `write_path` targets live in a new folder under the temp dir (as Python's), and the row also checks that no
  temporary file is left there.
- **Inputs Rust's types refuse:** 5, counted and printed by the runner: `editor4f.tsv:13` and `:14` (`t+` passwords
  that are not UTF-8), `:58` (`RC4-56`, outside `EncryptionAlgorithm`), `:62` (an owner `t+ff`), `:135`
  (`set_xmp_metadata_text x+3cff`). The runner refuses each as `invalid_argument` without calling the library, so the
  row's own checks apply (`edit` rows: `is_modified` 0, `unchanged`), as Python's `TypeError` rows (4f.4). Everything
  else, including JSON that is not an object, `"\ud800"`, NUL in a password and the repeated radio states, reaches C.
- **`unchanged` without `/ID`** (F1): the runner compares the two writes without the trailer's `/ID` array (one helper,
  `without_id`, shared with `digest`).
- **New test** `write_to_path_refuses_a_path_that_is_not_utf8` (Unix): `InvalidArgument`, nothing written.

## 5. Commands and results (macOS arm64)

Environment for every cargo command, run in `rust/`: `PATH="$HOME/.rustup/toolchains/<1.100.1|1.75.0>-aarch64-apple-darwin/bin:$PATH"`,
`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`, `DOCLING_PDF_RESOURCES=$PWD/../docling_pdf/pdf_resources`.

| Command | Result | Baseline (4e.4) |
|---|---|---|
| `cmake --build /tmp/step3b1/build-native -j 8` (before anything: the library predated `de241c4`) | exit 0 | — |
| bindgen in `ubuntu:noble` (§2); old-header `cmp`; three-way name lists | identical; 197 = 197 = 197 | 177 |
| `cargo test --locked` (1.100.1) | **27 passed, 0 failed**: conformance 2 ("**1018 rows, 0 failures; 5 inputs Rust's types refuse**", the path test), log_callback 1, threads 6, sys 5 (3 new bindgen layout tests), doctests 13 | 23; 750 rows |
| `cargo test --locked` (1.75.0, MSRV) | **27 passed, 0 failed**; 1018 rows | 23 |
| `cargo fmt --check` | clean | clean |
| `cargo clippy --locked --all-targets` (after touching the crates) | 0 warnings | clean |
| `uv run --no-sync pre-commit run --all-files` | all hooks passed | green |
| **Bite** (`/tmp/step4f5/apply_bites.py`, ten wrapper mutations at once, then `cargo test --test conformance`; restored with `git checkout rust/`, rerun green, `git status` clean) | **55 failures**, all `editor4f.tsv`, every group: bytes passwords sent as text (15, 74, 80–82, 86, 87, 92); owner password dropped (20, 26, 30, 34, 38, 49, 50); `xmp_text` reading the language (96, 98–112, 114, 120, 125, 127); `name` fixed to `/Im1` (140, 141); `add_annotation` returning `{}` (149–152); an outline page `None` sent as not given (231); radio rects reversed (252); the TOC page size dropped (290, 306, 307); a picture's alpha dropped (320); `write_to_path` a no-op (340–347) | 7-row TSV bite |

Not run (L40): ctest and the C, C++ and Python runners (no C, C++ or Python code changed; 4f.3/4f.4 ran them on
these sources), the Python suite, a comma-decimal locale (no locale-dependent Rust code), sanitizers (the new `unsafe`
is C calls on retained handles, borrowed slices and one views-array hand-over, the shapes of 4e.4), Linux, MSVC.

## 6. Bugs and findings (L42)

**Introduced by 4f.5:** none found surviving its checkpoint. While writing the bite, one mutation (radio *states*
reversed, rects kept) passed every row: see N1.

**F1 — pre-existing (4e.1 runners), test flake, fixed in the Rust runner; others proposed as B52.** The `edit … unchanged`
check compares two `to_bytes()` writes byte for byte. qpdf seeds the trailer's `/ID` with the current second, so the
two writes differ when a second boundary passes between them. Seen once in about ten Rust runs
(`editor.tsv:352`, `docinfo.pdf edit read_only=1 remove_javascript`); reproduced through `_native`: two writes of
`docinfo.pdf` 1.1 s apart differ only in `/ID [<81c5…>…]` vs `[<1ed6…>…]`, equal without it. The same comparison is in
`tests/c/c_consumer.c` (`unchanged`), `tests/cpp/test_sdk_conformance.cpp:1087-1092` and
`tests/test_unit_native_conformance.py:1394-1396`, so any runner can fail a final check spuriously (rarely: the
writes are usually within milliseconds). Not critical, not in 4f.5's scope for those runners. **Proposed B52:** compare
`unchanged` without `/ID` (the `digest` rule) in the C, C++ and Python runners.

**F2 — introduced by 4f.1 (C layer), reported, not fixed (brief: no C changes).** `dpdf_encoded_image_name`
(`src/capi/docling_pdf.cpp:2264`) returns the XObject key as qpdf gives it (`image->name = item.xobject_key`, `:2118`):
qpdf resolves `#xx` escapes, so a name such as `/Im#FF` is a byte that is not UTF-8, while spec §9 says "UTF-8" and the
C layer's other text is fixed into valid UTF-8 (`utf8(…)`, `:914`, `:946`). Effects: C++ returns the bytes; Python's
`EncodedImage.name` would fail to convert (not tried); Rust reads U+FFFD for them. Not seen in the fixtures; corpus not
searched. Not critical. For the host: a one-line `utf8(...)` in the C layer (with a row), or the spec says "bytes".

**N1 — coverage note (rows of 4f.2), not a bug.** `editor4f.tsv:252` cannot tell which state sits on which rect
(`get_fields` sorts `states`), so a wrapper that kept the rects but reversed the states passes every row in every
runner. Python's `test_unit_native_editor.py` checks the order through the rects only, too. The Rust wrapper builds
both lists from the same slice in one order (`editor.rs`, `add_radio_group`), so not pursued.

Upstream: none.

## 7. Choices

| # | C++ / Python | Rust | Why |
|---|---|---|---|
| D1 | C++ `Source::from_file(path, Password)` overload; Python `password: str \| bytes` | `from_file_with_password` / `from_bytes_with_password` beside the old `Option<&str>` constructors | no overloading; changing the old signature would break every caller (`None` would need a type); the names are C's |
| D2 | C++ `std::string` name and XMP text | `xmp_text()` and `name()` return `String` copies, not `&str` | as `language()` and C++; small values; a copy can repair F2's bytes without a panic |
| D3 | C++ `Picture` owns `std::vector`s | `Picture<'a>` borrows `data` and `alpha` | no copy of image samples (U2); the C call borrows them for the call only |
| D4 | Python's `...` / `_UNSET` | outer `Option` = not given, `Option<Option<T>>` = Python's `None` | the brief's "an `Option`-based not given"; C++'s `std::optional<std::optional<T>>` |
| D5 | — | the runner's `unchanged` ignores `/ID` | F1; the other runners are not in scope |

## 8. Notes for 4f.6–4f.7

- **4f.6** (Python rebase): unchanged by 4f.5. F2 matters for `EncodedImage.name` if the page view's `images` (L117
  (4)) exposes the name: decide F2 first. B52 if the host wants the runners steady before 4f's Codex review.
- **4f.7** (compat, final checks): the final checks should include `cargo test --locked` on both toolchains (27 tests,
  1018 rows), the three-way export check (197 unless 4f.6/4f.7 add C functions; then regenerate the bindings with the
  same container procedure) and the Rust bite only if the crate changes again.
- Windows: the crate was not built on Windows; `write_to_path`'s UTF-8 rule is the same there (the C layer widens it).

## Fix-up F1/F2 (L123)

The host decided both findings are fixed now (L123, `0e3d692`), in C/C++/Python code for exactly these two. Commits
`93dff48` (F1), `b8cdc33` (F2) and this section; as the configured user, `-s`, the `Co-Authored-By` trailer.

- **F1** (`93dff48`): the `edit … unchanged` check of `tests/c/c_consumer.c` (`id_span`, `same_without_id`),
  `tests/cpp/test_sdk_conformance.cpp` (a local `without_id`) and `tests/test_unit_native_conformance.py`
  (`_without_id`) compares the two writes without the trailer's `/ID` array (the last `/ID [` to its `]`), as the
  Rust runner's `without_id` (each runner its own, nothing shared); spec §10's `edit` row says so. B52 is not needed.
- **F2** (`b8cdc33`): `dpdf_encoded_image_name`'s value is the XObject key fixed into valid UTF-8 with
  `utils::string::fix_into_valid_utf8`, the function the C layer's `utf8()` calls for the other names (a bare `utf8(…)`
  at that point is ambiguous with utf8cpp's `utf8` namespace and does not compile). New fixture
  `tests/conformance/image_name.pdf` (658 bytes: one page, one 1x1 grey image under `/Im#FF`), written by a new
  `image_name_pdf()` in `make_fixtures.py` (only this file was written; the others were not regenerated), and one row
  `editor4f.tsv:143` `image_name.pdf encoded_name keep_image_bytes=1 1 0` → `/Im�`. Spec §9 says how a name is
  fixed; the Rust doc of `EncodedImage::name` points there. No header change (bindgen copies header comments, so the
  bindings stay as generated).

| Check | Result |
|---|---|
| `cmake --build /tmp/step3b1/build-native`, `…/build-py` (fresh `_native`, `pdf_parsers`, `libdocling_pdf.dylib` copied in-tree) | exit 0 |
| ctest `build-native` | **14/14** |
| ctest `build-py` | **22/22** |
| C `c_consumer`, also comma-decimal locale | **1019 rows, 0 failures** (both) |
| C++ `sdk_conformance` | **1019 rows + closed, 0 failures** |
| Python `pytest tests/test_unit_native_conformance.py` | **1041 passed** |
| Rust `cargo test --locked` (1.100.1) | **27 passed**; 1019 rows, 0 failures, 5 inputs Rust's types refuse |
| `uv run --no-sync pre-commit run --all-files` | all passed (ruff reformatted one line of the Python runner first) |
| **F2 bite**: the C fix undone (the raw key), the runners rerun | C and comma locale `FAIL line 143 … /Im\xff`, C++ `got /Im\xff`, Python `editor4f143-encoded_name` fails (`UnicodeDecodeError`, byte 0xff); restored, green. Rust passes either way: its `name()` repairs invalid bytes itself (4f.5 D2) |
| **F1 bite**: three rows whose edit really changes the document marked `unchanged` (`editor4f.tsv:65` encrypt, `:166` viewer preferences, `:259` a text field) | each runner fails exactly those 3 ("a refused edit changed the document"): C, C comma locale, C++, Python, Rust; restored |
| **F1 loop**: `/tmp/step4f5/flake_loop.sh`, 30 runs of each runner (C and C++ whole, Rust whole conformance test, Python the 183 `edit` rows) | C 0, C++ 0, Python 0 failures of 30. Rust 1 of 30 in that loop, its output not kept (the loop discarded it); during the loop I edited a comment of `rust/docling-pdf/tests/conformance.rs` and committed, so one run rebuilt the test mid-loop, the likely cause but not shown. Rerun of the Rust runner alone, 30 runs with every log kept (`/tmp/step4f5/rs_*.log`): **0 failures** |

Before the fix the flake showed once in about ten Rust runs (§6), so about three failures were to be expected over
30 runs per runner.

## Fix-up F3 (L130 (3))

The 4f.7 agent found a test-order race in the Rust conformance tests. Tests run as threads of one process. If
`write_to_path_refuses_a_path_that_is_not_utf8` ran first, its `PdfEditor::new` loaded the assets from the default
folder, and `conformance_rows`'s `set_resources_dir` was then refused ("assets are loaded once per process") and
panicked at `conformance.rs:2357`. This is the likely cause of the unexplained Rust failure in the F1 loop above.

Fix (`807d658`, Rust tests only, no library change): one `setup()` guarded by a `std::sync::Once`, the same pattern as
`threads.rs`, sets the log level (still first, L53) and then the assets folder. Both tests call it before touching
the library. `log_callback.rs` runs in its own process and needs no assets; every test in `threads.rs` that touches
the library already calls its own `setup()`.

| Check | Result |
|---|---|
| **Bite**: `RUSTC_BOOTSTRAP=1 cargo test --locked --test conformance -- -Z unstable-options --shuffle-seed 2 --test-threads=1` (runs the path test first) | before the fix: `conformance_rows FAILED`, panic at `conformance.rs:2357:36`; after: 2 passed. Seeds 1 and 3 (`conformance_rows` first) pass both before and after |
| Loop after the fix: 30 plain runs and 30 with `--nocapture`, default threads, every log kept (`/tmp/f3-loop/`) | **0 failures of 60** |
| The same 30 `--nocapture` runs before the fix (`/tmp/f3-loop-before/`) | 0 of 30: the bad order is rare under libtest's normal scheduling, so the seed bite is the proof, not the loop |
| `cargo test --locked`, 1.100.1 and 1.75.0 | **27 passed** each; 1019 rows, 0 failures |
| `cargo fmt --check`, `cargo clippy --locked --all-targets -- -D warnings` | clean |
| `uv run pre-commit run --all-files` | all passed |
