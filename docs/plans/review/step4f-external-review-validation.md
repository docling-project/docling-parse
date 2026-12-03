# Step 4f external review: validation

Validates `review/step4f-external-review-codex.md` (Codex, REQUEST CHANGES, 5 findings) against `main` at `0dd4944`.
Every claim was checked in the code; findings 1, 3 and 5 were reproduced through the public Python `PdfEditor`.

**Method for "before 4f":** a temporary worktree of `8251b15` (now removed) with the current build's
`pdf_parsers`/`_native` extensions copied in. The pybind11 editor engine that the old Python used changed in 4f only
in the destination resolver (L114), which has nothing to do with these probes. Both trees ran the same scripts with
`PYTHONPATH=<tree> python -P`, reading back with pypdf 6.21.1 (`original_bytes`). The probes are in
`/tmp/step4f-validation/probes/` (`nul*.py`, `f6.py`, `schema.py`).

## Summary

| # | Finding | Classification | Origin | Call |
|---|---|---|---|---|
| 1 | NUL truncation | **LEGITIMATE**, and wider than reported | the public Python since 4f.6a (`4dd3249`); the C++ SDK since 4e, with 4f.2 (`a1cfb49`) adding more cases | **fix now** (L42 (a); (c) data corruption). The approach is a **user decision (D1)** |
| 2 | Allocation before the exception guard | **LEGITIMATE-MINOR** | 4f.2 `a1cfb49` | **fix now** (L42 (a)); about 15 lines |
| 3 | F6 order in TOC conversion | **LEGITIMATE-MINOR** | 4f.6a `4dd3249`, half-fixed by 4f.7 `b33d007` | **fix now** (L42 (a)); 2 lines and a test |
| 4 | Windows dangling links | **LEGITIMATE-MINOR** (the deviation is documented in the report as D4 but never accepted, and the spec contradicts it) | 4f.3 `e6f8b81` | **user decision (D2)**. Recommended: a spec caveat now and B53 for 5c's planned VM session |
| 5 | Schema vs converter | **LEGITIMATE-MINOR** | 4f.2 `5b3d323` (schema only; the converter matches pre-4f Python) | **fix now** (L42 (a)); schema only, plus a test |

None of the findings is WRONG or NOISE. The review's severities hold, except that finding 1 is worse than described:
it also hits lookups by name (see 1.2).

---

## 1. NUL truncation: LEGITIMATE (wider than reported)

### 1.1 Reproduction (public Python `PdfEditor`, value `"before\x00after"`)

| Input | `8251b15` | HEAD |
|---|---|---|
| `add_text_field` value, tooltip, name | kept | **`before`** |
| `add_choice_field` option | kept | **`before`** |
| `update_form_field_values` value | kept | **`before`** |
| `update_form_field` tooltip | kept | **`before`** |
| `add_outline_item` title, `update_outline_item` title | kept | **`before`** |
| `add_metadata` `/Title` | kept | **`before`** |
| `set_page_label` prefix | kept | **`before`** |
| `add_named_destination` title | kept | **`before`** |
| `add_js` script | kept | **`before`** |
| `draw_text` (content stream `(beforeX\x00afterX) Tj` before, `(beforeX) Tj` now) | kept | **`before`** |
| `add_attachment` filename and description (`/F`, `/UF`, `/Desc`, name-tree key) | kept | **`before`** |
| `add_annotation` `/Contents`, `set_viewer_preferences` (JSON text, NUL travels as `\u0000`) | kept | kept |
| `add_uri` | kept | kept |
| password with NUL | `ValueError` | `ValueError` (unchanged, L117 (1)) |

