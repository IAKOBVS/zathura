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
was piloted for the rectangle math (see below); it does not close there.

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

## How to run

```sh
cd proofs/tla
tlc -metadir /tmp/tla-metadir -config SearchPageIndex.cfg SearchPageIndex.tla
tlc -metadir /tmp/tla-md-spi-large -config SearchPageIndex-large.cfg SearchPageIndex.tla
tlc -metadir /tmp/tla-metadir-select -config SearchSelectTarget.cfg SearchSelectTarget.tla
tlc -metadir /tmp/tla-md-sst-n4 -config SearchSelectTarget-N4.cfg SearchSelectTarget.tla
```

Results on this tree (2026-12-22):

| Config | Constants | Result |
|---|---|---|
| `SearchPageIndex.cfg` | `N=4, MaxI=8` | 72 states generated, 72 distinct, 0 left on queue; no error |
| `SearchPageIndex-large.cfg` | `N=16, MaxI=64` | 2080 states generated, 2080 distinct, 0 left on queue; depth 65; no error |
| `SearchSelectTarget.cfg` | `N=3, MaxResults=2` | 139968 generated, 69984 distinct, 0 left on queue; no error |
| `SearchSelectTarget-N4.cfg` | `N=4, MaxResults=2` | 3359232 generated, 1679616 distinct, 0 left on queue; 24 s; no error |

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

Verdict: **harness-limited / intractable within budget** for this tree. The
harness is kept as a starting point; a future round should either reduce the
grid to a concrete rectangle and prove one instance per run, or rewrite the
coordinates as integers and prove the partition lemma of the algorithm rather
than the floating-point C.

The models are not part of the meson build; nothing here is compiled by
`ninja`.
