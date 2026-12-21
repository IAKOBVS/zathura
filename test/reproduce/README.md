# Standalone reproductions

Self-contained programs that demonstrate findings from
`projects/IMPROVEMENT-PLAN.md` without touching the meson test suite. Each
directory contains a `repro.c` and a `README.md` with the full analysis.

Run all of them (builds and runs in `/tmp/opencode`, nothing is written
inside the repository):

```sh
sh test/reproduce/run-all.sh
```

One line is printed per case (`REPRODUCED`, `PASS`, `SKIP` or `FAIL`); the
script exits 0 only when every case is `REPRODUCED`, i.e. every repro still
behaves as documented below. `PASS` means the documented defect was not
observed (probably fixed - update the case README), `SKIP` means a
prerequisite is missing, `FAIL` means the repro itself could not be built or
run. Scratch output goes to `/tmp/opencode/zathura-repro` (override with
`ZATHURA_REPRO_OUT`).

Prerequisites: a configured build (`build/libzathura.a`, i.e. `ninja -C build`
has run), `cc`, `pkg-config` with the zathura dependencies, and optionally
`valgrind` for the L5 leak check.

## Index

| Case | Finding | Expected | Actual |
|---|---|---|---|
| [`L5-first-page-column`](L5-first-page-column/README.md) | negative modulo in `increment_first_page_column`, leaked settings array | `increment_first_page_column("", 3, -2)` = `1:1:2` (same for `"1"`); parsed array freed | `1:1:3` for both; 116 bytes definitely lost |
| [`M2-ufloor-uceil`](M2-ufloor-uceil/README.md) | `ufloor`/`uceil` cast negative doubles to `uintptr_t` | a defined result for negative rectangle coordinates (clamped, or kept as `double`/`int64`) | UBSan: `-21 is outside the range of representable values of type 'long unsigned int'` |
| [`H2-readonly-sqlite`](H2-readonly-sqlite/README.md) | failed schema creation closes the sqlite handle, which is stored and used anyway | `zathura_sqldatabase_new()` returns `NULL` (or a usable database); no query on a closed connection | non-NULL object wrapping the closed handle; next query fails with `SQLITE_MISUSE` ("bad parameter or other API misuse"), Valgrind reports an invalid read |
| [`L27-scroll-wrap`](L27-scroll-wrap/README.md) | mixed signed/unsigned modulo in the scroll-wrap PREVIOUS arithmetic | `((p - t) % N + N) % N` | unsigned wrap: 5 of 9 table cases land on the wrong page (e.g. `N=10 p=0 t=12` -> 4 instead of 8) |

## Exact commands

Shared setup (matching the per-case READMEs):

```sh
Z=/home/james/.local/src/iakobvs-workspace/zathura
B=$Z/build
O=/tmp/opencode/zathura-repro
mkdir -p $O
CFLAGS="-O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3)"
LIBS="-Wl,--start-group $B/libzathura.a -lm $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group"
```

L5 (value mismatch; add the Valgrind command from the case README for leaks):

```sh
cc $CFLAGS $Z/test/reproduce/L5-first-page-column/repro.c -o $O/l5 $LIBS && $O/l5
```

M2 (needs UBSan instrumentation of `utils.c`):

```sh
cc $CFLAGS -fsanitize=undefined,float-cast-overflow -fno-sanitize-recover=all \
  -c $Z/zathura/utils.c -o $O/utils_ubsan.o
cc $CFLAGS -fsanitize=undefined,float-cast-overflow -fno-sanitize-recover=all \
  $Z/test/reproduce/M2-ufloor-uceil/repro.c $O/utils_ubsan.o -o $O/m2 $LIBS
ulimit -c 0; $O/m2
```

H2 (must run as a normal user, not root):

```sh
cc $CFLAGS $Z/test/reproduce/H2-readonly-sqlite/repro.c -o $O/h2 $LIBS
: > $O/readonly.db && chmod 0444 $O/readonly.db
ulimit -c 0; $O/h2 $O/readonly.db
```

L27 (standalone arithmetic, no library needed):

```sh
cc -O0 -g -std=gnu11 $Z/test/reproduce/L27-scroll-wrap/repro.c -o $O/l27 && $O/l27
```
