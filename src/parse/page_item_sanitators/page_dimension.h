//-*-C++-*-

#ifndef PAGE_ITEM_DIMENSION_SANITATOR_H
#define PAGE_ITEM_DIMENSION_SANITATOR_H

namespace pdflib
{

  template<>
  class page_item_sanitator<PAGE_DIMENSION>
  {
  public:

    page_item_sanitator(page_item<PAGE_DIMENSION>& page_dims);
    ~page_item_sanitator();

    void sanitize(std::string page_boundary);
    
    void sanitize(page_item<PAGE_CELLS>& cells, std::string page_boundary);

    void sanitize(page_item<PAGE_SHAPES>& shapes, std::string page_boundary);

    void sanitize(page_item<PAGE_IMAGES>& images, std::string page_boundary);

    // Annotation rectangles (widgets, hyperlinks) are only moved onto the
    // page boundary, never dropped: a form field outside the crop box is
    // still part of the form.
    template<typename annots_type>
    void translate(annots_type& annots, std::string page_boundary);

  private:

    std::array<double, 4> get_page_boundary(std::string page_boundary);
    
    void initialise();

    void transform(std::array<double, 2>& v,
		   std::array<double, 2>& r);

  private:

    page_item<PAGE_DIMENSION>& page_dims;

    std::array<double, 4> crop_bbox;
    std::array<double, 4> media_bbox;

    std::array<std::array<double, 2>, 2> R;
  };
  
  page_item_sanitator<PAGE_DIMENSION>::page_item_sanitator(page_item<PAGE_DIMENSION>& page_dims_):
    page_dims(page_dims_)
  {
    LOG_S(INFO) << __FUNCTION__;
    initialise();
  }
  
  page_item_sanitator<PAGE_DIMENSION>::~page_item_sanitator()
  {
    LOG_S(INFO) << __FUNCTION__;
  }

  void page_item_sanitator<PAGE_DIMENSION>::initialise()
  {
    LOG_S(INFO) << __FUNCTION__;

    crop_bbox = page_dims.get_crop_bbox();
    media_bbox = page_dims.get_media_bbox();

    /*
      for(int d0=0; d0<4; d0++)
      {
	LOG_S(INFO) << d0 << "\t" << D[d0];
      }
    */

    double pi    = 3.141592;
    double angle = page_dims.get_angle();

    R[0][0] =  std::cos(pi*angle/180.0);
    R[0][1] =  std::sin(pi*angle/180.0);
    R[1][0] = -std::sin(pi*angle/180.0);
    R[1][1] =  std::cos(pi*angle/180.0);

    /*
    for(int d0=0; d0<2; d0++)
      {
	for(int d1=0; d1<2; d1++)
	  {
	    LOG_S(INFO) << d0 << "\t" << d1 << "\t" << R[d0][d1];
	  }
      }
    */
  }

  std::array<double, 4> page_item_sanitator<PAGE_DIMENSION>::get_page_boundary(std::string page_boundary)
  {
    LOG_S(INFO) << __FUNCTION__;

    if(page_boundary=="media_box")
      {
	return media_bbox;
      }
    else if(page_boundary=="crop_box")
      {
	return crop_bbox;
      }
    else
      {
	std::unordered_set<std::string> page_boundaries = {"media_box", "crop_box"};
	
	std::stringstream ss;

	ss << "page_boundary: " << page_boundary << " is not one of the allowed options. Please choose from [";
	for(auto _:page_boundaries)
	  {
	    ss << _ << ", ";
	  }
	ss << "] => falling back to crop_box!";

	LOG_S(WARNING) << ss.str();
      }

    return crop_bbox;
  }

  void page_item_sanitator<PAGE_DIMENSION>::sanitize(std::string page_boundary)
  {
    page_dims.set_page_boundaries(page_boundary);
  }
  
