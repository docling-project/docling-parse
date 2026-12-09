# Step 5c part 2, second half: validation of the external review (Codex)

Validates `review/step5c-part2b-external-review-codex.md` (verdict REQUEST CHANGES, four findings) against the code
at `a661d2a` (no `src/` or `include/` change since `14f36e4`), the ledger (L194, L195 (4), (5), L197, L199, L202,
L217, L221–L224; L42, L70, L139, L143; B94, B95), the scoping (§3.3.1, Q-3) and the implementation report. Each claim
was checked in the code; three were reproduced with probes under `/tmp/step5c2-valb/`, run with the gate's tip package
(`/tmp/step5c2/pkg-tip`) and the parity venv (`/tmp/step5c1/venv-parity`, plus the in-tree `.venv`'s pypdf 6.21.1),
bytecode off. Nothing in the repository tree was written except this file.

## Summary

| # | Finding | Classification | Origin (L42) | Action | Output change |
|---|---|---|---|---|---|
| 1 | Python `crop()` reads a mutable `Rect` after releasing the GIL | LEGITIMATE-MINOR | introduced (`e55584a`) | **fix now** (one line) | no |
| 2 | Annotation table has no row for non-dictionary `/Annots` entries | OVER-CAUTIOUS (a documented design reading, not a defect) | introduced, by design | none; optional owner confirmation | would be yes (new API only) |
| 3 | 16-bit refusal reads `/BitsPerComponent`, not the effective depth | WRONG as stated; a smaller residual (over-refusal of 16-bit JPX) is LEGITIMATE-MINOR | introduced (`9f3180e`), per Q71 | backlog, next to B95; owner if narrowed | would be yes |
| 4 | Python `Page.annotations()` and the C++/Python `crop()` docs do not name their frames | LEGITIMATE-MINOR | introduced (`f1c2b69`, `e55584a`) | **fix now** (docstrings, stub) | no |

Fix now: 1 and 4, both small, neither changes output. Neither needs the owner.

## Finding 1: Python `crop()` and the GIL: LEGITIMATE-MINOR, introduced, fix now

**Claim checked.** `src/python/native.cpp:1078-1084`: the lambda takes `const dp::Rect& rect` (a reference into the
Python object, whose fields are writable through `def_rw`, `native.cpp:875-878`), constructs `release_gil`, then
calls `local.crop(rect, scale)`, which reads `rect.x0 … rect.y1` (`include/docling_pdf.hpp:1048`) with the GIL
released. The crop slot's mutex guards the slot, not the argument. The adjacent `render(config)` binding
(`native.cpp:1069-1077`) copies its argument first, with the comment "another thread may change the Python object
once the GIL is released"; `crop` is the only one of the 22 GIL-releasing lambdas that takes a mutable value object by
reference (all the others take `Page`, `Source` or plain scalars).

**How real.** It is a real data race in the C++ sense: one thread reads four doubles while another may write them.
In practice it is theoretical. The four reads happen within nanoseconds of the release, aligned 8-byte loads and
stores do not tear on arm64 or x86-64, and the worst result is a rect that mixes old and new corners, the same thing a
caller gets from its own unsynchronised four-field update. Probe `crop_race.py` (one thread crops with a shared `Rect`
at a non-eager scale for 8 s, another flips it between two rects): 31,952 crops, every size one of the two
consistent ones (20×20 or 80×80), no mixed rect, no error. Not on the ordinary path: Docling passes a fresh rect per
call. Still introduced, against the module's own rule, and one line to remove.

**Fix.** `src/python/native.cpp`, the `crop` lambda: copy before the release, as `render(config)` does:

```cpp
[](const dp::Page& p, const dp::Rect& rect, double scale) {
  dp::Page local = p;
  const dp::Rect box = rect; // another thread may change the Python object once the GIL is released
  release_gil r;
  return local.crop(box, scale);
},
```

(or take `dp::Rect rect` by value). Rebuild the module, rerun `test_unit_native` crop tests and the Python conformance.

**Test.** No ordinary-build test fails without the fix (the probe above shows why); the reviewer's "focused concurrency
regression" would be flaky and is OVER-CAUTIOUS. The proof is the diff itself plus the existing crop tests still
passing; a run under a data-race-detecting build is the only reliable check and is not needed for a one-line copy.

## Finding 2: non-dictionary `/Annots` entries: OVER-CAUTIOUS, introduced by design, no fix

**Claim checked, and true as a fact.** `src/parse/qpdf/annots.h:47` skips a non-dictionary entry; the editor's JSON walk
(`src/edit/annotation_ops.h`, the `continue` on `not annotation.isDictionary()`) did so already before this half
(present at `4d7226d`). On `tests/conformance/annotations.pdf` page 1 (`[dict, 42, dict, dict, dict, dict]`) probe
`annots_probe.py` gives:

- pypdf: the raw `/Annots` array has 6 items (`NumberObject` second); `page.annotations` has length 6;
- `compat.pypdf`: 5 annotations (`/Link`, `/Square`, `None`, `/Link`, `/Widget`): the shim skips it too, unchanged
  in this half (L222 (1));
- the parser's table: `index` `[0, 2, 3, 4, 5]`.

**Why it is not a defect.**
1. It is a deliberate, documented reading, not an oversight: scoping §3.3.1 ("one row per dictionary entry …, `index`
   = the entry's position in the array (so a non-dictionary entry leaves a gap, and every row keys back to the
   file)"), the implementation report's "Choices (for the review)" item 1, and spec §8.13 say so; `slice.tsv`
   asserts it (`0:/Link 2:/Square 3: 4:/Link 5:/Widget`, `annotations 1 index 2`).
2. L199 (1), the owner's later refinement of L195 (4), keys the table "by position in the page's `/Annots` array".
   That holds: `index` is the array position, it equals pypdf's position (`pypdf …["/Annots"][2]` is the row with
   `index` 2), and it survives qpdf's page copy on multi-page files, which drops non-dictionaries (the fixture is a
   two-page document and still gives `index` 2). The widget and link `annotation` join uses `index`, not row order.
