//-*-C++-*-

#ifndef PAGE_ITEM_CELL_H
#define PAGE_ITEM_CELL_H

#include <memory>

namespace pdflib
{

  // Shared by glyphs of an artifact span and their copied/contracted cells.
  // Ordinary cells allocate nothing; ownership follows cells, not a document
  // registry, so retained PdfCell objects remain valid after parser unload.
  struct marked_content_artifact
  {
    std::string type;
    std::string subtype;
  };

  template<>
  class page_item<PAGE_CELL>
  {
  public:

    page_item();
    ~page_item();

    nlohmann::json get();
    bool init_from(nlohmann::json& data);

    void rotate(int angle, std::pair<double, double> delta);

    double length();

    int number_of_chars();

    double average_char_width();
    
    bool is_adjacent_to(page_item<PAGE_CELL>& other, double delta);

    // Two-epsilon variant for ligature-aware adjacency:
    //   d0 = distance between this cell's bottom-right (r_x1, r_y1) and other's bottom-left (r_x0, r_y0)
    //   d1 = distance between this cell's top-right   (r_x2, r_y2) and other's top-left    (r_x3, r_y3)
    // eps_d0 controls the bottom-edge gap; eps_d1 controls the top-edge gap.
    // For same-height cells d0 ≈ d1 ≈ horizontal gap.  When a ligature glyph is
    // involved its taller bbox inflates d1 only, so eps_d1 can be relaxed
    // independently without widening the horizontal-gap tolerance.
    bool is_adjacent_to(page_item<PAGE_CELL>& other, double eps_d0, double eps_d1);

    bool has_same_reading_orientation(page_item<PAGE_CELL>& other);
    
    bool merge_with(page_item<PAGE_CELL>& other, double delta);
    
  public:

    static std::vector<std::string> header;

    bool active;
    bool left_to_right;
    
    double x0;
    double y0;
    double x1;
    double y1;

    double r_x0;
    double r_y0;
    double r_x1;
    double r_y1;
    double r_x2;
    double r_y2;
    double r_x3;
    double r_y3;

    std::string text;
    int         rendering_mode;
    //std::string text_utf8;
    //std::string text_byte;

    double space_width;

    //std::vector<std::string> chars;
    //std::vector<double>      widths;

    std::string enc_name;

    std::string font_enc;
    std::string font_key;

    std::string font_name;
    double      font_size;

    bool italic;
    bool bold;

    bool   ocr;
    double confidence;

    int stack_size;
    int block_count;
    int instr_count;
    // Preserve the font code through Unicode normalization. For example,
    // curly opening and closing quotes can both normalize to ASCII quotes.
    int source_glyph_code = -1;
    bool text_was_normalized = false;

    bool widget;
    bool last_merged_cell_was_ligature = false;

    // A visible glyph whose Unicode mapping was unavailable may have its
    // GLYPH<...> placeholder suppressed for public text output. Preserve that
    // distinction during the current decode so contraction can still use the
    // glyph's geometry instead of mistaking its replacement text for a real
    // PDF space. This transient implementation detail is not serialized.
    bool text_is_suppressed_glyph = false;

    // An exact visual duplicate with distinct tagged-PDF linkage still belongs
    // to character and marked-content output. Omit it during contraction.
    bool omit_from_text_runs = false;

    // ISO 32000 word spacing applies to the one-byte source character code
    // 32, independently of whether that font can map the glyph to Unicode.
    // Retain that source-level fact so an unresolved space remains a semantic
    // contraction boundary. This flag is transient and is not serialized.
    bool is_pdf_word_space = false;

    // Text-placement geometry captured before the PDF text cursor advances.
    // Unlike the painted glyph quadrilateral above, these values describe
    // where the PDF positions consecutive characters. Word and line
    // contraction use them to distinguish cursor spacing from glyph ink side
    // bearings. They are transient implementation details and are therefore
    // intentionally absent from the serialized PAGE_CELL header.
    bool   has_text_placement = false;
    double text_origin_x = 0.0;
    double text_origin_y = 0.0;
    double text_advance_x = 0.0;
    double text_advance_y = 0.0;
    double writing_axis_x = 1.0;
    double writing_axis_y = 0.0;
    double nominal_text_height = 0.0;
    // How far the character spacing (Tc) in force moves the next glyph
    // after this one, along the writing axis, in page units. A gap of
    // exactly this much is letter spacing, not a word gap.
    double text_char_spacing = 0.0;

