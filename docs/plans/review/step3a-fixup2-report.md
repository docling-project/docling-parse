# Step 3a fix-up 2 report

Applies the one surviving finding of `step3a-fixup-external-review-codex.md`, per
`step3a-fixup-external-review-validation.md`. It changes the test only, not `src/`.

## Commits

| Commit | Change |
|---|---|
| `dec1d0d` | `step3a-fixup-external-review-validation.md`: finding 1 LEGITIMATE (introduced); finding 2's four parts OVER-CAUTIOUS or NOISE; one backlog candidate |
| `821eea8` | `tests/cpp/test_page_finalization.cpp` (+33/−1): `check_page_frame()` on `regression/3b2181f5-…-51.pdf` (`/Rotate 270`) and `regression/rotated_text_01.pdf` (offset crop box); both are added to the corpus-presence skip check |

## Verification (L40)

| Check | Result |
|---|---|
| Reproduction: the three `page_frame_*` assignments dropped, test at `16cda6a` | passes, rc=0 (the gap is real) |
| `page_finalization`, `/tmp/step3a3/build-py` (Python on) | passed, 3.9 s; output shows both frame pages |
| `page_finalization`, `/tmp/step3a3/build-native` (Python off) | passed, 3.9 s; output shows both frame pages |
| Bite: `page_frame_angle` dropped | FAILED on 3b2181f5, rc=1 |
| Bite: `page_frame_delta` dropped | FAILED on 3b2181f5, rc=1 |
| Bite: `page_frame_origin` dropped | FAILED on rotated_text_01, rc=1 |
| Unchanged `src/`, tolerance tightened to 1e-9 | passes (the committed tolerance is 1e-6) |
| `uv run pre-commit run --all-files` | green |

Bites were compiled with the `build-native` compile and link lines against scratch copies of `src/` in
`/tmp/step3a-fixup2/` (deleted afterwards). The bites ran with a 1e-2 tolerance draft; the committed 1e-6 is
stricter, so they fail there too. No sanitizer rerun: the new check adds no access beyond the kind the 3a.3 run
covered (the decoder is still alive while the storage is read). No containers were started.

## Backlog candidate

`page_item<PAGE_SHAPE>::get()` rounds stored shape coordinates in place (upstream docling-parse `3dd83fc`). It is
not observable today. The host decides whether it goes into the Post-v1 backlog.
