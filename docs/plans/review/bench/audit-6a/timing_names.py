"""Timing names on one page: HEAD page.timings() rows; 7.28.0 Timings.data names and the raw_data names with
more than one occurrence. Usage: timing_names.py <old|new> <pdf> <page>"""
import sys
mode, path, pno = sys.argv[1], sys.argv[2], int(sys.argv[3])
if mode == "old":
    from docling_parse.pdf_parser import DoclingThreadedPdfParser, ThreadedPdfParserConfig, RenderConfig
    rc = RenderConfig(); rc.scale = 1.0
    p = DoclingThreadedPdfParser(ThreadedPdfParserConfig(loglevel="fatal", threads=1, render_config=rc))
    p.load(path, page_numbers=[pno]); r, = p.iterate_results(); t = r.get_timings()
    print("old names", len(t.data), "repeated in raw_data:", {k: len(v) for k, v in t.raw_data.items() if len(v) > 1})
    print(sorted(t.data))
else:
    import docling_pdf as dp
    with dp.Parser(threads=1) as p:
        d = p.load(dp.Source.from_file(path))
        with p.run([dp.PageRequest.pages(d, [pno], renderable=True, eager=dp.RenderConfig(scale=1.0))]) as run:
            for r in run:
                names = r.page.timings().key(); print("new rows", len(names)); print(names)
