# proofs

Verdict for zathura (see `projects/LEAN-VERIFICATION-FEASIBILITY.md` §8):

| Area | Verdict | Why |
|---|---|---|
| Pure helpers in `zathura/utils.c` | **MODEL-ONLY** | Small total functions with integer/geometry arithmetic, but the C stays the source of truth; no machine-checked refinement from a proof to the code |
| Viewer core (GTK4/girara widgets, plugin ABI, SQLite backends, rendering) | **NOT-FEASIBLE** | State is dominated by GUI event loops, dlopen'ed plugins, SQLite and render threads; there is no tractable formal model of the platform |

## Chosen tool

**TLA+ / TLC** (TLC 2.19, `/usr/bin/tlc`). The interesting properties here are
finite-state arithmetic and selection invariants, which TLC checks
exhaustively for small constants in seconds. CBMC 6.11 is also on `PATH` and
was piloted for the rectangle math (see below): the verbatim-C harness does
not close, but the integer model of the algorithm is proved.

## Candidates

All in `zathura/utils.c` unless noted.

| Candidate | Location | Status |
|---|---|---|
| `zathura_text_match` | `:31-71` | fuzzed (`fuzz/fuzz_utils.c`); pure |
| first-page column parsing | `write_first_page_column_list` `:546`, `parse_first_page_column_list` `:563`, `find_first_page_column` `:586`, `increment_first_page_column` `:604` | fuzzed; pure |
| rectangle math | `double_to_uintptr` `:680`, `ufloor` `:693`, `uceil` `:697`, `cmp_rectangle` `:708`, `rectangle_to_points` `:742`, `cut_rectangle` `:757`, `flatten_rectangles` `:791` | fuzzed; pure; CBMC pilot harness-limited (below) |
| search limit / page selection | `parse_search_limit` `:803`, `search_limit_stops` `:819`, `search_page_index` `:832`, `search_results_stale` `:852`, `search_select_target` `:870` | fuzzed; `search_page_index` and `search_select_target` model-checked |
| `search_page_flags` | `:856` | not pure: takes `zathura_t` (GTK instance state) |
| `parse_color` | `:652` | GTK/GdkRGBA dependent; not fuzzed |
| adjustment/page math | `zathura/adjustment.c:12-216` | takes `GTKAdjustment`/`zathura_t`; out of scope here |

Note: `parse_first_page_column` is declared in `zathura/utils.h:199` but is
not defined anywhere in the tree; the static `parse_first_page_column_list`
is what the public functions use.

## The TLA+ models

### `tla/SearchPageIndex.tla`

Models the wrap arithmetic of `search_page_index` (`zathura/utils.c:832-850`):
walk `MaxI` steps in direction `step` over `N` pages, from every start page,
and check

- `InRange` - the page is always in `0..N-1`,
- `MatchesClosedForm` - the page equals `(start + step*i) mod N`,
- `Periodic` - after `N` steps the position repeats.

The spec is bounded (`i < MaxI`, `N`/`MaxI` constants), so TLC explores a
finite state space. `ASSUME` was widened to `N \in 1..16`, `MaxI \in 1..64`
so the small config (`N=4, MaxI=8`) and the large one (`N=16, MaxI=64`,
several full wraps) can share the module.

### `tla/SearchSelectTarget.tla`

Models the page/index choice of `search_select_target`
(`zathura/utils.c:870-930`) for `N` pages. A page is the triple
`<<num_results, visited, current>>` with `num_results,current \in 0..MaxResults`
and `visited \in BOOLEAN`; `current_page \in 0..N-1`, `diff \in {-1,1}` and
`new_search \in BOOLEAN` are all enumerated. The module computes the function
result exactly as the C branches (prefer current page, nearest unvisited in
direction, wrap to any match, then within-page advance / continuation) and
checks, on every input state:

- `Soundness` - a successful result names a page with matches and an index in
  `0..num_results-1`,
- `PrefersCurrent` - a new search returns the current page while it has
  unvisited matches,
- `NewSearchUsesUnvisited` - a new search never falls back to a visited page
  while an unvisited page with matches exists,
