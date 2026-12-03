# Step 4f.1 implementation report: passwords, output encryption, XMP text and the image name in C and C++

Inputs: `LEDGER.md` L110 (utf8proc and the RFC 3454 tables), L116 (the 4f split, 4f.1's scope), L101 (the output
password comes with 4f), L63 (rows only where they check API behaviour), L40, L42, L60;
`review/step4f-scoping.md` b3, b6, b7, b8, F4, F7, B47, B48; `docling_pdf/_pdf_password.py` (all of it);
`docling_pdf/_pdf_document.py` (`_decode_xmp`, `_declared_xml_encoding`, `_XML_ENCODING`, `_set_xmp_metadata`,
`_encrypt`, `_PERMISSION_BITS`, `images`); `tests/test_unit_pdf_output.py:344` (the XMP round trip).
Base: `e8abdcf` (branch `main`, clean). Commits: `d005e43`, `81b7768`, `d0f7abf` and the commit of this file.
Range `e8abdcf..HEAD`.

**Verdict.** All three parts of 4f.1 are in, in C and C++. Each part was one commit that builds and passes its own
tests:

- (a) password preparation;
- (b) typed output encryption, with the output password carried by `to_bytes` and `source`;
- (c) XMP text read and write, and `EncodedImage.name`.

Counts:

- `DPDF_API` functions: 177 → 184 (+2, +2, +3).
- `editor4f.tsv` rows: 111 (8 + 63 + 40). Both runners pass them: C 861 rows and C++ 861 rows + closed, up from 758.
- Final runs: ctest 12/12 and 20/20, `cargo test` green, `pytest tests/test_unit_native_*.py` 786 passed,
  `pre-commit run --all-files` clean.
- Bites: each bite failed exactly the rows written for it.

No bug was introduced in library code. Three faults were found and fixed in-step, all in tests or test design
(§6). One user decision is open (§7, Q-a). Two host items are listed there too.

---

## 1. Commits and files

