# Step 5c plan fix-up check: validation

Review: `step5c-plan-fixup-review-codex.md` (Codex, APPROVE WITH CHANGES, one P2 finding). Prompt:
`step5c-plan-fixup-review-prompt.md`. Checked against the fix-up commit `c19bb4b`. The review made no change to any
file (modification check clean).

## Finding 1: master step 3.10 reads as if the page boxes also used the crop box

**Classification: LEGITIMATE (MINOR), introduced by the fix-up.**

Checked: the fix-up wrote in the master report's step 3.10 "`geometry` boxes and the outline, named and open
destination points move to P, always on the crop box (L202)". The clause can be read as applying to both subjects.
L202 covers only document-level destination points, which have no request; the `geometry` boxes follow the request's
`page_boundary` box (L197 (1)). The plan's part 2 row already says this right; only the master report's row is off.
No owner decision is touched.

**Fix (applied):** "`geometry` boxes move to the request's P; the outline, named and open destination points move to
P on the crop box, always (L202)".

## What the review confirms (no action)

Findings 1–5 of the plan review are fixed as validated; L202 is carried faithfully in the ledger, the master report
and the plan; nothing else changed; no private data. The class 4 source (L3) is the right ownership reference; the
direct evidence stays `audit-1-runtime-evidence.md` §2.1.

Round 2: a read-only check of this fix only, `step5c-plan-fixup2-review-prompt.md`.