- `NewSearchFindsMatch` - a new search succeeds whenever any page has matches,
- `ContinuationUsesUnvisited` - a continuation succeeds whenever an unvisited
  page with matches exists,
- `Nearest` - the chosen page is the nearest in the search direction among
  unvisited pages with matches.

`Select` reuses the same non-negative modulo as `SearchPageIndex`
(`(p + d*dist + N*N) % N`). `MaxResults` is small because it bounds the per-page
`current` index and match count; the properties are independent of its value.

### `tla/GridRtlMapping.tla`

Models the column mapping of the document grid
(`zathura/document-widget.c`). `arrange_grid`/`refresh_layout` store and place
a page at the mirrored column when pages-right-to-left is on
(`pages_right_to_left ? ncol - 1 - col : col`, `:285`/`:524`), while
`get_cell_pos`/`get_cell_size` read `col_widths[col]` with the unmirrored
column (`:578`, `:602`). Page `p` sits in logical column `(p + c0 - 1) % cols`
(`c0` = first page column, 1-based); each slot `s` is given the width of the
logical column it holds, so a page whose width is stored in one slot but
queried from another shows up as a wrong value. The invariant is checked for
every page, every column count in `1..MaxCols`, every `c0` and both reading
directions, in one run.

`GridRtlMapping-single.cfg` (`MaxCols = 1`) is the boundary check: with one
column the mirror is the identity by definition, so it only shows the model is
consistent there. The real sanity check is `GridRtlMapping-ltr.cfg`
(`MaxCols = 2`, invariant `MappedCorrectlyLtr`): left-to-right has no mirror,
so multi-column LTR must map correctly - this isolates the `MappedCorrectly`
failure to the RTL mirror, not to the grid arithmetic.
`GridRtlMapping-ltr4.cfg` extends that to the model's full 4 columns.

`GridRtlMapping-rtl4.cfg` (`MaxCols = 4`) records the RTL counterexample at
the full width: TLC reports `MappedCorrectly` violated. BFS's first witness is
`cols = 2, c0 = 1, page = 1, rtl = TRUE` (the same shape as the `MaxCols = 3`
run), and a scratch copy with `Cols` fixed to `{4}` gives the 4-column witness
`cols = 4, c0 = 1, page = 1, rtl = TRUE`: page 1's width is stored in slot 2
but queried from slot 1.

### `tla/GridMonitorLifetime.tla`

Models the lifetime of the monitor `items-changed` handler (M15). The handler
is connected to the `GdkDisplay` monitor model with `zathura` as user data
(`zathura/zathura.c:234-236`); `cb_destroy` NULLs `session->gtk.window`
(`callbacks.c:41-44`); `zathura_free` disconnects only while that pointer is
non-NULL (`:500-505`). The model checks `HandlerSafe` - a connected handler
implies `zathura` is still alive, since the next `items-changed` would
dereference it. TLC finds the trace **Connect -> DestroyWindow ->
FreeZathura**: destroying the window first makes the disconnect a no-op, so
the handler stays armed with dangling user data (a use-after-free on the next
monitor event). With no window destroy before the free, the handler is
disconnected and the invariant holds.

## How to run

```sh
cd proofs/tla
tlc -metadir /tmp/tla-metadir -config SearchPageIndex.cfg SearchPageIndex.tla
tlc -metadir /tmp/tla-md-spi-large -config SearchPageIndex-large.cfg SearchPageIndex.tla
tlc -metadir /tmp/tla-metadir-select -config SearchSelectTarget.cfg SearchSelectTarget.tla
tlc -metadir /tmp/tla-md-sst-n4 -config SearchSelectTarget-N4.cfg SearchSelectTarget.tla
tlc -metadir /tmp/tla-md-sst-n3m3 -config SearchSelectTarget-N3M3.cfg SearchSelectTarget.tla
tlc -metadir /tmp/tla-md-gridrtl -config GridRtlMapping.cfg GridRtlMapping.tla
tlc -metadir /tmp/tla-md-gridrtl-single -config GridRtlMapping-single.cfg GridRtlMapping.tla
tlc -metadir /tmp/tla-md-gridrtl-ltr -config GridRtlMapping-ltr.cfg GridRtlMapping.tla
tlc -metadir /tmp/tla-md-gridrtl-ltr4 -config GridRtlMapping-ltr4.cfg GridRtlMapping.tla
tlc -metadir /tmp/tla-md-gridrtl-rtl4 -config GridRtlMapping-rtl4.cfg GridRtlMapping.tla
tlc -metadir /tmp/tla-md-monlife -config GridMonitorLifetime.cfg GridMonitorLifetime.tla
```

