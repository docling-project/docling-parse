//-*-C++-*-

#ifndef PDF_SHAPE_STATE_H
#define PDF_SHAPE_STATE_H

namespace pdflib
{

  enum clipping_path_mode_type {
    NO_CLIPPING_PATH_RULE,
    NONZERO_WINDING_NUMBER_RULE,
    EVEN_ODD_RULE
  };

  template<>
  class pdf_state<SHAPE>
  {
    /*
      PDF doesn’t have a “shape object” in the stream. It has a current path
      that you keep appending segments to. Then a painting operator paints it.

      Common path-building operators (not exhaustive):

      - `m`: move-to (starts a new subpath)
      - `l`: line-to
      - `c`: cubic Bézier curve-to
      - `v`: curve variants
      - `y`: curve variants
      - `re`: rectangle convenience (adds a closed subpath rectangle)
      - `h`: closepath

      Common painting operators:

      - `f`: fill (nonzero winding rule)
      - `F`: is a legacy alias for f
      - `f*`: fill (even-odd rule)
      - `S`: stroke
      - `s`: closepath + stroke
      - `B`: fill + stroke (nonzero)
      - `B*`: fill + stroke (even-odd)
      - `b`, `b*`:  closepath + fill+stroke
      - `n`: end path without painting (also clears the current path)
      - `W`, `W*`: set clipping path (then usually n)
     */
    
  public:

    pdf_state(const decode_config& config,
              const pdf_state<GRPH>& grph_state_,
              std::array<double, 9>& trafo_matrix_,
              page_item<PAGE_SHAPES>& page_shapes_,
	      pdf_render_instructions& instructions_);

    pdf_state(const pdf_state<SHAPE>& other);

    ~pdf_state();

    pdf_state<SHAPE>& operator=(const pdf_state<SHAPE>& other);

    void m(std::vector<qpdf_stream_instruction>& instructions);
    void l(std::vector<qpdf_stream_instruction>& instructions);

    void c(std::vector<qpdf_stream_instruction>& instructions);
    void v(std::vector<qpdf_stream_instruction>& instructions);
    void y(std::vector<qpdf_stream_instruction>& instructions);

    void h(std::vector<qpdf_stream_instruction>& instructions);
    void re(std::vector<qpdf_stream_instruction>& instructions);

    void s(std::vector<qpdf_stream_instruction>& instructions);
    void S(std::vector<qpdf_stream_instruction>& instructions);

    void f(std::vector<qpdf_stream_instruction>& instructions);
    void fStar(std::vector<qpdf_stream_instruction>& instructions);

    void F(std::vector<qpdf_stream_instruction>& instructions);

    void B(std::vector<qpdf_stream_instruction>& instructions);
    void BStar(std::vector<qpdf_stream_instruction>& instructions);

    void b(std::vector<qpdf_stream_instruction>& instructions);
    void bStar(std::vector<qpdf_stream_instruction>& instructions);

    void W(std::vector<qpdf_stream_instruction>& instructions);
    void WStar(std::vector<qpdf_stream_instruction>& instructions);

    void n(std::vector<qpdf_stream_instruction>& instructions);

    // Begin a Form XObject with an empty path and its bounding box clip.
    void clip_form_bbox(const std::array<double, 4>& bbox);
    void clip_text_outline(BLPath outline);

    // The clip paths for a render instruction. Without shapes the paths are
    // tracked for the box of text cells only (keep_clips) and the render
    // instructions get the same empty clip state as before, so this is empty
    // unless shapes are kept.
    clip_state_instruction get_clip_state() const;

    // Axis-aligned box, in page space, of the region the clip in force
    // admits; false when nothing clips. Maintained per W/W* capture (see
    // `clip_bbox`), so a glyph reads four doubles instead of copying and
    // scanning the clip paths.
    bool get_clip_bbox(std::array<double, 4>& bbox) const;
    bool get_current_path_bbox(std::array<double, 4>& bbox) const;

    // True when the clip region in force is exactly its box: every W/W*
    // capture so far was one axis-aligned rectangle in page space, and the
    // intersection of such rectangles is the intersection of their boxes.
    // Also true when nothing clips. Lets a caller rely on the box as the
    // region a paint is confined to, not only as a bound on it.
    bool get_clip_bbox_is_exact() const { return clip_bbox_is_exact; }

    // The page-space box of the current path when that path is exactly one
    // axis-aligned rectangle (a `re`, or four straight edges along the axes);
    // false for any other path.
    bool get_current_path_rectangle(std::array<double, 4>& box) const;

