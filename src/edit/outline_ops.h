//-*-C++-*-

#ifndef PDF_OUTLINE_OPS_H
#define PDF_OUTLINE_OPS_H

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#define POINTERHOLDER_TRANSITION 0 // eliminate warnings from QPDF
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFOutlineDocumentHelper.hh>
#include <qpdf/QPDFOutlineObjectHelper.hh>
#include <qpdf/QUtil.hh>

#include <edit/catalog_ops.h>
#include <edit/edit_error.h>
#include <edit/object_json.h>

namespace pdflib
{
  // The document outline (bookmarks; ISO 32000-1, 12.3.3). qpdf reads
  // outlines but has no way to create or change them, so the tree is built
  // and repaired here, on the outline dictionaries themselves.
  //
  // An outline item is identified to callers by the object number of its
  // dictionary; 0 stands for the outline root.
  class pdf_outline_ops
  {
  public:

    // [{"id", "title", "page": index or null, "url": string or null,
    //   "open": bool, "children": [...]}, ...]
    static nlohmann::json read(QPDF& qpdf);

    // Add an item as the last child of `parent` (0: top level) that opens
    // `page` fitted to the window; page -1 makes an item without a
    // destination. Returns the new item's id.
    static int add_item(QPDF& qpdf, const std::string& title, int page, int parent);

    // Add an item described by `spec`: "title" (required), "parent" (id, 0 by
    // default) and the entries update_item takes. Returns the new item's id.
    static int add_item(QPDF& qpdf, const nlohmann::json& spec);

    // Change an item. Entries of `changes`, all optional:
    //
    //   "title"              text
    //   "page"               index, or null for no target; with it "left",
    //                        "top" and "zoom" (numbers or null) choose a
    //                        position and magnification instead of fitting
    //                        the page to the window
    //   "url"                a URL to open instead of a page, or null
    //   "color"              [red, green, blue] in 0..1, or null for default
    //   "bold", "italic"     booleans
    //   "open"               whether the item's children are shown
    static void update_item(QPDF& qpdf, int id, const nlohmann::json& changes);

    // Remove an item and everything below it.
    static void remove_item(QPDF& qpdf, int id);

    // Make an item the child of `parent` (0: top level) at position `index`
    // among its siblings; a negative index puts it last.
    static void move_item(QPDF& qpdf, int id, int parent, int index);

    // Remove the whole outline.
    static void clear(QPDF& qpdf);

    // Recreate the outline of `source` in `destination` for the pages that
    // were copied across: `page_map` gives, for a page of the source, the
    // index it has in the destination. An item is kept when its own page or
    // the page of one of its descendants was copied. Returns the number of
    // items created under `parent`.
    static int import(QPDF& destination,
                      QPDF& source,
                      const std::map<QPDFObjGen, int>& page_map,
                      int parent);

  private:

    static const int MAX_DEPTH = 64;

    static nlohmann::json read_items(std::vector<QPDFOutlineObjectHelper> items,
                                     const std::map<QPDFObjGen, int>& indices,
                                     QPDFOutlineDocumentHelper& resolver,
                                     int depth);

    static bool is_open(QPDFObjectHandle item);
    static QPDFObjectHandle outline_root(QPDF& qpdf);
    static QPDFObjectHandle resolve_parent(QPDF& qpdf, int parent);
    static QPDFObjectHandle resolve_item(QPDF& qpdf, int id);
    static QPDFObjectHandle find_item(std::vector<QPDFOutlineObjectHelper> items,
                                      int id,
                                      int depth);

    // The sibling list of `parent`: take `item` out of it, or put it in at
    // `index` (negative: last).
    static void unlink(QPDFObjectHandle item);
    static void link(QPDFObjectHandle parent, QPDFObjectHandle item, int index);

    // Rewrite every /Count of the outline from its structure. An item keeps
    // being open or closed; `closed` adds items to close, `opened` items to
    // open. Returns the number of descendants visible below `item`.
    static long long recount(QPDFObjectHandle item,
                             bool is_root,
                             const std::set<QPDFObjGen>& closed,
                             const std::set<QPDFObjGen>& opened,
                             std::set<QPDFObjGen>& visited,
                             int depth);
    static void recount(QPDF& qpdf);