Results on this tree (2026-12-22, GridRtlMapping 2026-12-23):

| Config | Constants | Result |
|---|---|---|
| `SearchPageIndex.cfg` | `N=4, MaxI=8` | 72 states generated, 72 distinct, 0 left on queue; no error |
| `SearchPageIndex-large.cfg` | `N=16, MaxI=64` | 2080 states generated, 2080 distinct, 0 left on queue; depth 65; no error |
| `SearchSelectTarget.cfg` | `N=3, MaxResults=2` | 139968 generated, 69984 distinct, 0 left on queue; no error |
| `SearchSelectTarget-N4.cfg` | `N=4, MaxResults=2` | 3359232 generated, 1679616 distinct, 0 left on queue; 24 s; no error |
| `SearchSelectTarget-N3M3.cfg` | `N=3, MaxResults=3` | 786432 generated, 393216 distinct, 0 left on queue; 4 s; no error |
| `GridRtlMapping.cfg` | `Pages={1..5}, MaxCols=3` | **invariant `MappedCorrectly` violated**: `cols=2, c0=1, page=1, rtl=TRUE` (stored in slot 0, queried at slot 1) - confirms M6 |
| `GridRtlMapping-single.cfg` | `Pages={1..5}, MaxCols=1` | 20 generated, 10 distinct, 0 left on queue; no error (mirror is the identity) |
| `GridRtlMapping-ltr.cfg` | `Pages={1..5}, MaxCols=2` | invariant `MappedCorrectlyLtr`: no error - multi-column LTR is correct, so the failure above is the RTL mirror |
| `GridRtlMapping-ltr4.cfg` | `Pages={1..7}, MaxCols=4` | 280 generated, 140 distinct, 0 left on queue; 1 s; no error - LTR correct up to the model's max of 4 columns |
| `GridRtlMapping-rtl4.cfg` | `Pages={1..7}, MaxCols=4` | **invariant `MappedCorrectly` violated**: first BFS witness `cols=2, c0=1, page=1, rtl=TRUE`; with `Cols={4}` fixed in a scratch copy, `cols=4, c0=1, page=1, rtl=TRUE` (stored in slot 2, queried at slot 1) |
| `GridMonitorLifetime.cfg` | `MaxEvents=2` | **invariant `HandlerSafe` violated**: `Connect -> DestroyWindow -> FreeZathura` leaves the handler connected with `zathura_alive=FALSE` - confirms M15 |

## CBMC pilot - rectangle math (harness-limited)

`cbmc/rect_cut_harness.c` copies `cmp_point` .. `cut_rectangle` verbatim from
`zathura/utils.c` and replaces GLib/girara with minimal stubs (a fixed-array
list, `malloc`/`free`, an allocation that is assumed to succeed). It asserts,
for every cell the algorithm appends, that the cell is inside the input
rectangle, is non-empty, and that the appended areas sum to the input area.

Attempts and outcome:

```sh
cbmc --unwind 4 --bounds-check cbmc/rect_cut_harness.c
# -> does not finish within 100 s (SAT reduction of the double bit-blast)
cbmc --unwind 4 -DCONCRETE_INSTANCE cbmc/rect_cut_harness.c
# -> concrete 2x2 rectangle + one interior point, every assertion named:
#    still does not finish within 100 s, even with --property selecting only
#    the area assertion and with --object-bits 4/6/8
```

What blocked a closed proof, in order:

1. `__builtin_floor/__builtin_ceil` have no body in CBMC; the harness models
   `floor`/`ceil` as the identity, valid on the harness domain of
   integer-valued doubles (the only domain where `ufloor`/`uceil` are exact).
