//-*-C++-*-

#ifndef PDF_PAGE_DECODER_H
#define PDF_PAGE_DECODER_H

#include <optional>
#include <tuple>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFFormFieldObjectHelper.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <nlohmann/json.hpp>

#include <parse/qpdf/logger.h>

namespace pdflib
{

  template<>
  class pdf_decoder<PAGE>
  {
  public:

    pdf_decoder(QPDFObjectHandle page, int page_num, bool resolve_inherited_resources = false);

    // Thread-safe constructor: creates its own QPDF document from the shared buffer
    pdf_decoder(std::shared_ptr<std::string> buffer,
                std::optional<std::string> password,
                int orig_page_num, // original page-number of the pdf
		int curr_page_num, // page number in the buffer. The buffer might only be a single pdf page
                bool keep_qpdf_warnings = false);

    ~pdf_decoder();

    int get_page_number();

    bool is_thread_safe() const { return thread_safe; }

    // The page is a copy (pdf_decoder<DOCUMENT>::get_thread_safe_page_buffer): the annotation rows of the file's
    // page, whose dictionary entries the copy's /Annots holds in order.
    void set_source_annotations(std::vector<annotation_row> rows) { source_annotation_rows = std::move(rows); }

    // Typed accessors
    page_item<PAGE_CELLS>& get_page_cells() { return page_cells; }
    page_item<PAGE_SHAPES>& get_page_shapes() { return page_shapes; }
    page_item<PAGE_IMAGES>& get_page_images() { return page_images; }
    page_item<PAGE_DIMENSION>& get_page_dimension() { return page_dimension; }

    page_item<PAGE_WIDGETS>& get_page_widgets() { return page_widgets; }
    page_item<PAGE_HYPERLINKS>& get_page_hyperlinks() { return page_hyperlinks; }

    // page_cells is the internal base stream used to derive words/lines; it is
    // also the public char output unless keep_char_cells suppressed it.
    page_item<PAGE_CELLS>& get_char_cells() { return char_cells_kept ? page_cells : no_char_cells; }
    page_item<PAGE_CELLS>& get_word_cells() { return word_cells; }
    page_item<PAGE_CELLS>& get_line_cells() { return line_cells; }

    // Create word/line cells from page_cells
    void create_word_cells(const decode_config& config);
    void create_line_cells(const decode_config& config);

    void decode_page(const decode_config& config);

    // Get timing information for this page
    pdf_timings& get_timings() { return timings; }
    const pdf_timings& get_timings() const { return timings; }

    // Get render instructions collected during decode
    pdf_render_instructions& get_instructions() { return instructions; }

    // Move the post-decode state into a page_storage (plan §8). The decoder
    // is left without its content and is meant to be destroyed right after.
    std::shared_ptr<page_storage> finalize();

  private:

    bool has_marked_content = false;
    bool resolve_inherited_resources = false;

    void decode_dimensions();

    // Resources
    void decode_resources(const decode_config& config);
    void decode_resources_low_level(const decode_config& config);

    void decode_grphs();

    void decode_fonts();

    void decode_colorspaces();

    void decode_shadings();
    void decode_patterns();

    void decode_xobjects(const decode_config& config);

    // Contents
    void decode_contents(const decode_config& config);

    void decode_annots_from_qpdf();
    // `listed`: the page's /Annots, whose positions key the rows' `annotation`; else the /Annot quirk (-1)
    void extract_page_items_from_annots(QPDFObjectHandle annots, bool listed);

    void add_page_cell_from_annot(QPDFObjectHandle annot);
    void add_page_hyperlink_from_annot(QPDFObjectHandle annot, std::int32_t annotation);
    void add_page_widget_from_annot(QPDFObjectHandle annot, std::int32_t annotation);

    // Load /AcroForm/DR/Font into acroform_fonts (called once before widget processing).
    void load_acroform_dr_fonts();

    // Resolve /AP/N — a single stream, or a dictionary of appearance
    // states (checkboxes / radio buttons) selected by /AS — and decode
    // the selected stream.
    void decode_annot_appearance(QPDFObjectHandle annot,
                                 const std::array<double, 4>& bbox,
                                 bool is_widget);

    // Whether an annotation without special handling is drawn on the page:
    // it needs a rectangle and a normal appearance, must not be hidden, and
    // must not be one of the subtypes a viewer never paints in place.
    static bool annot_is_rendered(QPDFObjectHandle annot, const std::string& subtype);

    // Parse the /AP/N appearance stream, extract cells in AP-local coords,
    // shift by bbox origin to page coords, and append to page_cells.
    void decode_ap_stream(QPDFObjectHandle ap_stream,
                          const std::array<double, 4>& bbox,
                          bool is_widget);

    // The matrix that carries an appearance stream from its own space onto
    // the page: its /Matrix, followed by the fit of the transformed /BBox
    // onto the annotation /Rect (ISO 32000-1, 12.5.5, "Algorithm: appearance
    // streams").
    static std::array<double, 6> appearance_matrix(QPDFObjectHandle ap_stream,
                                                   const std::array<double, 4>& rect);

    void rotate_contents();

    bool can_reuse_sanitised_cells_for_line_cells(const decode_config& config) const;

    void sanitise_contents(const decode_config& config);

  private:

    bool thread_safe;

    // Owned QPDF document (only used in thread-safe mode)
    std::shared_ptr<std::string> owned_buffer;
    std::unique_ptr<QPDF> owned_qpdf_document;

    QPDFObjectHandle qpdf_page;

    int orig_page_number;
    int curr_page_number;

    QPDFObjectHandle qpdf_resources;
    QPDFObjectHandle qpdf_grphs;
    QPDFObjectHandle qpdf_fonts;
    QPDFObjectHandle qpdf_colorspaces;
    QPDFObjectHandle qpdf_shadings;
    QPDFObjectHandle qpdf_patterns;
    QPDFObjectHandle qpdf_xobjects;

    // Debug-only: populated when config.populate_json_objects is true
    nlohmann::json json_page;
    nlohmann::json json_annots;

    page_item<PAGE_DIMENSION> page_dimension;

    page_item<PAGE_CELLS>  page_cells;
    page_item<PAGE_CELLS>  no_char_cells;
    bool char_cells_kept = false;
    page_item<PAGE_SHAPES> page_shapes;
    page_item<PAGE_IMAGES> page_images;

    page_item<PAGE_WIDGETS>    page_widgets;
    page_item<PAGE_HYPERLINKS> page_hyperlinks;
    std::vector<annotation_row> page_annotations;
    std::optional<std::vector<annotation_row> > source_annotation_rows;

    // line cells made by sanitise_contents, reused by create_line_cells
    page_item<PAGE_CELLS>  cells;

    // Computed cell aggregations
    page_item<PAGE_CELLS> word_cells;
    page_item<PAGE_CELLS> line_cells;
    bool sanitised_cells_created = false;
    bool word_cells_created = false;
    bool line_cells_created = false;

    std::shared_ptr<pdf_resource<PAGE_GRPHS> > page_grphs;
    std::shared_ptr<pdf_resource<PAGE_FONTS> > page_fonts;
    std::shared_ptr<pdf_resource<PAGE_COLORSPACES> > page_colorspaces;
    std::shared_ptr<pdf_resource<PAGE_SHADINGS> > page_shadings;
    std::shared_ptr<pdf_resource<PAGE_PATTERNS> > page_patterns;
    std::shared_ptr<pdf_resource<PAGE_XOBJECTS> > page_xobjects;

    decode_config page_config;  // saved at the start of decode_page for use in widget handlers

