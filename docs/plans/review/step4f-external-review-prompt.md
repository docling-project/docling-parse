# Step 4f external review prompt (editor native semantics, Python rebase, pypdf compat)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L110–L115** (the user's 4f answers: native password preparation with vendored utf8proc +
  RFC 3454 tables; typed fixed-field inputs and JSON text only for the annotation and viewer-preference dictionaries;
  a native `write_to_path` with one Windows VM session; `PdfEditor.annotations` kept on the old engine until Q18; one
  integer-destination rule everywhere; the approved deletions), **L116** (host decisions b1–b25 and the split),
  **L117–L130** (sub-step outcomes, host decisions, the Windows fix-up L120/L121, the user's acceptances L125 and
  L128, the 4f.6 split L126), **L70** (the user's principle: "not to change things that don't need changing"),
  L99 (the uniform API is today's Python `PdfEditor`), L62 ((3) verification budget, amended by L112/L120), L63, L54,
  L40, **L42 (port, not bug hunt)**, L60, L11/L12 (bundled dependencies with a system switch), the step-log row
  "4f", the Post-v1 backlog (B47–B52 from 4f).
- `docs/plans/standalone-multilanguage-bindings.md` §7.1–§7.3, §9, **§14 "4f"** (exit: encrypted round trip per
  security revision; compat parity tests green; no private API used by the compat module), §16 O6/O7 — read with the
  ledger's amendments.
- `docs/plans/review/step4f-scoping.md` (where it differs from L110–L130, the ledger wins).
- The implementation: `git log --oneline ded4b06..HEAD`, `git diff ded4b06..HEAD -- . ':!docs/plans'`. Sub-steps:
  4f.1 `223b178..2f58a07` (passwords, encryption, XMP text, image name; C/C++); 4f.2 `e234214..5b96955` (JSON
  dictionary converter, typed outline/form specs, destination rule, TOC and image layout); 4f.3 `9995d2c..f880544` +
  Windows fix-up `185c13f..9ef7a27` (native `write_to_path`; W1 `extern "C"`/`/EHsc` crash, W2 zlib digests, W3);
  4f.4 `c0c5e43..8d5098c` (Python `_native`); 4f.5 `ebf2a8e..e4c697f` + fix-ups `2fb1a5c..338a2a7` (F1 `/ID`
  flake, F2 image-name UTF-8) and the Rust test-order fix after `cf23b58`; 4f.6a `2171951..342d9a9` (public Python
  `PdfEditor` onto `_native`); 4f.6b `4aa0972..e5839d7` (deletions, pywin32, test rewrites); 4f.7 `5a867a9..8768fbb`
  (compat by composition, gate, docs, final checks). Host ledger commits are interleaved and are not part of the
  implementation.
- Reports: `docs/plans/review/step4f1-implementation-report.md` … `step4f5-…`, `step4f6a-…`, `step4f6b-…`,
  `step4f7-implementation-report.md`.

## Check
1. **Passwords and encryption** (`scripts/generate_stringprep_tables.py`, the generated header, the utf8proc
   `cmake/extlib_*` and its system switch, `src/capi/`): SASLprep per RFC 4013 (mapping, NFKC, prohibited and
   bidirectional checks, unassigned code points) against the deleted `_pdf_password.py` (see it at `ded4b06`);
   Latin-1/UTF-8 candidates for older revisions (B48 keeps them); NUL refused for text; bytes never prepared; candidates
   only on the editor's open and `append`'s source; `encrypt` algorithms and /P bits; the output password on
   `source()` and the engine's `write_source()` under one lock; round trips R2–R6 in `tests/conformance/editor4f.tsv`.
2. **JSON dictionaries and typed specs** (`src/capi/pdf_syntax.h`, `docs/api/schemas/pdf-dictionary.v1.schema.json`):
   a faithful port of the deleted `_pdf_syntax` (names vs text keys, escaping, numbers locale-independent); malformed
   JSON refused; the schema matches the converter; typed outline/form inputs and the fields bit mask; anything that
   lets a caller inject PDF syntax.
3. **Destinations (L114, L118 (1))**: one rule in `DocumentInfo`, the engine resolver (`src/edit/object_json.h`),
   links, TOC, `append`'s outline import and compat (0-based); any read path left on the old rule.
4. **TOC and image layout**: byte-identical to the deleted Python (rows pin hashes of uncompressed output); generation
   checks; validation order (F6); atomic multi-frame import; the page-size pre-check (`add_images` with no pictures,
   L129).
5. **`write_to_path`** (`src/capi/write_path.h`, `tests/cpp/test_write_path.cpp`): symlink resolution, refusal of
   non-regular and multiply linked targets, temporary sibling and its cleanup on every failure, mode/owner/ACL copy
   (Linux xattr, macOS `acl_*_fd_np`, Windows DACL/owner), fsync and directory fsync, atomic replace, UTF-8 → wide on
   Windows, TOCTOU windows, the test-only failure hook not reachable from the library; parity with the deleted
   `_pdf_output.write_path` (see it at `ded4b06`).
6. **The W1 fix** (`src/capi/docling_pdf.cpp`): is every function that can throw now outside `extern "C"` blocks, or
   are there more like it (other files of the C layer)? Do the compile flags still assume nothrow C functions?
7. **Python rebase** (`docling_pdf/_pdf_document.py`, `pdf_editor.py`, `_pdf_images.py`, `_pdf_output.py`,
   `src/python/native.cpp`, `docling_pdf/_native.pyi`): today's names, keyword parameters, return types and
   `pdf_errors` kept; behaviour changes beyond those the ledger lists (L114, L122, L128, L129, L130 (1)); the
   `annotations` property path (L113: an unencrypted write through a second editor); GIL release; `close()`.
8. **Compat** (`docling_pdf/compat/pypdf/`): composition over the public `PdfEditor` only; the gate test
   (`tests/test_unit_pdf_compat*.py`) and whether it can be evaded; 0-based translation; stale/foreign page checks
   (b20) and the documented gap; signature parity with pypdf 6.21.1; O2 (the editor reading compat objects'
   `_pdf_editor` attributes) — is it sound?
9. **Deletions (L115, L125)**: only what the native API replaces; no remaining user; pywin32 fully gone
   (`pyproject.toml`, `uv.lock`); tests deleted vs rewritten (b18) — was any behaviour coverage lost?
10. **Rust** (`rust/`): every new `unsafe` block and its safety comment, borrowed `Picture` samples (L54), paths
    (`AsRef<Path>`, non-UTF-8), the regenerated bindings (197 functions), MSRV 1.75, the test-order fix.
11. **Tests and proofs**: rows that pass vacuously; operations with no row; the four runners agreeing (Python's
    `TypeError` rows, Rust's `invalid_argument` rows); the bites; the 1,018–1,019-row counts.
12. **Spec** (`docs/api/spec.md`), `docs/editing.md`, README: consistent with the code.

## Caveats known to the host
- By the user's decisions: utf8proc is bundled by default (RHEL 10's system utf8proc 2.7.0 is at Unicode 14, B47);
  `annotations` stays on the old engine until Q18 (L113); the Python DACL test was removed with pywin32, covered by
  the native `write_path` test (L125).
- Windows was verified once on ARM64/MSVC through `utmctl` as the SYSTEM account (SSH from the Mac was refused), so
  `write_to_path`'s DACL/owner behaviour has not run as an ordinary Windows user; x86-64, CI (never run, Q16) and an
  RHEL replay were not done (L62 (3)). The Rust crate was not run under a sanitizer.
- Known: B51 (Linux pixel row), the 2 environment-dependent `test_unit_performance_report` failures, backlog
  B1–B52.
- Classify each finding as introduced by 4f (say which sub-step) / pre-existing / upstream, and as blocking or not.
  Per L42 only introduced, exit-blocking or critical issues get fixed now; say which applies.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, the classification above, and a concrete fix. Keep it concise. The host writes your stdout to
`docs/plans/review/step4f-external-review-codex.md`.
