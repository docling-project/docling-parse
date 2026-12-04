//-*-C++-*-

#ifndef PAGE_ITEM_CELLS_SANITATOR_H
#define PAGE_ITEM_CELLS_SANITATOR_H

#include <string_view>

namespace pdflib
{

  template<>
  class page_item_sanitator<PAGE_CELLS>
  {
  public:
    /**
     * @brief Constructs a stateless cell sanitizer.
     *
     * All contraction state is local to an individual method call, so a
     * sanitizer instance can be reused for multiple pages.
     */
    page_item_sanitator() = default;

    /** @brief Destroys the sanitizer; no external resources are owned. */
    ~page_item_sanitator() = default;

    /**
     * @brief Serializes active cells into records suitable for downstream use.
     *
     * Each output record contains its sequential index, rotated quadrilateral,
     * text, font metadata, rendering mode, widget flag, and writing direction.
     * Inactive cells are omitted. The input container and its cells are not
     * modified.
     *
     * @param cells Cells to serialize, in their existing reading order.
     * @return A JSON array containing one object per active cell.
     *
     * @par Complexity
     * Linear in the number of input cells.
     */
    nlohmann::json to_records(page_item<PAGE_CELLS>& cells);

    /**
     * @brief Contracts character cells into inferred word cells.
     *
     * Characters are first divided into rotation-aware line runs. Within each
     * run, explicit space cells are used as authoritative word boundaries when
     * present. Lines without explicit spaces instead cluster normalized
     * inter-character gaps to distinguish ordinary placement from word
     * spacing. Each returned word receives the smallest rectangle, aligned
     * with its writing direction, that encloses all constituent cells.
     *
     * The input cells are inspected but not modified. When duplicate removal
     * is enabled, nearly coincident copies of a complete word are removed
     * after contraction.
     *
     * @param cells Character-level cells in content/reading order.
     * @param config Controls duplicate removal after contraction.
     * @return Newly allocated cells containing one entry per inferred word.
     *
     * @par Complexity
     * O(n log n) time, including gap inference and optional duplicate removal.
     */
    page_item<PAGE_CELLS> create_word_cells(page_item<PAGE_CELLS>& cells,
                                             const decode_config& config);

    /**
     * @brief Contracts character cells into inferred text-line cells.
     *
     * Uses the same rotation-aware line and word analysis as
     * create_word_cells(), then joins each run's words with one normalized
     * ASCII space. The resulting bounding quadrilateral is the maximum
     * writing-direction-aligned envelope of every character in the line.
     *
     * The input cells are inspected but not modified. When duplicate removal
     * is enabled, nearly coincident copies of a complete line are removed
     * after contraction.
     *
     * @param cells Character-level cells in content/reading order.
     * @param config Controls duplicate removal after contraction.
     * @return Newly allocated cells containing one entry per inferred line.
     *
     * @par Complexity
     * O(n log n) time, including gap inference and optional duplicate removal.
     */
    page_item<PAGE_CELLS> create_line_cells(page_item<PAGE_CELLS>& cells,
                                             const decode_config& config);

    /**
     * @brief Removes consecutive duplicate cells from a cell sequence.
     *
     * Two neighboring active cells are duplicates when their text and font
     * name match and all corresponding rotated corners are closer than
     * @p eps. The latter cell is deactivated, after which all inactive cells
     * are physically removed from the container.
     *
     * @param[in,out] cells Cell sequence to clean in place.
     * @param eps Maximum Euclidean distance between corresponding corners.
     *
     * @par Complexity
     * Linear in the number of input cells.
     */
    void remove_adjacent_cells(page_item<PAGE_CELLS>& cells, double eps);

    /**
     * @brief Removes confirmed overprinted runs from the source glyph sequence.
     *
     * Assemble provisional words and lines before matching. A shorter run can
     * be removed only when all its glyphs map in order to a retained line and
     * clipping or a stroke/fill pair explains the repeated paint. Ambiguous
     * runs survive. Rendering instructions are independent of these cells.
     */
    void remove_overprinted_runs(page_item<PAGE_CELLS>& cells);

    /**
     * @brief Removes nearly coincident copies of complete words or lines.
     *
     * Full text, font, writing direction, widget state and clip boxes must
     * match. Every corresponding rotated corner must be closer than @p eps
     * and 10 percent of either cell's smaller dimension. Exact matches also
     * count for zero-sized cells. The first occurrence and survivor order
     * are retained; partial text matches and mere bbox intersections do not
     * qualify. Copies of any visibility match: the first occurrence is
     * painted when any of its copies is, since the text is then visible
     * there. Character cells and render instructions are not modified.
     *
     * Candidates are indexed by text, font and a position grid, independently
     * of content-stream order. Each lookup examines a bounded number of
     * candidates in neighboring buckets with the same text and font.
     */
    void remove_overlapping_text_cells(page_item<PAGE_CELLS>& cells, double eps);

    /**
     * @brief Normalizes extracted text stored in every cell.
     *
     * Applies the substitutions in `text_constants::replacements`, then
     * converts PDF-style names such as `/A_B` and `/A_B_C` into `AB` and
     * `ABC`. Geometry, font metadata, ordering, and active state are unchanged.
     *
     * @param[in,out] cells Cells whose text fields are normalized in place.
     * @param do_char_normalization Also applies
     * `text_constants::dash_replacements`, which fold typographic dashes and
     * the minus sign to `-`.
     *
     * @par Complexity
     * Linear in the number of cells times the configured replacement count and
     * the cost of the individual string replacements.
     */
    void sanitize_text(page_item<PAGE_CELLS>& cells,
                       bool do_char_normalization);

    /**
     * @brief Legacy in-place entry point for word or line contraction.
     *
     * Runs the geometry-based contractor and replaces @p cells with either its
     * word output or its line output. The former numeric tuning parameters no
     * longer influence the algorithm and are accepted only for source/API
     * compatibility. New code should call create_word_cells() or
     * create_line_cells() to state the desired result explicitly.
     *
     * @param[in,out] cells Character cells to replace with contracted cells.
     * @param horizontal_cell_tolerance Deprecated and ignored.
     * @param enforce_same_font Deprecated and ignored.
     * @param space_width_factor_for_merge Deprecated and ignored.
     * @param space_width_factor_for_merge_with_space Deprecated and ignored.
     * @param block_spaces Selects word cells when true and line cells when
     * false.
     *
     * @par Complexity
     * Linear in the number of input cells.
     */
    void sanitize_bbox(page_item<PAGE_CELLS>& cells,
                       double horizontal_cell_tolerance,
                       bool enforce_same_font,
                       double space_width_factor_for_merge,
                       double space_width_factor_for_merge_with_space,
                       bool block_spaces);

  private:
    /**
     * @brief A maximal sequence of cells judged to occupy one text line.
     *
     * Cells remain in source order. Explicit space cells are preserved inside
     * the run as semantic word-boundary markers even when their geometry is
     * empty. `has_semantic_spaces` records whether those authoritative
     * boundaries occur anywhere in the run, allowing ordinary inner-word
     * placement variation to be treated differently from large positioned
     * field jumps.
     */
    struct line_run
    {
      std::vector<page_item<PAGE_CELL>> cells;
      bool has_semantic_spaces = false;
      std::size_t source_begin = 0;
      std::size_t source_end = 0;
    };

    /**
     * @brief Holds both views produced by one contraction pass.
     *
     * Building words and lines together prevents callers that need both from
     * applying the same geometric analysis independently.
     */
    struct contraction_result
    {
      page_item<PAGE_CELLS> words;
      page_item<PAGE_CELLS> lines;
      std::vector<std::pair<std::size_t, std::size_t>> line_sources;
    };

    /**
     * Unmarked gap, in neighboring character advances, above which a word
     * starts in a run that carries explicit space glyphs. A letter-spaced
     * line raises it, see `infer_spaced_word_gap()`.
     */
    static constexpr double spaced_word_gap_advances = 0.35;

    /**
     * Unmarked gap, in neighboring character advances, that starts a word
     * in a run with space glyphs however wide its letter spacing:
     * absolutely positioned table fields separate by whole advances.
     */
    static constexpr double spaced_word_gap_advances_max = 1.0;

    /**
     * Unmarked gap, in em above the run's letter spacing, at which a word
     * starts in a run without space glyphs. Word gaps of TeX and of
     * positioned headings reach down to about 0.21 em (0.14 em in condensed
     * headline faces); kerns and per-glyph corrections stay under 0.11 em.
     */
    static constexpr double unspaced_word_gap_em = 0.13;

    /**
     * On a tightly justified line the threshold follows the line's own word
     * spacing: this fraction of the median confirmed word gap, but never
     * below `unspaced_word_gap_floor_em` and never above
     * `unspaced_word_gap_em`. Pair kerning between a space and a capital
     * `V`, `W`, `A` or a `w` takes up to 0.05 em off a 0.15 em word gap; the
     * other word gaps of the line show that it is still a word gap.
     */
    static constexpr double tight_line_word_gap_fraction = 0.7;
    static constexpr double unspaced_word_gap_floor_em = 0.09;

    /**
     * @brief Gap thresholds of one run without space glyphs, in em.
     */
    struct unspaced_gap_profile
    {
      /** Uniform letter spacing removed from every gap; 0 for most lines. */
      double tracking = 0.0;
      /** Gap above the letter spacing at which a word starts. */
      double word_gap = unspaced_word_gap_em;
    };

    /**
     * @brief Measures a cell perpendicular to its writing direction.
     *
     * Returns the average length of the `(r0,r3)` and `(r1,r2)` side edges.
     * Averaging tolerates slightly non-rectangular glyph quadrilaterals.
     *
     * @param cell Character or aggregate cell in rotated coordinates.
     * @return Average side-edge length in page-coordinate units.
     * @par Complexity O(1).
     */
    static double cell_height(const page_item<PAGE_CELL>& cell);

    /**
     * @brief Obtains a stable normalization width for inter-character gaps.
     *
     * Uses the cell's reported font-space width when it is finite and positive.
     * Missing or degenerate values fall back to half the geometric cell height,
     * clamped away from zero.
     *
     * @param cell Cell supplying font and geometric measurements.
     * @return Positive width in page-coordinate units.
     * @par Complexity O(1).
     */
    static double cell_space_width(const page_item<PAGE_CELL>& cell);

    /**
     * @brief Returns the device-space distance advanced by one character.
     *
     * Prefers the transient PDF cursor origin and advance endpoint. Legacy or
     * synthetic cells without placement metadata fall back to their reported
     * space width, keeping the contractor usable for manually constructed
     * PAGE_CELL inputs.
     *
     * @param cell Character cell whose local placement scale is required.
     * @return A finite positive normalization length.
     * @par Complexity O(1).
     */
    static double cell_advance_length(const page_item<PAGE_CELL>& cell);

    /**
     * @brief Distinguishes real whitespace from a suppressed glyph marker.
     *
     * Undecodable but visible glyphs are exposed as a single space when
     * `keep_glyphs` is disabled. Their transient suppression flag prevents
     * that placeholder from becoming a hard word boundary or disappearing
     * from line geometry. Genuine PDF spaces remain semantic boundaries.
     *
     * @param cell Character cell to classify.
     * @return True only for actual whitespace cells.
     * @par Complexity O(length of the cell text).
     */
    static bool is_semantic_space(const page_item<PAGE_CELL>& cell);

    /**
     * @brief Measures the directed gap from one cell to the next.
     *
     * Projects the vector from @p lhs's PDF cursor advance endpoint to @p
     * rhs's cursor origin onto the physical writing axis. This measures text
     * placement rather than painted side bearings. Legacy cells without
     * placement metadata fall back to their facing ink edges.
     *
     * @param lhs Previous cell, which defines direction and trailing edge.
     * @param rhs Following cell, which supplies the leading edge.
     * @return Signed longitudinal gap in page-coordinate units.
     * @par Complexity O(1).
     */
    static double forward_gap(const page_item<PAGE_CELL>& lhs,
                              const page_item<PAGE_CELL>& rhs);

    /**
     * @brief Tests whether a box cuts a cell's glyph along the writing axis.
     *
     * The glyph quad and the box are projected on the writing axis. The glyph
     * counts as cut when the part of its extent outside the box exceeds
     * CLIP_HIDDEN_FRACTION of the larger of that extent and the nominal text
     * height. A box shorter than the nominal text height along the writing
     * axis never cuts: a cell holds at least one glyph, while a clip drawn
     * tight around the ink of a period, or a sliver clip under which a
     * producer repaints a glyph, is narrower than the glyph itself. Only the
     * writing axis matters: a glyph cut top or bottom still sits in its word
     * and line.
     *
     * @param cell Character cell.
     * @param box Axis-aligned box in page coordinates (x0, y0, x1, y1).
     * @return True when the box hides part of the glyph along the writing
     * axis.
     * @par Complexity O(1).
     */
    static bool cut_by(const page_item<PAGE_CELL>& cell,
                       const std::array<double, 4>& box);

    /**
     * @brief Tests whether a cell's own clip cuts its glyph.
     *
     * @return False for a cell without a clip box; otherwise cut_by() with
     * the cell's clip box.
     * @par Complexity O(1).
     */
    static bool clip_hides(const page_item<PAGE_CELL>& cell);

    /**
     * @brief Tests whether two cells were painted under different clips.
     *
     * A cell without a clip box differs from one with a clip box; two clip
     * boxes differ when any edge differs by more than CLIP_BBOX_EPS.
     *
     * @par Complexity O(1).
     */
    static bool clips_differ(const page_item<PAGE_CELL>& lhs,
                             const page_item<PAGE_CELL>& rhs);

