"""One full-page render at scale 3 after an eager render, 7.28.0 vs HEAD; isolates 7.28.0's bitmap re-decode.
Usage: render3_probe.py <old|old-eager3|new> <pdf> <page>   (old-eager3: eager at 3, then a render at 2.99,
so the samples already suit the target and nothing is decoded again). Prints median of 5 renders in ms."""
import statistics, sys, time
mode, path, pno = sys.argv[1], sys.argv[2], int(sys.argv[3])
ts = []
if mode.startswith("old"):
    from docling_parse.pdf_parser import DoclingThreadedPdfParser, RenderConfig, ThreadedPdfParserConfig
    rc = RenderConfig(); rc.scale = 3.0 if mode == "old-eager3" else 1.0
    p = DoclingThreadedPdfParser(ThreadedPdfParserConfig(loglevel="fatal", threads=1, render_config=rc))
    k = p.load(path, page_numbers=[pno])
    res, = p.iterate_results()
    target = 2.99 if mode == "old-eager3" else 3.0
    for _ in range(5):
        res._scaled_image = None
        t0 = time.perf_counter(); res.get_image(scale=target, cropbox=None); ts.append(time.perf_counter() - t0)
else:
    import docling_pdf as dp
    dp.set_log_level(dp.LogLevel.fatal)
    with dp.Parser(threads=1) as p:
        d = p.load(dp.Source.from_file(path))
        with p.run([dp.PageRequest.pages(d, [pno], renderable=True, eager=dp.RenderConfig(scale=1.0))]) as run:
            for r in run:
                for _ in range(5):
                    t0 = time.perf_counter(); r.page.render(3.0); ts.append(time.perf_counter() - t0)
print(mode, pno, "median", round(statistics.median(ts) * 1e3, 1), "all", [round(t * 1e3, 1) for t in ts])
