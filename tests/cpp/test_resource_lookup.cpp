// SPDX-License-Identifier: MIT

// Asset lookup order (ledger L24): set_resources_dir, then DOCLING_PDF_RESOURCES,
// then pdf_resources beside the loaded binary. The lookup runs once per
// process, so ctest runs each case in its own process.

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include <parse.h>

namespace
{
  namespace fs = std::filesystem;

  void require(bool condition, const std::string& message)
  {
    if(not condition)
      {
        std::cerr << message << std::endl;
        std::exit(EXIT_FAILURE);
      }
  }

  bool same(const fs::path& lhs, const fs::path& rhs)
  {
    return fs::weakly_canonical(lhs) == fs::weakly_canonical(rhs);
  }
}

int main(int argc, char** argv)
{
  require(argc == 3, "usage: resource_lookup env|library <expected directory>");
  const std::string mode = argv[1];
  const fs::path expected = argv[2];
  const fs::path found = resource_utils::get_resources_dir(false);

  if(mode == "env")
    {
      require(utils::filesystem::getenv_path("DOCLING_PDF_RESOURCES").has_value(),
              "DOCLING_PDF_RESOURCES is not set");
      require(same(found, expected), "the environment variable was not used: " + found.string());
      require(fs::is_directory(found / "glyphs"), "no assets in " + found.string());

      // The C++ setter comes first.
      const fs::path other = expected.parent_path();
      require(resource_utils::set_resources_dir(other), "set_resources_dir rejected an existing folder");
      require(same(resource_utils::get_resources_dir(false), other), "set_resources_dir was ignored");
    }
  else if(mode == "library")
    {
      require(not utils::filesystem::getenv_path("DOCLING_PDF_RESOURCES").has_value(),
              "DOCLING_PDF_RESOURCES must be unset for this case");
      require(same(resource_utils::loaded_binary_dir(), expected),
              "loaded_binary_dir is not the executable's folder: " + resource_utils::loaded_binary_dir().string());
      require(same(found, expected / "pdf_resources"), "not the folder beside the binary: " + found.string());
      require(fs::is_directory(found / "glyphs"), "no assets in " + found.string());
    }
  else
    {
      require(false, "unknown mode " + mode);
    }
}
