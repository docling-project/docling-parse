// SPDX-License-Identifier: MIT
// The CLI's page selection (scoping review/cli-scoping.md §1.4): a comma list of N, A-B and A-, 1-based.

#ifndef DOCLING_PDF_CLI_SELECTION_H
#define DOCLING_PDF_CLI_SELECTION_H

#include <docling_pdf.hpp>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace docling_pdf_cli
{
  struct PageRange
  {
    int first = 1;
    std::optional<int> last; // nullopt: "A-", to the last page
  };

  using Selection = std::vector<PageRange>;

  namespace detail
  {
    inline int page_number(std::string_view digits, std::string_view whole)
    {
      if(digits.empty() or digits.size() > 10 or not std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' and c <= '9'; }))
        {
          throw docling_pdf::InvalidArgumentError("bad page selection '" + std::string(whole) + "'");
        }
      const std::int64_t n = std::stoll(std::string(digits));
      if(n < 1 or n > std::numeric_limits<std::int32_t>::max())
        {
          throw docling_pdf::InvalidArgumentError("bad page selection '" + std::string(whole) + "': pages are 1-based");
        }
      return static_cast<int>(n);
    }
  }

  // A syntax error is InvalidArgumentError (status 20): 0, B < A, an empty item, anything but digits, '-' and ','.
  inline Selection parse_selection(std::string_view text)
  {
    Selection out;
    std::size_t start = 0;
    while(true)
      {
        const std::size_t comma = text.find(',', start);
        const std::string_view item = text.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
        const std::size_t dash = item.find('-');
        PageRange r;
        if(dash == std::string_view::npos) { r.first = detail::page_number(item, text), r.last = r.first; }
        else
          {
            r.first = detail::page_number(item.substr(0, dash), text);
            if(dash + 1 < item.size()) { r.last = detail::page_number(item.substr(dash + 1), text); }
            if(r.last and *r.last < r.first)
              {
                throw docling_pdf::InvalidArgumentError("bad page selection '" + std::string(text) + "': a range A-B needs A <= B");
              }
          }
        out.push_back(r);
        if(comma == std::string_view::npos) { break; }
        start = comma + 1;
      }
    return out;
  }

  // The pages in the given order, repeats kept (append's page_nos). "A-" ends at the last page; a range past the
  // document keeps its first page past the end and stops there, so the caller or the API refuses it and a huge range
  // allocates nothing.
  inline std::vector<int> expand_selection(const Selection& selection, int page_count)
  {
    std::vector<int> pages;
    for(const PageRange& r : selection)
      {
        const int last = r.last.value_or(std::max(page_count, r.first));
        for(std::int64_t p = r.first; p <= last; ++p)
          {
            pages.push_back(static_cast<int>(p));
            if(p > page_count) { break; }
          }
      }
    return pages;
  }

  // A read's selection: sorted and de-duplicated, as PageRequest.pages (spec §6.1); every page without one.
  inline std::vector<int> read_pages(const std::optional<Selection>& selection, int page_count)
  {
    if(not selection)
      {
        std::vector<int> all(static_cast<std::size_t>(std::max(page_count, 0)));
        for(std::size_t i = 0; i < all.size(); ++i) { all[i] = static_cast<int>(i) + 1; }
        return all;
      }
    std::vector<int> pages = expand_selection(*selection, page_count);
    std::sort(pages.begin(), pages.end());
    pages.erase(std::unique(pages.begin(), pages.end()), pages.end());
    return pages;
  }
}

#endif