    /**
     * @brief Tests whether a clip border separates two consecutive glyphs.
     *
     * A producer that fits text into a table cell clips it to the cell, and
     * the hidden end of the text runs under the next cell. Two glyphs under
     * different clip boxes, of which at least one is cut by its own clip,
     * were fitted into different boxes and do not form one word or one line,
     * whatever their geometry says. When only one of the two has a clip box,
     * the other belongs to the same box as long as it lies inside it: some
     * producers clip only the glyph that overflows the cell and draw the rest
     * of the word unclipped. Glyphs that are whole under their clips always
     * may join, since producers also wrap every text run, or every glyph, in
     * a clip that does not cut it.
     *
     * @param lhs Previous visible character.
     * @param rhs Following character.
     * @return True when the two must stay in different words and lines.
     * @par Complexity O(1).
     */
    static bool clip_boundary(const page_item<PAGE_CELL>& lhs,
                              const page_item<PAGE_CELL>& rhs);

    /**
     * @brief Splits a line run into one run per visibility class.
     *
     * Each glyph carries its visibility class (`visibility`, see
     * text_visibility_name): painted, invisible (Tr 3), clip-only (Tr 7),
     * clipped out, transparent or occluded. Consumers keep or drop these
     * classes separately, and a word or line cell carries one class, so the
     * glyphs of different classes, by `contraction_class()`, are contracted
     * apart; glyphs hidden only by the clip or a later opaque paint go with
     * the painted ones, and `line_class()` then keeps a wholly occluded word
     * out of a visible line. Each class keeps its
     * glyphs in source order, and every run receives the explicit spaces,
     * which only mark word boundaries. Words and lines are then built per
     * class with the unchanged geometric analysis: a hidden word drawn inside
     * a visible line leaves that line whole, and its gap is judged like any
     * other gap. Painted rendering modes (fill, stroke, both, with or without
     * clipping) are one class: producers mix them inside one word, for example
     * to embolden part of it with a stroke.
     *
     * @return The run itself when all its glyphs share a class; otherwise one
     * run per class, in the order the classes first occur.
     * @par Complexity O(n).
     */
    static std::vector<line_run> split_by_visibility(line_run&& run);

    /**
     * @brief The class a glyph is contracted into words with.
     *
     * Its visibility, except that clipped-out and occluded glyphs go with the
     * painted ones. Such a glyph is painted under its own graphics state, and
     * only the geometry of the page hides it: the clip (8.5.4) or a later
     * opaque paint (8.1). A word that a clip or a cover cuts through keeps
     * its whole string, as text clipped to a table cell does (#404), rather
     * than falling apart into a hidden and a visible fragment. Glyphs under
     * different clips are kept apart by `clip_boundary()`, and
     * `append_cell()` labels an aggregate clipped out or occluded only when
     * none of its glyphs is painted.
     */
    static text_visibility_name contraction_class(text_visibility_name visibility);

    /**
     * @brief The class a word is joined into lines with.
     *
     * The word's visibility, except that a clipped-out word goes with the
     * painted ones: text that runs past the edge of its clip is still one line
     * (#404). An occluded word stays apart, so a word that a later opaque
     * paint hides entirely does not join the visible words of its line.
     */
    static text_visibility_name line_class(text_visibility_name visibility);

    /**
     * @brief Whether a glyph or cell is hidden only by the page geometry.
     *
     * Clipped out (8.5.4) or occluded (8.1): it is painted under its own
     * graphics state.
     */
    static bool hidden_by_geometry(text_visibility_name visibility);

    // Fraction of a glyph's extent along the writing axis (or of its nominal
    // text height, whichever is larger) that a box must hide before the glyph
    // counts as cut.
    static constexpr double CLIP_HIDDEN_FRACTION = 0.2;

    // Clip boxes whose edges differ by less than this are the same clip.
    static constexpr double CLIP_BBOX_EPS = 1.e-3;

    /**
     * @brief Recognizes a nearby off-baseline component placed by cursor
     * rewind.
     *
     * Mathematical limits, fraction parts, radical contents, and assembled
     * delimiters are commonly emitted after touching or rewinding the text
     * cursor. The transverse displacement must also remain within two nominal
     * character heights; this rejects unrelated figure labels that reuse the
     * same x-coordinate several text lines away.
     *
     * @param lhs Previous visible character.
     * @param rhs Candidate positioned component.
     * @return True only for a geometrically local positioned attachment.
     * @par Complexity O(1).
     */
    static bool is_local_positioned_attachment(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs);

    /**
     * @brief Identifies cells emitted by a mathematical layout context.
     *
     * TeX/math font-family names and unambiguous non-ASCII mathematical
     * operators qualify. Ordinary ASCII punctuation alone deliberately does
     * not, because figure labels often align punctuation and headings at the
     * same x-coordinate on neighboring rows.
     *
     * @param cell Character cell to classify.
     * @return True when off-baseline positioning is plausibly mathematical.
     * @par Complexity O(length of the font name and cell text).
     */
    static bool has_math_positioning_semantics(
      const page_item<PAGE_CELL>& cell);

    /**
     * @brief Tests whether two characters may belong to one word despite a
     * baseline shift.
     *
     * Characters on approximately the same baseline are compatible. A larger
     * transverse shift is also accepted when the PDF cursor touches or rewinds
     * along the writing axis, which is how typesetters place fraction parts,
     * limits, radical contents, and assembled delimiters. Forward movement to
     * a different baseline remains a boundary, preventing nearby prose from
     * being absorbed into a following display equation.
     *
     * @param lhs Previous visible character.
     * @param rhs Candidate character to append to the same word.
     * @return True when their placement relationship is word-compatible.
     * @par Complexity O(1).
     */
    static bool word_baselines_compatible(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs);

    /**
     * @brief Measures transverse overlap between two cells' facing edges.
     *
     * Projects the trailing edge of @p lhs and leading edge of @p rhs onto the
     * axis normal to the writing direction, then intersects the two projected
     * intervals. This makes the same-line test invariant under arbitrary text
     * rotation, including vertical and 45-degree text.
     *
     * @param lhs Previous cell, which defines the local writing frame.
     * @param rhs Candidate following cell.
     * @return Positive overlap length, zero for touching edges, or a negative
     * value whose magnitude is the transverse separation.
     * @par Complexity O(1).
     */
    static double facing_edge_overlap(const page_item<PAGE_CELL>& lhs,
                                      const page_item<PAGE_CELL>& rhs);

    /**
     * @brief Decides whether two visible cells continue the same text line.
     *
     * Requires nearly parallel writing axes, a cursor-placement gap between
     * one backward and four forward neighboring character advances, and
     * positive facing-edge overlap. The overlap requirement is relaxed only
     * when placement-aware cursors touch or rewind, which is how vertically
     * offset scripts, fraction parts, and stacked delimiters are positioned.
     * The gap bounds still separate source-order column resets and forward
     * layout jumps. Word boundaries are inferred later.
     *
     * @param lhs Previous visible cell in content order.
     * @param rhs Candidate following visible cell.
     * @return True when @p rhs should remain in @p lhs's line run.
     * @par Complexity O(1).
     */
    static bool continues_line(const page_item<PAGE_CELL>& lhs,
                               const page_item<PAGE_CELL>& rhs);

    /**
     * @brief Partitions active, non-empty cells into rotation-aware line runs.
     *
     * Each visible cell is compared with the most recent non-space cell in the
     * current run. Explicit spaces are appended without a geometry test because
     * PDFs often encode them with zero-area quads; they cannot begin a new run.
     * Inactive and empty-text cells are omitted.
     *
     * @param cells Cells in content/reading order; they are not modified.
     * @return Ordered maximal line runs containing copied cells.
     * @par Complexity O(n), since only trailing explicit spaces are skipped.
     */
    static std::vector<line_run> collect_line_runs(page_item<PAGE_CELLS>& cells,
                                                   bool split_overprints);

    /**
     * @brief Unmarked gap between two cells in units of their advances.
     *
     * The forward gap is divided by the mean advance of the two cells, so a
     * gap of one narrow letter counts as 1.0 next to `i` and as 0.3 next to
     * `m`. Runs that carry explicit space glyphs use this unit for the
     * unmarked gaps that remain between them.
     *
     * @return Dimensionless non-negative gap.
     * @par Complexity O(1).
     */
    static double advance_gap(const page_item<PAGE_CELL>& lhs,
                              const page_item<PAGE_CELL>& rhs);

    /**
     * @brief Word-gap threshold of a run with space glyphs, in advances.
     *
     * The space glyphs mark the words, and an unmarked gap adds a boundary
     * above `spaced_word_gap_advances`. Letter spacing opens every gap of a
     * tracked line, often past that, so the threshold follows the line's
     * own letter spacing: 1.5 times the median unmarked gap below one
     * advance, plus 0.20. The median is taken over the gaps between glyphs
     * that are not leader dots (dots are spaced like words and would pass
     * for tracking), and needs at least three of them: a single gap, as
     * between a lone math symbol or one table digit and its neighbour, is
     * no evidence of tracking. The result never exceeds
     * `spaced_word_gap_advances_max`.
     *
     * @param run One line of cells in source order, with space glyphs.
     * @return Threshold in neighboring character advances.
     * @par Complexity O(n) plus one selection.
     */
    static double infer_spaced_word_gap(const line_run& run);

    /**
     * @brief Unmarked gap between two cells in units of the font size (em).
     *
     * The forward gap is divided by the mean nominal text height of the two
     * cells, which is the font size in page units. Unlike `advance_gap()`,
     * the unit does not depend on which glyphs enclose the gap: a TJ word
     * space of 0.25 em measures 0.25 next to `i` and next to `m` alike.
     * Cells without placement metadata fall back to their geometric height.
     *
     * @return Dimensionless non-negative gap.
     * @par Complexity O(1).
     */
    static double em_gap(const page_item<PAGE_CELL>& lhs,
                         const page_item<PAGE_CELL>& rhs);

    /**
     * @brief Whether the seam between two cells touches a CJK character.
     *
     * Looks at the last code point of `lhs` and the first of `rhs`.
     *
     * @par Complexity O(length of the two texts).
     */
    static bool touches_cjk(const page_item<PAGE_CELL>& lhs,
                            const page_item<PAGE_CELL>& rhs);

    /**
     * @brief Tracking of a short run set with one character spacing (Tc).
     *
     * Returns the gap in em when every cell of `run` has placement metadata,
     * the same positive Tc and no space glyph between them, and each of the
     * `expected_gaps` gaps is that Tc (within 0.02 em, so that a pair kern
     * such as `[(用語) -10 (集)] TJ` still counts) and touches a CJK
     * character; 0 otherwise.
     *
     * @par Complexity O(n).
     */
    static double constant_char_spacing_em(const line_run& run,
                                           std::size_t expected_gaps);

    /**
     * @brief Letter spacing and word-gap threshold of a run without space
     * glyphs, in em.
     *
     * Letter-spaced headings and justified CJK text open every gap of the
     * line by the same amount. That amount (`tracking`) is removed from each
     * gap before the word-gap threshold is applied, so tracking does not
     * read as word spacing. The estimate uses the em gaps of
     * baseline-compatible seams and needs at least four of them:
     *
     * - when more than half of the seams touch a CJK character, the median
     *   gap, at most 0.5 em (justification spreads every character);
     * - otherwise the 20th-percentile gap, but only when fewer than a tenth
     *   of the gaps are zero (letters that touch are not letter-spaced) and
     *   the value lies in (0.03, 0.2] em. Wider tracking is not recognised,
     *   because positioned mathematics reaches the same gaps.
     *
     * A run with fewer gaps is tracked only when one character spacing (Tc)
     * sets every gap of a CJK run (`constant_char_spacing_em()`).
     *
     * Ordinary lines have a tracking of 0. For them, the threshold
     * (`word_gap`) starts at `unspaced_word_gap_em` and follows the line's
     * own word spacing when that is tight: with at least two gaps above the
     * threshold, it becomes `tight_line_word_gap_fraction` of their median,
     * clamped to [`unspaced_word_gap_floor_em`, `unspaced_word_gap_em`].
     *
     * @param run One line of cells in source order, without space glyphs.
     * @return Tracking and word-gap threshold for the run.
     * @par Complexity O(n log n) for the sort.
     */
    static unspaced_gap_profile infer_unspaced_gap_profile(const line_run& run);

    using text_prefixes = std::vector<std::pair<std::string_view, bool>>;

    /**
     * @brief Appends one cell to a text aggregate and expands its geometry.
     *
     * Text is appended or prepended according to writing direction, optionally
     * inserting one normalized ASCII space. All eight corners are projected
     * into the aggregate's local writing frame to compute the maximum enclosing
     * rotation-aligned rectangle. The axis-aligned `x0/y0/x1/y1` bounds are then
     * refreshed from that rectangle. If neither cell supplies a usable writing
     * axis, text is still combined but geometry remains unchanged.
     *
     * @param[in,out] aggregate Existing word or line to extend.
     * @param next Cell or word being incorporated; it is not modified.
     * @param insert_space Insert one space between the two text fragments.
     * @param prefixes Deferred right-to-left text, in source order.
     */
    static void append_cell(page_item<PAGE_CELL>& aggregate,
                            const page_item<PAGE_CELL>& next,
                            bool insert_space,
                            text_prefixes& prefixes);

    static void finish_text(page_item<PAGE_CELL>& aggregate,
                            text_prefixes& prefixes);

