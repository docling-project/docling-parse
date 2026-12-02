# Step 4e external review: validation

Review: `review/step4e-external-review-codex.md` (Codex, REQUEST CHANGES, four P2 findings) of `e2a6a28..6d7d420`
(4e.1–4e.4). Validated at `9a02391` against the code, not the reports. Probes ran from `/tmp/step4e-val/` (`p1.py`
append password flag, `p3.py` views across refused edits, `p3b.py` a detached page across edits and close, `p4.py`
metadata partial failure, `parity_restored.py` the restored parity test) against the installed package
(`uv run --no-sync`), on the conformance fixtures only, no corpus. Nothing in the repo was changed except this file.

| # | Finding | Classification | Origin | L42 | Action |
|---|---|---|---|---|---|
| 1 | `append()` loses `password_supplied` | **LEGITIMATE-MINOR** (reproduced; error flag only) | **4e.2a** (`77530b2`, C++ `append`); exposed in Python by 4e.3 | (a) introduced; 4e, not 4f | **fix now** (one call site) |
| 2 | the 4c.3 render parity test stopped requesting eager renders | **LEGITIMATE-MINOR** (true, but 1 of 466 documents, not "whole-document cases") | **4e.3** (`8ea8120`) | (a) introduced | **fix now** (revert one line) |
| 3a | the b5 proof has no edit after the decode | **LEGITIMATE-MINOR** (proof gap; behaviour correct by probe) | **4e.1** (`54ea9bf`), never extended in 4e.2a | (b) the step's accepted proof (b5) | **fix now** (test only) |
| 3b | `unchanged` checks bytes and page count, not the generation | **LEGITIMATE-MINOR** (proof gap; behaviour correct by probe) | **4e.1 / 4e.2a** runners; spec §11 dropped the generation silently | (b) scoping §3.6/§5 | **fix now** (test + one spec clause) |
| 4 | `add_metadata` refusal can leave earlier keys written | **LEGITIMATE-MINOR** (reproduced, legacy too) | engine **pre-existing** (`f906bc4`); spec overclaim **4e.2b** | engine: backlog; spec: (a) | spec sentence now, **B46**; no row |

No finding needs a user decision: none changes the API. The choices left (3b: one runner or four; 4: a row or none)
are the host's.

## Finding 1: `append()` and `password_supplied`

**Code.** `PdfEditor::append` (`include/docling_pdf.hpp:1725-1736`) sends its failure through the generic `edit()`
(`:1962-1967`), whose `detail::check` throws a `PasswordError` with `password_supplied = false` (`:109`, default).
Every other call that loads a `Source` uses `Source::throw_load_error` (`:1166-1170`: `has_password()`):
`page_count` (`:1179`), `Parser::load` (`:1383`), `PdfEditor::open` (`:1995`). Rust's `append`
(`rust/docling-pdf/src/editor.rs:536-537`) maps through `source.load_error(e)` (`run.rs:64-71`) and is right. C has no
flag (the caller asks `dpdf_source_has_password`). Python's `append` (`src/python/native.cpp:1361-1366`) calls the
C++ method, so it inherits the defect. Introduced with the C++ `append` in 4e.2a (`77530b2`; `git log -L`).

**Reproduced** (`p1.py`, `encrypted.pdf` into `editor.pdf`):

| call | password | error | `password_supplied` |
|---|---|---|---|
| `_native.PdfEditor(source=…)` | `"wrong"` | `PasswordError` | True |
| `_native.PdfEditor.append(source=…)` | `"wrong"` | `PasswordError` | **False** |
| legacy `PdfEditor.append(source=…, password=…)` | `"wrong"` | `PdfPasswordError` | True |
| all three | none | password error | False |

Today's Python (`_pdf_document.py:965-1003` → `_import_source` → `_load_error`, `:752`) reports True, so this is a
regression against L99 Q22's spec, not a 4f item: L99 Q24 moves password *candidates*, output password preparation
and `set_encryption` (O6) to 4f; the source's own password is 4e (scoping §3.1: "One password: the source's").
No conformance row could see it: the only row (`editor.tsv:216`, `append encrypted.pdf`, no password) expects False,
and the `edit` verb of the C++ runner passes no `password_supplied` (`test_sdk_conformance.cpp:884-887`).

**Fix (smallest).** In `append`, replace `edit(...)` with the pattern `open` uses:
`dpdf_error_t* err = nullptr; const dpdf_status status = dpdf_editor_append(…, &err); if(status != DPDF_OK) { source.throw_load_error(status, err); }`.
Non-password categories are unaffected (`throw_error` uses the flag for `password` only).

