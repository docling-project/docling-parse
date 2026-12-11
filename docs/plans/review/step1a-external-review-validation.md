# Step 1a external review: validation

- Reviews validated: `step1a-external-review-codex.md` (Codex, GPT 6.1 Sol: **APPROVE WITH CHANGES**, 2 minor
  findings) and `step1a-external-review-opencode.md` (opencode, GLM 5.3: **APPROVE**, 3 minor findings plus
  side claims).
- Checked at HEAD `2e18f39` against `git diff bfa9633..b0f2a91`, plan rev 3 §12.1 / §14 "1a", ledger L1–L15,
  the review prompt and the implementation report. Every claim was re-checked in the code. Nothing was built.
- **Verdict: step 1a is correct and complete. Both reviewers' approvals hold.** No blocking or should-fix
  defect. Six small doc/comment fixes for one fix-up commit: two reviewer findings, one opencode finding and the
  three items the host deferred (H1–H3).

## 1. Independent re-checks (basis for the table)

- §14 grep gate at HEAD: no output, exit 1. The `prune_groundtruth|select_regression_pages|recompress_groundtruth|docs/legacy|rhel-build`
  scan outside `docs/plans`, `.plans/completed` and `CHANGELOG.md` finds only `tests/README.md:567` (H1).
  Remaining `legacy` words in `src/`, `scripts/` and `tests/` describe PDF features (legacy `/Dests`, legacy
  symbol fonts) or old benchmark profiles. They are not leftovers.
- `to_shared_ptr`: all 13 baseline sites wrap `getStreamData`/`getRawStreamData` (`git grep -n to_shared_ptr bfa9633`).
  qpdf **v11.8.0** declares both as `std::shared_ptr<Buffer>` (`git show v11.8.0:include/qpdf/QPDFObjectHandle.hh:993,997`,
  in the qpdf checkout under `build/extlib_qpdf-v12.4.2/src/extlib_qpdf`). The shim's qpdf ≥ 11 overload is a
  by-value passthrough (`git show bfa9633:src/parse/qpdf/qpdf_compat.h`). The unwrap therefore has the same
  semantics on RHEL 10's qpdf 11.8. `cmake/extlib_qpdf_v12.cmake:6-8` has an unpinned `pkg_check_modules`
  system branch.
- cxxopts include loss (D1): `externals/include/cxxopts.hpp:30-48` pulls in `<unordered_set>`,
  `<unordered_map>`, `<sstream>`, `<locale>`, `<algorithm>`, `<limits>` and others. `src/parse.h:5-30` now
  includes `<unordered_set>` itself, and the others still arrive through nlohmann and loguru (opencode's chain
  analysis). Only Linux, Windows or CI can confirm this, which is a known caveat.

## 2. Findings

Classes: LEGIT = LEGITIMATE, MINOR = LEGITIMATE-MINOR, OVER = OVERENGINEERED/OVER-CAUTIOUS.

