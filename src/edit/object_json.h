//-*-C++-*-

#ifndef PDF_OBJECT_JSON_H
#define PDF_OBJECT_JSON_H

#include <map>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#define POINTERHOLDER_TRANSITION 0 // eliminate warnings from QPDF
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjGen.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFOutlineDocumentHelper.hh>

#include <parse/qpdf/outline_helper.h>
#include <parse/utils/numeric.h>

namespace pdflib
{
  // A detached, bounded JSON view of a PDF object, for inspection results
  // whose shape the file decides (annotations, viewer preferences). Names
  // keep their leading slash, strings are UTF-8, a stream is shown as its
  // dictionary. The walk stops at `depth` levels and never follows the same
  // indirect object twice on one path, so cyclic graphs terminate.
  class pdf_object_json
  {
  public:

    static nlohmann::json to_json(QPDFObjectHandle object, int depth);

    static nlohmann::json to_json(QPDFObjectHandle object,
                                  int depth,
                                  const std::set<std::string>& skipped_keys);

    // Zero-based index of every page of `qpdf`, by the page object's id.
    static std::map<QPDFObjGen, int> page_indices(QPDF& qpdf);

    // Accept an explicit destination, a named destination, or a local GoTo action.
    static QPDFObjectHandle resolve_destination(QPDFObjectHandle destination,
                                                QPDFOutlineDocumentHelper& resolver);

    static QPDFObjectHandle item_destination(QPDFObjectHandle item,
                                             QPDFOutlineDocumentHelper& resolver);

    // The page a destination array [page /Kind ...] points at, or -1. `indices` maps every page of the
    // document (page_indices), so a bare integer there is a 0-based index into it (L114: one rule with the
    // parser's DocumentInfo; ISO 32000 defines the integer form for remote destinations, viewers read it so
    // locally too). integer_index false: an integer is no page (import's partial map of copied pages).
    static int destination_page(QPDFObjectHandle destination,
                                const std::map<QPDFObjGen, int>& indices,
                                bool integer_index = true);

    // {"page": index or null, "kind": "/XYZ", "arguments": [...]}, or null
    // when `destination` is not a destination array.
    static nlohmann::json destination_to_json(QPDFObjectHandle destination,
                                              const std::map<QPDFObjGen, int>& indices);

  private:

    static nlohmann::json walk(QPDFObjectHandle object,
                               int depth,
                               const std::set<std::string>& skipped_keys,
                               std::set<QPDFObjGen>& path);
  };

  inline nlohmann::json pdf_object_json::to_json(QPDFObjectHandle object, int depth)
  {
    std::set<std::string> skipped_keys;
    return to_json(object, depth, skipped_keys);
  }

  inline nlohmann::json pdf_object_json::to_json(QPDFObjectHandle object,
                                                 int depth,
                                                 const std::set<std::string>& skipped_keys)
  {
    std::set<QPDFObjGen> path;
    return walk(object, depth, skipped_keys, path);
  }

  inline nlohmann::json pdf_object_json::walk(QPDFObjectHandle object,
                                              int depth,
                                              const std::set<std::string>& skipped_keys,
                                              std::set<QPDFObjGen>& path)
  {
    if(object.isNull())    { return nullptr; }
    if(object.isBool())    { return object.getBoolValue(); }
    if(object.isInteger()) { return object.getIntValue(); }
    if(object.isReal())    { return utils::numeric::locale_safe_numeric_value(object); }
    if(object.isName())    { return object.getName(); }
    if(object.isString())  { return object.getUTF8Value(); }

    bool is_container = (object.isArray() or object.isDictionary() or object.isStream());
    if(not is_container)
      {
        return object.unparse();
      }

    // An indirect container already on the path is a cycle (/Parent, /P ...).
    QPDFObjGen identity = object.getObjGen();
    bool tracked = (object.isIndirect() and identity.getObj() != 0);
    if(depth <= 0 or (tracked and path.count(identity) > 0))
      {
        return object.isArray() ? nlohmann::json("[...]") : nlohmann::json("<<...>>");
      }

    if(tracked)
      {
        path.insert(identity);
      }

    nlohmann::json result;
    if(object.isArray())
      {
        result = nlohmann::json::array();
        for(QPDFObjectHandle& item : object.getArrayAsVector())
          {
            result.push_back(walk(item, depth - 1, skipped_keys, path));
          }
      }
    else
      {
        QPDFObjectHandle dictionary = object.isStream() ? object.getDict() : object;

        result = nlohmann::json::object();
        for(const std::string& key : dictionary.getKeys())
          {
            if(skipped_keys.count(key) > 0)
              {
                continue;
              }
            result[key] = walk(dictionary.getKey(key), depth - 1, skipped_keys, path);
          }
      }

    if(tracked)
      {
        path.erase(identity);
      }

    return result;
  }