    /**
     * @brief Constructs word and line cells in a single contraction pass.
     *
     * Builds line runs and treats explicit space cells as authoritative
     * boundaries. In a run that carries them, an unmarked gap above 0.35
     * neighboring character advances also starts a word, or above more on
     * a letter-spaced line, see `infer_spaced_word_gap()`. A run without any
     * space glyph (TeX output, most positioned headings) is judged in font
     * size units instead: a gap starts a word when it exceeds the run's
     * letter spacing by more than the run's word-gap threshold, see
     * `infer_unspaced_gap_profile()`. Words are then
     * merged with normalized spaces into one line. Both levels retain maximum
     * enclosing rotation-aligned bounding boxes.
     * Visible glyphs without a recoverable Unicode mapping retain their U+FFFD
     * replacement character, so their aggregates remain honest, non-empty
     * public cells. Blank unresolved glyph programs are classified earlier as
     * semantic spaces and remain boundaries rather than words.
     * Each run is first split by visibility class, see
     * `split_by_visibility()`, so no word or line mixes glyphs that leave ink
     * with glyphs that do not paint at all, and the words of each part form
     * one line per `line_class()`.
     *
     * @param cells Character cells in content/reading order; not modified.
     * @param split_overprints Set by the provisional pass of
     * remove_overprinted_runs(): line runs then also restart at a repeated
     * glyph, and each line covers its whole run, whose source range it
     * records in `line_sources`. Runs are not split by visibility there: an
     * invisible copy of a visible run is still a copy of it.
     * @return Word and line collections derived from the same analysis.
     * @par Complexity O(n), including fixed-iteration gap clustering.
     */
    static contraction_result contract(page_item<PAGE_CELLS>& cells,
                                       bool split_overprints = false);

    static void remove_embedded_overprints(page_item<PAGE_CELLS>& cells);

    /**
     * @brief Marks a kept glyph painted when a painted copy of it was removed.
     *
     * The overprint removal keeps the first copy of a glyph. When that copy
     * is hidden (e.g. occluded by an opaque box the page then paints the
     * text over again, or an invisible text layer drawn before the visible
     * text) and a removed copy at the same place is painted, the glyph is
     * visible there. Copies match by text and font, with corners closer than
     * half the smaller glyph dimension and at most 1 pt.
     *
     * Call before the removed cells are dropped.
     * @par Complexity O(n log n); O(n) when no painted glyph was removed or
     * no hidden glyph is kept.
     */
    static void keep_visibility_of_removed_copies(page_item<PAGE_CELLS>& cells);

    static bool same_paint_context(const page_item<PAGE_CELL>& lhs,
                                   const page_item<PAGE_CELL>& rhs,
                                   bool match_mcid = true);
    static bool stroke_and_fill(const page_item<PAGE_CELL>& lhs,
                                const page_item<PAGE_CELL>& rhs);
    static double corner_distance(const page_item<PAGE_CELL>& lhs,
                                  const page_item<PAGE_CELL>& rhs);
  };

  inline double page_item_sanitator<PAGE_CELLS>::cell_height(
      const page_item<PAGE_CELL>& cell)
  {
    const double h0 = utils::values::distance(cell.r_x0, cell.r_y0,
                                              cell.r_x3, cell.r_y3);
    const double h1 = utils::values::distance(cell.r_x1, cell.r_y1,
                                              cell.r_x2, cell.r_y2);
    return 0.5 * (h0 + h1);
  }

  inline double page_item_sanitator<PAGE_CELLS>::cell_space_width(
      const page_item<PAGE_CELL>& cell)
  {
    if(std::isfinite(cell.space_width) and cell.space_width > 1.e-6)
      {
        return cell.space_width;
      }
    return std::max(1.e-6, 0.5 * cell_height(cell));
  }

  inline double page_item_sanitator<PAGE_CELLS>::cell_advance_length(
      const page_item<PAGE_CELL>& cell)
  {
    if(cell.has_text_placement)
      {
        const double advance = std::hypot(
          cell.text_advance_x - cell.text_origin_x,
          cell.text_advance_y - cell.text_origin_y);
        if(std::isfinite(advance) and advance > 1.e-6)
          {
            return advance;
          }
      }
    return cell_space_width(cell);
  }

  inline bool page_item_sanitator<PAGE_CELLS>::is_semantic_space(
      const page_item<PAGE_CELL>& cell)
  {
    return (cell.is_pdf_word_space and cell.text_is_suppressed_glyph) or
           (not cell.text_is_suppressed_glyph and
            utils::string::is_space(cell.text));
  }

  inline double page_item_sanitator<PAGE_CELLS>::forward_gap(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs)
  {
    if(lhs.has_text_placement and rhs.has_text_placement)
      {
        const double gap =
          (rhs.text_origin_x - lhs.text_advance_x) * lhs.writing_axis_x +
          (rhs.text_origin_y - lhs.text_advance_y) * lhs.writing_axis_y;

        // Right-to-left scripts are often emitted in logical order under a
        // left-to-right text matrix, each glyph placed before the previous one
        // by negative character spacing or TJ offsets. The gap is then the
        // distance from the next glyph's advance end back to the previous
        // origin.
        const double progression =
          (rhs.text_origin_x - lhs.text_origin_x) * lhs.writing_axis_x +
          (rhs.text_origin_y - lhs.text_origin_y) * lhs.writing_axis_y;
        if(not lhs.left_to_right and not rhs.left_to_right and
           progression < 0.0)
          {
            return (lhs.text_origin_x - rhs.text_advance_x) *
                     lhs.writing_axis_x +
                   (lhs.text_origin_y - rhs.text_advance_y) *
                     lhs.writing_axis_y;
          }
        return gap;
      }

    double ux = lhs.r_x1 - lhs.r_x0;
    double uy = lhs.r_y1 - lhs.r_y0;
    double norm = std::hypot(ux, uy);
    if(norm <= 1.e-9)
      {
        return std::numeric_limits<double>::infinity();
      }
    ux /= norm;
    uy /= norm;

    const bool ltr = lhs.left_to_right;
    if(not ltr)
      {
        ux = -ux;
        uy = -uy;
      }

    const double tail_x = ltr
      ? 0.5 * (lhs.r_x1 + lhs.r_x2)
      : 0.5 * (lhs.r_x0 + lhs.r_x3);
    const double tail_y = ltr
      ? 0.5 * (lhs.r_y1 + lhs.r_y2)
      : 0.5 * (lhs.r_y0 + lhs.r_y3);
    const double head_x = ltr
      ? 0.5 * (rhs.r_x0 + rhs.r_x3)
      : 0.5 * (rhs.r_x1 + rhs.r_x2);
    const double head_y = ltr
      ? 0.5 * (rhs.r_y0 + rhs.r_y3)
      : 0.5 * (rhs.r_y1 + rhs.r_y2);
    return (head_x - tail_x) * ux + (head_y - tail_y) * uy;
  }

  inline bool page_item_sanitator<PAGE_CELLS>::cut_by(
      const page_item<PAGE_CELL>& cell,
      const std::array<double, 4>& box)
  {
    double ux = cell.has_text_placement
      ? cell.writing_axis_x : cell.r_x1 - cell.r_x0;
    double uy = cell.has_text_placement
      ? cell.writing_axis_y : cell.r_y1 - cell.r_y0;
    const double norm = std::hypot(ux, uy);
    if(norm <= 1.e-9)
      {
        return false;
      }
    ux /= norm;
    uy /= norm;

    auto extent = [&](const std::array<std::pair<double, double>, 4>& corners,
                      double& lo, double& hi)
    {
      lo = std::numeric_limits<double>::infinity();
      hi = -std::numeric_limits<double>::infinity();
      for(const auto& corner : corners)
        {
          const double u = corner.first * ux + corner.second * uy;
          lo = std::min(lo, u);
          hi = std::max(hi, u);
        }
    };

    double glyph_lo = 0.0, glyph_hi = 0.0;
    extent({{{cell.r_x0, cell.r_y0}, {cell.r_x1, cell.r_y1},
             {cell.r_x2, cell.r_y2}, {cell.r_x3, cell.r_y3}}},
           glyph_lo, glyph_hi);

    double box_lo = 0.0, box_hi = 0.0;
    extent({{{box[0], box[1]}, {box[2], box[1]},
             {box[2], box[3]}, {box[0], box[3]}}},
           box_lo, box_hi);

    // a box that cannot hold one glyph is not a cell
    if(box_hi - box_lo < cell.nominal_text_height)
      {
        return false;
      }

    const double hidden = std::max(0.0, box_lo - glyph_lo) +
                          std::max(0.0, glyph_hi - box_hi);
    const double scale = std::max({1.e-6,
                                   glyph_hi - glyph_lo,
                                   cell.nominal_text_height});
    return hidden > CLIP_HIDDEN_FRACTION * scale;
  }

  inline bool page_item_sanitator<PAGE_CELLS>::clip_hides(
      const page_item<PAGE_CELL>& cell)
  {
    if(not cell.has_clip_bbox)
      {
        return false;
      }
    return cut_by(cell, {cell.clip_x0, cell.clip_y0,
                         cell.clip_x1, cell.clip_y1});
  }

  inline bool page_item_sanitator<PAGE_CELLS>::clips_differ(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs)
  {
    if(lhs.has_clip_bbox != rhs.has_clip_bbox)
      {
        return true;
      }
    if(not lhs.has_clip_bbox)
      {
        return false;
      }
    return std::abs(lhs.clip_x0 - rhs.clip_x0) > CLIP_BBOX_EPS or
           std::abs(lhs.clip_y0 - rhs.clip_y0) > CLIP_BBOX_EPS or
           std::abs(lhs.clip_x1 - rhs.clip_x1) > CLIP_BBOX_EPS or
           std::abs(lhs.clip_y1 - rhs.clip_y1) > CLIP_BBOX_EPS;
  }

  inline bool page_item_sanitator<PAGE_CELLS>::clip_boundary(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs)
  {
    if(lhs.has_clip_bbox and rhs.has_clip_bbox)
      {
        return clips_differ(lhs, rhs) and
               (clip_hides(lhs) or clip_hides(rhs));
      }
    if(not lhs.has_clip_bbox and not rhs.has_clip_bbox)
      {
        return false;
      }

    // one clip box: the cut glyph and its box, and the glyph without a clip
    const page_item<PAGE_CELL>& clipped = lhs.has_clip_bbox ? lhs : rhs;
    const page_item<PAGE_CELL>& other = lhs.has_clip_bbox ? rhs : lhs;
    if(not clip_hides(clipped))
      {
        return false;
      }
    return cut_by(other, {clipped.clip_x0, clipped.clip_y0,
                          clipped.clip_x1, clipped.clip_y1});
  }

  inline bool page_item_sanitator<PAGE_CELLS>::hidden_by_geometry(
      text_visibility_name visibility)
  {
    return visibility == TEXT_VISIBILITY_CLIPPED_OUT or
           visibility == TEXT_VISIBILITY_OCCLUDED;
  }

  inline text_visibility_name page_item_sanitator<PAGE_CELLS>::contraction_class(
      text_visibility_name visibility)
  {
    return hidden_by_geometry(visibility) ? TEXT_VISIBILITY_PAINTED : visibility;
  }

  inline text_visibility_name page_item_sanitator<PAGE_CELLS>::line_class(
      text_visibility_name visibility)
  {
    return visibility == TEXT_VISIBILITY_CLIPPED_OUT ? TEXT_VISIBILITY_PAINTED : visibility;
  }

  inline std::vector<typename page_item_sanitator<PAGE_CELLS>::line_run>
  page_item_sanitator<PAGE_CELLS>::split_by_visibility(line_run&& run)
  {
    std::vector<line_run> parts;

    bool has_glyph = false;
    bool mixed = false;
    text_visibility_name first = TEXT_VISIBILITY_PAINTED;
    for(const auto& cell : run.cells)
      {
        if(is_semantic_space(cell)) { continue; }
        if(not has_glyph)
          {
            first = contraction_class(cell.visibility);
            has_glyph = true;
          }
        else if(contraction_class(cell.visibility) != first)
          {
            mixed = true;
            break;
          }
      }
    if(not mixed)
      {
        parts.push_back(std::move(run));
        return parts;
      }

    std::vector<text_visibility_name> classes;
    for(auto& cell : run.cells)
      {
        if(is_semantic_space(cell))
          {
            for(auto& part : parts)
              {
                part.cells.push_back(cell);
                part.has_semantic_spaces = true;
              }
            continue;
          }

        const text_visibility_name key = contraction_class(cell.visibility);
        std::size_t index = 0;
        while(index < classes.size() and classes[index] != key) { ++index; }
        if(index == classes.size())
          {
            classes.push_back(key);
            parts.emplace_back();
            parts.back().source_begin = run.source_begin;
            parts.back().source_end = run.source_end;
          }
        parts[index].cells.push_back(std::move(cell));
      }
    return parts;
  }

  inline bool page_item_sanitator<PAGE_CELLS>::word_baselines_compatible(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs)
  {
    if(not lhs.has_text_placement or not rhs.has_text_placement)
      {
        return true;
      }

    const double nx = -lhs.writing_axis_y;
    const double ny = lhs.writing_axis_x;
    const double baseline_offset = std::abs(
      (rhs.text_origin_x - lhs.text_origin_x) * nx +
      (rhs.text_origin_y - lhs.text_origin_y) * ny);
    const double nominal_height = std::max(
      1.e-6,
      std::min(lhs.nominal_text_height, rhs.nominal_text_height));
    if(baseline_offset <= 0.35 * nominal_height)
      {
        return true;
      }

    return is_local_positioned_attachment(lhs, rhs);
  }