    // AcroForm /DR/Font — loaded once before widget processing, used as
    // fallback in decode_ap_stream when the AP stream has no /Resources/Font.
    std::shared_ptr<pdf_resource<PAGE_FONTS>> acroform_fonts;

    pdf_render_instructions instructions;

    // The render instructions stay in unrotated user space (the renderer
    // orients its own canvas), while page_cells, page_shapes and page_images
    // are rotated by rotate_contents() and moved to the page boundary by the
    // dimension sanitator. Geometry queries that walk the instructions apply
    // the same /Rotate and boundary origin, so their boxes land in the frame
    // of the cells.
    int page_frame_angle = 0;
    std::pair<double, double> page_frame_delta = {0.0, 0.0};
    std::pair<double, double> page_frame_origin = {0.0, 0.0};

    pdf_timings timings;
  };

  pdf_decoder<PAGE>::pdf_decoder(QPDFObjectHandle page, int page_num, bool resolve_inherited_resources):
    resolve_inherited_resources(resolve_inherited_resources),
    thread_safe(false),
    owned_buffer(nullptr),
    owned_qpdf_document(nullptr),
    qpdf_page(page),
    orig_page_number(page_num),
    curr_page_number(page_num),
    page_grphs(std::make_shared<pdf_resource<PAGE_GRPHS>>()),
    page_fonts(std::make_shared<pdf_resource<PAGE_FONTS>>()),
    page_colorspaces(std::make_shared<pdf_resource<PAGE_COLORSPACES>>()),
    page_shadings(std::make_shared<pdf_resource<PAGE_SHADINGS>>()),
    page_patterns(std::make_shared<pdf_resource<PAGE_PATTERNS>>()),
    page_xobjects(std::make_shared<pdf_resource<PAGE_XOBJECTS>>())
  {}

  pdf_decoder<PAGE>::pdf_decoder(std::shared_ptr<std::string> buffer,
                                 std::optional<std::string> password,
                                 int orig_page_num,
				 int curr_page_num,
                                 bool keep_qpdf_warnings):
    thread_safe(true),
    owned_buffer(buffer),
    owned_qpdf_document(std::make_unique<QPDF>()),
    qpdf_page(),
    orig_page_number(orig_page_num),
    curr_page_number(curr_page_num),
    page_grphs(std::make_shared<pdf_resource<PAGE_GRPHS>>()),
    page_fonts(std::make_shared<pdf_resource<PAGE_FONTS>>()),
    page_colorspaces(std::make_shared<pdf_resource<PAGE_COLORSPACES>>()),
    page_shadings(std::make_shared<pdf_resource<PAGE_SHADINGS>>()),
    page_patterns(std::make_shared<pdf_resource<PAGE_PATTERNS>>()),
    page_xobjects(std::make_shared<pdf_resource<PAGE_XOBJECTS>>())
  {
    std::string description = "thread-safe page " + std::to_string(orig_page_num);

    configure_qpdf_warnings(*owned_qpdf_document);
    owned_qpdf_document->setSuppressWarnings(!keep_qpdf_warnings);

    if(password.has_value())
      {
        owned_qpdf_document->processMemoryFile(description.c_str(),
                                               owned_buffer->c_str(),
                                               owned_buffer->size(),
                                               password.value().c_str());
      }
    else
      {
        owned_qpdf_document->processMemoryFile(description.c_str(),
                                               owned_buffer->c_str(),
                                               owned_buffer->size());
      }

    std::vector<QPDFObjectHandle> pages = owned_qpdf_document->getAllPages();

    if(curr_page_number < 0 || curr_page_number >= static_cast<int>(pages.size()))
      {
        LOG_S(ERROR) << "page " << curr_page_num << " is out of bounds (0-" << pages.size()-1 << ")";
        throw std::out_of_range("page number out of bounds: " + std::to_string(curr_page_number));
      }

    qpdf_page = pages.at(curr_page_number);
  }

  pdf_decoder<PAGE>::~pdf_decoder()
  {
    LOG_S(INFO) << "releasing memory for pdf page decoder";
  }

  int pdf_decoder<PAGE>::get_page_number()
  {
    return orig_page_number;
  }

  void pdf_decoder<PAGE>::decode_page(const decode_config& config)
  {
    page_config = config;
    sanitised_cells_created = false;

    if(owned_qpdf_document != nullptr)
      {
        owned_qpdf_document->setSuppressWarnings(!config.keep_qpdf_warnings);
      }

    utils::timer global, local;

    if(config.populate_json_objects)
      {
        local.reset();
        json_page = to_json(qpdf_page);
        timings.add_timing(pdf_timings::KEY_TO_JSON_PAGE, local.get_time());

        //LOG_S(INFO) << json_page.dump(2);
      }

    if(config.populate_json_objects)
      {
        local.reset();
        json_annots = extract_annots_in_json(qpdf_page);
        timings.add_timing(pdf_timings::KEY_EXTRACT_ANNOTS_JSON, local.get_time());

        //LOG_S(INFO) << json_annots.dump(2);
      }

    {
      local.reset();
      decode_dimensions();
      timings.add_timing(pdf_timings::KEY_DECODE_DIMENSIONS, local.get_time());
    }

    {
      local.reset();
      decode_resources(config);
      timings.add_timing(pdf_timings::KEY_DECODE_RESOURCES, local.get_time());
    }

    {
      local.reset();
      decode_contents(config);
      timings.add_timing(pdf_timings::KEY_DECODE_CONTENTS, local.get_time());
    }

    {
      local.reset();
      decode_annots_from_qpdf();
      timings.add_timing(pdf_timings::KEY_DECODE_ANNOTS, local.get_time());
    }

    {
      local.reset();
      rotate_contents();
      timings.add_timing(pdf_timings::KEY_ROTATE_CONTENTS, local.get_time());
    }

    // fix the orientation
    {
      local.reset();
      page_item_sanitator<PAGE_DIMENSION> sanitator(page_dimension);

      sanitator.sanitize(config.page_boundary); // update the top-level bbox
      sanitator.sanitize(page_cells, config.page_boundary);
      // /Rotate turns the cell box's two corners without re-sorting them (B74), and rounds them apart from
      // the four corners at 180 and 270. The box becomes the corners' bounds, as on an unrotated page and as
      // 7.28.0's Python derived it; here, after the boundary filter that reads the turned box, so the cells
      // kept stay 7.28.0's (L195 (6), L205 (4)).
      if(page_frame_angle % 360 != 0)
        {
          for(auto& cell : page_cells)
            {
              cell.x0 = std::min({cell.r_x0, cell.r_x1, cell.r_x2, cell.r_x3});
              cell.y0 = std::min({cell.r_y0, cell.r_y1, cell.r_y2, cell.r_y3});
              cell.x1 = std::max({cell.r_x0, cell.r_x1, cell.r_x2, cell.r_x3});
              cell.y1 = std::max({cell.r_y0, cell.r_y1, cell.r_y2, cell.r_y3});
            }
        }
      sanitator.sanitize(page_shapes, config.page_boundary);
      sanitator.sanitize(page_images, config.page_boundary);
      sanitator.translate(page_widgets, config.page_boundary);
      sanitator.translate(page_hyperlinks, config.page_boundary);

      // the same boundary the sanitator subtracted from the cells, read after
      // rotate_contents() so it is already in the rotated space
      std::array<double, 4> boundary = (config.page_boundary == "media_box")
        ? page_dimension.get_media_bbox()
        : page_dimension.get_crop_bbox();
      page_frame_origin = {boundary[0], boundary[1]};

      timings.add_timing(pdf_timings::KEY_SANITIZE_ORIENTATION, local.get_time());
    }

    {
      local.reset();
      page_item_sanitator<PAGE_CELLS> sanitator;

      {
        utils::timer step_timer;
        sanitator.sanitize_text(page_cells, config.do_char_normalization);
        timings.add_timing(pdf_timings::KEY_SANITIZE_CELLS_SANITIZE_TEXT,
                           step_timer.get_time());
      }
      if(config.do_remove_duplicate_cells)
        {
          utils::timer step_timer;
          sanitator.remove_overprinted_runs(page_cells);
          timings.add_timing(pdf_timings::KEY_SANITIZE_CELLS_REMOVE_DUPLICATE_CELLS,
                             step_timer.get_time());
        }
      timings.add_timing(pdf_timings::KEY_SANITIZE_CELLS, local.get_time());
    }

    if(config.do_sanitization)
      {
        local.reset();
        sanitise_contents(config);
        timings.add_timing(pdf_timings::KEY_SANITISE_CONTENTS, local.get_time());
      }
    else
      {
        LOG_S(WARNING) << "skipping sanitization!";
      }

    if(config.keep_char_cells)
      {
        char_cells_kept = true;
        has_marked_content = std::any_of(page_cells.begin(), page_cells.end(), [](const auto& cell) {
          return cell.mcid>=0 or not cell.get_artifact_type().empty();
        });
      }
    else
      {
        char_cells_kept = false;
        has_marked_content = false;
      }

    // The caps on the table rows the caller sees (L188 (3)): a page over one fails; -1 is no cap.
    const auto over_cap = [](std::size_t rows, int cap) { return cap >= 0 and rows > std::size_t(cap); };
    if(over_cap(page_shapes.size(), config.max_num_lines))
      {
        throw page_error(load_error::OVER_LIMIT, "the page has " + std::to_string(page_shapes.size())
                         + " shape rows, over max_num_lines " + std::to_string(config.max_num_lines));
      }
    if(over_cap(page_images.size(), config.max_num_bitmaps))
      {
        throw page_error(load_error::OVER_LIMIT, "the page has " + std::to_string(page_images.size())
                         + " image rows, over max_num_bitmaps " + std::to_string(config.max_num_bitmaps));
      }

    timings.add_timing(pdf_timings::KEY_DECODE_PAGE, global.get_time());
  }

