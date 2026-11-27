# Step 2e external review: validation

- Review: `review/step2e-external-review-codex.md` (Codex, REQUEST CHANGES: 1 blocking, 2 should-fix, notes).
- Code: `main` at `9e7956d` (code at `737c198`); `git diff 2f4540a..737c198 -- . ':!docs/plans'`.
- Validator: host subagent, 2026-11-27. Read-only on the tree; scratch work in `/tmp/v2e/` (probe sources
  `src/probe.cc`, `src/probe2.cc`, PDF generator `src/mkpdfs.py`, the current header in `orig/`, the proposed
  header in `fixed/`). Experiments: system qpdf **11.8.0** (`qpdf-devel-11.8.0-5.el10.aarch64`, gcc 14.4.1) in an
  arm64 `quay.io/centos/centos:stream10` container (`--memory 4g`, each run under `ulimit -v 2000000` and
  `timeout 20`), and bundled qpdf **12.4.2** (`externals/lib/libqpdf.a`) on macOS. Container removed afterwards
  (`docker ps -a` empty). Targeted runs only (coordinator directive): no test suite was run.

## Summary

| # | Finding | Classification | Recommendation |
|---|---|---|---|
| 1 | Outline cycles unbounded at the depth limit | **LEGITIMATE** (blocking, reproduced) | fix now (2e) |
| 2 | Returned named helper leaves dangling references | **LEGITIMATE-MINOR** (reproduced with elision disabled; latent with default flags) | fix now (2e), one line |
| 3 | Damaged-file skip also masks bundled-qpdf regressions | **LEGITIMATE-MINOR** (env-var gate); per-fixture scoping **OVER-CAUTIOUS** | fix now (2e), env-var gate only |
| N | Reviewer's notes (switches, L38, delvewheel, SDDL, CentOS job) | agree, no new finding | none |
| M | Missed: a wide shared-tail outline is quadratic in qpdf 12 and 11 | pre-existing, not 2e | later (note in the ledger, 3b robustness) |

Counts: 1 legitimate, 2 legitimate-minor, 1 over-cautious part (of finding 3), 0 wrong, 0 noise.

## Finding 1: outline cycles unbounded at the depth limit: LEGITIMATE

**Claim.** `cut_sibling_cycles` returns at `depth > 50` (`src/parse/qpdf/outline_helper.h:24-27`) before it
walks the depth-51 sibling list, but qpdf 11.8 still walks that list.

**Code.** qpdf 11.8 `libqpdf/QPDFOutlineObjectHelper.cc` (source in `/tmp/step2e1/qpdf11/src`, `QPDF_VERSION
"11.8.0"`): the constructor returns at `depth > 50`, then `checkSeen`, then
`while (!cur.isNull()) { QPDFOutlineObjectHelper new_ooh(cur, dh, 1 + depth); ... m->kids.push_back(new_ooh);
cur = cur.getKey("/Next"); }` with no loop check. A depth-50 item therefore walks its depth-51 children's `/Next`
list (each child constructor returns at once), and a cycle there appends kids forever. The pre-scan never looks at
that list. qpdf 12.4.2 has a per-list `children` set in the same loop, so it is bounded.

**Experiment.** Crafted PDFs (`/tmp/v2e/pdfs/`): a `/First` chain of 50 items, the depth-51 item's `/Next` pointing
to itself (`depth51_self`) or a two-item cycle at depth 51 (`depth51_cycle2`); controls at depth 50 and 52, a
top-level cycle, a depth-2 sibling cycle, a self-referencing `/First`, a `/First` child cycle, an acyclic outline
with a named destination. The probe calls `pdflib::make_outline_helper`, counts all nodes through `getKids()`,
resolves each top-level destination, and checks the cut object is restored.

```
qpdf 11.8 (container)   current header (orig)                       proposed header (fixed)
acyclic                 top=3 nodes=5, dests ok, restored=1          same
named_dest              top=1 nodes=1 dest=[3 0 R /XYZ 0 100 0]      same
top_cycle               nodes=1                                       same
sibling_cycle (depth 2) nodes=3                                       same
self_first              nodes=2                                       same
child_cycle             nodes=3                                       same
depth50_self            nodes=50                                      same
depth51_self            std::bad_alloc, SIGABRT at 1.9 GB (1.7 s)    nodes=51 restored=1 (object 55), 7.5 MB
depth51_cycle2          std::bad_alloc, SIGABRT at 1.9 GB (4.3 s)    nodes=52 restored=1 (object 56), 7.5 MB
depth52_self            nodes=51                                      same
```

Bundled qpdf 12.4.2 (macOS, no pre-scan) gives the same `top`/`nodes`/destinations as the proposed header on qpdf
11.8 for all ten files, so the fix reaches qpdf 12's result. Without the memory cap the depth-51 file grows until
the OOM killer stops it, as the 2e.1 report saw for the depth-2 case (15 GB).

