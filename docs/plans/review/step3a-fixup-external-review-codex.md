**APPROVE WITH CHANGES**

1. **P2 — Page-frame transfers remain unchecked.** `tests/cpp/test_page_finalization.cpp:245–252` omits the page frame. Its only snapshot value, `to_page_frame_point(10, 20)` at `:210`, is computed after `finalize()`. Removing the `page_frame_angle`, `page_frame_delta` or `page_frame_origin` assignments (`src/parse/pdf_decoders/page.h:1562–1564`) therefore gives the reference and both routes the same incorrect frame.

   **Fix:** add independent expected frame-point checks using a fixture with nonzero rotation and boundary origin. Check enough points to distinguish rotation and translation, and verify that dropping each frame assignment fails.

2. **P2 — The dump cannot detect all changed field values.** `tests/cpp/test_page_finalization.cpp:245–252` uses debug serializers rather than complete native values. Cell coordinates are rounded to three decimals (`src/parse/page_items/page_cell.h:292–304`); clipping fields are omitted entirely. Thus a small word-cell coordinate change, or a changed `clip_x0`, can pass both this comparison and the existing snapshots. Instruction entries are compared only by count.

   Also, `get_page_shapes().get()` rounds the decoder’s actual shape coordinates in place (`src/parse/page_items/page_shape.h:152–155`), so the new pre-finalization dump modifies the state it is checking.

   **Fix:** use a test-local, nonmutating dump of raw exposed fields, including clipping and visibility fields. Compare instruction values beyond counts where unchanged contents are claimed. Verify a small coordinate change and a clipping-field change fail.

The eager-image fix is correct: `:320–340` retains an owning `shared_ptr<vector<unsigned char>>`, copies the shape, and hashes the bytes after engine destruction. The existing digest comparison remains intact.

Both existing Python-on and Python-off executables passed all four pages. Hyperlink transfer remains unexercised by nonempty data, as disclosed in the report.

Not checked: fresh builds, mutation runs or sanitizer reruns; no files changed or network actions taken. Remaining risk is incomplete test proof, with no production defect found in this fix-up.