The old Python kept every input, because pybind11's `std::string` carries the length. No input truncated in the
pybind11 engine. Every truncation at HEAD comes from the new path. Its root cause is `include/docling_pdf.hpp`, which
passes `.c_str()` at about 45 call sites (`:1867` draw_text, `:1903-1904` metadata, `:1940-1946`, `:1971-1996`
outline, `:2012-2013`, `:2031`, `:2043`, `:2078-2156` fields, `:2197-2222` attachments and JS, `:2284`) into C
functions that take NUL-terminated `const char*` (spec §1.2, `docs/api/spec.md:195`: "Inputs are NUL-terminated
`const char*`"). `src/python/native.cpp` binds the C++ SDK, so Python inherits the cut. Rust does not:
`rust/docling-pdf/src/lib.rs:122-123` refuses a NUL as `InvalidArgument`. C++ refuses NUL only for passwords
(`hpp:1286-1291`) and paths (`hpp:1758-1763`). The four languages disagree today: Rust refuses, C++ and Python
truncate silently, and the C ABI cannot express a NUL at all.

### 1.2 Missed by the review: a name with a NUL changes a different field

```
e.add_text_field(page_no=1, name="a", rect=(0,0,50,20), value="keep")
e.update_form_field_values(fields={"a\x00zzz": "overwritten"})
  8251b15: PdfEditError "the form has no field named 'a\x00zzz'"
  HEAD:    returns 1; field "a" is now "overwritten"
e.remove_form_field(name="a\x00zzz")
  8251b15: PdfEditError
  HEAD:    field "a" is removed
```

The same holds for `update_form_field`, `get_pages_showing_field`, `remove_attachment` and `get_attachment`: each
looks up the name cut at the NUL.

### 1.3 Classification and L42

**Introduced.** In the public Python, by 4f.6a's rebase (`4dd3249`). In the C++ SDK, by 4e for the 4e editing
functions and by 4f.2 (`a1cfb49`) for the typed outline and form inputs. **Fix now**, under L42 (a): 4f.6a changed
the behaviour of today's Python API (L99). It is also L42 (c) data corruption: stored text silently differs from what
the caller passed, and an edit or deletion lands on another field. The inputs are unusual, but the change is silent
and destructive. It is not exit-blocking.

### 1.4 Fix: two options, and the choice is the user's (D1)

- **A. Refuse a NUL, as passwords and paths already do (recommended).** Add one helper in `docling_pdf.hpp`, for
  example `detail::text(const std::string&, const char* what)`, which throws `InvalidArgumentError("<what> holds a NUL
  byte")` and otherwise returns `c_str()`. Use it at every caller-text `.c_str()` site, in `c_strings`, and in the
  `OutlineItem`/`OutlineChanges`/`FieldChanges` members. This is about 50 lines in one file. The C ABI, Rust (it
  already refuses), the runners and the spec tables do not change. The spec gets one sentence in §1.2: "C++ and
  Python refuse a NUL in input text (`INVALID_ARGUMENT`), as Rust does".
  - Python then raises `PdfEditError(INVALID_EDIT)` through `_edit_error` (`_pdf_document.py:104-114`), or
    `ValueError` where a method passes `argument_error`.
  - **Behaviour change:** input that today's Python stored intact is now refused. That needs the user's acceptance
    under L70/L99, as L128 did for C1–C4.
  - Tests: a C++ `nul_text_case` beside `nul_password_case` (`tests/cpp/test_sdk_conformance.cpp:1896`), with one
    call per kind (a scalar, an optional, an array element, a struct member). A Python test parametrized over about
    six public methods (text value, outline title, metadata, `draw_text`, `update_form_field_values`,
    `remove_form_field`) checks the refusal and that field `"a"` is unchanged. Bite: with the helper's check removed,
    both tests fail (no exception, and field `a` is overwritten or removed).
- **B. Carry lengths across the C ABI (Codex's fix; it keeps today's Python exactly).** About **21 C functions plus 2
  structs** take free text that the old Python kept: `draw_text`, `append` (outline title), `add_metadata`
  (key/value arrays), `set_page_label`, `add_named_destination`, `update_form_field_values` (name/value arrays),
  `remove_form_field`, the five `add_*` fields (name, value, options and states arrays, tooltip),
  `update_form_field` with `dpdf_field_changes_t`, `add_outline_item`/`update_outline_item` with
  `dpdf_outline_item_t`, `add_table_of_contents`, `add_attachment`, `remove_attachment`, `get_attachment`, `add_js`
  and `get_pages_showing_field`. The arrays need parallel length arrays or a span type.
  - The ABI is not frozen (L60 A1), so this is allowed. But it reaches the C header and implementation, the C++ SDK,
    a bindgen regeneration (which needs a container, L123), the Rust wrappers (dropping `CString`), all four runners
    plus new rows, and the spec tables. Several hundred lines, a sub-step of its own.
- **C. Hybrid: refuse a NUL now, carry lengths post-v1.** This is option A plus backlog entry B54 below. Same cost now
  as A.

Recommendation: **A** (or C). It is the existing pattern in this codebase (Rust, passwords, paths). It matches the C
ABI's documented NUL-terminated inputs, and it removes the silent change at a small fraction of B's cost. A NUL in
PDF text has no use in practice. If the user insists on L70 ("today's Python keeps it"), the answer is B.

---

## 2. Allocation before the exception guard: LEGITIMATE-MINOR

**Evidence.** `src/capi/docling_pdf.cpp:3625-3641`: `add_field(..., nlohmann::json spec, ..., const
std::function<void(nlohmann::json&)>& complete)` enters `guarded()` only inside its body. The five callers
(`dpdf_editor_add_text_field` `:3698`, `add_checkbox`, `add_choice_field`, `add_radio_group`,
`add_signature_field`) are `extern "C"` functions. They build the `{{"kind", "text"}}` JSON object (a map node and a
string, so heap allocation) and the `std::function` from a capturing lambda (heap allocation when it exceeds the
small-buffer size) as arguments, before the guard. A `std::bad_alloc` there leaves the `extern "C"` function:

- Clang/GCC: it unwinds into the caller. For a C caller that is undefined behaviour; the C++ SDK gets `bad_alloc`
  instead of `INTERNAL`.
- MSVC `/EHsc`: the compiler assumes C-linkage functions never throw, the same mechanism as W1 (L121), so the
  outcome is undefined, likely `std::terminate`.

**Scope (whole C layer).** A script over every `DPDF_API` definition in `src/capi/docling_pdf.cpp` (the only `.cpp`
of the C layer; 176 definitions) listed each body that does not start with `return guarded(`. The only ones that do
work before a guard are these **five**. The others are null-checked getters, retain/release, or go through
`page_edit`, `document_edit` or `copy_page`, which are templates or plain functions that call `guarded()` first and
allocate nothing before it. No helper is defined inside the 11 `extern "C"` blocks (the W1 fix holds).

**Origin and call.** Introduced in 4f.2 (`a1cfb49`). Only reachable when a few-byte allocation fails, so not
critical. **Fix now** under L42 (a), because it is small and in 4f's own code.

**Fix.** `add_field` takes `const char* kind` and a template `F&& complete` instead of `std::function`. It builds
`nlohmann::json spec{{"kind", kind}}` inside `guarded()`. The callers pass `"text"`, `"checkbox"` and so on. About 15
lines. **Test:** no practical bite, because an allocation failure cannot be injected without an allocator hook. The
existing `editor4f.tsv` field rows prove the behaviour is unchanged. Proof by reading, plus rerunning the five-callers
grep above.

---

## 3. F6 validation order: LEGITIMATE-MINOR

**What F6 requires.** `review/step4f-scoping.md:583` (§9 F6) says `_add_table_of_contents` returns `[]` for an
invalid argument when there is no outline, because validation comes after the emptiness check. Its disposition is
"port keeps the order (L70)". The old code (`8251b15:_pdf_document.py:1388-1415`) filters the entries by `max_depth`,
returns `[]` if none survive, and only then checks `size` and `page_size`.

**What the code does.** `docling_pdf/_pdf_document.py:1203-1212` converts `page_size` first. On `ValueError` only,
it returns `[]` if `self._outline()` is empty. The native call keeps F6's order (`docling_pdf.cpp:3918` filters
first). Two gaps remain:

