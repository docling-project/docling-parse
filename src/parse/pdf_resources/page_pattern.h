//-*-C++-*-

#ifndef PDF_PAGE_PATTERN_RESOURCE_H
#define PDF_PAGE_PATTERN_RESOURCE_H

namespace pdflib
{

  // One /Pattern resource (ISO 32000-1, 8.7.3).
  //
  //   PatternType 1  tiling   -- a content stream replayed on a lattice
  //   PatternType 2  shading  -- a shading painted through the fill region
  //
  // Only the data is held here; painting a tiling pattern means running its
  // content stream, which only the stream decoder can do.
  template<>
  class pdf_resource<PAGE_PATTERN>
  {
  public:

    pdf_resource();
    ~pdf_resource();

    void set(const std::string& key, QPDFObjectHandle obj);

    bool is_valid() const { return type_ == 1 or type_ == 2; }
    int get_pattern_type() const { return type_; }

    // Tiling only: 1 = coloured (the cell sets its own colours), 2 =
    // uncoloured (the cell is a stencil painted in the scn operand colour).
    int get_paint_type() const { return paint_type_; }

    // The cell decoded into render instructions in pattern space, cached per
    // paint colour key ("" for a coloured pattern) so a hatch used by every
    // region of a CAD sheet is decoded once per page, not once per fill.
    std::shared_ptr<pdf_render_instructions> get_decoded_cell(const std::string& color_key) const
    {
      auto it = cell_cache_.find(color_key);
      return it == cell_cache_.end() ? nullptr : it->second;
    }

    void set_decoded_cell(const std::string& color_key,
                          std::shared_ptr<pdf_render_instructions> cell,
                          std::shared_ptr<page_item<PAGE_IMAGES> > images) const
    {
      cell_cache_[color_key] = std::move(cell);
      cell_images_cache_[color_key] = std::move(images);
    }

    // The images the cell draws, kept so a fill can report one page image
    // over the region it covers: downstream OCR decisions are made on the
    // page's image rectangles.
    std::shared_ptr<page_item<PAGE_IMAGES> > get_decoded_cell_images(const std::string& color_key) const
    {
      auto it = cell_images_cache_.find(color_key);
      return it == cell_images_cache_.end() ? nullptr : it->second;
    }

    // True while the cell is being decoded: a cell that paints with its own
    // pattern must not recurse into itself.
    bool is_decoding() const { return decoding_; }
    void set_decoding(bool on) const { decoding_ = on; }

    // Pattern space -> the default space of the page (NOT the CTM in force
    // when the pattern is used; 8.7.3.1).
    const std::array<double, 9>& get_matrix() const { return matrix_; }

    bool has_bbox() const { return has_bbox_; }
    const std::array<double, 4>& get_bbox() const { return bbox_; }

    double get_x_step() const { return x_step_; }
    double get_y_step() const { return y_step_; }

    // Tiling only: the pattern cell's own resources and content stream.
    QPDFObjectHandle get_resources() const { return resources_; }
    // QPDFObjectHandle's accessors are non-const in the qpdf releases we
    // build against, so go through a copy (the handle is a shared reference,
    // copying it costs nothing) -- the same way page_xobject_form does.
    bool has_resources() const
    {
      QPDFObjectHandle resources = resources_;
      return resources.isDictionary();
    }

    // Parsed once and cached: a hatch pattern is painted once per filled
    // region, and a CAD sheet has thousands of them.
    const std::vector<qpdf_stream_instruction>& parse_stream() const;
#ifdef DOCLING_PDF_STATE_LIFETIME_TESTING
    bool has_parsed_stream() const { return stream_parsed_; }
#endif

    // Shading pattern only.
    QPDFObjectHandle get_shading() const { return shading_; }

  private:

#ifdef DOCLING_PDF_STATE_LIFETIME_TESTING
    friend struct stream_state_lifetime_test_access;
    inline static thread_local void (*parse_test_hook)(std::vector<qpdf_stream_instruction>&) = nullptr;
#endif

    std::string key_;
    int type_ = 0;
    int paint_type_ = 1;

    std::array<double, 9> matrix_ = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    bool has_bbox_ = false;
    std::array<double, 4> bbox_ = {0, 0, 0, 0};
    double x_step_ = 0.0;
    double y_step_ = 0.0;

    QPDFObjectHandle qpdf_pattern_;
    QPDFObjectHandle resources_;
    QPDFObjectHandle shading_;

    mutable std::map<std::string, std::shared_ptr<pdf_render_instructions> > cell_cache_;
    mutable std::map<std::string, std::shared_ptr<page_item<PAGE_IMAGES> > > cell_images_cache_;
    mutable bool decoding_ = false;

