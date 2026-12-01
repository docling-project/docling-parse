# Step 4d external review: validation

Review: `review/step4d-external-review-codex.md` (Codex, REQUEST CHANGES, one P1 finding and one verification remark)
of `a5dca75..968b5f1` (4d.1–4d.4, without the structure tree, L96). Validated at `6d5ebe8` against the code, not the
reports. Probes ran from `/tmp/step4d-val/` (`scripts/make.py`, `repro.py`, `enc.py`, `corpus.py`; crafted PDFs in
`pdfs/`) against the installed package in `docling_pdf/` (built 2026-12-01 17:59, 4d.4). Nothing in the repo was
changed except this file.

| # | Finding | Classification | Origin | L42 | Action |
|---|---|---|---|---|---|
| 1 | a failing section gives a successful, incomplete snapshot | **LEGITIMATE** (reproduced; worse than reported: an encrypted file reads as not encrypted) | **4d.1** (`a7cab30`: `read_section`, spec §5.1); widened by **4d.2** (`9bad2d7`: the editor sections) | (a) introduced | **fix now**; the failure semantics are a **user decision (proposed Q21)** |
| 1a | sub-claim: allocation failures are swallowed too | **LEGITIMATE-MINOR** | 4d.1 | (a) | part of any fix (rethrow `std::bad_alloc`) |
| 1b | sub-claim: rows appended before an exception are kept | **OVER-CAUTIOUS** | — | — | none: only reachable through 1a |
| R | three cross-owner rows only check their status in the typed wrappers | **NOISE** (by design, documented) | 4d.1 / 4d.3 / 4d.4 | — | none |

## Finding 1: section failures

**Code.** `read_section` (`src/capi/docling_pdf.cpp:740-751`) catches every `std::exception`, logs a WARNING and
continues; `build_document_info` (`:756-878`) wraps each of its 11 sections in it, so
`dpdf_parser_document_info` (`:1218-1232`) returns `DPDF_OK` whatever a reader throws. The default log level is
ERROR (`:936`), so the warning is invisible unless the caller lowers it. Spec §5.1 (`docs/api/spec.md:417-419`)
documents exactly this ("left empty and a WARNING is logged, as the legacy `get_annotations()` leaves it"), and the
spec row of `dpdf_parser_document_info` (`:404`) lists only `INVALID_ARGUMENT`. Scoping b2/b3 say nothing about
failures. The host's review prompt (`step4d-external-review-prompt.md:31-32`) asked for the opposite: "a failing
section is an error, never a crash or a partial silent result". So the code matches its spec, and the spec
contradicts the contract the host gave the review: the conflict is real, not a misreading.

**Reproduced** (`repro.py`, `enc.py`; qpdf throws "getStreamData called on unfilterable stream" for a
`/FlateDecode` stream holding `garbage`):

| file | `Parser.document_info` | legacy `get_annotations()` | legacy `PdfEditor` reads |
|---|---|---|---|
| `xmp.pdf` (bad `/Metadata` stream) | OK: `pdf_version ''` (the header says 1.7), `xmp None`, `info` 0 rows, encryption all 0 | OK: `meta_xml None` (ERROR log, `annots.h:121-124`), language and outline kept | `pdf_version`, `metadata`, `xmp_metadata` **raise** `PdfUnsupportedError`; `javascript`, `page_labels` fine |
| `xmp-enc.pdf` (same, AES-256, R 6, P −4) | OK: **`encrypted False`, R 0, V 0, P 0, method NONE** | — | `encryption` **raises** `PdfUnsupportedError` |
| `js.pdf` (scripts `a` = string, `b` = bad stream) | OK: `scripts` 0 rows (the good one lost too), version 1.7 | OK | `javascript` **raises**; the other reads fine |