  void pdf_decoder<PAGE>::decode_dimensions()
  {
    LOG_S(INFO) << __FUNCTION__;

    page_dimension.execute(qpdf_page);

    // The angle is captured here, before rotate_contents() normalizes it away:
    // the render instructions are emitted in unrotated page space, so the
    // renderer needs the original /Rotate to orient its canvas.
    instructions.set_size_instruction(page_dimension.get_media_bbox(),
                                      page_dimension.get_crop_bbox(),
                                      page_dimension.get_angle());
  }

  void pdf_decoder<PAGE>::decode_resources(const decode_config& config)
  {
    LOG_S(INFO) << __FUNCTION__;

    if(resolve_inherited_resources)
      {
        qpdf_resources = QPDFPageObjectHelper(qpdf_page).getAttribute("/Resources", false);
        if(qpdf_resources.isDictionary())
          {
            decode_resources_low_level(config);
          }
        return;
      }

    bool has_resources = qpdf_page.hasKey("/Resources");
    bool has_parent = qpdf_page.hasKey("/Parent");

    if(has_resources and has_parent)
      {
        auto parent = qpdf_page.getKey("/Parent");
        if(parent.hasKey("/Resources"))
          {
            qpdf_resources = parent.getKey("/Resources");
            decode_resources_low_level(config);
          }
        else
          {
            LOG_S(INFO) << "parent of page has no resources!";
          }

        // This might overwrite resources from the parent ...
        qpdf_resources = qpdf_page.getKey("/Resources");
        decode_resources_low_level(config);
      }
    else if(has_resources)
      {
        qpdf_resources = qpdf_page.getKey("/Resources");
        decode_resources_low_level(config);
      }
    else if(has_parent)
      {
        // /Resources is inheritable (sec 7.7.3.4): a page without its own takes
        // those of the nearest ancestor, which may be any number of levels up
        QPDFObjectHandle parent_resources = QPDFPageObjectHelper(qpdf_page.getKey("/Parent")).getAttribute("/Resources", false);
        if(parent_resources.isDictionary())
          {
            qpdf_resources = parent_resources;

            LOG_S(INFO) << "parent of page has resources!";

            decode_resources_low_level(config);
          }
        else
          {
            LOG_S(WARNING) << "page has no /Resources nor a /Parent with /Resources.";
          }
      }
    else
      {
        LOG_S(WARNING) << "page does not have any resources!";
      }

    {
      auto font_keys = page_fonts->keys();

      LOG_S(INFO) << "fonts: " << font_keys.size();
      for(auto key:font_keys)
        {
          LOG_S(INFO) << " -> font-key: '" << key << "'";
        }
    }
  }

  void pdf_decoder<PAGE>::decode_resources_low_level(const decode_config& config)
  {
    LOG_S(INFO) << __FUNCTION__;

    if(qpdf_resources.hasKey("/ExtGState"))
      {
        qpdf_grphs = qpdf_resources.getKey("/ExtGState");
        decode_grphs();
      }
    else
      {
        LOG_S(WARNING) << "page does not have any graphics state!";
      }

    if(qpdf_resources.hasKey("/Font"))
      {
        qpdf_fonts = qpdf_resources.getKey("/Font");
        decode_fonts();
      }
    else
      {
        LOG_S(WARNING) << "page does not have any fonts!";
      }

    if(qpdf_resources.hasKey("/ColorSpace"))
      {
        qpdf_colorspaces = qpdf_resources.getKey("/ColorSpace");
        decode_colorspaces();
      }
    else
      {
        LOG_S(INFO) << "page does not have any color spaces!";
      }

    if(qpdf_resources.hasKey("/Shading"))
      {
        qpdf_shadings = qpdf_resources.getKey("/Shading");
        decode_shadings();
      }

    if(qpdf_resources.hasKey("/Pattern"))
      {
        qpdf_patterns = qpdf_resources.getKey("/Pattern");
        decode_patterns();
      }
    else
      {
        LOG_S(INFO) << "page does not have any shadings!";
      }

    if(qpdf_resources.hasKey("/XObject"))
      {
        qpdf_xobjects = qpdf_resources.getKey("/XObject");
        decode_xobjects(config);
      }
    else
      {
        LOG_S(WARNING) << "page does not have any xobjects!";
      }
  }

  void pdf_decoder<PAGE>::decode_grphs()
  {
    LOG_S(INFO) << __FUNCTION__;

    page_grphs->set(qpdf_grphs, timings);
  }

  void pdf_decoder<PAGE>::decode_fonts()
  {
    LOG_S(INFO) << __FUNCTION__;

    page_fonts->set(qpdf_fonts, timings);
  }

  void pdf_decoder<PAGE>::decode_colorspaces()
  {
    LOG_S(INFO) << __FUNCTION__;

    page_colorspaces->set(qpdf_colorspaces);
  }

  void pdf_decoder<PAGE>::decode_shadings()
  {
    LOG_S(INFO) << __FUNCTION__;

    page_shadings->set(qpdf_shadings);
  }

  void pdf_decoder<PAGE>::decode_patterns()
  {
    LOG_S(INFO) << __FUNCTION__;

    page_patterns->set(qpdf_patterns);
  }