  inline std::map<QPDFObjGen, int> pdf_object_json::page_indices(QPDF& qpdf)
  {
    std::map<QPDFObjGen, int> indices;

    int index = 0;
    for(const QPDFObjectHandle& page : qpdf.getAllPages())
      {
        indices[page.getObjGen()] = index;
        index += 1;
      }

    return indices;
  }

  inline int pdf_object_json::destination_page(QPDFObjectHandle destination,
                                               const std::map<QPDFObjGen, int>& indices,
                                               bool integer_index)
  {
    if(not destination.isArray() or destination.getArrayNItems() == 0)
      {
        return -1;
      }

    QPDFObjectHandle page = destination.getArrayItem(0);
    if(page.isInteger())
      {
        const long long index = page.getIntValue();
        return integer_index and index >= 0 and index < static_cast<long long>(indices.size())
               ? static_cast<int>(index) : -1;
      }
    if(not page.isIndirect())
      {
        return -1;
      }

    auto itr = indices.find(page.getObjGen());
    return itr == indices.end() ? -1 : itr->second;
  }

  inline QPDFObjectHandle pdf_object_json::resolve_destination(
    QPDFObjectHandle destination, QPDFOutlineDocumentHelper& resolver)
  {
    if(destination.isDictionary())
      {
        auto type = destination.getKey("/S");
        if(not type.isNull() and not type.isNameAndEquals("/GoTo"))
          {
            return QPDFObjectHandle::newNull();
          }
        destination = destination.getKey("/D");
      }
    if(destination.isName() or destination.isString())
      {
        destination = resolver.resolveNamedDest(destination);
      }
    if(destination.isDictionary()) // qpdf < 12 does not unwrap a << /D [...] >> named destination
      {
        destination = destination.getKey("/D");
      }
    return destination.isArray() ? destination : QPDFObjectHandle::newNull();
  }

  inline QPDFObjectHandle pdf_object_json::item_destination(
    QPDFObjectHandle item, QPDFOutlineDocumentHelper& resolver)
  {
    auto explicit_target = item.getKey("/Dest");
    return resolve_destination(explicit_target.isNull() ? item.getKey("/A") : explicit_target,
                               resolver);
  }

  inline nlohmann::json pdf_object_json::destination_to_json(QPDFObjectHandle destination,
                                                             const std::map<QPDFObjGen, int>& indices)
  {
    if(not destination.isArray() or destination.getArrayNItems() == 0)
      {
        return nullptr;
      }

    nlohmann::json result = nlohmann::json::object();

    int page = destination_page(destination, indices);
    result["page"] = (page < 0) ? nlohmann::json(nullptr) : nlohmann::json(page);

    result["kind"] = nullptr;
    result["arguments"] = nlohmann::json::array();

    int number_of_items = destination.getArrayNItems();
    if(number_of_items > 1 and destination.getArrayItem(1).isName())
      {
        result["kind"] = destination.getArrayItem(1).getName();
      }
    for(int index = 2; index < number_of_items; index++)
      {
        result["arguments"].push_back(to_json(destination.getArrayItem(index), 1));
      }

    return result;
  }

}

#endif