    // The tile the next painting operator fills its path with, set by the
    // stream decoder once it has resolved the fill's /Pattern colour to a
    // decoded tiling cell. Consumed (and cleared) by register_paths.
    void set_pending_tiling_paint(std::shared_ptr<const tiling_paint> paint)
    {
      pending_tiling_paint_ = std::move(paint);
    }

  private:

    bool verify(std::vector<qpdf_stream_instruction>& instructions,
                std::size_t num_instr, std::string name);

    bool keep_shape(page_item<PAGE_SHAPE>& shape);

    void close_last_path();

    void register_paths(shape_paint_mode paint_mode, shape_fill_rule fill_rule);

    // Consumes a pending W/W* clip by capturing the current path into
    // shared history. Called from n() (shapes still in user space) and from
    // register_paths() (shapes already transformed to page space) — the
    // flag prevents double application of the CTM on the `W f`/`W S` path.
    void capture_pending_clip(bool already_transformed);

    // Narrows `clip_bbox` to the box of one more capture.
    void intersect_clip_bbox(const std::array<double, 4>& box);

    // True when the polygon through these points, closed back to its first
    // point, is an axis-aligned rectangle with positive area; its box is
    // then returned. Repeated points, as a closing `h` leaves them, are
    // ignored.
    static bool is_axis_aligned_rectangle(const std::vector<double>& xs,
                                          const std::vector<double>& ys,
                                          std::array<double, 4>& box);

    // Path construction and W/W* run whenever shapes are kept or text cells
    // need their clip box (keep_clips); a painting operator then registers
    // the path only when shapes are kept.
    bool track_paths() const;

    // Painting operator with shapes not kept: a pending W/W* clip still takes
    // effect after it (8.5.4), and the path is consumed.
    void discard_paths();

    // Average CTM scale factor, used to map the user-space line width into
    // page space (the path coordinates are transformed; the width must be
    // too).
    double trafo_scale() const;

    void m(double x, double y);
    void l(double x, double y);

    void h();
    void re(double x, double y,
            double w, double h);

    void interpolate(page_item<PAGE_SHAPE>& shape,
                     double x0, double y0,
                     double x1, double y1,
                     double x2, double y2,
                     double x3, double y3,
                     int N=8);

  private:

    const decode_config& config;
    const pdf_state<GRPH>& grph_state;

    std::array<double, 9>& trafo_matrix;

    page_item<PAGE_SHAPES>& page_shapes;

    pdf_render_instructions& instructions;
    
    page_item<PAGE_SHAPES> curr_shapes;
    clip_state_instruction clipping_state;
    int next_clip_group = 0;

    // Box of the region the clip in force admits. Every W/W* capture (a clip
    // group) bounds later painting to the union of its subpaths, and
    // successive captures intersect (ISO 32000-1, 8.5.4), so the box of that
    // intersection is the intersection of the group boxes. A non-rectangular
    // clip is over-approximated by it. An empty intersection still clips
    // everything and is kept as a zero-size box, so a glyph under it reads
    // as hidden.
    bool has_clip_bbox = false;
    std::array<double, 4> clip_bbox = {0.0, 0.0, 0.0, 0.0};
    bool clip_bbox_is_exact = true;

    std::shared_ptr<const tiling_paint> pending_tiling_paint_;

    clipping_path_mode_type clipping_path_mode;
    bool clipping_path_pending;
  };

  pdf_state<SHAPE>::pdf_state(const decode_config& config_,
                              const pdf_state<GRPH>& grph_state_,
                              std::array<double, 9>& trafo_matrix_,
                              page_item<PAGE_SHAPES>& page_shapes_,
			      pdf_render_instructions& instructions_):
    config(config_),
    grph_state(grph_state_),

    trafo_matrix(trafo_matrix_),

    page_shapes(page_shapes_),
    instructions(instructions_),
    
    curr_shapes(),
    clipping_state(),

    clipping_path_mode(NO_CLIPPING_PATH_RULE),
    clipping_path_pending(false)
  {
    //LOG_S(INFO) << "pdf_state<SHAPE>";
  }

  pdf_state<SHAPE>::pdf_state(const pdf_state<SHAPE>& other):
    config(other.config),
    grph_state(other.grph_state),

    trafo_matrix(other.trafo_matrix),

    page_shapes(other.page_shapes),
    instructions(other.instructions)
  {
    *this = other;
  }

  pdf_state<SHAPE>::~pdf_state()
  {
    // a path that was built but never painted (no S/f/B/.../n) is dropped
    if(curr_shapes.size()>0 and curr_shapes[0].size()>0)
      {
        LOG_S(WARNING) << "~pdf_state<SHAPE>: dropping " << curr_shapes.size()
                       << " unpainted path(s)";
      }
  }