  void pdf_decoder<PAGE>::decode_xobjects(const decode_config& config)
  {
    LOG_S(INFO) << __FUNCTION__;

    // No point defiltering samples the caller will never look at: with
    // keep_bitmaps off, Do_image() drops the image entirely.
    const bool extract_bitmap_pixels =
      config.keep_bitmaps and config.extract_bitmap_pixels;

    page_xobjects->set(qpdf_xobjects, timings, extract_bitmap_pixels);
  }

  void pdf_decoder<PAGE>::decode_contents(const decode_config& config)
  {
    LOG_S(INFO) << __FUNCTION__;

    // The streams of a /Contents array are one content stream, divided at
    // token boundaries (ISO 32000-1, 7.8.2): a token, such as the array of a
    // `TJ`, can begin in one stream and end in the next. QPDF concatenates
    // them (with a newline between), so they are tokenized as one.
    QPDFObjectHandle contents = qpdf_page.getKey("/Contents");

    pdf_decoder<STREAM> stream_decoder(config,

                                       page_dimension,
                                       page_cells,
                                       page_shapes,
                                       page_images,
                                       page_fonts,
                                       page_grphs,
                                       page_colorspaces,
                                       page_shadings,
                                       page_patterns,
                                       page_xobjects,
                                       instructions,
                                       timings);

    const double attributed_before = timings.attributed_total();
    std::vector<qpdf_stream_instruction> parameters;

    // QPDF parsing and interpretation are interleaved. Report their combined
    // self-time, excluding already-attributed nested work. Timing every token
    // to reconstruct the old split would add overhead to the production path.
    {
      utils::timer content_timer;
      stream_decoder.decode_and_interprete(contents, parameters);
      const double elapsed = content_timer.get_time();
      const double attributed_during = timings.attributed_total() - attributed_before;
      timings.add_timing(pdf_timings::KEY_CONTENT_PARSE_INTERPRETE_TOTAL,
                         std::max(0.0, elapsed - attributed_during));
    }

    if(parameters.size()>0)
      {
        LOG_S(WARNING) << "page content is ending with non-zero number of parameters";
      }

    // Before any sanitizer reorders or drops cells: the tracker identifies
    // glyphs by their drawing order and compares them in page space.
    stream_decoder.apply_text_visibility();
  }

  void pdf_decoder<PAGE>::load_acroform_dr_fonts()
  {
    LOG_S(INFO) << __FUNCTION__;

    // page_fonts is already fully populated (decode_fonts ran before us).
    // Make it the base of the chain so AP streams can fall back to page-level
    // fonts (e.g. /F2) without any re-parsing.
    acroform_fonts = std::make_shared<pdf_resource<PAGE_FONTS>>(page_fonts);

    try
      {
        // Reach the document root regardless of thread-safe vs shared mode.
        QPDF* qpdf_ptr = nullptr;
        if(thread_safe and owned_qpdf_document)
          {
            qpdf_ptr = owned_qpdf_document.get();
          }
        else
          {
            qpdf_ptr = qpdf_page.getOwningQPDF();
          }

        if(not qpdf_ptr) { return; }

        auto root = qpdf_ptr->getRoot();
        if(not root.hasKey("/AcroForm")) { return; }

        auto acroform = root.getKey("/AcroForm");
        if(not acroform.isDictionary() or not acroform.hasKey("/DR")) { return; }

        auto dr = acroform.getKey("/DR");
        if(not dr.isDictionary() or not dr.hasKey("/Font")) { return; }

        auto dr_font_dict = dr.getKey("/Font");
        acroform_fonts->set(dr_font_dict, timings);

        LOG_S(INFO) << "loaded " << acroform_fonts->size() << " AcroForm /DR font(s)";
      }
    catch(const std::exception& e)
      {
        LOG_S(WARNING) << "load_acroform_dr_fonts failed: " << e.what();
      }
  }

  void pdf_decoder<PAGE>::decode_annots_from_qpdf()
  {
    LOG_S(INFO) << __FUNCTION__;

    load_acroform_dr_fonts();

    if(not qpdf_page.isDictionary())
      {
        return;
      }

    if(qpdf_page.hasKey("/Annot"))
      {
        LOG_S(INFO) << "found `/Annot`";
        QPDFObjectHandle annot = qpdf_page.getKey("/Annot");
        if(annot.isNull())
          {
            LOG_S(WARNING) << "`/Annot` key exists but resolves to null, skipping";
          }
        else
          {
            auto annot_json = to_json(annot);
            LOG_S(INFO) << "annot: " << annot_json.dump(2);

            extract_page_items_from_annots(annot, false);
          }
      }

    if(qpdf_page.hasKey("/Annots"))
      {
        LOG_S(INFO) << "found `/Annots`";
        QPDFObjectHandle annots = qpdf_page.getKey("/Annots");
        if(annots.isNull())
          {
            LOG_S(WARNING) << "`/Annots` key exists but resolves to null, skipping";
          }
        else
          {
            extract_page_items_from_annots(annots, true);
          }
      }

    page_annotations = source_annotation_rows ? *source_annotation_rows : read_annotation_rows(qpdf_page);
  }

  // FIXME: we need to expand the capabilities of the annotation extraction!
  void pdf_decoder<PAGE>::extract_page_items_from_annots(QPDFObjectHandle annots, bool listed)
  {
    LOG_S(INFO) << __FUNCTION__;

    if(not annots.isArray())
      {
        LOG_S(WARNING) << "annotation is not an array";
        return;
      }

    // the position of entry l in the file's /Annots: a copied page keeps only its dictionaries, in order
    const auto position = [&](int l) -> std::int32_t {
      if(not listed) { return -1; }
      if(not source_annotation_rows) { return l; }
      return l < static_cast<int>(source_annotation_rows->size()) ? (*source_annotation_rows)[l].index : -1;
    };

    for(int l=0; l<annots.getArrayNItems(); l++)
      {
        QPDFObjectHandle annot = annots.getArrayItem(l);

        if(annot.isString())
          {
            auto annots_json = to_json(annots);
            LOG_S(WARNING) << "skipping annot, it is a string: " << annots_json.dump(2);
            continue;
          }

        if(not annot.isDictionary())
          {
            LOG_S(WARNING) << "skipping annot, not of type `dict`!";
            continue;
          }

        // auto annot_json = to_json(annot);
        // LOG_S(INFO) << "annot " << l << ": " << annot_json.dump(2);

        // /Type is optional in an annotation dictionary (ISO 32000-1,
        // 12.5.2, Table 164): membership in the page /Annots array plus a
        // /Subtype is what makes it an annotation. Requiring /Type == /Annot
        // dropped legal annotations that omit it -- e.g. a /FreeText stamp
        // whose /Type the producer never wrote -- so only reject a /Type that
        // is present and says something other than /Annot.
        auto [has_type, type] = to_string(annot, "/Type");
        if(has_type and type!="/Annot")
          {
            continue;
          }

        auto [has_subtype, subtype] = to_string(annot, "/Subtype");
        if(not has_subtype)
          {
            continue;
          }

        // LOG_S(INFO) << "type: " << type << ", subtype: " << subtype;

        /*
          if(subtype=="/Widget" and
          annot.hasKey("/Rect") and
          annot.getKey("/Rect").isArray() and
          annot.hasKey("/V") and
          annot.hasKey("/T")
          )
          {
          add_page_cell_from_annot(annot);
          }
          else*/
        if(subtype=="/Link" and
           annot.hasKey("/Rect") and
           annot.getKey("/Rect").isArray() and
           annot.hasKey("/A")
           )
          {
            add_page_hyperlink_from_annot(annot, position(l));
          }
        else if(subtype=="/Widget" and
                annot.hasKey("/Rect") and
                annot.getKey("/Rect").isArray()
                )
          {
            add_page_widget_from_annot(annot, position(l));
          }
        else if(annot_is_rendered(annot, subtype))
          {
            // Every other markup annotation is presented through its normal
            // appearance stream (ISO 32000-1, 12.5.5). Skipping them dropped
            // page content outright: a /FreeText box carrying a footnote is
            // as much a part of the printed page as the content stream is,
            // and every other renderer draws it.
            std::array<double, 4> bbox = {0., 0., 0., 0.};
            auto rect = annot.getKey("/Rect");
            for(int d=0; d<rect.getArrayNItems() and d<bbox.size(); d++)
              {
                QPDFObjectHandle num = rect.getArrayItem(d);
                if(num.isNumber())
                  {
                    bbox[d] = utils::numeric::locale_safe_numeric_value(num);
                  }
              }

            LOG_S(INFO) << "decoding the appearance of a " << subtype << " annotation";
            decode_annot_appearance(annot, bbox, false);
          }
        else
          {
            LOG_S(WARNING) << "annot is being skipped!";
          }
      }
  }

