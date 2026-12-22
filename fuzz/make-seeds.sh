#!/bin/sh
# Regenerate the fuzzer seed corpus from the cases in tests/test_utils.c.
# Input format: byte 0 selects the target (see fuzz_utils.c), the rest
# parameterises it. Files are tiny and binary by design.
set -eu
dir=$(cd "$(dirname "$0")" && pwd)/seeds
mkdir -p "$dir"

# --- zathura_text_match: text NUL query -------------------------------
printf '\000todo\000todo' >"$dir/text_match_exact"                    # EXACT
printf '\000chapter-1-intro\000-1-in' >"$dir/text_match_substring"    # SUBSTRING
printf '\000t-h-e-o-r-y\000Theory' >"$dir/text_match_subsequence"     # SUBSEQUENCE
printf '\000anything\000' >"$dir/text_match_empty_query"              # empty query
printf '\000a\377b\000a' >"$dir/text_match_invalid_utf8"              # casefold fails

# --- search_page_index: num_pages=8, start=3, step, i ------------------
printf '\001\007\003\001\007' >"$dir/search_page_index_fwd"  # (3+7)%8 = 2
printf '\001\007\003\000\004' >"$dir/search_page_index_bwd"  # (3-4) mod 8 = 7
printf '\001\000\000\001\001' >"$dir/search_page_index_one_page"

# --- parse_search_limit / search_limit_stops --------------------------
printf '\002\000\001\001' >"$dir/search_limit_all"
printf '\002\001\000\001' >"$dir/search_limit_first"
printf '\002\002\001\001' >"$dir/search_limit_page_current"
printf '\002\002\000\001' >"$dir/search_limit_page_other"

# --- search_select_target: n=7, current=0, diff=+1, new_search=0 -----
# pages: {3,2,f} {0,-1,f} {0,-1,f} {0,-1,f} {2,-1,f} {0,-1,f} {5,-1,f}
printf '\003\006\000\001\000\003\003\000\000\000\000\000\000\000\000\000\000\000\000\002\000\000\000\000\000\005\000\000' \
  >"$dir/select_target_cross_page"

# --- search_select_target: n=3, current=0, diff=+1, new_search=1 -----
# pages: {2,1,f} {0,-1,f} {4,2,f}
printf '\003\002\000\001\001\002\002\000\000\000\000\004\003\000' >"$dir/select_target_new_search"

# --- first page column: pages_per_row, list ---------------------------
printf '\004\0011:2' >"$dir/first_page_column_1_2"
printf '\004\0063:1:2' >"$dir/first_page_column_3_1_2"
printf '\004\0111::x:999999999999999999999' >"$dir/first_page_column_invalid"

# --- flatten_rectangles: two overlapping rectangles {0,0,10,10} {5,5,15,15}
# each double is (int8 whole, frac, kind)
printf '\005\001\000\000\006\000\000\006\012\000\006\012\000\006\005\000\006\005\000\006\017\000\006\017\000\006' \
  >"$dir/flatten_overlap"
# one NaN rectangle
printf '\005\000\000\000\000\000\000\000\012\000\006\012\000\006' >"$dir/flatten_nan"
# one negative rectangle
printf '\005\000\366\200\006\354\200\006\036\000\006\050\000\006' >"$dir/flatten_negative"

echo "seeds written to $dir"
