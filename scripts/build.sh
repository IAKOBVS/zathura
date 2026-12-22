#!/bin/sh
# Build zathura with meson/ninja, optionally installing it to
# ~/.local/bin/scripts.
#
# Usage: scripts/build.sh [options] [-- meson-setup-args]
#
# Options:
#   -j N        parallel jobs (passed to ninja; default: ninja's own default)
#   -t, --test  run the test suite after building
#   -f, --format
#               run the clang-format check after building
#   -i, --install
#               install zathura, zathura-sandbox and this script
#               (as zathura-build) into $INSTALL_DIR
#   -c, --clean remove the build directory first
#   -h, --help  show this help
#
# Environment:
#   BUILD_DIR    build directory (default: build)
#   INSTALL_DIR  install directory for -i (default: ~/.local/bin/scripts)
#
# Examples:
#   scripts/build.sh                 # incremental build
#   scripts/build.sh -j 4 -t         # 4 jobs, then run the tests
#   scripts/build.sh -i              # build and install to ~/.local/bin/scripts
#   scripts/build.sh -c -- -Dshell-completions=disabled
#                                    # clean reconfigure with extra meson args
set -eu

builddir=${BUILD_DIR:-build}
install_dir=${INSTALL_DIR:-$HOME/.local/bin/scripts}
script_path=$(readlink -f "$0")
jobs=
run_tests=0
run_format=0
do_install=0
do_clean=0

usage() {
	cat <<'EOF'
Usage: scripts/build.sh [options] [-- meson-setup-args]

Build zathura with meson/ninja.

Options:
  -j N          parallel jobs (passed to ninja)
  -t, --test    run the test suite after building
  -f, --format  run the clang-format check after building
  -i, --install install zathura, zathura-sandbox and this script
                (as zathura-build) into $INSTALL_DIR
  -c, --clean   remove the build directory first
  -h, --help    show this help

Environment:
  BUILD_DIR     build directory (default: build)
  INSTALL_DIR   install directory for -i (default: ~/.local/bin/scripts)

Examples:
  scripts/build.sh                       # incremental build
  scripts/build.sh -j 4 -t               # 4 jobs, then run the tests
  scripts/build.sh -i                    # build and install
  scripts/build.sh -c -- -Dshell-completions=disabled
                                         # clean reconfigure with extra args
EOF
}

while [ $# -gt 0 ]; do
	case $1 in
	-j)
		[ $# -ge 2 ] || {
			echo "build.sh: -j needs an argument" >&2
			exit 2
		}
		jobs=$2
		shift 2
		;;
	-j*)
		jobs=${1#-j}
		shift
		;;
	-t | --test)
		run_tests=1
		shift
		;;
	-f | --format)
		run_format=1
		shift
		;;
	-i | --install)
		do_install=1
		shift
		;;
	-c | --clean)
		do_clean=1
		shift
		;;
	-h | --help)
		usage
		exit 0
		;;
	--)
		shift
		break
		;;
	*)
		echo "build.sh: unknown option: $1" >&2
		usage >&2
		exit 2
		;;
	esac
done

if [ "$do_clean" = 1 ]; then
	rm -rf "$builddir"
fi

if [ ! -f "$builddir/build.ninja" ]; then
	meson setup "$builddir" "$@"
elif [ $# -gt 0 ]; then
	echo "build.sh: build dir already configured; ignoring meson args: $*" >&2
fi

if [ -n "$jobs" ]; then
	ninja -C "$builddir" -j "$jobs"
else
	ninja -C "$builddir"
fi

if [ "$run_format" = 1 ]; then
	ninja -C "$builddir" clang-format-check
fi

if [ "$run_tests" = 1 ]; then
	meson test -C "$builddir"
fi

if [ "$do_install" = 1 ]; then
	install -d "$install_dir"
	install -m 755 "$builddir/zathura" "$builddir/zathura-sandbox" "$install_dir/"
	install -m 755 "$script_path" "$install_dir/zathura-build"
	echo "installed zathura, zathura-sandbox, zathura-build to $install_dir"
fi
