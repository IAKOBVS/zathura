#!/bin/sh
# Build/run the utils fuzzer. This is deliberately NOT wired into meson.
#
#   fuzz/build.sh build          build the libFuzzer binary            (build/)
#   fuzz/build.sh run [secs]     fuzz the corpus for N seconds         (default 15)
#   fuzz/build.sh cov [dir]      gcov line/branch report for utils.c after
#                               running every input in dir (default seeds/)
#
# Reuses the compile flags and link libraries of the existing meson build
# (build/ for libFuzzer, build-coverage/ for gcov), so there is no second
# hand-maintained flag list.
set -eu

srcdir=$(cd "$(dirname "$0")/.." && pwd)
fuzzdir=$srcdir/fuzz
builddir=${BUILD:-$srcdir/build}
covbuilddir=${COV_BUILD:-$srcdir/build-coverage}
outdir=${OUT:-$fuzzdir/out}
corpus=$fuzzdir/corpus
mkdir -p "$outdir"

# Compile flags of the utils test, minus compiler, depfile flags and source.
compile_flags() {
  ninja -C "$1" -t commands tests/test_utils |
    grep -F -- '-c ../tests/test_utils.c' | head -n 1 |
    sed -E 's#^/usr/bin/ccache ##; s#^[^ ]+ ##; s# -MD -MQ [^ ]+ -MF [^ ]+ -o [^ ]+ -c .*##' |
    tr -d "'"
}

# Everything after "cc -o tests/test_utils tests/test_utils.p/test_utils.c.o".
link_libs() {
  ninja -C "$1" -t commands tests/test_utils | tail -n 1 |
    sed -E 's#^[^ ]+ +-o [^ ]+ [^ ]+ ##'
}

build_fuzz() {
  flags=$(compile_flags "$builddir")
  libs=$(link_libs "$builddir")
  # shellcheck disable=SC2086
  (cd "$builddir" && clang $flags -fsanitize=fuzzer-no-link -c "$fuzzdir/fuzz_utils.c" -o "$outdir/fuzz_utils.o")
  # shellcheck disable=SC2086
  (cd "$builddir" && clang -fsanitize=fuzzer -o "$outdir/fuzz_utils" "$outdir/fuzz_utils.o" $libs)
  echo "built $outdir/fuzz_utils"
}

build_cov() {
  flags=$(compile_flags "$covbuilddir")
  libs=$(link_libs "$covbuilddir")
  # shellcheck disable=SC2086
  (cd "$covbuilddir" && cc $flags -DFUZZ_STANDALONE -c "$fuzzdir/fuzz_utils.c" -o "$outdir/fuzz_utils_cov.o")
  # shellcheck disable=SC2086
  (cd "$covbuilddir" && cc --coverage -o "$outdir/fuzz_utils_cov" "$outdir/fuzz_utils_cov.o" $libs)
  echo "built $outdir/fuzz_utils_cov"
}

seed_corpus() {
  mkdir -p "$corpus"
  for seed in "$fuzzdir"/seeds/*; do
    cp -n "$seed" "$corpus/" 2>/dev/null || true
  done
}

case "${1:-build}" in
build)
  build_fuzz
  ;;
run)
  [ -x "$outdir/fuzz_utils" ] || build_fuzz
  seed_corpus
  "$outdir/fuzz_utils" -max_total_time="${2:-15}" -print_final_stats=1 "$corpus"
  ;;
cov)
  [ -f "$covbuilddir/build.ninja" ] || {
    echo "missing $covbuilddir (run scripts/coverage.sh once)" >&2
    exit 1
  }
  build_cov
  inputs=${2:-$fuzzdir/seeds}
  # only the library's own counters: drop stale data from earlier test runs
  rm -f "$covbuilddir"/libzathura.a.p/*.gcda
  # shellcheck disable=SC2086
  "$outdir/fuzz_utils_cov" "$inputs"/*
  gcovr -r "$srcdir" --filter '.*zathura/utils\.c' --branch --txt-summary "$covbuilddir"
  ;;
*)
  echo "usage: $0 [build|run [secs]|cov [input-dir]]" >&2
  exit 2
  ;;
esac