  void page_item_sanitator<PAGE_DIMENSION>::sanitize(page_item<PAGE_CELLS>& cells, std::string page_boundary)
  {
    LOG_S(INFO) << __FUNCTION__;

    std::array<double, 4> page_bbox = get_page_boundary(page_boundary);
    
    // filter everything out: keep the cells inside the page in one stable pass,
    // compacting them to the front, and drop the rest with a single erase.
    // Erasing each dropped cell in place shifts the whole tail every time,
    // which is quadratic in the cells of a page that draws many outside it.
    auto kept = cells.begin();
    for(auto itr=cells.begin(); itr!=cells.end(); itr++)
      {
	std::array<double, 4> cell_bbox = {itr->x0, itr->y0, itr->x1, itr->y1};

	if(page_bbox[0]<=cell_bbox[0] and
	   page_bbox[1]<=cell_bbox[1] and
	   cell_bbox[2]<=page_bbox[2] and
	   cell_bbox[3]<=page_bbox[3])
	  {
	    itr->x0 -= page_bbox[0];
	    itr->y0 -= page_bbox[1];

	    itr->x1 -= page_bbox[0];
	    itr->y1 -= page_bbox[1];

	    itr->r_x0 -= page_bbox[0];
	    itr->r_y0 -= page_bbox[1];

	    itr->r_x1 -= page_bbox[0];
	    itr->r_y1 -= page_bbox[1];

	    itr->r_x2 -= page_bbox[0];
	    itr->r_y2 -= page_bbox[1];

	    itr->r_x3 -= page_bbox[0];
	    itr->r_y3 -= page_bbox[1];	    	    

	    if(itr->has_clip_bbox)
	      {
		itr->clip_x0 -= page_bbox[0];
		itr->clip_y0 -= page_bbox[1];

		itr->clip_x1 -= page_bbox[0];
		itr->clip_y1 -= page_bbox[1];
	      }
	    
	    if(kept!=itr)
	      {
		*kept = std::move(*itr);
	      }
	    kept++;
	  }
	else
	  {
	    LOG_S(INFO) << "deleting cell: ("
			<< itr->x0 << ", " << itr->y0 << ", " << itr->x1 << ", " << itr->y1 << ")";
	  }
      }
    cells.erase(kept, cells.end());

    // I might need it later for rotated pages ...
    
    /*
    std::array<double, 2> r;
    for(size_t l=0; l<cells.size(); l++)
      {
	page_item<PAGE_CELL>& cell = cells[l];
	
	std::array<std::array<double, 2>, 6> vecs = {
	  std::array<double, 2>({cell.x0, cell.y0}),
	  std::array<double, 2>({cell.x1, cell.y1}),

	  std::array<double, 2>({cell.r_x0, cell.r_y0}),
	  std::array<double, 2>({cell.r_x1, cell.r_y1}),
	  std::array<double, 2>({cell.r_x2, cell.r_y2}),
	  std::array<double, 2>({cell.r_x3, cell.r_y3})
	};

	for(int l=0; l<vecs.size(); l++)
	  {
	    transform(vecs[l], r);
	  }

	//LOG_S(INFO) << cell.x0    << ", " << cell.y0 << "  ->  " 
	//	    << vecs[0][0] << ", " << vecs[0][1]; 

	{
	  cell.x0 = vecs[0][0];
	  cell.y0 = vecs[0][1];

	  cell.x1 = vecs[1][0];
	  cell.y1 = vecs[1][1];

	  cell.r_x0 = vecs[2][0];
	  cell.r_y0 = vecs[2][1];

	  cell.r_x1 = vecs[3][0];
	  cell.r_y1 = vecs[3][1];

	  cell.r_x2 = vecs[4][0];
	  cell.r_y2 = vecs[4][1];

	  cell.r_x3 = vecs[5][0];
	  cell.r_y3 = vecs[5][1];
	}
      }
    */    
  }

