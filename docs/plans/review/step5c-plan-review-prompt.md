# Step 5c plan review (read-only)

You are an independent reviewer of a plan amendment for the docling-pdf refactoring. The repository is the current
working directory, on branch `docling-pdf`. You have no access to the conversation that produced the amendment, so judge
only what is written down, and check facts against the files.

**Do not modify, create or delete any file. Do not commit.** You may read files and run read-only commands. Your
stdout is the review.

## Context

docling-pdf is a fork of docling-parse (v7.28.0, `2c1d106`) that is being turned into a standalone native PDF
library: a C ABI, a header-only C++ SDK, a nanobind Python binding and Rust. Steps 0 to 5b are approved. A post-5b
audit followed, and the owner answered its decisions (ledger L184–L197). The plan was then revised (L198):
- The old step "5c — Release" does not start yet, because the audit decisions change the API before the ABI freeze.
- A new step **5c — API completion** comes first, in three parts built from the master report's §5 phases 2 and 3.
- The release step is renamed **5d — Release**: the old "5c" text plus the master's phase 4, the one upstream port
  and the ABI 1 freeze.
- One conflict found while drafting went to the owner as Q55.
- The owner then answered Q55 (L199): one annotation table, the same rows in parser and editor keyed by position,
  the raw `/Rect` in PDF user space on every row, and a page-frame rect on the parser's rows.
- The owner moved the work to the branch `docling-pdf` of the public fork, with an upstream draft pull request for
  inspecting the diff (L200). Serial commits now go on `docling-pdf`, not `main`.

Your verdict gates the start of 5c part 1.

The owner's rules that bind the plan:
- **U1:** every API change lands in all four languages.
- **L139 (fidelity), L143:** output matches 7.28.0 to the letter and the pixel, or the difference is explained; only
  the owner accepts a difference.
- **L42:** port, not bug hunt. **L70:** do not change what does not need changing.
- **L188:** no new limits that docling-parse did not have, before v1.
- **L189:** decisions go by the existing docling-parse consumers; keep the capability.
- **L176:** few stops; a step runs in 2–3 large parts.
- **L40:** tests are proportional to the claim; the full suite once per step.
- **U7, L200:** serial commits on the branch `docling-pdf` (was `main`), an external review gate per step. User decisions stay the user's: an open point
  gets a Q-number.

## Resources (read these)

- `docs/plans/LEDGER.md` is the source of truth. Read:
  - **L184–L200** in full;
  - the entries they cite or supersede: L42, L60, L70, L74, L80, L139, L143, L158, L176, L182, L183;
  - the Post-v1 backlog B1–B98, especially B32, B35, B57, B59, B74, B88–B98;
  - the open questions Q54, Q15, Q44, Q45, and Q55 (answered by L199);
  - the step log rows "Post-5b audit", "5c — API completion" and "5d — Release".
- `docs/plans/standalone-multilanguage-bindings.md`: the section **"Amendments after step 5b"**, with its part
  **"Post-audit sequence: steps 5c and 5d"** (under review), and §14 "5c" (the old release text, now 5d). The rev 1
  and rev 2 files beside it are frozen history; do not judge them.
- `docs/plans/review/audit-0-master-report.md`: the status board. §2 is settled, §3 is open, §4 lists facts still to
  measure, §5 is the work order the parts are built from.
- `docs/plans/review/audit-6f-coordinate-conventions-survey.md` (the evidence for D13, L197), and
  `audit-6d-crops-coords-images-explained.md` §0.1 and §1 (the frames and the offset bug B97).
- For the other decisions, as needed: `audit-6-0-user-questions.md`, `audit-6a-render-geometry-options.md`,
  `audit-6b-content-model.md`, `audit-6c-rotated-text-cells.md`, `audit-6e-d4-dead-paths-explained.md`,
  `audit-1-runtime-evidence.md` §2.1 (the parity run), `audit-5-decisions-hardening-agents-md.md` §2.1.
- `docs/plans/HOST-PROMPT.md`, section "Current task".
- The code at HEAD when a plan statement names a file, symbol or test.

## What to check

1. **Fidelity to the owner's decisions L184–L200.** For each decision, find where the plan carries it out.
   - Is every decision and every part of it in the plan, in the right part and with its exact scope?
   - Is anything there that no decision asks for (invented scope, an option the owner did not choose)?
   - Is a settled decision asked again, or turned into an open question without cause?
   - Check D13 (L197) closely: the page frame for every parser value, the `geometry` boxes and destination points
     included; the editor and the pypdf shim in PDF user space; the converters in all four bindings; every
     docstring names its frame.
   - Judge the two "host readings" under part 2.
   - Check that the annotation item carries L199 exactly (one table, the same rows in parser and editor keyed by
     position, the raw `/Rect` in PDF user space on every row, a page-frame rect on the parser's rows), and that it
     fits D18 as refined and L197.
   - Check that every process rule that said "commits on `main`" now says `docling-pdf` and is marked L200
     (ledger, `HOST-PROMPT.md`, the plan's post-audit process line).
2. **No silent contradiction.** Does the amendment contradict an earlier settled entry (ledger row, plan text,
   master §2) without a supersession mark? Check the "5c" → "5d" renaming (L198 (2)) for places that now read
   wrong.
3. **Part split and order.**
   - Is each master §5 phase 2–3 step in exactly one part?
   - Are the dependencies inside and between parts stated, and right? For example: error categories before the
     caps, the one Python editor before the annotation table, the memory option before the `run_scaling` port, the
     final API before the freeze list.
   - Does any part need something that only a later part or 5d delivers?
4. **Exit criteria and tests.**
   - Can each exit be checked by a reviewer: all four languages (U1), the parity run with its listed exceptions?
   - Does each allowed output change name the decision that allows it, and is any approved change missing from the
     lists, or any unapproved one present?
   - Is each test proportional to its claim (L40), and would it fail if the change were missing?
   - Is a reference-data change kept from being adjusted silently (L139)?
5. **Sizes.** Are the part sizes realistic, given the master's per-step sizes and the work each change needs in
   four languages?
6. **Deferred items.** Is every item the decisions defer after v1 in the backlog with its source (for example
   B88–B96, B98)? Is any backlog item the plan now fixes before v1 marked so (for example B32, B35, B59, B74, B97)?
   Is any deferred item silently dropped?
7. **5d and outside the plan.** Does 5d hold §14's old "5c" text and every master phase 4 item, with D10 decided
   there, the single upstream port (PR lock, then archive, L191) and the freeze last? Does the plan point to the
   Docling effort's task list (master §5 phase 5) and keep it out of scope (L192)?
8. **Process rules unchanged.** The review gate per step, user decisions as Q-numbers, serial commits on `docling-pdf` (L200),
   at most two subagents, and the scan for local paths and personal data before every push (L186).

## Known caveats (do not report these unless you disagree with the reasoning)

- CI has never run; the rest of D10 (CI, x86-64) is decided at 5d by the owner (Q54).
- The dataset is not published; publication is owned by the owner at 5d (L175).
- The plan's §14 text is approved history. The amendment overrides it by date and says so; it is not rewritten.
- Report statements made before L197 that say "5c" for the release step are covered by L198 (2).

## Output

Give a verdict: **APPROVE**, **APPROVE WITH CHANGES**, or **REJECT**. Then list numbered findings, most severe first.
Each finding gives:
- a severity: P1 blocking, P2 should fix, or P3 minor;
- `file:line` evidence;
- what is wrong, and the decision or rule it breaks;
- a concrete fix.

Say what you read and ran. The review is written to `docs/plans/review/step5c-plan-review-codex.md` from your
stdout.
