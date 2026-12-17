//-*-C++-*-

#pragma once

#include <vector>
#include <string>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <csetjmp>
#include <limits>

#include <jpeglib.h>
#include <zlib.h>

#ifndef LOGURU_WITH_STREAMS
#define LOGURU_WITH_STREAMS 1
#endif
#include <loguru.hpp>

namespace pdflib {
namespace jpeg {

enum class ColorSpace { Gray, RGB, CMYK, Unknown };

inline char const* color_space_name(ColorSpace cs)
{
  switch(cs) {
    case ColorSpace::Gray:    return "Gray";
    case ColorSpace::RGB:     return "RGB";
    case ColorSpace::CMYK:    return "CMYK";
    case ColorSpace::Unknown: return "Unknown";
  }
  return "?";
}

inline ColorSpace to_color_space(std::string const& cs)
{
  if(cs == "/DeviceGray") return ColorSpace::Gray;
  if(cs == "/DeviceRGB")  return ColorSpace::RGB;
  if(cs == "/DeviceCMYK") return ColorSpace::CMYK;
  return ColorSpace::Unknown;
}

// Map an /ICCBased /N component count to the equivalent device colour space.
inline ColorSpace icc_n_to_color_space(int n)
{
  switch(n) {
    case 1: return ColorSpace::Gray;
    case 3: return ColorSpace::RGB;
    case 4: return ColorSpace::CMYK;
    default: return ColorSpace::Unknown;
  }
}

class jpeg_parameters {
public:
  int width = 0;
  int height = 0;
  int bits_per_component = 8;
  ColorSpace color_space = ColorSpace::Unknown;
  std::vector<double> decode; // length 2*ncomp; empty if absent
  bool has_decode = false;
  bool image_mask = false;

  // libjpeg's scaled-decode denominator: the DCT is inverted at 1/scale_denom
  // of full size, so the image comes back that much smaller for a fraction of
  // the work. libjpeg accepts 1..16; only the powers of two 1, 2, 4 and 8 are
  // used here, since those are the block-aligned cases it implements as a
  // reduced IDCT rather than as a resampling pass. 1 is full size.
  //
  // Only honoured by decode_jpeg_to_raw_pixels(); the mask and stencil paths
  // decode at full size, because their samples are composited against a
  // colour plane whose grid they have to match.
  int scale_denom = 1;
};

class decoded_jpeg_result {
public:
  std::vector<unsigned char> pixels;
  int width = 0;
  int height = 0;
  int components = 0;
  ColorSpace color_space = ColorSpace::Unknown;

  // The JPEG carried an Adobe APP14 marker. For four-component data that is
  // the one thing which says how to read the samples: Adobe's encoder feeds
  // libjpeg CMYK that already holds 255 minus the ink, and libjpeg's YCCK and
  // CMYK paths are transparent to that convention, so what comes back out is
  // inverted ink. Nothing in the JPEG itself distinguishes the two readings.
  bool adobe_marker = false;