3. A non-dictionary entry is not an annotation (ISO 32000-1 §12.5.2: `/Annots` is an array of annotation
   dictionaries). A placeholder row would carry nothing (no subtype, NaN rect) and would look the same as a
   dictionary with no `/Subtype` and no `/Rect`, so it would need a new "not a dictionary" column to be honest. That is
   new API surface for a damaged-file case (L70).

**Would placeholder rows move other rows?** Their `index` values: no. Their row numbers: yes (row *i* would become
entry *i*, so on the fixture `annotations[1]` would be the integer's placeholder, not `/Square`), and the row counts in
`slice.tsv`, `editor.tsv` and the four runners would change. That is an output change of the new API only (no 7.28.0
counterpart, no L139 reference data).

**The parity remark.** True that `parity.py:648` compares the parser's positions with the editor's own walk, so the
corpus run cannot see a skipped entry; both walks take `i` from the same `getArrayItem(i)` loop, and the fixture row
above is the independent check against the file's array. Not a gap worth new parity code.

**Owner.** L195 (4) is the owner's decision and its wording is "every `/Annots` entry"; the implementation reads it as
every annotation dictionary, which L199 (1) supports. The host may treat that as settled. If the host prefers the
owner to confirm (user decisions stay the user's): (a) keep the gap, `index` keys every row to the file
[recommendation], or (b) add placeholder rows with a marker column.

## Finding 3: 16-bit refusal and the effective depth: WRONG as stated; residual over-refusal to the backlog

**Claim checked.** `src/capi/docling_pdf.cpp:2326` tests `item.bits_per_component == 16`, the dictionary's
`/BitsPerComponent` (`page_xobject_image.h:412`, 0 when missing). True.

**What actually happens per path** (`src/parse/pdf_states/bitmap.h:1141-1340`):
- **Raw / Flate / no filter** (the B95 path, `decoded_stream_data`): the depth the code reads is the dictionary's;
  no filter changes it (a predictor's `/DecodeParms /BitsPerComponent` must match the image's). So the refusal covers
  exactly the images that would give wrong pixels. A missing `/BitsPerComponent` on such an image is a broken file
  with no stated depth; the decoder and the renderer then both read 8-bit, as before (old code).
- **DCT** is 8-bit; **CCITT/JBIG2** are 1-bit stencils. Nothing to miss.
- **JPX**: OpenJPEG decodes the codestream and `jpx_utils.h:93-115` (`clamp_component_to_u8`) scales any precision
  above 8 down to 8 bits correctly (shift by `prec − 8`). The JPX branch never takes the B95 raw copy.

**Probe** `bpc16.py` (a 4×1 grey image with 16-bit samples `0, 0x8000, 0xFFFF, 0x4000`, expected 8-bit
`0, 128, 255, 64`):

| Case | `decoded_image(0)` | render (centre of each sample) |
|---|---|---|
| JPX, `/BitsPerComponent 16` | `UnsupportedError` (Q71) | 1, 129, 252, 64 (correct up to smoothing) |
| JPX, no `/BitsPerComponent` | **0, 128, 255, 64: correct** | 1, 129, 252, 64 |
| Flate, `/BitsPerComponent 16` | `UnsupportedError` (Q71) | 0, 1, 126, 0 (wrong: B95) |

So the reviewer's reproduction is right (the same codestream is refused or decoded depending on the dictionary), but
its conclusion is backwards: no 16-bit image slips through with wrong pixels. The image that is decoded is decoded
correctly. The reviewer's fix (refuse by the codestream's precision) would refuse more images whose pixels are
correct, which Q71's own reason ("a clear error beats a silent wrong image", scoping Q-3) does not ask for.

**Residual (LEGITIMATE-MINOR, introduced with the refusal):** a 16-bit JPX image that states `/BitsPerComponent 16`
is refused although its pixels would be right. None is in the corpus (gate: no 16-bit image in the regression corpus or
the 93-document scan). The narrowing would be one condition (`bits_per_component == 16` and no `/JPXDecode` in
`item.filters`) plus a JPX row in `decoded.pdf`. It returns an image where Q71, as answered, gives an error, so it is an
output change for the owner (L139, L143). **Recommendation: backlog**, as a note on B95 (when B95 is fixed the
refusal goes and this with it); no owner question needed now unless the host wants to tidy Q71's scope.

## Finding 4: frame names in docstrings: LEGITIMATE-MINOR, introduced, fix now

**Claim checked.** True for three places:
- Python `Page.annotations()` (`native.cpp:1059`, stub `_native.pyi:1636`): "Every dictionary of the page's /Annots,
  by position …", with no word on `rect_*` (PDF user space, as stored) versus `x0 … y1` (page frame, ordered). The
  `AnnotationTable` class has no docstring (the frame note at `native.cpp:918` is a C++ comment). The editor's
  `annotation_table()` does name PDF user space.
- Python `Page.crop()` (`native.cpp:1086`) and C++ `Page::crop()` (`docling_pdf.hpp:1042`) do not name the rect's
  frame. The C header (`docling_pdf.h:445`, "(page frame)") and Rust (`page.rs:263`, "(page frame)") do, so the four
  languages differ (U1).

L197 (4) ("every docstring names its frame") is an owner decision and the review prompt lists it as an exit check, so
this is introduced and blocks exit in the letter, though cheap.

**Fix.** Docstring text only:
- `native.cpp`, `Page.annotations`: "… `rect_*` the /Rect in PDF user space as stored; `x0`…`y1` the same rect in the
  page frame, ordered; widgets() and hyperlinks() are subsets (`annotation`)."
- `native.cpp`, `Page.crop`, and `docling_pdf.hpp:1042`: "`rect` in the page frame".
- Regenerate `docling_pdf/_native.pyi` with the project's stub step.

**Test.** None needed (documentation); the stub is regenerated from the module, so the stub and the binding agree. No
output change.

## Owner questions

None required. Optional, at the host's choice: finding 2 (keep the gap for non-dictionary entries, recommended) and the
finding 3 residual (narrow Q71's refusal to the raw path so 16-bit JPX decodes; recommended: backlog with B95).

## What was run

- `bpc16.py`: three in-memory PDFs (JPX with and without `/BitsPerComponent 16`, Flate 16-bit), `decoded_image` and a
  render at scale 4.
- `annots_probe.py`: pypdf, `compat.pypdf` and the parser's table on `tests/conformance/annotations.pdf`.
- `crop_race.py`: 8 s of `crop` with a shared `Rect` flipped by a second thread.
- Source reading for each claim. Not run: a fresh build, the fixes themselves, sanitizer builds, C/C++/Rust probes.
