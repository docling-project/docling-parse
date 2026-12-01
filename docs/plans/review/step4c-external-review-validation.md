# Step 4c external review: validation

Review: `review/step4c-external-review-codex.md` (Codex, APPROVE WITH CHANGES, 3 findings and one remark) of
`6c34b22..387f711`. Validated at `156adde` against the code, not the reports. Probes ran from
`/tmp/step4c-validate/` (`probe.c`, `modes.c`, `lifecycle.cpp` and their logs) against the current
`/tmp/step3b1/build-native/libdocling_pdf.dylib` and, for the TSan checks, 4c.4's instrumented builds in
`/tmp/step4c4-san/{tsan,bite}/`; nothing in the repo was changed except this file.

| # | Finding | Classification | Origin | L42 | Action |
|---|---|---|---|---|---|
| 1 | finite doubles become `inf` or `0` when the setters store them as floats | **LEGITIMATE-MINOR** | `min_stroke_width`: **4c.1**; the scale narrowing: **3b.1** (`dpdf_page_render`), copied into 4c.1's setter; legacy pybind11 narrows the same way | (a) introduced (the setters' own "finite" check) | **fix now** (3 sites, 1 TSV row) |
| 2 | crop rounding follows the caller's rounding mode | reproduction **correct**; the proposed fix **OVER-CAUTIOUS** | the crop: **4c.1**; the mode dependence of the whole render: **pre-existing** (renderer engine, legacy alike) | none of (a)–(c) for the render; the crop step alone fixes nothing observable | **spec sentence now; B38** |
| 3 | the encoded-image TSan case is not committed | **LEGITIMATE** (already L84 (1)) | **4c.4** (the `Sync` claim) | (a) introduced (evidence of a claim 4c.4 makes) | **fix now** (as planned) |
| R | 4c.1 report: "the fixtures exercise all caches" | **LEGITIMATE-MINOR** (wording) | **4c.1** report | — | **note in the ledger**; optional test-gap item B39 |

Nothing in the review is wrong or noise.

## Finding 1: float narrowing in the setters

**Code.** `dpdf_render_config_set_scale` (`src/capi/docling_pdf.cpp:1070-1078`) and
`dpdf_render_config_set_min_stroke_width` (`:1141-1149`) check the double (`isfinite`, `> 0` / `>= 0`) and then
store `static_cast<float>(…)` in `pdflib::render_config`. The same pattern is in `dpdf_page_render`
(`:1479-1484`), which predates 4c (`ec2a02f`, 3b.1) and which the review did not mention. The conversion is
defined (implementation-defined, not undefined: every double lies between two adjacent floats once `inf` counts),
so this is wrong output, not a crash. `font_similarity_cutoff` is range-checked in `[0, 1]` and cannot narrow
badly. The legacy binding narrows too: `pdf_parsers.RenderConfig().scale = 1e300` reads back `inf`, `1e-50` reads
back `0.0`.

**Reproduced** (`content.pdf` page 1, C ABI, `probe.c`):

