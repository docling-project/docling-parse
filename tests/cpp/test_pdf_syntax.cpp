// SPDX-License-Identifier: MIT
//
// The C layer's JSON dictionary converter (4f.2 (a), src/capi/pdf_syntax.h) against today's Python: each
// expected text is docling_pdf/_pdf_document.py's _pdf_syntax(dict(json.loads(input))) at 4f.2's base
// (computed with .venv/bin/python -I; "!" is an error there, a refusal here). Run in the C locale and,
// when one is installed, a comma-decimal one: numbers do not follow LC_NUMERIC.

#include <clocale>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include <capi/pdf_syntax.h>

namespace
{
  const std::vector<std::pair<std::string, std::string>> cases = {
    {R"~({"/Subtype": "/Text", "/Rect": [50, 700, 70, 720], "/Contents": "Note"})~", R"~(<< /Subtype /Text /Rect [50 700 70 720] /Contents <4e6f7465> >>)~"},
    {R"~({"Subtype": "/Link", "/Border": [0, 0, 0], "/A": {"/Type": "/Action", "/S": "/URI", "/URI": "/x"}})~", R"~(<< /Subtype /Link /Border [0 0 0] /A << /Type /Action /S /URI /URI <2f78> >> >>)~"},
    {R"~({"/Contents": "/not a name", "/T": "/t", "/Lang": "/l", "/X": "/a name"})~", R"~(<< /Contents <2f6e6f742061206e616d65> /T <2f74> /Lang <2f6c> /X /a#20name >>)~"},
    {R"~({"/Contents": ["/in a list is a name", "text"]})~", R"~(<< /Contents [/in#20a#20list#20is#20a#20name <74657874>] >>)~"},
    {R"~({"/A": {"/Contents": {"/B": "/n"}}})~", R"~(<< /A << /Contents << /B /n >> >> >>)~"},
    {R"~({"/N": null, "/T": true, "/F": false, "/I": 42, "/M": -7, "/Z": -0, "/U": 18446744073709551615})~", R"~(<< /N null /T true /F false /I 42 /M -7 /Z 0 /U 18446744073709551615 >>)~"},
    {R"~({"/Big": 123456789012345678901234567890, "/Neg": -123456789012345678901234567890})~", R"~(<< /Big 123456789012345678901234567890 /Neg -123456789012345678901234567890 >>)~"},
    {R"~({"/R": 1.0, "/S": 0.5, "/T": 1e2, "/U": -0.0, "/V": 1e-7, "/W": 0.0000005, "/X": 0.0000015, "/Y": 2.5e-6, "/Z": 123.4567891})~", R"~(<< /R 1 /S 0.5 /T 100 /U -0 /V 0 /W 0 /X 0.000002 /Y 0.000003 /Z 123.456789 >>)~"},
    {R"~({"/Q": 1e300, "/P": -1.5e-300, "/O": 0.1, "/N": 3.14159265358979})~", R"~(<< /Q 1000000000000000052504760255204420248704468581108159154915854115511802457988908195786371375080447864043704443832883878176942523235360430575644792184786706982848387200926575803737830233794788090059368953234970799945081119038967640880074652742780142494579258788820056842838115669472196386865459400540160 /P -0 /O 0.1 /N 3.141593 >>)~"},
    {R"~({"/Contents": "café", "/X": "€", "/E": "😀", "/A": "", "/Z": "a\u0000b"})~", R"~(<< /Contents <feff00630061006600e9> /X <feff20ac> /E <feffd83dde00> /A <> /Z <610062> >>)~"},
    {R"~({"/Contents": "()\\<>\n"})~", R"~(<< /Contents <28295c3c3e0a> >>)~"},
    {R"~({"/X": "/café #/()<>[]{}%", "/Y": "/a b"})~", R"~(<< /X /caf#c3#a9#20#23#2f#28#29#3c#3e#5b#5d#7b#7d#25 /Y /a#20b >>)~"},
    {R"~({"café": 1, "//dbl": 2, "a#b": 3})~", R"~(<< /caf#c3#a9 1 /#2fdbl 2 /a#23b 3 >>)~"},
    {R"~({"/A": [], "/B": {}, "/C": [[1, [2]], {"/D": []}]})~", R"~(<< /A [] /B <<  >> /C [[1 [2]] << /D [] >>] >>)~"},
    {R"~({})~", R"~(<<  >>)~"},
    {R"~({"/A": 1, "/B": 2, "/A": 3})~", R"~(<< /A 3 /B 2 >>)~"},
    {R"~(  {"/A": 1}  )~", R"~(<< /A 1 >>)~"},
    {R"~({"/X": "/"})~", R"~(!)~"},
    {R"~({"": 1})~", R"~(!)~"},
    {R"~({"/": 1})~", R"~(!)~"},
    {R"~({"/X": NaN})~", R"~(!)~"},
    {R"~({"/X": 1e400})~", R"~(!)~"},
    {R"~({"/X": "\ud800"})~", R"~(!)~"},
    {R"~([["/Subtype", "/Text"]])~", R"~(!)~"},
    {R"~("text")~", R"~(!)~"},
    {R"~({"/X": 1,})~", R"~(!)~"},
    {R"~({"/X": 1} x)~", R"~(!)~"},
    {R"~()~", R"~(!)~"},
    // not in Python (an int is never this deep there): nesting past qpdf's 499 levels is refused first
    {std::string(499, '[').insert(0, "{\"/A\": ") + std::string(499, ']') + "}", "!"},
  };

  int run(const char* locale)
  {
    int failures = 0;
    for(const auto& [input, expected] : cases)
      {
        std::string got;
        try
          {
            got = dpdf_syntax::dictionary(input);
          }
        catch(const dpdf_syntax::refused&)
          {
            got = "!";
          }
        if(got != expected)
          {
            std::fprintf(stderr, "FAIL (%s) %s\n  got      %s\n  expected %s\n", locale, input.c_str(), got.c_str(),
                         expected.c_str());
            ++failures;
          }
      }
    return failures;
  }
}

int main()
{
  int failures = run("C");
  for(const char* name : {"de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8", "fr_FR.utf8"})
    {
      if(std::setlocale(LC_ALL, name) != nullptr)
        {
          failures += run(name);
          break;
        }
    }
  std::printf("%zu cases, %d failures\n", cases.size(), failures);
  return failures == 0 ? 0 : 1;
}