  void pdf_decoder<PAGE>::add_page_cell_from_annot(QPDFObjectHandle annot)
  {
    auto rect = annot.getKey("/Rect");

    std::array<double, 4> bbox = {0., 0., 0., 0.};
    for(int l=0; l<rect.getArrayNItems() and l<bbox.size(); l++)
      {
        QPDFObjectHandle num = rect.getArrayItem(l);
        if(num.isNumber())
          {
            bbox[l] = utils::numeric::locale_safe_numeric_value(num);
          }
      }

    auto [has_value, text] = to_inherited_string(annot, "/V");
    if(not has_value)
      {
        text = "<unknown>";
      }

    page_item<PAGE_CELL> cell;
    {
      cell.widget = true;

      cell.x0 = bbox[0];
      cell.y0 = bbox[1];
      cell.x1 = bbox[2];
      cell.y1 = bbox[3];

      cell.r_x0 = bbox[0];
      cell.r_y0 = bbox[1];
      cell.r_x1 = bbox[2];
      cell.r_y1 = bbox[1];
      cell.r_x2 = bbox[2];
      cell.r_y2 = bbox[3];
      cell.r_x3 = bbox[0];
      cell.r_y3 = bbox[3];

      cell.text = text;
      cell.rendering_mode = 0;

      cell.space_width = 0;
      //cell.chars  = {};//chars;
      //cell.widths = {};//widths;

      cell.enc_name = "Form-font"; //font.get_encoding_name();

      cell.font_enc = "Form-font"; //to_string(font.get_encoding());
      cell.font_key = "Form-font"; //font.get_key();

      cell.font_name = "Form-font"; //font.get_name();
      cell.font_size = 0; //font_size/1000.0;

      cell.italic = false;
      cell.bold   = false;

      cell.ocr        = false;
      cell.confidence = -1.0;

      cell.stack_size  = -1;
      cell.block_count = -1;
      cell.instr_count = -1;
    }
    page_cells.push_back(cell);

  }

  void pdf_decoder<PAGE>::add_page_hyperlink_from_annot(QPDFObjectHandle annot, std::int32_t annotation)
  {
    LOG_S(INFO) << __FUNCTION__;

    auto rect = annot.getKey("/Rect");

    std::array<double, 4> bbox = {0., 0., 0., 0.};
    for(int l=0; l<rect.getArrayNItems() and l<bbox.size(); l++)
      {
        QPDFObjectHandle num = rect.getArrayItem(l);
        if(num.isNumber())
          {
            bbox[l] = utils::numeric::locale_safe_numeric_value(num);
          }
      }

    std::string uri = "";
    QPDFObjectHandle action = annot.getKey("/A");
    if(action.isDictionary())
      {
        auto [has_s, s_val] = to_string(action, "/S");
        if(has_s and s_val=="/URI")
          {
            auto [has_uri, uri_val] = to_string(action, "/URI");
            if(has_uri)
              {
                uri = uri_val;
              }
          }
      }

    page_item<PAGE_HYPERLINK> hyperlink;
    {
      // the reported box is ordered whatever corner order /Rect stores (L211, L212); `bbox` stays raw
      hyperlink.x0 = std::min(bbox[0], bbox[2]);
      hyperlink.y0 = std::min(bbox[1], bbox[3]);
      hyperlink.x1 = std::max(bbox[0], bbox[2]);
      hyperlink.y1 = std::max(bbox[1], bbox[3]);

      hyperlink.uri = uri;
      hyperlink.annotation = annotation;
    }
    page_hyperlinks.push_back(hyperlink);
  }

  void pdf_decoder<PAGE>::add_page_widget_from_annot(QPDFObjectHandle annot, std::int32_t annotation)
  {
    LOG_S(INFO) << __FUNCTION__;

    auto rect = annot.getKey("/Rect");

    std::array<double, 4> bbox = {0., 0., 0., 0.};
    for(int l=0; l<rect.getArrayNItems() and l<bbox.size(); l++)
      {
        QPDFObjectHandle num = rect.getArrayItem(l);
        if(num.isNumber())
          {
            bbox[l] = utils::numeric::locale_safe_numeric_value(num);
          }
      }

    QPDFFormFieldObjectHelper field(annot);
    std::string field_type = field.getFieldType();
    std::string field_name = field.getFullyQualifiedName();
    std::string description = field.getInheritableFieldValueAsString("/TU");
    std::uint32_t field_flags = static_cast<std::uint32_t>(field.getFlags());
    widget_name name = UNDEFINED;
    if(field_type=="/Tx") { name = TEXT_FIELD; }
    else if(field_type=="/Btn") { name = BUTTON; }
    else if(field_type=="/Ch") { name = CHOICE; }
    else if(field_type=="/Sig") { name = SIGNATURE; }
    else
      {
        LOG_S(WARNING) << "undefined ft: " << field_type;
        return;
      }

    std::string text = "";
    QPDFObjectHandle value = field.getValue();
    if(value.isString()) { text = value.getUTF8Value(); }
    else if(value.isName()) { text = name_to_utf8(value); }

    std::string appearance_state = "";
    QPDFObjectHandle appearance = annot.getKey("/AS");
    if(appearance.isName()) { appearance_state = name_to_utf8(appearance); }

    page_item<PAGE_WIDGET> widget;
    {
      widget.name = name;

      // the reported box is ordered whatever corner order /Rect stores (L211, L212); `bbox` stays raw
      widget.x0 = std::min(bbox[0], bbox[2]);
      widget.y0 = std::min(bbox[1], bbox[3]);
      widget.x1 = std::max(bbox[0], bbox[2]);
      widget.y1 = std::max(bbox[1], bbox[3]);

      widget.text             = text;
      widget.description      = description;
      widget.field_name       = field_name;
      widget.field_type       = field_type;
      widget.field_flags      = field_flags;
      widget.appearance_state = appearance_state;
      widget.annotation = annotation;
    }
    page_widgets.push_back(widget);

    if(name==TEXT_FIELD)
    {
      // Emit a render instruction so the renderer draws a light-blue rectangle
      // over the widget area.
      {
        text_widget_instruction winstr(text,
                                       bbox[0], bbox[1],
                                       bbox[2], bbox[3],
                                       bbox[0], bbox[1],
                                       bbox[2], bbox[1],
                                       bbox[2], bbox[3],
                                       bbox[0], bbox[3]);
        instructions.add_widget_instruction(std::move(winstr));
      }
    }

    decode_annot_appearance(annot, bbox, true);
  }

