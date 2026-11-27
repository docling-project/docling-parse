//-*-C++-*-

// Locale-independent numeric parsing utilities.
//
// Problem: std::stod() and std::atof() honour LC_NUMERIC, so under
// locales that use ',' as the decimal separator (e.g. fr_FR, de_DE,
// pt_BR) every floating-point value read from a PDF is silently
// corrupted — "72.5" parses as 72.0 because the '.' is not recognised
// as a decimal point.
//
// Solution: parse with strtod_l in the C locale instead of the process locale.
// We provide two helpers:
//
//   1. locale_safe_stod(str)         — drop-in replacement for std::stod
//   2. locale_safe_numeric_value(obj) — safe wrapper around QPDF's
//      QPDFObjectHandle::getNumericValue(), which internally calls
//      the locale-sensitive atof().
//
// See: https://github.com/docling-project/docling/issues/1455

#ifndef PDF_UTILS_NUMERIC_H
#define PDF_UTILS_NUMERIC_H

#include <algorithm>
#include <clocale>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <stdexcept>

#if defined(__APPLE__)
#include <xlocale.h>
#endif

#include <qpdf/QPDFObjectHandle.hh>

namespace utils
{
  namespace numeric
  {

    // Locale-independent replacement for std::stod().
    //
    // strtod in the C locale: out-of-range values give what atof gave there
    // before routing (+-HUGE_VAL, a subnormal or +-0) instead of failing the
    // page, the same on libc++ and libstdc++.
    //
    // Throws std::invalid_argument if nothing converts or the converted prefix
    // holds an x/X or n/N (hex, inf and nan are not PDF numbers), and
    // std::runtime_error if the C locale cannot be created. Like std::stod(),
    // it stores the number of characters read in *consumed if that is not null.
    inline double locale_safe_stod(const std::string& str, std::size_t* consumed = nullptr)
    {
#if defined(_WIN32)
      static const _locale_t c_locale = _create_locale(LC_NUMERIC, "C");
      if (c_locale == nullptr)
        {
          throw std::runtime_error("locale_safe_stod: _create_locale(LC_NUMERIC, \"C\") failed");
        }
      char* end = nullptr;
      const double value = _strtod_l(str.c_str(), &end, c_locale);
#else
      static const locale_t c_locale = newlocale(LC_NUMERIC_MASK, "C", static_cast<locale_t>(0));
      if (c_locale == static_cast<locale_t>(0))
        {
          throw std::runtime_error("locale_safe_stod: newlocale(LC_NUMERIC_MASK, \"C\") failed");
        }
      char* end = nullptr;
      const double value = strtod_l(str.c_str(), &end, c_locale);
#endif

      // only the converted prefix: in "1%note" a comment follows the number
      const std::size_t length = static_cast<std::size_t>(end - str.c_str());
      if (length == 0 or str.find_first_of("xXnN") < length)
        {
          throw std::invalid_argument(
            "locale_safe_stod: no valid conversion for \"" + str + "\"");
        }

      if (consumed != nullptr)
        {
          *consumed = length;
        }

      return value;
    }

    // Locale-independent wrapper around QPDFObjectHandle::getNumericValue().
    //
    // QPDF's getNumericValue() calls atof() internally for real
    // numbers, which is locale-sensitive.  For integers, getIntValue()
    // is safe (no decimal point involved).  For reals, we re-parse
    // the string representation using locale_safe_stod().
    //
    // This function is a drop-in replacement for obj.getNumericValue()
    // anywhere a QPDFObjectHandle is known to be a number. By value, so it
    // also takes the temporaries getKey() and getArrayItem() return.
    inline double locale_safe_numeric_value(QPDFObjectHandle obj)
    {
      if (obj.isInteger())
        {
          return static_cast<double>(obj.getIntValue());
        }
      else if (obj.isReal())
        {
          // Re-parse from the string representation instead of
          // relying on QPDF's atof()-based getNumericValue().
          return locale_safe_stod(obj.getRealValue());
        }
      else
        {
          throw std::invalid_argument(
            "locale_safe_numeric_value: QPDF object is neither integer nor real");
        }
    }

    // True and `count` values if `array` is an array of exactly `count` numbers.
    inline bool locale_safe_numbers(QPDFObjectHandle array, double* values, int count)
    {
      if (not array.isArray() or array.getArrayNItems() != count)
        {
          return false;
        }
      for (int i = 0; i < count; i++)
        {
          QPDFObjectHandle item = array.getArrayItem(i);
          if (not item.isNumber())
            {
              return false;
            }
          values[i] = locale_safe_numeric_value(item);
        }
      return true;
    }

    // Replacements for QPDFObjectHandle::getArrayAsRectangle() and
    // getArrayAsMatrix(), which read reals through getNumericValue() too.
    // Same results as QPDF 12: normalized corners, all zeros if malformed.
    inline QPDFObjectHandle::Rectangle locale_safe_rectangle(QPDFObjectHandle array)
    {
      double v[4];
      if (not locale_safe_numbers(array, v, 4))
        {
          return {};
        }
      return {std::min(v[0], v[2]), std::min(v[1], v[3]), std::max(v[0], v[2]), std::max(v[1], v[3])};
    }

    inline QPDFObjectHandle::Matrix locale_safe_matrix(QPDFObjectHandle array)
    {
      double v[6];
      if (not locale_safe_numbers(array, v, 6))
        {
          return {};
        }
      return {v[0], v[1], v[2], v[3], v[4], v[5]};
    }

    // Runs the current thread with LC_NUMERIC "C" until destroyed, then
    // restores the thread's previous locale; the process locale is not
    // touched. For QPDF's own atof()/strtod() calls (page, annotation and
    // form helpers), which the functions above cannot reach.
    class c_numeric_locale_scope
    {
    public:

#if defined(_WIN32)
      c_numeric_locale_scope()
      {
        // copy the name before switching modes: a throwing copy then leaves the thread as it was
        const char* current = std::setlocale(LC_NUMERIC, nullptr);
        previous = current == nullptr ? "C" : current;
        previous_mode = _configthreadlocale(_ENABLE_PER_THREAD_LOCALE);
        std::setlocale(LC_NUMERIC, "C");
      }

      ~c_numeric_locale_scope()
      {
        std::setlocale(LC_NUMERIC, previous.c_str());
        if (previous_mode != -1)
          {
            _configthreadlocale(previous_mode);
          }
      }
#else
      c_numeric_locale_scope()
      {
        locale_t base = duplocale(uselocale(static_cast<locale_t>(0)));
        if (base == static_cast<locale_t>(0))
          {
            return;
          }
        numeric = newlocale(LC_NUMERIC_MASK, "C", base);
        if (numeric == static_cast<locale_t>(0))
          {
            freelocale(base);
            return;
          }
        previous = uselocale(numeric);
      }

      ~c_numeric_locale_scope()
      {
        if (numeric != static_cast<locale_t>(0))
          {
            uselocale(previous);
            freelocale(numeric);
          }
      }
#endif

      c_numeric_locale_scope(const c_numeric_locale_scope&) = delete;
      c_numeric_locale_scope& operator=(const c_numeric_locale_scope&) = delete;

    private:

#if defined(_WIN32)
      int previous_mode = -1;
      std::string previous;
#else
      locale_t numeric = static_cast<locale_t>(0);
      locale_t previous = static_cast<locale_t>(0);
#endif
    };

  }
}

#endif