| Commit | What |
|---|---|
| `d005e43` (a) | utf8proc vendored (`cmake/extlib_utf8proc.cmake`, `DOCLING_PDF_SYSTEM_UTF8PROC`, default bundled); `scripts/generate_stringprep_tables.py` → `src/capi/stringprep_tables.h`; `src/capi/pdf_password.h` (the port of `_pdf_password.py`); `dpdf_source_from_file_with_password`, `dpdf_source_from_bytes_with_password`, C++ `Password`; candidates on `dpdf_editor_open` and on `append`'s source; `editor4f.tsv` (8 rows); spec §4, §11; `checks.yml` (RHEL 10 job: `utf8proc-devel`, link check) |
| `81b7768` (b) | `dpdf_editor_encrypt`, `dpdf_editor_remove_encryption`, `DPDF_ENCRYPT_*`, `DPDF_PERMIT_*`; C++ `EncryptionAlgorithm`, `encrypt`, `remove_encryption`; `to_bytes`/`source` carry the output user password (new engine method `docling_editor::write_source`); runners: `encrypt`/`remove_encryption` ops, `reopen` verb; 63 rows; spec §5.1, §10, §11, §12 |
| `d0f7abf` (c) | `src/capi/xmp_text.h` (the port of `_decode_xmp` and of `_set_xmp_metadata`'s `str` form); `dpdf_document_info_xmp_text`, `dpdf_editor_set_xmp_metadata_text`, `dpdf_encoded_image_name`; C++ `DocumentInfo::xmp_text`, `PdfEditor::set_xmp_metadata_text`, `EncodedImage::name`; runners: `info xmp_text`, `encoded_name`, `set_xmp_metadata x+HEX`, `set_xmp_metadata_text`; 40 rows; spec §1.2, §5.1, §9, §10, §11, §12 |
| (last) | this report |

Files: `CMakeLists.txt`, `cmake/extlib_utf8proc.cmake` (new), `scripts/generate_stringprep_tables.py` (new),
`src/capi/stringprep_tables.h` (new, generated), `src/capi/pdf_password.h` (new), `src/capi/xmp_text.h` (new),
`src/capi/docling_pdf.cpp`, `src/engine/docling_editor.h` (one additive method), `include/docling_pdf.h`,
`include/docling_pdf.hpp`, `tests/c/c_consumer.c`, `tests/cpp/test_sdk_conformance.cpp`,
`tests/conformance/editor4f.tsv` (new), `docs/api/spec.md`, `.github/workflows/checks.yml`.
15 files, +1763/−47 (before this report). No new fixture.

Nothing on the do-not-touch list was touched: `release_native_memory_every_n_pages`, `native_memory.h`,
`do_thread_safe`, the renderer, the parser/renderer split, and the legacy Python modules. Nothing was deleted
except the old 4e.1 `shortcut:` comment in `dpdf_editor_to_bytes`. That shortcut ("unencrypted until 4f") is
what (b) replaces.

## 2. What was built

### (a) Password preparation (L110, b3, B47, B48)

- **utf8proc v2.11.3** is built through the `extlib` pattern as a static, PIC library, linked into
  `libdocling_pdf` only. It is not in `DEPENDENCIES`. v2.11.3 is Unicode 17.0, the same version as the Python
  3.15 NFKC it replaces (B47); v2.12.0 moves to Unicode 18.
- `DOCLING_PDF_SYSTEM_UTF8PROC` (default `USE_SYSTEM_DEPS`) links the system library through pkg-config,
  `libutf8proc >= 2.7.0`.
- **The tables.** `scripts/generate_stringprep_tables.py` extracts the 14 tables that `_pdf_password.py` uses
  (A.1, B.1, C.1.2, C.2.1–C.9, D.1, D.2) from RFC 3454's text. It checks the SHA-256 recorded in the script,
  compares every table at every code point (0 … 0x10FFFF) with Python's `stringprep`, and writes 897 ranges.
  The header records its source and hash. A rerun produces a byte-identical file.
- **The port** (`pdf_password.h`), rule for rule:
  - AES-256 revisions: B.1 removed, C.1.2 mapped to a space, NFKC, then the prohibited and bidi checks.
    Prepared text that fails them falls back to the original text, as pypdf does. The result is UTF-8.
  - RC4 and AES-128: Latin-1, else UTF-8 (B48 kept).
  - NUL is refused.
  - Candidates come in `input_passwords`' order: SASLprep, then Latin-1, then raw UTF-8, deduplicated. Only
    non-ASCII text gets extra candidates.
  - Bytes are never prepared. Text that is not UTF-8 is `INVALID_ARGUMENT`.
- **The API.** C has `dpdf_source_from_{file,bytes}_with_password(…, DPDF_PASSWORD_TEXT | DPDF_PASSWORD_BYTES,
  data, size, …)`; C++ has `Password::text` / `Password::bytes` and `Source::from_*(…, const Password&)`.
  Candidates are tried on `dpdf_editor_open`, and on `append`'s source, which is probed with each candidate.
  The probe moves to the next candidate only on a `PASSWORD` load error. The parser's Source is unchanged:
  `dpdf_page_count` and the parser still pass the password through as given (spec §4). Sources an editor
  returns are marked as bytes, so they are never prepared again.

### (b) Output encryption (L101, L99 Q24)

- **C:** `dpdf_editor_encrypt(ed, user_kind, user, user_size, owner_kind, owner_or_null, owner_size, algorithm,
  permissions, err)` and `dpdf_editor_remove_encryption(ed, err)`.
- **Algorithms:** `DPDF_ENCRYPT_RC4_40` (R2), `RC4_128` (R3), `AES_128` (R4), `AES_256_R5` (R5) and `AES_256`
  (R6) are the engine's five names.
- **Permissions:** `DPDF_PERMIT_*` are the /P bits of ISO 32000-1 table 22 (`ALL` = 0xF3C). They map onto
  Python's `allow_*` arguments, and `PRINT` without `PRINT_HIGH_QUALITY` is Python's `"low"`.
- **Refused with `INVALID_ARGUMENT`:** an unknown algorithm, a bit outside `ALL`, high-quality print without
  print, an unknown password kind, NUL, text that is not UTF-8.
- **Refused by the engine with `INVALID_EDIT`:** `read_only`, and no password at all.
- **Preparation:** passwords are prepared as `output_password` does: AES-256 when the algorithm is R5 or R6.
  Without an owner password, the user password is used as the owner password.
- **C++:** `encrypt(const Password&, std::optional<Password> = nullopt, EncryptionAlgorithm = aes_256,
  std::uint32_t = DPDF_PERMIT_ALL)` and `remove_encryption()`.
- **The output password.** `to_bytes` and `source()` now return a source that carries the output user password.
  An empty user password gives a source without one. The new engine method `docling_editor::write_source()`
  takes the snapshot and its password under one lock, so a concurrent `encrypt` cannot pair the bytes of one
  state with the password of another. It is additive, and the only engine change.
- **C++ `to_bytes()`** still returns `Column<std::uint8_t>` (L101 D2), so its bytes have no password attached.
  `source()` has it. The spec says so.

### (c) XMP text and the image name (b6, b8, L87)

- **Read.** `dpdf_document_info_xmp_text` (C++ `xmp_text()`) gives the packet as UTF-8 text, decoded once when
  the info is built. It sits next to the raw bytes, which stay as they are (L87). It is a port of `_decode_xmp`:
  - a BOM (UTF-32 before UTF-16, then UTF-8);
  - a first `<` in UTF-16 or UTF-32 without a BOM;
  - else the XML declaration, found by a code-point port of `_XML_ENCODING`, using Python's `\s` and `\w`
    classes from utf8proc's data;
  - else UTF-8.

  Invalid input reads as one U+FFFD per maximal invalid subpart, which is Python's `errors="replace"`. This
  holds for UTF-8, UTF-16 (lone surrogates, an odd last byte) and UTF-32 (out of range, surrogates).
- **Declared names** are resolved as `codecs.lookup` resolves them: lower case, `encodings.normalize_encoding`,
  then Python 3.15's `encodings.aliases` for the nine codecs b6 names (UTF-8/16/16-LE/16-BE/32/32-LE/32-BE,
  Latin-1, ASCII), tried as given and with `.` as `_`.
