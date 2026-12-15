# External review prompt: the engine's log levels (L318)

You are an independent reviewer. Work **read-only** in the repository root (the current directory). Do not modify,
create or delete any file; write your review to stdout only.

## Context

docling-pdf turns the docling-parse fork into a standalone native PDF library: a C ABI, a C++ SDK, Python and Rust
bindings and a CLI. The engine logs through loguru (`LOG_S(...)`). The API maps loguru's levels to `LogLevel` in
every language. The default level is `error`, so ERROR records reach stderr by default.

The owner decided (read rows L317 and L318 in `docs/plans/LEDGER.md`; `grep -n "^| L31[78] " docs/plans/LEDGER.md`)
that an error line must always mean an error. Each `LOG_S(ERROR)` in the engine is checked:

- a **harmless fallback** (the program goes on and the result is sound: a default value, a substitute font, a
  skipped optional entry) becomes `WARNING` when the output may differ from what the PDF intends, or `INFO` when
  it does not;
- a **real failure** (an operation fails, a page or document errors, data is lost or wrong) stays `ERROR`;
- the default level stays `error`. Only log levels change: no behaviour, output or API change.

## What to review

Commit `b144ab8` (`git show b144ab8`) and its report `docs/plans/review/log-levels-implementation-report.md`.
The report lists all 177 calls with the old and the new level and a reason, using line numbers from before the
change (`git show b144ab8~1:<file>`). Other commits by a parallel docs session (README, `docs/`) are not part of
this review.

Check:

1. **Classification.** For each changed call, read the code around it: does the program really go on with a sound
   result (WARNING or INFO), or does it fail, drop content, or produce a wrong result (then it must stay ERROR)?
   For each call kept at ERROR, is it really a failure? Name every call you would classify differently, with the
   reason. Look hardest at the judgment call the report names: character codes the PDF gives no Unicode for become
   WARNING (a `GLYPH<…>` marker stays in the text).
2. **Completeness.** `git grep -n "LOG_S(ERROR)" b144ab8~1 -- src include` gives 177 calls. Each one is in the
   report exactly once, and the report's level matches the code at `b144ab8`.
3. **No other change.** The diff changes only the level token, except `src/parse/pdf_resources/page_font/font_cid.h`
   around line 471, where one log call is split into a WARNING before the `return` and an ERROR before the `throw`.
   Check that the control flow and the message text there are the same as before.
4. **Tests.** No test checks a level that changed (the report says the log-callback tests rely on `not_a_pdf.bin`
   and `damaged_page.pdf`, whose records stay ERROR). Check `tests/c/c_consumer.c`, `tests/cpp/test_sdk_conformance.cpp`,
   `tests/test_unit_native_conformance.py`, `tests/test_unit_cli.py` and the Rust tests under `rust/`.
5. **Privacy.** No local machine paths (home folders, `/private/…`, `/var/folders/…`, session folders), host or VM
   names, private repository names, personal data or credentials in the diff or the commit message. A generic
   scratch folder under `/tmp` named after the step (`/tmp/loglevels/…`) is allowed (L215).
6. The report's claims match the commit.

Rules for findings: this is a port, not a bug hunt (L42). Report what this change gets wrong or misses. Mark
anything older as pre-existing. Do not ask for new features, for changes to WARNING or INFO calls that were not
ERROR before, or for message rewording.

## Caveats known to the host

- The verification is in the report: the 18 `tests/data/cases` PDFs printed 28 error lines in 6 files before and
  print nothing after, with the same text; the CLI's `page` and `render` print no error line on them; ctest 17/17;
  the log tests 7 passed. You cannot rerun builds in a read-only sandbox; judge from the code.
- The report lists two older oddities it did not change (the parser and the renderer handle a `/Rotate` that is not
  a multiple of 90 differently; some WARNING calls are not warnings).

## Output

A verdict (APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES), then numbered findings, each with severity
(BLOCKER, MAJOR, MINOR, NIT), `file:line`, what is wrong, evidence, and the fix. The host writes your stdout to
`docs/plans/review/log-levels-external-review-codex.md`.
