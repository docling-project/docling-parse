# Step 4f review fix-up (L132): report

This fix-up applies the review validation's fix-now list and the user's answers D1 (refuse a NUL) and D2 (fix the
Windows dangling link now, in one VM session). It sits on `main` after `6020481`, as 6 commits, each made as the
configured user with a sign-off. Nothing was pushed. No branch was made. The C ABI does not change.

| Commit | What |
|---|---|
| `c5431eb` | F3: the TOC page-size recovery restores F6's order |
| `0e3940c` | F5: the dictionary schema refuses `"/"` where the converter reads a name |
| `f9aa274` | F2: the five form-field C entry points allocate nothing before `guarded()` |
| `9825f1e` | D1: C++ (and so Python) `PdfEditor` string arguments with a NUL are `InvalidArgumentError` |
| `28fe195` | D2: Windows `write_to_path` follows a dangling symbolic link; spec §1.5 (D1) and §10 step 1 (D2) |
| `49c0c50` | D2: Windows test that a junction is refused, not followed |

## Fixes

### F3: TOC validation order (`docling_pdf/_pdf_document.py`)
- **Change:** the recovery around `_page_size` now catches `TypeError` as well as `ValueError`. It returns `[]` when
  the outline is empty or `max_depth < 0`, which is when no bookmark survives the filter: every top-level bookmark has
  depth 0, as `ded4b06`'s `_outline_entries` gives it. Otherwise it re-raises the original error, with the pre-4f
  types and messages.
- **Test:** `test_page_size_takes_numeric_strings_and_refuses_a_wrong_length` now has four cases with no outline
  (`(100,)`, `(1,2,3)`, `5`, `[None, 1]`) and three with one bookmark and `max_depth=-1` (`(100,)`, `5`,
  `("a","b")`). Each expects `[]`.
- **Bite:** without the fix the test fails with `TypeError: 'int' object is not iterable` (`_pdf_document.py:86`).

### F5: schema vs converter (`docs/api/schemas/pdf-dictionary.v1.schema.json`)
- **Change:**
  - A value string is `{"type": "string", "not": {"const": "/"}}`.
  - Under the 19 text keys (with or without the slash), `patternProperties` also admits `"/"`.
  - Array items stay name-restricted, as `pdf_syntax.h` converts them.
- **Test:** `test_dictionary_schema_accepts_what_the_converter_accepts` (7 dictionaries; jsonschema via
  `importorskip`) compares the schema's `Draft202012Validator.is_valid` with whether `set_viewer_preferences` accepts
  the dictionary.
- **Bite:** with the old schema, 4 of 7 fail: `{"/Direction": "/"}`, `{"Direction": "/"}`, `{"/A": ["/"]}`,
  `{"/A": {"/B": "/"}}`.

### F2: allocation before the exception guard (`src/capi/docling_pdf.cpp`)
- **Change:** `add_field` now takes the kind as `const char*` and its completion as a template `F&&` instead of
  `std::function`. It builds `nlohmann::json spec{{"kind", kind}}` inside `guarded()`. The five callers pass
  `"text"` … `"signature"`. No `std::function` is left in the file.
- **Test:** none new. An allocation failure cannot be injected without an allocator hook (validation §2). The 1019
  rows (the field rows among them) pass unchanged in C, C++, Python and Rust, and on Windows.
- **Bite:** n/a.

### D1: NUL in editor text (`include/docling_pdf.hpp`, spec §1.5)
- **Change:**
  - `PdfEditor::c_text(const std::string&)` and its overload for an optional throw
    `InvalidArgumentError("editor text cannot hold a NUL byte")`, the category the password case uses. Otherwise they
    return `c_str()`. `c_strings` uses it too.
  - Every string argument of `PdfEditor` now goes through it (no `.c_str()` is left in the class except
    `write_to_path`, which already refused a NUL): free text and every lookup, including the form-field names that
    `update_form_field_values`, `remove_form_field` and `update_form_field` look up.
  - Python binds the C++ SDK (`src/python/native.cpp`), so the public `PdfEditor` raises `PdfEditError`
    `INVALID_EDIT` through `_edit_error`, or `ValueError` where a method has always raised that (checked:
    `add_table_of_contents`).
  - Rust already refused. `set_xmp_metadata_text` carries a length and is unaffected.
- **Note:** a NUL in an `add_table_of_contents` title on a document with no outline is now refused, where 4f
  returned `[]`. That follows from D1.
- **Tests:**
  - C++ `nul_text_case` (`tests/cpp/test_sdk_conformance.cpp`) covers a plain string, an optional, a list item, a
    metadata value, a struct member (`OutlineItem.title`, `FieldChanges.tooltip`) and two lookups. It checks that
    `get_fields()` is unchanged afterwards.
  - Python `test_editor_text_with_a_nul_is_refused_not_cut` covers 13 public methods:
    - form fields: text value, text name, choice option, `update_form_field` tooltip, `update_form_field_values`
      name, `remove_form_field`;
    - outline title, metadata, page-label prefix, named destination;
    - `draw_text`, attachment filename, `add_js`.

    It checks that field `"a"` keeps `"keep"`, and that the outline and the named destinations are unchanged.
