---- MODULE GridRtlMapping ----
\* Bounded model of the column mapping in the document grid
\* (zathura/document-widget.c). arrange_grid() and refresh_layout() store
\* and place a page at the mirrored column when pages-right-to-left is on
\* (`pages_right_to_left ? ncol - 1 - col : col`, :285 and :524), but
\* get_cell_pos()/get_cell_size() read col_widths[col] with the unmirrored
\* column (:578, :602). The model checks that the slot a page's width is
\* stored in is the slot the position/size query reads back for it.
EXTENDS Integers, TLC

CONSTANTS Pages, MaxCols

ASSUME Pages \subseteq 0..7
ASSUME MaxCols \in 1..4

Cols == 1..MaxCols
RTLs == BOOLEAN

\* get_page_position(): page index p, first page column c0 (1-based)
Col(p, cols, c0) == (p + c0 - 1) % cols

\* arrange_grid()/refresh_layout(): mirrored storage column
StoreCol(p, cols, c0, rtl) == IF rtl THEN cols - 1 - Col(p, cols, c0) ELSE Col(p, cols, c0)

\* get_cell_pos()/get_cell_size(): unmirrored query column
QueryCol(p, cols, c0) == Col(p, cols, c0)

\* give the page in logical column c width c + 1: every slot then holds a
\* distinct, uniform width and a wrong slot is observable as a wrong value
StoredWidth(s, cols, rtl) == IF rtl THEN (cols - 1 - s) + 1 ELSE s + 1

QueryWidth(p, cols, c0, rtl) == StoredWidth(QueryCol(p, cols, c0), cols, rtl)
ArrangeWidth(p, cols, c0, rtl) == StoredWidth(StoreCol(p, cols, c0, rtl), cols, rtl)

VARIABLES page, cols, c0, rtl

Init ==
  /\ page \in Pages
  /\ cols \in Cols
  /\ c0 \in 1..cols
  /\ rtl \in RTLs

Next == UNCHANGED <<page, cols, c0, rtl>>

Spec == Init /\ [][Next]_<<page, cols, c0, rtl>>

\* every layout (any column count and offset, either direction) must report
\* the cell of the page that was actually stored
MappedCorrectly == QueryWidth(page, cols, c0, rtl) = ArrangeWidth(page, cols, c0, rtl)

\* sanity check: left-to-right has no mirror, so multi-column LTR must map
\* correctly - this isolates the MappedCorrectly failure to the RTL mirror
MappedCorrectlyLtr == QueryWidth(page, cols, c0, FALSE) = ArrangeWidth(page, cols, c0, FALSE)
====