- **Write.** `dpdf_editor_set_xmp_metadata_text(ed, text, size, err)` (C++ `set_xmp_metadata_text(string_view)`)
  is the `str` form of `_set_xmp_metadata`:
  - a leading U+FEFF is dropped;
  - the text is encoded as declared, with UTF-16 and UTF-32 getting a little-endian BOM as Python does;
  - without a declaration it is written as UTF-8.

  Refused with `INVALID_ARGUMENT`, before any change: text that is not UTF-8, another declared codec (scoping F4),
  and a character the declared codec cannot hold.
- **Image name.** `dpdf_encoded_image_name` (C++ `EncodedImage::name()`) gives the resource name the page draws
  the image under. It is the `xobject_key` that Python's `PdfImage.name` comes from, and the change is additive
  (b8).

## 3. Rows

`editor4f.tsv` has 111 rows. C and C++ run them; Python and Rust do not read the file yet (4f.4, 4f.5, §8).

| Group | Rows | What they check |
|---|---|---|
| (a) open | 8 | text and bytes tokens on `encrypted.pdf`; wrong bytes; NUL refused by the source (bytes) and by the open (text); text that is not UTF-8 refused even for an unencrypted file (prepared before the open, as Python) |
| (b) round trip | 24 | R2–R6: `to_bytes()` reopened by an editor (pages, /R, /P) with user, owner, wrong and no password; by `append` with user and wrong |
| (b) permissions, empty user, output | 8 | /P for `PRINT`, `PRINT`+`HQ`, none; empty user password opens without one; `to_bytes`/`source` carry the password (C: `has_password`; C++: the bytes need one); `info()` reports R4, V4, P and the methods after `encrypt` |
| (b) refusals, remove | 11 | the refusals of §2 (b), each `unchanged`; `remove_encryption` ok, refused `read_only`, and its output opens without a password |
| (b) non-ASCII | 20 | text written by today's `output_password` rules and opened by the expected bytes; on R6, U+FB01 written as "fi", U+00AD dropped, U+00A0 as a space, and U+E000 and a mixed-direction text used unprepared; on RC4 and AES-128, é in Latin-1, € and U+FB01 as UTF-8; bytes written as given and opened by text through the 2nd and 3rd candidate on the open and on `append`; bytes are never prepared |
| (c) XMP read | 18 | `docinfo.pdf`'s packet (the same text as today's `PdfEditor.xmp_metadata`); absent; each BOM; each BOM-less UTF-16/32 form; maximal-subpart U+FFFD in UTF-8, UTF-16 and UTF-32; `l1`, `ISO-8859-1`, `ascii` declarations; `cp1252` read as UTF-8 (b6) |
| (c) XMP write | 13 | U+FEFF dropped; `utf-16` (BOM `fffe`), `-be`, `-le`, `utf-32`, `-32-be`, `iso-8859-1`, `Latin`, `us.ascii` (the `.`→`_` alias rule); two text round trips |
| (c) refusals | 6 | `cp1252`, € in Latin-1, é in ASCII, non-UTF-8 text, `read_only`; a valid write is `ok 1` |
| (c) image name | 3 | `images.pdf` `/Im1`, `/Im2`, `/Im5`, the values today's legacy `PdfEditor` gives |

