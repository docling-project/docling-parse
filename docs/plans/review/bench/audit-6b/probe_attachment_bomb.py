"""A name-tree attachment whose Flate stream inflates to argv[2] MiB of zeros: file size vs peak memory of
PdfEditor.get_attachment (HEAD). venv-both python, -I. argv[1]: output dir."""
import pathlib, resource, sys, time, zlib
out_dir = pathlib.Path(sys.argv[1]); out_dir.mkdir(parents=True, exist_ok=True)
mib = int(sys.argv[2]) if len(sys.argv) > 2 else 256
z = zlib.compressobj(9); data = b"".join(z.compress(b"\0" * (1 << 20)) for _ in range(mib)) + z.flush()
objs = [b"<< /Type /Catalog /Pages 2 0 R /Names << /EmbeddedFiles << /Names [(bomb.bin) 4 0 R] >> >> >>",
        b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] >>",
        b"<< /Type /Filespec /F (bomb.bin) /UF (bomb.bin) /EF << /F 5 0 R >> >>",
        b"<< /Type /EmbeddedFile /Filter /FlateDecode /Length %d >>\nstream\n" % len(data) + data + b"\nendstream"]
pdf = bytearray(b"%PDF-1.7\n"); offs = []
for i, o in enumerate(objs, 1):
    offs.append(len(pdf)); pdf += b"%d 0 obj\n" % i + o + b"\nendobj\n"
x = len(pdf); pdf += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
for o in offs: pdf += b"%010d 00000 n \n" % o
pdf += b"trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, x)
path = out_dir / f"bomb-{mib}.pdf"; path.write_bytes(pdf)
import docling_pdf._native as n
base = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
with n.PdfEditor(source=n.Source.from_file(str(path)), read_only=True) as ed:
    s = time.perf_counter(); b = ed.get_attachment(name="bomb.bin"); t = time.perf_counter() - s
peak = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss  # bytes on macOS
print(f"file {len(pdf)/1024:.0f} KiB -> {len(b)/2**20:.0f} MiB returned in {t:.2f} s; peak RSS grew {(peak-base)/2**20:.0f} MiB")
