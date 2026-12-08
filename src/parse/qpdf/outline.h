//-*-C++-*-

#ifndef QPDF_OUTLINE_H
#define QPDF_OUTLINE_H

#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjGen.hh>
#include <qpdf/QPDFOutlineDocumentHelper.hh>
#include <qpdf/QPDFOutlineObjectHelper.hh>

#include <parse/qpdf/outline_helper.h>

namespace pdflib
{
  // The document outline (12.3.3), also known as the bookmarks or the
  // table-of-contents, with the destination (12.3.2) of every item resolved to a
  // page and, where the destination specifies one, to a position on that page.
  //
  // A destination's coordinates are reported in the page frame on the crop box
  // (L197, L202): the page normalised by its /Rotate angle, origin at the
  // bottom-left corner of the turned crop box -- the frame of a crop-box decode's
  // cells. The transform is the one pdf_decoder<PAGE>::rotate_contents() and the
  // dimension sanitator apply, run through the very same
  // page_item<PAGE_DIMENSION>, so the two cannot drift.
  //
  // Only dictionary keys are read here. No content stream is decoded and no font
  // is loaded, which keeps the outline as cheap as the rest of the annotations.
  // One outline item of the typed walk (4d.1): what get() formats and DocumentInfo copies.
  struct pdf_outline_item
  {
    std::string title;
    int level = 0;

    // The destination array, when the item has one: its kind and the arguments after it.
    bool has_destination = false;
    pdf_destination_kind kind = DESTINATION_UNKNOWN;
    std::vector<double> arguments;    // as stored; NaN for a non-number

    // When it resolves to a page of this document (get()'s "destination", only then).
    bool has_page = false;
    int page_number = 0;              // 1-based
    double page_width = 0.0;          // the target page's crop box, after /Rotate
    double page_height = 0.0;
    bool has_point = false;           // the destination gives a vertical position
    double x = 0.0;                   // in the page frame on the crop box
    double y = 0.0;

    // Read from the item dictionary as the editor reads them (outline_ops.h), not in get().
    std::string url;                  // the /URI of a URI action, empty when none
    bool open = true;
    int object = 0;                   // the item's object number
  };

  class pdf_outline
  {
  public:

    pdf_outline(QPDF& qpdf_document,
                std::vector<QPDFObjectHandle>& qpdf_pages);
    ~pdf_outline();

    nlohmann::json get();

    // Every item, depth-first; nullopt when the document has no /Outlines (get(): null).
    std::optional<std::vector<pdf_outline_item>> get_items();

    // The destination fields of `result` (has_destination ... y) for a destination array, by the
    // walk's rules; nothing when `dest` is not a non-empty array (4d.2: named and open destinations).
    void read_destination(QPDFObjectHandle dest, pdf_outline_item& result);

  private:

    // Everything needed to place a destination on one page, measured once per
    // page that is actually targeted by the outline.
    struct page_frame
    {
      int angle;                        // /Rotate, which the transform normalises away
      std::pair<double, double> delta;  // translation that follows the rotation
      std::array<double, 4> crop_bbox;  // page rectangle, after the transform
      double default_x;                 // left edge of the page, before the transform
      double default_y;                 // top edge of the page, before the transform
    };

    void collect(QPDFOutlineObjectHelper& item, int level, std::vector<pdf_outline_item>& items);

    static std::size_t format(const std::vector<pdf_outline_item>& items, std::size_t index,
                              int level, nlohmann::json& into);

    static nlohmann::json to_json(const pdf_outline_item& item);

    void get_destination(QPDFOutlineObjectHelper& item, pdf_outline_item& result);

    int get_destination_page(QPDFObjectHandle page);
    bool get_destination_arg(QPDFObjectHandle& dest, int arg_index, double& value);

    const page_frame& get_page_frame(int page_number);

    std::string get_title(QPDFOutlineObjectHelper& item);

  private:

    QPDF& qpdf_document;
    std::vector<QPDFObjectHandle>& qpdf_pages;

    std::map<QPDFObjGen, int> page_numbers;  // page object -> 1-based page number
    std::map<int, page_frame> page_frames;
  };

  pdf_outline::pdf_outline(QPDF& qpdf_document_,
                           std::vector<QPDFObjectHandle>& qpdf_pages_):
    qpdf_document(qpdf_document_),
    qpdf_pages(qpdf_pages_),

    page_numbers({}),
    page_frames({})
  {
    for(std::size_t ind=0; ind<qpdf_pages.size(); ind++)
      {
        page_numbers[qpdf_pages.at(ind).getObjGen()] = static_cast<int>(ind)+1;
      }
  }

  pdf_outline::~pdf_outline()
  {}

