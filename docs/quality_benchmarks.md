# Quality Benchmarks

The quality benchmarks compare `docling-pdf` with PDFium (through `pypdfium2`) on
every page of a pinned dataset. BO20 has 20 PDFs and 496 pages. The histograms
show how closely the two implementations agree page by page. The BO767 results
(767 PDFs, 54,730 pages) are legacy results from `docling-parse` 7.28.0 until
they are re-measured on `docling-pdf`.

PDFium is the reference because it is an independent, widely deployed
implementation of the same specification, not because it is correct by
definition. A difference is a question to investigate, not automatically a bug in
`docling-pdf`.

## How quality is measured

### Rendering

Both renderers rasterize the same page at 2× (144 dpi) against a white
background. If the image sizes differ, the `docling-pdf` image is resized to the
PDFium size before the pixels are compared, and the size mismatch is counted
separately.

- **Normalized pixel delta** takes the largest absolute difference among the red,
  green and blue channels at each pixel, averages it over the page and divides by
  255. 0 means the images match at the comparison size; the maximum is 1.
- **Mean absolute error** averages the absolute differences over all pixels and
  channels on the 0–255 scale.

Lower values mean closer agreement with PDFium.

### Text extraction

`PdfEditor` extracts plain text and fixed-width layout text. The PDFium reference
uses its page text for plain mode and rebuilds the layout from glyph positions for
layout mode.

Both text histograms show **token F1** per page: the agreement between the sets of
unique whitespace-delimited tokens after Unicode NFC normalization. 1 means the
sets match (also when both are empty); 0 means they share no token. The detailed
report also shows **position F1** for layout text, which matches tokens by their
starting row and column as well as their text.

## BO20

### Rendering

![BO20 page distribution of normalized pixel delta](./quality_benchmarks/bo20/histogram_normalized_delta.png)

![BO20 page distribution of mean absolute error](./quality_benchmarks/bo20/histogram_mean_abs_error.png)

### Text extraction

![BO20 page distribution of plain text token F1](./quality_benchmarks/bo20/text-pypdfium2-plain-f1.png)

![BO20 page distribution of layout text token F1](./quality_benchmarks/bo20/text-pypdfium2-layout-f1.png)

## BO767

> **Legacy results from docling-parse.** These BO767 results were measured on
> `docling-parse` 7.28.0 before the port to `docling-pdf` and have not been
> re-measured on `docling-pdf` yet.

### Rendering

![BO767 page distribution of normalized pixel delta (docling-parse 7.28.0)](./quality_benchmarks/bo767/histogram_normalized_delta.png)

![BO767 page distribution of mean absolute error (docling-parse 7.28.0)](./quality_benchmarks/bo767/histogram_mean_abs_error.png)

### Text extraction

![BO767 page distribution of plain text token F1 (docling-parse 7.28.0)](./quality_benchmarks/bo767/text-pypdfium2-plain-f1.png)

![BO767 page distribution of layout text token F1 (docling-parse 7.28.0)](./quality_benchmarks/bo767/text-pypdfium2-layout-f1.png)

## Reproduce the results

From the repository root, run both phases with PDFium as the reference. Choose a
new directory for `--output-dir`.

```sh
./scripts/benchmarking/refresh_quality_benchmarks.sh \
  --dataset bo20 --mode=both --scale 2 --text-backends pypdfium2 \
  --output-dir ./scratch-quality-bo20
```

The directory holds a `report.md`, per-page CSVs and a `publication/` folder with
the documentation assets. The detailed report records the dataset revision, the
source commit and the package versions. Publish a completed run without rendering
or extracting text again:

```sh
./scripts/benchmarking/refresh_quality_benchmarks.sh \
  --from-run ./scratch-quality-bo20 --update-docs
```

Omit `--update-docs` to preview the publication. See
[the benchmarking guide](https://github.com/docling-project/docling-pdf/blob/main/scripts/benchmarking/README.md#quality-benchmarking)
for more options.

## Detailed reports

<!-- quality-benchmark-results -->

[Latest bo20 quality benchmark results](./quality_benchmarks/bo20/index.md)

[Latest bo767 quality benchmark results](./quality_benchmarks/bo767/index.md) (legacy results from `docling-parse` 7.28.0)