**Minimal fix** (`outline_helper.h`, once; all 8 call sites already go through it): drop the early return and
skip only the expansion past depth 50, which is what qpdf 11 does (depth-51 items are listed, never expanded or
marked seen):

```diff
-      if(depth > 50)
-        {
-          return;
-        }
       QPDFObjGen::set siblings;
 ...
-          if(expanded.add(item))
+          // qpdf 11 lists a depth-50 item's children but expands none of them.
+          if(depth <= 50 and expanded.add(item))
```

Update the comment at lines 18-20 accordingly ("items deeper than 50 are listed, not expanded"). A single visited
set across the whole walk (the alternative in the brief) is wrong: it would also cut acyclic outlines whose lists
share items, which qpdf 12 keeps. The walk stays bounded: each item is expanded at most once and each list walk
stops at its first repeat.

**Regression test.** Add the depth-51 self-loop to `tests/outline_fixtures.py` and one short test next to
`test_cyclic_outline_is_read_and_left_unchanged` (`tests/test_unit_pdf_editor_navigation.py`) that reads
`editor.outline` from it. It runs in the CentOS job's unit step (`checks.yml:140`, qpdf 11.8) and on every bundled
build. Codex's subprocess-with-timeout wrapper is not needed: a regression aborts or OOM-kills the job, which is a
visible failure (the job runs without xdist); a cap would add harness code for no extra signal.

## Finding 2: returning the named helper leaves dangling references: LEGITIMATE-MINOR

**Code.** `outline_helper.h:72-73`: `QPDFOutlineDocumentHelper helper(qpdf); return helper;`. qpdf 11.8's
constructor stores `*this` in every outline item (`Accessor::create(cur, *this, 1)`, `Members::dh` is a reference);
the class declares a destructor, so it has no implicit move, and a non-elided return copies it. The copy shares
`m`, but the items still refer to the destroyed local; `getDest()` on a named destination calls
`m->dh.resolveNamedDest`, which reads the dead object's `qpdf` reference. NRVO is allowed, not guaranteed.

**Experiment** (qpdf 11.8, container). `objdump` of `make_outline_helper` built with `-O0 -fno-elide-constructors`:
the current header calls `QPDFOutlineDocumentHelper(QPDFOutlineDocumentHelper const&)` and the destructor; the
proposed header calls only `QPDFOutlineDocumentHelper(QPDF&)`. ASan reported nothing (the stale read happens inside
the uninstrumented system `libqpdf`), so `/tmp/v2e/src/probe2.cc` overwrites 16 KB of stack after the call and then
resolves the named destination of `named_dest.pdf`:

```
orig,  -O0 -fno-elide-constructors   Segmentation fault, rc=139
fixed, -O0 -fno-elide-constructors   dest=[ 3 0 R /XYZ 0 100 0 ], rc=0
orig and fixed, -O0 and -O2          dest=[ 3 0 R /XYZ 0 100 0 ], rc=0   (GCC applies NRVO by default)
```

So it is real but latent: the qpdf < 12 branch is compiled only by the RHEL build (GCC, NRVO on by default). Minor,
but the fix is one line and removes the reliance on an optional optimisation.

**Minimal fix.** Return a prvalue (C++20 guarantees direct construction; the call sites
`QPDFOutlineDocumentHelper x = make_outline_helper(...)` are prvalue initialisations too). The restore guard is
destroyed after the return object is constructed, so the cycles are still cut while qpdf reads. Both `#if` branches
then end the same, so the return can move below the `#endif`:

```diff
     } guard{cut};
-    QPDFOutlineDocumentHelper helper(qpdf);
-    return helper;
-#else
-    return QPDFOutlineDocumentHelper(qpdf);
 #endif
+    return QPDFOutlineDocumentHelper(qpdf);
   }
```

The probes above ran with this change in `fixed/outline_helper.h` (as `return QPDFOutlineDocumentHelper(qpdf);`
inside the branch); results identical, restore verified.

## Finding 3: damaged-file skip also masks bundled-qpdf regressions: LEGITIMATE-MINOR (gate); OVER-CAUTIOUS (per-fixture scope)

