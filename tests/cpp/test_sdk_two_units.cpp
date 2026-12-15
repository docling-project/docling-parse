// SPDX-License-Identifier: MIT

// Two translation units include include/docling_pdf.hpp and link into one program (the other one is
// test_sdk_two_units_other.cpp). A function defined in the header outside its class without `inline` would be
// defined in both, and the link fails with a duplicate symbol.
//
//   sdk_two_units

#include <docling_pdf.hpp>

#include <cstdio>
#include <string>

std::string error_message_from_other_unit();

int main()
{
  const docling_pdf::Error here(docling_pdf::ErrorCategory::io, "here");
  if(std::string(here.what()) != "here" or error_message_from_other_unit() != "there")
    {
      std::fprintf(stderr, "FAIL: an Error built in one unit reads differently in the other\n");
      return 1;
    }
  std::puts("sdk_two_units: ok");
  return 0;
}
