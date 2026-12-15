> The experimental `docling-pdf` command is not included yet. It is added later, together with the release packages. This page describes it ahead of that.

# Command line

<!-- not-final: cli | the whole page: the command line is experimental; recheck every command, option, output name and message when it is declared stable (1.0) -->

!!! warning "Experimental"
    The `docling-pdf` command is experimental. Its commands, options and output names may change in any 0.x
    release. Scripts that must keep working should use one of the language bindings.

`docling-pdf` runs the library from the shell. Each command is a call or object of the
[API](../api/spec.md), each option names the parameter it sets, and each value is the name of an enum member.
`docling-pdf <command> --help` lists a command's options with the API name each one sets.

## Getting the command

<!-- not-final: packaging | how the command is installed: recheck with the packaging step and each release's artifacts -->

`pip install docling-pdf` puts `docling-pdf` on `PATH`. The package starts the binary `docling_pdf/docling-pdf`
inside it, which can also be called directly to skip the Python start.

Each GitHub release also carries the native install as an archive per platform,
`docling-pdf-<version>-<platform>.tar.xz` (`linux-x86_64`, `linux-aarch64`, `macos-arm64`) or `.zip`
(`windows-x64`, `windows-arm64`), with the command in `bin/`; it runs from wherever the archive is unpacked.

A native build from a checkout installs it too ([installation](../getting_started/installation.md)):

```sh
cmake -B build -DDOCLING_PDF_BUILD_PYTHON=OFF
cmake --build build --config Release
cmake --install build --config Release --prefix "$PREFIX"
```

This gives `$PREFIX/bin/docling-pdf`, with the library in `$PREFIX/lib` (on Windows in `bin`) and its
`pdf_resources` folder in `$PREFIX/share/docling-pdf`.

The examples below run on a three-page paper copied to `report.pdf`, and on a few small files in a folder `pdfs/`.
Pages are numbered from 1 everywhere: `--pages 1,3-5,9-` selects pages 1, 3 to 5, and 9 to the end.

## Text and tables

`text` writes each page's text to stdout, pages separated by a form feed:

```console
$ docling-pdf text report.pdf --pages 2 | head -3
Next, take each of these sections, and organize it on yet
finer scale. Concentrate on organizing the data. Construct fig-
ures, tables, and schemes to present the data as clearly and
$ docling-pdf text report.pdf --mode layout -o report.txt
```