- (a) The recovery tests the unfiltered outline, so `max_depth=-1` (nothing survives) still raises.
- (b) `TypeError` from `float()` or from unpacking is not caught, even with no outline.

**Reproduction (`f6.py`).**

| Case | `8251b15` | HEAD |
|---|---|---|
| 1 bookmark, `max_depth=-1`, `page_size=(100,)` | `[]` | `ValueError` |
| 1 bookmark, `max_depth=-1`, `page_size=5` | `[]` | `TypeError` |
| 1 bookmark, `max_depth=-1`, `page_size=("a","b")` | `[]` | `ValueError` |
| no outline, `page_size=5` | `[]` | `TypeError` |
| no outline, `page_size=[None, 1]` | `[]` | `TypeError` |
| no outline, `page_size=(100,)`, `("a","b")`, `"Nope"`, `size=-1` | `[]` | `[]` |
| 1 bookmark, bad `page_size` (entries survive) | raises | raises (same types and messages) |

The difference is user-visible, but only for invalid arguments.

**Origin and call.** Introduced in 4f.6a (`4dd3249`). 4f.7 (`b33d007`) repaired the no-outline `ValueError` case
only. **Fix now** under L42 (a).

**Fix.** Entries survive exactly when the outline is non-empty and `max_depth` is `None` or ≥ 0: every top-level item
has depth 0 (`8251b15` `_outline_entries`). So in `_add_table_of_contents`:

