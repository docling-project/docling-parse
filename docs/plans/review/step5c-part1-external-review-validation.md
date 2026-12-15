# Step 5c part 1 — validation of the external review (Codex)

Review: `review/step5c-part1-external-review-codex.md` (REQUEST CHANGES, two P2, one P3), range `c1ed750..20c7c19`.
Each claim was checked against the code at `ae0d836`. Probes ran on the gate's tip package (`/tmp/step5c1/pkg-tip`)
and the in-tree module; the scripts are in `/tmp/v5c1/`. No full suite, no corpus run.

## Verdict

All three findings are **legitimate and introduced by part 1**. All three are small. Fix all three in the part 1
fix-up, with the L211/L212 box fix. None blocks on its own, but finding 1 breaks a sentence the spec states
outright, and findings 2 and 3 are wrong public text.

| # | Review | Class | Origin | Call |
|---|---|---|---|---|
| 1 | Appearance and soft-mask roots escape the 32-form count | **LEGITIMATE** | introduced (`459e6d0`) | fix now |
| 2 | Spec says pages are "counted across its runs"; the engine counts per run | **LEGITIMATE-MINOR** | text introduced (`29c8cd0`); the reset is pre-existing | fix now (text only) |
| 3 | B57 "nine tenths at the end of the run" is overstated | **LEGITIMATE-MINOR** | introduced (`9b2fe6d`, `68f7f2c`) | fix now (text only) |

## Finding 1 — the form count misses two entries (LEGITIMATE, introduced, fix now)

**The code.** The guard lives only in `do_form` (`src/parse/pdf_decoders/stream.h:2026-2041`): a `thread_local`
stack `forms_drawn`, a cycle check (`DAMAGED`) and a depth check at 32 (`OVER_LIMIT`). Two places decode a form
stream without `do_form`:
- the annotation appearance, `stream_decoder.decode_and_interprete(ap_stream, …)` at `src/parse/pdf_decoders/page.h:1308`;
- the soft-mask group, `mask_decoder.decode_and_interprete(group, …)` at `src/parse/pdf_decoders/stream.h:2481`.

Their root form is never pushed, so it is not counted. The forms it draws go through `do_form` and are counted.
The other direct callers are not forms: page content (`page.h:669`), `do_form` itself (`stream.h:2156`) and Type 3
glyph procedures (`stream.h:2312`, their own cap of 8).

**Reproduced** (`/tmp/v5c1/probe_depth.py`, tip package, parser): a chain of n forms

| Entry | 32 | 33 | 34 |
|---|---|---|---|
| page content (`Do`) | ok | `OverLimitError` | `OverLimitError` |
| annotation appearance (`/AP /N`) | ok | **ok** | `OverLimitError` |
| soft-mask group (`/SMask /G`) | ok | **ok** | `OverLimitError` |

The spec says the cap holds "wherever the form is drawn: page content, an annotation appearance, a Type 3 glyph, a
tiling cell or a soft-mask group" (`docs/api/spec.md:118-120`). So this is a contract gap in code part 1 added. It is
not a crash risk: the gap is one level per entry, soft masks do not nest (`stream.h:2337`), and Type 3 (8) and tiling
(4) have their own caps. It is in scope because it is introduced (L42 (a)).

The cycle cases stay correct without the fix (the reviewer saw `DamagedError`; a root that draws itself is caught
one level later, in `do_form`).

**Smallest fix** (C++ core only, `stream.h` and `page.h`):
1. Move `forms_drawn` and `max_form_depth` out of `do_form` to one place both files see (a small RAII helper in
   `stream.h`, e.g. `form_level(QPDFObjGen id)`: throws `OVER_LIMIT` when 32 are already on the stack, else pushes
   and pops in its destructor). `do_form` keeps its cycle check, then uses the helper.
2. Wrap the two direct calls in that helper: `page.h:1308` with `ap_stream.getObjGen()`, `stream.h:2481` with
   `group.getObjGen()`.

