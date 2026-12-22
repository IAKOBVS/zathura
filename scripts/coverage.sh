#!/bin/sh
# Build with gcov instrumentation, run the test suite and report line and
# branch coverage with gcovr.
#
# Usage: scripts/coverage.sh [options]
#   -h, --html      also write an HTML report to <builddir>/coverage
#   -t, --text      print the per-file text report instead of only the summary
#   --builddir DIR  coverage build directory (default: build-coverage)
# Any remaining argument is passed to gcovr.
set -eu

srcdir=$(cd "$(dirname "$0")/.." && pwd)
builddir="$srcdir/build-coverage"
html=0
text=0

while [ $# -gt 0 ]; do
  case "$1" in
    -h|--html) html=1; shift ;;
    -t|--text) text=1; shift ;;
    --builddir) builddir=$2; shift 2 ;;
    *) break ;;
  esac
done

if [ ! -f "$builddir/build.ninja" ]; then
  meson setup "$builddir" "$srcdir" -Db_coverage=true
fi

meson compile -C "$builddir"
# run serially: parallel test processes race when merging the shared .gcda files
meson test -C "$builddir" --num-processes 1 --print-errorlogs

gcovr_args="--branch --exclude build.*/ --exclude tests/ --exclude subprojects/"
if [ "$text" -eq 1 ]; then
  # shellcheck disable=SC2086
  gcovr -r "$srcdir" "$builddir" $gcovr_args "$@"
else
  # shellcheck disable=SC2086
  gcovr -r "$srcdir" "$builddir" $gcovr_args --txt-summary "$@"
fi

if [ "$html" -eq 1 ]; then
  # shellcheck disable=SC2086
  gcovr -r "$srcdir" "$builddir" $gcovr_args --html-details "$builddir/coverage/index.html" "$@"
  printf '\nHTML report written to %s\n' "$builddir/coverage/index.html"
fi
