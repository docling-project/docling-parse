# Pages with the lowest text F1

> **Legacy results from docling-parse.** These BO767 results were measured on
> `docling-parse` 7.28.0 before the port to `docling-pdf` and have not been
> re-measured on `docling-pdf` yet.

Each backend is scored against Docling. Pages are ranked by the lowest available token F1. Layout ties use position F1 for the lowest-scoring comparison.

Each excerpt shows up to 800 characters.

## Plain

### Plain example 1

1061225.pdf, page 8

**Docling**

~~~text
Resourceful Communities Survey Report, published by Wastebusters, June 2021
Page 7
© Wastebusters www.wastebusters.co.nz
~~~

**PDFium** · Token F1 0.0000

~~~text
R
esourceful CommunitiesSurveyReport, publishedbyWastebusters, June2021Page7
©Wastebusterswww.wastebusters.co.nz
~~~

### Plain example 2

1061225.pdf, page 12

**Docling**

~~~text
Resourceful Communities Survey Report, published by Wastebusters, June 2021
Page 11
© Wastebusters www.wastebusters.co.nz
~~~

**PDFium** · Token F1 0.0000

~~~text
R
esourceful CommunitiesSurveyReport, publishedbyWastebusters, June2021Page11
©Wastebusterswww.wastebusters.co.nz
~~~

### Plain example 3

1061225.pdf, page 13

**Docling**

~~~text
Resourceful Communities Survey Report, published by Wastebusters, June 2021
Page 12
© Wastebusters www.wastebusters.co.nz
~~~

**PDFium** · Token F1 0.0000

~~~text
R
esourceful CommunitiesSurveyReport, publishedbyWastebusters, June2021Page12
©Wastebusterswww.wastebusters.co.nz
~~~

### Plain example 4

1061225.pdf, page 14

**Docling**

~~~text
Resourceful Communities Survey Report, published by Wastebusters, June 2021
Page 13
© Wastebusters www.wastebusters.co.nz
~~~

**PDFium** · Token F1 0.0000

~~~text
R
esourceful CommunitiesSurveyReport, publishedbyWastebusters, June2021Page13
©Wastebusterswww.wastebusters.co.nz
~~~

### Plain example 5

1061225.pdf, page 15

**Docling**

~~~text
Resourceful Communities Survey Report, published by Wastebusters, June 2021
Page 14
© Wastebusters www.wastebusters.co.nz
~~~

**PDFium** · Token F1 0.0000

~~~text
R
esourceful CommunitiesSurveyReport, publishedbyWastebusters, June2021Page14
©Wastebusterswww.wastebusters.co.nz
~~~

## Layout

### Layout example 1

1077956.pdf, page 2

**Docling**

~~~text
   0495051 5354 5355561055572 410555757495758 05311114966495357



                                                                                                                                         01230
                                                                                                                                       24251415                 01234
                        01239                                                                                                                 1714
                                                                                                                   1714
                                                                                     181415              30221715313233142832
                               
~~~

*Excerpt truncated.*

**PDFium** · Token F1 0.0000 · Position F1 0.0000

~~~text
23456578 79 79929:5 2259 !
 !"
**('+#,-) #$%&'(%) H#'F,I#,.B#J%(#F,I B;CD**%#(1E ;<= A FCG >??@
01,%) ../%$$) KL KBNK #$M',I-1,
~~~

### Layout example 2

1113772.pdf, page 90

**Docling**

~~~text
EXHIBIT A
~~~

**PDFium** · Token F1 0.0000 · Position F1 0.0000

*Empty extraction*

### Layout example 3

1154736.pdf, page 35

**Docling**

~~~text
                                                                         34
                                                                         34
                                                                         36
                                                                         37
                                                                         38
                                                                         39
                                                                         39
                                                                         40
                                                                         40



33
~~~

**PDFium** · Token F1 0.0000 · Position F1 0.0000

~~~text
                                                                      3 4
                                                                      3 4
                                                                      3 6
                                                                      3 7
                                                                      3 8
                                                                      3 9
                                                                      3 9
                                                                      4 0
                                                                      4 0
3 3
~~~

### Layout example 4

1165395.pdf, page 62

**Docling**

~~~text
H(9-6^
~~~

**PDFium** · Token F1 0.0000 · Position F1 0.0000

~~~text
H(9-6   ^
~~~

### Layout example 5

1165395.pdf, page 63

**Docling**

~~~text
                                 HD-'^S'I
-lUO^^
~~~

**PDFium** · Token F1 0.0000 · Position F1 0.0000

~~~text
                                                                     HD-'^S'           I
-lUO^  ^
~~~
