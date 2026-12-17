// SPDX-License-Identifier: MIT

// Built with find_package(DoclingPdf) against an installed prefix: prints the version and the page count.

#include <iostream>

#include <docling_pdf.hpp>

int main(int argc, char** argv)
{
  if(argc != 2)
    {
      std::cerr << "usage: cpp_consumer <pdf>\n";
      return 2;
    }
  docling_pdf::Parser parser;
  const auto doc = parser.load(docling_pdf::Source::from_file(argv[1]));
  std::cout << docling_pdf::version() << " " << parser.page_count(doc) << "\n";
  return 0;
}
