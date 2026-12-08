"""D20: how the renderer draws a 16-bit image. A 2x1 /DeviceGray image, /BitsPerComponent 16, no filter,
samples 0x0000 (black) then 0xFFFF (white), drawn over the whole 200x100 page. HEAD wheel."""
import docling_pdf as dp

def pdf(bpc, data):
    objs = [b"<< /Type /Catalog /Pages 2 0 R >>",
            b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 100] /Contents 4 0 R /Resources << /XObject << /Im1 5 0 R >> >> >>"]
    content = b"q 200 0 0 100 0 0 cm /Im1 Do Q"
    objs.append(b"<< /Length %d >>\nstream\n" % len(content) + content + b"\nendstream")
    objs.append(b"<< /Type /XObject /Subtype /Image /Width 2 /Height 1 /ColorSpace /DeviceGray /BitsPerComponent %d /Length %d >>\nstream\n" % (bpc, len(data)) + data + b"\nendstream")
    out, offs = b"%PDF-1.7\n", []
    for i, o in enumerate(objs, 1):
        offs.append(len(out)); out += b"%d 0 obj\n" % i + o + b"\nendobj\n"
    x = len(out)
    out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1) + b"".join(b"%010d 00000 n \n" % o for o in offs)
    return out + b"trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, x)

for bpc, data in ((8, b"\x00\xff"), (16, b"\x00\x00\xff\xff")):
    with dp.Parser(threads=1) as p:
        d = p.load(dp.Source.from_bytes(pdf(bpc, data)))
        with p.run([dp.PageRequest.all(d, renderable=True, keep_image_bytes=True)]) as run:
            for res in run:
                img = res.page.render(1.0)
                raw = bytes(img.pixels); at = lambda y, x: tuple(raw[y * img.stride + 4 * x: y * img.stride + 4 * x + 4])
                e = res.page.encoded_image(0)
                print(f"bpc {bpc}: left px {at(50, 50)}, right px {at(50, 150)}; "
                      f"encoded {e.format.name} {e.color_model.name} bpc {e.bits_per_component} bytes {bytes(e.bytes)[:8].hex()}")
