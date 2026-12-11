//-*-C++-*-

#ifndef PAGE_ITEM_WIDGET_H
#define PAGE_ITEM_WIDGET_H

#include <cstdint>

namespace pdflib
{

  template<>
  class page_item<PAGE_WIDGET>
  {
  public:

    page_item();
    ~page_item();

    nlohmann::json get();

    void rotate(int angle, std::pair<double, double> delta);

  public:

    widget_name name;
    
    // Bounding box (in page coordinates)
    double x0;
    double y0;
    double x1;
    double y1;

    // Widget-specific fields
    std::string text;
    std::string description;
    std::string field_name;
    std::string field_type;
    std::uint32_t field_flags;
    std::string appearance_state;

    // the position of its row in the page's annotation table; -1 from the page's /Annot key
    std::int32_t annotation = -1;
  };

  page_item<PAGE_WIDGET>::page_item():
    name(UNDEFINED),
    x0(0), y0(0), x1(0), y1(0),
    text(),
    description(),
    field_name(),
    field_type(),
    field_flags(0),
    appearance_state()
  {}

  page_item<PAGE_WIDGET>::~page_item()
  {}

  nlohmann::json page_item<PAGE_WIDGET>::get()
  {
    nlohmann::json result;
    {
      result["x0"] = utils::values::round(x0);
      result["y0"] = utils::values::round(y0);
      result["x1"] = utils::values::round(x1);
      result["y1"] = utils::values::round(y1);

      result["text"] = text;
      result["description"] = description;
      result["field_name"] = field_name;
      result["field_type"] = field_type;
      result["field_flags"] = field_flags;
      result["appearance_state"] = appearance_state;
    }
    return result;
  }

  void page_item<PAGE_WIDGET>::rotate(int angle, std::pair<double, double> delta)
  {
    utils::values::rotate_inplace(angle, x0, y0);
    utils::values::rotate_inplace(angle, x1, y1);

    utils::values::translate_inplace(delta, x0, y0);
    utils::values::translate_inplace(delta, x1, y1);

    // the two corners rotate independently: restore bottom-left/top-right
    if(x1 < x0) { std::swap(x0, x1); }
    if(y1 < y0) { std::swap(y0, y1); }
  }

}

#endif