    // tagged-PDF linkage (PDF 32000-2, 14.7.5): the /MCID of the innermost
    // marked-content sequence the glyph was drawn in (-1 when untagged), and
    // the artifact /Type when the glyph sits inside an /Artifact sequence.
    int         mcid = -1;
    std::shared_ptr<const marked_content_artifact> artifact;

    const std::string& get_artifact_type() const
    {
      static const std::string empty;
      return artifact ? artifact->type : empty;
    }
    const std::string& get_artifact_subtype() const
    {
      static const std::string empty;
      return artifact ? artifact->subtype : empty;
    }

    // graphics state properties
    bool                has_graphics_state = false;
    double              line_width = -1;
    std::array<int, 3>  rgb_stroking_ops = {0, 0, 0};
    std::array<int, 3>  rgb_filling_ops  = {0, 0, 0};

    // Axis-aligned box, in page coordinates, of the clip region in force when
    // the glyph was painted (ISO 32000-1, 8.5.4); unset when nothing clipped
    // it. The quad above is the full glyph box, and the part of it outside
    // this box is not visible on the page. A producer that fits long text
    // into a table cell by clipping it to the cell leaves only this box to
    // say which cell the text belongs to. A word or line cell carries the box
    // when all of its glyphs share it. Not part of the positional JSON record.
    bool   has_clip_bbox = false;
    double clip_x0 = 0.0;
    double clip_y0 = 0.0;
    double clip_x1 = 0.0;
    double clip_y1 = 0.0;

    // Whether the glyph puts ink on the page (see text_visibility_name). Set
    // when the glyph is shown, and revised once the page has been painted:
    // a later paint inside a Tr 7 clip shows the glyph, a later opaque paint
    // over it hides it. Words and lines never mix painted glyphs with glyphs
    // that paint nothing (invisible, clip-only, transparent); an aggregate is
    // clipped out or occluded only when none of its glyphs is painted.
    // Consumers should read this instead of inferring visibility from
    // `rendering_mode`. Not part of the positional JSON record.
    text_visibility_name visibility = TEXT_VISIBILITY_PAINTED;
  };

  page_item<PAGE_CELL>::page_item():
    active(true),
    left_to_right(true)
    {}

  page_item<PAGE_CELL>::~page_item()
  {}

  std::vector<std::string> page_item<PAGE_CELL>::header = {
    "x0",
    "y0",
    "x1",
    "y1",

    "r_x0",
    "r_y0",
    "r_x1",
    "r_y1",
    "r_x2",
    "r_y2",
    "r_x3",
    "r_y3",

    "text",
    "rendering-mode",
    //"text-utf8",
    //"text-byte",

    "space-width",
    //"chars",
    //"widths",

    "encoding-name",

    "font-encoding",
    "font-key",
    "font-name",
    //"font-size",

    //"italic",
    //"bold",

    //"ocr",
    //"confidence",

    //"stack-size",
    //"block-count",
    //"instr-count",

    "widget",
    "left_to_right",

    "has-graphics-state",
    "line-width",
    "rgb-stroking",
    "rgb-filling",

    "mcid",
    "artifact-type",
    "artifact-subtype"
  };

  void page_item<PAGE_CELL>::rotate(int angle, std::pair<double, double> delta)
  {
    LOG_S(INFO) << "rotate & translate cell: (x0: " << x0 << ", y0: " << y0 << ", x1: " << x1 << ", y1: " << y1 << ")"; 
    utils::values::rotate_inplace(angle, x0, y0);
    utils::values::rotate_inplace(angle, x1, y1);

    utils::values::translate_inplace(delta, x0, y0);
    utils::values::translate_inplace(delta, x1, y1);
    
    LOG_S(INFO) << "into (x0: " << x0 << ", y0: " << y0 << ", x1: " << x1 << ", y1: " << y1 << ")"; 
    
    utils::values::rotate_inplace(angle, r_x0, r_y0);
    utils::values::rotate_inplace(angle, r_x1, r_y1);
    utils::values::rotate_inplace(angle, r_x2, r_y2);
    utils::values::rotate_inplace(angle, r_x3, r_y3);
    
    utils::values::translate_inplace(delta, r_x0, r_y0);
    utils::values::translate_inplace(delta, r_x1, r_y1);
    utils::values::translate_inplace(delta, r_x2, r_y2);
    utils::values::translate_inplace(delta, r_x3, r_y3);    

    if(has_clip_bbox)
      {
        utils::values::rotate_inplace(angle, clip_x0, clip_y0);
        utils::values::rotate_inplace(angle, clip_x1, clip_y1);

        utils::values::translate_inplace(delta, clip_x0, clip_y0);
        utils::values::translate_inplace(delta, clip_x1, clip_y1);

        // the box stays min/max ordered after the rotation
        const double clip_x_min = std::min(clip_x0, clip_x1);
        const double clip_x_max = std::max(clip_x0, clip_x1);
        clip_x0 = clip_x_min;
        clip_x1 = clip_x_max;

        const double clip_y_min = std::min(clip_y0, clip_y1);
        const double clip_y_max = std::max(clip_y0, clip_y1);
        clip_y0 = clip_y_min;
        clip_y1 = clip_y_max;
      }
  }
  