    static void apply(QPDF& qpdf,
                      QPDFObjectHandle item,
                      QPDFObjGen item_id,
                      const nlohmann::json& changes,
                      std::set<QPDFObjGen>& closed,
                      std::set<QPDFObjGen>& opened);

    static std::optional<double> number_or_null(const nlohmann::json& changes, const char* key);

    static int import_items(QPDF& destination,
                            std::vector<QPDFOutlineObjectHelper> items,
                            QPDFOutlineDocumentHelper& resolver,
                            const std::map<QPDFObjGen, int>& page_map,
                            QPDFObjectHandle parent,
                            int depth);

    static bool has_copied_page(QPDFOutlineObjectHelper& item,
                                QPDFOutlineDocumentHelper& resolver,
                                const std::map<QPDFObjGen, int>& page_map,
                                int depth);

    // Where the page `target` points at in the source ended up (page_map: the copied pages only), or -1.
    static int copied_page(QPDFObjectHandle target,
                           QPDFOutlineDocumentHelper& resolver,
                           const std::map<QPDFObjGen, int>& page_map);
  };

  inline nlohmann::json pdf_outline_ops::read(QPDF& qpdf)
  {
    QPDFOutlineDocumentHelper helper = make_outline_helper(qpdf);
    if(not helper.hasOutlines())
      {
        return nlohmann::json::array();
      }

    return read_items(helper.getTopLevelOutlines(), pdf_object_json::page_indices(qpdf), helper, 0);
  }

  inline nlohmann::json pdf_outline_ops::read_items(std::vector<QPDFOutlineObjectHelper> items,
                                                    const std::map<QPDFObjGen, int>& indices,
                                                    QPDFOutlineDocumentHelper& resolver,
                                                    int depth)
  {
    nlohmann::json result = nlohmann::json::array();

    for(QPDFOutlineObjectHelper& item : items)
      {
        nlohmann::json entry = nlohmann::json::object();

        entry["id"] = item.getObjectHandle().getObjectID();
        entry["title"] = item.getTitle();

        QPDFObjectHandle dictionary = item.getObjectHandle();
        int index = pdf_object_json::destination_page(
          pdf_object_json::item_destination(dictionary, resolver), indices);
        entry["page"] = index >= 0 ? nlohmann::json(index) : nlohmann::json(nullptr);

        entry["url"] = nullptr;
        QPDFObjectHandle action = dictionary.getKey("/A");
        if(action.isDictionary() and
           action.getKey("/S").isNameAndEquals("/URI") and
           action.getKey("/URI").isString())
          {
            entry["url"] = action.getKey("/URI").getUTF8Value();
          }

        entry["open"] = is_open(dictionary);

        entry["children"] = (depth < MAX_DEPTH) ?
          read_items(item.getKids(), indices, resolver, depth + 1) : nlohmann::json::array();

        result.push_back(entry);
      }

    return result;
  }

  inline QPDFObjectHandle pdf_outline_ops::outline_root(QPDF& qpdf)
  {
    QPDFObjectHandle root = qpdf.getRoot();

    QPDFObjectHandle outlines = root.getKey("/Outlines");
    if(not outlines.isDictionary())
      {
        outlines = QPDFObjectHandle::newDictionary();
        outlines.replaceKey("/Type", QPDFObjectHandle::newName("/Outlines"));
        outlines = qpdf.makeIndirectObject(outlines);
        root.replaceKey("/Outlines", outlines);
      }
    else if(not outlines.isIndirect())
      {
        // items refer to their parent, so the root has to be referable
        outlines = qpdf.makeIndirectObject(outlines);
        root.replaceKey("/Outlines", outlines);
      }

    return outlines;
  }

  inline QPDFObjectHandle pdf_outline_ops::resolve_parent(QPDF& qpdf, int parent)
  {
    if(parent == 0)
      {
        return outline_root(qpdf);
      }

    return resolve_item(qpdf, parent);
  }

