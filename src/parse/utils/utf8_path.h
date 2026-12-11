// SPDX-License-Identifier: MIT

#ifndef PDF_UTILS_UTF8_PATH_H
#define PDF_UTILS_UTF8_PATH_H

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>

namespace utils
{
  namespace filesystem
  {
    // Python and the parser's string paths use UTF-8. On Windows a native
    // filesystem path is wide, and narrow file opens use the ANSI codepage.
    inline std::filesystem::path from_utf8(const std::string& value)
    {
      return std::filesystem::path(std::u8string(value.begin(), value.end()));
    }

    inline std::string to_utf8(const std::filesystem::path& value)
    {
      const auto utf8 = value.u8string();
      return std::string(utf8.begin(), utf8.end());
    }

    // Read wide on Windows: narrow getenv() yields ANSI-codepage bytes, which
    // libstdc++ re-decodes as UTF-8 and rejects non-ASCII (docling-parse#354).
    inline std::optional<std::filesystem::path> getenv_path(const char* name)
    {
#if defined(_WIN32)
      // Variable names are ASCII; widen them without a codepage conversion.
      const std::wstring wide_name(name, name + std::char_traits<char>::length(name));
      const wchar_t* value = _wgetenv(wide_name.c_str());
      if (value == nullptr or value[0] == L'\0') { return std::nullopt; }
      return std::filesystem::path(value);
#else
      const char* value = std::getenv(name);
      if (value == nullptr or value[0] == '\0') { return std::nullopt; }
      return std::filesystem::path(value);
#endif
    }
  }
}

#endif
