# External review prompt: the 0.x version step

You are an independent reviewer. Work **read-only** in the repository root (the current directory). Do not modify,
create or delete any file; write your review to stdout only.

## Context

docling-pdf turns the docling-parse fork into a standalone native PDF library: a C ABI (`include/docling_pdf.h`), a
header-only C++ SDK (`include/docling_pdf.hpp`), a nanobind Python binding (`src/python/native.cpp`, `docling_pdf/`),
Rust crates (`rust/`) and a native CLI. The work branch is `docling-pdf`.

The owner decided (read these rows in `docs/plans/LEDGER.md`; grep `^| L312 ` etc.):

- **L285, L290:** the first release is `0.1.0`, not `8.0.0`. `DPDF_ABI_VERSION` stays `0`. Within one 0.x minor the
  spec's evolution rules apply; a new 0.x minor may break the ABI. The full freeze ("ABI 1") moves to `1.0.0`. No
  `v7.x` tags; the README's migration entry becomes "docling-parse 7.x → docling-pdf 0.1".
- **L312:** no start-up minor check in the SDKs and no version macros. The C++ and Rust SDKs keep only today's
  ABI-number check. The guard against a library of another 0.x minor is the per-minor library file name, which comes
  with a **later** packaging step (not this one). Records of past measurements naming `8.0.0` (benchmark pages and
  their provenance) stay as measured. Ledger rows are history and are not rewritten.
- **L209:** the README's full rewrite is in step 5d; this step changes only its migration section and the
  `--version` example.

## What to review

Commits `3d8f226` (version strings) and `dbcda7c` (wording), and the report `e080226`
(`docs/plans/review/0x-version-implementation-report.md`). Ignore `fc41080` (another session's planning document).
Use `git show <commit>` and `git grep`.

Check:

1. **Completeness:** every place that states docling-pdf's own current version now says `0.1.0`
   (`git grep -n "8\.0\.0"`, also `8.0`, `v8`, `8.x`), including the lock files, tests and conformance data. The
   exceptions are correct: `python-semantic-release <8.0.0` (another package), the benchmark records.
2. **Lock files:** `uv.lock` and `rust/Cargo.lock` changed only docling-pdf's own entries and stay consistent.
3. **Wording:** each "ABI 1", "freeze", "frozen" site in `docs/api/spec.md`, the headers, the sources, the Rust docs
   and `docs/plans/standalone-multilanguage-bindings.md` is right under L290/L312. "ABI 1" stays where it names the
   `1.0.0` freeze. Nothing still promises that the first release freezes the ABI, or describes a start-up minor check
   or version macros. The spec's 0.x rules match L290 (b') and add no new mechanism.
4. **README:** the migration section says "docling-parse 7.x → docling-pdf 0.1" and is true; nothing else in the
   README changed beyond the `--version` line and one "in v8" sentence (the report explains it).
5. **No behaviour or output change** beyond the version string; the ABI checks in `include/docling_pdf.hpp` and
   `rust/docling-pdf/src/lib.rs` are unchanged in behaviour.
6. **Privacy:** no local machine paths (home folders, `/private/…`, `/var/folders/…`, session folders), host or VM
   names, private repository names, personal data or credentials in the diff or the commit messages.
7. The report's claims match the commits.

Rules for findings: this is a port, not a bug hunt. Report what this step introduces or misses; mark anything
older as pre-existing. Do not ask for new features (e.g. the per-minor library file name, which is the packaging
step's).

## Caveats known to the host

- The agent's verification is in the report: C, comma-locale C, C++ and Rust conformance runners 1,289 rows each, 0
  failures; `cargo test` 30; ctest 17/17; full Python suite 3,086 passed / 30 skipped / 2 known launcher-cache
  failures (a third failed only because `DOCLING_PDF_RESOURCES` was set, and passed without it); pre-commit clean.
  You cannot rerun builds in a read-only sandbox; judge from the code.
- The plan line about "only the crash fixes before v1" and the spec's "not published until 5c" (§1.10) are known
  stale references outside this step's scope.

## Output

A verdict (APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES), then numbered findings, each with severity
(BLOCKER, MAJOR, MINOR, NIT), `file:line`, what is wrong, evidence, and the fix. The host writes your stdout to
`docs/plans/review/0x-version-external-review-codex.md`.