- **Bite:** with the check disabled (`if(false and …)`):
  - the C++ runner reports **8 failures**: 7 statuses `ok` instead of `invalid_argument`, plus "field a unchanged";
  - the Python test fails **13 of 13**.

  Both pass with the check restored.

### D2: Windows dangling links (`src/capi/write_path.h`, `tests/cpp/test_write_path.cpp`, spec §10 step 1)
- **Change:** a new shared `detail::follow_links` holds the link loop that POSIX had: `fs::symlink_status` /
  `fs::read_symlink`, 40 at most, dangling links followed.
  - POSIX then applies `realpath(3)` to the folder (unchanged).
  - Windows then applies `fs::weakly_canonical` to the folder, replacing the `shortcut:`
    `weakly_canonical(whole path)`.
  - A junction or mount point is not `fs::is_symlink` (MSVC reports it as `junction`), so it is not followed. It is
    always a folder, so `target_stat` refuses it as not a regular file.
- **Spec:** symbolic links are followed on every platform; another Windows reparse point is refused in step 2.
- **Tests:**
  - The `links` case (`follows_links`) now runs on Windows too. When the link cannot be created it prints SKIPPED and
    does not pass silently.
  - New Windows-only `junction` case: `mklink /J`, then a write to it is refused and nothing reaches the junction's
    folder.
- **Bite (Windows):** with `88d3b6d`'s `write_path.h` and the new test, `write_path.exe` fails
  `FAIL links: PDF output target is not a regular file: …\alias.pdf`. With the fix: 0 failures. On POSIX the `links`
  case already covered the loop, which moved unchanged; it still passes.

## Commands and results

### Mac (arm64, Apple clang)
The host's `/tmp/step3b1/build-native` and `build-py` were **not** rebuilt. This session's permission classifier
refused every command in those folders, a `grep` of their caches included. So I configured fresh builds from source
in `/tmp/step4f-fixup/`, with the same options as their caches:
- `build`: `DOCLING_PDF_BUILD_THREADED_TESTS=ON`;
- `build-py`: Python, memory probe, structure, threaded and Blend2D tests, the venv's nanobind and pybind11.

`build-py`'s `_native`, `pdf_parsers` and `libdocling_pdf.dylib` are copied in-tree. The previous in-tree copies are
backed up in `/tmp/step4f-fixup/orig-modules/`.

| What | Result |
|---|---|
| `cmake --build build`, `ctest` (serial) | **14/14**. A `ctest -j8` run once failed `c_consumer_comma_locale` on "target changed during the write": it and `c_consumer` write the same `dpdf-write-row.pdf` in parallel. A harness artifact, not this change; serial runs pass |
| `c_consumer tests/conformance docling_pdf/pdf_resources` | **1019 rows, 0 failures** |
| `LC_ALL=de_DE.UTF-8 c_consumer … locale` | **1019 rows, 0 failures (comma-decimal locale)** |
| `sdk_conformance …` | **1019 rows + closed, 0 failures** (with `nul_text_case`) |
| `cmake --build build-py`, `ctest` | **22/22** |
| Rust `cargo test --locked` on 1.100.1 (`DOCLING_PDF_LIB_DIR=/tmp/step4f-fixup/build`, own target dir) | **27 passed**; `conformance_rows` 1019 rows, 0 failures, 5 inputs Rust's types refuse |
| pytest `test_unit_native_conformance` (the Python runner), `test_unit_native_editor`, `test_unit_pdf_compat`, `test_unit_pdf_editor{,_navigation,_render,_safety}`, `test_unit_pdf_output` | **1320 passed, 1 skipped** |
| `uv run pre-commit run --all-files` | ruff-format reformatted the new Python test once; rerun clean (exit 0). Then `--files` on the last commit's file: clean |

Not run: the full suite (the fixes reach the C++ SDK's editor strings, the TOC recovery, the schema and
`write_path`; the affected files above cover them), Rust on 1.75.0, sanitizers.

