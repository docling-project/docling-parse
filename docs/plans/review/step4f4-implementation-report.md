# Step 4f.4 implementation report: the Python `_native` bindings for 4f.1–4f.3

Inputs: `LEDGER.md` L116 (1) (4f.4 = scoping's 4f.3: bindings and stub, Python rows, the F5 and bookmark-build tests
L105 left to 4f, XMP parity once), L117 (2)–(4), L118 (2), L119–L121, L111 (dictionaries as JSON in the binding),
L105, L40, L42, L60; `review/step4f-scoping.md` §6, b1, b6, b7, b19, F7; `review/step4f3-implementation-report.md` §7
(D2), §9.
Base: `c0c5e43` (branch `main`). Commits: `c88cea7`, `2bc0f8e`, `394d2c9`, `a02ee17` and the commit of this file.
Range `c0c5e43..HEAD`.

**Verdict.** 4f.4 is in, as four checkpoint commits. Each builds and passes its own tests.

- (a) `docling_pdf._native` binds every C++ addition of 4f.1–4f.3 with today's Python names and keyword-only
  parameters, the GIL released for each native call; the stub is regenerated and drift-clean.
- (b) the Python conformance runner reads `editor4f.tsv`: **all 268 rows pass**; `test_unit_native_editor.py` gets the
  ported bookmark-build test, F5, and Python-level tests for what rows cannot express.
- (c) the document-level XMP-text parity (b19) against today's `_decode_xmp`: **156 packets compared, 0 mismatches**.

Counts:

- Bound: 1 enum, 1 class, 2 properties, 2 widened password parameters, 1 widened XMP parameter, 17 new methods (§2).
- Python runner: 1018 rows across the four TSVs (`editor4f.tsv` 268 of them, all new to Python); `test_unit_native_*`
  786 → **1062 passed** (+268 rows, +8 editor tests).
- `test_unit_native_editor.py`: 11 → 19 test functions (22 collected).
- ctest `build-py` 22/22. Every bite failed the tests written for it (§5).

No library code changed. No bug introduced by 4f.4 survives its checkpoint (§6). No backlog item proposed. One host
decision is asked for (§8): the empty-path D2 for Python, and the re-export of `EncryptionAlgorithm`/`Picture`, both
for 4f.6.

---

## 1. Commits and files

| Commit | What |
|---|---|
| `c88cea7` (a) | `src/python/native.cpp` (the bindings); `docling_pdf/_native.pyi` (regenerated); `docs/api/spec.md` §1.9, §4, §5.1, §9, §11 |
| `2bc0f8e` (b) | `tests/test_unit_native_conformance.py` reads `editor4f.tsv`; spec §10 |
| `394d2c9` (b) | `tests/test_unit_native_editor.py`: L105's ports and the Python-level tests |
| `a02ee17` (c) | `tests/test_regression_native_parity.py`: the XMP-text parity |
| (last) | this report |

6 files, +1126/−47 before this report. Not touched: the public Python editor (`pdf_editor.py`, `_pdf_document.py`,
`_pdf_images.py`, `_pdf_password.py`, `_pdf_output.py`), compat, Rust, the C/C++ library, `native_memory.h`,
`release_native_memory_every_n_pages`, `do_thread_safe`, the renderer, the parser/renderer split. Deleted: only the
`LegacyEditor` import in `test_unit_native_editor.py`, whose one use (building the bookmark fixture in Python, L105)
the native build replaces (L60).

## 2. What was bound

All new methods are keyword-only and release the GIL around the native call (`guarded<T>::call`).

- **Passwords.** `Source.from_file` / `Source.from_bytes(…, password: bytes | str | None)`: a `str` is a text password
  (prepared natively: SASLprep / Latin-1, b3), `bytes` pass unchanged. `PdfEditor.encrypt(*, user_password,
  owner_password=None, algorithm=EncryptionAlgorithm.aes_256, permissions=3900)` (both `bytes | str`) and
  `remove_encryption()`. New enum `EncryptionAlgorithm` (`rc4_40`, `rc4_128`, `aes_128`, `aes_256_r5`, `aes_256`).
  `permissions` is the `/P` bit mask (b7: the name mapping stays in Python, 4f.6); the default is `DPDF_PERMIT_ALL`.
- **XMP.** `set_xmp_metadata(*, packet: bytes | str | None)`: a `str` goes to C++ `set_xmp_metadata_text`.
  `DocumentInfo.xmp_text: str | None` (b6).
- **Images.** `EncodedImage.name` (b8). New class `Picture(*, width, height, colorspace="rgb", data, is_jpeg=False,
  invert=False, alpha=None, dpi=None, rotate=0)` (a constructor only: an input) and `add_images(*, pictures,
  before_page_no=None, page_size=None, margin=0, dpi=None) -> list[PdfEditorPage]`.
- **Dictionaries (L111).** `set_viewer_preferences(*, preferences: dict | None)` and `add_annotation(*, page_no,
  annotation: dict) -> str` (F5: the annotation as JSON text). The binding serializes with `json.dumps`.