So the legacy behaviour is split. The parser's `get_annotations()` skips a failing part with a log line
(`load_annots`, `document.h:189-213`, and inside it `extract_metadata_in_json`'s own catch); that covers only language, XMP
(`meta_xml`), outline and structure. The legacy editor fails the one call that touches the broken object
(`docling_editor::guarded`, `docling_editor.h:466-491`; `document_info()` `:1008-1026`). The spec's justification
("as legacy `get_annotations()`") therefore holds for the 4d.1 parser sections only; for the 4d.2 editor sections,
where the legacy reader raises, the snapshot instead reports defaults. Because one editor reader gives version,
`/Info`, XMP and encryption, a broken XMP stream also turns an encrypted document into "not encrypted": a wrong
value, not a missing one, and in a security-relevant field. L93 already noted the page-label consequence (every
`page_label(n)` becomes `INVALID_ARGUMENT`).

**Corpus** (`corpus.py`, log callback counting the builder's warning): 466 documents, **0 section failures** (the
counter catches all 3 crafted files). Any stricter semantics changes nothing on the corpus; this is about damaged
files only.

**1a.** `std::bad_alloc` derives from `std::exception`, so out of memory gives a snapshot with empty sections and
`DPDF_OK`, where the spec's error table promises `INTERNAL` "including out of memory". Legitimate, minor.

**1b.** In every section the reader returns before any row is appended (the named destinations collect into a local
map and append at the end; the info section copies after `pdf_document_info::read` returns). After the reader only
`utf8()` and container appends run, which can throw only `bad_alloc`. So partial sections need 1a; nothing separate
to fix.

**Classification.** LEGITIMATE, introduced in 4d.1 and widened in 4d.2, blocking per the host's own review contract
and because the encryption misreport is wrong data. L42 (a): fix now. But it is a documented spec choice with a
legacy argument behind it, and the replacement changes a public call's error contract in four languages: an API
choice a reviewer could reasonably dispute, so the user decides (Q21 below). The host should not pick it.

### Options for Q21

**A. Fail the call with the section's error (the reviewer's fix).** Smallest. In `read_section` replace the catch
body: `catch(const std::bad_alloc&) { throw; }`, `catch(const QPDFExc& exc)` →
`fail(status_of_load_category(pdflib::load_error::category_of(exc.getErrorCode())), "document info: cannot read the
<section>: " + what)` (the mapping the load path already uses, `document.h:341`, `docling_pdf.cpp:81-88`; the crafted
files give `UNSUPPORTED`, as the legacy editor's `PdfUnsupportedError`), any other `std::exception` → `UNKNOWN` with
the same message. The builder's `unique_ptr` drops the snapshot, `*out` stays NULL; no wrapper changes (they already
turn a status into an error). Spec: §5.1's sentence becomes "a section whose reader fails fails the call with that
reader's category (`DAMAGED`, `UNSUPPORTED`, `UNKNOWN`) and a message naming the section"; the row at `:404` gains
those categories; the error table's categories 2, 3, 5 drop "load:" only. About 10 lines of C. Matches the legacy
editor (which raises) and the host's contract; departs from `get_annotations()` for the parser sections: Docling's
one document-level read (the outline) would fail on a file whose XMP, scripts or labels are broken, where today's
`get_annotations()` still gives the table of contents (0 such files in the corpus).

**B. Per-section errors.** The snapshot records a failed section's status and message; its accessor returns that
error instead of an empty value. Closest to both legacies (only the broken part fails), but the scalar getters
(`language`, `xmp`, `marked`, `version`, `encryption`, `page_layout`/`mode`, `viewer_preferences`) have no `err`
parameter: their signatures change in C, C++, Python, Rust and the spec. Several times A's size; new surface beyond
what 4d needs.

**C. Keep the spec's skip, rethrow only `bad_alloc` (1a).** Leaves the encryption misreport; contradicts the
review contract. Listed for completeness, not recommended.

The validator's view, for the user to overrule: **A** (smallest, no new surface, matches the legacy reader of every
section that can misreport, and nothing on the corpus fails). If Docling's outline on damaged files matters more
than strictness, B (or a narrower variant: fail only for the editor sections, keep the skip for the parser
sections exactly as `get_annotations()`) is the alternative.

### Tests for A (per L40)

- Fixture: `tests/conformance/make_fixtures.py` writes `docinfo_damaged.pdf` (one page, catalog `/Metadata` a
  `/FlateDecode` stream holding non-deflate bytes, as `xmp.pdf`). One new token for the existing `info` verb, e.g.
  `docinfo_damaged.pdf	info	call	unsupported	-`, handled in the C, C++, Python and Rust runners (each a few lines, as
  `unknown_doc`): the status of `document_info` itself. It runs in all four languages through the shared TSV.
- Bite: put back the old catch body → the row reads `ok` in every runner.
- 1a has no cheap test (no allocation-failure hook); the `bad_alloc` rethrow is by inspection.
- Then once: ctest in both builds and the four conformance runners; no sanitizers (the change adds no shared state).

## Remark R: cross-owner rows in the typed wrappers

`docinfo.tsv:74-79` and `:155-157`: `rows doc char`, `rows 1 outline`, `rows 1 scripts` expect
`invalid_argument`. C asks `dpdf_page_table` / `dpdf_document_info_table` with the other owner's kind and gets the
rejection. C++ (`docling_pdf.hpp:1092-1098`), Rust (`rust/docling-pdf/src/info.rs:222-226`) and Python reach the
table entry only through a private `table(kind)` with their own constants, so no public call can pass another owner's
kind; their runners assert the expectation only (`test_unit_native_conformance.py:743-746`, which also skips the
cross-owner `bad_field` rows the same way), and the TSV comment at `:75` says so. Nothing to fix: the rejection has
one implementation (C), and C exercises it.

## Other review statements

Not re-verified here (not findings): the ownership, lock and `Send`/`Sync` statements, the 108 exports, the 126
Python rows. They agree with L93–L95.

Not checked: corpus parity, sanitizers, Rust, the full suite, any platform other than macOS. The crafted PDFs and
scripts stay in `/tmp/step4d-val/`.
