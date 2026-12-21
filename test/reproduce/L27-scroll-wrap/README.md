# L27 - scroll-wrap PREVIOUS arithmetic: mixed signed/unsigned modulo

## Finding

From `projects/IMPROVEMENT-PLAN.md` (L27, "scroll-wrap negative modulo").

- Code: `zathura/shortcuts.c:667-701` (`sc_navigate`), expression at
  `zathura/shortcuts.c:693`:
  `new_page = (new_page + number_of_pages - t) % number_of_pages;`
- Downstream: `page_set(zathura, new_page)` at `zathura/shortcuts.c:704`,
  `zathura/zathura.c:1486-1509` (`page_set` takes `unsigned int`).

## Expected vs actual

With `scroll-wrap` enabled, PREVIOUS by `t` pages from page `p` on `N` pages
should land on `((p - t) % N + N) % N`.

| N | p | t | expected | actual |
|---|---|---|---|---|
| 10 | 0 | 12 | 8 | 4 |
| 10 | 0 | 15 | 5 | 1 |
| 10 | 3 | 25 | 8 | 4 |
| 3 | 0 | 5 | 1 | 2 |
| 3 | 1 | 7 | 0 | 1 |

The finding's wording ("goes negative for `t > page + pages`") is not what
happens with the current types: the expression is evaluated in `unsigned int`,
so it wraps instead of going negative and the result is always in
`[0, N-1]`. The navigation is silently wrong rather than silently dropped.
The "negative index" variant only occurs if `t` were signed (then
`page_set((unsigned)-2)` would look up a nonexistent page and `page_set` would
return false silently).

## Exact commands

```sh
Z=/home/james/.local/src/iakobvs-workspace/zathura
O=/tmp/opencode/zathura-repro
cc -O0 -g -std=gnu11 $Z/test/reproduce/L27-scroll-wrap/repro.c -o $O/l27
$O/l27
```

`repro.c` copies the expression verbatim with the exact types of
`sc_navigate` (`int number_of_pages`, `int new_page`, `unsigned int t`).

## Observed output

```
pages=10 page=5 t= 3 -> sc_navigate: 2 (page_set(2))  expected: 2
pages=10 page=5 t=10 -> sc_navigate: 5 (page_set(5))  expected: 5
pages=10 page=0 t=12 -> sc_navigate: 4 (page_set(4))  expected: 8  MISMATCH
pages=10 page=9 t=12 -> sc_navigate: 7 (page_set(7))  expected: 7
pages=10 page=0 t=15 -> sc_navigate: 1 (page_set(1))  expected: 5  MISMATCH
pages=10 page=3 t=25 -> sc_navigate: 4 (page_set(4))  expected: 8  MISMATCH
pages=10 page=9 t=10 -> sc_navigate: 9 (page_set(9))  expected: 9
pages= 3 page=0 t= 5 -> sc_navigate: 2 (page_set(2))  expected: 1  MISMATCH
pages= 3 page=1 t= 7 -> sc_navigate: 1 (page_set(1))  expected: 0  MISMATCH
```

## Root cause

`t` is `unsigned int`, so in `new_page + number_of_pages - t` the usual
arithmetic conversions turn the whole expression unsigned. When
`t > new_page + number_of_pages` the intermediate wraps to `2^32 - k`, and
`(2^32 - k) % N != (-k) % N` unless `N` divides `2^32`. The result is a
plausible-looking page number, so nothing reports an error.

## Reproducibility

The arithmetic is deterministic and always reproduced. The full
`sc_navigate` path is harness-limited: it needs a `girara_session_t` with
settings plus an open `zathura_document_t` (GTK/UI), so this repro exercises
the exact expression and types but not the session plumbing.

## Suggested fix direction (no code)

Compute the target in signed 64-bit and normalise:
`new_page = ((new_page - (int64_t)t) % N + N) % N;` (guard `N > 0`), or reuse
a single helper for both NEXT and PREVIOUS.
