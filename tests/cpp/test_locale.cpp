// SPDX-License-Identifier: MIT
//
// Locale (step 2d, D-K9): under a comma-decimal LC_NUMERIC the parser and the
// editor give the same results as under "C", and leave the locale as it was.
// Without arguments it checks a generated PDF with real numbers; given PDF
// paths, it compares the parse of every page of each.

#include <array>
#include <clocale>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <regex>
#include <span>
#include <string>
#include <vector>

#include <engine/docling_editor.h>
#include <engine/docling_threaded_parser.h>

namespace
{
  // ctest's SKIP_RETURN_CODE
  constexpr int skipped = 77;

  void require(bool condition, const std::string& message)
  {
    if(not condition)
      {
        std::cerr << message << std::endl;
        std::exit(EXIT_FAILURE);
      }
  }

  // `what` and where `actual` first differs from `expected`, or empty if equal.
  std::string difference(const std::string& what, const std::string& expected, const std::string& actual)
  {
    if(actual == expected)
      {
        return {};
      }
    std::size_t at = 0;
    while(at < expected.size() and at < actual.size() and expected[at] == actual[at])
      {
        at++;
      }
    const std::size_t from = at < 60 ? 0 : at - 60;
    return what + " differs at byte " + std::to_string(at) + ":\n  expected ..." + expected.substr(from, 120)
      + "\n  actual   ..." + actual.substr(from, 120);
  }

  std::string stream_object(const std::string& dictionary, const std::string& data)
  {
    return "<< " + dictionary + " /Length " + std::to_string(data.size()) + " >>\nstream\n"
      + data + "\nendstream";
  }

  std::string build_pdf(const std::vector<std::string>& objects)
  {
    std::string pdf = "%PDF-1.7\n";
    std::vector<std::size_t> offsets;
    for(std::size_t i = 0; i < objects.size(); i++)
      {
        offsets.push_back(pdf.size());
        pdf += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
      }

    const std::size_t xref = pdf.size();
    pdf += "xref\n0 " + std::to_string(objects.size() + 1) + "\n0000000000 65535 f \n";
    for(std::size_t offset : offsets)
      {
        char line[32];
        std::snprintf(line, sizeof(line), "%010zu 00000 n \n", offset);
        pdf += line;
      }
    pdf += "trailer\n<< /Size " + std::to_string(objects.size() + 1)
      + " /Root 1 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
    return pdf;
  }

  // Real numbers in the page boxes, /UserUnit, a Type3 /FontMatrix, the text
  // state, a form widget's /Rect and its /DA font size, and a link's /Rect.
  // Two pages, so the parser copies each page into a PDF of its own.
  std::string real_number_pdf()
  {
    return build_pdf({
        "<< /Type /Catalog /Pages 2 0 R /AcroForm << /Fields [6 0 R] /DA (/Helv 0 Tf 0 g)"
        " /DR << /Font << /Helv 5 0 R >> >> >> >>",
        "<< /Type /Pages /Kids [3 0 R 10 0 R] /Count 2 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612.5 792.25]"
        " /TrimBox [10.5 10.25 600.75 780.5] /UserUnit 1.5"
        " /Resources << /Font << /F1 5 0 R /T3 7 0 R >> >> /Contents 4 0 R /Annots [6 0 R 9 0 R] >>",
        stream_object("", "BT /F1 12.5 Tf 0.25 Tc 72.5 700.25 Td (Hello world) Tj ET\n"
                          "BT /T3 10.5 Tf 72.5 650.5 Td (aa) Tj ET"),
        "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>",
        "<< /Type /Annot /Subtype /Widget /FT /Tx /T (name) /V (value) /F 4 /P 3 0 R"
        " /Rect [100.5 600.25 300.75 620.5] /DA (/Helv 10.5 Tf 0 g) >>",
        "<< /Type /Font /Subtype /Type3 /FontBBox [0 0 750 750] /FontMatrix [0.001 0 0 0.001 0 0]"
        " /CharProcs << /a 8 0 R >> /Encoding << /Type /Encoding /Differences [97 /a] >>"
        " /FirstChar 97 /LastChar 97 /Widths [750.5] /Resources << >> >>",
        stream_object("", "750.5 0 0 0 750 750 d1 0 0 750 750 re f"),
        "<< /Type /Annot /Subtype /Link /Rect [72.5 690.25 140.75 712.5]"
        " /A << /S /URI /URI (https://example.com/) >> >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300.5 400.25] >>",
      });
  }