The expected non-ASCII bytes and the XMP values were computed with today's `_pdf_password.py` and
`_decode_xmp`/`_set_xmp_metadata`, by `.venv/bin/python -I`. Only the three b6 rows (cp1252) differ from
Python, by design; their comments say so.

Runner changes:

- **Password tokens.** Plain text (`_` is a space), `t+HEX` and `x+HEX`. The marker is `+`, not `:`, because
  `do=` splits on `:`.
- **`reopen` verb.** It reopens `to_bytes()` through an editor or through `append`.
- **New ops.** `encrypt`, `remove_encryption`, `set_xmp_metadata x+HEX` and `set_xmp_metadata_text`.
- **`info xmp_text`.** The byte count, then the first 48 bytes.
- **`encoded_name` verb.**
- **C++ `output to_bytes`.** It now reports whether the bytes need a password; the page count is read through
  `source()` when they do.
- **C runner `EDIT_TOKEN_LEN` 40 → 64.** This lets an `x+HEX` packet of 30 bytes fit, and costs about 3.7 MB
  more in the static row array.

## 4. Commands and results

| Command | Result |
|---|---|
| `cmake /tmp/step3b1/build-native …`, `cmake /tmp/step3b1/build-py …` (both caches were missing; reconfigured with their flags, cmake 3.31.1) | configured |
| `.venv/bin/python -I scripts/generate_stringprep_tables.py --rfc /tmp/step4f1/dl-rfc/rfc3454.txt` (twice) | `897 ranges in 14 tables`; second run byte-identical |
| per checkpoint: `cmake --build /tmp/step3b1/build-native --target docling_pdf c_consumer sdk_conformance`, then both runners | (a) 758 / 758 rows, 0 failures; (b) 821 / 821; (c) 861 / 861 |
| per checkpoint: `ctest` in `build-native` | 12/12 each time |
| `uv run pre-commit run` (staged files), per commit | passed |
| final: `ctest` in `/tmp/step3b1/build-native` | **12/12** |
| final: `cmake --build /tmp/step3b1/build-py && ctest` | **20/20** |
| final: `c_consumer tests/conformance docling_pdf/pdf_resources` | **861 rows, 0 failures** |
| final: `sdk_conformance tests/conformance docling_pdf/pdf_resources` | **861 rows + closed, 0 failures** |
| final: `cargo test` in `rust/` (toolchain 1.100.1, `DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`, `DOCLING_PDF_RESOURCES`) | all `test result: ok` (0+1+1+6+2+13+0) |
| final: `uv run pytest tests/test_unit_native_*.py` | 786 passed (see the note below) |
| final: `uv run pre-commit run --all-files` | exit 0 |

Note on pytest. The first pytest run loaded the in-tree `docling_pdf/_native*.so` and `libdocling_pdf.dylib`
from Dec 2, which do not contain 4f.1. Following 4e.3's practice, I copied `_native`, `pdf_parsers` and
`libdocling_pdf.dylib` from `/tmp/step3b1/build-py` into `docling_pdf/`. These files are gitignored, and the
old ones are backed up in `/tmp/step4f1/intree-backup/`. The rerun with `DOCLING_PDF_RESOURCES` set gave
**786 passed** against the new library.

