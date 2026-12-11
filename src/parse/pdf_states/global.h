//-*-C++-*-

#ifndef PDF_GLOBAL_STATE_H
#define PDF_GLOBAL_STATE_H

namespace pdflib
{

  template<>
  class pdf_state<GLOBAL>
  {
  public:

    pdf_state(const decode_config& config,
              page_item<PAGE_CELLS>& page_cells_,
              page_item<PAGE_SHAPES>& page_shapes_,
              page_item<PAGE_IMAGES>& page_images_,

	      std::shared_ptr<pdf_resource<PAGE_FONTS>> page_fonts_,
              std::shared_ptr<pdf_resource<PAGE_GRPHS>> page_grphs_,
              std::shared_ptr<pdf_resource<PAGE_COLORSPACES>> page_colorspaces_,

              pdf_render_instructions& instructions_);

    pdf_state(const pdf_state<GLOBAL>& other);

    ~pdf_state();

    pdf_state<GLOBAL>& operator=(const pdf_state<GLOBAL>& other);

    void cm(std::vector<qpdf_stream_instruction>& instructions);
    void cm(std::array<double, 6> matrix);

  private:

    bool verify(std::vector<qpdf_stream_instruction>& instructions,
                std::size_t num_instr, std::string name);

  public:

    const decode_config& config;

    page_item<PAGE_CELLS>& page_cells;
    page_item<PAGE_SHAPES>& page_shapes;
    page_item<PAGE_IMAGES>& page_images;

    std::shared_ptr<pdf_resource<PAGE_FONTS>> page_fonts;
    std::shared_ptr<pdf_resource<PAGE_GRPHS>> page_grphs;
    std::shared_ptr<pdf_resource<PAGE_COLORSPACES>> page_colorspaces;

    pdf_render_instructions& instructions;

    std::array<double, 9> trafo_matrix;

    pdf_state<GRPH> grph_state; // this needs to be first

    pdf_state<SHAPE> shape_state;
    pdf_state<TEXT> text_state;
    pdf_state<BITMAP> bitmap_state;
  };

  pdf_state<GLOBAL>::pdf_state(const decode_config& config_,
                               page_item<PAGE_CELLS>& page_cells_,
                               page_item<PAGE_SHAPES>& page_shapes_,
                               page_item<PAGE_IMAGES>& page_images_,

			       std::shared_ptr<pdf_resource<PAGE_FONTS>> page_fonts_,
			       std::shared_ptr<pdf_resource<PAGE_GRPHS>> page_grphs_,
			       std::shared_ptr<pdf_resource<PAGE_COLORSPACES>> page_colorspaces_,

                               pdf_render_instructions& instructions_):


    config(config_),

    page_cells(page_cells_),
    page_shapes(page_shapes_),
    page_images(page_images_),

    page_fonts(page_fonts_),
    page_grphs(page_grphs_),
    page_colorspaces(page_colorspaces_),

    instructions(instructions_),

    trafo_matrix({1.0, 0.0, 0.0,
        0.0, 1.0, 0.0,
        0.0, 0.0, 1.0}),

    grph_state(trafo_matrix, page_grphs, page_colorspaces),
    shape_state(config, grph_state, trafo_matrix, page_shapes, instructions),
    text_state(config, grph_state, shape_state, trafo_matrix, page_cells, page_fonts, instructions),
    bitmap_state(config, grph_state, trafo_matrix, page_images, instructions)
  {
    //LOG_S(INFO) << "pdf_state<GLOBAL>";
  }

  pdf_state<GLOBAL>::pdf_state(const pdf_state<GLOBAL>& other):
    config(other.config),

    page_cells(other.page_cells),
    page_shapes(other.page_shapes),
    page_images(other.page_images),

    page_fonts(other.page_fonts),
    page_grphs(other.page_grphs),
    page_colorspaces(other.page_colorspaces),

    instructions(other.instructions),

    trafo_matrix(other.trafo_matrix),

    grph_state(trafo_matrix, page_grphs, page_colorspaces),
    shape_state(config, grph_state, trafo_matrix, page_shapes, instructions),
    text_state(config, grph_state, shape_state, trafo_matrix, page_cells, page_fonts, instructions),
    bitmap_state(config, grph_state, trafo_matrix, page_images, instructions)
  {
    //LOG_S(INFO) << "pdf_state<GLOBAL>(const pdf_state<GLOBAL>& other)";

    shape_state = other.shape_state;
    grph_state = other.grph_state;
    text_state = other.text_state;
    bitmap_state = other.bitmap_state;
  }

  pdf_state<GLOBAL>::~pdf_state()
  {
    //LOG_S(INFO) << "~pdf_state<GLOBAL>";
  }

  pdf_state<GLOBAL>& pdf_state<GLOBAL>::operator=(const pdf_state<GLOBAL>& other)
  {
    this->trafo_matrix = other.trafo_matrix;

    this->grph_state = other.grph_state;
    this->text_state = other.text_state;
    this->shape_state = other.shape_state;
    this->bitmap_state = other.bitmap_state;

    return *this;
  }

  bool pdf_state<GLOBAL>::verify(std::vector<qpdf_stream_instruction>& instructions,
                                 std::size_t num_instr, std::string name)
  {
    if(instructions.size()==num_instr)
      {
        return true;
      }

    if(instructions.size()>num_instr)
      {
        LOG_S(WARNING) << "#-instructions " << instructions.size()
                     << " exceeds expected value " << num_instr << " for "
                     << __FUNCTION__;
        LOG_S(WARNING) << " => we can continue but might have incorrect results!";

        return true;
      }

    LOG_S(WARNING) << "#-instructions " << instructions.size()
                 << " does not match expected value " << num_instr << " for "
                 << __FUNCTION__;

    return false;
  }

  void pdf_state<GLOBAL>::cm(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not verify(instructions, 6, __FUNCTION__) ) { return; }

    std::array<double, 6> matrix;

    for(int d=0; d<6; d++)
      {
        matrix[d] = instructions[d].to_double();
      }

    this->cm(matrix);
  }

  // We follow the coordinate transformations as indicated in 8.3.4 [p 120], i.e.
  //
  //                       |a b 0|
  //   [x′ y′ 1] = [x y 1]*|c d 0|
  //                       |e f 1|
  //
  // with a = M[0], b = M[1], c = M[3], d = M[4], e = M[6], f = M[8]
  //
  void pdf_state<GLOBAL>::cm(std::array<double, 6> matrix)
  {
    std::array<double, 9> tmp = trafo_matrix;

    trafo_matrix[0] = matrix[0] * tmp[0] + matrix[1] * tmp[3];
    trafo_matrix[1] = matrix[0] * tmp[1] + matrix[1] * tmp[4];

    trafo_matrix[3] = matrix[2] * tmp[0] + matrix[3] * tmp[3];
    trafo_matrix[4] = matrix[2] * tmp[1] + matrix[3] * tmp[4];

    trafo_matrix[6] = matrix[4] * tmp[0] + matrix[5] * tmp[3] + tmp[6];
    trafo_matrix[7] = matrix[4] * tmp[1] + matrix[5] * tmp[4] + tmp[7];
  }

}

#endif