  std::string parse(const std::string& pdf)
  {
    docling::docling_threaded_parser parser("fatal", 2, 4, {});
    const auto bytes = std::as_bytes(std::span(pdf.data(), pdf.size()));
    require(parser.load_document_from_bytesio("pdf", bytes, std::nullopt), "the PDF did not load");
    const std::string pages = std::to_string(parser.number_of_pages("pdf"));

    std::map<int, std::string> results;
    while(parser.has_tasks())
      {
        auto result = parser.get_task();
        require(result.success, "page " + std::to_string(result.page_number) + ": " + result.error_message);
        auto json = result.page_decoder->get(parser.get_decode_config());
        json.erase("timings");
        json["widgets"] = result.page_decoder->get_page_widgets().get();
        json["hyperlinks"] = result.page_decoder->get_page_hyperlinks().get();
        results[result.page_number] = json.dump();
      }
    parser.unload_all_documents();

    std::string all = pages + "\n";
    for(const auto& [page, json] : results)
      {
        all += std::to_string(page) + ": " + json + "\n";
      }
    return all;
  }

  std::string parse_file(const char* path)
  {
    auto buffer = utils::filesystem::read_binary_file(path);
    return parse(*buffer);
  }

  std::string box(const std::array<double, 4>& values)
  {
    return nlohmann::json(values).dump();
  }

  // Reads and edits through QPDF's page, annotation and form helpers, then writes.
  std::string edit(const std::string& pdf)
  {
    docling::docling_editor editor("fatal");
    require(editor.open_buffer(std::make_shared<std::string>(pdf), std::nullopt), "the editor did not open the PDF");
    require(editor.page_count() == 2, "unexpected page count");

    auto info = editor.page_info(0, editor.generation());
    std::string all = box(info.get_media_box()) + box(info.get_trim_box())
      + nlohmann::json(info.get_user_unit()).dump() + "\n" + editor.form().dump() + "\n";

    editor.set_form_values({{"name", "2.5"}}, false);
    editor.overlay_page(0, editor.generation(), editor.get_source(), 0, false, true,
                        {1, 0, 0, 1, 0, 0}, false, false);
    editor.scale_page(0, editor.generation(), 1.5, 0.75);
    all += editor.form().dump() + "\n";
    editor.flatten_annotations();

    // QPDF's /ID changes with every write
    std::string written = *editor.write_to_memory();
    all += std::regex_replace(written, std::regex("/ID \\[<[0-9a-f]+><[0-9a-f]+>\\]"), "/ID");
    return all;
  }

  // A throw under the comma locale is a difference, not a crash.
  template<typename function_type>
  std::string or_exception(function_type&& function)
  {
    try
      {
        return function();
      }
    catch(const std::exception& exc)
      {
        return std::string("exception: ") + exc.what();
      }
  }

  // The calls above leave this thread on the process locale.
  void require_thread_locale_restored()
  {
#if defined(_WIN32)
    require(_configthreadlocale(0) == _DISABLE_PER_THREAD_LOCALE, "the thread locale was not restored");
#else
    require(uselocale(static_cast<locale_t>(0)) == LC_GLOBAL_LOCALE, "the thread locale was not restored");
#endif
  }

  const char* use_comma_locale()
  {
    for(const char* name : {"de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8", "fr_FR.utf8",
                            "pt_BR.UTF-8", "pt_BR.utf8", "es_ES.UTF-8", "es_ES.utf8"})
      {
        if(std::setlocale(LC_NUMERIC, name) != nullptr and *std::localeconv()->decimal_point == ',')
          {
            return name;
          }
      }
    std::setlocale(LC_NUMERIC, "C");
    return nullptr;
  }
}

int main(int argc, char** argv)
{
  require(std::string(std::setlocale(LC_NUMERIC, nullptr)) == "C", "the test must start in the C locale");
  const std::string pdf = real_number_pdf();

  std::vector<std::string> expected;
  for(int i = 1; i < argc; i++)
    {
      expected.push_back(parse_file(argv[i]));
    }
  const std::string expected_parse = parse(pdf);
  const std::string expected_edit = edit(pdf);

  require_thread_locale_restored();
  const char* comma = use_comma_locale();
  if(comma == nullptr)
    {
      std::cout << "SKIPPED: no comma-decimal locale installed (tried de_DE, fr_FR, pt_BR, es_ES)" << std::endl;
      return skipped;
    }

  int differences = 0;
  for(int i = 1; i < argc; i++)
    {
      if(or_exception([&] { return parse_file(argv[i]); }) != expected[i - 1])
        {
          std::cerr << "parse differs under " << comma << ": " << argv[i] << std::endl;
          differences++;
        }
    }
  require(differences == 0, std::to_string(differences) + " of " + std::to_string(argc - 1) + " files differ");
  const std::string parse_difference = difference("the parse", expected_parse, or_exception([&] { return parse(pdf); }));
  const std::string edit_difference = difference("the edit", expected_edit, or_exception([&] { return edit(pdf); }));
  require(parse_difference.empty() and edit_difference.empty(),
          std::string("under ") + comma + ": " + parse_difference + "\n" + edit_difference);

  require(std::string(std::setlocale(LC_NUMERIC, nullptr)) == comma, "the process locale changed");
  require(*std::localeconv()->decimal_point == ',', "the decimal point changed");
  require_thread_locale_restored();
  std::cout << "ok under " << comma << std::endl;
  return EXIT_SUCCESS;
}
