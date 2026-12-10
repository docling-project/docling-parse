# Step 5c part 3, third fix-up: validation of the external review

Review checked: `review/step5c-part3-fixup3-external-review-codex.md` (APPROVE, one finding), range
`a394faf..8824219` (L258). Rules applied: L42 (port, not bug hunt) and L258's render rule (closer to pdfium in
case of doubt). Read-only on tracked files; scratch under `/tmp/step5c3/fixup3val/`.

## Finding 1: annotation appearances discard pattern bitmaps

**Classification: LEGITIMATE-MINOR, upstream (7.28.0 the same), backlog.**

### The claims against the code

- `src/parse/pdf_decoders/page.h:1290` (`decode_ap_stream`): the sub-decode gets a fresh, empty
  `ap_dimension`. Its crop box is empty, so in `src/parse/pdf_decoders/stream.h:1609–1613` the condition
  `len_x <= crop_w and len_y <= crop_h` never holds and the tile path is never taken inside an appearance.
  Confirmed.
- `page.h:1400–1429`: of `ap_instructions`, only shape, shading and text instructions are copied to the page.
  `get_bitmap_instructions()` exists (`src/parse/page_items/render_instructions.h:1424`) and is not read;
  `ap_images` is not merged into the page images either. Confirmed.
- `page.h:1275–1283`: `/Pattern` is loaded only inside the `/Shading` branch, so an appearance with
  `/Pattern` but no `/Shading` gets no patterns of its own (the page's still chain in). Confirmed.
- `git show v7.28.0:src/parse/pdf_decoders/page.h`: the same three spots (lines 1818–1829, 1833–1850,
  1939–1965), byte for byte in the relevant loops. Upstream.

### Reach: every bitmap, not only patterns

The loss is not pattern-specific. Every bitmap instruction a `/AP` stream produces is dropped: image
XObjects, inline images, pattern cells drawn as bitmaps, and (from the code, not reproduced) Type 3 glyphs
drawn as masks (`src/parse/pdf_states/text.h:1112`). The parsed output loses the same images, because
`ap_images` is discarded.

Reproduced once with a hand-written one-page PDF (`/tmp/step5c3/fixup3val/mk.py`, `mk2.py`): an empty page
with one `/Stamp` annotation whose `/AP/N` paints a 2×2 red image XObject over a 100×100 `/Rect`.

| Case | docling-pdf (fix-up 3 build) | 7.28.0 | pdfium |
|---|---|---|---|
| Image in the stamp's `/AP/N` | 0 px painted, 0 parsed images | 0 px | 10,000 px |
| Same, image also in the page's `/XObject` (rules out B103) | 0 px, 0 parsed images | 0 px | 10,000 px |
| Control: same image in the page content | 10,000 px, 1 parsed image | 10,000 px | 10,000 px |

The pattern case was not rebuilt; Codex's 28,224-pixel reproduction stands on the same code path.

### Corpus reach (parse-only scan)

`/tmp/step5c3/fixup3val/scan.py` (pypdf) walked every `/AP` `/N`, `/D` and `/R` stream, including state
subdictionaries and nested form XObjects, on all 466 PDFs of `tests/data/regression`: 1,036 annotations with
an appearance, 0 parse errors.

- **Patterns: none.** No appearance has a `/Pattern` resource. (31 hits for `scn` in widget appearances of two
  documents use ordinary colour spaces; no pattern.)
- **Inline images: none.**
- **Image XObjects: one page.** `31ZH7600.pdf` page 1, a push-button widget ("save as", `/N` and `/D`) whose
  appearance draws a nested form holding one 468×140 image. pdfium's default render (annotations on, no form
  environment) paints nothing there either: 0 pixels differ between annotations on and off. Only with forms
  initialised does pdfium paint it (5,015 pixels). docling-pdf and pdfium's default agree on this page today.

So no regression-corpus page renders differently from pdfium's default because of this finding.

### Why not fix now

Not introduced by the third fix-up (or by the port; 7.28.0 has it), does not block the step's exit, and is not
critical under L42: no crash, hang, memory exhaustion, security or data corruption, only missing ink and
missing parsed images on stamp-like annotations, with no corpus page affected. Fixing it means copying bitmap
instructions and images out of the sub-decode, giving it a page dimension, loading `/Pattern` on its own, and
deciding widget behaviour against pdfium's form mode (the frame rule at `page.h:1347` already depends on it):
a render change with its own tests, outside a fix-up.

Codex's remark that route equality is vacuous for annotation patterns is right: Q106's route tests do not
cover appearances, which this entry records.

### Backlog line

> Annotation appearance streams (`decode_ap_stream`, `page.h`) drop every bitmap they produce (image
> XObjects, inline images, pattern-cell bitmaps, Type 3 mask glyphs) from both the render and the parsed images,
> get an empty page dimension so patterns never take the tile path, and load `/Pattern` only when `/Shading` is
> present; pdfium paints a `/Stamp`'s image (10,000 vs 0 px in a 100×100 probe). 7.28.0 the same; no
> regression-corpus page affected (one push-button image, which pdfium paints only with forms initialised).

## Not checked

The pattern reproduction itself (Codex's), Type 3 glyphs in appearances, `/MK` icon streams outside `/AP`,
other corpora (bo767), Windows.