  nlohmann::json page_item<PAGE_CELL>::get()
  {
    nlohmann::json cell;

    {
      cell.push_back(utils::values::round(x0)); // 0
      cell.push_back(utils::values::round(y0)); // 1
      cell.push_back(utils::values::round(x1)); // 2
      cell.push_back(utils::values::round(y1)); // 3

      cell.push_back(utils::values::round(r_x0)); // 4
      cell.push_back(utils::values::round(r_y0)); // 5
      cell.push_back(utils::values::round(r_x1)); // 6
      cell.push_back(utils::values::round(r_y1)); // 7
      cell.push_back(utils::values::round(r_x2)); // 8
      cell.push_back(utils::values::round(r_y2)); // 9
      cell.push_back(utils::values::round(r_x3)); // 10
      cell.push_back(utils::values::round(r_y3)); // 11

      cell.push_back(text); // 12
      cell.push_back(rendering_mode); // 13 

      cell.push_back(utils::values::round(space_width)); //14

      cell.push_back(enc_name); // 15

      cell.push_back(font_enc); // 16
      cell.push_back(font_key); // 17
      cell.push_back(font_name); // 18

      cell.push_back(widget); // 19
      cell.push_back(left_to_right); // 20

      cell.push_back(has_graphics_state); // 21
      cell.push_back(utils::values::round(line_width)); // 22
      cell.push_back(rgb_stroking_ops); // 23
      cell.push_back(rgb_filling_ops);  // 24

      cell.push_back(mcid);          // 25
      cell.push_back(get_artifact_type()); // 26
      cell.push_back(get_artifact_subtype()); // 27
    }
    assert(cell.size()==header.size());

    return cell;
  }

  bool page_item<PAGE_CELL>::init_from(nlohmann::json& data)
  {
    //LOG_S(INFO) << __FUNCTION__ << "data: " << data.size();

    if(data.is_array() and data.size()>19)
      {
        x0 = data.at(0).get<double>();
        y0 = data.at(1).get<double>();
        x1 = data.at(2).get<double>();
        y1 = data.at(3).get<double>();

        r_x0 = data.at(4).get<double>();
        r_y0 = data.at(5).get<double>();
        r_x1 = data.at(6).get<double>();
        r_y1 = data.at(7).get<double>();
        r_x2 = data.at(8).get<double>();
        r_y2 = data.at(9).get<double>();
        r_x3 = data.at(10).get<double>();
        r_y3 = data.at(11).get<double>();

        text = data.at(12).get<std::string>();
        rendering_mode = data.at(13).get<int>();

        space_width = data.at(14).get<double>();

        enc_name = data.at(15).get<std::string>();

        font_enc = data.at(16).get<std::string>();
        font_key = data.at(17).get<std::string>();
        font_name = data.at(18).get<std::string>();

	widget = data.at(19).get<bool>();
	left_to_right = data.at(20).get<bool>();

	if(data.size()>21) { has_graphics_state = data.at(21).get<bool>(); }
	if(data.size()>22) { line_width         = data.at(22).get<double>(); }
	if(data.size()>23) { rgb_stroking_ops   = data.at(23).get<std::array<int, 3> >(); }
	if(data.size()>24) { rgb_filling_ops    = data.at(24).get<std::array<int, 3> >(); }

        mcid = data.size()>25 ? data.at(25).get<int>() : -1;
        artifact.reset();
        std::string artifact_type = data.size()>26 ? data.at(26).get<std::string>() : "";
        std::string artifact_subtype = data.size()>27 ? data.at(27).get<std::string>() : "";
        if(not artifact_type.empty() or not artifact_subtype.empty())
          {
            artifact = std::make_shared<const marked_content_artifact>(
              marked_content_artifact{std::move(artifact_type), std::move(artifact_subtype)});
          }

        return true;
      }
    else
      {
	std::stringstream ss;
	ss << "can not initialise page_item<PAGE_CELL> from "
	   << data.dump(2);
	
        LOG_S(ERROR) << ss.str();
	throw std::logic_error(ss.str());
      }

    return false;
  }