  inline QPDFObjectHandle pdf_outline_ops::resolve_item(QPDF& qpdf, int id)
  {
    if(id > 0)
      {
        QPDFOutlineDocumentHelper outlines = make_outline_helper(qpdf);
        auto item = find_item(outlines.getTopLevelOutlines(), id, 0);
        if(item.isDictionary())
          {
            return item;
          }
      }
    throw pdf_edit_error(edit_error::INVALID_EDIT,
                         "outline item " + std::to_string(id) + " does not exist");
  }

  inline QPDFObjectHandle pdf_outline_ops::find_item(
    std::vector<QPDFOutlineObjectHelper> items, int id, int depth)
  {
    for(auto& item : items)
      {
        auto object = item.getObjectHandle();
        if(object.getObjectID() == id)
          {
            return object;
          }
        if(depth < MAX_DEPTH)
          {
            auto child = find_item(item.getKids(), id, depth + 1);
            if(child.isDictionary())
              {
                return child;
              }
          }
      }
    return QPDFObjectHandle::newNull();
  }

  inline bool pdf_outline_ops::is_open(QPDFObjectHandle item)
  {
    auto count = item.getKey("/Count");
    if(count.isInteger() and count.getIntValue() != 0)
      {
        return count.getIntValue() > 0;
      }
    // A leaf has no /Count. Use pypdf's open-state entry to remember its
    // requested state until it gains children.
    auto state = item.getKey("/%is_open%");
    return not state.isBool() or state.getBoolValue();
  }

  inline void pdf_outline_ops::unlink(QPDFObjectHandle item)
  {
    QPDFObjectHandle parent = item.getKey("/Parent");
    QPDFObjectHandle previous = item.getKey("/Prev");
    QPDFObjectHandle next = item.getKey("/Next");

    // Siblings are a doubly linked list between the parent's /First and /Last.
    if(previous.isDictionary())
      {
        if(next.isDictionary()) { previous.replaceKey("/Next", next); }
        else                    { previous.removeKey("/Next"); }
      }
    else if(parent.isDictionary())
      {
        if(next.isDictionary()) { parent.replaceKey("/First", next); }
        else                    { parent.removeKey("/First"); }
      }

    if(next.isDictionary())
      {
        if(previous.isDictionary()) { next.replaceKey("/Prev", previous); }
        else                        { next.removeKey("/Prev"); }
      }
    else if(parent.isDictionary())
      {
        if(previous.isDictionary()) { parent.replaceKey("/Last", previous); }
        else                        { parent.removeKey("/Last"); }
      }

    item.removeKey("/Prev");
    item.removeKey("/Next");
    item.removeKey("/Parent");
  }

  inline void pdf_outline_ops::link(QPDFObjectHandle parent, QPDFObjectHandle item, int index)
  {
    // The sibling the item goes in front of: the index-th, or none (last).
    QPDFObjectHandle before = QPDFObjectHandle::newNull();
    if(index >= 0)
      {
        std::set<QPDFObjGen> visited;
        before = parent.getKey("/First");
        for(int position = 0; position < index and before.isDictionary(); position++)
          {
            if(before.isIndirect() and not visited.insert(before.getObjGen()).second)
              {
                before = QPDFObjectHandle::newNull();
                break;
              }
            before = before.getKey("/Next");
          }
      }

    item.replaceKey("/Parent", parent);

    if(before.isDictionary())
      {
        QPDFObjectHandle previous = before.getKey("/Prev");

        item.replaceKey("/Next", before);
        before.replaceKey("/Prev", item);

        if(previous.isDictionary())
          {
            previous.replaceKey("/Next", item);
            item.replaceKey("/Prev", previous);
          }
        else
          {
            parent.replaceKey("/First", item);
          }
        return;
      }

    QPDFObjectHandle last = parent.getKey("/Last");
    if(last.isDictionary())
      {
        last.replaceKey("/Next", item);
        item.replaceKey("/Prev", last);
      }
    else
      {
        parent.replaceKey("/First", item);
      }
    parent.replaceKey("/Last", item);
  }

