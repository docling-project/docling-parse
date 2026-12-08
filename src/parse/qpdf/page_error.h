//-*-C++-*-

#ifndef QPDF_PAGE_ERROR_H
#define QPDF_PAGE_ERROR_H

#include <exception>
#include <new>
#include <string>

#include <qpdf/QPDFExc.hh>

#include <parse/qpdf/load_error.h>
#include <parse/qpdf/page_integrity.h>

namespace pdflib
{
  // The category of a failed page (L190), shared by the parser's workers and the
  // editor: a qpdf error by its code, a missing page object as damaged, out of
  // memory as internal, anything else unknown.
  inline std::string page_error_category(std::exception_ptr error)
  {
    try
      {
        std::rethrow_exception(error);
      }
    catch(const QPDFExc& exc)
      {
        return load_error::category_of(exc.getErrorCode());
      }
    catch(const missing_page_object_error&)
      {
        return load_error::DAMAGED;
      }
    catch(const std::bad_alloc&)
      {
        return load_error::INTERNAL;
      }
    catch(...)
      {
        return load_error::UNKNOWN;
      }
  }
}

#endif