  bool pdf_decoder<PAGE>::annot_is_rendered(QPDFObjectHandle annot,
                                            const std::string& subtype)
  {
    // A /Popup is the note window a viewer opens on demand, never page
    // content; a /Link is geometry, and its appearance (if any) is chrome.
    if(subtype=="/Popup" or subtype=="/Link") { return false; }

    if(not annot.hasKey("/Rect") or not annot.getKey("/Rect").isArray())
      {
        return false;
      }

    if(not annot.hasKey("/AP")) { return false; }

    auto ap = annot.getKey("/AP");
    if(not ap.isDictionary() or not ap.hasKey("/N")) { return false; }

    // /F bit 2 (Hidden) and bit 6 (NoView) both say "do not paint this"
    // (ISO 32000-1, 12.5.3, Table 165).
    if(annot.hasKey("/F") and annot.getKey("/F").isInteger())
      {
        const long long flags = annot.getKey("/F").getIntValue();
        if((flags & 2) != 0 or (flags & 32) != 0) { return false; }
      }

    return true;
  }

  void pdf_decoder<PAGE>::decode_annot_appearance(QPDFObjectHandle annot,
                                                  const std::array<double, 4>& bbox,
                                                  bool is_widget)
  {
    if(not annot.hasKey("/AP")) { return; }

    auto ap = annot.getKey("/AP");
    if(not ap.isDictionary() or not ap.hasKey("/N")) { return; }

    auto normal = ap.getKey("/N");
    if(normal.isStream())
      {
        decode_ap_stream(normal, bbox, is_widget);
        return;
      }

    // Checkboxes and radio buttons carry one appearance stream per state
    // (e.g. /Off, /1); /AS selects the active one. /Off states typically
    // have an empty (or missing) appearance, which decodes to nothing.
    if(normal.isDictionary())
      {
        auto [has_state, state] = to_string(annot, "/AS");
        if(has_state and normal.hasKey(state) and normal.getKey(state).isStream())
          {
            decode_ap_stream(normal.getKey(state), bbox, is_widget);
          }
      }
  }

  std::array<double, 6> pdf_decoder<PAGE>::appearance_matrix(
      QPDFObjectHandle ap_stream,
      const std::array<double, 4>& rect)
  {
    std::array<double, 6> matrix = {1., 0., 0., 1., 0., 0.};
    std::array<double, 4> form_bbox = {0., 0., 0., 0.};
    bool has_bbox = false;

    QPDFObjectHandle dict = ap_stream.getDict();
    if(dict.isDictionary())
      {
        auto qpdf_matrix = dict.getKey("/Matrix");
        if(qpdf_matrix.isArray() and qpdf_matrix.getArrayNItems() == 6)
          {
            for(int d = 0; d < 6; d++)
              {
                QPDFObjectHandle num = qpdf_matrix.getArrayItem(d);
                if(num.isNumber())
                  {
                    matrix[d] = utils::numeric::locale_safe_numeric_value(num);
                  }
              }
          }

        auto qpdf_bbox = dict.getKey("/BBox");
        if(qpdf_bbox.isArray() and qpdf_bbox.getArrayNItems() == 4)
          {
            has_bbox = true;
            for(int d = 0; d < 4; d++)
              {
                QPDFObjectHandle num = qpdf_bbox.getArrayItem(d);
                if(num.isNumber())
                  {
                    form_bbox[d] = utils::numeric::locale_safe_numeric_value(num);
                  }
                else
                  {
                    has_bbox = false;
                  }
              }
          }
      }

    // Without a /BBox there is nothing to fit, so the /Rect origin is the
    // best available anchor -- which is what this did for every annotation
    // before the fit existed.
    if(not has_bbox)
      {
        return {matrix[0], matrix[1], matrix[2], matrix[3],
                matrix[4] + rect[0], matrix[5] + rect[1]};
      }

    // Corners of /BBox through /Matrix, then the bounding box of the result.
    const double cx[4] = {form_bbox[0], form_bbox[2], form_bbox[2], form_bbox[0]};
    const double cy[4] = {form_bbox[1], form_bbox[1], form_bbox[3], form_bbox[3]};

    double x0 = 0., y0 = 0., x1 = 0., y1 = 0.;
    for(int c = 0; c < 4; c++)
      {
        const double x = matrix[0]*cx[c] + matrix[2]*cy[c] + matrix[4];
        const double y = matrix[1]*cx[c] + matrix[3]*cy[c] + matrix[5];

        if(c == 0) { x0 = x1 = x; y0 = y1 = y; }
        x0 = std::min(x0, x); x1 = std::max(x1, x);
        y0 = std::min(y0, y); y1 = std::max(y1, y);
      }

    const double rx0 = std::min(rect[0], rect[2]);
    const double rx1 = std::max(rect[0], rect[2]);
    const double ry0 = std::min(rect[1], rect[3]);
    const double ry1 = std::max(rect[1], rect[3]);

    // A degenerate transformed box has no scale to derive; anchoring it at
    // the /Rect origin at least puts the content in the right place.
    const double sx = (x1 - x0 > 1e-9) ? (rx1 - rx0) / (x1 - x0) : 1.0;
    const double sy = (y1 - y0 > 1e-9) ? (ry1 - ry0) / (y1 - y0) : 1.0;

    // fit = scale(sx, sy) then translate so the box lands on /Rect;
    // composed with /Matrix, which is applied first.
    return {matrix[0] * sx,
            matrix[1] * sy,
            matrix[2] * sx,
            matrix[3] * sy,
            (matrix[4] - x0) * sx + rx0,
            (matrix[5] - y0) * sy + ry0};
  }