  double page_item<PAGE_CELL>::length()
  {
    return std::sqrt(std::pow(r_x1-r_x0, 2) + std::pow(r_y1-r_y0, 2));
  }

  int page_item<PAGE_CELL>::number_of_chars()
  {
    return utils::string::count_unicode_characters(text);
  }

  double page_item<PAGE_CELL>::average_char_width()
  {
    double len = length();
    int num_chars = number_of_chars();
    
    return (num_chars>0? len/num_chars : 0.0);
  }
  
  bool page_item<PAGE_CELL>::is_adjacent_to(page_item<PAGE_CELL>& other, double eps)
  {
    double d0 = std::sqrt((r_x1-other.r_x0)*(r_x1-other.r_x0) + (r_y1-other.r_y0)*(r_y1-other.r_y0));
    double d1 = std::sqrt((r_x2-other.r_x3)*(r_x2-other.r_x3) + (r_y2-other.r_y3)*(r_y2-other.r_y3));

    return ((d0<eps) and (d1<eps));
  }

  bool page_item<PAGE_CELL>::is_adjacent_to(page_item<PAGE_CELL>& other, double eps_d0, double eps_d1)
  {
    double d0 = std::sqrt((r_x1-other.r_x0)*(r_x1-other.r_x0) + (r_y1-other.r_y0)*(r_y1-other.r_y0));
    double d1 = std::sqrt((r_x2-other.r_x3)*(r_x2-other.r_x3) + (r_y2-other.r_y3)*(r_y2-other.r_y3));

    return ((d0<eps_d0) and (d1<eps_d1));
  }

  bool page_item<PAGE_CELL>::has_same_reading_orientation(page_item<PAGE_CELL>& other)
  {
    // it might need is_punctuation function instead of just the space
    bool is_punc = utils::string::is_punctuation_or_space(text);
    bool other_is_punc = utils::string::is_punctuation_or_space(other.text);
    
    //return ((left_to_right==other.left_to_right) or (text==" " or other.text==" "));
    return ((left_to_right==other.left_to_right) or (is_punc or other_is_punc)); 
  }
  
  bool page_item<PAGE_CELL>::merge_with(page_item<PAGE_CELL>& other, double delta)
  {
    // Linkage describes the first source cell, as before the compact storage
    // change. Mixed word/line spans do not synthesize a new MCID or artifact.
    if(not has_same_reading_orientation(other))
      {
	LOG_S(ERROR) << "inconsistent merging of cells!";
      }
    
    double d0 = std::sqrt((r_x1-other.r_x0)*(r_x1-other.r_x0) + (r_y1-other.r_y0)*(r_y1-other.r_y0));

    if((not left_to_right) or (not other.left_to_right))
      {
	if(delta<d0)
	  {
	    text = " " + text;
	  }    
	text = other.text + text;

	left_to_right = false;
      }
    else
      {
	if(delta<d0)
	  {
	    text += " ";
	  }    
	text += other.text;

	left_to_right = true;
      }
    
    r_x1 = other.r_x1;
    r_y1 = other.r_y1;

    r_x2 = other.r_x2;
    r_y2 = other.r_y2;

    x0 = r_x0;
    x0 = std::min(x0, r_x1);
    x0 = std::min(x0, r_x2);
    x0 = std::min(x0, r_x3);

    y0 = r_y0;
    y0 = std::min(y0, r_y1);
    y0 = std::min(y0, r_y2);
    y0 = std::min(y0, r_y3);

    x1 = r_x0;
    x1 = std::max(x1, r_x1);
    x1 = std::max(x1, r_x2);
    x1 = std::max(x1, r_x3);
    
    y1 = r_y0;
    y1 = std::max(y1, r_y1);
    y1 = std::max(y1, r_y2);
    y1 = std::max(y1, r_y3);        

    return true;
  }
  
}

#endif