Not run, as the brief says: the full pytest suite, the sanitizers (4f.2's), any corpus run, any load loop, and
the RHEL replay.

**RHEL 10 utf8proc.** I checked once, in an arm64 UBI 10 container that was removed afterwards
(`docker ps -a` is empty now). RHEL 10 ships **utf8proc 2.7.0** in AppStream, with `utf8proc-devel` in CRB. 2.7.0
is Unicode 14, against the bundled 17, so a system build's NFKC (and so a non-ASCII AES-256 password) can differ
for characters added in Unicode 15–17 (B47's context). The `rhel10-system-deps` job now installs
`utf8proc-devel` and checks that `libdocling_pdf.so` links `libutf8proc.so`. That job was not run (no push).

## 5. Bites

Each bite was one deliberate change to library code, then a rebuild and the C runner. Every bite was restored,
and `cmp` against a backup confirmed it.

| Bite | Rows that failed |
|---|---|
| (a) the editor treats every password as text (`password_candidates`) | 1 in each runner (`slice.pdf editor_open password=x+ff`) |
| (b) `aes256 = false` (R5/R6 text prepared as RC4's) | 5 (the R5/R6 SASLprep rows) |
| (b) `remove_encryption` does nothing | 2 (its edit row and its reopen row) |
| (b) `to_bytes` with an empty password instead of the output one (`source_of(bytes, "")`) | 10: the `editor4f.tsv` row that matters (line 53, the encrypted `to_bytes`, then fails to count pages: invalid password), the empty-user row, and 8 `editor.tsv` `to_bytes` rows (see below) |
| (c) one U+FFFD per invalid byte instead of per maximal subpart | 1 (the UTF-8 subpart row) |
| (c) U+FEFF not dropped on write | 1 |
| (c) the image name not set | 3 |
| (c) aliases not tried with `.` as `_` | 0 at first; a `us.ascii` row was added, and it then failed (1) |

The 8 `editor.tsv` rows fail because, with the bite, an empty password still counts as one: `has_password`
turns 1 on unencrypted outputs. Those rows pin that no password is attached when there is none. They pass with
the fix.

## 6. Findings

Introduced and fixed in-step (all in tests or test design; no library code):

- **U1.** The password-token marker `:` collided with `do=`'s argument separator. It became `+` before any row
  used it.
- **U2.** The `remove_encryption` bite showed that two rows did not test what their comment said:
  - `encrypted.pdf reopen … do=remove_encryption` passes without the op, because an edit-mode output is
    unencrypted anyway (b7). It was removed.
  - `…:-:remove_encryption` passed the op as an argument of `encrypt`. It now uses a second `do=`.
- **U3.** The alias bite found no row for the `.`→`_` rule. The `us.ascii` row was added.

Pre-existing (not fixed, L42; proposed for the backlog):

- **B49 (proposed).** `Source::from_file(path, std::string password)` and `Source::from_bytes(…, std::string)`
  in C++ pass `password.c_str()`, so a password with an embedded NUL is silently cut at the NUL. The new
  `Password` overloads refuse NUL; the old `std::string` overloads keep the truncation.

By design, not bugs (documented in the spec):

- An edited document is written unencrypted unless `encrypt` was called, whatever its source was (b7).
  `remove_encryption` matters only after an `encrypt`.
- On /R 4 and later, /P bit 10 (accessibility) stays set whatever the caller asks, because the engine writes it
  as qpdf does (`document_info.h:263`). /R 2 has no bits 9–12. This is today's Python behaviour too.
- Python decodes and writes any codec it knows. Natively, only b6's nine codecs (and their Python aliases) are
  decoded and written; another declared codec reads as UTF-8 and is refused on write (b6, F4). Rows pin `cp1252`
  both ways.

Upstream: none.

## 7. Decisions and items for the host

- **Q-a (user decision; B49 or not).** Should the C++ `std::string`-password `Source` overloads keep silently
  truncating at NUL (pre-existing), or refuse a NUL as the new `Password` overloads do? This changes a C++
  behaviour, so it is the user's call. My recommendation: refuse it, in 4f.2 or later, as a separate change.
- **Host item: one file instead of `editor.tsv`.** The 4f rows are in a new `editor4f.tsv`, not in
  `editor.tsv`. The Python and Rust runners fail on unknown verbs and ops, and they read `editor.tsv` today
  (4e.3, 4e.4), so rows there would have broken them before 4f.4 and 4f.5. 4d.1 and 4e.1 also used files the
  other runners did not read yet. 4f.4 and 4f.5 then either read `editor4f.tsv` or merge it into `editor.tsv`.
- **Host item: C++ `to_bytes()`.** It returns bytes without the password (L101 D2's `Column`). C and Rust get
  the password on the returned source. If C++ should match, `to_bytes()` would return a `Source`, which is an
  API change for the host to decide. The spec documents the current state.

## 8. Items for later sub-steps (checked against L116)

- Python `_native` bindings for every function above, and the Python runner reading `editor4f.tsv`: **4f.4**
  (L116: "4f.4 Python `_native` bindings").
- Rust: the same, and the Rust runner reading `editor4f.tsv`: **4f.5** (L116; it may merge with 4f.4).
- XMP parity on the corpus, including the one packet that is not valid UTF-8 (scoping F7). The scoping called
  that step 4f.3; under L116 it is **4f.4**, Python's bindings, which is where the parity test can call the
  native decoder.
- Deleting `_pdf_password.py` (Q32) and `_decode_xmp`/`_declared_xml_encoding`/`_XML_ENCODING` (Q34):
  **4f.6** (L115, L116), once Python runs on the native code.
- Writing to a path: **4f.3** (L112, L116).
- A view's `images` (L103 (4)): L116 names no sub-step for it. §12 of the spec still lists it under 4f. This
  needs the host's placement.
