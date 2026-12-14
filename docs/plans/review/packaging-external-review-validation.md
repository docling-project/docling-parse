# Validation of the Codex review of the packaging step

Review: `review/packaging-external-review-codex.md` (APPROVE WITH CHANGES, 4 MINOR findings), range
`482b7a1..98b516d`. Each claim was checked against the code at `114533a` (tree of `98b516d` plus docs) and, where
cheap, reproduced in scratch copies (`git archive HEAD`, the `vendor/` archives of W3b, macOS arm64, Release, Python
off, threaded tests), never in the checkout. Scratch folder: `/tmp/packaging/validate/`.

| # | Finding | Class | Introduced | Disposition |
|---|---|---|---|---|
| 1 | pkg-config breaks for a prefix with a space | **WRONG** for pkgconf; **LEGITIMATE-MINOR** for freedesktop pkg-config (second check) | yes, W2 | no template change (quotes would break pkgconf); one doc sentence |
| 2 | `install_consumers` rejects the beside-the-library resource layout | **LEGITIMATE-MINOR** | yes, W2 | fixed now |
| 3 | the PyPI sdist lacks `docs/licenses.md`, so its native install fails | **LEGITIMATE-MINOR** | yes, W2 | fixed now |
| 4 | the missing-resources message names only the beside-the-library folder | **LEGITIMATE-MINOR** | yes, W2 (not pre-existing) | backlog (B153) |

Findings 2 and 3 are fixed in `2062475`.

## 1. pkg-config and a prefix with a space: WRONG for pkgconf, LEGITIMATE-MINOR for freedesktop pkg-config

The shipped file never holds a literal path: `prefix=${pcfiledir}/../..` (`cmake/docling-pdf.pc.in:3`). Codex's
probe replaced `prefix` with a literal `/tmp/a b`, which no generated file contains.

**pkgconf** (Homebrew's `pkg-config`, Ubuntu 24.04, RHEL 10, MSYS2) escapes the spaces in `${pcfiledir}` itself.
Reproduced with pkgconf 3.0.10:
- the real install, `cmake --install` into `/tmp/packaging/validate/inst x`: `pkg-config --cflags --libs` gives
  `-I/…/inst\ x/lib/pkgconfig/../../include -L/…/inst\ x/lib/pkgconfig/../../lib -ldocling_pdf`, one word each;
  `check_install.cmake` against that prefix passes: both consumers build (the C one through `pkg_check_modules`,
  `C_INCLUDES = -isystem "/…/inst x/…/include"`) and print `0.1.0 5`;
- the output pasted into a shell command line, as a Makefile does: `cc <cflags> consumer.c` compiles;
- with Codex's fix (`-I"${includedir}"`, `-L"${libdir}"`) pkgconf escapes twice, `q\\\ b`; the same compile fails
  (`docling_pdf.h` file not found). CMake's `pkg_check_modules` tolerates both forms.

**Freedesktop pkg-config 0.29.2** (read from its source, not run): `parse.c:1114,1126` stores `pcfiledir` as
`g_dirname(path)`, unescaped, and `parse.c:727` splits the expanded `Libs` with `g_shell_parse_argv`, so a space in
the install path splits `-I`/`-L`. Its `--define-prefix` (`parse.c:998-1046`, the default only in Windows builds,
`configure.ac:182-186`) replaces `prefix` with the escaped grandparent of the `.pc` folder, which is right when the
file is in `<prefix>/<libdir>/pkgconfig` with a one-level `<libdir>`. So the template stays (quotes would break
pkgconf); `docs/usage/c.md` says that freedesktop pkg-config 0.29 needs `--define-prefix` for a prefix with a space.

## 2. `install_consumers` and the beside-the-library layout: LEGITIMATE-MINOR, introduced (W2), fixed

`CMakeLists.txt` installs `pdf_resources` beside the library whenever `<libdir>` is not one level below the prefix
next to `<datadir>` (`lib/<triplet>`, another `DATADIR`), and the library finds it there first (`src/resources.h`).
`tests/install/check_install.cmake:14` still required `<datadir>/docling-pdf/pdf_resources/glyphs`.

Reproduced: `-DCMAKE_INSTALL_LIBDIR=lib/aarch64-apple-darwin` gives `install_consumers` failed, `not installed:
…/cli_install/share/docling-pdf/pdf_resources/glyphs`, with `pdf_resources` in `lib/aarch64-apple-darwin/`.
The same with `-DCMAKE_INSTALL_DATADIR=data` (the old script against that prefix: `not installed:
…/data/docling-pdf/pdf_resources/glyphs`). On Debian with prefix `/usr`, GNUInstallDirs picks `lib/<triplet>` by
itself, so a packager's ctest would fail.

Fix: the install destination is kept in `dpdf_resources_destination` and passed to the script as
`-DRESOURCESDIR`; the licence checks stay under `DATADIR`. Checked: `DATADIR=data` (beside `lib/`) and the default
layout (`share/docling-pdf`), ctest `cli_install`, `cli_installed_text`, `cli_installed_override`,
`install_consumers` 4 of 4 each. With `lib/aarch64-apple-darwin` on macOS the resource check now passes, but the
consumer's `find_package` does not search `lib/<triplet>/cmake` there (CMake does so only where
`CMAKE_LIBRARY_ARCHITECTURE` is set, as on Debian); that is CMake's search rule, not a defect of the install.