  inline long long pdf_outline_ops::recount(QPDFObjectHandle item,
                                            bool is_root,
                                            const std::set<QPDFObjGen>& closed,
                                            const std::set<QPDFObjGen>& opened,
                                            std::set<QPDFObjGen>& visited,
                                            int depth)
  {
    // /Count (ISO 32000-1, tables 152 and 153): for an open item, the number
    // of descendants a viewer shows below it; for a closed one, minus the
    // number it would show if opened; absent without children.
    long long shown = 0;

    QPDFObjectHandle kid = item.getKey("/First");
    while(kid.isDictionary() and depth < MAX_DEPTH)
      {
        if(kid.isIndirect() and not visited.insert(kid.getObjGen()).second)
          {
            break;
          }

        shown += 1 + recount(kid, false, closed, opened, visited, depth + 1);
        kid = kid.getKey("/Next");
      }

    bool is_closed = false;
    if(not is_root)
      {
        is_closed = not is_open(item);

        if(item.isIndirect() and closed.count(item.getObjGen()) > 0) { is_closed = true; }
        if(item.isIndirect() and opened.count(item.getObjGen()) > 0) { is_closed = false; }
      }

    // without visible entries there is no /Count, for an item and for the
    // outline root alike (ISO 32000-1, tables 152 and 153)
    if(shown == 0)
      {
        item.removeKey("/Count");
        if(is_closed)
          {
            item.replaceKey("/%is_open%", QPDFObjectHandle::newBool(false));
          }
        else
          {
            item.removeKey("/%is_open%");
          }
        return 0;
      }

    item.removeKey("/%is_open%");
    item.replaceKey("/Count", QPDFObjectHandle::newInteger(is_closed ? -shown : shown));

    // what a closed item holds is not visible further up
    return is_closed ? 0 : shown;
  }

  inline void pdf_outline_ops::recount(QPDF& qpdf)
  {
    QPDFObjectHandle outlines = qpdf.getRoot().getKey("/Outlines");
    if(not outlines.isDictionary())
      {
        return;
      }

    std::set<QPDFObjGen> none;
    std::set<QPDFObjGen> visited;
    recount(outlines, true, none, none, visited, 0);
  }

  inline std::optional<double> pdf_outline_ops::number_or_null(const nlohmann::json& changes,
                                                               const char* key)
  {
    auto itr = changes.find(key);
    if(itr == changes.end() or itr->is_null())
      {
        return std::nullopt;
      }
    if(not itr->is_number() or not std::isfinite(itr->get<double>()))
      {
        throw pdf_edit_error(edit_error::INVALID_EDIT,
                             std::string("outline item '") + key + "' must be a number");
      }

    return itr->get<double>();
  }

