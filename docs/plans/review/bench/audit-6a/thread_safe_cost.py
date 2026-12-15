"""Share of the per-page 'thread-safe' step (one-page QPDF copy + reopening it: make_page_decoder_s) in the
7.28.0 threaded parser's per-page time; the step is the same code at HEAD (document.h get_thread_safe_page_buffer
unchanged apart from the removed non-thread-safe caller). Usage: thread_safe_cost.py <pdf-dir> <docs.txt> <threads>"""
import sys, json
from pathlib import Path
from docling_parse.pdf_parser import DoclingThreadedPdfParser, ThreadedPdfParserConfig
pdf_dir, docs, threads = sys.argv[1], sys.argv[2], int(sys.argv[3])
tot = {"make_page_decoder_s": 0.0, "decode_page_s": 0.0, "total_s": 0.0}; pages = 0; single = 0
for name in [l.strip() for l in open(docs) if l.strip()]:
    p = DoclingThreadedPdfParser(ThreadedPdfParserConfig(loglevel="fatal", threads=threads))
    k = p.load(str(Path(pdf_dir) / name))
    n = p.page_count(k) if hasattr(p, "page_count") else None
    for r in p.iterate_results():
        if not r.success: continue
        pages += 1; single += (n == 1)
        for f in tot: tot[f] += getattr(r.timings, f)
    p.unload(k)
print(json.dumps({"threads": threads, "pages": pages, "pages_of_one_page_docs": single,
                  **{f: round(v, 3) for f, v in tot.items()},
                  "make_page_decoder_share_of_total": round(tot["make_page_decoder_s"] / tot["total_s"], 4)}))