  nlohmann::json pdf_outline::get()
  {
    LOG_S(INFO) << __FUNCTION__;

    nlohmann::json outline = nlohmann::json::value_t::null;

    std::optional<std::vector<pdf_outline_item>> items = get_items();
    if(not items)
      {
        return outline;
      }

    outline = nlohmann::json::array({});
    format(*items, 0, 0, outline);

    return outline;
  }

  std::optional<std::vector<pdf_outline_item>> pdf_outline::get_items()
  {
    QPDFOutlineDocumentHelper helper = make_outline_helper(qpdf_document);

    if(not helper.hasOutlines())
      {
        LOG_S(INFO) << "no /Outlines (=table-of-contents) detected ...";
        return std::nullopt;
      }

    LOG_S(INFO) << "/Outlines (=table-of-contents) detected!";

    // The helper has already walked the tree, breaking /First and /Next cycles by
    // object identity and capping the nesting depth, so the recursion below is
    // bounded and cycle-free by construction.
    std::vector<QPDFOutlineObjectHelper> top = helper.getTopLevelOutlines();

    std::vector<pdf_outline_item> items;
    for(auto& item : top)
      {
        collect(item, 0, items);
      }

    return items;
  }

  void pdf_outline::collect(QPDFOutlineObjectHelper& item, int level, std::vector<pdf_outline_item>& items)
  {
    pdf_outline_item entry;

    entry.title = get_title(item);
    entry.level = level;

    get_destination(item, entry);

    QPDFObjectHandle dictionary = item.getObjectHandle();
    entry.object = dictionary.getObjectID();

    QPDFObjectHandle action = dictionary.getKey("/A");
    if(action.isDictionary() and
       action.getKey("/S").isNameAndEquals("/URI") and
       action.getKey("/URI").isString())
      {
        entry.url = utils::string::fix_into_valid_utf8(action.getKey("/URI").getUTF8Value());
      }

    // as pdf_outline_ops::is_open: /Count's sign, else pypdf's open-state entry of a leaf
    QPDFObjectHandle count = dictionary.getKey("/Count");
    if(count.isInteger() and count.getIntValue()!=0)
      {
        entry.open = count.getIntValue()>0;
      }
    else
      {
        QPDFObjectHandle state = dictionary.getKey("/%is_open%");
        entry.open = not state.isBool() or state.getBoolValue();
      }

    items.push_back(std::move(entry));

    std::vector<QPDFOutlineObjectHelper> kids = item.getKids();
    for(auto& kid : kids)
      {
        collect(kid, level+1, items);
      }
  }

  // Formats the run of items of `level` from `index` on, with their descendants, into the
  // array `into`; returns the index after them. Depth-first order makes the nesting.
  std::size_t pdf_outline::format(const std::vector<pdf_outline_item>& items, std::size_t index,
                                  int level, nlohmann::json& into)
  {
    while(index<items.size() and items.at(index).level==level)
      {
        nlohmann::json entry = to_json(items.at(index++));

        if(index<items.size() and items.at(index).level>level)
          {
            entry["children"] = nlohmann::json::array({});
            index = format(items, index, level+1, entry["children"]);
          }

        into.push_back(std::move(entry));
      }

    return index;
  }

  nlohmann::json pdf_outline::to_json(const pdf_outline_item& item)
  {
    nlohmann::json entry = nlohmann::json::object({});

    entry["title"] = item.title;
    entry["level"] = item.level;

    if(item.has_page)
      {
        nlohmann::json destination = nlohmann::json::object({});

        destination["page_no"] = item.page_number;
        destination["kind"] = to_string(item.kind);
        destination["coord_origin"] = "BOTTOMLEFT";

        destination["page_size"]["width"] = item.page_width;
        destination["page_size"]["height"] = item.page_height;

        if(item.has_point)
          {
            destination["point"] = {item.x, item.y};
          }

        entry["destination"] = destination;
      }

    return entry;
  }

  std::string pdf_outline::get_title(QPDFOutlineObjectHelper& item)
  {
    return utils::string::fix_into_valid_utf8(item.getTitle());
  }

  void pdf_outline::get_destination(QPDFOutlineObjectHelper& item, pdf_outline_item& result)
  {
    // Resolves /Dest as well as an /A << /S /GoTo /D >> action, and explicit as
    // well as named destinations (12.3.2.3). A /GoToR or /GoToE action targets
    // another document and yields nothing here, which is correct: it has no page
    // in this one.
    QPDFObjectHandle dest = item.getDest();
    if(dest.isDictionary()) // qpdf < 12 does not unwrap a << /D [...] >> named destination
      {
        dest = dest.getKey("/D");
      }

    read_destination(dest, result);
  }