**Test.** One test in `tests/test_unit_native_editor.py`: `append(source=Source.from_file(encrypted, "wrong"))` raises
`PasswordError` with `password_supplied is True`, and without a password `is False`. It exercises the C++ method
through Python. **Bite:** the test against today's code fails on the True assertion (as `p1.py` shows). No Rust or
TSV change (Rust is right; a TSV token for a source password would touch four runners for one bit).

## Finding 2: eager rendering in the 4c.3 parity test

**Code.** `test_native_render_and_images_match_legacy_on_the_corpus`
(`tests/test_regression_native_parity.py:479-542`, a 4c.3 test) built
`dp.PageRequest.all(doc, **options)` with `options = {renderable, keep_image_bytes, eager: RenderConfig(scale=1)}`.
4e.3's `8ea8120` (the commit adding the editor parity test) changed that line to
`dp.PageRequest.all(doc, True, keep_image_bytes=True)` (`:513`), dropping `eager`; nothing in the commit message or
report says why. `_compare_render` (`:453-457`) still labels its first comparison "eager".

**Scope, measured.** The `.all` branch runs only for documents without a page restriction: **1 of 466** corpus
documents (`boe-a-2022-7191-p1.pdf`, 1 page); the other 465 take `PageRequest.pages(doc, selection, **options)`
(`:515`), which still requests eager renders. Eager rendering stays covered there and by `slice.tsv:301-312` (7 `eager`
rows, 2 `render_after_eager` rows) in all four runners. So the reviewer's "whole-document cases now render on the
caller thread" is literally true but is one page; "worker-render regressions can escape this test" is overstated.
It is still an unneeded change to an existing test (L70) that makes its label false.