    mutable bool stream_parsed_ = false;
    mutable std::vector<qpdf_stream_instruction> stream_cache_;
  };

  pdf_resource<PAGE_PATTERN>::pdf_resource()
  {}

  pdf_resource<PAGE_PATTERN>::~pdf_resource()
  {}

  void pdf_resource<PAGE_PATTERN>::set(const std::string& key, QPDFObjectHandle obj)
  {
    key_ = key;
    qpdf_pattern_ = obj;

    QPDFObjectHandle dict = obj.isStream() ? obj.getDict() : obj;
    if(not dict.isDictionary())
      {
        LOG_S(WARNING) << "pattern " << key_ << ": not a dictionary";
        return;
      }

    if(dict.hasKey("/PatternType") and dict.getKey("/PatternType").isInteger())
      {
        type_ = static_cast<int>(dict.getKey("/PatternType").getIntValue());
      }

    if(dict.hasKey("/PaintType") and dict.getKey("/PaintType").isInteger())
      {
        paint_type_ = static_cast<int>(dict.getKey("/PaintType").getIntValue());
      }

    if(dict.hasKey("/Matrix") and dict.getKey("/Matrix").isArray() and
       dict.getKey("/Matrix").getArrayNItems() >= 6)
      {
        QPDFObjectHandle m = dict.getKey("/Matrix");
        double v[6] = {1, 0, 0, 1, 0, 0};
        for(int i = 0; i < 6; i++)
          {
            QPDFObjectHandle item = m.getArrayItem(i);
            if(item.isNumber()) { v[i] = utils::numeric::locale_safe_numeric_value(item); }
          }
        // Row-vector 3x3, matching the decoder's trafo_matrix layout.
        matrix_ = { v[0], v[1], 0.0,
                    v[2], v[3], 0.0,
                    v[4], v[5], 1.0 };
      }

    if(dict.hasKey("/BBox") and dict.getKey("/BBox").isArray() and
       dict.getKey("/BBox").getArrayNItems() >= 4)
      {
        QPDFObjectHandle b = dict.getKey("/BBox");
        for(int i = 0; i < 4; i++)
          {
            QPDFObjectHandle item = b.getArrayItem(i);
            if(item.isNumber()) { bbox_[i] = utils::numeric::locale_safe_numeric_value(item); }
          }
        has_bbox_ = true;
      }

    if(dict.hasKey("/XStep") and dict.getKey("/XStep").isNumber())
      {
        x_step_ = utils::numeric::locale_safe_numeric_value(dict.getKey("/XStep"));
      }
    if(dict.hasKey("/YStep") and dict.getKey("/YStep").isNumber())
      {
        y_step_ = utils::numeric::locale_safe_numeric_value(dict.getKey("/YStep"));
      }

    // A missing or zero step means "one cell, no repetition"; fall back to the
    // bbox extent so the tiling loop always advances.
    if(x_step_ <= 0.0 and has_bbox_) { x_step_ = bbox_[2] - bbox_[0]; }
    if(y_step_ <= 0.0 and has_bbox_) { y_step_ = bbox_[3] - bbox_[1]; }

    if(dict.hasKey("/Resources")) { resources_ = dict.getKey("/Resources"); }
    if(dict.hasKey("/Shading"))   { shading_   = dict.getKey("/Shading"); }

    LOG_S(INFO) << "pattern " << key_ << ": type " << type_
                << " steps=(" << x_step_ << ", " << y_step_ << ")"
                << (has_bbox_ ? " with /BBox" : " no /BBox");
  }

  const std::vector<qpdf_stream_instruction>& pdf_resource<PAGE_PATTERN>::parse_stream() const
  {
    if(stream_parsed_)
      {
        return stream_cache_;
      }
    std::vector<qpdf_stream_instruction>& insts = stream_cache_;

    QPDFObjectHandle stream = qpdf_pattern_;
    if(not stream.isStream())
      {
        stream_parsed_ = true;
        return insts;
      }

    try
      {
#ifdef DOCLING_PDF_STATE_LIFETIME_TESTING
        if(parse_test_hook) { parse_test_hook(insts); }
#endif
        qpdf_stream_decoder decoder(insts);
        decoder.decode(stream);
      }
    catch(const std::bad_alloc&)
      {
        std::vector<qpdf_stream_instruction>().swap(insts);
        throw;
      }
    catch(const std::exception& e)
      {
        std::vector<qpdf_stream_instruction>().swap(insts);
        LOG_S(WARNING) << "pattern " << key_ << ": content stream unreadable: " << e.what();
      }
    catch(...)
      {
        std::vector<qpdf_stream_instruction>().swap(insts);
        throw;
      }

    stream_parsed_ = true;
    return insts;
  }

}

#endif