  inline bool page_item_sanitator<PAGE_CELLS>::is_local_positioned_attachment(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs)
  {
    if(not lhs.has_text_placement or not rhs.has_text_placement)
      {
        return false;
      }

    const double scale = std::max(cell_advance_length(lhs),
                                  cell_advance_length(rhs));
    if(forward_gap(lhs, rhs) > 0.10 * scale)
      {
        return false;
      }

    const double nx = -lhs.writing_axis_y;
    const double ny = lhs.writing_axis_x;
    const double transverse_offset = std::abs(
      (rhs.text_origin_x - lhs.text_origin_x) * nx +
      (rhs.text_origin_y - lhs.text_origin_y) * ny);
    const double nominal_height = std::max(
      1.e-6,
      std::max(lhs.nominal_text_height, rhs.nominal_text_height));
    return transverse_offset <= 2.0 * nominal_height and
           (has_math_positioning_semantics(lhs) or
            has_math_positioning_semantics(rhs));
  }

  inline bool page_item_sanitator<PAGE_CELLS>::has_math_positioning_semantics(
      const page_item<PAGE_CELL>& cell)
  {
    const std::string font = utils::string::to_lower(cell.font_name);
    for(const char* token : {"cmmi", "cmsy", "cmex", "cmr", "cmbx",
                             "msam", "msbm", "math", "symbol", "mtextra"})
      {
        if(font.find(token) != std::string::npos)
          {
            return true;
          }
      }

    for(const char* symbol : {"∑", "∏", "∫", "√", "∞", "∈",
                              "∉", "≠", "≤", "≥", "⊂", "⊃",
                              "⊆", "⊇", "⊥", "∪", "∩", "⎛",
                              "⎜", "⎝", "⎞", "⎟", "⎠", "⎡",
                              "⎢", "⎣", "⎤", "⎥", "⎦"})
      {
        if(cell.text.find(symbol) != std::string::npos)
          {
            return true;
          }
      }
    return false;
  }

  inline double page_item_sanitator<PAGE_CELLS>::facing_edge_overlap(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs)
  {
    double ux = lhs.r_x1 - lhs.r_x0;
    double uy = lhs.r_y1 - lhs.r_y0;
    const double norm = std::hypot(ux, uy);
    if(norm <= 1.e-9)
      {
        return 0.0;
      }
    ux /= norm;
    uy /= norm;
    if(not lhs.left_to_right)
      {
        ux = -ux;
        uy = -uy;
      }

    // Project the first character's trailing edge and the second character's
    // leading edge onto the axis normal to the writing direction. Their
    // intervals must overlap for the cells to be on the same text line. This
    // formulation is invariant under arbitrary page/text rotation.
    const double nx = -uy;
    const double ny = ux;
    const bool ltr = lhs.left_to_right;
    const double lhs_0 = ltr
      ? lhs.r_x1 * nx + lhs.r_y1 * ny
      : lhs.r_x0 * nx + lhs.r_y0 * ny;
    const double lhs_1 = ltr
      ? lhs.r_x2 * nx + lhs.r_y2 * ny
      : lhs.r_x3 * nx + lhs.r_y3 * ny;
    const double rhs_0 = ltr
      ? rhs.r_x0 * nx + rhs.r_y0 * ny
      : rhs.r_x1 * nx + rhs.r_y1 * ny;
    const double rhs_1 = ltr
      ? rhs.r_x3 * nx + rhs.r_y3 * ny
      : rhs.r_x2 * nx + rhs.r_y2 * ny;

    const double lhs_min = std::min(lhs_0, lhs_1);
    const double lhs_max = std::max(lhs_0, lhs_1);
    const double rhs_min = std::min(rhs_0, rhs_1);
    const double rhs_max = std::max(rhs_0, rhs_1);
    return std::min(lhs_max, rhs_max) - std::max(lhs_min, rhs_min);
  }

  inline bool page_item_sanitator<PAGE_CELLS>::continues_line(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs)
  {
    if(clip_boundary(lhs, rhs))
      {
        return false;
      }

    double lux = lhs.has_text_placement
      ? lhs.writing_axis_x : lhs.r_x1 - lhs.r_x0;
    double luy = lhs.has_text_placement
      ? lhs.writing_axis_y : lhs.r_y1 - lhs.r_y0;
    double rux = rhs.has_text_placement
      ? rhs.writing_axis_x : rhs.r_x1 - rhs.r_x0;
    double ruy = rhs.has_text_placement
      ? rhs.writing_axis_y : rhs.r_y1 - rhs.r_y0;
    const double ln = std::hypot(lux, luy);
    const double rn = std::hypot(rux, ruy);
    if(ln <= 1.e-9 or rn <= 1.e-9)
      {
        return false;
      }
    lux /= ln; luy /= ln;
    rux /= rn; ruy /= rn;
    if(lux * rux + luy * ruy < 0.985)
      {
        return false;
      }

    // A very large same-baseline cursor jump is a column/block boundary, not
    // a line continuation. Character advances are local placement scales and
    // cannot be inflated by tall ink or a malformed font space metric.
    const double layout_scale = std::max(cell_advance_length(lhs),
                                         cell_advance_length(rhs));
    const double gap = forward_gap(lhs, rhs);
    if(facing_edge_overlap(lhs, rhs) <= 1.e-6 and
       not is_local_positioned_attachment(lhs, rhs))
      {
        return false;
      }
    return -layout_scale <= gap and gap <= 4.0 * layout_scale;
  }