Use the **depth check only** at the two entries, not the cycle check. Reason: a form used as its own soft-mask group
inside itself terminates today (a mask inside a mask is not applied, `stream.h:2337`); a cycle check at the entry
would make that page fail as `DAMAGED`, an output change nobody accepted. Pushing the id still lets `do_form` see
it, so real cycles fail as before. The soft-mask `catch(const page_error&) { throw; }` (`stream.h:2495`) already
lets the `OVER_LIMIT` through.

No ABI, binding or spec change: the spec already says what the fixed code does. All four languages get it through
the shared decoder, parser and editor `page(n)` alike.

**Test (fails without the fix).** A new fixture from `tests/conformance/make_fixtures.py` (do not change
`form_deep.pdf`; its rows stay): page 1 an appearance chain of 32 forms (root + 31), page 2 of 33; page 3 a soft-mask
chain of 32, page 4 of 33. The probe's `chain_pdf` builds them; note the appearance root resolves `/F` through the
page's `/XObject` resources, because `decode_annot_appearance` passes `page_xobjects` (`page.h:1286`), not the
appearance's own. Rows: `page_error` on pages 1-4 in `slice.tsv` (ok, `over_limit`, ok, `over_limit`) and
`editor_page` on the same pages in `editor.tsv`. The existing verbs run in all four runners; no runner code changes.
Without the fix pages 2 and 4 read `ok`. Optionally add the fixture to `tests/test_unit_form_recursion.py`, which
runs it in a child process (not needed for proof).

## Finding 2 — "counted across its runs" is false (LEGITIMATE-MINOR, fix the text now)

**The code.** `maybe_release_native_memory` counts `total_processed_pages`
(`src/engine/docling_threaded_base.h:898-911`). `reset_after_completion` stores 0 (`:775`). `end_run` always ends in
`reset_after_completion` (`:1097`), and so do the other run ends (`:578`, `:591`). So the count restarts with every
run. The reset is older than part 1; part 1 only wrote the wrong sentence. The scoping started it: "The count is per
engine and runs across runs" (`review/step5c-part1-scoping.md:223-224`).

**The wrong text is in two places**, not one: `docs/api/spec.md:201` and the C header comment
`include/docling_pdf.h:247` (the review missed the header). `bindings.rs` does not copy the comment (plain `/* */`),
so bindgen output does not change. The C++, Python and Rust docs do not repeat the claim.

**Smallest fix:** in both places, replace "counted across its runs" with "counted within each run (the count restarts
with every run)". No code change.

**Test.** A text fix has no test that fails without it. The reviewer's two-run case pins the behaviour, cheaply: in
`release_case` (`tests/c/c_consumer.c:3196`), one parser, two runs over `pages.pdf` with n = 3 gives 2 records
(1 + 1); counting across runs would give 3. Worth adding if the host wants the per-run contract held; not required.

**The owner's call (Q, optional):** keep per-run counting (recommended: no engine change, matches the code since
before part 1), or count across runs (an engine change). Per-run means a caller that runs one short document per run
with n larger than the document never releases. The B57 measurement used one long document per run, so it holds
either way.

## Finding 3 — B57 overstates the run-end gain (LEGITIMATE-MINOR, fix the text now)

**The numbers** (`review/step5c-part1-b57-memory.md:40-65`, `2216123.pdf`):

| Mode | RSS at run end, n = 0 → 128 → 16 | Lower by | RSS after unload, n = 0 → 128 → 16 | Lower by |
|---|---|---|---|---|
| parse | 786 → 530 → 276 MiB | 33 %, 65 % | 624 → 368 → 114 MiB | 41 %, 82 % |
| render | 1,684 → 592 → 349 MiB | 65 %, 79 % | 1,522 → 431 → 187 MiB | 72 %, 88 % |

So at the end of the run the reduction is a third to four fifths; "nine tenths" (88 %) is only after `unload`. The
review is right.

**Where it is wrong:** `docs/api/spec.md:205-206`, the report's spec sentence `review/step5c-part1-b57-memory.md:93-94`,
the part 1 summary ("B57:" paragraph) and the gate's commit table row for `68f7f2c` in
`review/step5c-part1-implementation-report.md`, and ledger L210. The ledger row is history; the fix-up's own row can
record the correction instead of editing L210.