  void pdf_outline::read_destination(QPDFObjectHandle dest, pdf_outline_item& result)
  {
    if(not dest.isInitialized() or
       not dest.isArray() or
       dest.getArrayNItems()==0)
      {
        return;
      }

    pdf_destination_kind kind = DESTINATION_UNKNOWN;

    if(dest.getArrayNItems()>1)
      {
        QPDFObjectHandle name = dest.getArrayItem(1);
        if(name.isName())
          {
            kind = to_destination_kind(name.getName());
          }
      }

    result.has_destination = true;
    result.kind = kind;

    for(int index=2; index<dest.getArrayNItems(); index++)
      {
        QPDFObjectHandle arg = dest.getArrayItem(index);
        result.arguments.push_back(arg.isNumber() ? utils::numeric::locale_safe_numeric_value(arg)
                                                  : std::nan(""));
      }

    int page_number = get_destination_page(dest.getArrayItem(0));
    if(page_number<1)
      {
        return;
      }

    const page_frame& frame = get_page_frame(page_number);

    result.has_page = true;
    result.page_number = page_number;

    result.page_width = frame.crop_bbox[2]-frame.crop_bbox[0];
    result.page_height = frame.crop_bbox[3]-frame.crop_bbox[1];

    double x = frame.default_x;
    double y = frame.default_y;

    // The horizontal coordinate is only carried along so that the rotation below
    // is well defined; it is the vertical one that locates an item on the page.
    get_destination_arg(dest, destination_left_index(kind), x);
    bool has_top = get_destination_arg(dest, destination_top_index(kind), y);

    // A destination may leave any of its coordinates null, meaning "retain the
    // current value" (12.3.2.2). There is no current view to retain here, so the
    // page edge stands in for a coordinate the destination does not give, and the
    // point is only reported when the vertical position is an actual one.
    if(has_top)
      {
        utils::values::rotate_inplace(frame.angle, x, y);
        utils::values::translate_inplace(frame.delta, x, y);

        result.has_point = true;
        result.x = x - frame.crop_bbox[0];
        result.y = y - frame.crop_bbox[1];
      }
  }

  int pdf_outline::get_destination_page(QPDFObjectHandle page)
  {
    if(page.isInteger())
      {
        // A destination names its page with a page *number* only when it points
        // into another document (12.3.2.2). Producers write one in a local
        // destination too, so it is read as a 0-based page index here -- a
        // deliberate deviation from the specification.
        int page_number = static_cast<int>(page.getIntValue())+1;

        if(page_number<1 or page_number>static_cast<int>(qpdf_pages.size()))
          {
            LOG_S(WARNING) << "outline destination has an out-of-range page-index: " << page_number;
            return -1;
          }

        LOG_S(WARNING) << "outline destination uses a page-index instead of a page object";
        return page_number;
      }

    auto itr = page_numbers.find(page.getObjGen());

    if(itr==page_numbers.end())
      {
        LOG_S(WARNING) << "outline destination page is not part of the page-tree";
        return -1;
      }

    return itr->second;
  }

  bool pdf_outline::get_destination_arg(QPDFObjectHandle& dest, int arg_index, double& value)
  {
    if(arg_index<0)
      {
        return false;
      }

    // the destination array is [page /Kind arg-0 arg-1 ...]
    int index = 2+arg_index;

    if(index>=dest.getArrayNItems())
      {
        return false;
      }

    QPDFObjectHandle arg = dest.getArrayItem(index);

    if(not arg.isNumber())
      {
        return false;
      }

    value = utils::numeric::locale_safe_numeric_value(arg);
    return true;
  }

  const pdf_outline::page_frame& pdf_outline::get_page_frame(int page_number)
  {
    auto itr = page_frames.find(page_number);

    if(itr!=page_frames.end())
      {
        return itr->second;
      }

    page_item<PAGE_DIMENSION> dimension;
    dimension.execute(qpdf_pages.at(page_number-1));

    // captured before rotate(), which transforms the page boxes in place
    std::array<double, 4> media_bbox = dimension.get_media_bbox();

    page_frame frame;
    frame.angle = dimension.get_angle();
    frame.delta = {0.0, 0.0};
    frame.default_x = media_bbox[0];
    frame.default_y = media_bbox[3];

    // pdf_decoder<PAGE>::rotate_contents() leaves a page whose angle is a whole
    // number of turns untouched, so this frame has to leave it untouched too.
    if((frame.angle%360)!=0)
      {
        frame.delta = dimension.rotate(frame.angle);
      }
    else
      {
        frame.angle = 0;
      }

    frame.crop_bbox = dimension.get_crop_bbox();

    return page_frames.emplace(page_number, frame).first->second;
  }

}

#endif