  inline std::vector<typename page_item_sanitator<PAGE_CELLS>::line_run>
  page_item_sanitator<PAGE_CELLS>::collect_line_runs(
      page_item<PAGE_CELLS>& cells, bool split_overprints)
  {
    auto restarts_at_same_glyph = [](const auto& lhs, const auto& rhs) {
      if(lhs.instr_count == rhs.instr_count or lhs.text != rhs.text or
         lhs.font_name != rhs.font_name or not lhs.has_text_placement or not rhs.has_text_placement)
        {
          return false;
        }
      const double advance = std::min(cell_advance_length(lhs), cell_advance_length(rhs));
      const double offset = std::hypot(lhs.text_origin_x - rhs.text_origin_x,
                                       lhs.text_origin_y - rhs.text_origin_y);
      return offset < std::min(0.5, 0.5 * advance);
    };
    // Word paints a right-to-left line as
    // runs whose glyphs go left to right, the runs following each other right
    // to left. A glyph that jumps back past the left end of such a run starts
    // the next run; touching right-to-left runs are joined below.
    auto is_horizontal = [](const page_item<PAGE_CELL>& c) {
      return c.has_text_placement and c.writing_axis_x > 0.999;
    };
    auto starts_leftward_run = [&](const line_run& run,
                                   const page_item<PAGE_CELL>& prev,
                                   const page_item<PAGE_CELL>& next) {
      if(prev.left_to_right or next.left_to_right or
         not is_horizontal(prev) or not is_horizontal(next))
        {
          return false;
        }
      const page_item<PAGE_CELL>* before = nullptr;
      double run_left = std::numeric_limits<double>::infinity();
      bool seen_prev = false;
      for(auto itr = run.cells.rbegin(); itr != run.cells.rend(); ++itr)
        {
          if(is_semantic_space(*itr)) { continue; }
          run_left = std::min(run_left, itr->text_origin_x);
          if(not seen_prev) { seen_prev = true; continue; }
          if(before == nullptr) { before = &*itr; }
        }
      if(before == nullptr or prev.text_origin_x <= before->text_origin_x)
        {
          return false; // the run is not painted left to right
        }
      const double advance = std::max(1.e-6, cell_advance_length(next));
      return next.text_origin_x < prev.text_origin_x and
             next.text_advance_x <= run_left + 0.5 * advance;
    };

    std::vector<line_run> runs;
    for(std::size_t i = 0; i < cells.size(); ++i)
      {
        auto& cell = cells[i];
        if(not cell.active or cell.omit_from_text_runs or cell.text.empty())
          {
            continue;
          }

        if(runs.empty())
          {
            runs.emplace_back();
            runs.back().source_begin = i;
          }

        // Explicit spaces are semantic boundary markers. Some PDFs give them
        // a zero-sized quad, so they neither start a line nor participate in
        // the facing-edge geometry test.
        if(is_semantic_space(cell))
          {
            runs.back().has_semantic_spaces = true;
            runs.back().cells.push_back(cell);
            runs.back().source_end = i + 1;
            continue;
          }

        const page_item<PAGE_CELL>* previous_visible = nullptr;
        for(auto itr = runs.back().cells.rbegin();
            itr != runs.back().cells.rend(); ++itr)
          {
            if(not is_semantic_space(*itr))
              {
                previous_visible = &*itr;
                break;
              }
          }
        if(previous_visible != nullptr and
           (not continues_line(*previous_visible, cell) or
            starts_leftward_run(runs.back(), *previous_visible, cell) or
            (split_overprints and restarts_at_same_glyph(*previous_visible, cell))))
          {
            std::size_t source_begin = i;
            // A leading space in the same drawing instruction as the new
            // run belongs to that copy when projecting back to glyphs.
            if(split_overprints)
              {
                const auto& previous = runs.back();
                while(source_begin > previous.source_begin and
                      cells[source_begin - 1].instr_count == cell.instr_count and
                      is_semantic_space(cells[source_begin - 1]))
                  {
                    --source_begin;
                  }
                runs.back().source_end = source_begin;
              }
            runs.emplace_back();
            runs.back().source_begin = source_begin;
          }
        runs.back().cells.push_back(cell);
        runs.back().source_end = i + 1;
      }

    if(split_overprints) { return runs; }

    struct extent { int kind; double left, right, base, height, advance; };
    auto measure = [&](const line_run& run) {
      extent e{0, std::numeric_limits<double>::infinity(),
               -std::numeric_limits<double>::infinity(), 0.0, 0.0, 0.0};
      std::size_t n = 0, rtl = 0, strong = 0;
      for(const auto& c : run.cells)
        {
          if(is_semantic_space(c)) { continue; }
          if(not is_horizontal(c)) { e.kind = 0; return e; }
          ++n;
          if(not c.left_to_right) { ++rtl; }
          for(unsigned char ch : c.text)
            {
              if(ch >= 0x80 or std::isalpha(ch)) { if(c.left_to_right) { ++strong; } break; }
            }
          e.left = std::min(e.left, c.text_origin_x);
          e.right = std::max(e.right, c.text_advance_x);
          e.base += c.text_origin_y;
          e.height = std::max(e.height, c.nominal_text_height);
          e.advance += cell_advance_length(c);
        }
      if(n == 0) { return e; }
      e.base /= n;
      e.advance /= n;
      if(2 * rtl > n) { e.kind = 1; }
      else if(rtl == 0 and strong == 0) { e.kind = 2; }
      return e;
    };
    std::vector<bool> merged_flag(runs.size(), false);
    bool joined = true;
    while(joined)
      {
        joined = false;
        std::vector<extent> ext;
        ext.reserve(runs.size());
        for(const auto& run : runs) { ext.push_back(measure(run)); }
        for(std::size_t a = 0; a < runs.size() and not joined; ++a)
          {
            if(ext[a].kind == 0) { continue; }
            for(std::size_t b = 0; b < runs.size(); ++b)
              {
                if(a == b or ext[b].kind == 0 or
                   (ext[a].kind != 1 and ext[b].kind != 1))
                  {
                    continue;
                  }
                // the baselines must agree within a tenth of the smaller
                // text height, so a small label next to large text stays apart
                const double h = std::min(ext[a].height, ext[b].height);
                const double adv = std::min(ext[a].advance, ext[b].advance);
                const double gap = ext[a].left - ext[b].right;
                // consecutive runs: the same gap bounds as continues_line();
                // runs painted apart: only when they touch
                const bool consecutive = (b == a + 1);
                const bool near = consecutive
                  ? (-adv <= gap and gap <= 4.0 * adv)
                  : (std::abs(gap) <= 0.5 * adv);
                if(h <= 0.0 or std::abs(ext[a].base - ext[b].base) > 0.1 * h or
                   not near)
                  {
                    continue;
                  }
                // run b ends where run a starts: b is the left part. Spaces
                // that end run b but are painted left of it go first.
                line_run merged;
                std::vector<page_item<PAGE_CELL>> left_cells = runs[b].cells;
                std::vector<page_item<PAGE_CELL>> moved;
                while(not left_cells.empty() and is_semantic_space(left_cells.back()) and
                      left_cells.back().has_text_placement and
                      left_cells.back().text_origin_x < ext[b].left)
                  {
                    moved.insert(moved.begin(), left_cells.back());
                    left_cells.pop_back();
                  }
                merged.cells = moved;
                merged.cells.insert(merged.cells.end(), left_cells.begin(), left_cells.end());
                merged.cells.insert(merged.cells.end(), runs[a].cells.begin(),
                                    runs[a].cells.end());
                merged.has_semantic_spaces =
                  runs[a].has_semantic_spaces or runs[b].has_semantic_spaces;
                merged.source_begin = std::min(runs[a].source_begin, runs[b].source_begin);
                merged.source_end = std::max(runs[a].source_end, runs[b].source_end);
                const std::size_t keep = std::min(a, b), drop = std::max(a, b);
                runs[keep] = std::move(merged);
                runs.erase(runs.begin() + drop);
                merged_flag[keep] = true;
                merged_flag.erase(merged_flag.begin() + drop);
                joined = true;
                break;
              }
          }
      }
    // A joined line goes in visual order, left to right on the page: cut it
    // into pieces that are painted left to right, keep the paint order inside
    // each piece, and sort the pieces by their left end.
    for(std::size_t r = 0; r < runs.size(); ++r)
      {
        if(not merged_flag[r]) { continue; }
        auto& run_cells = runs[r].cells;
        std::vector<std::vector<page_item<PAGE_CELL>>> pieces;
        std::vector<double> piece_left;
        bool has_last = false;
        double last_origin = 0.0, last_end = 0.0, last_advance = 0.0;
        for(const auto& c : run_cells)
          {
            // a new piece starts where the paint order jumps back, or jumps
            // forward over a gap that another glyph may fill later
            const double advance = std::max(last_advance, cell_advance_length(c));
            const bool jump = has_last and c.has_text_placement and
              (c.text_origin_x < last_origin - 0.5 * last_advance or
               c.text_origin_x > last_end + 0.1 * advance);
            if(pieces.empty() or jump)
              {
                pieces.emplace_back();
                piece_left.push_back(std::numeric_limits<double>::infinity());
              }
            pieces.back().push_back(c);
            if(c.has_text_placement)
              {
                piece_left.back() = std::min(piece_left.back(), c.text_origin_x);
                has_last = true;
                last_origin = c.text_origin_x;
                last_end = c.text_advance_x;
                last_advance = std::max(1.e-6, cell_advance_length(c));
              }
          }
        std::vector<std::size_t> order(pieces.size());
        for(std::size_t k = 0; k < order.size(); ++k) { order[k] = k; }
        std::stable_sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) {
          return piece_left[x] < piece_left[y];
        });
        std::vector<page_item<PAGE_CELL>> sorted;
        sorted.reserve(run_cells.size());
        for(std::size_t k : order)
          {
            sorted.insert(sorted.end(), pieces[k].begin(), pieces[k].end());
          }
        run_cells = std::move(sorted);
      }
    return runs;
  }

  inline double page_item_sanitator<PAGE_CELLS>::advance_gap(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs)
  {
    const double scale = 0.5 * (cell_advance_length(lhs) +
                                cell_advance_length(rhs));
    return std::max(0.0, forward_gap(lhs, rhs)) / std::max(1.e-6, scale);
  }

  inline double page_item_sanitator<PAGE_CELLS>::infer_spaced_word_gap(
      const line_run& run)
  {
    // The unmarked gaps between the space glyphs, letters only: a gap next
    // to a leader dot is a word gap whatever its size.
    std::vector<double> letter_gaps;
    const page_item<PAGE_CELL>* previous = nullptr;
    for(const auto& cell : run.cells)
      {
        if(is_semantic_space(cell))
          {
            previous = nullptr;
            continue;
          }
        if(previous != nullptr and previous->text != "." and cell.text != "." and
           not clip_boundary(*previous, cell))
          {
            const double gap = advance_gap(*previous, cell);
            if(gap <= spaced_word_gap_advances_max)
              {
                letter_gaps.push_back(gap);
              }
          }
        previous = &cell;
      }

    if(letter_gaps.size() < 3)
      {
        return spaced_word_gap_advances;
      }
    auto median = letter_gaps.begin() + letter_gaps.size() / 2;
    std::nth_element(letter_gaps.begin(), median, letter_gaps.end());
    return std::min(spaced_word_gap_advances_max,
                    std::max(spaced_word_gap_advances, 1.5 * (*median) + 0.20));
  }

  inline double page_item_sanitator<PAGE_CELLS>::em_gap(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs)
  {
    double em = 0.5 * (lhs.nominal_text_height + rhs.nominal_text_height);
    if(not std::isfinite(em) or em <= 1.e-6)
      {
        // Legacy or synthetic cells without placement metadata: the glyph
        // box is about one em tall.
        em = std::max(1.e-6, 0.5 * (cell_height(lhs) + cell_height(rhs)));
      }
    return std::max(0.0, forward_gap(lhs, rhs)) / em;
  }

  inline bool page_item_sanitator<PAGE_CELLS>::touches_cjk(
      const page_item<PAGE_CELL>& lhs,
      const page_item<PAGE_CELL>& rhs)
  {
    auto edge_is_cjk = [](const std::string& text, bool last) -> bool
    {
      if(text.empty() or not utf8::is_valid(text.begin(), text.end()))
        {
          return false;
        }
      std::vector<uint32_t> code_points;
      utf8::utf8to32(text.begin(), text.end(),
                     std::back_inserter(code_points));
      if(code_points.empty())
        {
          return false;
        }
      return utils::string::is_cjk_char(last ? code_points.back()
                                             : code_points.front());
    };
    return edge_is_cjk(lhs.text, true) or edge_is_cjk(rhs.text, false);
  }

  inline double page_item_sanitator<PAGE_CELLS>::constant_char_spacing_em(
      const line_run& run, std::size_t expected_gaps)
  {
    const page_item<PAGE_CELL>* previous = nullptr;
    double char_spacing = 0.0;
    double tracking = 0.0;
    std::size_t gaps = 0;

    for(const auto& cell : run.cells)
      {
        if(is_semantic_space(cell) or not cell.has_text_placement)
          {
            return 0.0;
          }
        if(previous == nullptr)
          {
            char_spacing = cell.text_char_spacing;
            if(char_spacing <= 0.0)
              {
                return 0.0;
              }
          }
        else
          {
            const double em = std::max(
              1.e-6, 0.5 * (previous->nominal_text_height +
                            cell.nominal_text_height));
            const double gap = std::max(0.0, forward_gap(*previous, cell));
            if(not touches_cjk(*previous, cell) or
               clip_boundary(*previous, cell) or
               not word_baselines_compatible(*previous, cell) or
               std::abs(cell.text_char_spacing - char_spacing) > 0.01 * em or
               std::abs(gap - char_spacing) > 0.02 * em)
              {
                return 0.0;
              }
            tracking = std::max(tracking, gap / em);
            ++gaps;
          }
        previous = &cell;
      }

    return gaps == expected_gaps ? std::min(0.5, tracking) : 0.0;
  }

  inline typename page_item_sanitator<PAGE_CELLS>::unspaced_gap_profile
  page_item_sanitator<PAGE_CELLS>::infer_unspaced_gap_profile(
      const line_run& run)
  {
    unspaced_gap_profile profile;
    std::vector<double> gaps;
    std::size_t seams = 0;
    std::size_t cjk_seams = 0;
    const page_item<PAGE_CELL>* previous = nullptr;

    for(const auto& cell : run.cells)
      {
        if(is_semantic_space(cell))
          {
            previous = nullptr;
            continue;
          }
        if(previous != nullptr and not clip_boundary(*previous, cell))
          {
            ++seams;
            if(touches_cjk(*previous, cell))
              {
                ++cjk_seams;
              }
            // Off-baseline components are placed, not spaced; they say
            // nothing about the tracking of the line.
            if(word_baselines_compatible(*previous, cell))
              {
                gaps.push_back(em_gap(*previous, cell));
              }
          }
        previous = &cell;
      }

    if(gaps.size() < 4)
      {
        // Too few gaps to infer the tracking from them, but a short CJK run
        // can still say what its tracking is: `0.175 Tc (股本重組) Tj` is
        // one word (#483). That holds only when one character spacing (Tc)
        // is in force over the whole run and every gap is it, give or take a
        // pair kern of 0.02 em, and touches a CJK character. Tools that
        // place each pair of glyphs with its own Tc and a Td use Tc for word
        // gaps as well, positioned mathematics uses it to leave room for
        // what is set between two glyphs (`(` and `)`), and a wider TJ
        // adjustment or a new text position makes a gap something other
        // than Tc.
        profile.tracking = constant_char_spacing_em(run, gaps.size());
        return profile;
      }
    std::sort(gaps.begin(), gaps.end());
    auto median_of = [](const std::vector<double>& sorted) -> double
    {
      const std::size_t half = sorted.size() / 2;
      return sorted.size() % 2 == 1
        ? sorted[half]
        : 0.5 * (sorted[half - 1] + sorted[half]);
    };

    if(2 * cjk_seams > seams)
      {
        profile.tracking = std::min(0.5, median_of(gaps));
        return profile;
      }

    const std::size_t zeros = static_cast<std::size_t>(std::count_if(
      gaps.begin(), gaps.end(), [](double gap) { return gap < 0.01; }));
    const double low_quantile = gaps[gaps.size() / 5];
    if(10 * zeros < gaps.size() and
       low_quantile > 0.03 and low_quantile <= 0.2)
      {
        profile.tracking = low_quantile;
        return profile;
      }

    // Tightly justified lines in condensed faces have word gaps of 0.14 to
    // 0.16 em, and pair kerning between the space and a capital `V`, `W`,
    // `A` or a `w` takes up to 0.05 em off some of them (`undVerteilung`,
    // `tut:Wir` in newspaper-00.pdf). The other word gaps of the line show
    // where its word spacing sits.
    std::vector<double> word_gaps;
    for(double gap : gaps)
      {
        if(gap > unspaced_word_gap_em)
          {
            word_gaps.push_back(gap);
          }
      }
    if(word_gaps.size() >= 2)
      {
        profile.word_gap = std::min(
          unspaced_word_gap_em,
          std::max(unspaced_word_gap_floor_em,
                   tight_line_word_gap_fraction * median_of(word_gaps)));
      }
    return profile;
  }

  inline void page_item_sanitator<PAGE_CELLS>::append_cell(
      page_item<PAGE_CELL>& aggregate,
      const page_item<PAGE_CELL>& next,
      bool insert_space,
      text_prefixes& prefixes)
  {
    // Right-to-left text is prepended when the stream paints it in visual
    // order. A stream in logical order places each cell before the text
    // gathered so far along the bbox axis; overlapping cells such as
    // combining marks keep the visual-order default.
    double rx = aggregate.r_x1 - aggregate.r_x0;
    double ry = aggregate.r_y1 - aggregate.r_y0;
    const double rn = std::hypot(rx, ry);
    bool logical_order = false;
    if(rn > 1.e-9)
      {
        rx /= rn;
        ry /= rn;
        auto extent = [rx, ry](const page_item<PAGE_CELL>& cell)
        {
          const std::array<double, 4> u = {{
            cell.r_x0 * rx + cell.r_y0 * ry, cell.r_x1 * rx + cell.r_y1 * ry,
            cell.r_x2 * rx + cell.r_y2 * ry, cell.r_x3 * rx + cell.r_y3 * ry}};
          return std::make_pair(*std::min_element(u.begin(), u.end()),
                                *std::max_element(u.begin(), u.end()));
        };
        const auto a = extent(aggregate);
        const auto n = extent(next);
        const double eps = 0.25 * std::max(1.e-6, n.second - n.first);
        logical_order = n.first < a.first - eps and n.second < a.second - eps;
      }

    const bool ltr = aggregate.left_to_right and next.left_to_right;
    if(ltr or logical_order)
      {
        if(insert_space) { aggregate.text.push_back(' '); }
        aggregate.text += next.text;
      }
    else
      {
        // Copying the accumulated text on every prepend is quadratic for
        // a long right-to-left word or line. Resolve the prefixes once.
        prefixes.emplace_back(next.text, insert_space);
      }
    if(not ltr)
      {
        aggregate.left_to_right = false;
      }

    // A word or line keeps the clip box all its glyphs share. Glyphs under
    // different clips only join when none is cut, and then no single box
    // describes the aggregate.
    if(aggregate.has_clip_bbox and clips_differ(aggregate, next))
      {
        aggregate.has_clip_bbox = false;
      }

    // Clipped-out and occluded glyphs contract with painted ones (see
    // contraction_class): a word cut by its clip or by a later opaque paint
    // leaves ink where its painted glyphs are, so it is hidden only when none
    // of its glyphs is painted.
    if(hidden_by_geometry(aggregate.visibility) and
       next.visibility == TEXT_VISIBILITY_PAINTED)
      {
        aggregate.visibility = TEXT_VISIBILITY_PAINTED;
      }

    // Compute the maximum bbox in the text's own coordinate frame. Merely
    // retaining the first leading edge and the last trailing edge produces a
    // sloped top/bottom whenever intermediate glyphs have a larger ascent or
    // descent. Projecting every corner onto the writing and normal axes gives
    // the smallest rotation-aligned rectangle that encloses both bboxes.
    double ux = aggregate.r_x1 - aggregate.r_x0;
    double uy = aggregate.r_y1 - aggregate.r_y0;
    const double norm = std::hypot(ux, uy);
    if(norm <= 1.e-9)
      {
        ux = next.r_x1 - next.r_x0;
        uy = next.r_y1 - next.r_y0;
      }
    const double adjusted_norm = std::hypot(ux, uy);
    if(adjusted_norm <= 1.e-9)
      {
        return;
      }
    ux /= adjusted_norm;
    uy /= adjusted_norm;
    const double nx = -uy;
    const double ny = ux;

    const std::array<std::pair<double, double>, 8> points = {{
      {aggregate.r_x0, aggregate.r_y0},
      {aggregate.r_x1, aggregate.r_y1},
      {aggregate.r_x2, aggregate.r_y2},
      {aggregate.r_x3, aggregate.r_y3},
      {next.r_x0, next.r_y0},
      {next.r_x1, next.r_y1},
      {next.r_x2, next.r_y2},
      {next.r_x3, next.r_y3}
    }};

    double u_min = std::numeric_limits<double>::infinity();
    double u_max = -std::numeric_limits<double>::infinity();
    double n_min = std::numeric_limits<double>::infinity();
    double n_max = -std::numeric_limits<double>::infinity();
    for(const auto& point : points)
      {
        const double u = point.first * ux + point.second * uy;
        const double n = point.first * nx + point.second * ny;
        u_min = std::min(u_min, u);
        u_max = std::max(u_max, u);
        n_min = std::min(n_min, n);
        n_max = std::max(n_max, n);
      }

    aggregate.r_x0 = u_min * ux + n_min * nx;
    aggregate.r_y0 = u_min * uy + n_min * ny;
    aggregate.r_x1 = u_max * ux + n_min * nx;
    aggregate.r_y1 = u_max * uy + n_min * ny;
    aggregate.r_x2 = u_max * ux + n_max * nx;
    aggregate.r_y2 = u_max * uy + n_max * ny;
    aggregate.r_x3 = u_min * ux + n_max * nx;
    aggregate.r_y3 = u_min * uy + n_max * ny;

    aggregate.x0 = std::min({aggregate.r_x0, aggregate.r_x1,
                             aggregate.r_x2, aggregate.r_x3});
    aggregate.y0 = std::min({aggregate.r_y0, aggregate.r_y1,
                             aggregate.r_y2, aggregate.r_y3});
    aggregate.x1 = std::max({aggregate.r_x0, aggregate.r_x1,
                             aggregate.r_x2, aggregate.r_x3});
    aggregate.y1 = std::max({aggregate.r_y0, aggregate.r_y1,
                             aggregate.r_y2, aggregate.r_y3});
    aggregate.text_is_suppressed_glyph =
      aggregate.text_is_suppressed_glyph and next.text_is_suppressed_glyph;
  }

  inline void page_item_sanitator<PAGE_CELLS>::finish_text(
      page_item<PAGE_CELL>& aggregate, text_prefixes& prefixes)
  {
    if(prefixes.empty()) { return; }

    // The prepended cells are joined in reverse visual order, which is the
    // logical order of right-to-left text. A number inside right-to-left
    // text is still written left to right, so every run of digit cells,
    // with single separators between them, goes back to visual order.
    text_prefixes parts(prefixes.rbegin(), prefixes.rend());
    parts.emplace_back(aggregate.text, false);

    enum class part_kind { other, digits, separator };
    std::vector<part_kind> kinds;
    kinds.reserve(parts.size());
    for(const auto& [text, space] : parts)
      {
        std::vector<uint32_t> code_points;
        if(not text.empty() and utf8::is_valid(text.begin(), text.end()))
          {
            utf8::utf8to32(text.begin(), text.end(),
                           std::back_inserter(code_points));
          }
        part_kind kind = code_points.empty() ? part_kind::other
                                             : part_kind::digits;
        if(code_points.size() == 1 and
           utils::string::is_number_separator_char(code_points.front()))
          {
            kind = part_kind::separator;
          }
        for(uint32_t code_point : code_points)
          {
            if(kind == part_kind::digits and
               not utils::string::is_digit_char(code_point))
              {
                kind = part_kind::other;
              }
          }
        kinds.push_back(kind);
      }

    for(std::size_t begin = 0; begin < parts.size();)
      {
        if(kinds[begin] != part_kind::digits)
          {
            ++begin;
            continue;
          }
        std::size_t end = begin + 1;
        while(end < parts.size() and not parts[end - 1].second)
          {
            if(kinds[end] == part_kind::digits)
              {
                ++end;
              }
            else if(kinds[end] == part_kind::separator and
                    end + 1 < parts.size() and not parts[end].second and
                    kinds[end + 1] == part_kind::digits)
              {
                end += 2;
              }
            else
              {
                break;
              }
          }
        if(end - begin > 1)
          {
            const bool trailing_space = parts[end - 1].second;
            std::reverse(parts.begin() + begin, parts.begin() + end);
            for(std::size_t i = begin; i < end; ++i)
              {
                parts[i].second = false;
              }
            parts[end - 1].second = trailing_space;
          }
        begin = end;
      }

    std::size_t size = 0;
    for(const auto& [text, space] : parts) { size += text.size() + space; }
    std::string combined;
    combined.reserve(size);
    for(const auto& [text, space] : parts)
      {
        combined.append(text);
        if(space) { combined.push_back(' '); }
      }
    aggregate.text = std::move(combined);
    prefixes.clear();
  }

  inline typename page_item_sanitator<PAGE_CELLS>::contraction_result
  page_item_sanitator<PAGE_CELLS>::contract(page_item<PAGE_CELLS>& cells,
                                          bool split_overprints)
  {
    contraction_result result;
    const bool split_visibility = not split_overprints;
    for(auto& collected : collect_line_runs(cells, split_overprints))
      {
        std::vector<line_run> parts;
        if(split_visibility) { parts = split_by_visibility(std::move(collected)); }
        else                 { parts.push_back(std::move(collected)); }

        for(auto& run : parts)
          {
            // Explicit PDF spaces remain authoritative boundaries, and the
            // unmarked gaps between them are judged in character advances,
            // above a threshold that rises with the line's letter spacing. A
            // run without any space glyph is judged in em, above its own letter
            // spacing: the advance unit shrinks a word gap next to a wide glyph
            // (`m`, `W`) below any fixed cap while a kern next to narrow glyphs
            // rises above it, so no threshold in that unit separates the two.
            const unspaced_gap_profile profile = run.has_semantic_spaces
              ? unspaced_gap_profile{}
              : infer_unspaced_gap_profile(run);
            const double spaced_word_gap = run.has_semantic_spaces
              ? infer_spaced_word_gap(run)
              : spaced_word_gap_advances;
            std::vector<page_item<PAGE_CELL>> words;
            text_prefixes prefixes;
            page_item<PAGE_CELL>* previous_visible = nullptr;
            bool explicit_boundary = false;

            for(std::size_t index = 0; index < run.cells.size(); ++index)
              {
                auto& cell = run.cells[index];
                if(is_semantic_space(cell))
                  {
                    explicit_boundary = true;
                    continue;
                  }

                bool starts_word = words.empty() or explicit_boundary;
                // TOC leaders may omit the boundary before their first dot while
                // explicitly spacing every subsequent dot. Keep that first dot
                // with the leader instead of attaching it to the heading.
                if(not starts_word and cell.text == "." and
                   index + 4 < run.cells.size() and
                   is_semantic_space(run.cells[index + 1]) and
                   run.cells[index + 2].text == "." and
                   is_semantic_space(run.cells[index + 3]) and
                   run.cells[index + 4].text == "." and
                   previous_visible != nullptr and previous_visible->text != ".")
                  {
                    starts_word = true;
                  }
                if(not starts_word and previous_visible != nullptr)
                  {
                    if(clip_boundary(*previous_visible, cell) or
                       not word_baselines_compatible(*previous_visible, cell))
                      {
                        starts_word = true;
                      }
                    else if(run.has_semantic_spaces)
                      {
                        starts_word = advance_gap(*previous_visible, cell) >
                                      spaced_word_gap;
                      }
                    else
                      {
                        starts_word =
                          em_gap(*previous_visible, cell) - profile.tracking >
                          profile.word_gap;
                      }
                  }

                if(starts_word)
                  {
                    if(not words.empty()) { finish_text(words.back(), prefixes); }
                    words.push_back(cell);
                  }
                else
                  {
                    append_cell(words.back(), cell, false, prefixes);
                  }
                previous_visible = &cell;
                explicit_boundary = false;
              }

            if(words.empty())
              {
                continue;
              }

            finish_text(words.back(), prefixes);
            for(auto& word : words)
              {
                if(not word.text.empty()) { result.words.push_back(word); }
              }

            // The words of a run form one line per line class (see
            // line_class()), in the order the classes first occur: a word
            // that a later opaque paint hides entirely leaves the visible
            // line around it whole.
            std::vector<std::vector<std::size_t>> line_words(1);
            std::vector<text_visibility_name> line_classes(1, line_class(words.front().visibility));
            for(std::size_t i = 0; i < words.size(); ++i)
              {
                std::size_t index = 0;
                if(split_visibility)
                  {
                    const text_visibility_name key = line_class(words[i].visibility);
                    while(index < line_classes.size() and line_classes[index] != key) { ++index; }
                    if(index == line_classes.size())
                      {
                        line_classes.push_back(key);
                        line_words.emplace_back();
                      }
                  }
                line_words[index].push_back(i);
              }

            for(const auto& members : line_words)
              {
                page_item<PAGE_CELL> line = words[members.front()];
                for(std::size_t k = 1; k < members.size(); ++k)
                  {
                    const auto& word = words[members[k]];
                    const bool insert_space =
                      not line.text.empty() and not word.text.empty();
                    append_cell(line, word, insert_space, prefixes);
                  }
                finish_text(line, prefixes);
                if(not line.text.empty())
                  {
                    result.lines.push_back(line);
                    if(split_overprints)
                      {
                        result.line_sources.emplace_back(run.source_begin, run.source_end);
                      }
                  }
              }
          }
      }
    return result;
  }

  inline page_item<PAGE_CELLS>
  page_item_sanitator<PAGE_CELLS>::create_word_cells(
      page_item<PAGE_CELLS>& cells,
      const decode_config& config)
  {
    page_item<PAGE_CELLS> words = contract(cells).words;
    if(config.do_remove_duplicate_cells)
      {
        remove_overlapping_text_cells(words, 0.5);
      }
    return words;
  }

  inline page_item<PAGE_CELLS>
  page_item_sanitator<PAGE_CELLS>::create_line_cells(
      page_item<PAGE_CELLS>& cells,
      const decode_config& config)
  {
    page_item<PAGE_CELLS> lines = contract(cells).lines;
    if(config.do_remove_duplicate_cells)
      {
        remove_overlapping_text_cells(lines, 0.5);
      }
    return lines;
  }

  inline void page_item_sanitator<PAGE_CELLS>::sanitize_bbox(
      page_item<PAGE_CELLS>& cells,
      double horizontal_cell_tolerance,
      bool enforce_same_font,
      double space_width_factor_for_merge,
      double space_width_factor_for_merge_with_space,
      bool block_spaces)
  {
    (void)horizontal_cell_tolerance;
    (void)enforce_same_font;
    (void)space_width_factor_for_merge;
    (void)space_width_factor_for_merge_with_space;
    contraction_result contracted = contract(cells);
    cells = block_spaces ? contracted.words : contracted.lines;
  }

  inline nlohmann::json page_item_sanitator<PAGE_CELLS>::to_records(
      page_item<PAGE_CELLS>& cells)
  {
    nlohmann::json result = nlohmann::json::array({});
    int order = 0;
    for(auto& cell : cells)
      {
        if(not cell.active) { continue; }
        nlohmann::json item;
        item["index"] = order++;
        item["rect"] = {{"r_x0", cell.r_x0}, {"r_y0", cell.r_y0},
                        {"r_x1", cell.r_x1}, {"r_y1", cell.r_y1},
                        {"r_x2", cell.r_x2}, {"r_y2", cell.r_y2},
                        {"r_x3", cell.r_x3}, {"r_y3", cell.r_y3}};
        item["text"] = cell.text;
        item["orig"] = cell.text;
        item["font_key"] = cell.font_key;
        item["font_name"] = cell.font_name;
        item["rendering_mode"] = cell.rendering_mode;
        item["widget"] = cell.widget;
        item["left_to_right"] = cell.left_to_right;
        result.push_back(std::move(item));
      }
    return result;
  }

  inline void page_item_sanitator<PAGE_CELLS>::remove_adjacent_cells(
      page_item<PAGE_CELLS>& cells,
      double eps)
  {
    for(std::size_t i = 1; i < cells.size(); ++i)
      {
        auto& lhs = cells[i - 1];
        auto& rhs = cells[i];
        if(lhs.active and rhs.active and lhs.font_name == rhs.font_name and
           lhs.text == rhs.text and
           utils::values::distance(lhs.r_x0, lhs.r_y0, rhs.r_x0, rhs.r_y0) < eps and
           utils::values::distance(lhs.r_x1, lhs.r_y1, rhs.r_x1, rhs.r_y1) < eps and
           utils::values::distance(lhs.r_x2, lhs.r_y2, rhs.r_x2, rhs.r_y2) < eps and
           utils::values::distance(lhs.r_x3, lhs.r_y3, rhs.r_x3, rhs.r_y3) < eps)
          {
            rhs.active = false;
          }
      }
    cells.remove_inactive_cells();
  }

  inline bool page_item_sanitator<PAGE_CELLS>::same_paint_context(
      const page_item<PAGE_CELL>& lhs, const page_item<PAGE_CELL>& rhs,
      bool match_mcid)
  {
    return lhs.left_to_right == rhs.left_to_right and lhs.widget == rhs.widget and
           (not match_mcid or lhs.mcid == rhs.mcid) and
           lhs.get_artifact_type() == rhs.get_artifact_type() and
           lhs.get_artifact_subtype() == rhs.get_artifact_subtype();
  }

  inline bool page_item_sanitator<PAGE_CELLS>::stroke_and_fill(
      const page_item<PAGE_CELL>& lhs, const page_item<PAGE_CELL>& rhs)
  {
    auto fills = [](int mode) { return mode == -1 or mode == 0; };
    return (lhs.rendering_mode == 1 and fills(rhs.rendering_mode)) or
           (rhs.rendering_mode == 1 and fills(lhs.rendering_mode));
  }

  inline double page_item_sanitator<PAGE_CELLS>::corner_distance(
      const page_item<PAGE_CELL>& lhs, const page_item<PAGE_CELL>& rhs)
  {
    return std::max({std::hypot(lhs.r_x0 - rhs.r_x0, lhs.r_y0 - rhs.r_y0),
                     std::hypot(lhs.r_x1 - rhs.r_x1, lhs.r_y1 - rhs.r_y1),
                     std::hypot(lhs.r_x2 - rhs.r_x2, lhs.r_y2 - rhs.r_y2),
                     std::hypot(lhs.r_x3 - rhs.r_x3, lhs.r_y3 - rhs.r_y3)});
  }

  inline void page_item_sanitator<PAGE_CELLS>::keep_visibility_of_removed_copies(
      page_item<PAGE_CELLS>& cells)
  {
    bool removed_painted = false;
    bool kept_hidden = false;
    for(const auto& cell : cells)
      {
        if(cell.visibility == TEXT_VISIBILITY_PAINTED) { removed_painted = removed_painted or not cell.active; }
        else                                           { kept_hidden = kept_hidden or cell.active; }
      }
    if(not (removed_painted and kept_hidden)) { return; }

    constexpr double max_offset = 1.0;
    typedef std::tuple<std::string, std::string, double, double> bucket_key;
    std::map<bucket_key, std::vector<std::size_t>> hidden;

    auto has_position = [](const page_item<PAGE_CELL>& cell) {
      return std::isfinite(cell.r_x0) and std::isfinite(cell.r_y0);
    };
    auto smaller_dimension = [](const page_item<PAGE_CELL>& cell) {
      return std::min(utils::values::distance(cell.r_x0, cell.r_y0, cell.r_x1, cell.r_y1),
                      utils::values::distance(cell.r_x0, cell.r_y0, cell.r_x3, cell.r_y3));
    };

    for(std::size_t i = 0; i < cells.size(); ++i)
      {
        const auto& cell = cells[i];
        if(not cell.active or cell.visibility == TEXT_VISIBILITY_PAINTED or
           cell.text.empty() or not has_position(cell))
          {
            continue;
          }
        hidden[bucket_key(cell.text, cell.font_name,
                          std::floor(cell.r_x0 / max_offset),
                          std::floor(cell.r_y0 / max_offset))].push_back(i);
      }

    for(const auto& removed : cells)
      {
        if(removed.active or removed.visibility != TEXT_VISIBILITY_PAINTED or
           removed.text.empty() or not has_position(removed))
          {
            continue;
          }
        const double column = std::floor(removed.r_x0 / max_offset);
        const double row = std::floor(removed.r_y0 / max_offset);
        for(int dx = -1; dx <= 1; ++dx)
          {
            for(int dy = -1; dy <= 1; ++dy)
              {
                auto found = hidden.find(bucket_key(removed.text, removed.font_name,
                                                    column + dx, row + dy));
                if(found == hidden.end()) { continue; }
                for(std::size_t index : found->second)
                  {
                    auto& kept = cells[index];
                    const double tol = std::min(
                      max_offset,
                      0.5 * std::min(smaller_dimension(kept), smaller_dimension(removed)));
                    const double offset = corner_distance(kept, removed);
                    if(offset == 0.0 or offset < tol)
                      {
                        kept.visibility = TEXT_VISIBILITY_PAINTED;
                      }
                  }
              }
          }
      }
  }

  inline void page_item_sanitator<PAGE_CELLS>::remove_overprinted_runs(
      page_item<PAGE_CELLS>& cells)
  {
    if(cells.size() < 2) { return; }

    auto provisional = contract(cells, true);
    if(provisional.lines.size() < 2)
      {
        remove_embedded_overprints(cells);
        keep_visibility_of_removed_copies(cells);
        cells.remove_inactive_cells();
        return;
      }

    struct glyph_run
    {
      std::size_t line;
      std::vector<std::size_t> glyphs;
    };
    std::vector<glyph_run> runs;
    for(std::size_t line = 0; line < provisional.line_sources.size(); ++line)
      {
        const auto [begin, end] = provisional.line_sources[line];
        glyph_run run{line, {}};
        for(std::size_t i = begin; i < end; ++i)
          {
            const auto& glyph = cells[i];
            if(glyph.active and not glyph.text.empty() and not is_semantic_space(glyph))
              {
                run.glyphs.push_back(i);
              }
          }
        if(not run.glyphs.empty()) { runs.push_back(std::move(run)); }
      }
    // Prefer complete runs, retaining source order for equally long runs.
    std::stable_sort(runs.begin(), runs.end(), [](const auto& lhs, const auto& rhs) {
      return lhs.glyphs.size() > rhs.glyphs.size();
    });

    constexpr double eps = 0.5;
    constexpr std::size_t max_candidates = 8;
    using bucket_key = std::tuple<std::string_view, std::string_view, double, double>;
    using position = std::pair<std::size_t, std::size_t>;
    using postings = std::vector<position>;
    std::map<bucket_key, postings> index;

    auto bucket = [=](const auto& glyph, int dx, int dy) -> bucket_key {
      return {glyph.text, glyph.font_name,
              std::floor(glyph.r_x0 / eps) + dx, std::floor(glyph.r_y0 / eps) + dy};
    };
    auto has_position = [](const auto& glyph) {
      return std::isfinite(glyph.r_x0) and std::isfinite(glyph.r_y0);
    };
    auto visit_neighbors = [&](const auto& glyph, auto visit) {
      if(not has_position(glyph)) { return false; }
      for(int dx = -1; dx <= 1; ++dx)
        {
          for(int dy = -1; dy <= 1; ++dy)
            {
              const auto found = index.find(bucket(glyph, dx, dy));
              if(found != index.end() and visit(found->second)) { return true; }
            }
        }
      return false;
    };

    auto clipped_across_writing_axis = [](const auto& glyph) {
      if(not glyph.has_clip_bbox or clip_hides(glyph)) { return false; }
      double ux = glyph.r_x1 - glyph.r_x0;
      double uy = glyph.r_y1 - glyph.r_y0;
      const double norm = std::hypot(ux, uy);
      if(norm <= 1.e-9) { return false; }
      ux /= norm;
      uy /= norm;
      const auto clip = std::minmax({-uy * glyph.clip_x0 + ux * glyph.clip_y0,
                                    -uy * glyph.clip_x0 + ux * glyph.clip_y1,
                                    -uy * glyph.clip_x1 + ux * glyph.clip_y0,
                                    -uy * glyph.clip_x1 + ux * glyph.clip_y1});
      const auto extent = std::minmax({-uy * glyph.r_x0 + ux * glyph.r_y0,
                                      -uy * glyph.r_x1 + ux * glyph.r_y1,
                                      -uy * glyph.r_x2 + ux * glyph.r_y2,
                                      -uy * glyph.r_x3 + ux * glyph.r_y3});
      const double height = extent.second - extent.first;
      const double visible = std::min(clip.second, extent.second) -
                             std::max(clip.first, extent.first);
      return height > 1.e-9 and visible > 0.0 and visible < 0.9 * height;
    };
    auto paint_matches = [&](const auto& lhs, const auto& rhs,
                             bool& exact, bool& repeated_paint) {
      if(not same_paint_context(lhs, rhs)) { return false; }

      const double width = std::min(std::hypot(lhs.r_x1 - lhs.r_x0, lhs.r_y1 - lhs.r_y0),
                                    std::hypot(rhs.r_x1 - rhs.r_x0, rhs.r_y1 - rhs.r_y0));
      const double distance = corner_distance(lhs, rhs);
      if(distance != 0.0 and not (distance < std::min(eps, 0.5 * width))) { return false; }

      const bool paired_paint = stroke_and_fill(lhs, rhs);
      const bool different_clips = clips_differ(lhs, rhs);
      const bool clipped_paint = different_clips and
        (clipped_across_writing_axis(lhs) or clipped_across_writing_axis(rhs));
      if(different_clips and not (paired_paint or clipped_paint)) { return false; }

      exact = exact and distance == 0.0;
      repeated_paint = repeated_paint or paired_paint or clipped_paint;
      return true;
    };

    auto matches_run = [&](const glyph_run& run, position anchor) {
      const auto& retained = runs[anchor.first];
      const bool whole_line = run.glyphs.size() == retained.glyphs.size();
      if(whole_line and (anchor.second != 0 or
                         provisional.lines[run.line].text != provisional.lines[retained.line].text))
        {
          return false;
        }
      if(retained.glyphs.size() - anchor.second < run.glyphs.size()) { return false; }

      bool exact = true;
      bool repeated_paint = false;
      const auto& first = cells[run.glyphs.front()];
      if(not paint_matches(first, cells[retained.glyphs[anchor.second]], exact, repeated_paint))
        {
          return false;
        }

      std::size_t next = anchor.second + 1;
      for(std::size_t i = 1; i < run.glyphs.size(); ++i)
        {
          const auto& glyph = cells[run.glyphs[i]];
          if(whole_line)
            {
              const auto& other = cells[retained.glyphs[next++]];
              if(glyph.text != other.text or glyph.font_name != other.font_name or
                 not paint_matches(glyph, other, exact, repeated_paint))
                {
                  return false;
                }
              continue;
            }

          // Find the next matching glyph in this retained run. Binary search
          // avoids rescanning a long line for each of its clipped fragments.
          std::size_t matched = retained.glyphs.size();
          bool matched_exact = exact;
          bool matched_paint = repeated_paint;
          visit_neighbors(glyph, [&](const postings& candidates) {
            const auto begin = std::lower_bound(candidates.begin(), candidates.end(),
                                                position{anchor.first, next});
            for(auto pos = begin; pos != candidates.end() and pos->first == anchor.first and
                pos->second < matched and pos - begin < max_candidates; ++pos)
              {
                bool candidate_exact = exact;
                bool candidate_paint = repeated_paint;
                if(paint_matches(glyph, cells[retained.glyphs[pos->second]],
                                 candidate_exact, candidate_paint))
                  {
                    matched = pos->second;
                    matched_exact = candidate_exact;
                    matched_paint = candidate_paint;
                    break;
                  }
              }
            return false;
          });
          if(matched == retained.glyphs.size()) { return false; }
          exact = matched_exact;
          repeated_paint = matched_paint;
          next = matched + 1;
        }

      // Complete, slightly shifted copies elsewhere in the stream can still
      // be collapsed in the word and line views. Preserve their glyph view
      // unless paint evidence or proximity in source order confirms a repeat.
      const auto source_distance = std::max(run.line, retained.line) -
                                   std::min(run.line, retained.line);
      return repeated_paint or (whole_line and (exact or source_distance == 1));
    };

    for(std::size_t rank = 0; rank < runs.size(); ++rank)
      {
        const auto& run = runs[rank];
        const bool duplicate = visit_neighbors(cells[run.glyphs.front()], [&](const postings& candidates) {
          const auto end = candidates.begin() + std::min(candidates.size(), max_candidates);
          return std::any_of(candidates.begin(), end, [&](auto anchor) {
            return matches_run(run, anchor);
          });
        });

        if(duplicate)
          {
            const auto [begin, end] = provisional.line_sources[run.line];
            for(std::size_t i = begin; i < end; ++i) { cells[i].active = false; }
            continue;
          }
        for(std::size_t offset = 0; offset < run.glyphs.size(); ++offset)
          {
            const auto& glyph = cells[run.glyphs[offset]];
            if(has_position(glyph)) { index[bucket(glyph, 0, 0)].emplace_back(rank, offset); }
          }
      }
    remove_embedded_overprints(cells);
    keep_visibility_of_removed_copies(cells);
    cells.remove_inactive_cells();
  }

  inline void page_item_sanitator<PAGE_CELLS>::remove_embedded_overprints(
      page_item<PAGE_CELLS>& cells)
  {
    struct glyph_position
    {
      std::size_t source;
      std::size_t span;
      std::size_t run;
    };
    struct text_span
    {
      std::size_t begin;
      std::size_t end;
    };
    std::vector<glyph_position> glyphs;
    std::vector<text_span> spans;
    std::size_t run = 0;
    const page_item<PAGE_CELL>* previous_raw = nullptr;
    const page_item<PAGE_CELL>* previous_active = nullptr;
    for(std::size_t i = 0; i < cells.size(); ++i)
      {
        const auto& cell = cells[i];
        if(cell.text.empty() or is_semantic_space(cell)) { continue; }
        if(previous_raw == nullptr or not cell.has_text_placement or
           not previous_raw->has_text_placement or
           previous_raw->instr_count != cell.instr_count)
          {
            spans.push_back({glyphs.size(), glyphs.size()});
          }
        if(cell.active)
          {
            if(previous_active != nullptr and not continues_line(*previous_active, cell)) { ++run; }
            previous_active = &cell;
          }
        glyphs.push_back({i, spans.size() - 1, run});
        ++spans.back().end;
        previous_raw = &cell;
      }

    constexpr double distance_limit = 0.5;
    constexpr double translation_slack = 0.07;
    constexpr std::size_t candidate_limit = 8;
    using bucket_key = std::tuple<std::string_view, std::string_view, int, double, double>;
    std::map<bucket_key, std::vector<std::size_t>> index;
    auto glyph = [&](std::size_t i) -> page_item<PAGE_CELL>& { return cells[glyphs[i].source]; };
    auto normalization_source = [](const auto& cell) {
      return cell.text_was_normalized ? cell.source_glyph_code : -1;
    };
    auto bucket = [=](const auto& cell, int dx, int dy) -> bucket_key {
      return {cell.text, cell.font_name, normalization_source(cell),
              std::floor(cell.r_x0 / distance_limit) + dx,
              std::floor(cell.r_y0 / distance_limit) + dy};
    };
    auto finite_origin = [](const auto& cell) {
      return std::isfinite(cell.r_x0) and std::isfinite(cell.r_y0);
    };
    for(std::size_t i = 0; i < glyphs.size(); ++i)
      {
        const auto& cell = glyph(i);
        if(finite_origin(cell)) { index[bucket(cell, 0, 0)].push_back(i); }
      }
    // Preserve original placements as evidence of repeated paint. A glyph can
    // be removed only in favor of an earlier survivor.
    auto visit_neighbors = [&](const auto& cell, auto visit) {
      if(not finite_origin(cell)) { return false; }
      for(int dx = -1; dx <= 1; ++dx)
        {
          for(int dy = -1; dy <= 1; ++dy)
            {
              const auto hit = index.find(bucket(cell, dx, dy));
              if(hit == index.end()) { continue; }
              const auto& positions = hit->second;
              const std::size_t limit = std::min(positions.size(), candidate_limit);
              for(std::size_t j = 0; j < limit; ++j)
                {
                  if(visit(positions[j])) { return true; }
                }
            }
        }
      return false;
    };
    auto overlapping = [&](const auto& lhs, const auto& rhs, double offset) {
      const double advance = std::min(cell_advance_length(lhs), cell_advance_length(rhs));
      return offset < std::min(distance_limit, 0.5 * advance);
    };

    // Match a complete show span once, charging each candidate comparison
    // to the glyphs in the current span. The spans partition the input.
    for(const auto& span : spans)
      {
        const std::size_t length = span.end - span.begin;
        if(length < 2 or not glyph(span.begin).active) { continue; }
        const auto& first = glyph(span.begin);
        const bool duplicate = visit_neighbors(first, [&](std::size_t j) {
          if(j >= span.begin) { return false; }
          const auto& other = spans[glyphs[j].span];
          if(j != other.begin or length != other.end - other.begin or not glyph(j).active)
            {
              return false;
            }
          const double dx = first.r_x0 - glyph(j).r_x0;
          const double dy = first.r_y0 - glyph(j).r_y0;
          if(std::hypot(dx, dy) > 0.0 and
             glyphs[span.begin].span - glyphs[j].span > 1 and
             glyphs[span.begin].run != glyphs[j].run and
             not stroke_and_fill(first, glyph(j)))
            {
              return false;
            }
          for(std::size_t k = 0; k < length; ++k)
            {
              const auto& lhs = glyph(span.begin + k);
              const auto& rhs = glyph(j + k);
              const double offset = corner_distance(lhs, rhs);
              if(not rhs.active or lhs.text != rhs.text or lhs.font_name != rhs.font_name or
                 normalization_source(lhs) != normalization_source(rhs) or
                 not same_paint_context(lhs, rhs) or clips_differ(lhs, rhs) or
                 (offset != 0.0 and not overlapping(lhs, rhs, offset)) or
                 std::hypot(lhs.r_x0 - rhs.r_x0 - dx, lhs.r_y0 - rhs.r_y0 - dy) > translation_slack)
                {
                  return false;
                }
            }
          return true;
        });
        if(duplicate)
          {
            for(std::size_t i = span.begin; i < span.end; ++i) { glyph(i).active = false; }
          }
      }

    // A producer can move back over the glyphs it has just drawn on a line,
    // paint them again and continue with new text, e.g. LaTeX around a
    // cross-reference number: `[(\(Exercise)-396.4(32)]TJ 18.684 0 TD [(32\)) ...]TJ`.
    // Remove the repaint only if it repeats every glyph from the earlier copy
    // up to itself, in order and under one translation, and that stretch lies
    // on one line, so a copy of earlier lines keeps its glyphs.
    for(std::size_t i = 1; i < glyphs.size(); ++i)
      {
        if(not glyph(i).active) { continue; }
        std::size_t repainted = 0;
        visit_neighbors(glyph(i), [&](std::size_t j) {
          if(j >= i or i + (i - j) > glyphs.size() or glyphs[j].run != glyphs[i - 1].run)
            {
              return false;
            }
          const std::size_t length = i - j;
          const double dx = glyph(i).r_x0 - glyph(j).r_x0;
          const double dy = glyph(i).r_y0 - glyph(j).r_y0;
          for(std::size_t k = 0; k < length; ++k)
            {
              const auto& lhs = glyph(i + k);
              const auto& rhs = glyph(j + k);
              const double offset = corner_distance(lhs, rhs);
              if(not lhs.active or not rhs.active or rhs.omit_from_text_runs or
                 lhs.text != rhs.text or lhs.font_name != rhs.font_name or
                 normalization_source(lhs) != normalization_source(rhs) or
                 lhs.rendering_mode != rhs.rendering_mode or
                 not same_paint_context(lhs, rhs) or clips_differ(lhs, rhs) or
                 (offset != 0.0 and not overlapping(lhs, rhs, offset)) or
                 std::hypot(lhs.r_x0 - rhs.r_x0 - dx, lhs.r_y0 - rhs.r_y0 - dy) > translation_slack)
                {
                  return false;
                }
            }
          repainted = length;
          return true;
        });
        for(std::size_t k = 0; k < repainted; ++k) { glyph(i + k).active = false; }
      }

    auto has_offset_pattern = [&](const auto& first, const auto& second) {
      // Some producers simulate bold by painting at the four corners of a
      // small rectangle. These copies may be split across differently sized
      // spans. Require both axial offsets and their sum in the source.
      constexpr double slack = 0.025;
      constexpr double minimum_offset = 0.08;
      std::array<std::pair<double, double>, candidate_limit> offsets;
      std::size_t count = 0;
      visit_neighbors(first, [&](std::size_t j) {
        const auto& other = glyph(j);
        if(same_paint_context(first, other) and not clips_differ(first, other) and
           overlapping(first, other, corner_distance(first, other)))
          {
            offsets[count++] = {other.r_x0 - first.r_x0, other.r_y0 - first.r_y0};
          }
        return count == offsets.size();
      });
      const double dx = second.r_x0 - first.r_x0;
      const double dy = second.r_y0 - first.r_y0;
      auto has_offset = [&](double x, double y) {
        return std::any_of(offsets.begin(), offsets.begin() + count, [&](const auto& p) {
          return std::abs(p.first - x) <= slack and std::abs(p.second - y) <= slack;
        });
      };
      for(std::size_t x = 0; x < count; ++x)
        {
          if(std::abs(offsets[x].first) < minimum_offset or std::abs(offsets[x].second) > slack)
            { continue; }
          for(std::size_t y = 0; y < count; ++y)
            {
              if(std::abs(offsets[y].second) < minimum_offset or std::abs(offsets[y].first) > slack)
                { continue; }
              const double vx = offsets[x].first;
              const double vy = offsets[y].second;
              const bool belongs_to_pattern =
                ((std::abs(dx) <= slack or std::abs(dx - vx) <= slack) and
                 (std::abs(dy) <= slack or std::abs(dy - vy) <= slack));
              if(belongs_to_pattern and has_offset(vx, vy)) { return true; }
            }
        }
      return false;
    };

    for(std::size_t i = 0; i < glyphs.size(); ++i)
      {
        auto& cell = glyph(i);
        if(not cell.active) { continue; }
        const bool duplicate = visit_neighbors(cell, [&](std::size_t j) {
          if(j >= i or not glyph(j).active or glyph(j).omit_from_text_runs) { return false; }
          const auto& earlier = glyph(j);
          const double offset = corner_distance(cell, earlier);
          if(offset != 0.0 and not overlapping(cell, earlier, offset)) { return false; }

          const bool same_span = glyphs[i].span == glyphs[j].span;
          const bool same_run = glyphs[i].run == glyphs[j].run;
          const auto& span = spans[glyphs[i].span];
          const auto& prior_span = spans[glyphs[j].span];
          const bool singleton_pair = span.end - span.begin == 1 and
                                      prior_span.end - prior_span.begin == 1;
          const bool adjacent = i == j + 1;
          const bool different_clips = clips_differ(cell, earlier);
          if(not same_paint_context(cell, earlier))
            {
              if(offset == 0.0 and singleton_pair and not different_clips and
                 cell.mcid >= 0 and earlier.mcid >= 0 and
                 same_paint_context(cell, earlier, false) and
                 cell.rendering_mode == earlier.rendering_mode and
                 cell.rgb_filling_ops == earlier.rgb_filling_ops and
                 cell.rgb_stroking_ops == earlier.rgb_stroking_ops)
                {
                  cell.omit_from_text_runs = true;
                }
              return false;
            }
          if(stroke_and_fill(cell, earlier) and (singleton_pair or (same_run and adjacent)) and
             (not different_clips or
              (offset == 0.0 and not clip_hides(cell) and not clip_hides(earlier))))
            { return true; }
          if(different_clips) { return false; }
          if(offset == 0.0 and (same_span or singleton_pair or (same_run and adjacent)))
            { return true; }
          if(adjacent and same_run)
            {
              if(same_span) { return true; }
              // Some RTL producers change show instructions in the middle of
              // an elongation. A preceding advance in a chain of the same
              // source glyph supplies the local scale across that boundary.
              if(not cell.left_to_right and j > 0 and glyphs[j - 1].run == glyphs[j].run)
                {
                  const auto& neighbor = glyph(j - 1);
                  if(neighbor.text == earlier.text and neighbor.font_name == earlier.font_name and
                     normalization_source(neighbor) == normalization_source(earlier) and
                     corner_distance(earlier, neighbor) >= 2.0 * offset)
                    { return true; }
                }
            }
          return offset != 0.0 and has_offset_pattern(earlier, cell);
        });
        if(duplicate) { cell.active = false; }
      }
  }

  inline void page_item_sanitator<PAGE_CELLS>::remove_overlapping_text_cells(
      page_item<PAGE_CELLS>& cells, double eps)
  {
    if(not std::isfinite(eps) or eps <= 0.0) { return; }

    struct candidate
    {
      std::size_t index;
      double width;
      double height;
    };
    typedef std::tuple<std::string, std::string, double, double> bucket_key;
    std::map<bucket_key, std::vector<candidate>> buckets;

    for(std::size_t i = 0; i < cells.size(); ++i)
      {
        auto& cell = cells[i];
        if(not cell.active or cell.text.empty()) { continue; }
        const double column = std::floor(cell.r_x0 / eps);
        const double row = std::floor(cell.r_y0 / eps);
        const double width = utils::values::distance(
          cell.r_x0, cell.r_y0, cell.r_x1, cell.r_y1);
        const double height = utils::values::distance(
          cell.r_x0, cell.r_y0, cell.r_x3, cell.r_y3);
        if(not std::isfinite(column) or not std::isfinite(row) or
           not std::isfinite(width) or not std::isfinite(height))
          {
            continue;
          }

        bool duplicate = false;
        for(int dx = -1; dx <= 1 and not duplicate; ++dx)
          {
            for(int dy = -1; dy <= 1 and not duplicate; ++dy)
              {
                auto found = buckets.find(bucket_key(
                  cell.text, cell.font_name, column + dx, row + dy));
                if(found == buckets.end()) { continue; }
                for(const auto& previous : found->second)
                  {
                    auto& original = cells[previous.index];
                    if(cell.left_to_right != original.left_to_right or
                       cell.widget != original.widget or
                       clips_differ(cell, original))
                      {
                        continue;
                      }
                    const double tol = std::min(
                      eps, 0.1 * std::min({width, height,
                                           previous.width, previous.height}));
                    auto close = [tol](double distance)
                      { return distance < tol or distance == 0.0; };
                    if(close(utils::values::distance(cell.r_x0, cell.r_y0, original.r_x0, original.r_y0)) and
                       close(utils::values::distance(cell.r_x1, cell.r_y1, original.r_x1, original.r_y1)) and
                       close(utils::values::distance(cell.r_x2, cell.r_y2, original.r_x2, original.r_y2)) and
                       close(utils::values::distance(cell.r_x3, cell.r_y3, original.r_x3, original.r_y3)))
                      {
                        // The earlier copy stays. When only the later copy
                        // is painted, the text is visible at this place:
                        // e.g. a header painted, covered by an opaque box
                        // and painted again over it, or an invisible text
                        // layer drawn before the visible text.
                        if(original.visibility != TEXT_VISIBILITY_PAINTED and
                           cell.visibility == TEXT_VISIBILITY_PAINTED)
                          {
                            original.visibility = TEXT_VISIBILITY_PAINTED;
                          }
                        duplicate = true;
                        break;
                      }
                  }
              }
          }
        if(duplicate)
          {
            cell.active = false;
          }
        else
          {
            auto& candidates = buckets[bucket_key(cell.text, cell.font_name, column, row)];
            if(candidates.size() < 8) { candidates.push_back({i, width, height}); }
          }
      }
    cells.remove_inactive_cells();
  }

  inline void page_item_sanitator<PAGE_CELLS>::sanitize_text(
      page_item<PAGE_CELLS>& cells,
      bool do_char_normalization)
  {
    static const std::regex pattern(R"(^\/([A-Za-z])_([A-Za-z])(_([A-Za-z]))?$)");
    for(auto& cell : cells)
      {
        if(cell.text.empty()) { continue; }
        const auto source_text = cell.text;
        for(const auto& pair : text_constants::replacements)
          {
            utils::string::replace(cell.text, pair.first, pair.second);
          }
        if(do_char_normalization)
          {
            for(const auto& pair : text_constants::dash_replacements)
              {
                utils::string::replace(cell.text, pair.first, pair.second);
              }
          }
        if(not cell.text.empty() and cell.text[0] == '/')
          {
            std::smatch match;
            if(std::regex_match(cell.text, match, pattern))
              {
                cell.text = match[1].str() + match[2].str();
                if(match[3].matched) { cell.text += match[4].str(); }
              }
          }
        cell.text_was_normalized = cell.text_was_normalized or cell.text != source_text;
      }
  }

}

#endif
