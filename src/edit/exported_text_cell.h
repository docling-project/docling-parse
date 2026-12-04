//-*-C++-*-

#ifndef PDF_EXPORTED_TEXT_CELL_H
#define PDF_EXPORTED_TEXT_CELL_H

#include <array>
#include <string>

namespace pdflib
{
  // One text cell of a page (a glyph, a word or a line), detached from the
  // page decoder that produced it: its text, where it sits on the page and
  // whether it leaves ink there.
  class pdf_exported_text_cell
  {
  public:

    // r_x0, r_y0, r_x1, r_y1, r_x2, r_y2, r_x3, r_y3: the corners of the
    // cell's rotated rectangle in page coordinates (origin bottom left), as
    // page_item<PAGE_CELL> holds them.
    typedef std::array<double, 8> rect_type;

    pdf_exported_text_cell();
    pdf_exported_text_cell(const std::string& text_,
                           const rect_type& rect_,
                           const std::string& visibility_,
                           int rendering_mode_,
                           const std::string& font_name_);

    const std::string& get_text() const;
    const rect_type& get_rect() const;

    // to_string(text_visibility_name): "painted", "invisible", "clip-only",
    // "clipped-out", "transparent" or "occluded".
    const std::string& get_visibility() const;

    // Text rendering mode (Tr, ISO 32000-1 9.3.6) of the cell's first glyph.
    int get_rendering_mode() const;

    const std::string& get_font_name() const;

  private:

    std::string text;
    rect_type rect;

    std::string visibility;
    int rendering_mode;

    std::string font_name;
  };

  inline pdf_exported_text_cell::pdf_exported_text_cell():
    text(""),
    rect({0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0}),
    visibility("painted"),
    rendering_mode(0),
    font_name("")
  {}

  inline pdf_exported_text_cell::pdf_exported_text_cell(const std::string& text_,
                                                        const rect_type& rect_,
                                                        const std::string& visibility_,
                                                        int rendering_mode_,
                                                        const std::string& font_name_):
    text(text_),
    rect(rect_),
    visibility(visibility_),
    rendering_mode(rendering_mode_),
    font_name(font_name_)
  {}

  inline const std::string& pdf_exported_text_cell::get_text() const { return text; }

  inline const pdf_exported_text_cell::rect_type& pdf_exported_text_cell::get_rect() const { return rect; }

  inline const std::string& pdf_exported_text_cell::get_visibility() const { return visibility; }

  inline int pdf_exported_text_cell::get_rendering_mode() const { return rendering_mode; }

  inline const std::string& pdf_exported_text_cell::get_font_name() const { return font_name; }

}

#endif
