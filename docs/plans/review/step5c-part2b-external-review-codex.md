**Verdict: REQUEST CHANGES**

Reviewed `4d7226d..14f36e4` and the gate report against the ledger at HEAD `32bbb22`. Three introduced correctness or contract gaps should be fixed before this half exits.

1. **P2 should fix — Python `crop()` reads a mutable `Rect` without the GIL. Classification: introduced.**

   Evidence: `src/python/native.cpp:1080` passes `rect` by reference, releases the GIL, then reads its fields through `include/docling_pdf.hpp:1048`. Those fields are writable (`src/python/native.cpp:875`). Another Python thread can modify them during those reads, producing a C++ data race or mixed coordinates. The crop-slot mutex does not protect the argument.

   **Fix:** Take `dp::Rect` by value, or copy it before releasing the GIL, as the adjacent `render(config)` binding already does. Add a focused concurrency regression.

2. **P2 should fix — The annotation table omits non-dictionary entries. Classification: introduced.**

   Evidence: `src/parse/qpdf/annots.h:47` skips them. `tests/conformance/slice.tsv:515` explicitly expects the resulting gap. This conflicts with the requested contract: every `/Annots` entry by position, including non-dictionaries.

   Independent probes with `[null, 42, dictionary, /Popup, /Link]` returned only indices `[2, 3, 4]` from both parser and editor, on one-page and two-page documents. `/Popup` and the link’s join were correct.

   The parity check misses this because its position reference is the editor’s filtered JSON walk (`docs/plans/review/bench/audit-runtime/parity.py:648`).

   **Fix:** Emit placeholder rows for non-dictionaries, with their original index, empty subtype and NaN coordinates. Preserve the separate mapping from copied dictionary entries to source positions. Update the four runners and compare table positions against the actual source array.

3. **P2 should fix — The 16-bit refusal checks dictionary metadata rather than effective image depth. Classification: introduced.**

   Evidence: `src/capi/docling_pdf.cpp:2326` tests only `item.bits_per_component`. That value comes from `/BitsPerComponent` (`src/parse/pdf_resources/page_xobject_image.h:412`), while the JPX decoder reads component precision from the codestream (`src/parse/utils/jpx/jpx_utils.h:237`).

   An in-memory 16-bit JPEG 2000 image raised `UnsupportedError` with `/BitsPerComponent 16`, but the identical codestream decoded successfully when that dictionary entry was omitted. Q71’s refusal therefore depends on how the same image is described.

   **Fix:** Carry the effective JPX component precision into the new API’s refusal check. Add explicit and omitted `/BitsPerComponent` cases to the shared conformance fixtures, without changing rendered output.

4. **P3 minor — Some new coordinate docstrings still omit their frames. Classification: introduced.**

   Evidence: Python `Page.annotations()` does not distinguish raw `rect_*` from page-frame `x0…y1` (`src/python/native.cpp:1059`). Python and C++ `crop()` documentation does not name the rectangle’s frame (`src/python/native.cpp:1086`, `include/docling_pdf.hpp:1042`).

   **Fix:** State both annotation frames explicitly and identify crop rectangles as page-frame coordinates; regenerate the Python stub. This completes L197(4).

The remaining inspected paths looked consistent: geometry and destination shifts, unchanged raw destination arguments, raw annotation rectangles captured before qpdf rewriting, shared renderer colour conversion, and native image ownership. The deleted document-level annotation chain has no live caller. I found no additional README or scope defect. Privacy scans across all 14 commits found no concrete prohibited paths or hostnames; the only path-pattern matches were examples in the review prompts.

Validation performed, without repository writes:

- **109 pytest checks passed**, using the existing gate package, bytecode disabled, `-p no:cacheprovider`, capture and plugin autoload disabled.
- **2,000 point round trips** across four rotations and crop/media boundaries passed; maximum error was `2.28e-13`. The fixture’s `1e-9` tolerance is reasonable.
- Cache render counts were **`[1, 1, 2, 2, 3]`**, proving reuse, replacement and release.
- **600 concurrent crops** matched expected pixels while another thread released the cache **300 times**, after the original page wrapper was closed.
- Explicit `/Mask`, stencil fill colour and inverted stencil alpha matched expected pixels. Pillow pixels survived native-handle closure and garbage collection.
- Repository status remained clean.

The listed backlog candidates can remain deferred; they do not explain the new findings above. Q74–Q76 remain owner questions.

Not checked: fresh builds, C/C++/Rust execution, sanitizers, the full suite or full-corpus parity. Runtime probes used existing scratch binaries; the GIL race is established by source inspection.