**Fix.** Restore the line from `e2a6a28` (`dp.PageRequest.all(doc, **options)`). **Check:** mypy on the restored file
is clean (`mypy -c` on `parity_restored.py`: "no issues"; the only diff to today's file is that line), and
`git diff e2a6a28 -- tests/test_regression_native_parity.py` then shows no hunk inside the 4c.3 test. No corpus rerun
(the line is byte-identical to the one 4c.3 proved, L40); no bite (a revert).

## Finding 3: the two proofs

### 3a. Mutation after decode (b5)

**Code.** b5, accepted in L100 (scoping `:337`, §3.3 closure item (5)), is "decode → finalize → **edit that page
(rotate, set box, remove it)** → close and release the editor → render (scales 1 and 2) and every query equal".
`editor_page_after_release` (`tests/cpp/test_run_lifecycle.cpp:325-345`) decodes, in edited mode after
`set_output_options()` (`:335`), and releases; no edit follows the decode. `editor_pages_detached` (`:351-388`)
edits only output options. The 4e.1 report presents the release case as b5's proof; page edits did not exist until
4e.2a, which did not extend it. So the "edit" step of b5 was never run. Confirmed.

**Behaviour** (`p3b.py`, `slice.pdf`, `content.pdf`, `images.pdf`, read and edit mode): a page from `page(1)` keeps
the same render(1), render(2) and text hash after `draw_text`, `rotate_page(90)`, `set_page_box(crop)` and
`remove_page(1)` on its page, and after `close()`; a fresh `page(1)` after the edits differs (the edits are visible
to a new decode). So no defect; the gap is the proof's.

**Fix (smallest).** In `editor_page_after_release`, after the `page()` loop and before the editor's scope ends, edit
page 1: `editor.rotate_page(1, 90); editor.set_page_box(1, "crop", {0, 0, 100, 100}); editor.draw_text(1, "Zed", 10, 10); if(editor.page_count() > 1) { editor.remove_page(1); }`.
The comparison with the unedited `reference` stays as it is. **Bite:** move the four edits before the `page()` loop:
the case fails with "an editor page read after its editor's release" (the edits change render and text, as
`p3b.py`'s fresh-page column shows). Run: `ctest` `run_lifecycle` in `build-native`. No new sanitizer run: the
release case already frees every editor object under the address checker (4e.1), which is the stronger condition.

### 3b. Generation preservation

**Code.** Scoping §3.6 (a) and §5 define `unchanged` as "the written bytes, page count **and generation**"; L100
accepted the scoping. All four runners check bytes and page count only: C `expect_unchanged`
(`tests/c/c_consumer.c:1600-1625`), C++ (`test_sdk_conformance.cpp:884-895`), Python
(`test_unit_native_conformance.py:1059-1066`), Rust (`conformance.rs:1126-1140`). Spec §11 (`docs/api/spec.md:1136`)
promises only "the written bytes and the page count", so the narrowing happened silently in 4e.2a's spec text. The
generation is observable only through a view (§11 page views: a stale view reads `STALE_HANDLE`).

**Behaviour** (`p3.py`, `pages.pdf`, read and edit mode, a view of page 1 taken before each refused edit): the view
stays valid after 15 refused kinds (`remove_page`, `move_page`, `duplicate_page` ×2, `insert_blank_page` ×2,
`insert_page`, `append` ×5 incl. both password cases, `set_page_box`, `rotate_page`, `set_page_label`); bytes and
page count unchanged; control: a successful `remove_page(2)` makes it `StaleHandleError`. No defect.

**Fix (smallest).** C runner only, since the generation lives in the engine and the C layer checks it; every wrapper
forwards: in the `edit` verb, when the row expects `unchanged` and the document has pages, take
`dpdf_editor_get_page(editor, 1, …)` before `apply_edit` and require `dpdf_page_view_page_no` to succeed in
`expect_unchanged` (about eight lines; covers all 59 `unchanged` rows, 58 with pages). Spec §11: "the written bytes, the page count
and the generation (views taken before stay valid) are unchanged". **Bite:** `current_generation += 1;` as the first
line of `docling_editor::insert_blank_page`'s lambda (`src/engine/docling_editor.h:1547`): the row
`pages.pdf edit insert_blank_page 2 0 10` (`editor.tsv:205`) keeps its bytes, page count and `is_modified`, so only
the new check fails; restore, rebuild. (If `stage_edit`'s first-edit reset restores the generation, put the bump in
`move_page` after its `check_page` calls instead.) Host alternative: the same check in all four runners for symmetry
(four times the code, no extra behaviour covered), or one Python test over `p3.py`'s kinds.

## Finding 4: `add_metadata` partial failure

**Code.** `pdf_catalog_ops::set_info` (`src/edit/catalog_ops.h:113-142`, unchanged since `f906bc4`) creates `/Info`
if absent, then validates each key while writing (the map's key order), so an empty key after a valid one throws
after the valid one is written. Spec §11 (`docs/api/spec.md:1136-1146`, written in 4e.2a, extended to document edits
in 4e.2b `f15fdd6`) lists "an argument the engine refuses" under *refused before any change*, bytes unchanged.

**Reproduced** (`p4.py`, `docinfo.pdf`, `infos={".": "changed", "/": "bad"}`): native `InvalidEditError`, bytes
changed, `/.` written, as the first edit and as a second one; legacy `PdfEditor` the same (`PdfEditError`, bytes
changed). The existing row `docinfo.pdf edit add_metadata / x` (`editor.tsv:314`, one key) correctly stays
`unchanged`. Pre-existing engine behaviour, shared with legacy, not critical (L42 (c)): the caller gets an error and
the document stays valid and writable.

**Action.** Spec §11, *failed while changing*: "`add_metadata` checks each key as it writes it: a refused key leaves
the keys before it (in key order) written (B46)". Backlog **B46** below. No regression row: a row would pin a known
defect as expected behaviour, and the probe is the evidence (the reviewer's "add a regression case" is
over-cautious). No engine change (L42, L70).

## Backlog entry

| # | Source | Entry | Evidence |
|---|---|---|---|
| B46 | 4e review (finding 4) | A refused `add_metadata` can leave part of its change: `set_info` validates each key while writing, so `{".": "changed", "/": "bad"}` raises `INVALID_EDIT` with `/.` written and the bytes changed (first or later edit; legacy `PdfEditor` the same). Pre-existing (`catalog_ops.h:113-142`). Fix post-v1 by validating every key before the first write. | `review/step4e-external-review-validation.md` |

## Verification of the fixes, in total

`cmake --build` both build dirs; `ctest` `build-native` 12/12 and `build-py` 20/20 (C and C++ runners, `run_lifecycle`);
`uv sync --reinstall-package docling-pdf` and `pytest tests/test_unit_native_editor.py tests/test_unit_native_conformance.py`;
each bite once (finding 1: test before the fix; 3a: edits moved before the decode; 3b: the generation bump); mypy /
`pre-commit run --files` on the changed files. Not needed: corpus, sanitizers, Rust (no Rust change), the whole suite.

## Reviewer claims not rerun here

The review's read-only checks (750 rows in C, C++, Python; 12 editor tests; 177 functions in header, bindings and
exports; legacy paths unchanged) were not repeated; nothing in this validation contradicts them.