  inline void pdf_outline_ops::apply(QPDF& qpdf,
                                     QPDFObjectHandle item,
                                     QPDFObjGen item_id,
                                     const nlohmann::json& changes,
                                     std::set<QPDFObjGen>& closed,
                                     std::set<QPDFObjGen>& opened)
  {
    if(not changes.is_object())
      {
        throw pdf_edit_error(edit_error::INVALID_EDIT, "outline item changes must be a dictionary");
      }

    if(changes.contains("title"))
      {
        if(not changes["title"].is_string())
          {
            throw pdf_edit_error(edit_error::INVALID_EDIT, "an outline item title must be text");
          }
        item.replaceKey("/Title", QPDFObjectHandle::newUnicodeString(changes["title"].get<std::string>()));
      }

    bool has_url = (changes.contains("url") and not changes["url"].is_null());
    bool has_page = (changes.contains("page") and not changes["page"].is_null());

    if(has_url and has_page)
      {
        throw pdf_edit_error(edit_error::INVALID_EDIT,
                             "an outline item opens a page or a URL, not both");
      }

    // Naming either one, even as null, replaces the item's target.
    if(changes.contains("url") or changes.contains("page"))
      {
        item.removeKey("/Dest");
        item.removeKey("/A");
      }

    if(has_url)
      {
        if(not changes["url"].is_string())
          {
            throw pdf_edit_error(edit_error::INVALID_EDIT, "an outline item URL must be text");
          }

        QPDFObjectHandle action = QPDFObjectHandle::newDictionary();
        action.replaceKey("/Type", QPDFObjectHandle::newName("/Action"));
        action.replaceKey("/S", QPDFObjectHandle::newName("/URI"));
        action.replaceKey("/URI", QPDFObjectHandle::newString(changes["url"].get<std::string>()));

        item.replaceKey("/A", action);
      }
    else if(has_page)
      {
        if(not changes["page"].is_number_integer())
          {
            throw pdf_edit_error(edit_error::INVALID_EDIT, "an outline item page must be a page index");
          }

        QPDFObjectHandle destination =
          pdf_catalog_ops::fit_destination(qpdf, changes["page"].get<int>());

        // With a position or a magnification the destination is /XYZ, whose
        // null entries mean "keep what the viewer has" (ISO 32000-1, table 151).
        bool positioned = (changes.contains("left") or changes.contains("top") or changes.contains("zoom"));
        if(positioned)
          {
            destination = QPDFObjectHandle::newArray();
            destination.appendItem(pdf_catalog_ops::fit_destination(qpdf, changes["page"].get<int>()).getArrayItem(0));
            destination.appendItem(QPDFObjectHandle::newName("/XYZ"));

            for(const char* key : {"left", "top", "zoom"})
              {
                std::optional<double> value = number_or_null(changes, key);
                destination.appendItem(value.has_value() ?
                                       QPDFObjectHandle::newReal(QUtil::double_to_string(value.value(), 4, true)) :
                                       QPDFObjectHandle::newNull());
              }
          }

        item.replaceKey("/Dest", destination);
      }

    if(changes.contains("color"))
      {
        const nlohmann::json& color = changes["color"];
        if(color.is_null())
          {
            item.removeKey("/C");
          }
        else
          {
            if(not (color.is_array() and color.size() == 3))
              {
                throw pdf_edit_error(edit_error::INVALID_EDIT,
                                     "an outline item color is three numbers between 0 and 1");
              }

            QPDFObjectHandle components = QPDFObjectHandle::newArray();
            for(const nlohmann::json& component : color)
              {
                if(not component.is_number() or
                   not (component.get<double>() >= 0.0 and component.get<double>() <= 1.0))
                  {
                    throw pdf_edit_error(edit_error::INVALID_EDIT,
                                         "an outline item color is three numbers between 0 and 1");
                  }
                components.appendItem(QPDFObjectHandle::newReal(QUtil::double_to_string(component.get<double>(), 4, true)));
              }
            item.replaceKey("/C", components);
          }
      }

    if(changes.contains("bold") or changes.contains("italic"))
      {
        // /F: bit 1 italic, bit 2 bold (ISO 32000-1, table 154)
        long long flags = 0;
        QPDFObjectHandle existing = item.getKey("/F");
        if(existing.isInteger())
          {
            flags = existing.getIntValue();
          }

        for(const auto& style : {std::make_pair("italic", 1LL), std::make_pair("bold", 2LL)})
          {
            if(not changes.contains(style.first))
              {
                continue;
              }
            if(not changes[style.first].is_boolean())
              {
                throw pdf_edit_error(edit_error::INVALID_EDIT,
                                     std::string("outline item '") + style.first + "' must be true or false");
              }

            flags = changes[style.first].get<bool>() ? (flags | style.second) : (flags & ~style.second);
          }

        if(flags == 0) { item.removeKey("/F"); }
        else           { item.replaceKey("/F", QPDFObjectHandle::newInteger(flags)); }
      }

    if(changes.contains("open"))
      {
        if(not changes["open"].is_boolean())
          {
            throw pdf_edit_error(edit_error::INVALID_EDIT, "outline item 'open' must be true or false");
          }

        (changes["open"].get<bool>() ? opened : closed).insert(item_id);
      }
  }

