// SPDX-License-Identifier: MIT

// The second translation unit of sdk_two_units (see test_sdk_two_units.cpp).

#include <docling_pdf.hpp>

#include <string>

std::string error_message_from_other_unit()
{
  return docling_pdf::Error(docling_pdf::ErrorCategory::io, "there").what();
}
