# Step 4f.3 implementation report: writing to a path natively in C and C++ (L112), and L114 in `append`'s outline import

Inputs: `LEDGER.md` L112 (native `write_to_path`, one Windows VM session), L116 (the 4f split; 4f.3), L118 (1) (first
checkpoint), L114, L62 (3) (amended by L112), L26, L40, L42, L60, L70; `review/step4f-scoping.md` §3.4, §5;
`review/step4f2-implementation-report.md`; `review/step2e2-implementation-report.md` (the VM);
`docling_pdf/_pdf_output.py` and `tests/test_unit_pdf_output.py` (the behaviour ported).
Base: `a0cb175` (branch `main`). Commits: `642dc91`, `e6f8b81`, `eccbd01`, `11b77c8` and the commit of this
file. Range `a0cb175..HEAD`.

**Verdict.** 4f.3 is in, in C and C++, as three checkpoint commits plus one fix verified in the Windows VM. Each
builds and passes its own tests.

- (0) `append`'s outline import reads a bare integer destination page as a 0-based index into the source's pages
  (L118 (1)), instead of dropping the bookmark;
- (a) `dpdf_editor_write_to_path` / `PdfEditor::write_to_path`, implemented once in `src/capi/write_path.h`, a port
  of `_pdf_output.py`'s `write_path`, with POSIX, macOS, Linux and Windows halves;
- (b) a native test (`ctest write_path`) of every behaviour `test_unit_pdf_output.py` pins for path writes, including
  its fault-injection cases, through a test-only hook that the library is not built with;
- (c) one Windows VM session (MSVC, **ARM64** native: the VM is Windows 11 on ARM64): the library and its tests build (but one
  pre-existing test file, W3);
  `write_path` passes (DACL and owner kept, replace, a read-only target refused, every failure path); the 8
  `write_path` rows and (0)'s 7 rows pass in the C runner. The session ran through `utmctl` (as `SYSTEM`), because
  SSH from the Mac was refused (§8). It also found three pre-existing Windows problems (§6: W1 a crash in refused
  editor reads, W2 14 digest rows, W3 a test that does not compile).

Counts:

- `DPDF_API` functions: 196 → 197 (`dpdf_editor_write_to_path`).
- `editor4f.tsv` rows: 253 → 268 (+7 (0), +8 `write_path`). `editor.tsv` 342 (two expectations changed by (0)).
  Both runners: C 1018 rows, C++ 1018 rows + closed, up from 1003.
- New ctest `write_path` (one executable, 8 test groups). ctest 14/14 (native) and 22/22 (Python build) on macOS.
- Every bite failed the tests written for it (§5).

One user action and one host decision are asked for (§8): the SSH route to the VM is blocked on the Mac side, and W1
is a pre-existing crash on Windows. One library bug introduced by 4f.3 was found and fixed before the VM verified
it (I2, Windows-only code); findings in §6.

---

## 1. Commits and files

| Commit | What |
|---|---|
| `642dc91` (0) | `src/edit/outline_ops.h` `copied_page` (an integer is an index into the source's pages, then looked up in the copied-page map); `src/edit/object_json.h` `destination_page` loses its `integer_index` switch (its only `false` callers were the two import calls); 7 `editor4f.tsv` rows; `editor.tsv`'s two `docinfo.pdf` append counts (5 → 6, 6 → 7) with a comment; spec §11 `append` |
| `e6f8b81` (a) | `src/capi/write_path.h` (new); `dpdf_editor_write_to_path` (`docling_pdf.h`, `docling_pdf.cpp`); C++ `PdfEditor::write_to_path`; the `write_path` verb in both runners; 8 `editor4f.tsv` rows; spec §10 (verb), §11 (*Writing to a path*, the editor table row), §12 |
| `eccbd01` (b) | `tests/cpp/test_write_path.cpp` (new), its CMake target and ctest |
| `11b77c8` (c) | `write_path.h`: the Windows temporary file's destructor closes its handle directly (I2) |
| (last) | this report |

Files: `include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/docling_pdf.cpp`, `src/capi/write_path.h` (new),
`src/edit/object_json.h`, `src/edit/outline_ops.h`, `CMakeLists.txt`, `docs/api/spec.md`, `tests/c/c_consumer.c`,
`tests/cpp/test_sdk_conformance.cpp`, `tests/cpp/test_write_path.cpp` (new), `tests/conformance/editor4f.tsv`,
`tests/conformance/editor.tsv`. 13 files, +1104/−13 before `11b77c8` (+1/−1) and this report.

Not touched: `release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe`, the renderer, the
parser/renderer split, the Python editor modules and compat, `_pdf_output.py` (stays until 4f.6), `pyproject.toml`'s
pywin32 dependency. Deleted: only the `integer_index` parameter of `destination_page`, which (0) replaces (its two
`false` callers now go through `copied_page`; L60).

## 2. What was built

### (0) L114 in `append`'s outline import (L118 (1))

The import kept only bookmarks whose destination page is a copied page object, so a bare integer was dropped.
`copied_page` now takes an integer as a 0-based index into the source's page list (`resolver.getQPDF().getAllPages()`),
then finds where that page was copied; a negative index, one past the end, or a page not copied is no page, as
before. Everything else goes through `destination_page` as before. The legacy Python editor shares the engine, so its
`append` imports these bookmarks too (L114 tolerates the change).

Rows (`destinations.pdf` as the appended source, its outline Index `[1 …]`, Action GoTo `[2 …]`, Negative `[-1 …]`):
all pages → 2 bookmarks, pages 2 and 3; only page 3 → 1 bookmark, page 1; pages 3, 1, 2 appended after `slice.pdf`
→ Index on page 5, Action on page 3. `editor.tsv`: `docinfo.pdf` has an integer "Index" bookmark, now imported, so
its two append counts grow by one.

### (a) `write_to_path` (L112)

`dpdf_editor_write_to_path(const dpdf_editor_t*, const char* utf8_path, dpdf_error_t**)` and C++
`void PdfEditor::write_to_path(const std::string&) const`. The bytes are `to_bytes`'s (`write_source()`, so the output
encryption of 4f.1 applies; a row writes an AES-256 document and reads it back with and without the password). The
file is written outside the editor's lock. `src/capi/write_path.h` is self-contained (the standard library and the
platform headers), so the test compiles it directly. Steps, as `_pdf_output.py`:

| Step | POSIX (macOS, Linux) | Windows |
|---|---|---|
| path | bytes as given | UTF-8 → wide (`std::filesystem::path` from `u8string`); not UTF-8: `INVALID_ARGUMENT` |
| real path | the last component's links followed (40 at most), dangling ones too; the folder `realpath(3)` | `weakly_canonical` (see §7, D4) |
| target check | `lstat`: absent, or a regular file with `st_nlink == 1`; the two messages verbatim | `CreateFileW(FILE_FLAG_OPEN_REPARSE_POINT)`, `GetFileInformationByHandle(Ex)`: a directory or a name-surrogate reparse point (a link) is not regular; `nNumberOfLinks == 1` |
| temporary | `mkstemp(parent/.docling-XXXXXX)` (0600) | `CreateFileW(CREATE_NEW, GENERIC_ALL, no sharing)` with SDDL `D:P(A;;FA;;;<user SID>)`, `.docling-` + 24 hex digits, 10 tries |
| ACL of a new file | macOS: an empty extended ACL; Linux: `fremovexattr(system.posix_acl_access)` | (the protected DACL above) |
| write | `write` loop (EINTR retried) | `WriteFile` loop |
| owner, mode | `fchown` where uid/gid differ, `fchmod(st_mode & 07777)` | not copied (§7, D3) |
| ACL of the target | macOS: `acl_get_link_np(target, ACL_TYPE_EXTENDED)` → `acl_set_fd_np` (`ENOENT`/`ENODATA`: an empty ACL; unsupported: skipped); Linux: `lgetxattr` → `fsetxattr`, else `fremovexattr` | `GetNamedSecurityInfoW(DACL, OWNER, GROUP)` of the target, `GetSecurityInfo(OWNER, GROUP)` of the temporary file, `SetSecurityInfo` with the DACL, `PROTECTED_`/`UNPROTECTED_DACL_SECURITY_INFORMATION` from the target's control bits, and the owner and group only where they differ (`EqualSid`) |
| flush, close | `fsync`, `close` (both checked) | `FlushFileBuffers`, `CloseHandle` |
| change detection | absent ↔ present, or another `st_dev`/`st_ino`: "PDF output target changed during the write" | the same with volume serial and file index |
| replace | `rename` | `MoveFileExW(MOVEFILE_REPLACE_EXISTING \| MOVEFILE_WRITE_THROUGH)` |
| folder flush | `open(O_DIRECTORY)`, `fsync` (`ENOTSUP`/`EOPNOTSUPP`/`EINVAL` ignored) | none (no call for it, as Python) |
| cleanup | the temporary file is unlinked on every failure before the rename (RAII) | `DeleteFileW`, likewise |

Errors: every OS failure is `DPDF_ERR_WRITE` ("<step> failed: <OS message>: <path>", or one of Python's three own
messages); NULL, an empty path, and (C++) a NUL byte are `DPDF_ERR_INVALID_ARGUMENT`. C++ maps them to `WriteError`
and `InvalidArgumentError`.

