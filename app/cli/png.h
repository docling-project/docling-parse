// SPDX-License-Identifier: MIT
// The CLI's PNG writer (scoping review/cli-scoping.md §5): an RGBA8 image (straight alpha, rows top to bottom) as
// an 8-bit RGBA PNG over zlib. Filter 0 on every row, one zlib stream split into IDAT chunks.

#ifndef DOCLING_PDF_CLI_PNG_H
#define DOCLING_PDF_CLI_PNG_H

#include <docling_pdf.hpp>

#include <zlib.h>

#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace docling_pdf_cli
{
  namespace dp = docling_pdf;

  namespace png_detail
  {
    inline void put_u32(std::string& out, std::uint32_t v)
    {
      for(int shift = 24; shift >= 0; shift -= 8) { out += static_cast<char>((v >> shift) & 0xFF); }
    }

    // length, type, data, CRC-32 of type and data
    inline void put_chunk(std::string& out, const char type[4], std::string_view data)
    {
      put_u32(out, static_cast<std::uint32_t>(data.size()));
      const std::size_t at = out.size();
      out.append(type, 4);
      out.append(data);
      const auto* p = reinterpret_cast<const Bytef*>(out.data() + at);
      put_u32(out, static_cast<std::uint32_t>(crc32(0, p, static_cast<uInt>(4 + data.size()))));
    }
  }

  // `pixels` holds `height` rows of `stride` bytes, each starting with `width` RGBA8 pixels.
  inline std::string encode_png(int width, int height, std::int64_t stride, std::span<const std::uint8_t> pixels)
  {
    if(width <= 0 or height <= 0 or stride < std::int64_t(width) * 4 or
       std::uint64_t(pixels.size()) < std::uint64_t(stride) * std::uint64_t(height) or
       (std::uint64_t(width) * 4 + 1) * std::uint64_t(height) > 0xFFFFFFFFu) // one deflate call takes a uInt
      {
        throw dp::InternalError("cannot write a PNG of " + std::to_string(width) + " x " + std::to_string(height) + " pixels");
      }
    const std::size_t row = std::size_t(width) * 4;
    std::string raw;
    raw.reserve((row + 1) * std::size_t(height));
    for(int y = 0; y < height; ++y)
      {
        raw += '\0'; // filter type 0
        raw.append(reinterpret_cast<const char*>(pixels.data()) + std::int64_t(y) * stride, row);
      }

    z_stream z{};
    if(deflateInit(&z, Z_DEFAULT_COMPRESSION) != Z_OK) { throw dp::InternalError("zlib: deflateInit failed"); }
    std::string packed(deflateBound(&z, static_cast<uLong>(raw.size())), '\0');
    z.next_in = reinterpret_cast<Bytef*>(raw.data());
    z.avail_in = static_cast<uInt>(raw.size());
    z.next_out = reinterpret_cast<Bytef*>(packed.data());
    z.avail_out = static_cast<uInt>(packed.size());
    const int status = deflate(&z, Z_FINISH);
    packed.resize(z.total_out);
    deflateEnd(&z);
    if(status != Z_STREAM_END) { throw dp::InternalError("zlib: deflate failed"); }

    std::string out("\x89PNG\r\n\x1a\n", 8);
    std::string header;
    png_detail::put_u32(header, static_cast<std::uint32_t>(width));
    png_detail::put_u32(header, static_cast<std::uint32_t>(height));
    header += std::string("\x08\x06\x00\x00\x00", 5); // 8 bits, RGBA, deflate, filter 0, no interlace
    png_detail::put_chunk(out, "IHDR", header);
    constexpr std::size_t idat = std::size_t(1) << 30;
    for(std::size_t at = 0; at < packed.size(); at += idat)
      {
        png_detail::put_chunk(out, "IDAT", std::string_view(packed).substr(at, std::min(idat, packed.size() - at)));
      }
    png_detail::put_chunk(out, "IEND", {});
    return out;
  }
}

#endif