**Smallest fix:** "the memory still held at the end of the run by a third to four fifths (n = 128 to 16), and after
`unload` by up to nine tenths". No test.

## The eight backlog candidates

None is introduced in a way that must be fixed in part 1, except candidate 8, which the owner has since decided
(L211, L212).

| # | Candidate | Class | Origin | Call |
|---|---|---|---|---|
| 1 | Rotated-page boundary filter reads the turned box | LEGITIMATE-MINOR | pre-existing, upstream | Post-v1 backlog. Commit 5 re-derives the box after the filter on purpose; output equal to 7.28.0 |
| 2 | Legacy `pdf_errors` lacks `internal` / `over_limit` | LEGITIMATE-MINOR | introduced, harmless | part 2 (its one Python editor replaces this one). The legacy editor falls back to `UNKNOWN` (`docling_pdf/_pdf_document.py:111-113`), which is what those causes read before part 1 (and form chains used to crash). No regression |
| 3 | Type 3 and tiling guards skip quietly; the form guard fails the page | OVER-CAUTIOUS as a fix-now item | plan's choice (L205 (2)); the two quiet guards are pre-existing | Post-v1 backlog. Both quiet caps are bounded (8 and 4, `stream.h:2220`, `:187`); no crash. Making them fail the page would change output, the owner's call later |
| 4 | No `UNSUPPORTED` page error comes from a content stream | NOISE (informational) | upstream (qpdf warns) | record only; the category stays valid for other causes |
| 5 | `pdf_compat` passes passwords outside `Source` | LEGITIMATE-MINOR | pre-existing | part 2 (the pypdf shim moves onto `Source`, per the review prompt). Checked: commit 8 adds `alternatives` with default `{}` (`docling_threaded_base.h` `load_document_from_buffer`), so the compat path passes the password unchanged, as before |
| 6 | Two launcher-cache tests fail locally | NOISE (environment) | pre-existing | no item; already known |
| 7 | CentOS Stream 10 `libutf8proc.pc` says 2.5.0 | LEGITIMATE-MINOR | pre-existing, packaging (upstream) | Post-v1 backlog or the packaging/CI step. The B57 report says the `checks.yml` RHEL 10 job would fail the same way on that image; CI has never run, so it blocks nothing in part 1, but whoever first turns CI on will meet it |
| 8 | Widget `/Rect` stored inverted keeps the inverted box | decided | pre-existing, upstream | **fix now** (L211, L212), below |

## The L211/L212 box fix

**Where the boxes are made.** `src/parse/pdf_decoders/page.h`: `add_page_hyperlink_from_annot` copies the `/Rect`
numbers into `hyperlink.x0 … y1` (`:974-977`); `add_page_widget_from_annot` into `widget.x0 … y1` (`:1029-1032`).
Nothing orders them on an unrotated page. On a rotated page the `rotate()` of both items already swaps them into
order (`src/parse/page_items/page_widget.h:75-86`, `page_hyperlink.h:55-66`); `page.h:1420` returns early for
`/Rotate 0`.

**Smallest change.** After each of the two blocks, the same two lines `rotate()` uses:
`if(x1 < x0) { std::swap(x0, x1); }  if(y1 < y0) { std::swap(y0, y1); }` (on `widget` and `hyperlink`). About four
lines in one file. Leave the local `bbox` array alone (see "other output" below). Rotated pages give the same
numbers as now (the bounding box of two corners does not depend on their order).

**Tables and languages.** The `WIDGETS` and `HYPERLINKS` tables (`src/capi/docling_pdf.cpp:1977-1978`), so C, C++,
Python and Rust all at once, for the parser and the editor's `page(n)` (same decoder), and the legacy JSON
(`page_item::get()`) path. No ABI, binding or stub change.