  bool empty() const { return pixels.empty(); }
};

// Whether libjpeg can deliver `cs` from a JPEG of `num_components`. It
// converts freely among grayscale, RGB and YCbCr, but nothing bridges those
// and the four-component spaces: asking for RGB out of a YCCK JPEG is an
// "Unsupported color conversion request" that aborts the whole decode.
inline bool can_request_color_space(ColorSpace cs, int num_components)
{
  if(cs == ColorSpace::Unknown) { return false; }

  return (cs == ColorSpace::CMYK) == (num_components == 4);
}

// ---------------------------------------------------------------------------
// Custom libjpeg error handler that longjmp's instead of calling exit()
// ---------------------------------------------------------------------------
struct jpeg_error_longjmp : public jpeg_error_mgr
{
  std::jmp_buf jmp;
};

inline void jpeg_output_message_loguru(j_common_ptr cinfo)
{
  char buf[JMSG_LENGTH_MAX];
  (*cinfo->err->format_message)(cinfo, buf);
  LOG_S(WARNING) << "libjpeg warning: " << buf;
}

inline void jpeg_error_exit_longjmp(j_common_ptr cinfo)
{
  auto* myerr = reinterpret_cast<jpeg_error_longjmp*>(cinfo->err);
  char buf[JMSG_LENGTH_MAX];
  (*cinfo->err->format_message)(cinfo, buf);
  LOG_S(WARNING) << "libjpeg error: " << buf;
  std::longjmp(myerr->jmp, 1);
}

// Reads every scanline of a started decompress into `pixels` and finishes it; false on a libjpeg error. It arms
// libjpeg's longjmp itself, and nothing in it has a destructor, so the jump skips none: a caller's pixel buffer,
// made after the caller's own setjmp, would leak if the error jumped back there.
inline bool read_jpeg_scanlines(jpeg_decompress_struct& dinfo, jpeg_error_longjmp& jerr,
                                unsigned char* pixels, std::size_t stride)
{
  if(setjmp(jerr.jmp))
    {
      return false;
    }
  while(dinfo.output_scanline < dinfo.output_height)
    {
      JSAMPROW rows[1] = { pixels + dinfo.output_scanline * stride };
      jpeg_read_scanlines(&dinfo, rows, 1);
    }
  jpeg_finish_decompress(&dinfo);
  return true;
}

// ---------------------------------------------------------------------------
// Locate the JPEG SOI marker (0xFF 0xD8).
// ---------------------------------------------------------------------------
inline std::size_t find_jpeg_soi_offset(unsigned char const* data, std::size_t size)
{
  if(not data || size < 2) { return size; }

  for(std::size_t i = 0; i + 1 < size; ++i)
    {
      if(data[i] == 0xFF && data[i + 1] == 0xD8)
        {
          return i;
        }
    }

  return size;
}

inline bool is_jpeg_data(unsigned char const* data, std::size_t size)
{
  return find_jpeg_soi_offset(data, size) == 0;
}

inline std::vector<unsigned char> inflate_pdf_stream(
    unsigned char const* data, std::size_t size)
{
  if(not data || size == 0) { return {}; }
  if(size > static_cast<std::size_t>(std::numeric_limits<uInt>::max())) { return {}; }

  uLongf dest_size = std::max<uLongf>(size * 4, 4096);

  for(int attempt = 0; attempt < 8; ++attempt)
    {
      std::vector<unsigned char> inflated(dest_size);
      int rc = ::uncompress(inflated.data(), &dest_size,
                            reinterpret_cast<Bytef const*>(data),
                            static_cast<uInt>(size));
      if(rc == Z_OK)
        {
          inflated.resize(dest_size);
          return inflated;
        }
      if(rc != Z_BUF_ERROR)
        {
          LOG_S(INFO) << "inflate_pdf_stream"
                      << ": zlib inflate failed with rc=" << rc;
          return {};
        }
      if(dest_size >= static_cast<uLongf>(std::numeric_limits<uInt>::max() / 2))
        {
          break;
        }
      dest_size *= 2;
    }

  LOG_S(INFO) << "inflate_pdf_stream"
              << ": zlib inflate did not converge for input_size=" << size;
  return {};
}

// ---------------------------------------------------------------------------
// apply_decode_component
// ---------------------------------------------------------------------------
// Implements the PDF /Decode linear mapping (PDF spec 8.9.5.2):
//
//     output = Dmin + (Dmax - Dmin) * (sample / 255)
//
// An identity pair [0 1] is a no-op.  A reversed pair [1 0] inverts the
// component.
// ---------------------------------------------------------------------------
inline unsigned char apply_decode_component(unsigned char v, double dmin, double dmax)
{
  double t = static_cast<double>(v) / 255.0;
  double u = dmin + (dmax - dmin) * t;
  return static_cast<unsigned char>(std::clamp(
      static_cast<int>(std::lround(u * 255.0)), 0, 255));
}

// ---------------------------------------------------------------------------
// write_corrected_jpeg_from_memory
// ---------------------------------------------------------------------------
// Decodes a JPEG from a raw memory buffer (as stored in a PDF stream),
// applies the PDF /Decode mapping, and re-encodes the result as JPEG on
// disk.  The output colour space matches the input (CMYK stays CMYK).
//
// The PDF /Decode array (§8.9.5.2) linearly maps each decompressed sample
// through a [Dmin, Dmax] pair per component.  An identity pair [0 1] is a
// no-op; a reversed pair [1 0] inverts the component.
//
// For CMYK images the /Decode array is the authoritative mechanism by
// which the PDF signals channel conventions.  A /Decode of
// [1 0 1 0 1 0 1 0] means all four channels must be inverted (the Adobe
// inverted convention where 0 = full ink).
//
// Processing order
// ~~~~~~~~~~~~~~~~
//   a. Decompress JPEG via libjpeg  (handles YCbCr / YCCK internally)
//   b. Apply /Decode mapping to every component (all colour spaces)
//   c. Re-encode as JPEG in the original colour space
// ---------------------------------------------------------------------------
inline bool write_corrected_jpeg_from_memory(
    unsigned char const* data, std::size_t size,
    jpeg_parameters const& params,
    std::filesystem::path const& path)
{
  LOG_S(INFO) << __FUNCTION__
              << ": input_size=" << size
              << " requested_cs=" << color_space_name(params.color_space)
              << " has_decode=" << params.has_decode
              << " decode_len=" << params.decode.size()
              << " image_mask=" << params.image_mask
              << " path=" << path.string();

  if(params.has_decode && !params.decode.empty())
  {
    std::string dec_str;
    for(std::size_t i = 0; i < params.decode.size(); ++i)
    {
      if(i > 0) dec_str += " ";
      dec_str += std::to_string(params.decode[i]);
    }
    LOG_S(INFO) << __FUNCTION__ << ": /Decode values = [" << dec_str << "]";
  }

  if((not data) or (size == 0))
    {
      LOG_S(INFO) << __FUNCTION__ << ": data is null or size is zero";
      return false;
    }

  const std::size_t soi = find_jpeg_soi_offset(data, size);
  if(soi == size)
    {
      LOG_S(WARNING) << __FUNCTION__
                     << ": JPEG SOI marker not found"
                     << " (starts with 0x" << std::hex
                     << static_cast<int>(data[0]) << " 0x"
                     << static_cast<int>(size > 1 ? data[1] : 0)
                     << std::dec << "), skipping";
      return false;
    }
  if(soi > 0)
    {
      LOG_S(INFO) << __FUNCTION__
                  << ": found JPEG SOI marker at offset " << soi
                  << ", skipping leading bytes";
      data += soi;
      size -= soi;
    }

  // --- Decompress --------------------------------------------------------
  LOG_S(INFO) << "starting the jpeg decompression ...";

  jpeg_decompress_struct dinfo{};
  jpeg_error_longjmp jerr{};

  dinfo.err = jpeg_std_error(&jerr);
  jerr.error_exit = jpeg_error_exit_longjmp;
  jerr.output_message = jpeg_output_message_loguru;
  jpeg_create_decompress(&dinfo);

  if(setjmp(jerr.jmp))
  {
    jpeg_destroy_decompress(&dinfo);
    return false;
  }

  jpeg_mem_src(&dinfo, const_cast<unsigned char*>(data),
               static_cast<unsigned long>(size));

  if(JPEG_HEADER_OK != jpeg_read_header(&dinfo, TRUE))
  {
    LOG_S(WARNING) << __FUNCTION__ << ": jpeg_read_header failed";
    jpeg_destroy_decompress(&dinfo);
    return false;
  }

  LOG_S(INFO) << __FUNCTION__
              << ": JPEG header: jpeg_color_space=" << dinfo.jpeg_color_space
              << " num_components=" << dinfo.num_components
              << " image_width=" << dinfo.image_width
              << " image_height=" << dinfo.image_height;

  // Only ask libjpeg for the dictionary's colour space when the data can
  // actually produce it (ISO 32000-1, 8.9.5.1 requires them to agree; when
  // they do not, the data wins). Asking for RGB out of a four-component Adobe
  // JPEG is an "Unsupported color conversion request" and fails the decode.
  if(can_request_color_space(params.color_space, dinfo.num_components))
  {
    switch(params.color_space)
    {
      case ColorSpace::Gray: dinfo.out_color_space = JCS_GRAYSCALE; break;
      case ColorSpace::RGB:  dinfo.out_color_space = JCS_RGB;       break;
      case ColorSpace::CMYK: dinfo.out_color_space = JCS_CMYK;      break;
      default: break;
    }
  }
  else
  {
    LOG_S(WARNING) << __FUNCTION__
                   << ": /ColorSpace " << color_space_name(params.color_space)
                   << " does not match the JPEG's " << dinfo.num_components
                   << " components -- decoding in the JPEG's own colour space";
  }

  LOG_S(INFO) << __FUNCTION__
              << ": requesting out_color_space=" << dinfo.out_color_space;

  jpeg_start_decompress(&dinfo);

  // Save all decompressor state we need before destroying it
  const int         ncomp     = dinfo.output_components;
  const std::size_t w         = dinfo.output_width;
  const std::size_t h         = dinfo.output_height;
  const std::size_t stride    = w * static_cast<std::size_t>(ncomp);
  const bool        is_cmyk   = (dinfo.out_color_space == JCS_CMYK);

  LOG_S(INFO) << __FUNCTION__
              << ": decompressed: w=" << w << " h=" << h
              << " ncomp=" << ncomp << " stride=" << stride
              << " is_cmyk=" << is_cmyk
              << " out_color_space=" << dinfo.out_color_space
              << " jpeg_color_space=" << dinfo.jpeg_color_space;

  std::vector<unsigned char> image(h * stride);

  if(not read_jpeg_scanlines(dinfo, jerr, image.data(), stride))
  {
    jpeg_destroy_decompress(&dinfo);
    return false;
  }
  jpeg_destroy_decompress(&dinfo);

  // Log a few sample pixels from the top-left corner (before /Decode)
  if(h > 0 && w > 0)
  {
    std::string sample;
    int npx = std::min(static_cast<int>(w), 3);
    for(int px = 0; px < npx; ++px)
    {
      sample += " px[" + std::to_string(px) + "]=(";
      for(int c = 0; c < ncomp; ++c)
      {
        if(c > 0) sample += ",";
        sample += std::to_string(static_cast<int>(image[px * ncomp + c]));
      }
      sample += ")";
    }
    LOG_S(INFO) << __FUNCTION__ << ": sample pixels BEFORE /Decode:" << sample;
  }

  // --- Apply /Decode mapping (all colour spaces) -------------------------
  // The /Decode array linearly maps each decompressed sample through
  // [Dmin, Dmax] per component.  Identity [0 1] is a no-op; reversed
  // [1 0] inverts.  For CMYK, /Decode [1 0 1 0 1 0 1 0] is how PDFs
  // signal the inverted Adobe channel convention.
  if(params.has_decode && !params.decode.empty() &&
     static_cast<int>(params.decode.size()) >= 2 * ncomp)
  {
    LOG_S(INFO) << __FUNCTION__ << ": applying /Decode mapping to " << ncomp << " components";

    for(std::size_t y = 0; y < h; ++y)
    {
      unsigned char* row = &image[y * stride];
      for(std::size_t x = 0; x < w; ++x)
      {
        for(int c = 0; c < ncomp; ++c)
        {
          double dmin = params.decode[2 * c + 0];
          double dmax = params.decode[2 * c + 1];
          row[x * ncomp + c] = apply_decode_component(
              row[x * ncomp + c], dmin, dmax);
        }
      }
    }

    // Log a few sample pixels after /Decode
    if(h > 0 && w > 0)
    {
      std::string sample;
      int npx = std::min(static_cast<int>(w), 3);
      for(int px = 0; px < npx; ++px)
      {
        sample += " px[" + std::to_string(px) + "]=(";
        for(int c = 0; c < ncomp; ++c)
        {
          if(c > 0) sample += ",";
          sample += std::to_string(static_cast<int>(image[px * ncomp + c]));
        }
        sample += ")";
      }
      LOG_S(INFO) << __FUNCTION__ << ": sample pixels AFTER /Decode:" << sample;
    }
  }
  else
  {
    LOG_S(INFO) << __FUNCTION__ << ": skipping /Decode"
                << " (has_decode=" << params.has_decode
                << " decode_empty=" << params.decode.empty()
                << " decode_size=" << params.decode.size()
                << " 2*ncomp=" << (2 * ncomp) << ")";
  }

  // --- Re-encode (preserving original colour space) ----------------------
  jpeg_compress_struct cinfo{};
  jpeg_error_longjmp cjerr{};
  cinfo.err = jpeg_std_error(&cjerr);
  cjerr.error_exit = jpeg_error_exit_longjmp;
  cjerr.output_message = jpeg_output_message_loguru;
  jpeg_create_compress(&cinfo);

  std::FILE* outfile = std::fopen(path.string().c_str(), "wb");
  if(!outfile)
  {
    LOG_S(ERROR) << __FUNCTION__ << ": failed to open output file: " << path.string();
    jpeg_destroy_compress(&cinfo);
    return false;
  }

  if(setjmp(cjerr.jmp))
  {
    std::fclose(outfile);
    jpeg_destroy_compress(&cinfo);
    return false;
  }

  jpeg_stdio_dest(&cinfo, outfile);

  cinfo.image_width      = static_cast<JDIMENSION>(w);
  cinfo.image_height     = static_cast<JDIMENSION>(h);
  cinfo.input_components = ncomp;

  if(is_cmyk)
    cinfo.in_color_space = JCS_CMYK;
  else
    cinfo.in_color_space = (ncomp == 1) ? JCS_GRAYSCALE : JCS_RGB;

  LOG_S(INFO) << __FUNCTION__
              << ": re-encoding: w=" << w << " h=" << h
              << " ncomp=" << ncomp
              << " in_color_space=" << cinfo.in_color_space
              << " is_cmyk=" << is_cmyk;

  jpeg_set_defaults(&cinfo);
  jpeg_set_quality(&cinfo, 90, TRUE);
  jpeg_start_compress(&cinfo, TRUE);

  for(std::size_t y = 0; y < h; ++y)
  {
    JSAMPROW row[1] = { const_cast<unsigned char*>(&image[y * stride]) };
    jpeg_write_scanlines(&cinfo, row, 1);
  }

  jpeg_finish_compress(&cinfo);
  std::fclose(outfile);
  jpeg_destroy_compress(&cinfo);

  LOG_S(INFO) << __FUNCTION__ << ": successfully wrote corrected JPEG to " << path.string();

  return true;
}

// ---------------------------------------------------------------------------
// write_corrected_jpeg_to_memory
// ---------------------------------------------------------------------------
// Same as write_corrected_jpeg_from_memory but writes to a memory buffer
// instead of a file.  Returns the corrected JPEG as a byte vector, or an
// empty vector on failure.
// ---------------------------------------------------------------------------
inline std::vector<unsigned char> write_corrected_jpeg_to_memory(
    unsigned char const* data, std::size_t size,
    jpeg_parameters const& params)
{
  if(not data or size == 0) { return {}; }

  if(!is_jpeg_data(data, size))
  {
    LOG_S(WARNING) << "write_corrected_jpeg_to_memory"
                   << ": data does not start with JPEG SOI marker, skipping";
    return {};
  }

  // --- Decompress --------------------------------------------------------
  jpeg_decompress_struct dinfo{};
  jpeg_error_longjmp jerr{};
  dinfo.err = jpeg_std_error(&jerr);
  jerr.error_exit = jpeg_error_exit_longjmp;
  jerr.output_message = jpeg_output_message_loguru;
  jpeg_create_decompress(&dinfo);

  if(setjmp(jerr.jmp))
  {
    jpeg_destroy_decompress(&dinfo);
    return {};
  }

  jpeg_mem_src(&dinfo, const_cast<unsigned char*>(data),
               static_cast<unsigned long>(size));

  if(JPEG_HEADER_OK != jpeg_read_header(&dinfo, TRUE))
  {
    jpeg_destroy_decompress(&dinfo);
    return {};
  }

  // As above: a dictionary colour space the data cannot produce is dropped
  // rather than asked of libjpeg, which would refuse the conversion outright.
  if(can_request_color_space(params.color_space, dinfo.num_components))
  {
    switch(params.color_space)
    {
      case ColorSpace::Gray: { dinfo.out_color_space = JCS_GRAYSCALE; break; }
      case ColorSpace::RGB:  { dinfo.out_color_space = JCS_RGB;       break; }
      case ColorSpace::CMYK: { dinfo.out_color_space = JCS_CMYK;      break; }
      default: { break; }
    }
  }
  else
  {
    LOG_S(WARNING) << __FUNCTION__
                   << ": /ColorSpace " << color_space_name(params.color_space)
                   << " does not match the JPEG's " << dinfo.num_components
                   << " components -- decoding in the JPEG's own colour space";
  }

  jpeg_start_decompress(&dinfo);

  const int         ncomp  = dinfo.output_components;
  const std::size_t w      = dinfo.output_width;
  const std::size_t h      = dinfo.output_height;
  const std::size_t stride = w * static_cast<std::size_t>(ncomp);
  const bool        is_cmyk = (dinfo.out_color_space == JCS_CMYK);

  std::vector<unsigned char> image(h * stride);

  if(not read_jpeg_scanlines(dinfo, jerr, image.data(), stride))
  {
    jpeg_destroy_decompress(&dinfo);
    return {};
  }
  jpeg_destroy_decompress(&dinfo);

  // --- Apply /Decode mapping ---------------------------------------------
  if(params.has_decode and not params.decode.empty() and
     static_cast<int>(params.decode.size()) >= 2 * ncomp)
  {
    for(std::size_t y = 0; y < h; ++y)
    {
      unsigned char* row = &image[y * stride];
      for(std::size_t x = 0; x < w; ++x)
      {
        for(int c = 0; c < ncomp; ++c)
        {
          double dmin = params.decode[2 * c + 0];
          double dmax = params.decode[2 * c + 1];
          row[x * ncomp + c] = apply_decode_component(
              row[x * ncomp + c], dmin, dmax);
        }
      }
    }
  }

  // --- Re-encode to memory -----------------------------------------------
  unsigned char* outbuf  = nullptr;
  unsigned long  outsize = 0;

  jpeg_compress_struct cinfo{};
  jpeg_error_longjmp cjerr{};
  cinfo.err = jpeg_std_error(&cjerr);
  cjerr.error_exit = jpeg_error_exit_longjmp;
  cjerr.output_message = jpeg_output_message_loguru;
  jpeg_create_compress(&cinfo);

  if(setjmp(cjerr.jmp))
  {
    jpeg_destroy_compress(&cinfo);
    if(outbuf) free(outbuf);
    return {};
  }

  jpeg_mem_dest(&cinfo, &outbuf, &outsize);

  cinfo.image_width      = static_cast<JDIMENSION>(w);
  cinfo.image_height     = static_cast<JDIMENSION>(h);
  cinfo.input_components = ncomp;

  if(is_cmyk)
  {
    cinfo.in_color_space = JCS_CMYK;
  }
  else
  {
    cinfo.in_color_space = (ncomp == 1) ? JCS_GRAYSCALE : JCS_RGB;
  }

  jpeg_set_defaults(&cinfo);
  jpeg_set_quality(&cinfo, 90, TRUE);
  jpeg_start_compress(&cinfo, TRUE);

  for(std::size_t y = 0; y < h; ++y)
  {
    JSAMPROW row[1] = { const_cast<unsigned char*>(&image[y * stride]) };
    jpeg_write_scanlines(&cinfo, row, 1);
  }

  jpeg_finish_compress(&cinfo);
  jpeg_destroy_compress(&cinfo);

  std::vector<unsigned char> result(outbuf, outbuf + outsize);
  free(outbuf);  // jpeg_mem_dest allocates with malloc

  return result;
}

// ---------------------------------------------------------------------------
// write_jpeg_from_raw_pixels
// ---------------------------------------------------------------------------
// Encodes an already-decompressed pixel buffer (e.g. from /FlateDecode) as
// JPEG on disk.  The caller supplies the raw pixel data, image dimensions,
// and colour-space metadata via jpeg_parameters.
//
// The /Decode mapping is applied identically to the corrected-JPEG path.
//
// Future: for lossless export, add a write_png_from_raw_pixels() counterpart
// here (requires libpng or lodepng) and call it from save_to_file() when
// the chosen extension is ".png".
// ---------------------------------------------------------------------------
inline bool write_jpeg_from_raw_pixels(
    unsigned char const* pixels, std::size_t pixel_count,
    jpeg_parameters const& params,
    std::filesystem::path const& path)
{
  LOG_S(INFO) << __FUNCTION__
              << ": pixel_count=" << pixel_count
              << " w=" << params.width << " h=" << params.height
              << " bpc=" << params.bits_per_component
              << " cs=" << color_space_name(params.color_space)
              << " has_decode=" << params.has_decode
              << " path=" << path.string();

  if(!pixels || pixel_count == 0)
  {
    LOG_S(WARNING) << __FUNCTION__ << ": no pixel data";
    return false;
  }

  int ncomp = 0;
  switch(params.color_space)
  {
    case ColorSpace::Gray: ncomp = 1; break;
    case ColorSpace::RGB:  ncomp = 3; break;
    case ColorSpace::CMYK: ncomp = 4; break;
    default:
      LOG_S(WARNING) << __FUNCTION__ << ": unknown colour space";
      return false;
  }

  const std::size_t w      = static_cast<std::size_t>(params.width);
  const std::size_t h      = static_cast<std::size_t>(params.height);
  const std::size_t stride = w * static_cast<std::size_t>(ncomp);
  const std::size_t expected = h * stride;

  if(pixel_count < expected)
  {
    LOG_S(WARNING) << __FUNCTION__
                   << ": pixel buffer too small: got " << pixel_count
                   << " expected " << expected;
    return false;
  }

  // Make a mutable copy so we can apply /Decode in-place
  std::vector<unsigned char> image(pixels, pixels + expected);

  // --- Apply /Decode mapping -----------------------------------------------
  if(params.has_decode && !params.decode.empty() &&
     static_cast<int>(params.decode.size()) >= 2 * ncomp)
  {
    LOG_S(INFO) << __FUNCTION__ << ": applying /Decode mapping to " << ncomp << " components";

    for(std::size_t y = 0; y < h; ++y)
    {
      unsigned char* row = &image[y * stride];
      for(std::size_t x = 0; x < w; ++x)
      {
        for(int c = 0; c < ncomp; ++c)
        {
          double dmin = params.decode[2 * c + 0];
          double dmax = params.decode[2 * c + 1];
          row[x * ncomp + c] = apply_decode_component(
              row[x * ncomp + c], dmin, dmax);
        }
      }
    }
  }

  // --- Encode as JPEG ------------------------------------------------------
  jpeg_compress_struct cinfo{};
  jpeg_error_longjmp cjerr{};
  cinfo.err = jpeg_std_error(&cjerr);
  cjerr.error_exit = jpeg_error_exit_longjmp;
  cjerr.output_message = jpeg_output_message_loguru;
  jpeg_create_compress(&cinfo);

  std::FILE* outfile = std::fopen(path.string().c_str(), "wb");
  if(!outfile)
  {
    LOG_S(ERROR) << __FUNCTION__ << ": failed to open output file: " << path.string();
    jpeg_destroy_compress(&cinfo);
    return false;
  }

  if(setjmp(cjerr.jmp))
  {
    std::fclose(outfile);
    jpeg_destroy_compress(&cinfo);
    return false;
  }

  jpeg_stdio_dest(&cinfo, outfile);

  cinfo.image_width      = static_cast<JDIMENSION>(w);
  cinfo.image_height     = static_cast<JDIMENSION>(h);
  cinfo.input_components = ncomp;

  if(params.color_space == ColorSpace::CMYK)
    cinfo.in_color_space = JCS_CMYK;
  else
    cinfo.in_color_space = (ncomp == 1) ? JCS_GRAYSCALE : JCS_RGB;

  jpeg_set_defaults(&cinfo);
  jpeg_set_quality(&cinfo, 90, TRUE);
  jpeg_start_compress(&cinfo, TRUE);

  for(std::size_t y = 0; y < h; ++y)
  {
    JSAMPROW row[1] = { &image[y * stride] };
    jpeg_write_scanlines(&cinfo, row, 1);
  }

  jpeg_finish_compress(&cinfo);
  std::fclose(outfile);
  jpeg_destroy_compress(&cinfo);

  LOG_S(INFO) << __FUNCTION__ << ": wrote JPEG to " << path.string();
  return true;
}

// ---------------------------------------------------------------------------
// write_jpeg_from_raw_pixels_to_memory
// ---------------------------------------------------------------------------
// Same as write_jpeg_from_raw_pixels but returns the JPEG as a byte vector.
//
// Future: add write_png_from_raw_pixels_to_memory() for lossless in-memory
// encoding (requires libpng or lodepng).
// ---------------------------------------------------------------------------
inline std::vector<unsigned char> write_jpeg_from_raw_pixels_to_memory(
    unsigned char const* pixels, std::size_t pixel_count,
    jpeg_parameters const& params)
{
  if(!pixels || pixel_count == 0) { return {}; }

  int ncomp = 0;
  switch(params.color_space)
  {
    case ColorSpace::Gray: ncomp = 1; break;
    case ColorSpace::RGB:  ncomp = 3; break;
    case ColorSpace::CMYK: ncomp = 4; break;
    default: return {};
  }

  const std::size_t w      = static_cast<std::size_t>(params.width);
  const std::size_t h      = static_cast<std::size_t>(params.height);
  const std::size_t stride = w * static_cast<std::size_t>(ncomp);
  const std::size_t expected = h * stride;

  if(pixel_count < expected) { return {}; }

  std::vector<unsigned char> image(pixels, pixels + expected);

  // --- Apply /Decode mapping -----------------------------------------------
  if(params.has_decode && !params.decode.empty() &&
     static_cast<int>(params.decode.size()) >= 2 * ncomp)
  {
    for(std::size_t y = 0; y < h; ++y)
    {
      unsigned char* row = &image[y * stride];
      for(std::size_t x = 0; x < w; ++x)
      {
        for(int c = 0; c < ncomp; ++c)
        {
          double dmin = params.decode[2 * c + 0];
          double dmax = params.decode[2 * c + 1];
          row[x * ncomp + c] = apply_decode_component(
              row[x * ncomp + c], dmin, dmax);
        }
      }
    }
  }

  // --- Encode as JPEG to memory --------------------------------------------
  unsigned char* outbuf  = nullptr;
  unsigned long  outsize = 0;

  jpeg_compress_struct cinfo{};
  jpeg_error_longjmp cjerr{};
  cinfo.err = jpeg_std_error(&cjerr);
  cjerr.error_exit = jpeg_error_exit_longjmp;
  cjerr.output_message = jpeg_output_message_loguru;
  jpeg_create_compress(&cinfo);

  if(setjmp(cjerr.jmp))
  {
    jpeg_destroy_compress(&cinfo);
    if(outbuf) free(outbuf);
    return {};
  }

  jpeg_mem_dest(&cinfo, &outbuf, &outsize);

  cinfo.image_width      = static_cast<JDIMENSION>(w);
  cinfo.image_height     = static_cast<JDIMENSION>(h);
  cinfo.input_components = ncomp;

  if(params.color_space == ColorSpace::CMYK)
    cinfo.in_color_space = JCS_CMYK;
  else
    cinfo.in_color_space = (ncomp == 1) ? JCS_GRAYSCALE : JCS_RGB;

  jpeg_set_defaults(&cinfo);
  jpeg_set_quality(&cinfo, 90, TRUE);
  jpeg_start_compress(&cinfo, TRUE);

  for(std::size_t y = 0; y < h; ++y)
  {
    JSAMPROW row[1] = { &image[y * stride] };
    jpeg_write_scanlines(&cinfo, row, 1);
  }

  jpeg_finish_compress(&cinfo);
  jpeg_destroy_compress(&cinfo);

  std::vector<unsigned char> result(outbuf, outbuf + outsize);
  free(outbuf);

  return result;
}

// ---------------------------------------------------------------------------
// decode_jpeg_to_raw_pixels
// ---------------------------------------------------------------------------
// Decompresses a JPEG from memory and returns the raw interleaved pixel
// bytes (e.g. R G B R G B … for RGB).  Applies the PDF /Decode mapping
// after decompression.  Returns an empty vector on failure.
//
// This is used by the bitmap pipeline to obtain raw pixel data from
// /DCTDecode streams when QPDF cannot provide a pre-decoded buffer (e.g.
// in thread-safe page mode).
// ---------------------------------------------------------------------------
inline decoded_jpeg_result decode_jpeg_to_raw_pixels(
    unsigned char const* data, std::size_t size,
    jpeg_parameters const& params)
{
  if(not data or size == 0) { return {}; }

  const std::size_t soi = find_jpeg_soi_offset(data, size);
  if(soi == size)
    {
      LOG_S(WARNING) << "decode_jpeg_to_raw_pixels"
                     << ": JPEG SOI marker not found, skipping";
      return {};
    }
  if(soi > 0)
    {
      LOG_S(INFO) << "decode_jpeg_to_raw_pixels"
                  << ": found JPEG SOI marker at offset " << soi
                  << ", skipping leading bytes";
      data += soi;
      size -= soi;
    }

  auto try_decode = [&](bool force_output_cs,
                        J_COLOR_SPACE requested_out_cs,
                        char const* attempt_name) -> decoded_jpeg_result
  {
    jpeg_decompress_struct dinfo{};
    jpeg_error_longjmp jerr{};
    dinfo.err = jpeg_std_error(&jerr);
    jerr.error_exit = jpeg_error_exit_longjmp;
    jerr.output_message = jpeg_output_message_loguru;
    jpeg_create_decompress(&dinfo);

    if(setjmp(jerr.jmp))
      {
        LOG_S(WARNING) << "decode_jpeg_to_raw_pixels"
                       << ": decode attempt failed: " << attempt_name;
        jpeg_destroy_decompress(&dinfo);
        return {};
      }

    jpeg_mem_src(&dinfo, const_cast<unsigned char*>(data),
                 static_cast<unsigned long>(size));

    if(JPEG_HEADER_OK != jpeg_read_header(&dinfo, TRUE))
      {
        LOG_S(WARNING) << "decode_jpeg_to_raw_pixels"
                       << ": jpeg_read_header failed for attempt " << attempt_name;
        jpeg_destroy_decompress(&dinfo);
        return {};
      }

    LOG_S(INFO) << "decode_jpeg_to_raw_pixels"
                << ": attempt=" << attempt_name
                << " jpeg_color_space=" << dinfo.jpeg_color_space
                << " num_components=" << dinfo.num_components
                << " image_width=" << dinfo.image_width
                << " image_height=" << dinfo.image_height
                << " saw_Adobe_marker=" << (dinfo.saw_Adobe_marker ? "true" : "false")
                << " requested_pdf_cs=" << color_space_name(params.color_space);

    // The image dictionary's colour space is supposed to agree with the data
    // (ISO 32000-1, 8.9.5.1). When it does not -- a /DeviceRGB dictionary over
    // a four-component Adobe JPEG, say -- the data is what there is to decode,
    // so the dictionary's request is dropped rather than asked of libjpeg,
    // which would refuse the conversion and fail the whole attempt.
    if(force_output_cs
       and not can_request_color_space(params.color_space, dinfo.num_components))
      {
        LOG_S(WARNING) << "decode_jpeg_to_raw_pixels"
                       << ": /ColorSpace " << color_space_name(params.color_space)
                       << " does not match the JPEG's " << dinfo.num_components
                       << " components -- decoding in the JPEG's own colour space";
        force_output_cs = false;
      }

    if(force_output_cs)
      {
        dinfo.out_color_space = requested_out_cs;
      }

    if(params.scale_denom > 1)
      {
        dinfo.scale_num   = 1;
        dinfo.scale_denom = static_cast<unsigned int>(params.scale_denom);
      }

    LOG_S(INFO) << "decode_jpeg_to_raw_pixels"
                << ": attempt=" << attempt_name
                << " out_color_space(before start)=" << dinfo.out_color_space
                << " scale=1/" << params.scale_denom;

    jpeg_start_decompress(&dinfo);

    decoded_jpeg_result result;
    result.width        = static_cast<int>(dinfo.output_width);
    result.height       = static_cast<int>(dinfo.output_height);
    result.components   = dinfo.output_components;
    result.adobe_marker = (dinfo.saw_Adobe_marker != 0);
    result.color_space = (result.components == 1) ? ColorSpace::Gray
                       : (result.components == 3) ? ColorSpace::RGB
                       : (result.components == 4) ? ColorSpace::CMYK
                                                  : ColorSpace::Unknown;

    const std::size_t stride =
      static_cast<std::size_t>(result.width) * static_cast<std::size_t>(result.components);

    LOG_S(INFO) << "decode_jpeg_to_raw_pixels"
                << ": attempt=" << attempt_name
                << " decompressed w=" << result.width
                << " h=" << result.height
                << " ncomp=" << result.components
                << " inferred_cs=" << color_space_name(result.color_space)
                << " out_color_space(after start)=" << dinfo.out_color_space;

    result.pixels.resize(static_cast<std::size_t>(result.height) * stride);

    if(not read_jpeg_scanlines(dinfo, jerr, result.pixels.data(), stride))
      {
        LOG_S(WARNING) << "decode_jpeg_to_raw_pixels"
                       << ": decode attempt failed: " << attempt_name;
        jpeg_destroy_decompress(&dinfo);
        return {};
      }
    jpeg_destroy_decompress(&dinfo);

    if(params.has_decode and not params.decode.empty() and
       static_cast<int>(params.decode.size()) >= 2 * result.components)
      {
        for(std::size_t y = 0; y < static_cast<std::size_t>(result.height); ++y)
          {
            unsigned char* row = &result.pixels[y * stride];
            for(std::size_t x = 0; x < static_cast<std::size_t>(result.width); ++x)
              {
                for(int c = 0; c < result.components; ++c)
                  {
                    double dmin = params.decode[2 * c + 0];
                    double dmax = params.decode[2 * c + 1];
                    row[x * result.components + c] = apply_decode_component(
                        row[x * result.components + c], dmin, dmax);
                  }
              }
          }
      }

    return result;
  };

  J_COLOR_SPACE requested_out_cs = JCS_UNKNOWN;
  bool have_requested_out_cs = true;
  switch(params.color_space)
    {
      case ColorSpace::Gray: { requested_out_cs = JCS_GRAYSCALE; break; }
      case ColorSpace::RGB:  { requested_out_cs = JCS_RGB;       break; }
      case ColorSpace::CMYK: { requested_out_cs = JCS_CMYK;      break; }
      default: { have_requested_out_cs = false; break; }
    }

  if(have_requested_out_cs)
    {
      auto decoded = try_decode(true, requested_out_cs, "requested-pdf-color-space");
      if(not decoded.empty())
        {
          return decoded;
        }
    }

  LOG_S(INFO) << "decode_jpeg_to_raw_pixels"
              << ": retrying with native libjpeg output color space";
  return try_decode(false, JCS_UNKNOWN, "native-libjpeg");
}

inline decoded_jpeg_result decode_pdf_jpeg_stream_to_raw_pixels(
    unsigned char const* data, std::size_t size,
    bool has_flate_decode,
    jpeg_parameters const& params)
{
  auto pixels = decode_jpeg_to_raw_pixels(data, size, params);
  if(not pixels.empty() || not has_flate_decode)
    {
      return pixels;
    }

  auto inflated = inflate_pdf_stream(data, size);
  if(inflated.empty())
    {
      return {};
    }

  LOG_S(INFO) << "decode_pdf_jpeg_stream_to_raw_pixels"
              << ": inflated /FlateDecode wrapper before libjpeg";
  return decode_jpeg_to_raw_pixels(inflated.data(), inflated.size(), params);
}

} // namespace jpeg
} // namespace pdflib