- **Outline.** `add_outline_item(*, title, page_no, parent=None, url=None, left=None, top=None, zoom=None, color=None,
  bold=False, italic=False, is_open=True) -> int` (`page_no` required, `None` allowed) and `update_outline_item(*,
  item_id, …=...)`.
- **Forms.** `add_text_field`, `add_checkbox`, `add_choice_field`, `add_radio_group(buttons: dict[str,
  Sequence[float]])` (dict order is button order), `add_signature_field`, `update_form_field(*, name, …=...)`.
- **Pages.** `add_table_of_contents(*, before_page_no=1, title="Contents", font="Helvetica", size=11, max_depth=None,
  page_size=None) -> list[PdfEditorPage]`; `page_size` is a name or `(width, height)`.
- **Path.** `write_to_path(*, path: str | os.PathLike)`, encoded UTF-8; a failure is `_native.WriteError`.

Helpers in `native.cpp`: `password_of`, `json_text`, `utf8_path`, `given` (Ellipsis = not given), `arg_of`/`maybe`
(`nb::try_cast`; a wrong type is `TypeError("incompatible argument <name>")`), `rect_of`.

## 3. Shapes chosen, and how they differ from today's Python

- **Not given vs `None`** in `update_outline_item`/`update_form_field`: the default is `...` (Ellipsis), shown as `=
  ...` in the stub; `None` clears where the C++ field is optional. Today's Python uses a private `_UNSET`; 4f.6 maps
  `_UNSET` to an omitted keyword.
- **No `"#rrggbb"` colour** on outline items: `color` is three floats, as C++. Today's Python parses hex strings;
  4f.6 keeps that parse in Python.
- **`set_xmp_metadata`** takes both forms instead of a second `set_xmp_metadata_text` method.
- **Errors.** A wrong argument type and a value `json.dumps` cannot serialize are `TypeError` (before the native call);
  NaN/inf and out-of-range values are refused natively as `InvalidArgumentError`; a non-dict JSON top is a `TypeError`
  (the type is `dict`).
- **`to_bytes`** has no password (C++ neither, L117 (2)); `source()` carries the output user password.
- **Empty path** on `write_to_path` is `InvalidArgumentError` (4f.3 D2); today's Python gives `PdfWriteError` (§8).
- **Not re-exported** from `docling_pdf`: `EncryptionAlgorithm`, `Picture`. 4e.3 re-exported only its three error
  types, not `PdfEditor` or `PdfEditorPage`; these two are inputs of `_native.PdfEditor`, and 4f.4 adds no error type.

## 4. The Python runner on `editor4f.tsv`

`tests/test_unit_native_conformance.py` reads `editor4f` with `editor.tsv`'s routing: password tokens (`t+HEX` as a
`str`, `x+HEX` as `bytes`), JSON tokens as dicts, the typed outline and form ops as keywords, contents pages, images
as `Picture`, `encrypt`/`remove_encryption`, XMP bytes and text, `info xmp_text`, and the verbs `reopen`,
`write_path` (targets in a `tempfile.mkdtemp` folder, as `Path`; it also asserts no temporary file is left),
`digest` (FNV-1a 64 of uncompressed output without `/ID`), `annotate` and `encoded_name`.

Nine rows carry inputs Python cannot pass: a `t+` token that is not UTF-8 (`t+ff`, `t+73656372c3`), an algorithm
outside the enum (`RC4-56`), `set_xmp_metadata_text x+3cff`, and JSON that is not a dict. The runner checks each as the
binding's `TypeError` and compares it with the row's `invalid_argument`. Repeated radio states cannot be expressed in a
`dict`; that row is not run in Python (spec §10 says so). All 268 rows pass.

## 5. Commands and results

