//-*-C++-*-

#ifndef PDF_DECODER_TEXT_VISIBILITY_TRACKER_H
#define PDF_DECODER_TEXT_VISIBILITY_TRACKER_H

namespace pdflib
{

  /**
   * @brief The region a text object added to the clip with Tr 4 to 7.
   *
   * ISO 32000-1, 9.3.6: at ET the glyphs shown in a clipping mode are added
   * to the clip, which then lasts until the graphics state it was set in is
   * restored. A Tr 7 glyph paints nothing itself, but whatever is painted
   * inside that clip shows the glyph's shape. Glyphs are identified by their
   * show-operator count (`instr_count`), which only ever increases while a
   * page is decoded.
   */
  class text_clip_region
  {
  public:

    text_clip_region(int order_begin, int order_end, std::size_t depth);

    bool contains(int order) const;
    std::size_t get_depth() const;

    bool is_active() const;
    void deactivate();

    // A paint inside the clip, over `box` (page space), or over the whole
    // clip when its extent is not known.
    void add_paint(const std::array<double, 4>& box);
    void add_paint_everywhere();

    // Whether a paint inside the clip reached this glyph box.
    bool shows(const std::array<double, 4>& glyph_box) const;

  private:

    // Beyond this many paints, the region counts as painted everywhere.
    static constexpr std::size_t max_paint_boxes = 64;

    int order_begin;  // exclusive: the count before the text object
    int order_end;    // inclusive: the count at its ET
    std::size_t depth;
    bool active;

    bool painted_everywhere;
    std::vector<std::array<double, 4>> paint_boxes;
  };

  /**
   * @brief An opaque paint over an axis-aligned box of the page.
   *
   * ISO 32000-1, 8.1 (opaque imaging model): a later paint replaces what is
   * under it. Only paints that cover every point of their box with full
   * opacity are recorded, so a glyph inside the box and shown before it
   * leaves no ink.
   */
  class opaque_cover
  {
  public:

    opaque_cover(int order, const std::array<double, 4>& box);

    int get_order() const;
    bool covers(const std::array<double, 4>& glyph_box) const;

  private:

    int order;  // glyphs with a count up to this one were shown before it
    std::array<double, 4> box;
  };

  /**
   * @brief Revises the visibility of glyphs from what a page paints later.
   *
   * The visibility of a glyph is first decided where it is shown, from its
   * own graphics state (pdf_state<TEXT>::glyph_visibility). Two facts only
   * become known later in the content stream: whether a Tr 7 glyph is shown
   * through its clip, and whether an opaque paint covers a glyph. The stream
   * decoder reports text objects, paints and graphics-state depth here while
   * it decodes a page (form XObjects share the tracker of their page), and
   * the page decoder applies the result to the page's cells once the whole
   * content stream is decoded.
   */
  class text_visibility_tracker
  {
  public:

    // `first_order` is the show-operator count before the page's content
    // stream: every glyph of the page has a larger one.
    explicit text_visibility_tracker(int first_order);

    // BT; `clips` is true when the rendering mode in force is 4 to 7.
    void begin_text_object(int order, bool clips);
    // Tr 4 to 7 inside the text object.
    void mark_text_object_clips();
    // ET at graphics-state depth `depth`.
    void end_text_object(int order, std::size_t depth);

    // The graphics-state depth is now `depth`: a clip set deeper is gone.
    void restore_to(std::size_t depth);

    // True while a text object's glyphs clip what is painted. A paint is
    // then confined to glyph shapes, so it covers no box.
    bool has_active_text_clip() const;

    // A paint operator inside whatever text clips are in force.
    void paint(const std::array<double, 4>& box);
    void paint_everywhere();

    // An opaque paint over `box`, after the show with count `order`.
    void add_opaque_cover(int order, const std::array<double, 4>& box);

    // Applies the revisions to the cells of the page: a Tr 7 glyph reached
    // by a paint inside its clip is painted, and, when `detect_occlusion` is
    // set, a painted glyph under a later opaque cover is occluded.
    void apply(page_item<PAGE_CELLS>& cells, bool detect_occlusion) const;

  private:

    static std::array<double, 4> glyph_box(const page_item<PAGE_CELL>& cell);

    // A page that paints more opaque boxes than this keeps the first ones.
    static constexpr std::size_t max_opaque_covers = 16384;

    int first_order;

    bool in_text_object;
    int text_object_begin;
    bool text_object_clips;

    std::vector<text_clip_region> text_clips;
    // Indices into text_clips of the regions still in force.
    std::vector<std::size_t> active_clips;
    std::vector<opaque_cover> opaque_covers;
  };

  /******************************
   ***  text_clip_region
   ******************************/

  inline text_clip_region::text_clip_region(int order_begin_, int order_end_, std::size_t depth_):
    order_begin(order_begin_),
    order_end(order_end_),
    depth(depth_),
    active(true),
    painted_everywhere(false),
    paint_boxes()
  {}

  inline bool text_clip_region::contains(int order) const
  {
    return order_begin < order and order <= order_end;
  }

  inline std::size_t text_clip_region::get_depth() const
  {
    return depth;
  }

  inline bool text_clip_region::is_active() const
  {
    return active;
  }

  inline void text_clip_region::deactivate()
  {
    active = false;
  }

  inline void text_clip_region::add_paint(const std::array<double, 4>& box)
  {
    if(painted_everywhere) { return; }

    if(paint_boxes.size() >= max_paint_boxes)
      {
        add_paint_everywhere();
        return;
      }
    paint_boxes.push_back(box);
  }

