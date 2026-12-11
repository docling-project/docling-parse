# A docling-pdf command-line tool: scoping

**Rev 4.1** (2026-12-11): §2.6 and §5 close the fix-up check `cli-scoping-rev4-fixup-check-codex.md` (L283).
**Rev 4** (2026-12-11): §2.6 closes the external review of rev 3 (`cli-scoping-rev3-external-review-codex.md`,
validated in `cli-scoping-rev3-external-review-validation.md`; Q148), with §1.2, §5 and §6. **Rev 3** (2026-12-11): the owner's answers to §7 (Q134–Q147, ledger L281) are built in, and the owner's batch mode
(Q146) is new in §2.6. What rev 3 changed: §0, §1.6, §1.9, §2.2 (the v1 edits), §2.3 (experimental), §2.6, §5, §6,
§7. Rev 2 (`19a712c`) followed the external review `cli-scoping-external-review-codex.md` and its validation
`cli-scoping-external-review-validation.md` (14 findings legitimate, 2 minor, all answered). Rev 1 was at
`5c01865`; rev 2 is checked against `2da7a42`.

Read-only scoping. It answers: what a CLI should do, how its commands, options and values are named so that they read
as the API (`docs/api/spec.md`) and not as a mix of other PDF tools, what it takes from the 7.28.0 apps, what stays
separate, how it is built, and what the owner decides first. The owner's inputs are built in as decided: **a native
binary (C/C++ or Rust), not Python**; non-interactive; **no library functionality added** to match another tool.
Paths are repo-relative.

## 0. Summary

- **Today**: no CLI. 7.28.0 built `parse.exe`, `render.exe`, `analyse.exe`, `parse_fonts.exe`, `run_scaling.exe`
  (`page_images.exe` in the tree, not built) and ran `docling_parse/visualize.py` by path; L10 (Q8) dropped all but
  `run_scaling` (`3420349`), 1b.2 deleted `visualize.py` (`c532ff6`). The C ABI already has every call a CLI needs.
- **One binary, `docling-pdf <command>`** (C1), C++ on the header-only SDK (`include/docling_pdf.hpp`), built like
  `run_scaling.exe` (C2).
- **One naming rule** (§1): a command is an API call or an API object; an API-bound option is an API parameter,
  kebab-cased; a value is the API's enum member name. Beside them, a **closed list of CLI controls** (§1.9) does what
  an API cannot: page selection, output files and formats, listing. §1.10 lists what is deliberately **not** borrowed
  from other tools.
- **Output shapes** (§1.7, §2.5): plain text (`text`); one flat table per kind as TSV or JSON lines (`table`); **one
  JSON object per page with every content kind as a list of row objects (`page`), laid out like the old
  `SegmentedPdfPage` but with the API's names**; one JSON object per document (`info`).
- **v1 commands** (§2, Q137): reads `info`, `page`, `geometry`, `text`, `table`, `render`, `images`; edits `append` and
  `remove-page` (the owner's fuse, trim and delete) and `remove-encryption` (the way through C11's refusal, Q144).
  `rotate-page` and `encrypt` go to §4, which lists the later commands, under the same rule.
- **Batch mode** (§2.6, Q146): `text`, `table`, `page`, `geometry` and `render` take several PDF files or one or more
  folders and write one result per file under an output folder, as fast as the current API allows.
- **Safety** (§1.7, §1.8, §2.2): no output may be an input; a destructive selection is never implied; an edit of an
  encrypted file never drops the encryption silently (C11); a failed page or image is reported and skipped, the rest
  is written.
- **Stays separate** (§3): `run_scaling.exe`, every script under `scripts/`, the conformance runners and test tools.
- **Size**: about 2,050–2,600 lines of C++ plus 850 of tests, with the batch mode; three writing agents in a chain
  (§6).
- **Decisions** (§7): answered by the owner (Q134–Q146, L281) except C3, packaging (Q147, after two probes).

---

## 1. The naming rule

The CLI is a fifth binding of the spec, for a shell. Each rule names the spec section it follows.

### 1.1 Commands

- A command is the kebab-cased name of the API call it makes (`remove_page` → `remove-page`, `rotate_page` →
  `rotate-page`, `remove_encryption` → `remove-encryption`), or, for reads, of the API object it prints (`info` =
  `DocumentInfo`, `geometry` = `Page.geometry`, `text` = `Page.text`, `table` = `dpdf_page_table`).
- A command makes **one primary operation**, per selected page or per source, plus the setup and the serialization
  around it: `info` reads `page_count`, `document_info` and its getters without a run; a page read runs one request;
  `append` calls `append` once per source; an edit writes once. No command chains different edits; a second edit is
  a second invocation.
- Reads go through `Parser` and a `Run` (spec §5, §6); edits through `PdfEditor` and `write_to_path` (§11, atomic).

### 1.2 Arguments and options

- **Positionals are paths only**: the input, for `append` the sources, and for a batch its files or folders (§2.6). Every API parameter is a named option,
  also a required one (`move-page in.pdf --page-no 3 --to-page-no 1 -o out.pdf`).
- **An API-bound option is the parameter's name, kebab-cased**: `page_boundary` → `--page-boundary`,
  `min_stroke_width` → `--min-stroke-width`, `before_page_no` → `--before-page-no`, `user_password` →
  `--user-password`. Where C++, Python and Rust differ, the C++ name is taken (the SDK the binary is written against).
  A library call of one argument is named by what it sets: `set_log_level(level)` → `--log-level`,
  `set_resources_dir(utf8_path)` → `--resources-dir`; the table kind of `dpdf_page_table` is `--kind`.
- **A value is the enum member's name** as C++ and Python spell it, snake_case: `--page-boundary media`,
  `--kind word_cells`, `--mode layout`, `--algorithm aes_256`, `--object-streams generate`, `--log-level warning`.
  Options are kebab-case and values snake_case, and each value is found by its name in the spec.
- **Defaults are the API's.** An option not given is not set: `RenderConfig.scale` stays unset, so a render with
  neither `--scale` nor a canvas size draws at scale 1 and one with `--canvas-width` draws at the canvas's scale, as
  the spec says (§7); `--threads` is 4, as `ParserOptions`.
- **A bool option** is `--name` and `--no-name`, both accepted; the one that changes the default is the one
  documented (`--no-keep-shapes`, `--keep-glyphs`).