Each checkpoint: `cd /tmp/step3b1/build-py && cmake --build . --target _native` (and `docling_pdf` for (c)'s bite),
copy `_native`, `pdf_parsers` and `libdocling_pdf.dylib` in-tree, then the affected tests with
`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest …`.

| Command | Result |
|---|---|
| `pytest tests/test_unit_native_conformance.py -k editor4f` (b) | 268 passed |
| `pytest tests/test_unit_native_editor.py` (b) | 22 passed |
| `DOCLING_PDF_TEST_NATIVE_PARITY=1 pytest -s tests/test_regression_native_parity.py -k xmp_text` (c) | 1 passed: 466 documents, 156 with XMP, 156 compared, 0 mismatches, 1 not valid UTF-8, 1–2 s |
| `cmake --build /tmp/step3b1/build-py -j 8 && ctest` (final) | 22/22 |
| `pytest tests/test_unit_native_*.py` (final) | 1062 passed |
| `python -m nanobind.stubgen -q -m docling_pdf._native -o docling_pdf/_native.pyi && git diff --exit-code docling_pdf/_native.pyi`, twice | clean both times |
| `uv run pre-commit run --all-files` | all hooks passed |

Not run: the whole Python suite (L40), a comma-decimal locale (no locale-dependent code in the binding; the C runner
covers the library), Windows (the binding has no platform code beyond `std::filesystem::path` to UTF-8).

**Bites.**

- **Bindings (a, b): ten at once** (disjoint groups; `/tmp/step4f4/apply_bites.py`): `bytes` passwords prepared as
  text; owner password dropped; XMP `str` written as bytes; `EncodedImage.name` fixed; `add_annotation` returns `{}`;
  outline `None` ignored as "not given"; radio buttons reversed; TOC `page_size` dropped; `Picture.alpha` dropped;
  `write_to_path` does nothing. The runner failed 50 `editor4f.tsv` rows covering every group (passwords 15, 74,
  80–82, 86, 87, 92; owner 20, 26, 30, 34, 38, 49, 50; XMP text 118–128, 132–134; name 139–141; annotate 149–152;
  outline 236; radio 252; TOC 290, 306, 307; alpha 320; write_path 340–347). `test_unit_native_editor.py` failed 6 of
  22. Restored (`native.cpp` diff clean), rebuilt, green.
- **XMP parity (c):** in `src/capi/xmp_text.h` `from_utf8`, an invalid lead byte dropped instead of replaced by
  U+FFFD. The parity test failed with one mismatch, `broken_media_box_v01.pdf` (its `begin="\xfe\xff"`). Restored
  (`git diff` clean), rebuilt, green.

## 6. Bugs and findings

Introduced by 4f.4, found and fixed before their checkpoint commits:

- **I1** (binding): a wrong argument type in the hand-written conversions (`nb::cast`) raised `RuntimeError:
  std::bad_cast`. Fixed with `arg_of`/`maybe` on `nb::try_cast`, raising `TypeError`.
- **I2** (runner): `_form_edit` matched op names by prefix, so `update_form_field_values` went to `update_form_field`
  (`KeyError`). Fixed with exact names.

Pre-existing: none new. The one corpus packet that is not valid UTF-8 is scoping F7; native and Python agree on it.
Upstream: none. No backlog item proposed (B51 stays the last used).

## 7. What the tests port and add

`test_unit_native_editor.py`:

- L105's ports: `test_bookmark_style_and_position` (was `test_raw_bookmark_style_and_position`, built by Python's
  editor) now builds the bookmark natively (`color=(1, 0, 0)`, bold, italic, position) and reads it back, with three
  `InvalidArgumentError` refusals; `test_add_annotation_returns_the_annotation` (F5) and
  `test_add_annotation_validates_its_input`.
- Python-level: `test_str_and_bytes_passwords` (prepared or not, on open, `encrypt` and the parser),
  `test_xmp_packet_as_str_or_bytes`, `test_dict_input` (tuples and text keys; `TypeError` for a `str` or a list),
  `test_typed_updates_tell_none_from_not_given`, the radio dict's order (through the field `rects`; `states` are
  sorted), `test_write_to_path_takes_a_pathlike` (`os.PathLike` and `str`), `test_images_take_prepared_pictures`.

`test_regression_native_parity.py`: `test_native_xmp_text_matches_python_on_the_corpus` compares
`DocumentInfo.xmp_text` with `_decode_xmp` of the raw packet; packets declaring a codec outside b6's nine are counted,
not compared (none in the corpus).

## 8. Decisions for the host

- **D2 for Python** (4f.3 §9): an empty path is `InvalidArgumentError` in `_native`; today's `PdfEditor.write(target="")`
  is `PdfWriteError`. 4f.6 either maps it back in the Python wrapper or accepts the change.
- **Re-export** of `EncryptionAlgorithm` and `Picture`: not done (4e.3 re-exported only error types, not the editor
  classes). 4f.6 decides if the public editor needs them; today's public names (`_pdf_images.Picture`, algorithm
  strings) do not.

No user decision is needed.

## 9. Notes for later sub-steps (checked against L116–L121)

- **4f.5** (Rust, L116 (1); not merged with 4f.4, b1): the same set — text/bytes passwords, `EncryptionAlgorithm`,
  `encrypt`/`remove_encryption`, XMP text, `EncodedImage::name`, JSON dictionaries, typed outline/form specs, TOC,
  images, `write_to_path` — and the Rust runner on `editor4f.tsv` (the 9 binding-refused rows are expressible in Rust
  except as noted per type).
- **4f.6** (Python rebase): map algorithm strings and `allow_*` permission names to `EncryptionAlgorithm` and `/P` bits
  (b7); `_pdf_images.Picture` to `_native.Picture`; `_UNSET` to omitted keywords; `"#rrggbb"` to three floats; the
  JSON text `add_annotation` returns to a dict where the public API returns one; `to_bytes` memoryview to bytes where
  needed; D2 (§8); the parity test's B42 counter (L118 (2)); a page view's `images` over `page(n)` and
  `EncodedImage.name` (L117 (4)); `_pdf_output.write_path` replaced by `write_to_path` and pywin32's removal asked
  (L116 (1), L60, 4f.3 §9).
- **4f.7** (compat): `add_annotation` can use the returned annotation (F5); compat's half of L114 (L118 (2)).
- Windows: the binding was not run on Windows; `write_to_path` as the user's own Windows account is still open
  (L121, needs SSH back).
