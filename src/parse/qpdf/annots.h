//-*-C++-*-

#ifndef QPDF_ANNOTS_H
#define QPDF_ANNOTS_H

#include <sstream>
#include <iostream>
#include <iomanip>
#include <unordered_set>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include <qpdf/QPDF.hh>


namespace pdflib
{
  // One row of a page's annotation table (L195 (4), L199): the dictionary at position `index` of the page's
  // /Annots array, whatever its /Type and /Subtype; a non-dictionary entry has no row.
  struct annotation_row
  {
    std::int32_t index = 0;
    std::string subtype; // the /Subtype name as written ("/Link"); empty when missing

    // the /Rect in PDF user space as stored, not ordered; NaN where missing or not a number
    double rect_x0 = NAN, rect_y0 = NAN, rect_x1 = NAN, rect_y1 = NAN;

    // the parser's only: the /Rect in the page frame, ordered; NaN when a raw number is NaN
    double x0 = NAN, y0 = NAN, x1 = NAN, y1 = NAN;
  };

  // The one reader of a page's /Annots, for the parser and the editor's page view alike.
  inline std::vector<annotation_row> read_annotation_rows(QPDFObjectHandle page)
  {
    std::vector<annotation_row> rows;
    if(not page.isDictionary()) { return rows; }

    QPDFObjectHandle annots = page.getKey("/Annots");
    if(not annots.isArray()) { return rows; }

    for(int i=0; i<annots.getArrayNItems(); i++)
      {
        QPDFObjectHandle annot = annots.getArrayItem(i);
        if(not annot.isDictionary()) { continue; }

        annotation_row row;
        row.index = i;
        row.subtype = to_string(annot, "/Subtype").second; // as the page decoder reads it

        QPDFObjectHandle rect = annot.getKey("/Rect");
        double* raw[4] = {&row.rect_x0, &row.rect_y0, &row.rect_x1, &row.rect_y1};
        for(int d=0; rect.isArray() and d<rect.getArrayNItems() and d<4; d++)
          {
            QPDFObjectHandle num = rect.getArrayItem(d);
            if(num.isNumber()) { *raw[d] = utils::numeric::locale_safe_numeric_value(num); }
          }

        rows.push_back(std::move(row));
      }

    return rows;
  }

  nlohmann::json extract_annots_in_json(QPDFObjectHandle obj)
  {
    LOG_S(INFO) << __FUNCTION__;

    nlohmann::json result;

    if(obj.isDictionary() and obj.hasKey("/Annot"))
      {
        QPDFObjectHandle annot = obj.getKey("/Annot");
        if(not annot.isNull())
          {
            result = to_json(annot);
          }
      }
    else if(obj.isDictionary() and obj.hasKey("/Annots"))
      {
        QPDFObjectHandle annots = obj.getKey("/Annots");
        if(not annots.isNull())
          {
            result = to_json(annots);
          }
      }

    return result;
  }

  /*** Top level Annotations ***/

  nlohmann::json extract_acroform_in_json(QPDF& pdf_obj,
					  QPDFObjectHandle& root)
  {
    nlohmann::json result = nlohmann::json::value_t::null;
    
    if(root.hasKey("/AcroForm"))
      {
	LOG_S(INFO) << "/AcroForm detected!";
	
	try
	  {
	    result = to_json(root.getKey("/AcroForm"));
	  }
	catch(const std::exception& exc)
	  {
	    LOG_S(ERROR) << "encountered exception: " << exc.what(); 
	  }
      }
    else
      {
	LOG_S(INFO) << "no /AcroForm detected ...";
      }

    return result;
  }

  nlohmann::json extract_metadata_in_json(QPDF& pdf_obj,
					  QPDFObjectHandle& root)
  {
    nlohmann::json result = nlohmann::json::value_t::null;

    if(root.hasKey("/Metadata"))
      {
	LOG_S(INFO) << "/Metadata detected!";
	
	try
	  {
	    QPDFObjectHandle metadata = root.getKey("/Metadata");

	    if(metadata.isStream())
	      {
		auto ptr = metadata.getStreamData(qpdf_dl_all);
		
		// Convert raw data to std::string
		std::string content(reinterpret_cast<const char*>(ptr->getBuffer()), ptr->getSize());
		LOG_S(INFO) << "content (1): " << content;
		
		// Remove \r and \n characters
		content = std::regex_replace(content, std::regex("(\\r|\\n)+"), "");
		LOG_S(INFO) << "content (2): " << content;
		
		// Replace multiple spaces with a single space
		content = std::regex_replace(content, std::regex("\\s{2,}"), " ");
		LOG_S(INFO) << "content (3): " << content;
		
		if(utils::string::is_valid_utf8(content))
		  {
		    //LOG_S(INFO) << content;
		    result = content;
		  }
		else
		  {
		    LOG_S(WARNING) << "meta-data is not utf8 compliant, fixing it";
		    
		    std::string content_utf8 = utils::string::fix_into_valid_utf8(content);
		    //LOG_S(INFO) << content;
		    //LOG_S(INFO) << content_utf8;		    

		    result = content_utf8;
		  }
	      }
	    else
	      {
		LOG_S(ERROR) << "metadata is not a stream"; 
	      }
	  }
	catch(const std::exception& exc)
	  {
	    LOG_S(ERROR) << "encountered exception: " << exc.what(); 
	  }
      }
    else
      {
	LOG_S(INFO) << "no /Metadata detected ...";
      }
    
    return result;
  }

  nlohmann::json extract_language_in_json(QPDF& pdf_obj,
					  QPDFObjectHandle& root)
  {
    nlohmann::json result = nlohmann::json::value_t::null;

    if(root.hasKey("/Lang"))
      {
	LOG_S(INFO) << "/Lang detected!";	
	
        std::string lang = root.getKey("/Lang").getUTF8Value();

	std::string lang_utf8 = utils::string::fix_into_valid_utf8(lang);
	result = lang_utf8;
      }
    else
      {
	LOG_S(INFO) << "no /Lang detected ...";	
      }
    
    return result;
  }
  
  nlohmann::json extract_document_annotations_in_json(QPDF& pdf_obj,
						      QPDFObjectHandle& root)
  {
    LOG_S(INFO) << __FUNCTION__;
    
    nlohmann::json annots = nlohmann::json::object({});

    annots["form"] = extract_acroform_in_json(pdf_obj, root);
    
    annots["meta_xml"] = extract_metadata_in_json(pdf_obj, root);

    annots["language"] = extract_language_in_json(pdf_obj, root);

    // The table-of-contents is composed by pdf_decoder<DOCUMENT>, not here: it
    // resolves destinations against the page geometry, and pdf_outline therefore
    // depends on page_item<PAGE_DIMENSION>, which is declared after this header.

    LOG_S(INFO) << "annotations: " << annots.dump(2);
    
    return annots;
  }

}

#endif
