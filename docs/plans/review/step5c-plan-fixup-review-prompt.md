# Step 5c plan fix-up check (read-only)

You are an independent reviewer of the **fix-up** of the plan for steps 5c and 5d of the docling-pdf refactoring.
The repository is the current working directory, on the branch `docling-pdf`.

**Do not modify, create or delete any file. Do not commit.** You may run read-only commands. Do not build or run
tests: this is a plan check. Your stdout is the review.

## Context

- The plan for 5c (API completion, three parts) and 5d (release) is the dated amendment "Post-audit sequence" in
  `docs/plans/standalone-multilanguage-bindings.md` (section "Amendments after step 5b"). Ledger: L198.
- The plan review, `docs/plans/review/step5c-plan-review-codex.md`, gave APPROVE WITH CHANGES with five findings.
- The validation, `docs/plans/review/step5c-plan-review-validation.md`, classified all five as LEGITIMATE. It
  found the deliberate-breakage run asked for in finding 3 OVER-CAUTIOUS, and it sent finding 1 to the owner as
  question Q56.
- The owner answered Q56: "Always the crop box (Recommended)". The ledger records it as **L202** in
  `docs/plans/LEDGER.md`. L202 says: outline, named and open destination points are in the page frame relative to
  the crop box (the visible box), the same as the parser's default page content; other boxes stay reachable
  through the raw destination `arguments` and the page's `from_user_space()`, with no new API.

## Scope

Review only the fix-up commit: `git log --oneline 8b64762..HEAD` (one commit). See `git diff 8b64762..HEAD`. It
touches `docs/plans/LEDGER.md`, `docs/plans/standalone-multilanguage-bindings.md`,
`docs/plans/review/audit-0-master-report.md` and adds this prompt.

## What to check

1. **Each finding is fixed as the validation proposes**, no more and no less:
   - Finding 1: after L202, the part 2 page-frame row states the crop-box rule (docstrings name it) and tests it,
     including on the page whose crop box is offset, decoded with the media box.
   - Finding 2: the allowed differences in "Exit of every part" are cumulative across the parts, and list
     audit-1's accepted classes 1, 2, 4 and 5 (`docs/plans/review/audit-1-runtime-evidence.md` §2.1), each with
     its decision. Part 3 says "no further page-output changes".
   - Finding 3: the parity script gains an axis-box check in part 1 and a destination-point comparison in part 2;
     the existing comparisons stay; no deliberate-breakage run is planned.
   - Finding 4: a memory-option test that counts the release calls (none at 0, one every n pages at n), so a value
     that is checked and then dropped fails it; B57's measurement runs through the public option.
   - Finding 5: L198's "serial commits on `main`" carries the L200 mark; the rest of L198 is unchanged.
2. **L202 is carried out faithfully**: the ledger row, the L197 refinement mark, Q56 moved from open to answered,
   the master report (§2 D13, §3, phase 1, step 3.10) and the plan. Does any text contradict L202 or add an API
   L202 rules out?
3. **Nothing else changed**: no owner decision (L184–L202) is altered, plan §14 and the rev 1 and rev 2 files are
   untouched, and no other content moved. Each decision cited in the new text says what the cited row says.
4. **No private data**: no local machine paths, machine or host names, or personal data in the diff.

## Caveats

- The audit-1 class 4 cites L3 (docling-pdf does not own docling-core compatibility): the difference is
  docling-core's own image-size limit, not an engine change. Say if you find a better source in the ledger.
- Where 7.28.0 has no named or open destination value to compare with, the plan checks the new point against
  `from_user_space()` of its raw `arguments` instead. Say if that does not follow from the validation or L202.
- Classify each finding as introduced (by the fix-up) or pre-existing.

## Output

Give a verdict: **APPROVE**, **APPROVE WITH CHANGES** or **REJECT**. List numbered findings, each with a severity
(P1/P2/P3), `file:line` evidence, its classification and a fix. Say what you ran. The review is written to
`docs/plans/review/step5c-plan-fixup-review-codex.md` from your stdout.