**The test-only hook.** With `DPDF_WRITE_PATH_FAULTS` defined, the header has `dpdf_write_path::fault`, a function
pointer called before the steps "write", "acl", "fsync" and "replace"; nonzero fails that step as the OS would. Only
`tests/cpp/test_write_path.cpp` defines the macro; the library is compiled without it (the call is `false` there),
so nothing is added to the ABI or the binary. The hook also lets a test act at a step (the change detection test
replaces the target at "fsync").

### (b) The native test (`tests/cpp/test_write_path.cpp`, ctest `write_path`)

| Group | Pins (Python test) |
|---|---|
| permissions (POSIX) | a new file is 0600; replace keeps uid/gid and 0640 (`test_new_and_replaced_outputs_have_expected_permissions`) |
| links (POSIX) | a dangling link, then a live one, are followed; the link stays a link; no temporary file (`test_path_write_follows_symlinks_including_dangling_links`) |
| hard links | a two-link target is refused, both names unchanged, nothing else in the folder (`test_path_write_rejects_a_multiply_linked_file`) |
| folder | a folder target is "not a regular file"; a missing folder fails; nothing written |
| failures | the hook fails write, acl, fsync, replace (fsync and replace: `test_failed_path_write_preserves_existing_file_and_cleans_up`), over an existing file and to a new one: the error names the step, the target is unchanged (or absent), the folder holds nothing else |
| change | the target is replaced, or created, at "fsync" by another writer: "changed during the write", the other file stays, no temporary file |
| acl (macOS) | `chmod +a 'everyone deny execute'` kept byte for byte (`acl_to_text`) (`test_path_write_preserves_extended_acl`); a new file in a folder with an inherited ACE has none |
| acl (Linux) | `setfacl -m u:65534:r` kept byte for byte (the xattr) (`test_path_write_preserves_posix_acl`); a new file in a folder with a default ACL has none |
| acl (Windows) | a protected DACL with an extra LocalSystem read ACE, SDDL of DACL, owner and group equal after a replace (`test_windows_path_write_preserves_security_descriptor`); a read-only target is refused and unchanged |
| editor | `PdfEditor::write_to_path` to a UTF-8 name (`café-東京.pdf`), opened again (2 pages), replaced, no temporary file; `WriteError` for a two-link target; `InvalidArgumentError` for an empty path and a NUL byte |

Rows (`editor4f.tsv`, both runners; the `write_path` verb, spec §10): a new file, a replace, an empty document, an
encrypted output read with and without the password, the working folder (`write`), a missing folder (`write`), an
empty path (`invalid_argument`). They give 4f.4 and 4f.5 the same checks in Python and Rust.

## 3. Commands and results

### macOS (arm64, Apple clang)

