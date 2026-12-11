# Step 5c part 1: B57, what `release_native_memory_every_n_pages` gains on Linux

A measurement (scoping §3.7, ledger B57, L184 (3), L195 (1)); no code change. Measured on the branch tip `2f779e3`
(the public parser option exists since `29c8cd0`).

## Setup

- **Container:** `quay.io/centos/centos:stream10`, `linux/arm64`, Rancher Desktop, `--memory 8g --cpus 6`,
  named `step5c1-b57` (removed at the end). glibc 2.39-148.el10 (its allocator; the option calls `malloc_trim(0)`),
  GCC 14.4.1, CMake 3.31.8, CPython 3.12.16, nanobind 3.1.0, setuptools 84.2.1.
- **Build:** a `git archive` copy of `2f779e3` copied into the container (no mount of the repo); the `checks.yml`
  RHEL 10 recipe (`dnf` packages, CRB, EPEL), `pip wheel --no-build-isolation --no-deps` with `USE_SYSTEM_DEPS=ON`
  and `DOCLING_PDF_SYSTEM_UTF8PROC=OFF` (see "Found" below). System qpdf 11.8.0, libjpeg-turbo, openjpeg2, lcms2 and
  FreeType are linked (checked with `ldd`); utf8proc is the bundled v2.11.3.
- **Documents:** the four longest bo767 documents, copied into the container: `1593260.pdf` (2,227 pages),
  `1781090.pdf` (1,537), `2216123.pdf` (1,120), `2048697.pdf` (1,026).

## Method

The driver (appendix) runs one fresh process per (document, n, mode, repetition): `Parser(threads=4,
max_pending_results=32, release_native_memory_every_n_pages=n)`, one `load`, one `PageRequest.all`, each page
closed after its word and line cells are read (and, in render mode, its image). n ∈ {0 (default), 128 (Docling's
settings replay), 16}. Two modes:

- **parse:** Docling's content options (`keep_char_cells=False`, as `review/bench/audit-runtime/perf_client.py`).
- **render:** Docling's default path: the same plus `renderable=True, eager=RenderConfig(scale=1.0)`; the eager
  image is read with `page.render(RenderConfig(scale=1.0))`.

Metrics: peak resident size (`ru_maxrss`), `VmRSS` from `/proc/self/status` every 64 pages, at the end of the run
and after `unload`, and wall time from `load` to the last page. 3 repetitions, n interleaved within each repetition.
Every value below is the median of 3 (peak also min–max). The matrix (72 runs) took about 7 minutes.

**Same pages:** a separate run (one repetition, n = 0 twice, 128, 16) stores a SHA-256 per page over the word and
line cell texts and all eight corner columns, plus the RGBA pixels in render mode, and combines them in page order.
The digest is the same for every n in each (document, mode) pair (8 of 8), and no page has an error. (The first
matrix hashed pages in arrival order, which changes from run to run with 4 threads, so its digests are not used.)

## Results

