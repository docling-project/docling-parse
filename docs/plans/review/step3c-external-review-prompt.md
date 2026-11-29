# Step 3c external review prompt (nanobind slice)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L55–L57** (go, decisions A1 memoryview columns, A2 linked wheels plus split probes,
  b2–b15, 3c.3 outcomes, O8 closed), L52–L54 (the 3b SDK and its borrowing rule), L46, L39 (delvewheel), L40,
  **L42 (port, not bug hunt)**, the step log row "3c", the Post-v1 backlog.
- `docs/plans/standalone-multilanguage-bindings.md` §3 rules 1–5, §4, §9.2, **§9.3**, §13.2, §13.5, **§14 "3c"**
  (exit: Python conformance passes; `a = page.cells(WORD).x0; page.close()` followed by reading `a` is valid under
  ASan; the boundary benchmark is recorded) and its migration rule (pybind11 module and public
  `docling_pdf/__init__.py` unchanged until 4a; no re-export in 3c, L56 b4).
- The implementation: `git log --oneline 02f846c..8457545`, `git diff 02f846c..8457545 -- . ':!docs/plans'`
  (3c.1 `b33b7c3..7271db3`, 3c.2 `8dd6196..a5efab3`, 3c.3 `56864b5..622a08f`, 3c.4 `16e8c60..bed3203`).
- Reports: `docs/plans/review/step3c-scoping.md`, `step3c1-…`, `step3c2-…`, `step3c3-…`,
  `step3c4-implementation-report.md`.

## Check
1. **Binding** (`src/` nanobind sources for `_native`, `include/docling_pdf.hpp` `Column::data()`): 1:1 with the
   SDK and `docs/api/spec.md`; every memoryview (columns, `Image.pixels`) keeps its owner alive for its own
   lifetime and is read-only with correct strides; `close()`/`CLOSED`, copy rules, no pickling; GIL released
   around native work and never held across a wait that a native thread needs, and never released while Python
   objects are touched; exception mapping; interpreter-shutdown handling (`_Py_IsFinalizing`, limited-API branch).
2. **Build and packaging** (`CMakeLists.txt`, `setup.py`/`pyproject.toml`, `local_build.py`, `wheels.yml`,
   `checks.yml`): C API ON by default without side effects (no install to system prefixes during wheel builds);
   `libdocling_pdf` stays in the package directory on every platform and is found library-relative
   (`$ORIGIN`, `@loader_path`, Windows DLL search); repair tools (auditwheel, delocate, delvewheel with
   `--ignore-existing --with-mangle`) leave it in place and bundle the MSVC runtime; one Python finder for
   pybind11 and nanobind; the nanobind pin; the split-probe option is off by default and cannot leak into
   shipped wheels; would the CI workflows work as written (CI has never run, Q16)?
3. **Tests and proofs** (`tests/test_unit_native_conformance.py`, the committed stub and its drift check, the
   ASan exit proof and bite reported in 3c.3, the GIL bite): do they prove the 3c exit? Are reads ASan-visible?
4. **MSVC evidence** (3c.1): the `check_exports` MSVC branch and its bites; L54's evaluation-order evidence.
5. **O8 benchmark** (`docs/plans/review/bench/`): does the measurement support L57's O8 closure?
6. **Scope (L42, L56)**: anything added beyond the slice, or anything the 3c exit needs that is missing.

## Caveats known to the host
- Python names and the public surface are not re-exported until 4a (L56 b4); per-category exception types are 4a.
- Split mode is probed, not shipped (L56 A2). O8 is closed by L57.
- Not verified: native x86-64, cibuildwheel itself, CI (Q16), a machine without the VC++ Redistributable.
- Classify each finding as introduced by 3c / pre-existing / upstream, and as blocking or not.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, the classification above, and a concrete fix. Keep it concise. The host writes your stdout to
`docs/plans/review/step3c-external-review-codex.md`.