| ID | Source | Claim | Class | Evidence | Now / later | Fix |
|----|--------|-------|-------|----------|-------------|-----|
| C1 | Codex #1 | Report D2 is wrong: `add_dependencies` on an INTERFACE library is supported since CMake **3.3**, not 3.19. It is within the declared 3.12 minimum. | MINOR | `.venv/lib/python3.15/site-packages/cmake/data/share/cmake-4.4/Help/command/add_dependencies.rst:20-21` ("versionadded:: 3.3 Allow adding dependencies to interface libraries"); `Help/release/3.3.rst:34`. The CMake code (`CMakeLists.txt:195-201`) is fine. Only the report sentence is wrong. **opencode contradicts** this: its §3 calls the "≥ 3.19 concern moot" and so accepts the false premise (row O5). | Now (doc only). The CMake floor gets re-derived from RHEL 10 in 2e, and a wrong "needs 3.19" note would mislead that work. | `docs/plans/review/step1a-implementation-report.md:78`: replace "`add_dependencies` on an INTERFACE library needs CMake ≥ 3.19, while `cmake_minimum_required` says 3.12. The build dependency in `pyproject.toml` is `cmake>=3.27`, so this has no practical effect." with "`add_dependencies` on an INTERFACE library is supported since CMake 3.3, so it is within the declared `cmake_minimum_required(VERSION 3.12)`." |
| C2 | Codex #2 | `cmap.h:75-79` still has a commented declaration of the obsolete 5/6-argument `populate_range_mapping`. | MINOR | `src/parse/pdf_resources/page_font/cmap.h:75-79` (commented `static void populate_range_mapping(begin, end, tgts, csr_range, map, cache)`). The only overload left is the 3-argument one (`:80-81`, defined at `:391`). The comment predates 1a (identical at `bfa9633`). Same class as H2. | Now (with H2, same file) | Delete `cmap.h:75-79`. Keep `:72-74`, which documents the live 3-argument declaration. |
| O1 | opencode #1 | `.gitignore:18` `*.dclx` is dead, because its only producer `scripts/export_dclx.py` was deleted. | MINOR | `git grep -n dclx` finds no live hits except `.gitignore:18` (the rest are in `docs/plans`). `export_dclx.py` was removed in `8e9fb3d`. The gate cannot see it. | Now (one line, a direct leftover of a §12.1 deletion, zero risk) | Delete `.gitignore:18` (`*.dclx`). |
| O2 | opencode #2 | `tests/README.md:541` (`groundtruth-legacy/`) is "still accurate, the directory ships in the pinned HF dataset". Maybe add a note. | NOISE (premise WRONG) | The local snapshot is at the pinned revision (`tests/data/.hf_revision` = `7f1cfbf…` = `tests/constants.py:4`, a full `snapshot_download`, `tests/data_utils.py:43-48`). It has **no** `groundtruth-legacy/` (and no `synthetic/`; `forms/` and `tools/` are unlisted). So the Data Layout block was already out of date before 1a, and 1a did not touch it. opencode itself asks for no action. | No action in 1a. Optional when the groundtruth format is reworked (5a). | — |
| O3 | opencode #3 | `ci.yml` ends with a whitespace-only line and no trailing newline, "residue of the removed `rhel-build:` job". | WRONG (attribution) | `git show bfa9633:.github/workflows/ci.yml \| tail -c 20 \| xxd`: the baseline already ends `…rhel.yml\n  ` (two spaces, no newline). The 1a diff shows the `  ` line as unchanged context. It is pre-existing, harmless YAML, and not legacy. | No action | — |
| O4 | opencode §4 | If `rhel-build`/`rhel.yml` is a required status check in GitHub branch protection, PRs would stall. | OVER | Out-of-repo speculation. Nothing is pushed (U7, serial `main`), and the fork's CI wiring is reworked in 2a (CI guards in `ci.yml:25-37`, exit "CI green"). A stale required check would show up there. | Later: 2a (CI green exit) | None now. Optionally the user glances at the fork's branch-protection settings before the first push. |
| O5 | opencode §3 (D2 judged "sound") | The `add_dependencies`-on-INTERFACE "CMake ≥ 3.19 concern is moot under `cmake>=3.27`". | WRONG | See C1. The concern does not exist (3.3), so it is not "moot". This contradicts Codex, and Codex is right. | Covered by C1 | — |
| O6 | opencode §3 (`to_shared_ptr`) | On RHEL 10's qpdf 11.8 the stream APIs return `PointerHolder<Buffer>` derived from `std::shared_ptr`. | WRONG (detail only) | qpdf v11.8.0 returns `std::shared_ptr<Buffer>` directly (§1). Codex states this correctly. Both conclude that the unwrap is safe, and that conclusion holds. | No action | — |
| H1 | host-deferred | `tests/README.md:567` still names the deleted `prune_groundtruth.py`. | MINOR (confirmed) | `tests/README.md:565-568`: "…are never gzipped. `prune_groundtruth.py` matches on the `<pdf-name>.page_no_<n>` prefix, so it handles either encoding without special-casing." The tool was deleted in `38bf252`, and no other `prune_groundtruth` hit is left in live files. | Now | Delete from "`prune_groundtruth.py` matches" to "special-casing." (end of `:567` and all of `:568`), so that the paragraph ends "…and the parser textline exports are never gzipped." |
| H2 | host-deferred | `cmap.h:778-779` is a commented call to the deleted 5-argument overload. | MINOR (confirmed) | `src/parse/pdf_resources/page_font/cmap.h:777-779`: a blank line, `// Legacy implementations:` and `//populate_range_mapping(begin, end, tgts, csr_range, _map);`. No such overload exists (only `:391`). | Now | Delete `cmap.h:777-779`, so that the function ends right after `populate_range_mapping(begin, end, tgts);` (`:776`). |
| H3 | host-deferred | `tests/README.md:126` describes a seeded generator that no longer exists. | MINOR (confirmed, **wider than reported**) | The whole paragraph `tests/README.md:126-131` is stale. Besides "drawn from a generator seeded with the document name", it names `PINNED_PAGES` and `ALWAYS_KEEP_PAGES`. Those constants lived only in the deleted `tests/tools/select_regression_pages.py` (`git show 38bf252^:tests/tools/select_regression_pages.py:45,60`). `git grep` finds them nowhere else. `tests/regression_page_selection.py` is now edited by hand (`38bf252` added one entry by hand). | Now | Replace `:126-131` with: "Each document keeps at most five pages, plus pages it is in the corpus for and pages that once exposed a parser defect, so a document may have more than five. The generator that drew the original sample was removed in `38bf252`; when adding a document to `tests/data/regression`, add its entry to `tests/regression_page_selection.py` by hand." |