### Windows VM (ARM64, MSVC via Visual Studio 17 2022, over SSH as `<vm-host>\<user>`, `SeCreateSymbolicLinkPrivilege` enabled)
| What | Result |
|---|---|
| Free space first | 9.35 GB free on C: (7.81 GB at the lowest, 9.4 GB after the cleanup) |
| Sources | `git archive 28fe195` of `CMakeLists.txt cmake include src app docling_pdf tests/{cpp,c,conformance}` (28 MB) plus the six corpus files `page_finalization` reads (4 MB), in `C:\Users\<user>\s4fx`; the junction test was added afterwards (`49c0c50`'s file) |
| Configure | `checks.yml`'s no-Python options with zlib-ng 2.3.3 arm64: exit 0 |
| `cmake --build build --config Release` (ALL) | exit 0, 9.6 min |
| `ctest -C Release --output-on-failure` | 14 tests: **11 passed**, including **`write_path`** (as the user account: the DACL/owner case now ran as an ordinary user, L121's gap), `page_finalization`, `pdf_syntax`, `check_exports`. `c_consumer` and `sdk_conformance` fail **only B51's row** (`slice.tsv:294`, 3 checks each). `c_consumer_comma_locale` skipped (UCRT ignores `LC_ALL`, as before) |
| `write_path.exe tests\conformance` | **0 failures**; no SKIPPED line, so the `links` and `junction` cases ran |
| `c_consumer.exe`, `sdk_conformance.exe` | **1019 rows, 3 failures** each, all `slice.tsv:294` (B51); `nul_text_case` passes |
| Bite: `88d3b6d`'s `write_path.h` rebuilt into `write_path` | `FAIL links: … not a regular file`; header restored (timestamp touched, because `Copy-Item` keeps the old time and MSBuild skipped the first rebuild), rebuilt: 0 failures, ctest `write_path` passed |
| Cleanup | `C:\Users\<user>\s4fx` removed (`exists: False`); no `dpdf-write-*` left in `%TEMP%`; other folders untouched |

## Left over
- B51 as before.
- The Mac checks ran on fresh builds in `/tmp/step4f-fixup/` rather than `/tmp/step3b1/` (the permission refusal
  above). The host may rebuild those two folders. The sources are the committed HEAD.
- Not done: x86-64 Windows and an RHEL replay (L62 (3)).

## Codex check findings (`review/step4f-fixup-external-review-codex.md`, `de6502a`; APPROVE WITH CHANGES, 3 × P3)

| # | Finding | Classification | Origin | Fix |
|---|---|---|---|---|
| 1 | The schema accepts `{"Contents\n": "/"}`, which the converter refuses | **LEGITIMATE-MINOR** | the fix-up (`0e3940c`) | `e88f107` |
| 2 | Spec §1.5 claims broader NUL refusal than implemented, and the wrong lookup exception | **LEGITIMATE-MINOR**, wording only | the claim is the fix-up's (`28fe195`); the behaviour predates it | `abdf050` |
| 3 | §10 says "another reparse point" where the guard covers name-surrogate ones only | **LEGITIMATE-MINOR**, wording only | the claim is the fix-up's (`28fe195`); the guard is from 4f.3, `_pdf_output.py`'s `lstat` rule | `abdf050` |

1. **Schema pattern.**
   - JSON Schema specifies `pattern` with ECMA-262 semantics. There, without the `m` flag, `$` matches only at the end
     of input, so the schema itself was right.
   - Python's `jsonschema` uses `re.search`, where `$` also matches before a final newline. So the validator and our
     test said "valid" for `{"Contents\n": "/"}` and `{"/Contents\n": "/"}`. Reproduced: schema `True`, converter
     `ValueError`. The converter's `text_keys()` is an exact set lookup.
   - The fix replaces `$` with `(?![\s\S])`, which means end of input in both engines. Checked in Python `re` and
     Node (`/u`): `Contents` and `/URI` match; `Contents\n` and `URIx` do not. The group is now non-capturing.
   - Test: the two newline-suffixed keys were added to `test_dictionary_schema_accepts_what_the_converter_accepts`.
     9 passed. Bite: with the previous pattern, 2 of them fail.
2. **§1.5 scope.**
   - The code refuses only strings that reach C as `const char*`. Inputs that carry their length or travel as JSON
     keep a NUL, and are not cut: `set_xmp_metadata_text` (text and size), and strings inside `add_annotation` and
     `set_viewer_preferences` dictionaries, which `json.dumps` writes as `\u0000`. `add_uri` goes through an
     annotation dictionary. This matched the validation's probe (§1.1: annotation `/Contents` and `add_uri` kept),
     so there is no truncation or wrong-target write here.
   - `get_pages_showing_field` maps a refused argument to `KeyError` (`_native_errors(KeyError)`,
     `_pdf_document.py:595`), as it always did for an unknown name.
   - Only §1.5's wording changed. It now covers C-string inputs, names `KeyError` and `ValueError` with their methods,
     and lists the inputs that keep a NUL. No code change, as the host asked.
3. **Windows guard.**
   - `target_stat` (`write_path.h:124-128`) refuses a directory or a reparse point whose tag has the name-surrogate
     bit (symbolic link, junction, mount point).
   - Other reparse points (cloud placeholders, WOF, dedup) count as regular files, as Python's `os.lstat` treats them
     on Windows.
   - §10 step 1 now says exactly that. No code change.

Rerun: `pytest tests/test_unit_pdf_editor.py -k schema` 9 passed, and its bite as above; `uv run pre-commit run
--all-files` clean. Nothing else was touched (no native code changed).
