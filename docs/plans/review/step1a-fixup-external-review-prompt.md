# Step 1a fix-up: external review prompt

You are an independent, **read-only** reviewer: do not modify, create or delete any file, and do not build.
Print your review to stdout. Repo: `<repo>`.

Review only commit **`6b333a4`** (`git show 6b333a4`). It is supposed to apply exactly the 6-item fix-up list in
`docs/plans/review/step1a-external-review-validation.md`, as amended by ledger decision **L16** and question
**Q14** in `docs/plans/LEDGER.md`: `tests/README.md` must say the page-selection tool is *missing* and that
restoring it is open (Q14), not that the list is maintained by hand.

Check that:
1. each of the 6 fixes is applied correctly, and nothing else changed;
2. the `cmap.h` change removes only comments, with no effect on compiled code;
3. the §14 1a `git grep` gate from `docs/plans/standalone-multilanguage-bindings.md` still prints nothing at HEAD;
4. the new `tests/README.md` text is accurate (check `38bf252` and `git grep PINNED_PAGES ALWAYS_KEEP_PAGES`).

Output: a verdict (APPROVE / APPROVE WITH CHANGES / REJECT), then numbered findings with `file:line` and a fix.
Keep it short. Minimal scope applies: report only real defects.