  void pdf_decoder<PAGE>::decode_ap_stream(QPDFObjectHandle ap_stream,
                                           const std::array<double, 4>& bbox,
                                           bool is_widget)
  {
    LOG_S(INFO) << __FUNCTION__;

    if(not ap_stream.isStream())
      {
        LOG_S(WARNING) << "AP/N is not a stream, skipping";
        return;
      }

    // Font fallback chain (built once in load_acroform_dr_fonts, reused here):
    //   ap_fonts  (AP stream's own /Resources/Font — most specific)
    //     → acroform_fonts  (AcroForm /DR/Font, e.g. /Helv)
    //       → page_fonts    (page-level fonts, e.g. /F2)
    //
    // The color spaces, graphics states and shadings chain the same way:
    // AP /Resources/ColorSpace → page, AP /Resources/ExtGState → page,
    // AP /Resources/Shading → page.
    //
    // No re-parsing: page_fonts and acroform_fonts are already populated.
    //
    // hasKey/getKey operate on the stream *dictionary*, never on the stream
    // handle itself — calling them on the stream silently returns false/null.
    auto ap_fonts = std::make_shared<pdf_resource<PAGE_FONTS>>(acroform_fonts);
    auto ap_colorspaces = std::make_shared<pdf_resource<PAGE_COLORSPACES>>(page_colorspaces);
    auto ap_grphs = std::make_shared<pdf_resource<PAGE_GRPHS>>(page_grphs);
    auto ap_shadings = std::make_shared<pdf_resource<PAGE_SHADINGS>>(page_shadings);
    auto ap_patterns = std::make_shared<pdf_resource<PAGE_PATTERNS>>(page_patterns);
    auto ap_xobjects = page_xobjects;
    auto ap_dict = ap_stream.getDict();
    if(ap_dict.isDictionary() and ap_dict.hasKey("/Resources"))
      {
        auto ap_resources = ap_dict.getKey("/Resources");
        if(ap_resources.isDictionary() and ap_resources.hasKey("/Font"))
          {
            auto ap_font_dict = ap_resources.getKey("/Font");
            ap_fonts->set(ap_font_dict, timings);
          }
        if(ap_resources.isDictionary() and ap_resources.hasKey("/ColorSpace"))
          {
            auto ap_colorspace_dict = ap_resources.getKey("/ColorSpace");
            ap_colorspaces->set(ap_colorspace_dict);
          }
        if(ap_resources.isDictionary() and ap_resources.hasKey("/ExtGState"))
          {
            auto ap_grph_dict = ap_resources.getKey("/ExtGState");
            ap_grphs->set(ap_grph_dict, timings);
          }
        // Local artwork from markup and media appearances is page paint.
        // Widgets retain their field-specific appearance handling.
        if(not is_widget and ap_resources.isDictionary() and ap_resources.hasKey("/XObject"))
          {
            ap_xobjects = std::make_shared<pdf_resource<PAGE_XOBJECTS>>(page_xobjects);
            auto ap_xobject_dict = ap_resources.getKey("/XObject");
            ap_xobjects->set(ap_xobject_dict, timings,
                             page_config.keep_bitmaps and page_config.extract_bitmap_pixels);
          }
        if(ap_resources.isDictionary() and ap_resources.hasKey("/Shading"))
          {
            auto ap_shading_dict = ap_resources.getKey("/Shading");
            ap_shadings->set(ap_shading_dict);

            if(ap_resources.hasKey("/Pattern"))
              {
                auto ap_pattern_dict = ap_resources.getKey("/Pattern");
                ap_patterns->set(ap_pattern_dict);
              }
          }
      }

    // Temporary containers — the cells and shapes are merged into the page
    // containers below; the rest is discarded after this call.
    page_item<PAGE_DIMENSION> ap_dimension;
    page_item<PAGE_CELLS>     ap_cells;
    page_item<PAGE_SHAPES>    ap_shapes;
    page_item<PAGE_IMAGES>    ap_images;
    pdf_render_instructions   ap_instructions;

    pdf_decoder<STREAM> stream_decoder(page_config,
                                       ap_dimension,
                                       ap_cells,
                                       ap_shapes,
                                       ap_images,
                                       ap_fonts,
                                       ap_grphs,
                                       ap_colorspaces,
                                       ap_shadings,
                                       ap_patterns,
                                       ap_xobjects,
                                       ap_instructions,
                                       timings);

    // An appearance stream is a form XObject in its own space. What maps it
    // onto the page is /Matrix followed by the matrix that fits the
    // /Matrix-transformed /BBox onto the annotation /Rect (ISO 32000-1,
    // 12.5.5). Shifting by the /Rect origin instead happens to be right only
    // when /Matrix is the identity and /BBox starts at the origin, which is
    // what a form field usually looks like and what a /FreeText box usually
    // does not: its /Matrix translates the /BBox back to the origin, so the
    // shift was applied twice and the text landed a /Rect-width to the right.
    //
    // Seeding the sub-decode with the composed matrix means every instruction
    // it emits is already in page space, transformed the same way the content
    // stream's own operators are -- no per-instruction fix-up afterwards, and
    // rotation and scaling come out right rather than being approximated.
    const std::array<double, 6> ap_matrix = appearance_matrix(ap_stream, bbox);

    std::vector<qpdf_stream_instruction> parameters;
    // Interpretation starts in the QPDF callback, so seed the transform first.
    stream_decoder.set_base_matrix(ap_matrix);
    {
      // The appearance is a form too: it counts toward the form depth cap (depth only).
      form_level drawing(ap_stream.getObjGen());
      stream_decoder.decode_and_interprete(ap_stream, parameters);
    }

    // Keep appearance shapes such as field borders in the parsed output.
    for(auto& shape : ap_shapes)
      {
        page_shapes.push_back(shape);
      }

    // The frame a field draws around itself is form chrome rather than page
    // content, and painting it is what puts empty squares on a page: a
    // producer that cannot embed a glyph is free to leave a bordered
    // placeholder button in its place, and every one of those came out as a
    // box no other renderer draws -- pdfium paints none of this even with the
    // form environment initialised and form drawing asked for.
    //
    // What a field draws *inside* itself is content and is kept, a checkbox
    // tick being the case that matters. The two are told apart by geometry:
    // in appearance-stream coordinates the widget occupies (0, 0)-(w, h), so
    // a subpath whose extent is that rectangle is the frame. The tolerance is
    // the line width because a stroked border is inset by half of it, and it
    // never reaches half the field, so a tick cannot be mistaken for a frame.
    //
    // Only the painting is dropped. The shape stays in the parsed output
    // above, where it describes the field for anything reading geometry.
    const double widget_w = bbox[2] - bbox[0];
    const double widget_h = bbox[3] - bbox[1];

    auto traces_the_widget_rect = [&](const shape_instruction& shape_instr)
    {
      // Only a form field draws chrome. What a markup annotation puts inside
      // its rectangle -- the box a /FreeText note is written in, the outline
      // of a /Square -- is the annotation, and dropping it would erase it.
      if(not is_widget) { return false; }

      if(widget_w <= 0.0 or widget_h <= 0.0) { return false; }

      bool seen = false;
      double x0 = 0.0, y0 = 0.0, x1 = 0.0, y1 = 0.0;

      for(const auto& subpath : shape_instr.get_subpaths())
        {
          std::vector<double> xs = subpath.get_px();
          std::vector<double> ys = subpath.get_py();
          xs.push_back(subpath.get_x0());
          ys.push_back(subpath.get_y0());

          for(std::size_t l = 0; l < xs.size(); l++)
            {
              if(not seen) { x0 = x1 = xs[l]; y0 = y1 = ys[l]; seen = true; }
              x0 = std::min(x0, xs[l]); x1 = std::max(x1, xs[l]);
              y0 = std::min(y0, ys[l]); y1 = std::max(y1, ys[l]);
            }
        }

      if(not seen) { return false; }

      // The subpaths arrive in page space now, so the frame is the one that
      // traces /Rect rather than (0, 0)-(w, h).
      const double tol = std::max(1.0, shape_instr.get_line_width());
      return (std::abs(x0 - bbox[0]) <= tol and
              std::abs(y0 - bbox[1]) <= tol and
              std::abs(x1 - bbox[2]) <= tol and
              std::abs(y1 - bbox[3]) <= tol);
    };

    if(is_widget)
      {
        // Widgets keep their field rendering order and omit the frame.
        for(const auto& shape : ap_instructions.get_shape_instructions())
          {
            if(not traces_the_widget_rect(shape))
              { instructions.add_shape_instruction(shape); }
          }
        for(const auto& shading : ap_instructions.get_shading_instructions())
          { instructions.add_shading_instruction(shading); }
        for(const auto& text : ap_instructions.get_text_instructions())
          { instructions.add_text_instruction(text); }
      }
    else
      {
        // The normal appearance is already in page space. Keep its paint order.
        struct appearance_instruction_sink
        {
          pdf_render_instructions& destination;

          void render_shape(shape_instruction& shape)
          { destination.add_shape_instruction(std::move(shape)); }

          void render_shading(shading_instruction& shading)
          { destination.add_shading_instruction(std::move(shading)); }

          void render_text(text_instruction& text)
          { destination.add_text_instruction(std::move(text)); }

          void render_bitmap(bitmap_instruction& bitmap)
          { destination.add_bitmap_instruction(std::move(bitmap)); }

          void render_widget(text_widget_instruction& widget)
          { destination.add_widget_instruction(std::move(widget)); }
        };

        appearance_instruction_sink sink{instructions};
        ap_instructions.iterate_over_content(sink);
      }

    for(auto& cell : ap_cells)
      {
        cell.widget = is_widget;
        page_cells.push_back(cell);
      }

    LOG_S(INFO) << "AP stream yielded " << ap_cells.size() << " cell(s) and "
                << ap_shapes.size() << " shape(s)";
  }

