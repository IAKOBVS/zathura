#!/bin/sh
# SPDX-License-Identifier: Zlib
# Build and run every standalone reproduction under test/reproduce/.
#
# Binaries, objects and databases are written to $OUT
# (default /tmp/opencode/zathura-repro), never into the repository. Requires
# an already configured build directory (build/libzathura.a).
#
# One line per case:
#   REPRODUCED  the defect documented in <case>/README.md was observed
#   PASS        the repro ran, the documented defect was not observed
#               (probably fixed - update the case README)
#   SKIP        a prerequisite is missing (e.g. running as root)
#   FAIL        the repro itself failed to build or run
#
# Exit status is 0 only when every case is REPRODUCED, i.e. every repro
# behaves as documented.

set -u

Z=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd) || exit 1
B=$Z/build
O=${ZATHURA_REPRO_OUT:-/tmp/opencode/zathura-repro}

mkdir -p "$O" || exit 1

if [ ! -f "$B/libzathura.a" ]; then
  echo "error: $B/libzathura.a is missing - run 'ninja -C build' first" >&2
  exit 1
fi

for pkg in girara gtk4 json-glib-1.0 sqlite3 gdk-pixbuf-2.0 pangocairo libmagic libxxhash synctex; do
  if ! pkg-config --exists "$pkg"; then
    echo "error: pkg-config package '$pkg' not found" >&2
    exit 1
  fi
done

CFLAGS="-O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3)"
LIBS="-Wl,--start-group $B/libzathura.a -lm $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group"

failures=0
report() {
  printf '%-22s %-10s %s\n' "$1" "$2" "$3"
  if [ "$2" != REPRODUCED ]; then
    failures=$((failures + 1))
  fi
}

# L5: increment_first_page_column() wraps a negative step in unsigned
# arithmetic and leaks the parsed settings array.
case_l5() {
  name=L5-first-page-column
  if ! cc $CFLAGS "$Z/test/reproduce/$name/repro.c" -o "$O/l5" $LIBS >"$O/l5.build.log" 2>&1; then
    report "$name" FAIL "build failed, see $O/l5.build.log"
    return
  fi
  out=$("$O/l5" 2>&1)
  v_empty=$(printf '%s\n' "$out" | awk 'NR == 1 {print $NF}')
  v_one=$(printf '%s\n' "$out" | awk 'NR == 2 {print $NF}')

  leaks=not-checked
  if command -v valgrind >/dev/null 2>&1; then
    G_SLICE=always-malloc valgrind --quiet --leak-check=full --show-leak-kinds=definite \
      --errors-for-leak-kinds=definite --error-exitcode=99 \
      "$O/l5" >"$O/l5.valgrind.log" 2>&1
    if [ $? -eq 99 ]; then leaks=leaked; else leaks=clean; fi
  fi

  detail="\"\" -> $v_empty, \"1\" -> $v_one (expected 1:1:2); leaks: $leaks"
  if [ "$v_empty" = 1:1:3 ] && [ "$v_one" = 1:1:3 ] && [ "$leaks" != clean ]; then
    report "$name" REPRODUCED "$detail"
  else
    report "$name" PASS "$detail"
  fi
}

# M2: ufloor()/uceil() convert negative doubles to uintptr_t (UB).
case_m2() {
  name=M2-ufloor-uceil
  san="-fsanitize=undefined,float-cast-overflow -fno-sanitize-recover=all"
  if ! cc $CFLAGS $san -c "$Z/zathura/utils.c" -o "$O/utils_ubsan.o" >"$O/m2.build.log" 2>&1; then
    report "$name" FAIL "utils.c sanitizer build failed, see $O/m2.build.log"
    return
  fi
  if ! cc $CFLAGS $san "$Z/test/reproduce/$name/repro.c" "$O/utils_ubsan.o" -o "$O/m2" $LIBS >>"$O/m2.build.log" 2>&1; then
    report "$name" FAIL "repro build failed, see $O/m2.build.log"
    return
  fi
  out=$( (ulimit -c 0; "$O/m2") 2>&1 )
  rc=$?
  msg=$(printf '%s\n' "$out" | grep -m1 'runtime error' | sed 's/^[^:]*:[0-9]*:[0-9]*: //')
  if [ -n "$msg" ]; then
    report "$name" REPRODUCED "$msg (exit=$rc)"
  elif [ "$rc" -eq 0 ]; then
    report "$name" PASS "no UBSan diagnostic"
  else
    report "$name" FAIL "unexpected failure (exit=$rc): $(printf '%s\n' "$out" | sed -n 1p)"
  fi
}

# H2: a failed schema creation closes the sqlite handle, which is stored in
# the database object and used by the next query.
case_h2() {
  name=H2-readonly-sqlite
  if [ "$(id -u)" -eq 0 ]; then
    report "$name" SKIP "must run as a normal user (root can write the database)"
    return
  fi
  if ! cc $CFLAGS "$Z/test/reproduce/$name/repro.c" -o "$O/h2" $LIBS >"$O/h2.build.log" 2>&1; then
    report "$name" FAIL "build failed, see $O/h2.build.log"
    return
  fi
  rm -f "$O/readonly.db"
  : >"$O/readonly.db" && chmod 0444 "$O/readonly.db"
  out=$( (ulimit -c 0; "$O/h2" "$O/readonly.db") 2>&1 )
  rc=$?
  if printf '%s\n' "$out" | grep -q 'zathura_sqldatabase_new() = 0x' &&
    printf '%s\n' "$out" | grep -q 'bad parameter or other API misuse'; then
    report "$name" REPRODUCED "non-NULL database wraps the closed handle; query fails with SQLITE_MISUSE"
  elif printf '%s\n' "$out" | grep -q 'zathura_sqldatabase_new() = (nil)'; then
    report "$name" PASS "zathura_sqldatabase_new() returns NULL"
  else
    report "$name" FAIL "unexpected output (exit=$rc): $(printf '%s\n' "$out" | sed -n 1p)"
  fi
}

# L27: the scroll-wrap PREVIOUS arithmetic mixes int and unsigned int.
case_l27() {
  name=L27-scroll-wrap
  if ! cc -O0 -g -std=gnu11 "$Z/test/reproduce/$name/repro.c" -o "$O/l27" >"$O/l27.build.log" 2>&1; then
    report "$name" FAIL "build failed, see $O/l27.build.log"
    return
  fi
  out=$("$O/l27" 2>&1)
  mismatches=$(printf '%s\n' "$out" | grep -c MISMATCH)
  if [ "$mismatches" -eq 5 ]; then
    report "$name" REPRODUCED "5 of 9 cases wrap to the wrong page (documented)"
  elif [ "$mismatches" -eq 0 ]; then
    report "$name" PASS "all 9 cases land on the expected page"
  else
    report "$name" FAIL "expected 5 mismatches, got $mismatches"
  fi
}

case_l5
case_m2
case_h2
case_l27

echo
if [ "$failures" -eq 0 ]; then
  echo "all repros behave as documented"
  exit 0
fi
echo "$failures repro(s) do not behave as documented"
exit 1
