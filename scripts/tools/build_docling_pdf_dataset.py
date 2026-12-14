#!/usr/bin/env python3
"""Build the local folder of the docling-pdf regression dataset (step 5a.2, L138, L142, L143).

Run with:
    uv run --no-sync python scripts/tools/build_docling_pdf_dataset.py --source DIR [--target DIR]

From a download of the docling-parse dataset at SOURCE_REVISION (`--source`, the old format;
since L347 the tests' pin is the format-2 revision this script built) it writes into a new,
empty folder (default .references/docling-pdf-dataset, git-ignored):

- every parser reference `<doc>.page_no_<n>.py.json.gz`, converted to the format-2 record
  `<doc>.page_no_<n>.page.json.gz` (tests/groundtruth_page.py `convert_page`), all of them,
  not only the selected pages (L143 (1));
- a byte-for-byte copy of the PDFs (`regression/`), the render references
  (`groundtruth/render/`) and the textline exports (L143 (4)), each checked by hash;
- `manifest.json`: every written file with its SHA-256, size and source file, the source
  revision, the files the converter refused with their problems, and the counts of absent
  strings mapped to "" (L143 (3)), and every widget or link box it ordered (L272).

Widget and link boxes are ordered (`x0 <= x1`, `y0 <= y1`) as docling-pdf reports them
(L211, L212, L272); only the order of a box's numbers changes, and each such box is listed.

Every source file is checked against the pinned revision through the Hugging Face download
metadata (`.cache/huggingface/download/<path>.metadata`: the commit, then the LFS SHA-256 or
the git blob SHA-1). It reads no docling-core. Nothing is deleted, committed or pushed; a
refused file is listed, not worked around.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from tests import (  # noqa: E402
    groundtruth_io,
    groundtruth_page as gp,
)
from tests.constants import HF_DATASET_REPO_ID  # noqa: E402
from tests.regression_page_selection import REGRESSION_PAGE_SELECTION  # noqa: E402

# the last revision in the old format, which the published format-2 revision was built from
SOURCE_REVISION = "f6556eca7f357ef6057b33732c75287867bb500b"
MIN_FREE_BYTES = 20 * 1024**3
OLD_SUFFIX = ".py.json.gz"
TEXTLINE_SUFFIXES = tuple(f".py.json.{u}.txt" for u in ("char", "word", "line"))


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def source_check(source: Path, relative: str, data: bytes) -> str | None:
    """None when the file is the pinned revision's, else the reason it is not."""
    meta = source / ".cache/huggingface/download" / f"{relative}.metadata"
    if not meta.is_file():
        return "no download metadata"
    commit, etag = meta.read_text().split("\n")[:2]
    if commit != SOURCE_REVISION:
        return f"downloaded at {commit}"
    blob = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
    if etag not in (sha256(data), blob):
        return f"content differs from the revision (etag {etag})"
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--source", type=Path, default=ROOT / "tests/data")
    parser.add_argument(
        "--target", type=Path, default=ROOT / ".references/docling-pdf-dataset"
    )
    args = parser.parse_args()
    source, target = args.source.resolve(), args.target.resolve()
    assert groundtruth_io.COMPRESS_ON_WRITE, "run with DOCLING_PDF_GT_FORMAT=gz"
    if target.exists() and any(target.iterdir()):
        sys.exit(f"{target} is not empty")
    if (source / ".hf_revision").read_text().strip() != SOURCE_REVISION:
        sys.exit(f"{source} is not at {SOURCE_REVISION}")

    parser_dir = source / "groundtruth/parser"
    copies = sorted(
        [
            *(source / "regression").glob("*.pdf"),
            *(p for p in (source / "groundtruth/render").rglob("*") if p.is_file()),
            *(p for p in parser_dir.iterdir() if p.name.endswith(TEXTLINE_SUFFIXES)),
        ]
    )
    old_files = sorted(p for p in parser_dir.iterdir() if p.name.endswith(OLD_SUFFIX))
    others = sorted(
        p.name
        for p in parser_dir.iterdir()
        if not p.name.endswith((OLD_SUFFIX, *TEXTLINE_SUFFIXES))
    )
    needed = sum(p.stat().st_size for p in copies) + sum(
        p.stat().st_size for p in old_files
    )
    target.mkdir(parents=True, exist_ok=True)
    free = shutil.disk_usage(target).free
    if free - needed < MIN_FREE_BYTES:
        sys.exit(f"would leave {(free - needed) / 1024**3:.1f} GB free (< 20 GB)")

    files, not_at_revision = [], {}
    for path in copies:
        relative = path.relative_to(source).as_posix()
        data = path.read_bytes()
        if problem := source_check(source, relative, data):
            not_at_revision[relative] = problem
        out = target / relative
        out.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, out)
        digest = sha256(data)
        copied = sha256(out.read_bytes())
        assert copied == digest, f"{out}: copy differs from {path}"
        files.append(
            {
                "path": relative,
                "sha256": copied,
                "size": out.stat().st_size,
                "from": relative,
                "from_sha256": digest,
                "kind": "copy",
            }
        )

    refused: dict[str, list[str]] = {}
    mapped: Counter = Counter()
    mapped_files: Counter = Counter()
    ordered: list[dict] = []
    for path in old_files:
        relative = path.relative_to(source).as_posix()
        data = path.read_bytes()
        if problem := source_check(source, relative, data):
            not_at_revision[relative] = problem
        try:
            record, counts = gp.convert_page(groundtruth_io.load_groundtruth_json(path))
        except gp.ConversionError as error:
            refused[relative] = error.problems
            continue
        doc, page_no = path.name[: -len(OLD_SUFFIX)].split(".page_no_")
        for change in gp.order_annotation_boxes(record):
            ordered.append(
                {"from": relative, "pdf": doc, "page": int(page_no)} | change
            )
        mapped.update(counts)
        mapped_files.update(counts.keys())
        name = path.name[: -len(OLD_SUFFIX)] + gp.RECORD_SUFFIX
        out = groundtruth_io.dump_groundtruth_json(
            target / "groundtruth/parser" / name, record
        )
        files.append(
            {
                "path": out.relative_to(target).as_posix(),
                "sha256": sha256(out.read_bytes()),
                "size": out.stat().st_size,
                "from": relative,
                "from_sha256": sha256(data),
                "kind": "converted",
            }
        )

    pages = [p.name[: -len(OLD_SUFFIX)].split(".page_no_") for p in old_files]
    outside = sorted(
        f"{doc}.page_no_{n}"
        for doc, n in pages
        if doc in REGRESSION_PAGE_SELECTION
        and int(n) not in REGRESSION_PAGE_SELECTION[doc]
    )
    head = subprocess.run(
        ["git", "-C", str(ROOT), "rev-parse", "HEAD"], capture_output=True, text=True
    ).stdout.strip()
    dirty = bool(
        subprocess.run(
            ["git", "-C", str(ROOT), "status", "--porcelain", "--", "tests", "scripts"],
            capture_output=True,
            text=True,
        ).stdout.strip()
    )
    sizes: Counter = Counter()
    for f in files:
        sizes[f"{f['kind']}:{f['path'].split('/')[0]}"] += f["size"]
    manifest = {
        "source": {"repo_id": HF_DATASET_REPO_ID, "revision": SOURCE_REVISION},
        "built_by": {"script": "scripts/tools/build_docling_pdf_dataset.py"}
        | {"commit": head, "dirty": dirty},
        "counts": {
            "copied": sum(f["kind"] == "copy" for f in files),
            "converted": sum(f["kind"] == "converted" for f in files),
            "refused": len(refused),
            "ordered_annotation_boxes": len(ordered),
            "old_references": len(old_files),
        },
        "bytes": dict(sorted(sizes.items())) | {"total": sum(sizes.values())},
        "mapped_to_empty": {"values": dict(mapped), "files": dict(mapped_files)},
        "ordered_annotation_boxes": ordered,
        "refused": refused,
        "not_at_revision": not_at_revision,
        "other_parser_files_not_copied": others,
        "references_outside_page_selection": outside,
        "files": files,
    }
    (target / "manifest.json").write_text(json.dumps(manifest, indent=1) + "\n")
    print(json.dumps({k: manifest[k] for k in ("counts", "bytes", "mapped_to_empty")}))
    print(
        f"refused {len(refused)}, not at the revision {len(not_at_revision)}, "
        f"outside the selection {len(outside)}, other files {len(others)}"
    )
    # the manifest stays as the diagnostic; tests refuse it (ensure_docling_pdf_dataset)
    return 1 if refused or not_at_revision else 0


if __name__ == "__main__":
    sys.exit(main())
