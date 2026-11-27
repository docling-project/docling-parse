//-*-C++-*-

#ifndef PDF_OUTLINE_HELPER_H
#define PDF_OUTLINE_HELPER_H

#include <utility>
#include <vector>

#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjGen.hh>
#include <qpdf/QPDFOutlineDocumentHelper.hh>

namespace pdflib
{
#if QPDF_MAJOR_VERSION < 12
  namespace outline_helper_detail
  {
    // Walk the outline as qpdf 11's QPDFOutlineObjectHelper does (depth > 50
    // stops, an item's children are read once) and cut each /Next that leads
    // back into its own sibling list, where qpdf 12 stops the list.
    inline void cut_sibling_cycles(QPDFObjectHandle first, int depth, QPDFObjGen::set& expanded,
                                   std::vector<std::pair<QPDFObjectHandle, QPDFObjectHandle>>& cut)
    {
      if(depth > 50)
        {
          return;
        }
      QPDFObjGen::set siblings;
      QPDFObjectHandle previous;
      for(QPDFObjectHandle item = first; not item.isNull(); item = item.getKey("/Next"))
        {
          if(not siblings.add(item))
            {
              cut.emplace_back(previous, previous.getKey("/Next"));
              previous.removeKey("/Next");
              return;
            }
          if(expanded.add(item))
            {
              cut_sibling_cycles(item.getKey("/First"), depth + 1, expanded, cut);
            }
          previous = item;
        }
    }
  }
#endif

  // QPDFOutlineDocumentHelper reads the whole outline when it is constructed.
  // qpdf < 12 (RHEL 10 ships 11.8) follows a /Next cycle below the top level
  // forever, so the cycles are cut while it reads and restored afterwards.
  inline QPDFOutlineDocumentHelper make_outline_helper(QPDF& qpdf)
  {
#if QPDF_MAJOR_VERSION < 12
    std::vector<std::pair<QPDFObjectHandle, QPDFObjectHandle>> cut;
    auto outlines = qpdf.getRoot().getKey("/Outlines");
    if(outlines.isDictionary())
      {
        QPDFObjGen::set expanded;
        outline_helper_detail::cut_sibling_cycles(outlines.getKey("/First"), 1, expanded, cut);
      }
    struct restore
    {
      std::vector<std::pair<QPDFObjectHandle, QPDFObjectHandle>>& cut;
      ~restore()
      {
        for(auto& [item, next] : cut)
          {
            item.replaceKey("/Next", next);
          }
      }
    } guard{cut};
    QPDFOutlineDocumentHelper helper(qpdf);
    return helper;
#else
    return QPDFOutlineDocumentHelper(qpdf);
#endif
  }
}

#endif
