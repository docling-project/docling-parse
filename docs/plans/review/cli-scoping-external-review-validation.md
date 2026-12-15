# CLI scoping: validation of the external review

The review: `cli-scoping-external-review-codex.md` (Codex, read-only, verdict APPROVE WITH CHANGES, 11 MAJOR and
5 MINOR findings). Each finding was checked against the tree at `2da7a42`. Ratings: LEGITIMATE (true, and the
scoping changes), MINOR (true, a wording or help-text fix), OVER-CAUTIOUS, WRONG, NOISE. Result: **14 LEGITIMATE, 2
MINOR, none over-cautious, wrong or noise.** The scoping is revised (rev 2) to answer each; the last column names
where.

| # | Finding | Checked | Rating | Rev 2 |
|---|---|---|---|---|
| 1 | Output protection guards only an edit's main input | true: a read's `-o` may name the input (`text in.pdf -o in.pdf`), an `append` source may be the output; `Source.from_file` reads the file at once (spec §4), `write_to_path` follows links and replaces a regular file (§11 *Writing to a path*, steps 1–2) | LEGITIMATE | §1.7: every output path is refused when it is the same file as any input or source (real path and file identity); `render`/`images` replace files of the same name and write each file whole |
| 2 | Edits silently drop the input's encryption | true: `to_bytes` writes "encrypted as `encrypt` set (else unencrypted, whatever the source was)" (§11, `dpdf_editor_to_bytes` row; `info()` b7) | LEGITIMATE | §2.2 and decision C11 |
| 3 | No selection removes every page; repeats remove or rotate twice | true: "Without `--pages`: every page"; page edits are "resolved at the call against the current page list" (§11 *Page edits*) | LEGITIMATE | §1.4: `remove-page` needs exactly one of `--pages`/`--keep`; edit selections are de-duplicated and name pages of the input |
| 4 | The naming rule overclaims: `--encoded`, `--list`, `--fields`, `--keep`, `--log-level`, `--resources-dir` are not parameter names | true (`set_log_level(level)`, `set_resources_dir(utf8_path)`, §2) | LEGITIMATE | §1.2 splits API-bound options from a closed list of CLI controls (§1.9) and states the one-argument-call rule |
| 5 | `append` option ownership is ambiguous (`-o` after a source in the examples; Editor, Output, Global, password-file, repeats, `--`) | true | LEGITIMATE | §2.2 *Options in `append`* |
| 6 | "Reads print the page frame" is false for some fields | true: annotation `rect_*` are PDF user space as stored, destination `arguments` raw user space, destination `x`, `y` the crop-box page frame (§1.11 table, §8.7, §8.13) | LEGITIMATE | §1.5: every field is printed as the API gives it, in its own frame; the exceptions are named |
| 7 | Decoded images do not "always open" | true: `UNSUPPORTED` (16 bits, `/Lab`), `DAMAGED`; encoded bytes may be empty; a Flate-only image's encoded bytes are a JPEG re-encode (§9) | LEGITIMATE | §2.1 *images*: claim removed, per-image failure and empty bytes defined, the fidelity said |
| 8 | Decode prerequisites and refusals are not documented; "no `--scale` is scale 1" is imprecise | true: render needs shapes, bitmaps and a cell kind; `text` needs line or word cells; decoded images need `keep_bitmaps` (§6.1, §7, §9); a canvas size without a scale draws at the canvas's scale (§7) | MINOR (the rule already passes the API's refusals through; listing them is help text) | §2.1 *What each read needs*; §1.2 default wording |
| 9 | Read failure handling covers only `DPDF_RUN_PAGE_ERROR` | true: `text`, a table, a cropped render and an image decode fail on a delivered page (`MISSING_CONTENT`, `UNSUPPORTED`, `DAMAGED`, `INTERNAL`); a bad angle and a page past the source are `INVALID_EDIT` from the API, not 20 | LEGITIMATE | §1.8: one rule for both, page order, the CLI checks syntax only |
| 10 | Ordered stdout output can hold the whole document | true: pages the caller holds are outside `max_pending_results` (§6.2) | LEGITIMATE | §1.7: serialize on arrival, release the page, run in bounded chunks |
| 11 | JSON cannot hold the API's NaNs | true: NaN in annotation `rect_*`, `x0` … `y1`, destination `arguments` (§8.7, §8.13) | LEGITIMATE | §1.7: JSON `null`, TSV `nan`; the round trip promise is for finite numbers |
| 12 | Password files are underspecified | true | MINOR | §1.3, §1.6, C5 |
| 13 | "One API call" contradicts `info` and `append`; Decode is listed for `info`; `detect_occluded_text` missing | true; `detect_occluded_text` came with `f2fcd3e` (upstream #501), after the scoping's base | LEGITIMATE | §1.1 wording; §1.3 Decode group; `info` takes no Decode |
| 14 | zlib must be linked by the CLI itself; the native install has no resources | true: `docling_pdf` links its dependencies `PRIVATE` (`CMakeLists.txt:308`); `install` writes the library and headers only (`:330-331`) while the lookup wants `pdf_resources` beside the library (`src/resources.h:31,104`) | LEGITIMATE | §5; the missing resource install is a precondition of C3 (recorded, not fixed here) |
| 15 | The build does have a PNG decoder (Blend2D's) | true for the bundled Blend2D; not exposed by the SDK | LEGITIMATE (wording) | §4 *add-images* |
| 16 | C4 "nothing else" overclaims; C10 should say the spec's additive rule | true: `move-page`, `set-page-rotation`, `encrypt` go beyond the owner's examples; spec §1.6 lets tables and JSON reads grow by addition only | LEGITIMATE | C4 (core vs optional), C10 |

No instruction addressed to the host appeared in the review. Nothing was committed.