  void page_item_sanitator<PAGE_DIMENSION>::sanitize(page_item<PAGE_SHAPES>& shapes, std::string page_boundary)
  {
    LOG_S(INFO) << __FUNCTION__;

    std::array<double, 4> page_bbox = get_page_boundary(page_boundary);
    
    // Compact in one stable pass. Keep crossing shapes without clipping their
    // points, and use inclusive bounds so horizontal and vertical rules survive.
    auto kept = shapes.begin();
    for(auto itr=shapes.begin(); itr!=shapes.end(); itr++)
      {
	std::vector<double>& x = itr->get_x();
	std::vector<double>& y = itr->get_y();

	if(x.empty())
	  {
	    continue;
	  }

	const auto [x_min, x_max] = std::minmax_element(x.begin(), x.end());
	const auto [y_min, y_max] = std::minmax_element(y.begin(), y.end());
	if(*x_max < page_bbox[0] or page_bbox[2] < *x_min or
	   *y_max < page_bbox[1] or page_bbox[3] < *y_min)
	  {
	    continue;
	  }

	for(std::size_t l=0; l<x.size(); l++)
	  {
	    x.at(l) -= page_bbox[0];
	    y.at(l) -= page_bbox[1];
	  }

	if(kept!=itr)
	  {
	    *kept = std::move(*itr);
	  }
	kept++;
      }
    shapes.erase(kept, shapes.end());

    // I might need it later for rotated pages ...
    
    /*
    std::array<double, 2> v, r;

    for(size_t l=0; l<shapes.size(); l++)
      {
	page_item<PAGE_SHAPE>& shape = shapes[l];

	std::vector<double>& x = shape.get_x();
	std::vector<double>& y = shape.get_y();

	for(size_t k=0; k<x.size(); k++)
	  {
	    v = {x[k], y[k]};
	    
	    transform(v, r);

	    x[k] = v[0];
	    y[k] = v[1];
	  }
      }
    */
  }
  