| Command | Result |
|---|---|
| per checkpoint: `cmake --build /tmp/step3b1/build-native --target docling_pdf c_consumer sdk_conformance` (+ `write_path`), both runners, `ctest` | (0) 1010 rows, 0 failures, ctest 13/13; (a) 1018 rows; (b) ctest 14/14 |
| per commit: `uv run pre-commit run` (staged) | passed |
| final: `ctest` in `/tmp/step3b1/build-native` | **14/14** |
| final: `cmake --build /tmp/step3b1/build-py && ctest` | **22/22** |
| final: `c_consumer tests/conformance docling_pdf/pdf_resources` | **1018 rows, 0 failures** |
| final: `LC_ALL=de_DE.UTF-8 c_consumer … locale` | **1018 rows, 0 failures (comma-decimal locale)** |
| final: `sdk_conformance tests/conformance docling_pdf/pdf_resources` | **1018 rows + closed, 0 failures** |
| final: `write_path tests/conformance` (`DOCLING_PDF_RESOURCES` set) | **0 failures** |
| final, once: memory checks. `/tmp/step4f3/san/build.sh` (4f.2's script with `test_write_path.cpp` built with the hook), `-fsanitize=address,undefined -fno-sanitize-recover=undefined`, `ASAN_OPTIONS=detect_container_overflow=0:halt_on_error=1` (4a.2 D10); then `write_path`, the C runner and the C++ runner | write_path 0 failures; C 1018/1018; C++ 1018/1018 + closed: **no use of freed memory, no undefined behaviour** |
| final: `cargo test` in `rust/` (1.100.1, `DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`, `DOCLING_PDF_RESOURCES`) | all `test result: ok` (0+1+1+6+2+13+0); the Rust conformance reads `editor.tsv` and passes with (0)'s two new counts |
| final: fresh `build-py` modules (`_native`, `pdf_parsers`, `libdocling_pdf.dylib`) copied into `docling_pdf/` (old ones in `/tmp/step4f3/intree-backup/`), `DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest -n 8` | `tests/test_unit_native_*.py` **786 passed**; `tests/test_unit_pdf_output.py` **51 passed, 2 skipped** (the Linux and Windows ACL cases); `tests/test_unit_pdf_editor*.py` (the engine change of (0) reaches the legacy editor) **150 passed** |
| final: `uv run pre-commit run --all-files` | exit 0 |

The modules' rpath points at `build-py`, so the library looks for its assets beside `build-py`; hence
`DOCLING_PDF_RESOURCES` for pytest (without it, every native test fails with "asset folder not found").

### Linux (Ubuntu noble arm64 container, Rancher Desktop)

`git archive eccbd01` into the container (`docker run --platform linux/arm64 --memory 12g`, `/tmp/step4f3/linux/linux.sh`,
then `linux2.sh` on a committed image of it); apt: cmake g++ make git pkg-config zlib1g-dev acl; bundled libraries;
the no-Python configure of `checks.yml`; targets `docling_pdf c_consumer sdk_conformance write_path`. The container
and its image were removed afterwards.

| Check | Result |
|---|---|
| build | exit 0 |
| `ctest -R '^(write_path\|c_consumer\|sdk_conformance\|check_exports)$'` | `write_path` and `check_exports` passed; `c_consumer` and `sdk_conformance` 12 failures each, all `pixel` rows of `slice.tsv` (text renders; the image has no fonts). None in the editor rows |
| `write_path` as root | **0 failures**, the ACL group ran (no "skipped"): `setfacl` works on the container's file system (`getfacl` shows `user:nobody:r--`) |
| `write_path` as an unprivileged user (`useradd tester`, `su tester`) | **0 failures** |
| runners again after `apt-get install fonts-dejavu-core fonts-liberation fonts-urw-base35` | **1018 rows, 3 failures** each, all `slice.tsv:294` (a crop render pixel: 0, expected 14 ± 2): font-dependent anti-aliasing, pre-existing (§6, B51) |

### Windows (the UTM VM)

Route (L26, L112): the user's Windows 11 ARM64 UTM VM. **`ssh windows-vm` failed** from the Mac: `connect …
port 22: No route to host`, also with the sandbox off, although ARP resolves the VM (`<vm-ip>` on `bridge101`),
the VM's sshd listens on `0.0.0.0:22`, its firewall rule admits `<host-ip>` (the Mac), and the OpenSSH log shows
no connection attempt since 2026-11-29. That is the Mac refusing the connection for this app (macOS Local Network
privacy), so the session used the documented fallback of `local-build-infra`: `utmctl file push` (sources and
scripts), `utmctl exec … powershell.exe -File <script>` (runs as `nt authority\system`), `utmctl file pull` (logs).
No computer use. Sources: `git archive eccbd01` without `tests/data`, `docs` and `rust` (31 MB tar, sha256
`badbff30a5da3ced…`), unpacked with `tar` into `C:\Users\<user>\s4f3`; run 2 added `11b77c8`'s `write_path.h`.

Toolchain: VS 2022 Build Tools, MSVC 19.44.35230 (`Hostarm64/arm64/cl.exe`), generator `Visual Studio 17 2022 -A
ARM64`, CMake from `C:\Program Files\CMake`, zlib-ng 2.3.3 arm64 from 2e.2's `C:\Users\<user>\windows-libs`. The
configure is `checks.yml`'s no-Python one (`DOCLING_PDF_BUILD_PYTHON=OFF`, `…THREADED_TESTS=ON`, `…C_API=ON`, Python
and pybind11 disabled, the zlib arguments and environment of `wheels.yml`). The scripts' PowerShell ran as an x64
process (`PROCESSOR_ARCHITECTURE=AMD64`, the guest agent); the compiler is the ARM64 one and `dumpbin /headers`
shows `AA64 machine (ARM64)` for `docling_pdf.dll`, `write_path.exe` and `c_consumer.exe`, so every test ran as
ARM64 code. `write_path.exe` depends on `docling_pdf.dll`, KERNEL32, ADVAPI32, MSVCP140, VCRUNTIME140 and the UCRT.
Disk on C:: 9.48 GB free at the start, 7.92 GB at the lowest, 9.47 GB after the cleanup.

| Run | What | Result |
|---|---|---|
| 1 | configure | exit 0 (0.5 min) |
| 1 | build `docling_pdf write_path` | exit 0 (8.5 min, the bundled libraries included) |
| 1 | build `c_consumer sdk_conformance pdf_syntax` | exit 0 (0.2 min) |
| 1 | build the threaded tests, `run_lifecycle`, `font_init_concurrency` in one call | exit 1: `tests/cpp/test_page_finalization.cpp(310,21): error C2513` (W3); MSBuild then skipped the two SDK tests |
| 1 | `Release\write_path.exe tests\conformance` | **0 failures** |
| 2 | `11b77c8`'s header; each target built on its own: `docling_pdf`, `write_path`, `c_consumer`, `sdk_conformance`, `run_lifecycle`, `font_init_concurrency` | exit 0 each |
| 2 | `ctest -C Release --no-tests=error --output-on-failure -E page_finalization` (no corpus in the VM; W3) | 13 tests: **10 passed** (`threaded_cancellation`, `worker_containment`, `locale_numeric`, `resource_lookup_env`, `resource_lookup_library`, `pdf_syntax`, `check_exports` (the new export included), **`write_path`**, `run_lifecycle`, `font_init_concurrency`); `c_consumer` and `sdk_conformance` **ended with 0xc0000409** (W1); `c_consumer_comma_locale` skipped (exit 77: UCRT's `setlocale(LC_ALL, "")` does not read `LC_ALL`) |
| 2 | `Release\write_path.exe tests\conformance` | **0 failures** |
| 2–3 | the C runner, a VM-only copy that names each row on stderr and skips rows listed in `DPDF_SKIP` (nothing committed; the original rebuilt afterwards), rerun until it ends, each crash adding its row | crashes at `editor.tsv:57`, `:59`, `:60`, `:121` (all `raw`); with those four skipped: **1018 rows, 17 failures**: `slice.tsv:294` (×3, the pixel row of B51, as on Linux) and 14 `editor4f.tsv` `digest` rows (W2). **All 8 `write_path` rows and (0)'s 7 rows passed** |
| 4 | a VM-only probe (`dpdf_editor_get_object` on `slice.pdf`, a vectored exception handler) | object 1: ok; object 9999: three first-chance C++ exceptions (`e06d7363`), then the process ends with 0xc0000409 |
| 5 | a VM-only stand-alone copy of the C layer's error path (engine `guarded` rethrow, `editor_call`'s `fail` in its handler, the C `guarded`, an `extern "C"` entry), without the library | `pattern: 1 20`: the pattern alone works |
| cleanup | `Remove-Item -Recurse C:\Users\<user>\s4f3`, the scripts in `C:\Windows\Temp` | `s4f3 exists: False`; nothing else in the VM was touched |

The `write_path` test ran as `SYSTEM`: the temporary file's DACL granted `SYSTEM`, and the DACL test's extra ACE (for
LocalSystem, as Python's test) and the owner comparison ran in that account. A run as the user `Christoph` (as
Python's test runs) needs SSH back. The C++ runner was not traced (it ends at the same kind of row; the C runner
covers the ABI, the C++ layer only forwards).

## 4. Rows

| Group | Rows | What they check |
|---|---|---|
| (0) | 7 | `destinations.pdf` appended: all pages, one page, pages reordered after another document (counts and pages) |
| (a) | 8 | `write_path`: new, replace, empty document, encrypted (with and without the password), folder, missing folder, empty path |

`editor.tsv`: two expectations changed (§2 (0)).

## 5. Bites

Each bite was one deliberate change to library code, a rebuild and the test it targets; each was restored and
`cmp` against a backup confirmed it.

| Bite | Failed |
|---|---|
| (0) the integer branch of `copied_page` returns no page | 9 rows (the 7 new rows, the two `editor.tsv` counts) |
| (a) change detection off | 2 (`change`: no error, the other file replaced) |
| (a) the temporary file never removed | 9 (every failure case, `change`) |
| (a) the target's ACL not copied | 3 (`acl`: the hook not reached, the ACL lost) |
| (a) no `fchmod` | 1 (mode kept) |
| (a) links not followed | 1 (`links`: the link is refused as not a regular file) |
| (a) the hard-link check off | 3 (hard links, both names, the editor's `WriteError`) |
| (a) the new file's ACL not cleared (macOS) | 1 (`acl`: the inherited "deny delete" stops the rename) |
| (a) `write_to_path` maps OS failures to `IO` instead of `WRITE` | 2 rows (`dir`, `missing`) |

A bite that writes the unedited source instead of `to_bytes`'s bytes failed nothing: the two give the same page count
and, after an edit, the same bytes. It is not a behaviour the API distinguishes (the rows check the output password).

## 6. Findings

Introduced and fixed in-step:

- **I1 (test).** The macOS inherited-ACL case left its folder behind: the inherited "deny delete" ACE stops
  `remove_all`. The test now removes the ACLs (`chmod -R -N`) before the folder goes; the leaked folders were removed.
- **I2 (library, before any commit verified it on Windows).** The Windows temporary file's destructor called
  `close()`, which throws on a `CloseHandle` failure, so a destructor could throw (and terminate). It now calls
  `CloseHandle` directly. Found reading the code before the VM run; the VM's second build has the fix (`write_path` 0 failures).
- **I3 (test).** A test that threw (the links bite) ended the run through `terminate`, skipping the folder cleanup;
  `main` now runs each group under a `try` and counts a throw as a failure.

Pre-existing, not fixed (L42), proposed for the backlog:

- **B51 (proposed).** `slice.tsv`'s text-render `pixel` rows depend on the machine's fonts: in the Ubuntu noble arm64
  container `slice.tsv:269`, `:294`, `content.pdf` `:296`, `:297` fail with no fonts installed, and `:294` (a crop
  render, 0 instead of 14 ± 2) still fails with DejaVu, Liberation and URW base35 installed. The rows were pinned on
  macOS in 4c and had not run on Linux since (4a.4's Linux run predates them). `checks.yml`'s no-Python job on
  `ubuntu-24.04` would show which fonts the runner gives (Q16). Not an editor issue; the rows touch the renderer.
- **W1 (pre-existing since 4e.1, Windows only; possibly critical, for the host).** On MSVC ARM64 a refused editor read
  that the engine refuses ends the process with 0xc0000409 (`__fastfail`, which UCRT's `abort` uses after
  `std::terminate`): `get_object` of an unknown object or with a depth outside 1..32 (`editor.tsv:57`, `:59`, `:60`)
  and after an edit (`:121`), in the C and the C++ runner. Refusals in the C layer (`get_object 0`, `:58`) return their status, and so
  does `set_output_options 1 bogus 0` (`:42`), which takes the same engine `guarded` rethrow and `editor_call` path
  with a `void` result; the reads that crash return a JSON value (`nlohmann::json`) through it. The probe shows three C++ exceptions thrown (the
  engine's `pdf_edit_error`, its rethrow, the C layer's `dpdf_failure`) and then the fail-fast; the same error path
  copied without the library does not crash, so the cause is elsewhere on that path (not found in this session; it
  needs a debugger). 4e.1 code, never run on MSVC (L62 (3): no VM from 4b to 5b). Not fixed here (L42, outside 4f.3);
  if L42 (c) applies (a crash, here on caller input rather than a document), it needs a step with a Windows
  debugger; else **B52 (proposed)**.
- **W2 (pre-existing since 4f.2, MSVC only). B53 (proposed).** 14 of 4f.2's `digest` rows (`editor4f.tsv:286`,
  `:288`, `:289`, `:291`, `:292`, `:295`, `:314`–`:320`, `:322`: contents pages and images) give other hashes on MSVC
  ARM64, with the right page counts: the written bytes differ from macOS'. Cause not looked at (a number format or
  layout difference would show here first; the TOC's float floor division and `std::to_chars` are candidates).
- **W3 (pre-existing test code, MSVC only). B54 (proposed).** `tests/cpp/test_page_finalization.cpp:310` names a
  lambda `near`, a macro in the Windows headers, so the file does not compile with MSVC (C2513). It needs the corpus
  anyway, so 2e.2's Windows ctest did not build it either.

Upstream: none.

## 7. Deviations from `_pdf_output.py`, with reasons

- **D1. Nothing is returned.** Python returns a closed `FileIO` (the compat `write` returns it). L112 keeps that in a
  thin Python wrapper; the C and C++ calls return a status.
- **D2. An empty path is `INVALID_ARGUMENT`.** Python resolves `""` to the working folder and fails with
  `PdfWriteError` ("not a regular file"); a NUL byte raises Python's `ValueError`. Native: both are argument errors,
  before any write. 4f.6 decides whether Python maps them back (§9).
- **D3. Windows: no mode copy.** On Windows the mode is only the read-only attribute. Python copies it with `chmod`
  and then `os.replace` (`MoveFileExW`) refuses a read-only destination, so a read-only target always fails; native
  copies nothing and `MoveFileExW` refuses the same target, so the result is the same (`WRITE`, target unchanged, no
  temporary file; pinned in the test). Python's read-only-temporary cleanup branch has no native counterpart, as the
  temporary file is never read-only.
- **D4. Windows: a dangling link is not followed** (`weakly_canonical`), so it is refused as not a regular file instead
  of creating its target (`shortcut:` comment in the code). Python's test skips links on Windows (creating one needs a
  privilege). A live link is followed (`weakly_canonical` resolves it).
- **D5. `MOVEFILE_WRITE_THROUGH`** is added to Python's `MoveFileExW(MOVEFILE_REPLACE_EXISTING)`: the rename is on disk
  when the call returns (Windows has no folder flush). `ReplaceFileW` was not used: it merges the replaced file's
  attributes and security into the new file, which Python does not do.
- **D6. A failed cleanup is ignored.** Python's `finally` unlink can raise and hide the first error; native keeps the
  first error.
- **D7. macOS reads the target's ACL by path** (`acl_get_link_np`), as Python, not by descriptor (`acl_get_fd_np`, the
  brief's wording): the target is not opened.
- **D8. Messages.** "<step> failed: <OS message>: <path>" instead of Python's `str(OSError)`; Python's three own
  messages ("not a regular file", "multiple hard links", "changed during the write") are kept verbatim.
- **D9. Cosmetic:** `mkstemp`'s six random characters instead of `tempfile`'s eight; `fsync` is plain `fsync` on
  macOS, as Python's `os.fsync` (not `F_FULLFSYNC`).
- **Not ported:** `write_all` for a caller's stream (Python's `write(target=stream)`) stays in Python.

## 8. Decisions for the user

- **SSH to the VM is blocked on the Mac side (user action).** `ssh windows-vm` gets "No route to host" from the
  Mac although the VM answers ARP, listens on port 22 and admits the Mac; this is macOS refusing this app's
  connections into the local network. The user can allow it again under System Settings › Privacy & Security ›
  Local Network (for the app running Claude). Until then VM work goes through `utmctl` as `SYSTEM`, which is enough
  to build and test but not to test as the user's own account.
- **W1 (host decision):** a step with a Windows debugger for the crash in refused editor reads, or backlog B52.
- Backlog **B51**, **B53**, **B54** proposed (§6).

## 9. Notes for later sub-steps (checked against L116–L118)

- **4f.4** (Python `_native`, L116 (1)): bind `write_to_path` (a `str`/`os.PathLike` path, encoded UTF-8; `WRITE` →
  `PdfWriteError` category `write`); the Python runner reads `editor4f.tsv`, so it needs the `write_path` verb (and
  4f.2's JSON tokens, `annotate`, `digest`). D2 for Python: today an empty path is `PdfWriteError`; the binding either
  keeps that (map `INVALID_ARGUMENT` for an empty path) or accepts the change; the host or the user decides at 4f.4/4f.6.
- **4f.5** (Rust): `PdfEditor::write_to_path(&self, path: &Path)`; regenerate the committed bindgen output (+1
  function); the `write_path` verb.
- **4f.6** (Python rebase): `PdfEditor.write(target=path)` calls the native write; `_pdf_output.write_path` and its
  Windows half go, and the pywin32 runtime dependency can go with them (an L60 deletion, asked then; L116 (1)).
  `write_all` stays for streams. The compat `write()` keeps returning a closed file object through a thin wrapper
  (L112). Today's fault-injection test (`test_failed_path_write_preserves_existing_file_and_cleans_up`) monkeypatches
  `_pdf_output.os` and cannot reach native code: L112 replaces it by the native `ctest write_path`; 4f.6 rewrites or
  retires it (b18-style, naming the native test), and `test_windows_path_write_preserves_security_descriptor` needs
  pywin32 only as a test reader (or `ctypes`) once the runtime dependency goes.
- **4f.7**: nothing from 4f.3.
- B42 can be closed for the import too: with (0) no reading of the editor engine drops an integer destination.

## 10. Windows fix-up (L120)

After L119/L120 (the user: fix W1 now), three more commits on `main`: `de241c4` (W1), `73ea2cf` (W2), `944ba62` (W3).

### Root causes and fixes

- **W1, the crash (library).** Three anonymous namespaces of helpers in `src/capi/docling_pdf.cpp` sat inside
  `extern "C" { … }` blocks (`optional_text`; `json_text`, `object_text`, `source_of`; the insert-page helper). Their
  functions therefore had C language linkage, and MSVC's `/EHsc` assumes a function with C linkage never throws. So
  the compiler dropped the `try` of the C layer's `guarded()` around the call to `object_text`. The `dpdf_failure`
  thrown by `editor_call` for a refused read then reached the `extern "C"` entry point, and `std::terminate` ended
  the process with 0xc0000409. That is why only `get_object` / `trailer` / `root_object` crashed. `set_output_options`
  (`:42`) calls `editor_call` inline in its lambda, and the standalone copy of session 5 had no such helper. The
  project's CMake does not set `/EH` itself (MSVC's default `/EHsc`; qpdf's `/EHsc` in `extlib_qpdf_v12.cmake`),
  and nothing on the path is `noexcept`. **Fix:** the `extern "C"` blocks now close before those three namespaces and
  reopen after them, so every helper has C++ linkage. The file's head comment says why. No ABI change: only the API
  functions are exported, and they are unchanged. No bite: clang on the Mac does not make this optimisation, so only
  the Windows run can show it (`editor.tsv:57`, `:59`, `:60`, `:121` pass there now).
- **W2, the digest rows: encoding only, not content.** The Mac's library links the system zlib (`/usr/lib/libz.1.dylib`,
  Apple's 1.2.12); the Windows build links zlib-ng 2.3.3 (as `wheels.yml`). The written PDFs deflate new streams
  (and, by default, any stream left uncompressed) with whichever zlib is linked. The two libraries' deflate output
  differs, and so the hashes differ. Evidence:
  - The 14 rows had the right page counts on Windows; 3 of the 17 digest rows (`:285`, `:290`, `:293`) already matched.
  - The conformance sources hold no `/FlateDecode` and no object streams. With the default output options, `to_bytes`
    holds 32 (docinfo.pdf + contents page), 2 (slice.pdf) and 18 (destinations.pdf + contents pages) `/FlateDecode`
    streams. With `set_output_options(compress_streams=False, object_streams="disable")` it holds none, so that
    output never passes through zlib.
  - Written that way, all 17 digests are the same on macOS and on Windows ARM64 (the VM run below: no digest
    failures).

  **Fix:** the `digest` verb of both runners calls `set_output_options(false, "disable", false)` before `to_bytes`.
  The 17 expected digests were recomputed. Each equals today's Python `PdfEditor` with the same edits and the same
  output options (4f.2's two probes in `/tmp/step4f3/w2/`, with that one call added): default `406439b6…`, options
  `f961b517…`, …, jpeg `c63a5ec1…`, 17 of 17 equal. So the rows still pin every byte of every new page, its content
  stream, image and link against Python, just uncompressed. The default-option path through `to_bytes` stays pinned
  by the `output` rows. TSV comment and spec §11 updated.
- **W3 (test).** `near` is a macro in the Windows headers. The lambda in `test_page_finalization.cpp:310` is now
  `close_to`.

### Commands and results

| Where | What | Result |
|---|---|---|
| Mac | `cmake --build /tmp/step3b1/build-native` (library, both runners, `page_finalization`), `ctest` | **14/14** |
| Mac | `cmake --build /tmp/step3b1/build-py`, `ctest` | **22/22** |
| Mac | `c_consumer tests/conformance docling_pdf/pdf_resources` | **1018 rows, 0 failures** |
| Mac | `LC_ALL=de_DE.UTF-8 c_consumer … locale` | **1018 rows, 0 failures (comma-decimal locale)** |
| Mac | `sdk_conformance …` | **1018 rows + closed, 0 failures** |
| Mac | `uv run pre-commit run --all-files` | exit 0 |
| VM | `ssh windows-vm` | still `No route to host`; the `utmctl` fallback as `SYSTEM` again |
| VM | disk first | 9.48 GB free (threshold 4 GB); 7.83 GB at the lowest; 9.46 GB after the cleanup |
| VM | `git archive 944ba62` without `tests/data`, `docs`, `rust`, plus the six corpus files `page_finalization` reads (4 MB; 35 MB tar, sha256 `8408867e9c565ec5…`) | unpacked into `C:\Users\<user>\s4f3` |
| VM | configure as before (MSVC 19.44 ARM64, zlib-ng 2.3.3, `checks.yml`'s no-Python options); `cmake --build --config Release` (ALL) | exit 0 each (11.2 min); `dumpbin`: `docling_pdf.dll`, `c_consumer.exe`, `page_finalization.exe` ARM64 |
| VM | `ctest -C Release --no-tests=error --output-on-failure` (nothing excluded) | 14 tests: **11 passed**, including `page_finalization` (with the six corpus files) and `write_path`. `c_consumer` and `sdk_conformance` fail only B51's row (below). `c_consumer_comma_locale` skipped (exit 77: UCRT's `setlocale(LC_ALL, "")` does not read `LC_ALL`, as in §3) |
| VM | `c_consumer.exe tests\conformance docling_pdf\pdf_resources` | **1018 rows, 3 failures**, all `slice.tsv:294` (the B51 crop-render pixel, 0 instead of 14 ± 2, as on Linux); no crash, no row skipped; every `digest`, `raw` and `write_path` row passes |
| VM | `sdk_conformance.exe …` | **1018 rows + closed, 3 failures**, the same `slice.tsv:294` |
| VM | cleanup | `s4f3 exists: False`; the scripts in `C:\Windows\Temp` removed; nothing else touched |

Left over: B51 (`slice.tsv:294`, font-dependent, on Linux and Windows); the comma-locale runner cannot run on Windows
the way ctest starts it (pre-existing, unchanged); a `write_path` run as the user `Christoph` still needs SSH back.
B52 (W1), B53 (W2) and B54 (W3) are not needed any more.