  pdf_state<SHAPE>& pdf_state<SHAPE>::operator=(const pdf_state<SHAPE>& other)
  {
    this->curr_shapes = other.curr_shapes;
    this->clipping_state = other.clipping_state;
    this->next_clip_group = other.next_clip_group;
    this->has_clip_bbox = other.has_clip_bbox;
    this->clip_bbox = other.clip_bbox;
    this->clip_bbox_is_exact = other.clip_bbox_is_exact;
    this->pending_tiling_paint_ = other.pending_tiling_paint_;
    this->clipping_path_mode = other.clipping_path_mode;
    this->clipping_path_pending = other.clipping_path_pending;

    return *this;
  }

  void pdf_state<SHAPE>::m(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not track_paths()) { return; }

    if(not verify(instructions, 2, __FUNCTION__) ) { return; }

    double x = instructions[0].to_double();
    double y = instructions[1].to_double();

    this->m(x,y);
  }

  void pdf_state<SHAPE>::l(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not track_paths()) { return; }

    if(not verify(instructions, 2, __FUNCTION__) ) { return; }

    double x = instructions[0].to_double();
    double y = instructions[1].to_double();

    this->l(x,y);
  }

  void pdf_state<SHAPE>::c(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not track_paths()) { return; }

    if(not verify(instructions, 6, __FUNCTION__) ) { return; }

    auto& shape = curr_shapes.back();
    shape.set_shape_type(BEZIER);

    std::pair<double, double> coor = shape.back();

    double x0 = coor.first;
    double y0 = coor.second;

    double x1 = instructions[0].to_double();
    double y1 = instructions[1].to_double();

    double x2 = instructions[2].to_double();
    double y2 = instructions[3].to_double();

    double x3 = instructions[4].to_double();
    double y3 = instructions[5].to_double();

    // exact curve for rendering; flattened samples for the JSON polyline
    shape.append_cubic_segment(x1,y1, x2,y2, x3,y3);

    this->interpolate(shape, x0,y0, x1,y1, x2,y2, x3, y3, 8);
  }

  void pdf_state<SHAPE>::v(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not track_paths()) { return; }

    if(not verify(instructions, 4, __FUNCTION__) ) { return; }

    auto& shape = curr_shapes.back();
    shape.set_shape_type(BEZIER);
    std::pair<double, double> coor = shape.back();

    double x0 = coor.first;
    double y0 = coor.second;

    double x1 = x0;
    double y1 = y0;

    double x2 = instructions[0].to_double();
    double y2 = instructions[1].to_double();

    double x3 = instructions[2].to_double();
    double y3 = instructions[3].to_double();

    // exact curve for rendering; flattened samples for the JSON polyline
    shape.append_cubic_segment(x1,y1, x2,y2, x3,y3);

    this->interpolate(shape, x0,y0, x1,y1, x2,y2, x3, y3, 8);
  }

  void pdf_state<SHAPE>::y(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not track_paths()) { return; }

    if(not verify(instructions, 4, __FUNCTION__) ) { return; }

    auto& shape = curr_shapes.back();
    shape.set_shape_type(BEZIER);
    std::pair<double, double> coor = shape.back();

    double x0 = coor.first;
    double y0 = coor.second;

    double x1 = instructions[0].to_double();
    double y1 = instructions[1].to_double();

    double x3 = instructions[2].to_double();
    double y3 = instructions[3].to_double();

    double x2 = x3;
    double y2 = y3;

    // exact curve for rendering; flattened samples for the JSON polyline
    shape.append_cubic_segment(x1,y1, x2,y2, x3,y3);

    this->interpolate(shape, x0,y0, x1,y1, x2,y2, x3, y3, 8);
  }

  void pdf_state<SHAPE>::h(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not track_paths()) { return; }

    if(not verify(instructions, 0, __FUNCTION__) ) { return; }

    this->h();
  }

  void pdf_state<SHAPE>::re(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not track_paths()) { return; }

    if(not verify(instructions, 4, __FUNCTION__) ) { return; }

    double x = instructions[0].to_double();
    double y = instructions[1].to_double();

    double w = instructions[2].to_double();
    double h = instructions[3].to_double();

    this->re(x,y, w,h);
  }

  // Path-painting operator table (PDF spec Table 60): each operator selects
  // paint mode, fill rule and whether the last subpath is closed first.
  // Only s, f/F/f*, b/b* close; S, B, B* paint the path as-is.

  void pdf_state<SHAPE>::s(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not config.keep_shapes) { discard_paths(); return; }

    close_last_path();

    register_paths(SHAPE_PAINT_STROKE, SHAPE_FILL_NONZERO);
  }

  void pdf_state<SHAPE>::S(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not config.keep_shapes) { discard_paths(); return; }

    register_paths(SHAPE_PAINT_STROKE, SHAPE_FILL_NONZERO);
  }

  void pdf_state<SHAPE>::f(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not config.keep_shapes) { discard_paths(); return; }

    close_last_path();

    register_paths(SHAPE_PAINT_FILL, SHAPE_FILL_NONZERO);
  }

  void pdf_state<SHAPE>::F(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not config.keep_shapes) { discard_paths(); return; }

    this->f(instructions);
  }

  void pdf_state<SHAPE>::fStar(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not config.keep_shapes) { discard_paths(); return; }

    close_last_path();

    register_paths(SHAPE_PAINT_FILL, SHAPE_FILL_EVEN_ODD);
  }

  void pdf_state<SHAPE>::B(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not config.keep_shapes) { discard_paths(); return; }

    register_paths(SHAPE_PAINT_FILL_STROKE, SHAPE_FILL_NONZERO);
  }

  void pdf_state<SHAPE>::BStar(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not config.keep_shapes) { discard_paths(); return; }

    register_paths(SHAPE_PAINT_FILL_STROKE, SHAPE_FILL_EVEN_ODD);
  }

  void pdf_state<SHAPE>::b(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not config.keep_shapes) { discard_paths(); return; }

    close_last_path();

    register_paths(SHAPE_PAINT_FILL_STROKE, SHAPE_FILL_NONZERO);
  }

  void pdf_state<SHAPE>::bStar(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not config.keep_shapes) { discard_paths(); return; }

    close_last_path();

    register_paths(SHAPE_PAINT_FILL_STROKE, SHAPE_FILL_EVEN_ODD);
  }

  void pdf_state<SHAPE>::W(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not track_paths()) { return; }

    clipping_path_mode = NONZERO_WINDING_NUMBER_RULE;
    clipping_path_pending = true;
  }

  void pdf_state<SHAPE>::WStar(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not track_paths()) { return; }

    clipping_path_mode = EVEN_ODD_RULE;
    clipping_path_pending = true;
  }

  clip_state_instruction pdf_state<SHAPE>::get_clip_state() const
  {
    if(not config.keep_shapes)
      {
        return clip_state_instruction();
      }

    return clipping_state;
  }

  bool pdf_state<SHAPE>::get_clip_bbox(std::array<double, 4>& bbox) const
  {
    if(not has_clip_bbox)
      {
        return false;
      }

    bbox = clip_bbox;
    return true;
  }

  bool pdf_state<SHAPE>::get_current_path_bbox(std::array<double, 4>& bbox) const
  {
    bool has_point = false;
    double x_min = 0.0, y_min = 0.0, x_max = 0.0, y_max = 0.0;

    for(std::size_t i = 0; i < curr_shapes.size(); i++)
      {
        const auto& shape = curr_shapes[i];
        const auto& xs = shape.get_x();
        const auto& ys = shape.get_y();
        const std::size_t n = std::min(xs.size(), ys.size());

        for(std::size_t j = 0; j < n; j++)
          {
            const double x =
              trafo_matrix[0] * xs[j] + trafo_matrix[3] * ys[j] + trafo_matrix[6];
            const double y =
              trafo_matrix[1] * xs[j] + trafo_matrix[4] * ys[j] + trafo_matrix[7];
            if(not std::isfinite(x) or not std::isfinite(y)) { continue; }

            if(not has_point)
              {
                x_min = x_max = x;
                y_min = y_max = y;
                has_point = true;
              }
            else
              {
                x_min = std::min(x_min, x);
                y_min = std::min(y_min, y);
                x_max = std::max(x_max, x);
                y_max = std::max(y_max, y);
              }
          }
      }

    if(not has_point or x_max <= x_min or y_max <= y_min)
      {
        return false;
      }

    bbox = {x_min, y_min, x_max, y_max};
    return true;
  }

  bool pdf_state<SHAPE>::get_current_path_rectangle(std::array<double, 4>& box) const
  {
    bool found = false;
    for(std::size_t i = 0; i < curr_shapes.size(); i++)
      {
        // `h` (and so `re`) leaves a one-point subpath at the start point
        // behind, and `n` an empty one: neither encloses any area
        if(curr_shapes[i].get_x().size() < 2) { continue; }
        if(found) { return false; }

        page_item<PAGE_SHAPE> shape = curr_shapes[i];
        shape.transform(trafo_matrix);
        if(not is_axis_aligned_rectangle(shape.get_x(), shape.get_y(), box))
          {
            return false;
          }
        found = true;
      }
    return found;
  }

  bool pdf_state<SHAPE>::is_axis_aligned_rectangle(const std::vector<double>& xs,
                                                   const std::vector<double>& ys,
                                                   std::array<double, 4>& box)
  {
    constexpr double eps = 1.e-6;
    auto same = [](double a, double b) { return std::abs(a - b) <= eps; };

    std::vector<std::pair<double, double>> corners;
    const std::size_t n = std::min(xs.size(), ys.size());
    for(std::size_t i = 0; i < n; i++)
      {
        if(not std::isfinite(xs[i]) or not std::isfinite(ys[i])) { return false; }
        if(not corners.empty() and same(corners.back().first, xs[i]) and
           same(corners.back().second, ys[i]))
          {
            continue;
          }
        corners.emplace_back(xs[i], ys[i]);
      }
    if(corners.size() == 5 and same(corners.front().first, corners.back().first) and
       same(corners.front().second, corners.back().second))
      {
        corners.pop_back();
      }
    if(corners.size() != 4) { return false; }

    // Four vertices joined by edges that each run along one axis, closed
    // back to the first, are the four corners of a rectangle in order.
    for(std::size_t i = 0; i < 4; i++)
      {
        const auto& a = corners[i];
        const auto& b = corners[(i + 1) % 4];
        const bool vertical = same(a.first, b.first);
        const bool horizontal = same(a.second, b.second);
        if(vertical == horizontal) { return false; }
      }

    box = {corners[0].first, corners[0].second, corners[0].first, corners[0].second};
    for(const auto& p : corners)
      {
        box[0] = std::min(box[0], p.first);
        box[1] = std::min(box[1], p.second);
        box[2] = std::max(box[2], p.first);
        box[3] = std::max(box[3], p.second);
      }
    return box[2] - box[0] > eps and box[3] - box[1] > eps;
  }

  void pdf_state<SHAPE>::n(std::vector<qpdf_stream_instruction>& instructions)
  {
    if(not track_paths()) { return; }

    capture_pending_clip(false);

    curr_shapes.clear();

    page_item<PAGE_SHAPE> shape;
    curr_shapes.push_back(shape);
  }

  void pdf_state<SHAPE>::clip_form_bbox(const std::array<double, 4>& bbox)
  {
    if(not track_paths()) { return; }

    curr_shapes.clear();
    re(bbox[0], bbox[1], bbox[2] - bbox[0], bbox[3] - bbox[1]);
    std::vector<qpdf_stream_instruction> no_parameters;
    if(clipping_path_mode == EVEN_ODD_RULE) { WStar(no_parameters); }
    else                                   { W(no_parameters);     }
    n(no_parameters);
  }

  void pdf_state<SHAPE>::clip_text_outline(BLPath outline)
  {
    if(outline.is_empty()) { return; }

    BLBox bounds;
    if(outline.get_bounding_box(&bounds) != BL_SUCCESS) { return; }

    std::vector<clip_path_instruction> capture;
    capture.emplace_back(std::move(outline), bounds, next_clip_group++);
    clipping_state = clipping_state.appended(CLIP_RULE_NONZERO, std::move(capture));
    intersect_clip_bbox({bounds.x0, bounds.y0, bounds.x1, bounds.y1});
    // glyph outlines admit far less than their box
    clip_bbox_is_exact = false;
  }

  void pdf_state<SHAPE>::capture_pending_clip(bool already_transformed)
  {
    if(not clipping_path_pending) { return; }

    // Every subpath of this capture belongs to one clip operation.
    const int group_id = next_clip_group++;
    std::vector<clip_path_instruction> capture;

    // The capture admits the union of its subpaths: one box over all their
    // points.
    bool has_group_box = false;
    std::array<double, 4> group_box = {0.0, 0.0, 0.0, 0.0};

    // The group admits exactly its box when it is one axis-aligned rectangle.
    std::size_t group_subpaths = 0;
    bool group_is_rectangle = false;

    // Per spec the new clip is the *intersection* of the old and new clip
    // regions; appending approximates that, since the renderer ANDs the
    // clip paths it applies.
    for(int l=0; l<curr_shapes.size(); l++)
      {
        auto shape = curr_shapes[l];

        if(not already_transformed)
          {
            shape.transform(trafo_matrix);
          }

        // A clip subpath only ever *bounds* what later operators may paint
        // (ISO 32000-1, 8.5.4), so dropping one widens the clip -- the unsafe
        // direction. `sh` paints its entire clip region (8.7.4.3), so an `sh`
        // that loses its only clip path floods the whole page. Every subpath
        // that has a segment is therefore kept, however small: a zero-area
        // clip path legitimately clips everything away.
        if(shape.size() >= 2)
          {
            const auto& xs = shape.get_x();
            const auto& ys = shape.get_y();
            for(std::size_t i = 0; i < xs.size(); i++)
              {
                if(not has_group_box)
                  {
                    group_box = {xs[i], ys[i], xs[i], ys[i]};
                    has_group_box = true;
                    continue;
                  }
                group_box[0] = std::min(group_box[0], xs[i]);
                group_box[1] = std::min(group_box[1], ys[i]);
                group_box[2] = std::max(group_box[2], xs[i]);
                group_box[3] = std::max(group_box[3], ys[i]);
              }

            std::array<double, 4> rectangle;
            group_is_rectangle =
              is_axis_aligned_rectangle(shape.get_x(), shape.get_y(), rectangle);
            group_subpaths += 1;

            capture.emplace_back(shape.get_x(), shape.get_y(),
                                 shape.get_closing_type(), shape.get_shape_type(), group_id);
          }
        // 0/1-point subpaths are the expected continuation left behind by
        // the `h` operator and are dropped silently
      }

    if(not capture.empty())
      {
        const clip_rule rule = clipping_path_mode == EVEN_ODD_RULE
          ? CLIP_RULE_EVEN_ODD : CLIP_RULE_NONZERO;
        clipping_state = clipping_state.appended(rule, std::move(capture));
      }

    if(has_group_box)
      {
        intersect_clip_bbox(group_box);
        if(group_subpaths != 1 or not group_is_rectangle)
          {
            clip_bbox_is_exact = false;
          }
      }

    clipping_path_pending = false;
  }

  void pdf_state<SHAPE>::intersect_clip_bbox(const std::array<double, 4>& box)
  {
    if(not has_clip_bbox)
      {
        clip_bbox = box;
        has_clip_bbox = true;
        return;
      }

    clip_bbox[0] = std::max(clip_bbox[0], box[0]);
    clip_bbox[1] = std::max(clip_bbox[1], box[1]);
    clip_bbox[2] = std::min(clip_bbox[2], box[2]);
    clip_bbox[3] = std::min(clip_bbox[3], box[3]);

    // an empty intersection clips everything: keep a zero-size box
    if(clip_bbox[2] < clip_bbox[0])
      {
        clip_bbox[2] = clip_bbox[0];
      }
    if(clip_bbox[3] < clip_bbox[1])
      {
        clip_bbox[3] = clip_bbox[1];
      }
  }

  bool pdf_state<SHAPE>::track_paths() const
  {
    return config.keep_shapes or config.keep_clips;
  }

  void pdf_state<SHAPE>::discard_paths()
  {
    capture_pending_clip(false);

    curr_shapes.clear();

    page_item<PAGE_SHAPE> shape;
    curr_shapes.push_back(shape);
  }

  /**************************************
   ***
   ***   Private methods
   ***
   *************************************/

  bool pdf_state<SHAPE>::verify(std::vector<qpdf_stream_instruction>& instructions,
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
                     << name;
        LOG_S(WARNING) << " => we can continue but might have incorrect results!";

        return true;
      }

    // Too few operands: one damaged operator is not a reason to drop the
    // rest of the page (a bit-flipped Flate stream leaves tokens such as
    // `Tj41.749` behind, and the `Tw` that follows arrives with nothing).
    // Skip the operator, as other readers do, and carry on.
    LOG_S(WARNING) << "#-instructions " << instructions.size()
                 << " does not match expected value " << num_instr
                 << " for PDF operation: " << name
                 << " => skipping the operator";

    return false;
  }

  double pdf_state<SHAPE>::trafo_scale() const
  {
    // sqrt(|det|) of the 2x2 part of the row-major 3x3 CTM
    double det = trafo_matrix[0]*trafo_matrix[4] - trafo_matrix[1]*trafo_matrix[3];
    double scale = std::sqrt(std::abs(det));

    return (scale>0.0)? scale : 1.0;
  }

  bool pdf_state<SHAPE>::keep_shape(page_item<PAGE_SHAPE>& shape)
  {
    if(shape.size()<2)
      {
        return false;
      }

    // Degeneracy is a property of the subpath as a whole, not of its
    // individual edges: `interpolate` flattens every curve into N straight
    // edges, so a small but perfectly real curve is made of edges N times
    // shorter than the extent it spans. Measuring the longest edge therefore
    // discarded geometry that covers area, which is why the diagonal of the
    // bounding box is the quantity compared here.
    double x_min = shape[0].first,  x_max = shape[0].first;
    double y_min = shape[0].second, y_max = shape[0].second;

    for(int l=1; l<shape.size(); l++)
      {
        auto p = shape[l];

        x_min = std::min(x_min, p.first);
        x_max = std::max(x_max, p.first);
        y_min = std::min(y_min, p.second);
        y_max = std::max(y_max, p.second);
      }

    double dx = x_max-x_min;
    double dy = y_max-y_min;

    if(dx*dx+dy*dy<1.e-3)
      {
        return false;
      }

    return true;
  }

  void pdf_state<SHAPE>::close_last_path()
  {
    if(curr_shapes.size()==0)
      {
        LOG_S(WARNING) << "can not close non-existing shape";
        return;
      }

    auto& shape = curr_shapes.back();

    if(shape.size()>0)
      {
        // close back to the subpath start; the closing edge is expressed
        // through closing_type (the renderer emits path.close()), so no
        // line segment is recorded
        auto front = shape.front();
        auto back  = shape.back();

        if(front != back)
          {
            shape.append(front.first, front.second);
          }

        shape.set_closing_type(CLOSED);
      }
    else
      {
        LOG_S(WARNING) << "can not close empty shape";
      }
  }

  void pdf_state<SHAPE>::register_paths(shape_paint_mode paint_mode,
                                        shape_fill_rule fill_rule)
  {
    // NOTE: the captured clip paths are already in page space (they
    // are transformed once when captured); only the current path gets the
    // CTM applied here.

    std::vector<shape_subpath> subpaths;

    for(int i=0; i<curr_shapes.size(); i++)
      {
        curr_shapes[i].transform(trafo_matrix);

        if(keep_shape(curr_shapes[i]))
          {
            // the per-subpath page item (JSON output) keeps the flattened
            // polyline and the untransformed graphics-state values
            curr_shapes[i].set_graphics_state(
              grph_state.get_line_width(),
              grph_state.get_miter_limit(),
              grph_state.get_line_cap(),
              grph_state.get_line_join(),
              grph_state.get_dash_phase(),
              grph_state.get_dash_array(),
              grph_state.get_flatness(),
              grph_state.get_rgb_stroking_ops(),
              grph_state.get_rgb_filling_ops());

            page_shapes.push_back(curr_shapes[i]);
            // the segments' only reader is the instruction built below
            page_shapes.back().clear_segments();

            auto& shape = curr_shapes[i];
            subpaths.emplace_back(shape.get_x().front(),
                                  shape.get_y().front(),
                                  shape.get_seg_ops(),
                                  shape.get_seg_x(),
                                  shape.get_seg_y(),
                                  shape.get_closing_type(),
                                  shape.get_shape_type());
          }
        else
          {
            LOG_S(WARNING) << "ignoring a degenerate shape";
          }
      }

    if(not subpaths.empty())
      {
        // line width and dash lengths are user-space quantities; the path
        // coordinates were just transformed, so these must scale with the
        // CTM too (a width of 0 means hairline and stays 0)
        double scale = trafo_scale();

        double line_width = grph_state.get_line_width();
        if(line_width > 0)
          {
            line_width *= scale;
          }

        std::vector<double> dash_array = grph_state.get_dash_array();
        for(auto& d : dash_array)
          {
            d *= scale;
          }
        double dash_phase = grph_state.get_dash_phase()*scale;

        LOG_S(INFO) << "shape instruction: #-subpaths: " << subpaths.size()
                    << ", paint-mode: " << static_cast<int>(paint_mode)
                    << ", fill-rule: " << static_cast<int>(fill_rule)
                    << ", line-width: " << line_width
                    << ", fill: ("
                    << grph_state.get_rgb_filling_ops()[0] << ", "
                    << grph_state.get_rgb_filling_ops()[1] << ", "
                    << grph_state.get_rgb_filling_ops()[2] << ")"
                    << " alpha: " << grph_state.get_fill_alpha()
                    << ", stroke: ("
                    << grph_state.get_rgb_stroking_ops()[0] << ", "
                    << grph_state.get_rgb_stroking_ops()[1] << ", "
                    << grph_state.get_rgb_stroking_ops()[2] << ")"
                    << " alpha: " << grph_state.get_stroke_alpha();

        // A fill whose colour is an unresolved /Pattern must not be painted:
        // the Pattern space has no initial colour, so the graphics state's
        // black is a placeholder, not a paint. A full-page background pattern
        // filled black covered the entire page. Stroke-only shapes are
        // unaffected; a fill+stroke keeps its stroke.
        shape_paint_mode effective_mode = paint_mode;
        bool emit_instruction = true;
        std::shared_ptr<const tiling_paint> paint;
        if(grph_state.get_fill_is_unresolved_pattern())
          {
            if(pending_tiling_paint_ and
               (paint_mode == SHAPE_PAINT_FILL or paint_mode == SHAPE_PAINT_FILL_STROKE))
              {
                // The pattern was resolved to a decoded tiling cell: the path
                // is filled with that tile by the renderer, in one instruction.
                paint = pending_tiling_paint_;
              }
            else if(paint_mode == SHAPE_PAINT_FILL)
              {
                LOG_S(INFO) << "shape: skipping fill with an unresolved /Pattern colour";
                // Only the painting is skipped. Returning here would also skip
                // the clip capture and the path reset below, which leaves the
                // path in place: every later fill then repaints it, and a
                // tiling pattern redrew its whole fill region once per cell.
                emit_instruction = false;
              }
            else if(paint_mode == SHAPE_PAINT_FILL_STROKE)
              {
                effective_mode = SHAPE_PAINT_STROKE;
              }
          }

        if(emit_instruction)
          {
            shape_instruction shpinstr(std::move(subpaths),
                                       effective_mode,
                                       fill_rule,
                                       line_width,
                                       grph_state.get_line_cap(),
                                       grph_state.get_line_join(),
                                       grph_state.get_miter_limit(),
                                       std::move(dash_array),
                                       dash_phase,
                                       grph_state.get_rgb_stroking_ops(),
                                       grph_state.get_rgb_filling_ops(),
                                       grph_state.get_stroke_alpha(),
                                       grph_state.get_fill_alpha(),
                                       get_clip_state());
            shpinstr.set_blend_mode(grph_state.get_blend_mode());
            shpinstr.set_soft_mask(grph_state.get_soft_mask_instruction());
            if(paint)
              {
                shpinstr.set_tiling_paint(paint);
              }

            instructions.add_shape_instruction(std::move(shpinstr));
          }
      }

    // The tile belongs to this painting operator alone.
    pending_tiling_paint_.reset();

    // a pending W/W* clip takes effect after *any* painting operator (not
    // only after `n`); it must not affect the instruction emitted above,
    // hence the capture happens last. The shapes are already in page space.
    capture_pending_clip(true);

    curr_shapes.clear();
  }

  void pdf_state<SHAPE>::m(double x, double y)
  {
    if(not track_paths()) { return; }

    page_item<PAGE_SHAPE> shape;
    shape.set_closing_type(OPEN);
    shape.set_shape_type(LINE);
    curr_shapes.push_back(shape);

    this->l(x,y);
  }

  void pdf_state<SHAPE>::l(double x, double y)
  {
    if(not track_paths()) { return; }

    if(curr_shapes.size()==0)
      {
        LOG_S(WARNING) << "applying 'l' on empty shapes";
        return;
      }

    auto& shape = curr_shapes.back();

    // records both the flattened polyline point and the exact line segment
    // (the subpath's first point is stored as the move-to, without an op)
    shape.append_line_segment(x, y);
  }

  void pdf_state<SHAPE>::h()
  {
    if(not track_paths()) { return; }

    if(curr_shapes.size()==0)
      {
        LOG_S(WARNING) << "applying 'h' on empty shapes";
        return;
      }

    // first close
    auto& shape = curr_shapes.back();

    if(shape.size()==0)
      {
        LOG_S(WARNING) << "applying 'h' on empty shape";
        return;
      }

    std::pair<double, double> coor = shape.front();

    shape.append(coor.first, coor.second);
    shape.set_closing_type(CLOSED);

    // add new shape segment
    page_item<PAGE_SHAPE> shape_;
    shape_.append(coor.first, coor.second);

    curr_shapes.push_back(shape_);
  }

  void pdf_state<SHAPE>::re(double x, double y,
                            double w, double h)
  {
    if(not track_paths()) { return; }

    this->m(x, y);
    curr_shapes.back().set_shape_type(RECTANGLE);

    this->l(x+w, y);

    this->l(x+w, y+h);

    this->l(x, y+h);

    this->h();
  }

  void pdf_state<SHAPE>::interpolate(page_item<PAGE_SHAPE>& shape,
                                     double x0, double y0,
                                     double x1, double y1,
                                     double x2, double y2,
                                     double x3, double y3,
                                     int N)
  {
    for(int l=1; l<N; l++)
      {
        double t = l/double(N-1);

        double x = (1.-t)*(1.-t)*(1.-t)*x0 + 3.*t*(1.-t)*(1.-t)*x1 + 3.*t*t*(1.-t)*x2 + t*t*t*x3;
        double y = (1.-t)*(1.-t)*(1.-t)*y0 + 3.*t*(1.-t)*(1.-t)*y1 + 3.*t*t*(1.-t)*y2 + t*t*t*y3;

        shape.append(x, y);
      }
  }

}

#endif
