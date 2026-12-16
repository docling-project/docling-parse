# Open findings and limits

Known open findings and limits at the time the four upstream pull requests were merged. Each item says what it is,
what it affects, and where it is recorded. IDs point to [LEDGER.md](LEDGER.md). The reasons behind the design are
in [design-record.md](design-record.md).

## Findings from the audit and the review of the stack

The external review of the four-PR stack raised ten findings. Findings 1 to 5 were fixed or settled in the stack;
findings 6 to 10 came from the full branch and were left open there (L369). Their state:

- **6. A PDF name in a shading's `/Coords`, `/BBox` or `/Domain` loses the gradient.** Open. The number reads in
  `src/parse/pdf_resources/page_shading.h` throw on a name and the whole shading is rejected, so the area renders
  white where docling-parse painted it. Only malformed files are affected. A narrow fallback for non-numbers
  restored all nine probe cases; it needs pixel tests for the three arrays (L369).
- **7. The render regression tests do not check the exact pages delivered.** Open. The tests collect results by
  page or check only a positive count, so a missing or duplicated result passes (a test gap; the engine lost no
  page). Fix: compare the delivered (document, page) multiset, errors included, with the selection (L369).
- **8. The release workflow can publish inconsistent versions.** Open, held back by the release freeze.
  `.github/scripts/release.sh` sets only the Python package version; the CMake version (which names the library and
  gives `__version__`) and the Rust versions stay `0.1.0`, and the version comes from tags that include the 7.x
  history. Fix before the first release (L369).
- **9. Public links assume the repository rename.** Open. The README and the `pyproject.toml` URLs point to
  `docling-project/docling-pdf`, which exists only after the rename, and the README shows `pip install docling-pdf`
  before the package is on PyPI. The README's not-final note marks it (L369).
- **10. Machine and account details in the planning archive.** Resolved by this compression's scrub.

## Open questions

- **Q182: when the lock on new upstream pull requests ends.** The lock was tied to merging the tracking PR, which is
  no longer merged. Recommended: it ends with the merge of the last stack PR, with the release freeze (L367, L369).

## Post-v1 backlog that still matters

Bugs and gaps kept for after the first release (L42). One line each; the backlog row has the evidence.

