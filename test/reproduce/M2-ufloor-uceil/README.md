# M2 - `ufloor`/`uceil`: double-to-`uintptr_t` conversion of negative coordinates

## Finding

From `projects/IMPROVEMENT-PLAN.md` (M2). Reproduced under UBSan.

- Code: `zathura/utils.c:678-684` (`ufloor`, `uceil`), used by
  `rectangle_to_points`/`cut_rectangle` at `zathura/utils.c:718-774`
  (first use `zathura/utils.c:731`).

## Expected vs actual

A plugin may report a rectangle with negative/fractional coordinates
(`zathura_rectangle_t` has `double` fields), e.g. `{-10.5, -20.25, 30.0, 40.75}`.
`ufloor(-20.25)` evaluates `floor(-20.25) == -21.0` and implicitly converts it
to `uintptr_t`.

- expected: a defined value (clamped, or keep the geometry in `double`/`int64`)
- actual: undefined behaviour - conversion of -21 to `unsigned long`

## Exact commands

```sh
Z=/home/james/.local/src/iakobvs-workspace/zathura
B=$Z/build
O=/tmp/opencode/zathura-repro
CFLAGS="-O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3)"
LIBS="-Wl,--start-group $B/libzathura.a -lm $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group"

# instrument the real utils.c (the library itself is built without sanitizers)
cc $CFLAGS -fsanitize=undefined,float-cast-overflow -fno-sanitize-recover=all \
  -c $Z/zathura/utils.c -o $O/utils_ubsan.o
cc $CFLAGS -fsanitize=undefined,float-cast-overflow -fno-sanitize-recover=all \
  $Z/test/reproduce/M2-ufloor-uceil/repro.c $O/utils_ubsan.o -o $O/m2 $LIBS
ulimit -c 0; $O/m2
```

## Observed output

```
$ /tmp/opencode/zathura-repro/utils.c:679:10: runtime error: -21 is outside the range of representable values of type 'long unsigned int'
exit=1
```

(`repro.c` only calls `flatten_rectangles()` on a one-rectangle list; the trace
points at `ufloor` in `utils.c:679`.)

## Root cause

`ufloor`/`uceil` return `uintptr_t` and rely on the implicit
floating-to-integer conversion. The C standard makes the conversion undefined
when the truncated value is not representable in the target type; a negative
value is not representable in an unsigned type. The values are then stored in
`zathura_point_t` (`uintptr_t x, y`) and compared/sorted as if they were valid
coordinates, so on top of the UB the geometry is silently mangled.

## Reproducibility

Always (deterministic). Requires sanitizer instrumentation of `utils.c`
because the shipped library/build is not built with UBSan; no document or UI
is needed.

## Suggested fix direction (no code)

Clamp to the representable range before converting (`f <= 0 ? 0 : ...`), or
change the point/comparison types to `int64_t`/`double` and only convert at the
end. Reject NaN/inf as well.
