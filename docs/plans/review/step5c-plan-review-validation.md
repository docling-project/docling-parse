# Step 5c plan review: validation

Review: `step5c-plan-review-codex.md` (Codex, APPROVE WITH CHANGES, 5 findings: four P2, one P3).
Prompt: `step5c-plan-review-prompt.md`. Checked against the plan, the ledger and the code at `5de6754`
(branch `docling-pdf`). The review made no change to any file (modification check clean). No fix is applied here;
this file only classifies the findings and proposes the fixes.

Classes: LEGITIMATE (BLOCKER / MAJOR / MINOR), OVER-CAUTIOUS, WRONG, and USER DECISION where acting on the finding
would change or extend an owner decision (L184–L200 are the owner's; a review can only flag a conflict).

## Finding 1: which box do the document-level destination points use?

**Classification: LEGITIMATE (MAJOR) and USER DECISION (new question Q56).**

Checked:
- L197 (1) puts every parser value in the page frame, with the origin at the bottom-left of the visible box, "the
  `page_boundary` box, the crop box by default". The box is a per-request option
  (`dpdf_request_set_page_boundary`, `include/docling_pdf.h:308`).
- Outline, named and open destinations come from `dpdf_parser_document_info` (`include/docling_pdf.h:256`), which
  takes no request, so no box choice reaches it.
- Today the destination reader takes the page size from the crop box (`src/parse/qpdf/outline.h:329-330`) and
  builds its frame from the media box and the rotation (`outline.h:430-446`).
- The plan's test (part 2, the page-frame row) uses only a crop box offset page with the default box. So a
  "subtract the crop origin" fix passes it, while a page decoded with the media box reads its text in another
  frame than the destination points.
- The review's example is right: on an unturned page with crop origin (50, 60), the user point (100, 500) is
  (50, 440) in the crop frame and (100, 500) in the media frame.

L197 does not say which box a value without a request uses. Picking one fills in an owner decision, so it goes to
the owner.

**Proposed question Q56:** "Which box do outline, named and open destination points use, since document-level
data has no request?" Options:
- (a) Always the crop box (the default page frame), named in every docstring. A client that decodes pages with
  another box maps the point itself: the raw destination `arguments` stay in PDF user space (host reading (1)),
  and the page's `from_user_space()` puts them in that page's frame. No new API.
- (b) A box argument on `document_info`, in all four languages: new API, and the snapshot then depends on it.

Recommendation: (a). It needs no new API, matches the default every current caller uses (Docling reads with the
crop box), and the raw arguments plus the converter cover the other boxes.

**Proposed fix after the answer:** state the rule in the part 2 page-frame row and in the docstrings; add one test
on the same offset page decoded with the media box. For (a) it shows the page values move and the destination
point maps through `from_user_space(arguments)` to the page's frame; for (b) it shows both boxes give matching
points.

## Finding 2: the allowed-difference lists are per part, not cumulative

**Classification: LEGITIMATE (MINOR).** Wording only.

Checked:
- The common exit allows only "the changes listed for the part" (plan, "Exit of every part").
- Part 2's list does not repeat part 1's changes (the axis box, the error categories, `step`).
- Part 3 says "none in page output", though part 2's boxes and destination points stay changed.
- The differences the parity run already accepts are not listed at all: `review/audit-1-runtime-evidence.md` §2.1
  classes 1 (raw XMP, L87), 2 (raw link URIs, L141), 4 (the old model's image-size guard) and 5 (the rotation field,
  confirmed by L195 (2)).

Read strictly, parts 2 and 3 cannot pass. Read loosely, the implementer picks which differences count, against
L139 and L143.

**Proposed fix:** say once, in the common exit, that the allowed differences are the audit-1 classes 1, 2, 4 and 5
(each with its ledger source), plus every change approved for this part and the earlier parts. Change part 3's
"none in page output" to "no further page-output changes".

## Finding 3: the parity script does not compare the axis box or destination points

**Classification: LEGITIMATE (MAJOR). The "perturbation self-check" part of the fix: OVER-CAUTIOUS.**

Checked in `review/bench/audit-runtime/parity.py`:
- The cell rows compare the four corners, text, fonts, rendering mode, direction and widget flag
  (`CELL_FIELDS`, line 68); the axis-box columns are not read.
- The outline compares title, level and target page only (`toc_old`, `toc_new`, lines 429-446). Destination
  coordinates are not compared, and named and open destinations not at all.
- The `geometry` boxes are compared (lines 336-338, 374), so their move is caught and needs its mapping.

So the exit "the parity run shows no difference except the listed changes" cannot show that the axis-box and
destination changes are right on the corpus. The fixture rows prove the formula on a few pages, not the corpus.

**Proposed fix:**
- Part 1 adds to the parity run an axis-box check: on every new cell, the box equals the bounds of its four corners.
  7.28.0 has no such columns, so this is a check of the new side, not an old-to-new comparison.
- Part 2 compares outline, named and open destination points through the documented old-to-new mapping.
- Keep every existing comparison.
- The review also asks for a deliberate-breakage run of each new comparison. That is more than L40 asks: the
  fixture rows with known values (the B97 page, the `/Rotate 90` page) already fail if the comparison or the
  change is wrong. Not needed.

## Finding 4: the memory-option test passes when the option does nothing

**Classification: LEGITIMATE (MINOR).** A test gap in the plan, no change of scope.

Checked:
- The public parser builds its engine with a default `decode_config` (`src/capi/docling_pdf.cpp:182-183`).
- The engine releases memory only when `config.release_native_memory_every_n_pages > 0`
  (`src/engine/docling_threaded_base.h:887-900`).
- The plan's tests (a negative value refused, a positive value gives the same pages) both pass if the value is
  validated and then dropped. That breaks the plan's own rule that a test fails when its change is missing.

**Proposed fix:** add one native test, through the public API, that counts the release calls: none at 0, one every
n pages at n. State that B57's Linux measurement runs through the public option, not through the old
`run_scaling` flag. No memory figure is required.

## Finding 5: L198 still says "serial commits on `main`" without an L200 mark

**Classification: LEGITIMATE (MINOR).**

Checked: the reasoning column of L198 (ledger) says "serial commits on `main` (U7)". L200 asks that every rule
which says so be marked. U7, `HOST-PROMPT.md` and the plan's process line are marked. L198's sentence restates
the rule.

**Proposed fix:** append "_(L200: on `docling-pdf`)_" to that clause; the rest of L198 stays as written.

## What the review confirms (checked, no action)

- L199 is carried exactly in the part 2 annotation row, and Q55 is closed.
- Both host readings under part 2 stand.
- Every master phase 2–3 step is in one part, and the order holds: error categories before caps, the one editor
  and the page frame before the annotation table, the memory option before the `run_scaling` port, the freeze
  list last.
- The backlog items keep their sources; those fixed before v1 are marked.
- 5d holds the old release text and master 4.1–4.9, D10 at 5d, the one upstream port, then the freeze.
- The process rules hold.

## Summary

| # | Finding | Classification | Action |
|---|---|---|---|
| 1 | Box for document-level destination points not stated; the test covers only the crop box | LEGITIMATE (MAJOR), USER DECISION | Ask Q56 (recommend (a), the crop box); then fix the plan row, docstrings, one media-box test |
| 2 | Allowed differences per part, not cumulative; audit-1 baseline classes missing | LEGITIMATE (MINOR) | Cumulative wording; list classes 1, 2, 4, 5 with sources |
| 3 | Parity run omits axis box and destination points | LEGITIMATE (MAJOR); self-check part OVER-CAUTIOUS | Extend the parity run in parts 1 and 2; no breakage run |
| 4 | Memory-option test passes when the option is dropped | LEGITIMATE (MINOR) | One native release-count test; B57 through the public option |
| 5 | L198's "commits on `main`" not marked | LEGITIMATE (MINOR) | Add the L200 mark |

No BLOCKER and no WRONG finding. One question for the owner: Q56 (finding 1). Nothing goes to the backlog.
