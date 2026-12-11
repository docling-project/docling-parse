"""D12: bytes one held full-page render costs, per scale, on the first page of each sample document
(HEAD wheel). Also the process's peak RSS growth around one scale-3 render."""
import resource, sys
from pathlib import Path
import docling_pdf as dp

pdf_dir = Path(sys.argv[1])
for name in sys.argv[2:]:
    with dp.Parser(threads=1) as p:
        d = p.load(dp.Source.from_file(str(pdf_dir / name)))
        with p.run([dp.PageRequest.all(d, renderable=True)]) as run:
            for res in run:
                pg = res.page
                if pg.number != 1:
                    continue
                g = pg.geometry
                row = [name, f"{g.width:.0f}x{g.height:.0f}pt"]
                for s in (1.0, 2.0, 3.0):
                    rss0 = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
                    img = pg.render(s)
                    rss1 = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
                    row.append(f"@{s:g}: {img.width}x{img.height} {img.pixels.nbytes / 2**20:.1f} MiB (peak RSS +{(rss1 - rss0) / 2**20:.1f} MiB)")
                    del img
                print(" | ".join(row))