| Document | Pages | Mode | n | Peak RSS MiB (median, min-max) | RSS end | RSS after unload | Wall s (median) |
|---|---:|---|---:|---|---:|---:|---:|
| 1593260.pdf | 2,227 | parse | 0 | 304 (300-305) | 287 | 218 | 7.12 |
| 1593260.pdf | 2,227 | parse | 128 | 305 (302-307) | 262 | 194 | 7.28 |
| 1593260.pdf | 2,227 | parse | 16 | 302 (299-304) | 253 | 184 | 7.42 |
| 1593260.pdf | 2,227 | render | 0 | 340 (334-343) | 317 | 249 | 9.09 |
| 1593260.pdf | 2,227 | render | 128 | 341 (339-342) | 307 | 234 | 9.15 |
| 1593260.pdf | 2,227 | render | 16 | 330 (327-342) | 276 | 199 | 9.29 |
| 1781090.pdf | 1,537 | parse | 0 | 463 (463-465) | 438 | 366 | 5.95 |
| 1781090.pdf | 1,537 | parse | 128 | 462 (461-469) | 414 | 351 | 5.98 |
| 1781090.pdf | 1,537 | parse | 16 | 468 (464-470) | 415 | 352 | 6.12 |
| 1781090.pdf | 1,537 | render | 0 | 511 (510-513) | 472 | 409 | 7.56 |
| 1781090.pdf | 1,537 | render | 128 | 514 (513-515) | 438 | 375 | 7.59 |
| 1781090.pdf | 1,537 | render | 16 | 509 (507-509) | 436 | 372 | 7.87 |
| 2048697.pdf | 1,026 | parse | 0 | 263 (261-264) | 256 | 123 | 1.03 |
| 2048697.pdf | 1,026 | parse | 128 | 258 (256-259) | 219 | 86 | 1.03 |
| 2048697.pdf | 1,026 | parse | 16 | 260 (258-262) | 221 | 88 | 1.04 |
| 2048697.pdf | 1,026 | render | 0 | 537 (499-539) | 445 | 312 | 5.87 |
| 2048697.pdf | 1,026 | render | 128 | 503 (483-510) | 348 | 216 | 5.86 |
| 2048697.pdf | 1,026 | render | 16 | 488 (478-491) | 357 | 224 | 5.84 |
| 2216123.pdf | 1,120 | parse | 0 | 1287 (1227-1291) | 786 | 624 | 7.07 |
| 2216123.pdf | 1,120 | parse | 128 | 1168 (1155-1174) | 530 | 368 | 7.02 |
| 2216123.pdf | 1,120 | parse | 16 | 1106 (1063-1117) | 276 | 114 | 7.15 |
| 2216123.pdf | 1,120 | render | 0 | 2276 (2269-2277) | 1684 | 1522 | 12.14 |
| 2216123.pdf | 1,120 | render | 128 | 2107 (2073-2131) | 592 | 431 | 11.96 |
| 2216123.pdf | 1,120 | render | 16 | 1922 (1903-1950) | 349 | 187 | 12.11 |

Resident size (MiB) of `2216123.pdf`, every 64 pages (first repetition):

| Mode | n | 64 … 1,088 pages |
|---|---:|---|
| parse | 0 | 575, 632, 886, 953, 1074, 982, 899, 905, 909, 911, 917, 923, 931, 941, 954, 1076, 870 |
| parse | 128 | 569, 496, 956, 817, 992, 820, 665, 643, 632, 613, 666, 622, 682, 766, 785, 615, 619 |
| parse | 16 | 397, 485, 758, 783, 976, 531, 555, 537, 548, 562, 583, 593, 612, 725, 707, 397, 278 |
| render | 0 | 2003, 1869, 2119, 2277, 1889, 1899, 1957, 1960, 1960, 1786, 1786, 1786, 1786, 1786, 1786, 1786, 1786 |
| render | 128 | 1536, 1344, 2032, 1747, 839, 827, 948, 932, 996, 956, 829, 793, 514, 572, 925, 897, 594 |
| render | 16 | 1264, 597, 1039, 661, 657, 683, 722, 896, 800, 819, 433, 389, 394, 538, 644, 441, 384 |

## Reading

- **The gain depends on the document.** Only `2216123.pdf` (170 MB for 1,120 pages, the heaviest of the four)
  retains much memory between pages. There, n = 128 lowers the peak by 7–9 % and n = 16 by 14–16 %; the
  resident size at the end of the run falls from 1,684 to 592 (128) and 349 MiB (16) in render mode, and from 786
  to 530 and 276 MiB in parse mode. Without the option the process keeps about 1.5 GiB after `unload` in render
  mode; with n = 16, 187 MiB.
- On `2048697.pdf` in render mode the peak falls 6 % (128) and 9 % (16). On the other two documents the peak
  does not change (within ±2 %, the spread of the repetitions); the end size is 3–13 % lower.
- **Cost:** wall time changes by at most +2 % at n = 128 and about +4 % at most at n = 16 (`1593260.pdf` parse,
  `1781090.pdf` render); on `2216123.pdf` there is no measurable cost.