The second command writes to a file, in layout mode, which keeps columns and indentation
([text modes](../concepts/text.md#plain-and-layout-text)).

`table` writes one page table by its field names, with a `page_number` column first. `--kind` picks the table
(`char_cells`, `word_cells`, `line_cells`, `shapes`, `images`, `widgets`, `hyperlinks`, `annotations`,
`timings`), `--fields` keeps some fields, and `--file-type jsonl` writes JSON lines instead of tab-separated
values:

```console
$ docling-pdf table report.pdf --pages 2 --kind word_cells --fields text,x0,y0,x1,y1 | head -4
page_number	text	x0	y0	x1	y1
2	Next,	58.1102	707.9755605	79.30653319999999	715.641747
2	take	83.33778167999999	709.3743033000001	100.23925717999998	715.8659045
2	each	104.31354389999998	709.3743033000001	122.23717759999997	715.8659045
$ docling-pdf table report.pdf --pages 2 --kind line_cells --fields text,x0,y0 --file-type jsonl | head -2
{"page_number":2,"text":"Next, take each of these sections, and organize it on yet","x0":58.1102,"y0":707.3658521}
{"page_number":2,"text":"finer scale. Concentrate on organizing the data. Construct fig-","x0":49.60656108,"y0":695.6307586600001}
```

The field names are the API's ([the page tables](../concepts/documents-and-pages.md#cells)); the spec lists every
field of every table ([§8](../api/spec.md#8-tables-and-columns)).

`page` writes a page's geometry and every table as one JSON line per page, `geometry` writes the page boxes as a
table, and `info` writes the document as one JSON object:

```console
$ docling-pdf page report.pdf | jq -c '{page_number, words: (.word_cells | length)}'
{"page_number":1,"words":775}
{"page_number":2,"words":813}
{"page_number":3,"words":582}
$ docling-pdf geometry report.pdf | cut -f1-5
page_number	width	height	rotation	user_unit
1	595	794	0	1
2	595	794	0	1
3	595	794	0	1
$ docling-pdf info report.pdf --fields page_count,pdf_version
{"page_count":3,"pdf_version":"1.3"}
```

These commands write to stdout without `-o`, or with `-o -`, so they pipe:

```console
$ docling-pdf table report.pdf --kind line_cells --file-type jsonl -o - | jq -r .text | head -2
Whitesides' Group: Writing a Paper**
By George M. Whitesides*
```

The decode options of a request are options too: `--no-remove-duplicate-cells` keeps text that is drawn twice,
`--page-boundary media` measures pages on the media box, and so on (`docling-pdf text --help` lists them).

## Rendering and images

`render` writes one RGBA PNG file per page. `images` writes each image of a page as a PNG file, or lists them
with `--list`:

```console
$ docling-pdf render report.pdf --scale 2 -o pages/
$ ls pages
report-1.png
report-2.png
report-3.png
$ docling-pdf images report.pdf --list | cut -f1-7
page_number	index	name	format	color_model	width	height
1	0	/Im1	ccitt	bilevel	414	112
2	0	/Im1	ccitt	bilevel	414	112
3	0	/Im1	ccitt	bilevel	414	112
$ docling-pdf images report.pdf -o images/
$ ls images
report-1-0.png
report-2-0.png
report-3-0.png
```

`render` and `images` (without `--list`) write files, so they need `-o DIR`, which is made if it is missing.
`images --encoded` writes the encoded image bytes instead, with the extension of their format. They are not always
the bytes the PDF stores ([images in a page](../concepts/rendering.md#images-in-a-page)).

## Many files

`text`, `table`, `page`, `geometry` and `render` take several files, or folders (with `--recursive`, their
sub-folders too). They write one output per input under `-o DIR`, which mirrors the input folders; a file
argument lands directly in `DIR`. Each file's output is the one the single-file command writes. A file that fails,
or a sub-folder that cannot be read, is reported with its path and skipped.

```console
$ docling-pdf text pdfs --recursive -o out/
$ find out -type f | sort
out/pdfs/2024/c.txt
out/pdfs/a.txt
out/pdfs/b.txt
$ docling-pdf table report.pdf pdfs/a.pdf --kind line_cells -o tables/
$ ls tables
a.tsv
report.tsv
```

## Edits

An edit writes `-o OUT` and never an input; only `--in-place` replaces the input. `append` and `remove-page`
refuse an encrypted input: run `remove-encryption` first.

```console
$ docling-pdf append report.pdf pdfs/a.pdf pdfs/b.pdf --pages 1 -o combined.pdf
$ docling-pdf info combined.pdf --fields page_count
{"page_count":9}
$ docling-pdf remove-page combined.pdf --pages 2 -o trimmed.pdf
$ docling-pdf info trimmed.pdf --fields page_count
{"page_count":8}
$ docling-pdf remove-page combined.pdf --pages 1 --in-place
$ docling-pdf append report.pdf pdfs/a.pdf -o report.pdf; echo $?
docling-pdf: invalid_argument: the output report.pdf is the input report.pdf (only an edit's --in-place may replace its input)
20
```

The first command writes `report.pdf` (3 pages), `a.pdf` (5 pages), then page 1 of `b.pdf`. `--pages` of `append`
selects pages of the last input. `remove-page --keep 1-2` keeps pages 1 and 2 and removes the others.

## Passwords

`--password TEXT` or `--password-file PATH` opens an encrypted input. A password file is read as bytes, less one
trailing newline. Here `locked.pdf` is a one-page file with the user password `secret`, and `pw.txt` holds that
password:

```console
$ docling-pdf text locked.pdf; echo $?
docling-pdf: password: invalid password
1
$ docling-pdf text locked.pdf --password secret
P1
$ docling-pdf remove-encryption locked.pdf --password-file pw.txt -o open.pdf
$ docling-pdf text open.pdf
P1
```

`text` ends the last page without a newline, so the shell prompt follows `P1` directly.

## Help, exit status and log lines

`docling-pdf --help` lists the commands, and `docling-pdf <command> --help` lists a command's options:

```console
$ docling-pdf --version
docling-pdf 0.1.0 (ABI 0)
```

<!-- not-final: versioning | the --version output; recheck at every release -->

The exit status is the [status code](../concepts/threads-errors-memory.md#status-codes) of the failure: 0 for
success, 1 password, 2 damaged, 3 unsupported, 4 input or output, 5 unknown, 6 over a limit, 10 invalid edit,
11 stale handle, 12 write, 20 invalid argument (also a wrong option), 21 missing content, 22 closed. With several
inputs it is the first skipped sub-folder's, else the first failed file's.

```console
$ docling-pdf text missing.pdf; echo $?
docling-pdf: io: could not open file: missing.pdf
4
$ docling-pdf text report.pdf --mode fancy; echo $?
docling-pdf: invalid_argument: --mode fancy: not one of layout|plain
20
$ docling-pdf text report.pdf --pages 9; echo $?
docling-pdf: invalid_argument: page 9 is beyond the document's 3 pages
20
```

By default `--log-level` is `fatal`, so a failure prints only the command's one-line message on stderr.
`--log-level error`, `warning` or `info` show the library's own log lines too.