**Limits on hostile input** (no new limits before v1, by the owner's choice, L188):

- B87: a page cannot be interrupted once it starts, and there is no per-page work budget.
- B88, B89, B90: no limit on render pixels, decoded-image pixels or decompressed bytes (gigabytes from a small file).
- B91, B92, B93: no size budget on `get_attachment`, on `get_object`'s JSON or on the editor's image import.
- B1, B33, B34, B40: a quadratic outline case, slow off-page words, inline images decoded on parse-only pages, and
  `INTERNAL` (not `INVALID_ARGUMENT`) for a huge render scale.

**Output correctness** (all pre-existing):

- B7: the shapes getter rounds the stored coordinates in place; the C interface reads the raw members instead.
- B95, B94: 16-bit images draw wrong (`decoded_image` refuses them); decoded images ignore ICC profiles, and `/Lab`,
  colour-key masks and `/Matte` are unsupported.
- B137–B149: character map, operand and font edge cases (missing counts, extra operands, unmapped codes, newer
  CIDSystemInfo supplements, zero-height text, soft masks without `/BBox`, damaged non-Flate streams, a `/Rotate`
  that is not a multiple of 90). The owner chose no quality fixes before v1 (L324).
- B102, B103, B117: an inverted widget `/Rect` is drawn from the raw box; annotation appearances look up images in
  the page's resources and drop their bitmaps.
- B122, B123, B129: two edge cases of the text visibility rules; the shape queries report shapes that the shapes
  table drops outside the page.
- B36, B150, B38: a render can depend on what the process rendered before (a 24-file font cache, the fallback for a
  missing glyph) and on the floating-point rounding mode.

**Editor, threads and messages:**

- B43, B46, B50: a refused edit can mark the document modified; a refused `add_metadata` keeps the keys it wrote
  first. Documented in spec §11.
- B75, B76, B104: `/FileAttachment` annotation files are unreachable, `get_fields` misses widget pages on one file,
  and 22 pypdf calls are missing from `compat.pypdf`, as in docling-parse's shim.
- B8, B11, B27: setting the log level, the asset folder or the log callback while parsers run is a benign data
  race; the spec says to set them at start-up.
- B160, B9, B118, B133: an Identity-H font without `/ToUnicode` logs at ERROR where WARNING would do; a WARNING
  line per engine; two error messages show an internal document number.

**Memory and speed:**

- B61, B62, B63, B98: one retained column keeps the whole page storage alive; pages keep render data nothing reads.
- B64–B67: the result queue is bounded by count, not bytes; Python text columns, encoded images and the shape
  queries are rebuilt on every call.
- B69, B70, B72, B113: lock wait in the one-page copy; a render at scale 2 is about 15 % slower than 7.28.0; the
  engine limits scaling; eager canvas renders decode twice; timings sum repeated steps into one value (B58).

**Tests, build and platforms:**

- B25: the regression page-selection generator was removed upstream before the fork; selections are kept by hand.
- B30, B39, B115: no fixture that system qpdf 11 can recover for the `page_error` row, none with an embedded font
  program, none with eight form levels holding Type 3 glyphs and tiling cells.
- B60: a fuzz program exists and is run by hand before a release; no continuous fuzzing runs.
- B2, B96: blend modes did not render on Windows ARM64 in a VM (the Blend2D fork's JIT under MSVC ARM64); recheck
  on real hardware.
- B51: one conformance pixel row fails on Linux ARM64, where the system fonts differ.
- B132: a Rust program on macOS needs a run-time path workaround, shown on the installation page.
- B12, B17, B18, B158, B161: the local build ignores the checks' build type; native rebuilds are slow; the vendored
  JBIG2 code does not record its PDFium revision; known reports inside Blend2D (upstream).

**On request, later:** B77 (XFA), B78 (typed metadata), B79 (raw text), B80, B134 (Python `repr` and equality),
B81 (text in a rectangle), B82 (RGB8), B84 (bytes-only XMP), B119 (quality benchmark on bo767), B156 (Python
against C++ throughput), B157 (evidence for the README's claims), B86 (the spec reads as a project log).

## Known limits for users

- **Stability.** The command line is experimental and may change in any release; a new 0.x minor may break the
  ABI; provisional editor calls may change even after 1.0 ([stability](../stability.md)). At the merge, the package
  was not on PyPI and the crates not on crates.io ([installation](../getting_started/installation.md)).
- **Platforms.** Linux (glibc) x86-64 and ARM64, macOS 14 or newer on Apple silicon, Windows x86-64 and ARM64; no
  macOS Intel wheels and no free-threaded Python wheels (L10, L332).
- **Renders depend on system fonts** for glyphs a PDF does not embed
  ([FAQ](../faq.md#the-same-pdf-renders-differently-on-two-machines)).
- **The system-library build** targets RHEL 10; what its qpdf 11.8 cannot process is not tested against it (L338).
- **Untrusted files** have no limits beyond docling-parse's (above); run them under process limits.

## Stale comments to fix with the tag cleanup

These wait for the later tag cleanup on `main`, which needs the owner's go-ahead:

- `src/capi/docling_pdf.cpp` cites L101 for the `to_bytes` rule; the rule is in L204 (5).
- Spec §7's "Render config (4c.1; L79 A1, L80 A3)" predates the L231 cache option.
- The `not-final … (Q150)` markers in `docs/development/building.md` and `releasing.md` remain, though the packaging
  step was approved (L357).
- The dataset comment in `.github/workflows/checks.yml` ("fails until the dataset is published (Q162)") is out of
  date after L363.
- A `shortcut:` comment in `src/capi/docling_pdf.cpp` says "revisit with B35", but B35 is closed.
- The B57 "no Python route" comments in `app/run_scaling.cpp` and
  `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py` are out of date after L195 (1).
- The L158 comments on the private render export miss L189 (D6): an unsupported diagnostic with an owner.
- `docs/development/releasing.md` says the release waits for the merge of `#513` (L305); since L367 it waits for the
  merge of the four stack PRs.