  void page_item_sanitator<PAGE_DIMENSION>::sanitize(page_item<PAGE_IMAGES>& images, std::string page_boundary)
  {
    LOG_S(INFO) << __FUNCTION__;

    std::array<double, 4> page_bbox = get_page_boundary(page_boundary);
    
    // filter everything out, in one stable pass as for the cells
    auto kept = images.begin();
    for(auto itr=images.begin(); itr!=images.end(); itr++)
      {
	std::array<double, 4> image_bbox = {itr->x0, itr->y0, itr->x1, itr->y1};

	// Calculate the intersection rectangle
	double x0 = std::max(page_bbox[0], image_bbox[0]); // Max of bottom-left x
	double y0 = std::max(page_bbox[1], image_bbox[1]); // Max of bottom-left y
	double x1 = std::min(page_bbox[2], image_bbox[2]); // Min of top-right x
	double y1 = std::min(page_bbox[3], image_bbox[3]); // Min of top-right y
	
	// Validate the intersection. An empty one means the image is off-page,
	// and a degenerate one (zero width or height) means the image matrix
	// maps the unit square of ISO 32000-1, 8.9.5.2 onto a line or a point,
	// so the image covers no area and paints nothing. Either way there is
	// nothing to report as a page image.
	if (x0 >= x1 || y0 >= y1)
	  {
	    LOG_S(INFO) << "deleting image: ("
			<< itr->x0 << ", " << itr->y0 << ", " << itr->x1 << ", " << itr->y1 << ")";
	    
	    // No visible area, remove
	  }
	else
	  {
	    itr->x0 = x0 - page_bbox[0];
	    itr->y0 = y0 - page_bbox[1];
	    itr->x1 = x1 - page_bbox[0];
	    itr->y1 = y1 - page_bbox[1];

            if(itr->has_visible_bbox)
              {
                std::array<double, 4> visible_bbox = {
                  itr->visible_x0,
                  itr->visible_y0,
                  itr->visible_x1,
                  itr->visible_y1
                };

                double visible_x0 = std::max(page_bbox[0], visible_bbox[0]);
                double visible_y0 = std::max(page_bbox[1], visible_bbox[1]);
                double visible_x1 = std::min(page_bbox[2], visible_bbox[2]);
                double visible_y1 = std::min(page_bbox[3], visible_bbox[3]);

                if(visible_x1 <= visible_x0 or visible_y1 <= visible_y0)
                  {
                    itr->is_visible = false;
                    itr->has_visible_bbox = false;
                  }
                else
                  {
                    itr->visible_x0 = visible_x0 - page_bbox[0];
                    itr->visible_y0 = visible_y0 - page_bbox[1];
                    itr->visible_x1 = visible_x1 - page_bbox[0];
                    itr->visible_y1 = visible_y1 - page_bbox[1];
                  }
              }

	    LOG_S(INFO) << "keeping image: ("
			<< itr->x0 << ", " << itr->y0 << ", " << itr->x1 << ", " << itr->y1 << ")";
	    
	    if(kept!=itr)
	      {
		*kept = std::move(*itr);
	      }
	    kept++;
	  }
	
	/*
	if(page_bbox[0]<=image_bbox[0] and
	   page_bbox[1]<=image_bbox[1] and
	   image_bbox[2]<=page_bbox[2] and
	   image_bbox[3]<=page_bbox[3])
	  {
	    itr->x0 -= page_bbox[0];
	    itr->y0 -= page_bbox[1];
	    itr->x1 -= page_bbox[0];
	    itr->y1 -= page_bbox[1];
	    
	    itr++;
	  }
	else
	  {

	  }
	*/
      }
    images.erase(kept, images.end());

    // I might need it later for rotated pages ...
    
    /*
    std::array<double, 2> r;

    for(size_t l=0; l<images.size(); l++)
      {
	page_item<PAGE_IMAGE>& image = images[l];

	std::array<std::array<double, 2>, 6> vecs = {
	  std::array<double, 2>({image.x0, image.y0}),
	  std::array<double, 2>({image.x1, image.y1})
	};

	for(int l=0; l<vecs.size(); l++)
	  {
	    transform(vecs[l], r);
	  }

	//LOG_S(INFO) << image.x0    << ", " << image.y0 << "  ->  " 
	//	    << vecs[0][0] << ", " << vecs[0][1]; 

	{
	  image.x0 = vecs[0][0];
	  image.y0 = vecs[0][1];

	  image.x1 = vecs[1][0];
	  image.y1 = vecs[1][1];
	}
      }
    */
  }

  template<typename annots_type>
  void page_item_sanitator<PAGE_DIMENSION>::translate(annots_type& annots, std::string page_boundary)
  {
    LOG_S(INFO) << __FUNCTION__;

    std::array<double, 4> page_bbox = get_page_boundary(page_boundary);

    for(auto& annot : annots)
      {
        annot.x0 -= page_bbox[0];
        annot.y0 -= page_bbox[1];
        annot.x1 -= page_bbox[0];
        annot.y1 -= page_bbox[1];
      }
  }

  void page_item_sanitator<PAGE_DIMENSION>::transform(std::array<double, 2>& v,
						std::array<double, 2>& r)
  {
    /*
    std::array<double, 4>& b = media_bbox;
    std::array<double, 4>& B = crop_bbox;

    r[0] = (v[0]-b[0])/(b[2]-b[0]) - 0.5;
    r[1] = (v[1]-b[1])/(b[3]-b[1]) - 0.5;

    v[0] = R[0][0]*r[0] + R[0][1]*r[1];
    v[1] = R[1][0]*r[0] + R[1][1]*r[1];

    v[0] = (B[2]-B[0])*(v[0]+0.5);// + D[0];
    v[1] = (B[3]-B[1])*(v[1]+0.5);// + D[1];
    */
    
    // FIXME    
    //v = r;
  }

}

#endif