```python
except (ValueError, TypeError):
    if not self._outline() or (max_depth is not None and max_depth < 0):
        return []
    raise
```

**Test.** In `test_page_size_takes_numeric_strings_and_refuses_a_wrong_length` (`tests/test_unit_pdf_editor.py:2088`),
add `page_size=5` to the no-outline loop. After the outline item is added, assert
`add_table_of_contents(max_depth=-1, page_size=(100,)) == []` and the same for `page_size=5`. Bite: today's code fails
all three asserts.

---

## 4. Windows dangling links: LEGITIMATE-MINOR (undisclosed in the spec); the decision is the user's (D2)

**What is promised.** L112 scopes a port of `_pdf_output.py`'s semantics, "real-path resolution" included.
`docs/api/spec.md:1266-1267` says "links are followed, a dangling one too (the file is created at its target)", with
no platform caveat. The 4f.3 report lists **D4** ("Windows: a dangling link is not followed",
`step4f3-implementation-report.md:286-288`). No ledger entry accepts it: L119 and L121 do not mention it.

**What the code does.**

- POSIX `real_path` (`src/capi/write_path.h:292-309`) follows the last component's links, up to 40, even when they
  dangle, and then calls `realpath(3)` on the folder. That is Python's `os.path.realpath`.
- Windows `real_path` (`write_path.h:118-120`) is `fs::weakly_canonical(fs::absolute(path))`. For a dangling link it
  leaves the leaf unresolved, so `target_stat` sees a name-surrogate reparse point and throws "not a regular file"
  (`:107-110`). The `shortcut:` comment says so.
- The Windows test excludes links (`tests/cpp/test_write_path.cpp:132`, `:403-405`).

