# The 0.x version step: validation of the external review

Review: `0x-version-external-review-codex.md` (Codex, APPROVE WITH CHANGES, two findings), on the step's commits
`3d8f226` (version strings), `dbcda7c` ("ABI 1" and freeze wording) and `e080226` (the report
`0x-version-implementation-report.md`). Decisions checked: L312, L290, L285, L215.

## Finding 1 (MINOR): "session directories remain in the report"

- **Claim.** `0x-version-implementation-report.md:81` and lines 82, 87–88, 99–100, 117 hold absolute session paths
  that break the privacy rule; replace them with placeholders.
- **Evidence.** Every path outside the repo in the report was grepped (`/tmp/`, `/private/`, `/var/`, `/Users/`,
  `/home/`). The only ones are `/tmp/step0x/build`, `/tmp/step0x/pkg`, `/tmp/step0x/build/docling-pdf`,
  `/tmp/step0x/cargo-target` and `/tmp/step0x/intree-backup` (`0x-version-implementation-report.md:81`, `:82`, `:87`,
  `:88`, `:99`, `:100`, `:117`). L215 allows a generic scratch folder under `/tmp` named after a step
  (e.g. `/tmp/step5c1/`); it bans only `/private/tmp/…` and session-style folders (`/tmp/claude-…`). `/tmp/step0x/`
  names a step, not a user, machine, session or private project. The review prompt
  (`0x-version-external-review-prompt.md:44`) bans "session folders" without restating L215's clause, which explains
  the reviewer's reading.
- **Classification.** OVER-CAUTIOUS (the paths follow L215). Introduced by `e080226`, but not a violation.
- **Action.** None.

## Finding 2 (NIT): a test docstring still calls docling-pdf "v8"

- **Claim.** `tests/test_regression_locale_safety.py:594` says "Importing docling_pdf leaves the process locale alone
  (v8)."; it describes current behaviour, so the version cleanup missed it.
- **Evidence.** The line is as quoted; `git blame` dates it to `6fc6317` (before the step). It describes current
  behaviour, not a past measurement. L312 (2) scopes the step to the `0.1.0` version strings, re-grepped. A re-grep of
  the tracked tree (`git grep -Pi '\bv8\b|\b8\.x\b|\bversion 8\b|docling-p(df|arse) 8\b'`, excluding the ledger, the
  host prompt, review reports and the benchmark records) finds no other current-behaviour mention of docling-pdf as
  v8 or 8.x: `docs/plans/standalone-multilanguage-bindings.md:155` and `:163` keep the plan's original text with
  inline L290/L312 amendments; `.plans/completed/render-scaling-iteration-plan.md` uses "v7/v8/v9" for probe
  iterations; `.github/workflows/wheels.yml:365` is `download-artifact@v8`; `pyproject.toml:69` and `uv.lock:791` are
  the `python-semantic-release` bound; `fx_memory.h:78` is the V8 engine.
- **Classification.** LEGITIMATE-MINOR. Pre-existing, but within the step's scope (a version mention it missed).
- **Action.** Fixed: "(v8)" removed (no version number in the docstring, so it cannot go stale).

## Privacy scan

`git log -p 2bbe3b1..HEAD -- . ':!docs/plans/readme-requirements.md'` (diffs and messages) grepped for home folders,
`/private/…`, `/var/folders/…`, session folders and UUIDs, host and VM names, private repository names, email
addresses, private network addresses and credential words. Result: clean. The only emails are the committer's own
author and sign-off lines; the only paths outside the repo are L215-allowed `/tmp/step0x/…`; "password" and "token"
occur only as feature text (test passwords, the CLI's `--password-file pw.txt`).

## Fix commit

The fix commit changes `tests/test_regression_locale_safety.py:594` and adds this file. Test:
`pytest tests/test_regression_locale_safety.py`: 13 passed; `pre-commit run --files` on both files passes.