| value | setter | render |
|---|---|---|
| scale 1e-40 | OK | 1 × 1 (as scale 1e-5) |
| scale 1e-50 | OK | `INVALID_ARGUMENT` "render_config.scale must be > 0 or -1" (the engine's message) |
| scale 1e30, 1e300 | OK | `INTERNAL` (Blend2D cannot begin the context), identical for both |
| min_stroke_width 1e30 | OK | 612 × 792, hash `2a4f…` |
| min_stroke_width 1e300 | OK | 612 × 792, hash `6a9c…` (differs: the stored width is `inf`) |

So the scale part shows only in C (the error arrives at the render instead of the setter, with an engine message);
the C++ SDK, Python and Rust call the setters at render time anyway. `min_stroke_width = 1e300` is accepted as
"finite" and renders with an infinite width, which the spec cell ("finite, `>= 0`") excludes. Both need absurd
inputs; the fix is two lines per site in code 4c.1 added, so it is (a).

**Fix.** Check the stored float, not the double (a NaN double becomes a NaN float, so the double check goes):

```cpp
const auto s = static_cast<float>(scale); // the renderer keeps a float
if(not(std::isfinite(s) and s > 0.0f)) { fail(DPDF_ERR_INVALID_ARGUMENT, "scale must be finite and > 0 as a float"); }
c.config.scale = s;
```

the same in `dpdf_page_render` (`:1479-1484`), and for `min_stroke_width` with `w >= 0.0f`. Spec §7: the
`scale` and `min_stroke_width` cells say "as a 32-bit float" (or "at most `FLT_MAX`, and a scale not below the
smallest float"). Test: one row in `tests/conformance/slice.tsv` beside `:262`,
`slice.pdf	render	1 - min_stroke_width=1e300	invalid_argument	-`; all four runners pass the double to the C
setter (`docling_pdf.hpp:671`, `page.rs:783`, `native.cpp:830`), so it bites in all four (without the fix the row
renders). A scale row would not bite (1e-50 is already `INVALID_ARGUMENT` at the render) and is not needed.

## Finding 2: crop rounding and the rounding mode

**Reproduced** exactly: crop `(100.5, 500, 300, 600)` at scale 1 on `content.pdf` page 1 is 200 × 100 under
`FE_TONEAREST`, `FE_DOWNWARD`, `FE_TOWARDZERO` and 199 × 100 under `FE_UPWARD` (`std::nearbyint` in `cut`,
`src/capi/docling_pdf.cpp:396`, 4c.1).

**Legacy.** `pdf_parser.py:1306-1309` uses Python's `round()`, which is `round()` plus a half-to-even correction in
CPython, so the rounding step itself ignores the mode. But the legacy image it crops comes from the same renderer.

**The whole render depends on the mode** (`modes.c`: every page of `content.pdf`, `images.pdf`, `pages.pdf`,
`slice.pdf`, scales 1.0/1.7/2.4, `dpdf_page_render` with no crop, each mode against `FE_TONEAREST`): **64 of 108**
renders differ, 10 under `FE_UPWARD`, 27 each under `FE_DOWNWARD`/`FE_TOWARDZERO`; **32 of them change the canvas
size** (for example `images.pdf` at 1.7: 340 × 340 instead of 341 × 341). This is the renderer engine (canvas
size, Blend2D geometry), pre-existing and shared with the legacy pipeline, and the renderer is not touched in 4c
(L80). A mode-independent crop step would therefore give a mode-independent crop width of an image whose size and
pixels already moved; it buys no guarantee.

**Realistic caller state?** Python: no standard way to change the mode (neither the standard library nor NumPy
sets it). Rust: the language assumes the default floating-point environment; changing it needs `libc::fesetround`
or assembly and is outside what the compiler supports. C/C++: `fesetround` is per thread; interval-arithmetic
libraries switch modes but restore them around their own operations. A caller that calls docling-pdf with a
non-default mode set is not ordinary use.

**Recommendation (smallest change that keeps legacy pixels: none).** Spec §1.7, beside "No call changes the
process locale": "Calls assume the default floating-point rounding mode (to nearest) on the calling thread; under
another mode render sizes and pixels can differ." The §7 "half to even" sentence then holds as written. Backlog:

- **B38** (4c review): renders depend on the calling thread's floating-point rounding mode: 64 of 108 fixture
  renders differ under the three directed modes, 32 in canvas size. Pre-existing, renderer engine and legacy
  alike. A fix would pin `FE_TONEAREST` around the render (and check the eager workers), with care that the
  compiler does not move floating-point work across `fesetround`. `/tmp/step4c-validate/modes.c`.

**If the host wants the crop step fixed anyway** (not recommended, L70): replace `std::nearbyint(v)` in `cut`'s
`edge` by CPython's formula, `double r = std::round(v); if(std::fabs(v - r) == 0.5) { r = 2.0 * std::round(v / 2.0); }`.
It equals `nearbyint` under to-nearest for every double (`v - r` is exact; values of 2^52 and up are integers), so
legacy pixels stay, and it does not touch the caller's environment. Test: a few lines in `tests/cpp/test_locale.cpp`
(it already checks ambient caller state): set `FE_UPWARD`, crop the box above, restore, expect width 200; the bite
is `nearbyint` back.

## Finding 3: the encoded-image TSan case

**Code.** `same_page_concurrency` (`tests/cpp/test_run_lifecycle.cpp:203-248`) never sets `keep_image_bytes` and
never calls `encoded_images()`; `dpdf_page_encoded_image` (`docling_pdf.cpp:1603-1626`) builds the bytes on each
call (`get_image_as_bytes`: a copy, or a JPEG encode with per-call state). The scratch program covers it; the
committed test does not. Checked: the unmodified test built with TSan against 4c.4's bite library (a shared counter
in that builder) runs "2 iterations, 0 failures" with no report.

**Fix (prototyped in `/tmp/step4c-validate/lifecycle.cpp`).** In `same_page_concurrency`:

1. `const dp::DecodeOptions eager{.renderable = true, .keep_image_bytes = true, .eager = dp::RenderConfig{.scale = 1.0}};`
2. share `images.pdf` pages 1 **and 2** (page 2 image 0 is the Flate → JPEG re-encode, `slice.tsv:322`; image 1–3
   RAW CMYK, CCITT, `/Indexed`) and `content.pdf` page 1:
   `if((doc == requests[0].document() and result->page_number() <= 2) or (doc == requests[1].document() and result->page_number() == 1))`,
   and `expect(shared.size() == 3, …)`;
3. in each thread, after the `intersects` line:
   ```cpp
   for(const auto& image : page.encoded_images()) // built on the call: copies and JPEG encodes
     {
       const auto bytes = image.bytes(); // keep the column: as_span() on a temporary is deleted
       for(auto b : bytes.as_span()) { h = (h ^ b) * 1099511628211ull; }
     }
   ```
4. the header comment names the encoded images (4c.4).

Results of the prototype: plain build 3 iterations, 0 failures; TSan build against the clean 4c.4 library
5 iterations, 0 failures, no report (3.5 s); **bite** (4c.4's `static int bite_counter` in the builder lambda,
`/tmp/step4c4-san/bite-src`): TSan reports "data race docling_pdf.cpp:1618 in dpdf_page_encoded_image" and the run
aborts. Phase 2 runs the TSan build 200 iterations once (L40: the concurrency claim) and the bite once.

## Remark: "the fixtures exercise all caches"

Correct. `tests/conformance/make_fixtures.py` writes no `/FontFile*`, and no conformance PDF contains one, so
neither TSan case reaches the embedded-font caches; their certification rests on the written reasons (4c.1
report §6), which the review found sound. Fix: one sentence in the 4c fix-up ledger entry ("all caches except the
embedded-font ones, which no fixture reaches"); past reports stay as they are. Optional backlog **B39** (test gap):
a fixture with an embedded font program for the same-page TSan case.

## Seen in passing (not hunted)

- `dpdf_page_render`'s scale narrowing (finding 1): pre-existing since 3b.1; include it in the fix, it is the same
  two lines.
- A finite scale whose canvas Blend2D cannot create (1e30) gives `DPDF_ERR_INTERNAL`, not `INVALID_ARGUMENT`.
  Pre-existing (3b.1 and the renderer); candidate **B40** if the host wants it recorded. Sizes in between (large
  but allocatable canvases) were not probed.