## 3. `docs/licenses.md` missing from the sdist: LEGITIMATE-MINOR, introduced (W2), fixed

`CMakeLists.txt:385` installs `docs/licenses.md`; `MANIFEST.in` includes only root `*.md`. Reproduced: `uv build
--sdist` of `HEAD` has `LICENSE`, `cmake/docling-pdf.pc.in` and `tests/install/`, but no `docs/licenses.md`. A wheel
build from the sdist is not affected (the install rules are off with Python on); a native configure, build and
install from it fails at `install(FILES)`, and so does its `cli_install` ctest. W2 had proposed this for the backlog
(report §W2); L339 did not record it. One line: `include docs/licenses.md`. Checked: the rebuilt sdist differs from
the old one by exactly `docs/` and `docs/licenses.md`.

## 4. The missing-resources message: LEGITIMATE-MINOR, introduced (W2), backlog

Correct as described, but not pre-existing: W2 added the second default location (`../share/docling-pdf`,
`src/resources.h:105-114`) and kept the message, which names the one path `default_resources_dir()` returns
(`src/capi/docling_pdf.cpp:161`). Diagnostic only: the library fails as it should, with exit 4. L339 already lists it
as proposed backlog. The fix is not one line: `require_assets()` cannot tell an override from the default, so the
resource lookup needs to report both searched folders. Recommended for the backlog (text below), not fixed now.

## Missed by the review

Nothing important found while checking these points.

## Proposed backlog text

- **B153** | Packaging review (`review/packaging-external-review-validation.md` §4) | When no asset folder is found
  and no override is set, the error names only the folder beside the library (`<prefix>/lib/pdf_resources`), not
  `<prefix>/share/docling-pdf/pdf_resources`, which the library also searched (introduced by W2's second lookup,
  `src/resources.h:105-114`; message at `src/capi/docling_pdf.cpp:161`). Name both when neither exists; keep the one
  path when `DOCLING_PDF_RESOURCES` or `dpdf_set_resources_dir` set it. Diagnostic only. |

## Second check

Codex checked `2062475` (`review/packaging-fixup-check-codex.md`, APPROVE WITH CHANGES, 2 MINOR).
- Its finding 1, LEGITIMATE-MINOR (introduced by W2): freedesktop pkg-config does not escape `${pcfiledir}`;
  confirmed from its source and §1 corrected. The template stays; `docs/usage/c.md` names `--define-prefix`.
- Its finding 2, LEGITIMATE-MINOR (introduced by W2's `check_install.cmake`, not by `2062475`): the script put
  `${PREFIX}/` before absolute folders too. Reproduced with `-DCMAKE_INSTALL_DATADIR=/tmp/packaging/validate/absdata`:
  `not installed: …/cli_install//tmp/packaging/validate/absdata/doc/docling-pdf/LICENSE`. Fixed: the script
  prepends the prefix only to a relative `LIBDIR`, `DATADIR` or `RESOURCESDIR`. Checked: ctest `cli_install`,
  `cli_installed_text`, `cli_installed_override`, `install_consumers` 4 of 4 with the absolute data folder and with
  the default layout; with `share/docling-pdf/pdf_resources` moved away (`ctest -FA cli_install`) the check fails
  with `not installed: …/share/docling-pdf/pdf_resources/glyphs`.