**Code.** `tests/test_unit_damaged_pages.py:95-98`: the skip fires on any `PdfLoadError` containing "unable to find
trailer dictionary", on every build. These tests exist to prove qpdf rebuilds a truncated file
(docling-parse#374). On a bundled build, a qpdf bump that loses trailer reconstruction would turn 12 failures into
12 skips: exactly the regression the file guards. No experiment needed; the condition is visible in the code.

**How the test knows the qpdf version.** The L38 variable is the existing signal: `checks.yml:138` sets
`DOCLING_PDF_TEST_SYSTEM_QPDF: "11"` on the step that runs `tests/test_unit_*.py` as well as both regressions
(`checks.yml:140-143`); no build sets it otherwise. No new API (L38 rejected exposing a qpdf version).

**Minimal fix.**

```diff
+import os
 ...
-            if "unable to find trailer dictionary" in str(error):
+            if (
+                os.getenv("DOCLING_PDF_TEST_SYSTEM_QPDF") == "11"  # set by the CentOS job (L38)
+                and "unable to find trailer dictionary" in str(error)
+            ):
```

Consequence: a local qpdf 11 run without the variable fails these 12 cases, as intended; the container recipe of
§13.5 must set it (the 2e.1 replay already did, `ci-job.sh:36`).

**Not adopted: limiting the exception to the truncated fixtures.** With the gate, the residual risk is an intact
fixture failing with this exact recovery message, only on the qpdf 11 job. An intact file has its trailer, so qpdf
never enters that recovery path, and the same intact cases still run ungated on every bundled build. A per-call
flag in `_threaded_results` (9 callers) buys nothing measurable.

## Reviewer's notes: checked, agree

- **Switches, floors, zlib**: consistent with the 2e.1 report §1; zlib on Windows comes from the downloaded
  zlib-ng static archive (`wheels.yml:252-294`), not a bundled build; not a finding.
- **Outline call sites**: `git grep make_outline_helper` gives exactly the 8 sites; no other
  `QPDFOutlineDocumentHelper` is constructed in `src/`; in qpdf 11.8 only `QPDFJob.cc` constructs one internally,
  which docling-pdf does not use.
- **L38**: unchanged by this validation; the exception stays two basenames, one URI each.
- **delvewheel** (`wheels.yml:303-306`): `CIBW_BEFORE_BUILD_WINDOWS: "pip install delvewheel==1.13.3"` plus
  `CIBW_REPAIR_WHEEL_COMMAND_WINDOWS` is cibuildwheel's documented pattern; the repair runs in the build
  environment. `BEFORE_ALL` would be wrong. The VM-only `--add-path` is not in CI.
- **SDDL** (`docling_pdf/_pdf_output.py:113-118` (SDDL at 115-116)): `D:P(A;;FA;;;<user SID>)` is a protected DACL with one
  allow-all ACE for the current user, the same as the removed `ACL()` + `SE_DACL_PROTECTED` code; owner left
  default as before. No broadening.
- **CentOS job memory**: the threaded regression (~14.5 GB) already runs on the same `ubuntu-24.04` runner class in
  `regression.yml:77` (two files in parallel), so the CentOS job (one file per process) is no worse. Build type: the
  workflow-level `CMAKE_BUILD_TYPE: Debug` does not reach the wheel, because `local_build.py:105` appends
  `-DCMAKE_BUILD_TYPE=Release` after it (pre-existing). Whether the job is green on GitHub stays pending Q16 (L34).
  The job downloads the corpus each run without the HF cache `regression.yml` uses: slower, not wrong.

## Missed by the review (pre-existing, not 2e)

**Quadratic outline width.** Both qpdf versions give every parent a kid object for every item of its child list,
and `checkSeen` only stops re-expansion, not re-listing. P top-level items whose `/First` all point to one shared
chain of M items cost P×M helpers. `dag_wide.pdf` (P = M = 2000, 380 KB) on bundled qpdf 12.4.2: 4,002,000 nodes,
**2.1 GB RSS, 2.5 s** (one run, `/usr/bin/time -l`). Scaling suggests ~19 GB for a ~1 MB file with P = M = 6000.
This predates 2e, affects the default bundled build, and is a qpdf-level behaviour (no cycle involved), so it is
outside 2e's scope. Recommendation: record it in the ledger for **3b** (robustness), where a node budget in
`make_outline_helper` (refuse or truncate outlines above N items before qpdf reads them) and an upstream qpdf issue
can be weighed; not blocking 2e.

## Changes to apply now (one fix-up commit series in 2e)

1. `src/parse/qpdf/outline_helper.h`: walk the depth-51 list without expanding (finding 1), return a prvalue below
   the `#endif` (finding 2), update the comment.
2. `tests/outline_fixtures.py` + `tests/test_unit_pdf_editor_navigation.py`: depth-51 self-loop fixture and one test
   reading the editor outline (finding 1).
3. `tests/test_unit_damaged_pages.py`: gate the trailer skip on `DOCLING_PDF_TEST_SYSTEM_QPDF == "11"` (finding 3).
4. Verify in the arm64 CentOS 10 container with the system build: the new test, `test_unit_damaged_pages.py` and
   `test_unit_pdf_editor_navigation.py` with the variable set (12 skips), the damaged-pages file without it (12
   fail, proving the gate); on macOS the same two files pass. A bite check: the new test aborts on qpdf 11 with the
   old header (shown here at probe level).

## Decisions for the user

None. All three fixes are within L37/L38 scope and need no product choice. The quadratic-outline item is recorded
for 3b as a host action, not a decision.

Not checked: the editor and parser paths end to end on qpdf 11 with the proposed header (probe-level only); MSVC's
elision behaviour (the qpdf < 12 branch is not compiled on Windows).
