//-*-C++-*-

#ifndef QPDF_PAGE_ERROR_H
#define QPDF_PAGE_ERROR_H

#include <exception>
#include <new>
#include <string>
#include <utility>

#include <qpdf/QPDFExc.hh>

#include <parse/qpdf/load_error.h>
#include <parse/qpdf/page_integrity.h>

namespace pdflib
{
  // A page that fails with a category of its own (the form guard). Not a runtime_error, so the
  // stream decoder's per-operator recovery does not swallow it.
  class page_error : public std::exception
  {
  public:
    page_error(std::string category, std::string message):
      category(std::move(category)), message(std::move(message)) {}
    const char* what() const noexcept override { return message.c_str(); }
    const std::string& get_category() const { return category; }
  private:
    std::string category;
    std::string message;
  };

  // The category of a failed page (L190), shared by the parser's workers and the
  // editor: a qpdf error by its code, a missing page object as damaged, out of
  // memory as internal, a page_error by its own category, anything else unknown.
  inline std::string page_error_category(std::exception_ptr error)
  {
    try
      {
        std::rethrow_exception(error);
      }
    catch(const page_error& exc)
      {
        return exc.get_category();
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