- **The pages are the same** for every n (digests above).
- The default stays 0 (L195 (1)); this report does not change it.

**Spec sentence (for "what the option gains"):** On Linux (glibc), the option returns memory that the allocator
keeps after pages are freed. On a long, heavy document it lowered the peak resident size by 7–16 % and the
memory still held at the end of the run by a third to four fifths (n = 128 to 16), and after `unload` by up to
nine tenths; on the other long documents
measured it changed the peak by less than 10 %. It costs at most a few percent of wall time and never changes
the pages.

## Found (not fixed)

- **Pre-existing (packaging, not introduced):** on current CentOS Stream 10, `utf8proc-devel` 2.7.0-9.el10 ships a
  `libutf8proc.pc` that says `Version: 2.5.0`, so `cmake/extlib_utf8proc.cmake` (`libutf8proc>=2.7.0`) fails at
  configure with `USE_SYSTEM_DEPS=ON`; the `checks.yml` RHEL 10 job would fail the same way on this image. Worked
  around here with `DOCLING_PDF_SYSTEM_UTF8PROC=OFF`. For the Post-v1 backlog or the packaging step: check the
  installed library's version another way, or report it to the package.

## Appendix: the driver

Kept here rather than under `review/bench/` so that this step adds one file only. Run as
`python b57.py <pdf> <n> parse|render`; it prints one JSON line.

```python
"""B57: one parser run per process; prints one JSON line. Usage: b57.py PDF N MODE (parse|render)."""

import hashlib
import json
import resource
import sys
import time

import docling_pdf as dp


def rss_mib():
    with open("/proc/self/status") as f:
        for line in f:
            if line.startswith("VmRSS:"):
                return int(line.split()[1]) // 1024
    return -1


def main():
    pdf, n, mode = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    kw = dict(keep_char_cells=False)  # Docling's content options (as audit-runtime perf_client.py)
    rc = dp.RenderConfig(scale=1.0)
    if mode == "render":
        kw.update(renderable=True, eager=rc)
    digests = {}  # page -> sha256; pages arrive out of order with threads > 1
    curve, pages, errors = [], 0, 0
    rss0 = rss_mib()
    t0 = time.perf_counter()
    with dp.Parser(threads=4, max_pending_results=32, release_native_memory_every_n_pages=n) as p:
        doc = p.load(dp.Source.from_file(pdf))
        with p.run([dp.PageRequest.all(doc, **kw)]) as run:
            for r in run:
                pages += 1
                if not r:
                    errors += 1
                    digests[r.page_number] = "err"
                else:
                    with r.page as page:
                        h = hashlib.sha256()
                        for kind in (dp.CellKind.word_cells, dp.CellKind.line_cells):
                            t = page.cells(kind)
                            h.update("\x00".join(t.text()).encode())
                            for col in (t.r_x0, t.r_y0, t.r_x1, t.r_y1, t.r_x2, t.r_y2, t.r_x3, t.r_y3):
                                h.update(bytes(col))
                        if mode == "render":
                            h.update(bytes(page.render(rc).pixels))
                        digests[page.number] = h.hexdigest()
                if pages % 64 == 0:
                    curve.append(rss_mib())
        wall = time.perf_counter() - t0
        rss_end = rss_mib()
        p.unload(doc)
        rss_unload = rss_mib()
    print(json.dumps(dict(
        pdf=pdf.rsplit("/", 1)[-1], n=n, mode=mode, pages=pages, errors=errors, wall_s=round(wall, 2),
        rss_start_mib=rss0, peak_mib=resource.getrusage(resource.RUSAGE_SELF).ru_maxrss // 1024,
        rss_end_mib=rss_end, rss_unload_mib=rss_unload, curve_mib=curve,
        digest=hashlib.sha256("".join(digests[k] for k in sorted(digests)).encode()).hexdigest()[:16])), flush=True)


if __name__ == "__main__":
    main()
```