  inline int pdf_outline_ops::add_item(QPDF& qpdf, const nlohmann::json& spec)
  {
    if(not (spec.is_object() and spec.contains("title") and spec["title"].is_string()))
      {
        throw pdf_edit_error(edit_error::INVALID_EDIT, "an outline item needs a title");
      }

    int parent = 0;
    if(spec.contains("parent") and not spec["parent"].is_null())
      {
        if(not spec["parent"].is_number_integer())
          {
            throw pdf_edit_error(edit_error::INVALID_EDIT, "an outline item parent is an item id");
          }
        parent = spec["parent"].get<int>();
      }

    int position = -1;
    if(spec.contains("before"))
      {
        int before = spec["before"].get<int>();
        QPDFObjectHandle siblings = parent == 0 ? qpdf.getRoot().getKey("/Outlines")
                                               : resolve_parent(qpdf, parent);
        QPDFObjectHandle sibling = siblings.isDictionary() ? siblings.getKey("/First")
                                                          : QPDFObjectHandle::newNull();
        std::set<QPDFObjGen> visited;
        for(int index = 0; sibling.isDictionary() and visited.insert(sibling.getObjGen()).second;
            index++, sibling = sibling.getKey("/Next"))
          {
            if(sibling.getObjectID() == before)
              {
                position = index;
                break;
              }
          }
        if(position < 0)
          {
            throw pdf_edit_error(edit_error::INVALID_EDIT,
                                 "before must be a bookmark with the same parent");
          }
      }

    QPDFObjectHandle item = qpdf.makeIndirectObject(QPDFObjectHandle::newDictionary());

    // Everything that can be refused is checked before the item is linked in.
    std::set<QPDFObjGen> closed;
    std::set<QPDFObjGen> opened;
    apply(qpdf, item, item.getObjGen(), spec, closed, opened);

    link(resolve_parent(qpdf, parent), item, position);

    std::set<QPDFObjGen> visited;
    recount(qpdf.getRoot().getKey("/Outlines"), true, closed, opened, visited, 0);

    return item.getObjectID();
  }

  inline int pdf_outline_ops::add_item(QPDF& qpdf, const std::string& title, int page, int parent)
  {
    nlohmann::json spec = nlohmann::json::object();
    spec["title"] = title;
    spec["parent"] = parent;
    if(page >= 0)
      {
        spec["page"] = page;
      }

    return add_item(qpdf, spec);
  }

  inline void pdf_outline_ops::update_item(QPDF& qpdf, int id, const nlohmann::json& changes)
  {
    QPDFObjectHandle item = resolve_item(qpdf, id);

    std::set<QPDFObjGen> closed;
    std::set<QPDFObjGen> opened;
    QPDFObjectHandle prepared = item.shallowCopy();
    apply(qpdf, prepared, item.getObjGen(), changes, closed, opened);
    for(const char* key : {"/Title", "/Dest", "/A", "/C", "/F"})
      {
        item.replaceKey(key, prepared.getKey(key));
      }

    std::set<QPDFObjGen> visited;
    recount(qpdf.getRoot().getKey("/Outlines"), true, closed, opened, visited, 0);
  }

  inline void pdf_outline_ops::remove_item(QPDF& qpdf, int id)
  {
    QPDFObjectHandle item = resolve_item(qpdf, id);

    // Unlinked, the item and what hangs below it are unreachable, and the
    // writer leaves unreachable objects out.
    unlink(item);
    recount(qpdf);
  }

  inline void pdf_outline_ops::move_item(QPDF& qpdf, int id, int parent, int index)
  {
    QPDFObjectHandle item = resolve_item(qpdf, id);
    QPDFObjectHandle parent_object = resolve_parent(qpdf, parent);

    // An item cannot go below itself: walk up from the new parent.
    std::set<QPDFObjGen> visited;
    QPDFObjectHandle ancestor = parent_object;
    for(int depth = 0; depth < MAX_DEPTH and ancestor.isDictionary(); depth++)
      {
        if(ancestor.isIndirect() and ancestor.getObjGen() == item.getObjGen())
          {
            throw pdf_edit_error(edit_error::INVALID_EDIT,
                                 "an outline item cannot be moved below itself");
          }
        if(ancestor.isIndirect() and not visited.insert(ancestor.getObjGen()).second)
          {
            break;
          }
        ancestor = ancestor.getKey("/Parent");
      }

    unlink(item);
    link(parent_object, item, index);
    recount(qpdf);
  }

  inline void pdf_outline_ops::clear(QPDF& qpdf)
  {
    qpdf.getRoot().removeKey("/Outlines");
  }

  inline bool pdf_outline_ops::has_copied_page(QPDFOutlineObjectHelper& item,
                                               QPDFOutlineDocumentHelper& resolver,
                                               const std::map<QPDFObjGen, int>& page_map,
                                               int depth)
  {
    auto target = pdf_object_json::item_destination(item.getObjectHandle(), resolver);
    if(copied_page(target, resolver, page_map) >= 0)
      {
        return true;
      }

    if(depth >= MAX_DEPTH)
      {
        return false;
      }

    for(QPDFOutlineObjectHelper& kid : item.getKids())
      {
        if(has_copied_page(kid, resolver, page_map, depth + 1))
          {
            return true;
          }
      }

    return false;
  }

