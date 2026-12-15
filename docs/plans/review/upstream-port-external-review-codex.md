What this change does: ports the selected upstream parser, renderer and tooling changes, rebuilds the references at `1873f15f`, and exposes visibility through all four language APIs. The core port is faithful on the checked corpus. I found one introduced binding defect and three defects inherited from upstream.

Reviewed HEAD `0ddd431`, excluding `19a712c` and treating ledger commits as context. No files were created, modified or deleted.

**Findings**

1. **P2 — Python rejects future visibility values. Introduced.**  
   Locations: `src/python/native.cpp:567`, `src/python/native.cpp:773`, `src/python/native.cpp:822`.

   The spec explicitly makes visibility an extensible output value set. C and C++ preserve an unknown integer, and Rust provides `Unrecognized(i32)`. Python instead raises `ValueError`: `TextVisibility(99)` fails, and a cell whose visibility column contains 99 also fails when reading `cell.visibility`.

   I reproduced the row failure by temporarily changing one integer in an in-memory native table, then restoring it. The raw column returned 99; the row getter raised `ValueError`. Installing an appropriate Python `_missing_` handler alone still left the row getter failing because it returns through nanobind’s enum conversion instead of `output_enum`.

   **Required change:** support unknown members for this `IntEnum` and route the row getter through the output-enum conversion. Extend `test_a_newer_output_value_keeps_its_number` to cover both construction and an unknown value returned by a row. Simply adding `TextVisibility` to the existing fallback list is insufficient: its helper uses `object.__new__`, whereas this enum subclasses `int`.

2. **P2 — A zero-area path can hide visible text from queries. Upstream, introduced upstream by #501.**  
   Location: `src/parse/pdf_states/shape.h:612`; consumed at `src/parse/pdf_decoders/stream.h:2999`.

   The rectangle detector checks that four consecutive edges are axis-aligned, but does not require four distinct corners or alternating edge directions. This backtracking path passes:

   ```text
   BT /F1 12 Tf 72 100 Td (Visible) Tj ET
   0 0 m 200 0 l 0 0 l 0 200 l f
   ```

   The path encloses no area, yet its bounding box becomes an opaque cover. Every character of `Visible` is classified `occluded`, while the text remains painted in both native and PDFium renders. Consequently, character intersection queries and the documented visibility filter discard visible text.

   I reproduced the same classification with upstream 7.29.0. The port matches upstream here.

   **Required change:** require an actual nondegenerate rectangle, including distinct corners and alternating horizontal/vertical edges. Add this backtracking-path case.

3. **P2 — Transparent paints incorrectly make clip-only text “painted.” Upstream, introduced upstream by #501.**  
   Locations: `src/parse/pdf_decoders/stream.h:2993`, `src/parse/pdf_decoders/text_visibility_tracker.h:337`.

   Paints are reported to the text-clip tracker before checking whether their graphics state can deposit ink. For example, with `/G0 << /ca 0 >>`:

   ```text
   BT /F1 40 Tf 72 600 Td 7 Tr (Dream) Tj ET
   /G0 gs 0 0 612 792 re f
   ```

   All five characters become `painted`, although neither the clipping text nor the zero-alpha fill paints anything. Upstream 7.29.0 produces the same result. The existing tests cover transparent ordinary text and opaque fills through clipping text separately, so they miss this combination.

   **Required change:** account for effective paint opacity when reporting paints that reveal clipping text. Add zero-alpha fill and stroke cases.

4. **P2 — Text-clip classification permits quadratic work from a tiny PDF. Upstream, introduced upstream by #501.**  
   Locations: `src/parse/pdf_decoders/text_visibility_tracker.h:258`, `src/parse/pdf_decoders/text_visibility_tracker.h:335`.

   Every clipping text object remains in `text_clips` after its graphics state is restored. During `apply`, every clip-only character scans every recorded region, including unrelated regions. Repeating this balanced construct therefore costs quadratic work:

   ```text
   q BT /F1 12 Tf 7 Tr 72 100 Td (A) Tj ET Q
   ```

   Independent compressed-input probes produced:

   | Text clips | Complete PDF size | Parse time |
   |---:|---:|---:|
   | 64,000 | 8,448 bytes | 2.01 s |
   | 128,000 | 16,275 bytes | 7.34 s |

   These runs disabled word/line construction, duplicate removal and occlusion detection. They also set shape and bitmap limits to zero; neither limit prevents this work. The unbounded region list and nested scan are identical upstream.

   **Required change:** associate glyph orders with their text-clip regions directly, or use an ordered lookup instead of scanning all regions for every glyph. Add a compressed-input scaling check; the normal-corpus timing measurement does not exercise this case.

**Faithfulness and API assessment**

I compared the eligible upstream changes with their named port commits. No missing core hunk was found. The text contractor, string changes, visibility tracker, CCITT changes and text-state changes match upstream apart from established removals and adaptations.

The locale-safe numeric reads, removal of `to_shared_ptr`/`qpdf_compat.h`, and preservation of both `redecode_` and `matte_color` are consistent with the surrounding implementation. The image routes passed the added matrix, including lazy/eager decoding, both scales, canvas rendering and whole-page crops.

The new C setter uses the existing guarded validation path; a null request returned `INVALID_ARGUMENT` with an error. Values 0–5 agree across the header, engine, C++, Python and Rust. No public C descriptor layout changed. The visibility column, default-on option, default rendering mode, intersection behavior and Q122 filter recipe are represented in the spec and tests. Finding 1 is the exception to the otherwise aligned binding behavior.

The dependency bumps and quality-refresh adaptations follow Q123. The dataset pin and page selection agree with upstream. I did not treat the accepted output changes, Q126 box ordering, B120 JPEG labeling issue, or B94’s documented decoded-image limitations as new findings.

**Independent validation**

| Check | Result |
|---|---|
| Reconvert every parser reference in memory | 1,076 match the stored converted records; none missing or refused |
| Verify copied artifacts against source and manifest | 7,493 byte-identical copies |
| Verify annotation ordering | Exactly three reordered boxes |
| Replay all reference pages | 1,076 pages pass the parser and bitmap comparators |
| Compare text exports with newline-preserving reads | All 3,228 match |
| Compare normalized instruction records strictly | All 1,076 equal |
| Compare scale-2 full-page RGBA bytes | All 1,076 equal |
| Existing route-matrix cases, invoked without writing artifacts | 80 passed |
| New Python visibility conformance rows | 13 passed |
| Focused pytest cases | 391 passed |

One file-output compatibility test could not start because temporary-file creation is prohibited; one inherited-page PDFium test requiring a temporary file was deliberately excluded.

The reported gate results remain useful supporting evidence, but were not substituted for these checks. One pre-existing regression weakness remains at `tests/rendering_regression.py:358`: after full instruction inequality, matching size, count and instruction types can still pass despite changed parameters. My strict instruction comparison bypassed that weakness for this review.

The privacy scan of textual additions and commit messages across the reviewed history found no sensitive local paths, host/VM names, credentials or private-repository references. The new benchmark PNG metadata contained software/version and resolution information only.

Not checked: a fresh native build, sanitizers, Linux/Windows execution, or fresh C++/Rust test runs. Runtime checks used the existing native binaries; this review does not establish release-wide safety.

Finding 1 needs correction. Findings 2–4 require disposition as upstream correctness/resource defects; fixing them would intentionally depart from upstream and should be recorded under L276.

**Verdict: REQUEST CHANGES.**

