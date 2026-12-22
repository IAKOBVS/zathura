# fuzz

libFuzzer harness for the pure helpers of `zathura/utils.c`. It is **not**
part of the meson build; build it with `fuzz/build.sh`, which reuses the
compile flags and link libraries of the existing `build/` tree (and
`build-coverage/` for gcov) instead of keeping a second flag list.

## Target

`fuzz_utils.c` - first input byte selects the operation, the rest
parameterises it:

| op | functions |
|---|---|
| 0 | `zathura_text_match` (`zathura/utils.c:31`) |
| 1 | `search_page_index` (`:832`) - also checks range, period and `i == 0` |
| 2 | `parse_search_limit` (`:803`), `search_limit_stops` (`:819`) |
| 3 | `search_select_target` (`:870`) - also checks the returned page/index bounds |
| 4 | `find_first_page_column` (`:586`), `increment_first_page_column` (`:604`) |
| 5 | `flatten_rectangles` (`:791`) |

Semantic properties are asserted with `abort()` so a violation is reported as
a fuzzer crash, not silently ignored.

## Seeds

`make-seeds.sh` regenerates `seeds/` from the cases in `tests/test_utils.c`
(exact/prefix/substring/subsequence text matches, invalid UTF-8, forward and
backward page indexing, every search limit, cross-page and new-search target
selection, first-page column lists, overlapping/NaN/negative rectangles).

## Usage

```sh
fuzz/make-seeds.sh           # (re)generate seeds/
fuzz/build.sh build          # build fuzz/out/fuzz_utils
fuzz/build.sh run [secs]     # fuzz fuzz/corpus for N seconds (default 15)
fuzz/build.sh cov [dir]      # gcov line/branch report for utils.c after
                             # running every input in dir (default seeds/)
```

A 20 s campaign ran ~5.8M inputs and added 10 corpus units; no crash was
found. `out/` and `corpus/` are ignored by `fuzz/.gitignore`.

## Coverage (gcov, `zathura/utils.c`, branch report)

| corpus | lines | branches |
|---|---|---|
| before: `seeds/` only | 31.0% (202/652) | 26.0% (130/500) |
| after: `corpus/` from the 20 s campaign | 33.1% (216/652) | 30.2% (151/500) |

The file total includes all the non-pure `utils.c` code (GTK/zathura
instance helpers, index model, clipboard, tracking, ...), which this harness
cannot reach. Within the fuzzed functions the remaining unhit arms are:

| Location | Classification |
|---|---|
| `utils.c:39` casefold-failure return | harness-limited: needs input where `g_utf8_casefold` returns NULL; the invalid-UTF-8 seed did not trigger it with this GLib |
| `utils.c:65` subsequence-miss return | reachable, not hit by the bounded campaign |
| `utils.c:548`, `:565` NULL guards of static helpers | unreachable through the public API (callers guarantee non-NULL) |
| `utils.c:589-590` `g_return_val_if_fail` guards | defensive; deliberately not called (they log GLib criticals) |
| `utils.c:647` extension-loop branch | partially taken; the `size == 0` / `size > 0` ternary is covered only one way per run |
| `utils.c:652-657` `parse_color` | GTK/GdkRGBA dependent, outside the pure harness |
| `utils.c:731` `g_try_malloc` failure | OOM only; needs a fail-point allocator |
| `utils.c:737` duplicate-point branch | reachable with duplicate rectangle corners; not hit |
| `utils.c:816` `parse_search_limit` fallback | reachable (`"bogus"` with non-NULL out); the harness currently passes NULL out for `"bogus"` and returns at `:805` |
| `utils.c:829` `g_assert_not_reached` | unreachable for a valid `zathura_search_limit_t` |
| `utils.c:852-853` `search_results_stale` | pure but outside the fuzzed target set |
| `utils.c:856-868` `search_page_flags` | needs a `zathura_t` (GTK instance), not pure |
| `utils.c:898-911` new-search wrap branches | reachable; the campaign did not construct the needed page states |
| `utils.c:920-924` advance-within-page branches | reachable; not hit after corpus pruning |

The harness is the only thing added; no production file is touched.