- **A rect** is `x0,y0,x1,y1`, the `Rect` order (`--crop 0,0,300,400`); **a colour** `r,g,b` (`--color-widgets`).
- **Bit sets** are comma lists of the constants' names, lowercased without the prefix: `--permissions
  print,extract` (`DPDF_PERMIT_PRINT | DPDF_PERMIT_EXTRACT`); `all` is `DPDF_PERMIT_ALL`.
- **CLI controls** are the closed list of §1.9; nothing else may be added without the same review.

### 1.3 Option groups

The same group appears unchanged on every command that makes the call it belongs to.

| Group | API | Options | Commands |
|---|---|---|---|
| Source | `Source.from_file` (spec §4) | `--password TEXT` or `--password-file PATH` (§1.6) | all, and each `append` source |
| Parser | `ParserOptions` (§5) | `--threads N` | page reads |
| Decode | the request's decode options (§6.1) | `--page-boundary crop\|media`, `--no-keep-shapes`, `--no-keep-bitmaps`, `--no-keep-clips`, `--no-keep-char-cells`, `--no-create-word-cells`, `--no-create-line-cells`, `--keep-glyphs`, `--no-char-normalization`, `--no-apply-actual-text`, `--no-detect-occluded-text`, `--no-remove-duplicate-cells`, `--min-visible-clip-extent X`, `--max-num-lines N`, `--max-num-bitmaps N` | page reads (`geometry`, `text`, `table`, `render`, `images`), not `info` |
| Render | `RenderConfig` (§7) | `--scale X`, `--canvas-width N`, `--canvas-height N`, `--crop R`, `--no-render-text`, `--no-render-shapes`, `--no-render-shadings`, `--no-render-non-rect-clip-masks`, `--no-render-soft-masks`, `--min-stroke-width X`, `--no-resolve-fonts`, `--no-use-embedded-fonts`, `--font-similarity-cutoff X`, `--fit-glyph-bbox-to-target`, `--draw-text-bbox`, `--draw-text-basepoint`, `--display-widgets`, `--color-widgets C`, `--glyph-bbox-cache-capacity N` | `render` |
| Editor | `EditorOptions` (§11) | `--strict`, `--no-preserve-page-labels` | edits |
| Output | `set_output_options` (§11) | `--no-compress-streams`, `--object-streams preserve\|generate\|disable`, `--linearize` | edits |
| Global | library calls (§2) | `--log-level info\|warning\|error\|fatal`, `--resources-dir PATH`, `--version` (`version()`, `abi_version()`), `--help` | all |

Not exposed, because the command sets them: `renderable` (`render`), `keep_image_bytes` (`images`), the eager render
(an implementation choice of `render`, §2.4), `format` (RGBA8 is the only pixel format). Not exposed, as tuning a
shell user has no use for: `max_pending_results`, `release_native_memory_every_n_pages` (later options under the
same names if asked). `read_only` is not exposed: an edit command would refuse its own edit. The CLI never overrides
a switch the user gave: a combination the API refuses is refused with the API's error (§2.1 *What each read needs*).

### 1.4 Pages and rows

- **Pages are 1-based** everywhere, table rows and image indexes **0-based** (spec §1.1). A file name or column that
  names an image uses its `IMAGES` row index.
- **One selection option, `--pages`**. Grammar: a comma list of `N`, `A-B` (inclusive, `A ≤ B`) and `A-` (from `A`
  to the last page; the API's own range, whose `last` beyond the document is clipped, §6.1). `0`, `B < A`, an empty
  item and anything else is a syntax error (status 20, §1.8); a page beyond the document is the API's to refuse.
- **What a selection means follows the call it feeds**:
  - reads: `PageRequest.pages`, sorted and de-duplicated (§6.1); without `--pages`, every page;
  - `append`: `AppendOptions.page_nos`, in the given order, repeats allowed (§11); without `--pages`, every page;
  - per-page edits (`remove-page`, `rotate-page`, …): a set of pages **of the input**, de-duplicated. Because the API
    resolves each page number against the current page list (§11 *Page edits*), the CLI calls `remove-page` from the
    highest page down, and edits that keep the page count (rotation) once per page in any order. `rotate-page`
    without `--pages` rotates every page; **`remove-page` needs exactly one of `--pages` and `--keep`** (never all
    pages by omission), and refuses a selection that would remove every page.
- A single page parameter keeps its API name (`--page-no`, `--to-page-no`, `--before-page-no`).

### 1.5 Coordinates

Every value is printed as the API gives it, in its own frame (spec §1.11); the CLI converts nothing. Most read values
are in the page frame. The exceptions, named in `--help` of the commands that print them: the `annotations` table's
`rect_x0` … `rect_y1` (PDF user space, as stored, not ordered; its `x0` … `y1` are the page frame), the destination
`arguments` in `info`'s outline (raw PDF user space), and the destination `x`, `y` in `info` (the page frame on the
crop box, whatever `--page-boundary` is, which `info` does not take anyway). `--crop` is in the page frame
(`RenderConfig.crop`). No v1 edit takes a rect; later ones (`add-link`, `set-page-box`) take user space, as their calls.

### 1.6 Inputs

- The input is a `Source.from_file`; a password is a text password (`DPDF_PASSWORD_TEXT`, prepared as §4 says). A
  bytes password is not in v1 (C5).
- **Every password option has a file form**: `--password-file`, `--user-password-file`, `--owner-password-file`,
  each exclusive with its plain form. The file's bytes are the password, less **one** trailing `\n` or `\r\n`; the
  bytes must be UTF-8 without NUL (else the API's `invalid_argument`, §1.5). An empty file is an empty password,
  which is not the same as none (§11 `encrypt`). No message, log line or `--help` output echoes a password.
- No prompt, ever: a missing or wrong password is the `password` error (§1.8).
- One input per `images` and `info`. `text`, `table`, `page`, `geometry` and `render` also take several inputs, the
  batch mode (§2.6, Q146). `run_scaling.exe` keeps its own directory mode.
- **No input is modified** unless asked (Q142): an edit writes `-o OUT`; only `--in-place` replaces its input.

### 1.7 Outputs

- **Four output shapes, one per kind of question**:

  | Shape | Command | What it is |
  |---|---|---|
  | plain text | `text` | `Page.text(mode)` per page, pages separated by a form feed |
  | flat table | `table --kind K`, `geometry`, `images --list` | one row per table row, a `page_number` column first; TSV or JSON lines (`--file-type`) |
  | page JSON | `page` | JSON lines, one object per page: `page_number`, `page_boundary`, `geometry`, and one list of row objects per content kind (§2.5) |
  | document JSON | `info` | one JSON object for the document |

  Every name in every shape is an API name (a table field, a `Geometry` or `DocumentInfo` member, a table kind);
  every value is the API's value (§1.5). The flat table and the page JSON carry the same rows; they differ only in
  layout (one kind across pages, or every kind of one page).
- `-o` / `--output`: a file for commands with one output, a directory for `render` and `images` (made if missing).
  Commands that print (`info`, `page`, `geometry`, `text`, `table`, `images --list`) write to stdout without `-o`;
  `-o -` is stdout too.
- **No output is an input.** Every output path (an edit's file, a read's file, every file `render` and `images` write)
  is refused, before anything is written, when it is the same file as the input or any `append` source: compared by
  real path (links followed, as `write_to_path` does) and by file identity (device and inode; Windows volume and file
  index). `--in-place` is the only way to write over the input (an edit's, atomically by `write_to_path`).
- **Files `render` and `images` write** are named from the input's stem, the page number zero-padded to the width
  of the page count, and the `IMAGES` row index: `report-007.png` (`render`), `report-007-2.png` or
  `report-007-2.jpeg` (`images`). A file of the same name is replaced (as `pdftoppm` does); each file is written to a
  temporary name in the same folder and renamed, so a failure leaves no partial file.
- **`--file-type`** picks the format of a written file: `tsv` (default) or `jsonl` for tables, `png` (default)
  for rendered and decoded images (C6). It is not `--format`, which is `RenderConfig.format`. `info` writes JSON only.
- **Tables are written by their field names** (spec §8): a header row of the field names, one row per table row,
  in the API's order, after a `page_number` column (the run result's name, §6.2). `--fields a,b,c` keeps those
  columns. Nested values (the `Geometry` rects) flatten with a dot (`crop.x0`). A finite number is written in the
  shortest form that reads back as the same double; **NaN**, which the API uses for missing values (§8.7, §8.13), is
  `nan` in TSV and `null` in JSON, also inside a list of doubles; infinities likewise `inf`/`-inf` and `null`. Text in
  TSV escapes `\t`, `\n`, `\r` and `\\`; a span of doubles (the shape `x`, `y`, a destination's `arguments`) is a
  comma list in TSV and an array in JSON. JSON lines carry the same names, one object per row.
- **Output on stdout is in page order with bounded memory**: each page is serialized when it arrives and its handle
  released; serialized pages that arrive before their turn wait in memory. The request is split into runs of at most
  `64 × threads` pages, one after the other, so at most one run's output waits.

### 1.8 Errors and exit status

- **The exit status is a `dpdf_status`** (0 `OK`, 1 `password`, 2 `damaged`, …, 10 `invalid_edit`, 20
  `invalid_argument`, 25 `internal`; spec §1.3, `include/docling_pdf.h`). The CLI checks only the command line's
  syntax (an unknown option, a malformed selection, rect or number, an output that is an input): such a mistake is
  20, before any file is opened. Everything else is checked by the API and keeps its category (an angle that is not a
  multiple of 90 is the API's 10 `invalid_edit`; a page past an `append` source too). A file the CLI itself cannot
  create or write (a folder, a PNG file) is 12 `write`. (C7.)
- A message is one line on stderr: `docling-pdf: <category>: <message>`, plus ` (page N)` when it names a page, with
  the `ErrorCategory` name (`password`, `over_limit`, …).
- **A read that fails for one page or one image goes on with the others**: a page error of the run
  (`DPDF_RUN_PAGE_ERROR`, §6.2), and a failure on a delivered page (a table or `text` that is `missing_content`, a
  cropped render, a decoded image that is `unsupported` or `damaged`). Each is reported; that page's (or image's)
  output is left out (stdout output moves on to the next page). The exit status is the category of the failure on the
  lowest page number (then the lowest image index); a document-level failure (load, password) stops the command.
- A failed edit writes nothing: the output file is unchanged (§11 *Writing to a path*).

### 1.9 What the CLI adds, and nothing more

The closed list of CLI controls: `--pages`, `--keep`, `--fields`, `--file-type`, `--list`, `--encoded`, `-o` /
`--output`, `--in-place`, `--recursive` (§2.6), the `-file` forms of the password options, `--help`. Beside them: the
selection grammar, the file names, the file formats, the page-order output, the batch inputs and their output tree
(§2.6), the refusals of §1.4 (`remove-page` without a selection, or removing every page), §1.7 (an output that is an
input), §2.2 (an encrypted input, C11) and §2.6 (files and folders mixed), and the exit status. Anything else a command does is an API call. A wish the API cannot meet
is an API change first, decided on its own, never a CLI workaround.

### 1.10 What is not borrowed, and why

The shape is the familiar one (subcommands as pypdfium2, PyMuPDF, mutool and pdfcpu have them; `-o`; `-` for stdout;
`--password`; 1-based comma and range selections; a source followed by its pages as `mutool merge` and qpdf's
`--pages`; an image list as `pdfimages -list`; numbered, zero-padded page files as `pdftoppm`; form feeds between
pages as `pdftotext`; refusing to write over the input as qpdf). The names are the API's. Left out on purpose:

| Elsewhere | Why not | Here |
|---|---|---|
| `-r DPI` (poppler, mutool) | the API's unit is the scale, multiples of 72 ppi | `--scale` |
| `z`, `r3`, `x5`, `:odd`, `:even`, reversed ranges (qpdf), `N` (MuPDF), `l` (pdfcpu) | not API concepts; `A-` covers "to the end" with the API's own clipping | `--pages 1,3-5,9-` |
| `-f`/`-l` first/last (poppler) | a second way to select | `--pages` |
| 0-based slices (pdfly) | spec §1.1 | 1-based |
| `merge`, `join`, `cat`, `arrange`, `unite` | the call is `append` | `append` |
| `trim`, `select`, `cat` with ranges | the call is `remove_page`; keeping a range is removing the rest | `remove-page --keep` |
| `decrypt` | the call is `remove_encryption` | `remove-encryption` |
| `extract`, `extract-images`, `gettext`, `extract-text` | the objects are images and text | `images`, `text` |
| qpdf's single command with an ordered list of operations | one primary operation per command (§1.1) | several invocations |
| `--format` for the file type | clashes with `RenderConfig.format` | `--file-type` |
| `--rotation`, `--fill-color`, `--grayscale`, `--processes` (pypdfium2 `render`) | not render options of this API (`threads` is the parser's) | — |
| `@argfile` (qpdf), environment-variable options (pypdfium2) | a second way to pass options | — |
| interactive viewers (7.28.0 `visualize.py --interactive`) | non-interactive by decision | `render --draw-text-bbox` |

---

## 2. The v1 commands

`IN` is the input path; every command takes the Source and Global groups (§1.3).

### 2.1 Reads

| Command | API | Options beyond the groups | Output |
|---|---|---|---|
| `info IN` | `page_count`, `Parser.document_info` (§5.1): `pdf_version`, `extension_level`, `encryption`, `language`, `marked`, `page_layout`, `page_mode`, `viewer_preferences`, the tables `outline`, `info`, `named_destinations`, `open_destination`, `attachments`, `scripts`, and `page_label(n)` per page | `--fields` (member names; `xmp_text` and `structure_tree` only when named, they can be large) | one JSON object keyed by the member names; a JSON read (`viewer_preferences`) is embedded as JSON |
| `page IN` | `Page.geometry` and `dpdf_page_table` for each kind (§7, §8) | `--pages`, `--kind K,K,…` (default: every kind but `timings`, less the kinds a Decode switch turns off), Parser, Decode | the page JSON (§2.5) |
| `geometry IN` | `Page.geometry` (§7) | `--pages`, Parser, Decode | a table: `page_number`, `width`, `height`, `rotation`, `user_unit`, `media.x0` … `art.y1` |
| `text IN` | `Page.text(mode)` | `--pages`, `--mode plain\|layout`, Parser, Decode | each page's text, pages separated by a form feed |
| `table IN --kind K` | `dpdf_page_table`: `char_cells`, `word_cells`, `line_cells`, `shapes`, `images`, `widgets`, `hyperlinks`, `annotations`, `timings` (§8) | `--pages`, `--fields`, `--file-type`, Parser, Decode | the table by its field names (§1.7) |
| `render IN -o DIR` | `Page.render(config)` | `--pages`, Parser, Render, Decode | one PNG per page (RGBA, straight alpha) |
| `images IN -o DIR` | `Page.decoded_image(i)`; with `--encoded`, `Page.encoded_image(i).bytes` (§9) | `--pages`, `--encoded`, `--list`, Parser, Decode | see below |

**`images`.** One output per `IMAGES` row, visible or not, as the API lists them (`table --kind images` has
`is_visible`):
- default: the decoded image as PNG. It can fail for one image (`unsupported`: 16 bits per component, `/Lab`;
  `damaged`; `internal`), which §1.8 reports and skips.
- `--encoded`: the bytes as the API gives them, with the extension of their `ImageFormat` (`jpeg`, `jpx`, `jbig2`,
  `ccitt`, `raw`). They are not always the stored stream: a Flate-only image's bytes are a JPEG re-encode, and a JPEG
  is re-encoded when its decode, depth, colour space or mask needs it; JBIG2 and CCITT bytes lack their parameters
  (`/JBIG2Globals`, `/DecodeParms`); `raw` is defiltered samples (§9). An image without bytes (size 0) writes no file
  and is reported as `missing_content`. `--help` says all this.
- `--list`: no files, a table of the `EncodedImage` members (`page_number`, `index`, `name`, `format`,
  `color_model`, `width`, `height`, `bits_per_component`, `box.x0` … `box.y1`) and `size` (the byte count of
  `dpdf_encoded_image_bytes`).

**What each read needs** (the API refuses otherwise; the CLI passes the refusal through and never turns a switch
back on): `render` needs shapes, bitmaps and at least one cell kind (`--no-keep-shapes`, `--no-keep-bitmaps`, or all
three cell switches off: `invalid_argument` for the whole command, §6.1); `text --mode plain` needs line cells,
`--mode layout` word cells (`missing_content` per page, §7); `table --kind K` needs K's switch (`char_cells`:
`--no-keep-char-cells` makes it `missing_content`; `shapes`, `images` likewise); `images` needs `keep_bitmaps`.

### 2.2 Edits

Every edit: `docling-pdf <command> IN [sources] [options] (-o OUT | --in-place)`, with the Editor and Output groups.

| Command | API (§11) | Options | v1 (Q137) |
|---|---|---|---|
| `append IN SOURCE [SOURCE …]` | `append(source, AppendOptions)` once per source, in order, on `IN` opened as the editor | per source: `--pages` (`page_nos`), `--password`/`--password-file`, `--before-page-no`, `--no-import-outline`, `--outline-item TITLE` | core |
| `remove-page IN` | `remove_page(page_no, clean, detach_references)` per page, highest first | exactly one of `--pages SEL`, `--keep SEL`; `--clean`, `--no-detach-references` | core |
| `remove-encryption IN` | `remove_encryption()` | — (the input's `--password` opens it) | in (Q144) |
| `rotate-page IN` | `rotate_page(page_no, angle)` per page | `--pages`, `--angle N` | later (§4, Q137) |
| `encrypt IN` | `encrypt(user_password, owner_password, algorithm, permissions)` | `--user-password[-file]`, `--owner-password[-file]`, `--algorithm rc4_40\|rc4_128\|aes_128\|aes_256_r5\|aes_256` (default `aes_256`), `--permissions` (default `all`) | later (§4, Q137) |

The owner's examples: **fuse** `docling-pdf append a.pdf b.pdf -o ab.pdf`; **trim to pages 3–7**
`docling-pdf remove-page in.pdf --keep 3-7 -o out.pdf`; **delete pages** `docling-pdf remove-page in.pdf --pages 2,5
-o out.pdf`; a source's pages: `docling-pdf append a.pdf b.pdf --pages 1-3 c.pdf --pages 9- -o out.pdf`.

**Options in `append`.** The **source options** are `--pages`, `--password`, `--password-file`, `--before-page-no`,
`--no-import-outline` and `--outline-item`. Each belongs to the nearest source before it. Before the first source,
only `--password` / `--password-file` may appear, and they belong to `IN`; any other source option there is
refused. A source option given twice for one source is refused. Every other option (`-o`, `--in-place`, Editor,
Output, Global) is command-wide and may appear anywhere. `--` ends the options (for a file named `-x`). Sources are
appended in the order given, and `--before-page-no` is resolved against the document as the previous sources left
it (the API resolves at the call, §11). This is the only place where order matters; `--help` says so.

`append` opens `IN` as the editor, so the document's own data (its `/Info`, XMP, form, page labels, viewer
settings) stays; starting from an empty editor would drop them (C9).

**Encryption on output** (§11 `to_bytes`): an edited document is written unencrypted unless `encrypt` was called,
whatever the input was. So `append` and `remove-page` would silently turn an encrypted input into an unencrypted
output, worst with `--in-place`. They **refuse an encrypted input** (status 20, the message names
`remove-encryption`): decrypting is explicit (`remove-encryption`) (C11, Q144). `remove-encryption` is the one v1 edit
that takes an encrypted input; re-encrypting (`encrypt`) is a later command (§4), which may take one too.

The spec's classes apply (§11 *Classes*): `append`, `remove-page` and `remove_encryption` are core calls; the later
commands over provisional calls are provisional. The CLI itself makes no stability promise in v1 (C10, Q143, §2.3).

### 2.3 `--help`, `--version`, Windows

`--help` per command lists its options with the API name each sets and the spec section; `--version` prints
`version()` and `abi_version()`. `--help` and the README mark the CLI **experimental** in v1: commands, options and
output names may change (Q143). Paths and values reach the library as UTF-8 (spec §1.5): on Windows the binary reads
its arguments as UTF-16 (`wmain`) and converts them, or a non-ASCII path cannot be opened. Text on stdout is UTF-8
with `\n`.

### 2.4 How `render` and `images` use the API

`render` requests its pages `renderable` with the eager render set to its config, so pages render on the parser's
worker threads; with `--crop` it renders each page with the config after it arrives (an eager config cannot have a
crop, §6.1). The pixels are the same on both routes (§7, L236). `images` sets `keep_image_bytes`, which is enough for
both the encoded and the decoded images (§9).

### 2.5 The page JSON, and the old `SegmentedPdfPage`

`page` writes what 7.28.0's `SegmentedPdfPage` held (docling-core's page model, which the deleted Python facade
returned and the old groundtruth files `tests/data/groundtruth/parser/*.py.json.gz` store): one object per page, the
page's geometry, and each content kind as a list of row objects. The layout is the familiar one; the names and
values are the API's. The repo already made this move once, for its own groundtruth: format 2
(`tests/groundtruth_page.py`, step 5a, L137–L147) keeps the per-page record and renames every column to the API's
name. `page` does the same for users, with rows instead of columns.

One line per page (JSON lines, so a large document streams; `jq .` pretty-prints). A page of a fixture, shortened,
pretty-printed:

```json
{"page_number": 1, "page_boundary": "crop",
 "geometry": {"width": 612.0, "height": 792.0, "rotation": 0, "user_unit": 1.0,
              "media": {"x0": 0.0, "y0": 0.0, "x1": 612.0, "y1": 792.0},
              "crop":  {"x0": 0.0, "y0": 0.0, "x1": 612.0, "y1": 792.0},
              "bleed": {…}, "trim": {…}, "art": {…}},
 "char_cells": [{"r_x0": 9.36, "r_y0": 728.988, "r_x1": 14.503, "r_y1": 728.988,
                 "r_x2": 14.503, "r_y2": 737.905, "r_x3": 9.36, "r_y3": 737.905,
                 "x0": 9.36, "y0": 728.988, "x1": 14.503, "y1": 737.905,
                 "text": "１", "font_key": "/F0", "font_name": "/BBCDEE+E-B1",
                 "rendering_mode": 0, "left_to_right": true, "widget": false, "space_width": 2.5,
                 "has_clip_bbox": false, "clip_x0": 0.0, "clip_y0": 0.0, "clip_x1": 0.0, "clip_y1": 0.0,
                 "mcid": -1, "artifact_type": "", "artifact_subtype": "", "visibility": 0}, …],
 "word_cells": […], "line_cells": […],
 "shapes": [{"x": [72.0, 540.0], "y": [700.0, 700.0], "x0": 72.0, "y0": 700.0, "x1": 540.0, "y1": 700.0,
             "line_width": 0.5, "dash_array": [], "rgb_stroking_r": 0, …}, …],
 "images": [{"x0": …, "is_visible": true, "image_width": 1200, "image_height": 800, …}],
 "widgets": [{"x0": 78.84, "y0": 467.24, "x1": 528.84, "y1": 568.12, "text": "",
              "field_name": "S4.1", "field_type": "/Tx", "field_flags": 4096, …}],
 "hyperlinks": [{"x0": 236.612, "y0": 583.236, "x1": 291.567, "y1": 601.023, "uri": "https://…"}],
 "annotations": [{"index": 0, "subtype": "/Link", "rect_x0": …, "x0": …, …}]}
```

(The values of the first char cell, the widget and the link are those of `SegmentedPdfPage` files in
`tests/data/groundtruth/parser/`; the other values are illustrative. `space_width` and `visibility` here are made
up.)

**The rules.** Every key of a row is a field of that table (spec §8), in the API's order, every field present; a key
of `geometry` is a `Geometry` member; a section's key is the table kind (§8). Flag columns (`U8`) are JSON `true` /
`false`; enum-valued `I32` columns (`rendering_mode`, `visibility`, `line_cap`, …) are their numbers, as the column
holds them; a span of doubles is an array; NaN is `null` (§1.7). A kind is a section only when asked: `--kind`
narrows the list, and a kind its Decode switch turns off (`--no-keep-shapes` → no `shapes`) leaves the default list
rather than failing every page; a kind named in `--kind` and switched off is the API's `missing_content` (§1.8).
`page_boundary` is the request's decode option, the frame's basis (§1.11).

**From the old names.** Who knows `SegmentedPdfPage` reads the page JSON with this map:

| `SegmentedPdfPage` | Page JSON | Note |
|---|---|---|
| `dimension` | `geometry`, plus `page_boundary` | |
| `dimension.angle` | `geometry.rotation` | |
| `dimension.boundary_type` (`"crop_box"`) | `page_boundary` (`"crop"`) | the `PageBoundary` member name |
| `dimension.crop_bbox` `{l, t, r, b, coord_origin}` (and media, bleed, trim, art) | `geometry.crop` `{x0, y0, x1, y1}` | the page frame, origin bottom-left (§1.11); no `coord_origin` key, there is one frame |
| `dimension.rect` | — | the crop box's four corners: `geometry.crop` |
| `char_cells`, `word_cells` | `char_cells`, `word_cells` | |
| `textline_cells` | `line_cells` | the API's table kind |
| cell `rect.r_x0` … `rect.r_y3` | `r_x0` … `r_y3` | flat, no `coord_origin` |
| cell `text`, `rendering_mode`, `widget`, `font_key`, `font_name` | the same | |
| cell `text_direction` (`"left_to_right"`) | `left_to_right` (`true`) | as format 2 (L231) |
| cell `index`, `rgba`, `orig`, `confidence`, `from_ocr` | — | placeholders the legacy builder wrote (L140): the row's position is its index; there is no colour, no original text, no OCR |
| — | cell `x0` … `y1`, `space_width`, `has_clip_bbox`, `clip_*`, `mcid`, `artifact_type`, `artifact_subtype`, `visibility` | new since 7.28.0's `SegmentedPdfPage` (4b.1, upstream #501) |
| `has_chars`, `has_words`, `has_lines` | the section is there or not | |
| `bitmap_resources` (`index`, `rect`, `mode`, `image`) | `images` (`x0` … `y1`, `is_visible`, `has_visible_bbox`, `visible_*`, `image_width`, `image_height`) | the placements, invisible ones too; the pixels and bytes are `images` (the command), not JSON |
| `shapes` `points` `[[x, y], …]` | `shapes` `x`, `y` (two arrays) | the API's columns |
| shape `rgb_stroking {r, g, b}`, `rgb_filling` | `rgb_stroking_r`, `_g`, `_b`, `rgb_filling_r`, `_g`, `_b` | |
| shape `index`, `parent_id`, `coord_origin` | — | placeholders (L140) |
| `widgets` `rect`, `widget_text`, `widget_description`, `widget_field_name`, `widget_field_type`, `widget_field_flags`, `widget_appearance_state` | `widgets` `x0` … `y1`, `text`, `description`, `field_name`, `field_type`, `field_flags`, `appearance_state`, plus `annotation` | the `widget_` prefix goes (format 2 did the same, `tests/groundtruth_page.py:71`); the axis box in the page frame, ordered |
| `hyperlinks` `rect`, `uri` | `hyperlinks` `x0` … `y1`, `uri`, `annotation` | ordered box (L211, L212) |
| `lines` (always empty) | — | |
| — | `annotations`, `timings` (on request) | new tables (5c part 2, 4b.1) |

**Not done, on purpose:** emitting `SegmentedPdfPage` itself (its key names, `l`/`t`/`r`/`b`, `coord_origin`, the
placeholders) would bring docling-core's model back into this project's surface, after 1b.2 removed it, and would
make the CLI's names differ from the API's (§1). A consumer that needs a `SegmentedPdfPage` builds it from the page
JSON with the map above, as Docling's adapter builds it from the tables (L10 Q9). That stays decision C12.

### 2.6 Batch mode (Q146)

The owner's wish: parse or render a whole set of PDFs, as efficiently as possible.

- **Commands**: `text`, `table`, `page`, `geometry`, `render`. Not `images`, `info` or the edits (`append` already
  takes many sources).
- **Inputs**: either two or more PDF files (`docling-pdf text a.pdf b.pdf c.pdf -o out/`; the shell expands `*.pdf`)
  or one or more folders (`docling-pdf render docs/ more/ -o out/`). Files and folders in one command are refused
  (status 20). A folder means its files ending in `.pdf` (any case), with `--recursive` those of its subfolders too,
  taken in path order. No list file (§1.10 leaves out `@argfile`). One input file is the single-file command of §2.1.
- **The input list is complete before anything is written** (rev 4): every folder is walked first. A link to a file
  is followed (it is a file); a link to a folder is not followed, so the walk is finite and has no cycles. The same
  file reached twice (two arguments, overlapping folders, a link; compared by file identity as in §1.7) is refused,
  as is an `-o` folder that is, or is inside, an input folder (status 20).
- **Options** are the command's own and apply to every input: one `--pages`, one `--password`. After a file is loaded,
  the CLI resolves `--pages` against its page count, because the API refuses a whole run if one request names a page
  beyond its document (spec §6.1, `dpdf_run_create`): a file whose selection names a page beyond it, or selects no
  page, fails with `invalid_argument` (the single-file command's category) and is skipped; only valid requests go into
  a run, and no run is made without one. A file the password does not open fails with `password`.
- **Outputs**: files only, so `-o DIR` is required (made if missing). The input tree is mirrored: a folder's file
  `docs/sub/report.pdf` writes under `out/docs/sub/` (the folder argument's last name: `docs` for `docs/`, `./docs` or
  an absolute path ending in `docs`; the current folder's name for `.`), a file argument directly under `out/`; the
  file names are those of one file (`report.txt` for `text`, `report.tsv` or `report.jsonl` for `table` and
  `geometry`, `report.jsonl` for `page`, `report-007.png` for `render`). Two inputs that would write the same output
  path (two file arguments of the same name, two folders of the same name) are refused before anything is written.
  Every output path is checked against the whole input list with §1.7's rule.
- **Results equal the single-file command's, byte for byte** (L236: the route makes no difference); a test checks it.
  The one exception is the measured durations of the `timings` table (`table --kind timings`, `page --kind timings`),
  which differ between any two runs: their rows and steps match, their values may not (Q148).
- **Failures**: a file that fails to load (password, damaged) or fails on a page is reported with its path and
  skipped, or its page left out, as §1.8; the others are written. A failure of the batch itself (a run that cannot
  start, a fatal run, a file that cannot be written or renamed: status 12) **stops the batch**: no new run starts, the
  running one is cancelled and drained, the writers are joined, unfinished temporary files are
  removed, finished files stay. Failures are reported and ranked by input order, then page number, never by arrival;
  the exit status is the first one's category (Q140), chosen after the writers are joined.
- **How it is fast, within the current API** (no library change):
  - one process: the resources are loaded once (worker threads and their caches are still made per run,
    `src/engine/docling_threaded_base.h`, so a run should be large);
  - the pages of many files go into one run, so the parser's worker threads do not idle at the end of a file. A run
    takes requests of several documents and delivers pages as they finish (spec §6.2);
  - a parser refuses a load while its run is running (spec §5), so the CLI uses two parsers in turn, each owned by one
    thread at a time: while one runs a group, a loader thread loads the next group into the other; when the first run
    has delivered its last result, its documents are unloaded and the second run starts as soon as its group is
    loaded (at once when loading kept up, otherwise when it is done);
  - **a group is bounded** by its selected pages (`64 × threads`, §1.7) and by the summed size of its files (a byte
    budget the agent sets from its measurement and documents in `--help`); each `Source` is released after its load.
    A file larger than either bound is a group of its own: it stays loaded on its parser and runs in slices of
    `64 × threads` pages, one run after the other, and is unloaded after its last slice;
  - serializing and writing (TSV, JSON, PNG compression) run on a pool of writer threads, not on the thread that reads
    the run. Writers never wait for page order: each page is serialized as it arrives. For `text`, `table`, `page`
    and `geometry` (one file per input), a per-file assembler appends serialized pages to the file's temporary output
    in page order (a failed page counts as done; the TSV header and the form feeds as in the single-file command),
    keeping the ones that arrived early; the file is renamed when its last page is written, across slices too. For
    `render` each page is its own PNG file, compressed, written to a temporary name and renamed on its own (§1.7). The
    same writer serves the single-file commands;
  - **the output in memory is bounded by runs** (rev 4.1): a run is a group or one slice of an oversized file. A new
    run is admitted only when the writers have finished every page of all runs but the one before it, so queued,
    serializing and reordered pages together never exceed two runs (`2 × 64 × threads` pages), slices of one file
    included;
  - parser threads and writer threads together are budgeted against the machine (the writer count is set from the
    measurement, at most `--threads`);
  - the implementing agent measures the batch against a shell loop over the single-file command on a sample (not the
    corpus), elapsed time and peak memory, and records both in its report.

---

## 3. From the 7.28.0 apps, and what stays separate

### 3.1 The 7.28.0 apps (at `v7.28.0`)

| 7.28.0 | Taken | Not taken, and why |
|---|---|---|
| `parse.exe` (`app/parse.cpp`) | `-i` → the positional; `-p`/`--page-range` → `--pages`; `--password`; `-o`; `--print-cells char\|word\|line\|all` → `table --kind char_cells\|word_cells\|line_cells`; `--export-images` → `images`; the decode switches → the Decode group, under their API names (`page-boundary`, `keep-*`, `create-word/line-cells`, `keep-glyphs`, `max-num-lines/bitmaps`, `do-remove-duplicate-cells` → `--no-remove-duplicate-cells`); `-l` → `--log-level` | `-c`/`--create-config` (config files); `--populate-json`, `--do-sanitization`, `--keep-qpdf-warnings`, `--extract-font-programs` (not exposed by the API, §6.1 *Not exposed*, L70); the deprecated, ignored options; the 7.28.0 JSON output (its shape belonged to the deleted legacy model) |
| `render.exe` (`app/render.cpp`) | `-i`, `-p`, `--password`, `-o`; `--scale`, `--canvas-width/height`, `--render-text`, `--min-stroke-width`, `--draw-text-bbox`, `--draw-text-basepoint`, `--display-widgets`, `--color-widgets`, `--fit-glyph-bbox-to-target`, `--resolve-fonts`, `--font-similarity-cutoff` → the Render group, same names | `-d` (a shell loop; `run_scaling.exe` keeps a directory mode); `-r NAIVE\|BLEND2D` (NAIVE deleted); `--draw-glyph-bbox`, `--draw-char-bbox`, `--draw-word-bbox` (no such render option in the API; adding one is library work, so not for the CLI); `--print-bbox`, `--display-*-on-cli` (stdout dumps of cells: `table`) |
| `page_images.exe` (`app/page_images.cpp`, not built) | `--mode raw\|decoded` → `images --encoded` / the default | — |
| `analyse.exe` (`app/analyse.cpp`) | a list of images per page → `images --list` | the search for images drawn as placeholder boxes and `--export-page-pdf`: developer diagnostics of the old renderer |
| `parse_fonts.exe` (`app/parse_fonts.cpp`) | — | a font-resource check for developers; its functions were deleted (B26, L189) |
| `run_scaling.exe` | — | kept as it is (L10): a benchmark, which includes an internal timing header (`CMakeLists.txt:339-343`) |
| `docling_parse/visualize.py` | the box overlays → `render --draw-text-bbox`, `--display-widgets` | interactive mode, the docling-core page types (deleted in 1b.2) |

### 3.2 What a CLI would make obsolete

None of the scripts now in the repo; the CLI replaces the deleted apps. Two overlap in part and stay:
`scripts/inspect_rendering.py` (its docling-pdf panel is `render --draw-text-bbox`, but it draws pdfium beside it)
and `render_with_docling` in `scripts/check_rendering_regression.py` (it compares against pdfium).

### 3.3 What stays separate, and why

| Tool | Why it is not a CLI command |
|---|---|
| `app/run_scaling.cpp` | a benchmark of thread scaling with internal timing; not a user feature |
| `scripts/benchmarking/*` | compare against other libraries (pdfium, PyMuPDF, pypdf, pdfplumber) with Python tooling (matplotlib, tabulate) |
| `scripts/check_rendering_regression.py`, `scripts/inspect_rendering.py` | compare against pdfium |
| `scripts/check_no_blend2d_assertions.py`, `scripts/generate_stringprep_tables.py` | build and CI checks, code generation |
| `scripts/tools/*` | dataset and documentation publishing |
| `tests/conformance/make_fixtures.py`, the four conformance runners, `tests/cpp/run_memory_on_lines.py`, `tests/update_groundtruth.py` | test harnesses and fixture writers |

---

## 4. Later commands, under the same rule

Not in v1; each is one API call, so each is added when asked, with no new rule: `rotate-page` and `encrypt` (their rows in §2.2, out of
v1 by Q137), `move-page` (`--page-no`,
`--to-page-no`), `set-page-rotation` (`--pages`, `--angle`), `set-page-box` (`--box`, `--bounds`), `scale-page`,
`scale-page-to`, `duplicate-page`, `insert-blank-page`, `overlay-page`, `add-metadata`, `set-xmp-metadata`,
`set-page-layout`, `set-page-mode`, `set-open-destination`, `set-page-label`, `add-named-destination`,
`clear-outline`, `add-table-of-contents`, `update-form-field-values` (`--flatten`), `flatten-annotations`,
`remove-annotations` (`--subtypes`), `remove-form-field`, `add-attachment`, `remove-attachment`, `get-attachment`,
`remove-javascript`, `add-link`. Those over provisional calls (`move-page`, `scale-page-to`, `duplicate-page`, …)
are provisional (§11 *Classes*).

Two need more than a call, and so a decision each when they come up:
- **`add-images`** (images to a PDF): the call takes prepared pictures, decoded by the caller (§11 *Contents pages
  and images*). The CLI can pass JPEG through (`is_jpeg`). A PNG needs a decoder: the bundled Blend2D has one, but
  the SDK does not expose it, and the CLI links only the SDK; another dependency, or an API change, would be needed.
- **`split`**: no such call; it would be one editor per output with `remove-page --keep`, or an empty editor with
  `append` (which drops the document's own data, as C9).

---

## 5. How it is built

- **C++ on the SDK**: `app/docling_pdf_cli.cpp` (plus a few small headers for the selection grammar, the PNG writer,
  the table writers and the output-path checks), linked against `docling_pdf_sdk`, as `run_scaling.exe` is. Option
  parsing with cxxopts and JSON with nlohmann/json, both already dependencies with a system-library switch
  (`CMakeLists.txt:122,124`). cxxopts has no subcommands, so `argv[1]` picks the command; `append`'s source options
  are split by hand (§2.2) before cxxopts reads each part.
- **PNG** from the RGBA8 pixels over zlib: about 80 lines. `libdocling_pdf` links its dependencies privately
  (`CMakeLists.txt:308`), so the CLI links `ZLIB::ZLIB` itself (the system zlib the build already requires,
  `CMakeLists.txt:115`). No new dependency.
- **Resources**: the library looks for `DOCLING_PDF_RESOURCES`, else `pdf_resources` beside the loaded library
  (`src/resources.h:31,98-104`); `--resources-dir` calls `set_resources_dir`. In a wheel that folder is there. The
  native install (`CMakeLists.txt:330-331`) writes the library and the headers but not `pdf_resources`, so an
  installed CLI would find no resources: installing them beside the library is a precondition of the native route of
  C3 (a gap of the install, recorded here, not fixed by this scoping).
- **Rust instead** (C2): the same commands over `rust/docling-pdf` would add clap and a PNG encoder as dependencies and
  cargo to every release route; nothing in the rule changes.
- **Tests**: one pytest module runs the binary on the conformance fixtures (`tests/conformance/`) and compares with
  the Python API on the same file: `text` with `Page.text`, `table` with the table columns (NaN rows included),
  `render` and `images` pixel for pixel with `render()` and `decoded_image()`, `images --encoded` byte for byte,
  `info` with `DocumentInfo`, each edit by page count and the `digest` the conformance rows use. And the refusals: a
  wrong password, a damaged file, a bad selection, an output that is an input (also through a link), `remove-page`
  without a selection, an encrypted input to `append`, a misplaced `append` source option, a per-page failure that
  leaves the other pages written. The batch mode (§2.6): each file's batch output equals its single-file output byte
  for byte, for each of the five commands; files and folders mixed are refused; two inputs that would write one
  output path are refused; a damaged or locked file among good ones is reported and skipped, the others written;
  `--recursive`. Rev 4 adds: a batch over several groups and a file larger than the group bound (sliced), files of
  different lengths under one `--pages` (one beyond a short file), a password that opens some files only, a folder
  link not followed, the same file reached twice, an `-o` inside an input folder, an unwritable output that stops the
  batch and leaves no temporary file, and the `timings` exception (rows equal, values free). Rev 4.1 adds unit tests
  of the shared writer with synthetic pages, no engine: pages delivered late and out of order across slices into a
  slow sink (ordered bytes, the two-run bound held, the batch ends), and a sink that fails after writing has started
  (the batch stops, finished files stay, no temporary file is left). A ctest smoke run of `--version` and `text`.

---

## 6. Cost and agents

| Part | Content | Size |
|---|---|---|
| A1 | shared parts (selection grammar, option groups, output-path checks, error and exit status, TSV/JSON lines writers with NaN, bounded page-order output, password files, Windows arguments) and the reads `info`, `geometry`, `text`, `table`, their tests, `--help` | about 800–1,000 lines of C++, 300 of tests |
| A2 | the reads `page`, `render`, `images`, the PNG writer, the writer pool, the batch mode (§2.6) with its measurement, their tests | about 900–1,100 lines of C++, 300 of tests |
| B | the edits (`append` with its option split, `remove-page`, `remove-encryption`, the encrypted-input refusal), their tests, the README section (experimental, Q143) | about 350–500 lines of C++, 250 of tests |

Three writing agents in a chain on `docling-pdf`, one at a time: A1, A2, B (part A was briefed as one agent in rev 2;
with the batch mode it is split up front, as the host prompt's budget lessons ask). A1 builds the per-file writer
(serialize, assemble in page order, temporary file and rename) that the single-file reads use, so A2's batch and
render reuse it unchanged; A2's tests run the whole read set again, single file and batch. One external review after B.
The Windows build is checked on the Windows VM route already used for the wheels. A read-only probe for Q147 (§7 C3)
may run beside A1; packaging is a separate small part once Q147 is answered.

---

## 7. Decisions

The owner answered them on 2026-12-10/11 (ledger L281); C3 stays open as Q147.

| # | Question | Recommendation | Answer |
|---|---|---|---|
| C1 | The binary's name: `docling-pdf` or `dpdf`? | `docling-pdf`: the project's and the package's name; `dpdf` is the C prefix, which users never type | **Q135**: `docling-pdf` |
| C2 | C++ on the SDK or Rust on the crate? | C++: every dependency is already in the build, it builds where the library builds, and no new toolchain joins the release | **Q136**: C++ |
| C3 | Where it ships: wheels (on `PATH` after `pip install`), the native/system builds (`install(TARGETS)`), or both? | both, each with a precondition. Wheel: the binary goes to the environment's `bin` (the wheel's data `scripts` folder) while the library stays in `site-packages/docling_pdf/`; how the binary finds it on all three platforms (a run path relative to the binary does not know the Python version's folder) needs a probe first. Native: the install must also install `pdf_resources` beside the library (§5) | **Q147, open**: decided after the two probes, before 5d |
| C4 | The v1 edit set | core: `append`, `remove-page` (the owner's fuse, trim, delete). Optional, cheap, but beyond the examples: `rotate-page`, `encrypt`, `remove-encryption`; recommended in, since `remove-encryption` is the way through C11's refusal. `move-page` and `set-page-rotation` go to §4 | **Q137**: `append`, `remove-page`, and `remove-encryption` (Q144); `rotate-page` and `encrypt` later (§4) |
| C5 | Passwords | the `-file` form of each password option, one trailing newline removed (§1.6); no bytes password in v1 | **Q138**: as recommended |
| C6 | Image files: PNG only, or JPEG too (libjpeg is in the build)? | PNG only in v1: lossless, keeps alpha | **Q139**: PNG only |
| C7 | Exit status: the `dpdf_status` number, or a small fixed set (0, 1, 2)? | the status number: one meaning per number, already documented in the header | **Q140**: the status number; a batch exits with the first failed file's |
| C8 | Table files: TSV and JSON lines, or one of them? | both: TSV for shells and spreadsheets, JSON lines for exact text | **Q141**: both |
| C9 | `append`: edit `IN` (keeps its document data) or start empty and append every file (all inputs alike)? | edit `IN` | **Q142**: edit `IN` in memory; no input is modified unless asked, `--in-place` stays |
| C10 | Stability: what does the CLI promise? | what the spec promises (§1.6): commands over core calls and their options are stable from ABI 1; commands over provisional calls are provisional; output columns and `info` keys grow by addition only (no column or key removed, renamed, retyped or changed in meaning), so a script reading by name keeps working. Say so in `--help` and the README | **Q143**: no promise in v1; the CLI is marked experimental in `--help` and the README |
| C11 | An edit of an encrypted input: refuse (decrypt and re-encrypt explicitly), or write it unencrypted with a warning, or re-encrypt with the input's password (not possible through the API without the owner's details)? | refuse, except `encrypt` and `remove-encryption` (§2.2) | **Q144**: refuse; `remove-encryption` is in v1 as the way through |
| C12 | The page JSON (§2.5): row objects with the API's names (as recommended), columns per kind (format 2's layout: smaller, but harder to read), or `SegmentedPdfPage`'s own keys? | row objects with the API's names; the old-name map goes into `--help` and the README, so a `SegmentedPdfPage` reader can convert | **Q145**: as recommended |

Q146 (the batch mode, §2.6) is the owner's own addition, not one of C1–C12.