**The deleted Python on Windows.** `_pdf_output.write_path` called `os.path.realpath` (`8251b15:_pdf_output.py:232`).
On Windows (Python ≥ 3.8, ntpath's non-strict mode), that resolves a dangling link through its readlink fallback, so
the file was created at the link's target, as on POSIX. HEAD instead refuses with `WRITE`; the target and the link
stay untouched. That is safe (no data loss) but a deviation. Python's own tests skipped this case on Windows
(creating a link needs a privilege).

**Origin and call.** Introduced in 4f.3 (`e6f8b81`). Not critical, not exit-blocking. L42 (a) would allow fixing it
now, but the fix only matters on Windows. The POSIX loop uses `fs::symlink_status`/`fs::read_symlink`, which are
portable, so the Windows branch could reuse it, with `weakly_canonical` for the folder (MSVC's handling of junctions
and other reparse points makes this untrivial). It can't be verified without a Windows run, and L120 approved no
further VM session in 4f. An unverified change on the only platform it affects is not a fix. So this is a host/user
question:

- **(a) Recommended:** accept D4 for now. Add the spec caveat at `spec.md:1266` ("on Windows a dangling link is
  refused, `WRITE`; B53"). Record **B53** and fold the fix and its test (the `links` case enabled on Windows, run as
  SYSTEM or with Developer Mode) into the Windows VM session that 5c already has (L62 (3)). No extra session.
- (b) Fix now, unverified, and verify at 5c (not recommended: it ships untested code).
- (c) Fix now with one more VM session in 4f (amends L62 (3) again, as L120 did).

---

## 5. Schema vs converter: LEGITIMATE-MINOR

**Reproduction (`schema.py`, jsonschema 4.26.0 `Draft202012Validator`).**

| Input | Schema | Converter (HEAD) | `8251b15` Python |
|---|---|---|---|
| `{"/Direction": "/"}` and `{"Direction": "/"}` | valid | `ValueError: … a PDF name must not be empty` | same refusal |
| `{"/A": ["/"]}` (an array item is a name even under a text key) | valid | refused | refused |
| `{"/A": {"/B": "/"}}` | valid | refused | refused |
| `{"/Contents": "/"}` (text key) | valid | accepted (text) | accepted |

The converter (`src/capi/pdf_syntax.h:100-103`, `:175`) behaves exactly as the old Python. Only the schema
(`docs/api/schemas/pdf-dictionary.v1.schema.json:20-29`) is too loose: the value's `{"type": "string"}` admits `"/"`,
and the restriction exists only in the description's prose. No test reads the schema
(`grep pdf-dictionary.v1 tests` finds nothing).

**Origin and call.** Introduced in 4f.2 (`5b3d323`), schema only. **Fix now** under L42 (a). It is tiny, and the
schema is a published artifact with a versioned `$id`.

**Fix.**

- In `value`, replace `{"type": "string"}` with `{"type": "string", "not": {"const": "/"}}`.
- In `dictionary`, add `"patternProperties": {"^/?(Contents|URI|T|TU|TM|Subj|RC|M|NM|DA|DS|JS|Lang|F|UF|Desc|Reason|ContactInfo|Location)$": {"anyOf": [{"const": "/"}, {"$ref": "#/$defs/value"}]}}`.
  `additionalProperties` then covers only the other keys. Arrays keep `value`, so `"/"` in an array is refused, as
  the converter does.

About 10 lines.

**Test.** A small Python test (`pytest.importorskip("jsonschema")`; jsonschema is only a transitive dependency in
`uv.lock`) checks that `is_valid` equals the converter's acceptance for the four inputs above, through
`set_viewer_preferences`. Bite: the current schema fails on three of the four. The nesting limit (499) and
non-finite numbers stay in prose: JSON cannot carry non-finite numbers, and the depth limit is not worth a schema
construct.

---

## Not in the review (hit while checking; no hunt)

- **M1 (part of finding 1):** a NUL in a lookup name edits or deletes a different field (§1.2). Same origin and fix
  as finding 1.
- Nothing else was found. The extern "C" audit (§2) found no further W1-style helper.

## Fix now

The order fits the serial commits on `main`:

1. **F3:** `_pdf_document.py` recovery condition plus test (2 lines and 3 asserts).
2. **F5:** schema `not const "/"` plus text-key `patternProperties`, plus the schema test (about 10 lines JSON, about
   20 lines test).
3. **F2:** `add_field` builds the JSON inside the guard and takes a template callback (about 15 lines). Rerun the
   five-callers grep, ctest and the C/C++ runners.
4. **F1, after D1:** option A, the C++ SDK NUL check (about 50 lines in `docling_pdf.hpp`, one spec sentence, the C++
   and Python tests). Option B instead would be its own sub-step of several hundred lines across C, C++, Rust
   (bindgen) and the four runners.
5. **F4, after D2:** under (a), the one-line spec caveat plus B53.

Size with D1 = A and D2 = (a): about 100 lines of code and tests plus 2 lines of spec, one fix-up sub-step, no VM
session. Verification is proportional (L40): ctest, the C/C++ runners, the touched Python test files, then the full
suite and pre-commit once.

## User decisions

- **D1 (finding 1): how C++ and Python treat a NUL in input text.**
  - (A) Refuse it with `INVALID_ARGUMENT`, as Rust, passwords and paths do. Small; changes today's Python, which kept
    it. **Recommended.**
  - (B) Carry lengths across the C ABI, about 21 functions plus 2 structs, in all four languages. Keeps today's
    Python exactly; a sub-step of its own.
  - (C) A now, B post-v1 (B54).
- **D2 (finding 4): Windows dangling links.**
  - (a) Accept D4 now with a spec caveat; fix and verify in 5c's planned Windows session (B53). **Recommended.**
  - (b) Fix now unverified.
  - (c) Fix now with one more 4f VM session.

## Proposed backlog entries

| # | From | Entry |
|---|---|---|
| B53 | 4f review (finding 4) | On Windows `write_to_path` refuses a dangling symbolic link (`WRITE`, "not a regular file") instead of creating its target as POSIX and the pre-4f Python did (`write_path.h:118-120`, report D4). Introduced in 4f.3; safe refusal. Port the POSIX link loop to the Windows `real_path` and enable the `links` case of `test_write_path.cpp` on Windows, in 5c's VM session. (Only if D2 = (a).) |
| B54 | 4f review (finding 1) | The C ABI takes NUL-terminated text, so C++ and Python refuse a NUL that pre-4f Python stored. Carry lengths for PDF text (about 21 functions, 2 structs) if a user needs it. (Only if D1 = C.) |
