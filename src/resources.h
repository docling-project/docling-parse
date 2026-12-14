//-*-C++-*-
// SPDX-License-Identifier: MIT

#ifndef RESOURCE_UTILS_H_
#define RESOURCE_UTILS_H_

#include <filesystem>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define LOGURU_WITH_STREAMS 1
#include <loguru.hpp>

#include <parse/utils/utf8_path.h>

// The asset folder (cmap-resources, encodings, fonts, glyphs). Looked up once
// per process on first use: set_resources_dir, else DOCLING_PDF_RESOURCES,
// else resources_relative_path beside the loaded binary holding this code,
// else ../share/docling-pdf/resources_relative_path from that binary's folder.
class resource_utils
{
public:

  const static inline std::filesystem::path resources_relative_path = "pdf_resources";

public:

  // Startup only: the font tables read the folder once per process, so a call
  // after the first engine is constructed changes nothing (dpdf_set_resources_dir refuses it).
  static bool set_resources_dir(std::filesystem::path path)
  {
    resources_dir() = path;
    return std::filesystem::exists(path);
  }

  static std::filesystem::path get_resources_dir(bool verify=true)
  {
    const std::filesystem::path dir = resources_dir();

    if(verify and (not std::filesystem::exists(dir)))
      {
        LOG_S(ERROR) << __FILE__ << ":" << __LINE__ << "\t"
                     << "resources-dir does not exist ..." << "\n";
      }

    return dir;
  }

  // Folder of the shared library or executable this code is linked into: the
  // libdocling_pdf in the wheel. Empty if the platform cannot tell.
  static std::filesystem::path loaded_binary_dir()
  {
#if defined(_WIN32)
    HMODULE module = nullptr;
    if(not GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(&resource_utils::loaded_binary_dir),
                              &module))
      {
        return {};
      }

    std::wstring name(MAX_PATH, L'\0');
    while(true)
      {
        const DWORD size = GetModuleFileNameW(module, name.data(), static_cast<DWORD>(name.size()));
        if(size == 0) { return {}; }
        if(size < name.size()) { name.resize(size); break; }
        name.resize(2 * name.size()); // truncated
      }
    return std::filesystem::path(name).parent_path();
#else
    Dl_info info;
    if(dladdr(reinterpret_cast<void*>(&resource_utils::loaded_binary_dir), &info) == 0 or
       info.dli_fname == nullptr)
      {
        return {};
      }
    return std::filesystem::path(info.dli_fname).parent_path();
#endif
  }

private:

  static std::filesystem::path& resources_dir()
  {
    static std::filesystem::path dir = default_resources_dir();
    return dir;
  }

  static std::filesystem::path default_resources_dir()
  {
    if(auto path = utils::filesystem::getenv_path("DOCLING_PDF_RESOURCES"))
      {
        return *path;
      }
    const std::filesystem::path dir = loaded_binary_dir();
    const std::filesystem::path beside = dir / resources_relative_path;
    // The native install keeps the assets in <prefix>/share/docling-pdf, the library in lib/, lib64/ or bin/ (Q164).
    const std::filesystem::path shared = dir / ".." / "share" / "docling-pdf" / resources_relative_path;
    std::error_code ec; // an unreadable folder counts as missing, as before
    if(not dir.empty() and not std::filesystem::exists(beside, ec) and std::filesystem::exists(shared, ec))
      {
        return shared;
      }
    return beside;
  }
};

#endif