**Spec text to update:** `docs/api/spec.md:755` and `:767` ("the widget's `/Rect`" / "the link's `/Rect`", add
"ordered: `x0 ≤ x1`, `y0 ≤ y1`, L211, L212"), and `:1091-1093`, the editor/parser route difference "a link whose
`/Rect` is stored reversed keeps that order here … (78 links on 25 pages)": after the fix both sides are ordered, so
that difference is gone. `tests/test_regression_editor_parity.py:11` and `:168-178` (`_known_route_differences`
item 1) describe the same difference; its count only prints, no assert, so nothing fails, but the text and the
normalising branch become dead and should go with the fix (a related change).

**Tests (each fails without the fix):**
- **Widget, `fillable_form.pdf` p. 1.** The corpus file is not tracked (`tests/data/**` is ignored). Add to the
  existing `test_fillable_form_widget_field_identity` (`tests/test_regression_parse.py:188`) one assertion that every
  widget has `x0 <= x1` and `y0 <= y1`. Without the fix one widget has `y0 = 77.0959 > y1 = 63.058`.
- **Link (and widget) with an inverted `/Rect`: no fixture exists; make one.** The corpus has no parser-side inverted
  link (qpdf's one-page copy normalised the 78 the editor saw), and `content.pdf` / `rotated.pdf` store theirs in
  order. Probed (`/tmp/v5c1/probe_rect.py`, in-tree module): a one-page file with `/Link /Rect [200 520 72 500]` and
  `/Widget /Rect [272 420 72 400]` comes out inverted in **both** the parser and the editor today, so it proves the
  fix on both routes. Add it as a `make_fixtures.py` function (e.g. `inverted_rect.pdf`, page 1, `/Rotate 0`) with
  `slice.tsv` rows: `axis_box 1 widgets 1`, `axis_box 1 hyperlinks 1` (the verb from commit 5, all four runners),
  plus `f64` rows pinning `x0 = 72`, `y0 = 400` (widget) and `x0 = 72`, `y0 = 500` (link).

**Other output it changes.**
- The regression reference: exactly **one** record. A scan of all 1,021 parse references found one inverted box, the
  `fillable_form.pdf` p. 1 widget (1 of 59); no inverted link. `verify_widgets` compares the box, so
  `test_regression_parse` fails on that page until its reference is refreshed (`tests/update_groundtruth.py`, into
  the local dataset `tests/data_utils.py` names). The host must do that in the fix-up.
- Parity against 7.28.0: the `fillable_form.pdf` p. 1 widgets row now differs (y0/y1 swapped). It is the accepted
  change of L211; the gate's list needs it as a named class, or `parity.py` orders 7.28.0's box before it compares.
  The axis-box check's one new-side finding goes to 0. bo767 sample: no inverted widget or link (gate: 0).
- The editor's `page(n)`: the 78 links on 25 corpus pages that read reversed now read ordered, equal to the parser.
- **Not changed** if only the reported fields are ordered: render output, appearance placement and the shapes. The
  appearance fit already orders the `/Rect` (`page.h:1186-1189`). See the owner's question below for what the raw
  `bbox` still feeds.

## Seen in passing (not findings, not checked against 7.28.0)

- `decode_annot_appearance` resolves an appearance's `Do` names through the page's `/XObject` resources, not the
  appearance's own `/Resources /XObject` (`page.h:1231-1286` reads fonts, colour spaces, ExtGState, shadings and
  patterns only). Pre-existing; a possible Post-v1 backlog item if 7.28.0 does the same.

## The owner's decisions

1. **Finding 2:** keep counting per run and fix the text (recommended), or count across runs (engine change).
2. **Box fix, scope beyond L211/L212 (recommend: no, backlog).** The raw `bbox` array still feeds three things that
   the minimal fix leaves as stored: the light-blue text-field overlay instruction (`page.h:1046-1054`), the
   appearance anchor when the appearance has no `/BBox` (`page.h:1165-1168`), and the widget frame check
   (`page.h:1335-1345`: with an inverted `/Rect` the height is negative, so the frame is never dropped and is
   painted). Ordering `bbox` itself would change the render (and possibly shapes) of such widgets, e.g. the frame
   of the `fillable_form.pdf` p. 1 widget would no longer be painted. That is an output change beyond "only the
   order of the box's numbers" (L211 (2), L212).

Nothing else here changes output beyond L205, L207, L211 and L212.
