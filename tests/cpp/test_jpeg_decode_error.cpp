// SPDX-License-Identifier: MIT
//
// A JPEG whose scan breaks off with an unknown marker: libjpeg reports the error after the pixel buffer exists, by a
// longjmp (src/parse/utils/jpeg/jpeg_utils.h). decode_jpeg_to_raw_pixels and write_corrected_jpeg_to_memory return
// an empty result. In the leak-checked build (docs/development/testing.md) the test also fails if that buffer leaks,
// as it did when the jump went back to a setjmp made before the buffer (found by the fuzz program, step 5d part 1).

#include <cstdio>
#include <vector>

#include <parse/utils/jpeg/jpeg_utils.h>

int main()
{
  pdflib::jpeg::jpeg_parameters params;
  params.width = 64;
  params.height = 64;
  params.color_space = pdflib::jpeg::ColorSpace::Gray;
  std::vector<unsigned char> pixels(64 * 64);
  for(std::size_t i = 0; i < pixels.size(); ++i) { pixels[i] = static_cast<unsigned char>(i * 7); }
  std::vector<unsigned char> jpeg =
    pdflib::jpeg::write_jpeg_from_raw_pixels_to_memory(pixels.data(), pixels.size(), params);

  int failures = 0;
  const auto good = pdflib::jpeg::decode_jpeg_to_raw_pixels(jpeg.data(), jpeg.size(), params);
  if(good.width != 64 or good.height != 64 or good.pixels.size() != pixels.size())
    {
      std::printf("FAIL: the intact JPEG decodes to %dx%d\n", good.width, good.height);
      ++failures;
    }
  if(pdflib::jpeg::write_corrected_jpeg_to_memory(jpeg.data(), jpeg.size(), params).empty())
    {
      std::printf("FAIL: the intact JPEG is not rewritten\n");
      ++failures;
    }

  // An unknown marker (FF 09) a few bytes into the entropy-coded data after the start-of-scan segment.
  std::size_t sos = 0;
  while(sos + 3 < jpeg.size() and not(jpeg[sos] == 0xFF and jpeg[sos + 1] == 0xDA)) { ++sos; }
  const std::size_t scan = sos + 2 + ((std::size_t(jpeg[sos + 2]) << 8) | jpeg[sos + 3]);
  if(scan + 12 >= jpeg.size())
    {
      std::printf("FAIL: no scan data found\n");
      return 1;
    }
  jpeg[scan + 10] = 0xFF;
  jpeg[scan + 11] = 0x09;
  const auto bad = pdflib::jpeg::decode_jpeg_to_raw_pixels(jpeg.data(), jpeg.size(), params);
  if(not bad.empty())
    {
      std::printf("FAIL: the broken JPEG decodes to %zu bytes\n", bad.pixels.size());
      ++failures;
    }
  if(not pdflib::jpeg::write_corrected_jpeg_to_memory(jpeg.data(), jpeg.size(), params).empty())
    {
      std::printf("FAIL: the broken JPEG is rewritten\n");
      ++failures;
    }

  std::printf("%d failures\n", failures);
  return failures == 0 ? 0 : 1;
}