  inline void text_clip_region::add_paint_everywhere()
  {
    painted_everywhere = true;
    paint_boxes.clear();
  }

  inline bool text_clip_region::shows(const std::array<double, 4>& glyph_box) const
  {
    if(painted_everywhere) { return true; }

    for(const auto& box : paint_boxes)
      {
        if(box[0] <= glyph_box[2] and glyph_box[0] <= box[2] and
           box[1] <= glyph_box[3] and glyph_box[1] <= box[3])
          {
            return true;
          }
      }
    return false;
  }

  /******************************
   ***  opaque_cover
   ******************************/

  inline opaque_cover::opaque_cover(int order_, const std::array<double, 4>& box_):
    order(order_),
    box(box_)
  {}

  inline int opaque_cover::get_order() const
  {
    return order;
  }

  inline bool opaque_cover::covers(const std::array<double, 4>& glyph_box) const
  {
    // Rounding in the transforms must not let a glyph that sits exactly on
    // the edge of a full-page cover escape it.
    constexpr double eps = 1.e-3;
    return box[0] - eps <= glyph_box[0] and glyph_box[2] <= box[2] + eps and
           box[1] - eps <= glyph_box[1] and glyph_box[3] <= box[3] + eps;
  }

  /******************************
   ***  text_visibility_tracker
   ******************************/

  inline text_visibility_tracker::text_visibility_tracker(int first_order_):
    first_order(first_order_),
    in_text_object(false),
    text_object_begin(first_order_),
    text_object_clips(false),
    text_clips(),
    active_clips(),
    opaque_covers()
  {}

  inline void text_visibility_tracker::begin_text_object(int order, bool clips)
  {
    in_text_object = true;
    text_object_begin = order;
    text_object_clips = clips;
  }

  inline void text_visibility_tracker::mark_text_object_clips()
  {
    text_object_clips = true;
  }

  inline void text_visibility_tracker::end_text_object(int order, std::size_t depth)
  {
    if(in_text_object and text_object_clips and order > text_object_begin)
      {
        active_clips.push_back(text_clips.size());
        text_clips.emplace_back(text_object_begin, order, depth);
      }
    in_text_object = false;
    text_object_clips = false;
  }

  inline void text_visibility_tracker::restore_to(std::size_t depth)
  {
    auto gone = std::remove_if(active_clips.begin(), active_clips.end(),
                               [&](std::size_t index)
                               {
                                 text_clip_region& region = text_clips[index];
                                 if(region.get_depth() <= depth) { return false; }
                                 region.deactivate();
                                 return true;
                               });
    active_clips.erase(gone, active_clips.end());
  }

  inline bool text_visibility_tracker::has_active_text_clip() const
  {
    return not active_clips.empty();
  }

  inline void text_visibility_tracker::paint(const std::array<double, 4>& box)
  {
    for(std::size_t index : active_clips)
      {
        text_clips[index].add_paint(box);
      }
  }

  inline void text_visibility_tracker::paint_everywhere()
  {
    for(std::size_t index : active_clips)
      {
        text_clips[index].add_paint_everywhere();
      }
  }

  inline void text_visibility_tracker::add_opaque_cover(int order,
                                                        const std::array<double, 4>& box)
  {
    // nothing shown yet, so nothing to cover
    if(order <= first_order) { return; }
    // painted through glyph shapes: what it covers is not a box
    if(has_active_text_clip()) { return; }
    if(not (box[2] > box[0] and box[3] > box[1])) { return; }

    if(opaque_covers.size() >= max_opaque_covers)
      {
        LOG_S(WARNING) << "more than " << max_opaque_covers
                       << " opaque paints on the page, later ones are not checked for occlusion";
        return;
      }
    opaque_covers.emplace_back(order, box);
  }

  inline std::array<double, 4> text_visibility_tracker::glyph_box(const page_item<PAGE_CELL>& cell)
  {
    return {std::min(cell.x0, cell.x1), std::min(cell.y0, cell.y1),
            std::max(cell.x0, cell.x1), std::max(cell.y0, cell.y1)};
  }

  inline void text_visibility_tracker::apply(page_item<PAGE_CELLS>& cells,
                                             bool detect_occlusion) const
  {
    if(not text_clips.empty())
      {
        for(auto& cell : cells)
          {
            if(cell.visibility != TEXT_VISIBILITY_CLIP_ONLY) { continue; }

            const std::array<double, 4> box = glyph_box(cell);
            for(const auto& region : text_clips)
              {
                if(region.contains(cell.instr_count) and region.shows(box))
                  {
                    cell.visibility = TEXT_VISIBILITY_PAINTED;
                    break;
                  }
              }
          }
      }

    if(not detect_occlusion or opaque_covers.empty()) { return; }

    // Covers are recorded in drawing order, so those painted after a glyph
    // are a suffix of the list.
    for(auto& cell : cells)
      {
        if(cell.visibility != TEXT_VISIBILITY_PAINTED) { continue; }
        // cells the page decoder adds outside the content stream (widgets)
        if(cell.instr_count <= first_order) { continue; }

        auto later = std::lower_bound(
          opaque_covers.begin(), opaque_covers.end(), cell.instr_count,
          [](const opaque_cover& cover, int order) { return cover.get_order() < order; });

        const std::array<double, 4> box = glyph_box(cell);
        for(auto itr = later; itr != opaque_covers.end(); ++itr)
          {
            if(itr->covers(box))
              {
                cell.visibility = TEXT_VISIBILITY_OCCLUDED;
                break;
              }
          }
      }
  }

}

#endif