Agreement and contradiction:
- Both approve. Neither found a code defect. Both independently confirm completeness, the keep list, the
  INTERFACE conversion, the 13 unwraps, the three binding removals, the empty gate and the absent deleted paths.
  I re-checked all of these.
- The reviewers contradict each other on the CMake version (C1 vs O5). **Codex is right.**
- They differ on the qpdf 11.8 return type (O6). **Codex is right**, and the conclusion is the same.
- They found disjoint leftovers (Codex: `cmap.h:75-79`; opencode: `.gitignore:18`). Both are real.

## 3. Consolidated fix-up list (step 1a, one commit)

1. `tests/README.md:126-131`: replace the generator / `PINNED_PAGES` / `ALWAYS_KEEP_PAGES` paragraph with the
   hand-maintenance text in H3.
2. `tests/README.md:567-568`: drop the `prune_groundtruth.py` sentence (H1).
3. `src/parse/pdf_resources/page_font/cmap.h:75-79`: delete the commented obsolete declaration (C2).
4. `src/parse/pdf_resources/page_font/cmap.h:777-779`: delete the blank line and the two "Legacy implementations"
   comment lines (H2). Apply 4 before 3, or delete by content, so the line numbers stay valid.
5. `.gitignore:18`: delete `*.dclx` (O1).
6. `docs/plans/review/step1a-implementation-report.md:78`: correct the CMake 3.19 sentence (C1).

Verification is proportional, because every edit is comment, doc or config only: the §14 gate still prints
nothing, `git diff --check` is clean, and `git diff` shows only removed `//` comment lines in `cmap.h`. An
incremental `local_build.py` is optional but cheap, and confirms that no code line was touched. No test rerun
is needed. Commit with `git commit -s --trailer "Co-Authored-By: …"` (L15). Then update the ledger's 1a row.

Rejected: O2 (wrong premise, pre-existing doc drift), O3 (pre-existing whitespace), O4 (moves to 2a).

## 4. User decisions

None blocking. Two optional points:
- **Page-selection tool.** E A12 asked whether to restore `tests/tools/` or delete the references, and noted
  that the workflow was "worth confirming with the user". Rev 3 §12.1 (approved, L13) chose delete. The
  deletion came from upstream `38bf252`, a colour-operator fix commit, so it may have been incidental upstream.
  Recommendation: keep the deletion and document hand maintenance (fix 1). Restoring 197 LOC of tooling is
  outside 1a's scope.
- **Re-review of the fix-up commit (U7).** Recommendation: the host checks the six-line-class diff itself, with
  no third external round. It has no code semantics. A strict reading of U7 would need a short external
  confirmation. That is the user's call.