2. The girara list stub must sort on insertion (the real sorted list does);
   with an append-only stub `xs`/`ys` are out of order and the area assertion
   legitimately fails - a model artifact, not a zathura bug.
3. With a sorted stub and symbolic list lengths, CBMC's array reasoning plus
   IEEE-754 double arithmetic does not converge: the same harness with a
   smaller grid already times out before reporting all assertions.
4. The concrete instance (`CONCRETE_INSTANCE` main, added 2026-12-23) rules
   out the symbolic grid as the cause: with constant inputs and a bounded
   static heap the formula still blows up during SSA/propositional reduction,
   before any SAT solving. The likely driver is the integer-to-pointer casts
   in the copied code (`append_unique_uint` stores a `uintptr_t` in a
   `void*` list and `cut_rectangle` casts it back): CBMC must consider every
   object for each such pointer. This is a diagnosis, not a proven root cause.

Verdict: **harness-limited / intractable within budget** for this tree. The
harness is kept as a starting point; a future round should rewrite the
coordinates as integers and prove the partition lemma of the algorithm rather
than the floating-point C, or use a tool with a better integer/pointer model.

## CBMC integer model - rectangle partition (PROVED)

`cbmc/rect_cut_int_harness.c` closes the *arithmetic* target that the verbatim
pilot above could not reach. On the integer-valued domain (exactly where
`ufloor`/`uceil`/`double_to_uintptr` are the identity) `cut_rectangle` only
depends on the sets of distinct x/y cut lines, so the harness models those
sets as bitmasks and walks the coordinates in ascending order - the same grid
the C emits - with constant loop bounds. This removes the two things that blew
up the verbatim harness (the `uintptr_t`-in-`void*` casts and the IEEE-754
doubles).

```sh
cd proofs/cbmc
cbmc --unwind 50 --bounds-check rect_cut_int_harness.c
# ** 0 of 92 failed (1 iterations)
# VERIFICATION SUCCESSFUL        (7 min wall, 2026-12-23)
```

Bounds and assumptions: `W = 6` (coordinates in `0..6`), `MAXP = 4` grid
points, `MAXL = 49` output cells; the input rectangle satisfies
`x1 < x2 && y1 < y2` and all coordinates are `<= W`; every point coordinate is
`<= W`. For every such input CBMC proves, over all emitted cells: the cell lies
inside the input rectangle, is non-empty, and the cell areas sum to the input
area; and the emitted cells tile the rectangle exactly (see below), hence are
pairwise disjoint - together an exact partition of the rectangle.
`--unwind 50` covers the `0..W` grid scans and the `MAXL`-bounded loops
(unwinding assertions are checked by `--bounds-check`).

Pairwise disjointness is checked *structurally* instead of with the O(n²)
pair loop: the grid is emitted row-major (x ascending, then y ascending), so
consecutive cells in a row must share their x interval and abut in y, a new
row must abut the previous row in x, start at `rect.y1`, with the previous row
ending at `rect.y2`, and the first cell starts at the rectangle origin while
the last ends at its corner. Together these conditions are exactly an exact
tiling (therefore pairwise disjoint), and the check is O(n), so the formula
stays linear in the number of cells.

History: with the old O(n²) pairwise check, `W = 6, MAXP = 4`
(`cbmc --unwind 50 --bounds-check`, 180 s timeout) did **not** finish - it
stalled in "Running propositional reduction" - so `W = 5` was the largest
bound that closed. With the structural check `W = 6` closes in ~7 min.
`W = 7` (MAXL = 64) was not attempted in this round (time budget); the formula
still grows with the grid scans even though the disjointness check is linear.

Verdict: **PROVED for the integer model**. This is not a refinement proof of
the C: it does not model the double rounding or the pointer casts, so the
verbatim harness remains harness-limited for those. It does establish the
partition lemma of the algorithm itself, which is the arithmetic content the
C implements once coordinates are integral.

The models are not part of the meson build; nothing here is compiled by
`ninja`.
