# Step 4e fix-up check prompt (L107)

You are an independent reviewer of one fix-up of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions. Print your review to stdout only.

## Context
- Your earlier review of step 4e: `docs/plans/review/step4e-external-review-codex.md` (REQUEST CHANGES, 4
  findings). Its validation: `docs/plans/review/step4e-external-review-validation.md`.
- `docs/plans/LEDGER.md` **L107** (the fix-up decisions: fix (1) `append()` password flag, (2) restore the 4c.3
  eager-render request, (3a) edits after the decode in the b5 proof, (3b) the generation check in the C runner only;
  (4) a spec sentence and backlog B46, no regression row), L40, L42.
- The fix-up: `git log --oneline 4775b06..7b22e57`, `git diff 4775b06..7b22e57` (`d412958` (2), `8758811` (3a),
  `d92eee1` (1), `22d2838` (3b), `b2b816a` spec, `7b22e57` the report `docs/plans/review/step4e-fixup-report.md`).

## Check
1. Each fix does what L107 says and closes your finding, with no new defect (e.g. (1) on every error path of
   `append`, and in the C ABI, Python and Rust, not only in C++).
2. Each new or changed test proves its claim and cannot pass vacuously; the reported bites are plausible.
3. The spec sentences match the code.
4. Anything the fix-up introduces beyond L107.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, introduced / pre-existing classification, and a concrete fix. Keep it short. The host writes your stdout to
`docs/plans/review/step4e-fixup-external-review-codex.md`.
