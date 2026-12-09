#!/bin/sh
# Usage: ./bin/make.sh
# Builds bin/mrswitcher (GUI, needs FLTK 1.4) and bin/mrswitcher-cli on Linux and macOS.
set -e
cd "$(dirname "$0")/.."

case "$(uname -s)" in
    Darwin) hint="xcode-select --install && brew install fltk" ;;
    *)      hint="sudo apt install build-essential libudev-dev libfltk1.4-dev" ;;
esac
if ! command -v make >/dev/null 2>&1 || ! command -v cc >/dev/null 2>&1; then
    echo "make and a C compiler are required. Install them with:" >&2
    echo "  $hint" >&2
    exit 1
fi

make clean
make

for f in bin/mrswitcher bin/mrswitcher-cli; do
    [ -x "$f" ] && echo "Built $(pwd)/$f"
done
if [ ! -x bin/mrswitcher ]; then
    echo "Graphical tool not built: FLTK 1.4 (fltk-config) was not found. Install it with:" >&2
    echo "  $hint" >&2
fi