  void pdf_decoder<PAGE>::rotate_contents()
  {
    LOG_S(INFO) << __FUNCTION__;

    int angle = page_dimension.get_angle();

    page_frame_angle = 0;
    page_frame_delta = {0.0, 0.0};

    if((angle%360)==0)
      {
        return;
      }
    else if((angle%90)!=0)
      {
        LOG_S(WARNING) << "the /Rotate angle should be a multiple of 90 ...";
      }

    // see Table 30
    LOG_S(WARNING) << "rotating contents clock-wise with angle: " << angle;

    std::pair<double, double> delta = page_dimension.rotate(angle);
    LOG_S(INFO) << "translation delta: " << delta.first << ", " << delta.second;

    page_frame_angle = angle;
    page_frame_delta = delta;

    page_cells.rotate(angle, delta);
    page_shapes.rotate(angle, delta);
    page_images.rotate(angle, delta);
    page_widgets.rotate(angle, delta);
    page_hyperlinks.rotate(angle, delta);
  }

  bool pdf_decoder<PAGE>::can_reuse_sanitised_cells_for_line_cells(const decode_config& config) const
  {
    return sanitised_cells_created and config.do_sanitization;
  }

  void pdf_decoder<PAGE>::sanitise_contents(const decode_config& config)
  {
    LOG_S(INFO) << __FUNCTION__;

    // sanitise the cells
    {
      page_item_sanitator<PAGE_CELLS> sanitator;

      //sanitator.remove_duplicate_chars(page_cells, 0.5);
      //sanitator.sanitize_text(page_cells);

      {
        utils::timer step_timer;
        cells = page_cells;
        timings.add_timing(pdf_timings::KEY_SANITISE_CONTENTS_COPY_CELLS,
                           step_timer.get_time());
      }

      {
        utils::timer step_timer;
        cells = sanitator.create_line_cells(cells, config);
        timings.add_timing(pdf_timings::KEY_SANITISE_CONTENTS_SANITIZE_BBOX,
                           step_timer.get_time());
      }

      sanitised_cells_created = true;

      //sanitator.sanitize_text(cells);

      LOG_S(INFO) << "#-page-cells: " << page_cells.size();
      LOG_S(INFO) << "#-sani-cells: " << cells.size();
    }
  }

  void pdf_decoder<PAGE>::create_word_cells(const decode_config& config)
  {
    LOG_S(INFO) << __FUNCTION__;
    utils::timer timer;

    page_item_sanitator<PAGE_CELLS> sanitizer;

    {
      utils::timer step_timer;
      word_cells = page_cells;
      timings.add_timing(pdf_timings::KEY_CREATE_WORD_CELLS_COPY_CELLS,
                         step_timer.get_time());
    }

    LOG_S(INFO) << "#-char cells: " << word_cells.size();

    {
      utils::timer step_timer;
      word_cells = sanitizer.create_word_cells(word_cells, config);
      timings.add_timing(pdf_timings::KEY_CREATE_WORD_CELLS_SANITIZE_BBOX,
                         step_timer.get_time());
    }

    {
      utils::timer step_timer;
      auto itr = word_cells.begin();
      while(itr != word_cells.end())
        {
          if(utils::string::is_space(itr->text))
            {
              itr = word_cells.erase(itr);
            }
          else
            {
              itr++;
            }
        }
      timings.add_timing(pdf_timings::KEY_CREATE_WORD_CELLS_ERASE_SPACES,
                         step_timer.get_time());
    }

    word_cells_created = true;

    LOG_S(INFO) << "#-page-cells: " << page_cells.size() << " -> #-word-cells: " << word_cells.size();
    timings.add_timing(pdf_timings::KEY_CREATE_WORD_CELLS, timer.get_time());
  }

  void pdf_decoder<PAGE>::create_line_cells(const decode_config& config)
  {
    LOG_S(INFO) << __FUNCTION__;
    utils::timer timer;

    page_item_sanitator<PAGE_CELLS> sanitizer;
    const bool reuse_sanitised_cells =
      can_reuse_sanitised_cells_for_line_cells(config);

    {
      utils::timer step_timer;
      line_cells = reuse_sanitised_cells ? cells : page_cells;
      timings.add_timing(pdf_timings::KEY_CREATE_LINE_CELLS_COPY_CELLS,
                         step_timer.get_time());
    }

    LOG_S(INFO) << "# char-cells: " << line_cells.size();

    if(!reuse_sanitised_cells)
      {
        utils::timer step_timer;
        line_cells = sanitizer.create_line_cells(line_cells, config);
        timings.add_timing(pdf_timings::KEY_CREATE_LINE_CELLS_SANITIZE_BBOX,
                           step_timer.get_time());
      }

    LOG_S(INFO) << "# line-cells: " << line_cells.size();

    line_cells_created = true;

    LOG_S(INFO) << "#-page-cells: " << page_cells.size() << " -> #-line-cells: " << line_cells.size();
    timings.add_timing(pdf_timings::KEY_CREATE_LINE_CELLS, timer.get_time());
  }


  std::shared_ptr<page_storage> pdf_decoder<PAGE>::finalize()
  {
    auto page = std::make_shared<page_storage>();

    page->page_number = orig_page_number;
    page->page_dimension = std::move(page_dimension);

    page->page_cells = std::move(page_cells);
    page->char_cells_kept = char_cells_kept;
    page->has_marked_content = has_marked_content;

    page->page_shapes = std::move(page_shapes);
    page->page_images = std::move(page_images);
    page->page_widgets = std::move(page_widgets);
    page->page_hyperlinks = std::move(page_hyperlinks);
    page->page_annotations = std::move(page_annotations);

    page->word_cells = std::move(word_cells);
    page->line_cells = std::move(line_cells);
    page->word_cells_created = word_cells_created;
    page->line_cells_created = line_cells_created;

    page->instructions = std::move(instructions);

    page->page_frame_angle = page_frame_angle;
    page->page_frame_delta = page_frame_delta;
    page->page_frame_origin = page_frame_origin;

    // each annotation's page-frame rect: both raw corners mapped, then ordered (as dpdf_page_from_user_space)
    for(auto& a : page->page_annotations)
      {
        if(std::isnan(a.rect_x0) or std::isnan(a.rect_y0) or std::isnan(a.rect_x1) or std::isnan(a.rect_y1))
          {
            continue;
          }
        const auto p = page->to_page_frame_point(a.rect_x0, a.rect_y0);
        const auto q = page->to_page_frame_point(a.rect_x1, a.rect_y1);
        a.x0 = std::min(p.first, q.first);
        a.y0 = std::min(p.second, q.second);
        a.x1 = std::max(p.first, q.first);
        a.y1 = std::max(p.second, q.second);
      }

    page->timings = std::move(timings);

    return page;
  }

}

#endif