  inline int pdf_outline_ops::copied_page(QPDFObjectHandle target,
                                          QPDFOutlineDocumentHelper& resolver,
                                          const std::map<QPDFObjGen, int>& page_map)
  {
    if(target.isArray() and target.getArrayNItems() > 0 and target.getArrayItem(0).isInteger())
      {
        // L114 here too: a bare integer is a 0-based index into the source's pages
        const auto& pages = resolver.getQPDF().getAllPages();
        const long long index = target.getArrayItem(0).getIntValue();
        if(index < 0 or index >= static_cast<long long>(pages.size()))
          {
            return -1;
          }
        auto itr = page_map.find(pages[static_cast<std::size_t>(index)].getObjGen());
        return itr == page_map.end() ? -1 : itr->second;
      }
    return pdf_object_json::destination_page(target, page_map);
  }

  inline int pdf_outline_ops::import_items(QPDF& destination,
                                           std::vector<QPDFOutlineObjectHelper> items,
                                           QPDFOutlineDocumentHelper& resolver,
                                           const std::map<QPDFObjGen, int>& page_map,
                                           QPDFObjectHandle parent,
                                           int depth)
  {
    int created = 0;

    for(QPDFOutlineObjectHelper& item : items)
      {
        if(not has_copied_page(item, resolver, page_map, depth))
          {
            continue;
          }

        auto original = item.getObjectHandle();
        auto copy = destination.makeIndirectObject(QPDFObjectHandle::newDictionary());
        copy.replaceKey("/Title", QPDFObjectHandle::newUnicodeString(item.getTitle()));

        auto target = pdf_object_json::item_destination(original, resolver);
        int page = copied_page(target, resolver, page_map);
        if(page >= 0)
          {
            auto remapped = QPDFObjectHandle::newArray();
            remapped.appendItem(destination.getAllPages().at(page));
            for(int index = 1; index < target.getArrayNItems(); ++index)
              {
                auto operand = target.getArrayItem(index);
                // Destination operands are a name, followed by numbers and nulls.
                remapped.appendItem(operand.isName() or operand.isNumber()
                                    ? operand.shallowCopy() : QPDFObjectHandle::newNull());
              }
            copy.replaceKey("/Dest", remapped);
          }

        auto flags = original.getKey("/F");
        if(flags.isInteger())
          {
            copy.replaceKey("/F", flags.shallowCopy());
          }
        auto color = original.getKey("/C");
        if(color.isArray() and color.getArrayNItems() == 3)
          {
            auto components = color.getArrayAsVector();
            if(std::all_of(components.begin(), components.end(), [](auto value) { return value.isNumber(); }))
              {
                auto rgb = QPDFObjectHandle::newArray();
                for(auto& component : components)
                  {
                    rgb.appendItem(component.shallowCopy());
                  }
                copy.replaceKey("/C", rgb);
              }
          }
        if(not is_open(original))
          {
            copy.replaceKey("/%is_open%", QPDFObjectHandle::newBool(false));
          }

        link(parent, copy, -1);
        created += 1;

        if(depth < MAX_DEPTH)
          {
            created += import_items(destination, item.getKids(), resolver, page_map, copy, depth + 1);
          }
      }

    return created;
  }

  inline int pdf_outline_ops::import(QPDF& destination,
                                     QPDF& source,
                                     const std::map<QPDFObjGen, int>& page_map,
                                     int parent)
  {
    QPDFOutlineDocumentHelper helper = make_outline_helper(source);
    if(not helper.hasOutlines())
      {
        return 0;
      }

    auto items = helper.getTopLevelOutlines();
    for(auto& item : items)
      {
        if(has_copied_page(item, helper, page_map, 0))
          {
            auto target = resolve_parent(destination, parent);
            int created = import_items(destination, items, helper, page_map, target, 0);
            recount(destination);
            return created;
          }
      }
    return 0;
  }

}

#endif
