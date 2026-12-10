#!/bin/sh
# Usage: ./bin/make.sh [--release]
#
# Without option: builds bin/mrswitcher (GUI, needs FLTK 1.4) and
# bin/mrswitcher-cli on Linux and macOS.
#
# --release: builds a distributable package of this system in bin/release/,
# from a clean copy of the sources (the working folder is not touched):
#   Linux: mrswitcher-VERSION-linux-ARCH.tar.gz
#          (FLTK linked statically, udev rule, README, licence)
#   macOS: mrswitcher-VERSION-macos-ARCH.zip ("universal" for arm64 + x86_64)
#          (MrSwitcher.app, mrswitcher-cli, README, licence)
# Set FLTK_CONFIG to use a specific FLTK, and ARCH_FLAGS for extra compiler
# flags (the GitHub Actions macOS build uses both for a universal build).
set -e
cd "$(dirname "$0")/.."
root=$(pwd)

case "$(uname -s)" in
    Darwin) os=macos; hint="xcode-select --install && brew install fltk" ;;
    *)      os=linux; hint="sudo apt install build-essential libudev-dev libfltk1.4-dev" ;;
esac
if ! command -v make >/dev/null 2>&1 || ! command -v cc >/dev/null 2>&1; then
    echo "make and a C compiler are required. Install them with:" >&2
    echo "  $hint" >&2
    exit 1
fi

if [ "$1" != "--release" ]; then
    make clean
    make
    for f in bin/mrswitcher bin/mrswitcher-cli; do
        [ -x "$f" ] && echo "Built $root/$f"
    done
    if [ ! -x bin/mrswitcher ]; then
        echo "Graphical tool not built: FLTK 1.4 (fltk-config) was not found. Install it with:" >&2
        echo "  $hint" >&2
    fi
    exit 0
fi

# ---------------------------------------------------------------- release
version=$(sed -n 's/^#define MSW_VERSION *"\(.*\)".*/\1/p' src/version.h | tr -d '\r')
[ -n "$version" ] || { echo "Cannot read MSW_VERSION from src/version.h" >&2; exit 1; }
fltk_config=${FLTK_CONFIG:-fltk-config}
if ! command -v "$fltk_config" >/dev/null 2>&1; then
    echo "A release needs the graphical tool: FLTK 1.4 (fltk-config) was not found." >&2
    echo "  $hint" >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
src="$work/src"
mkdir -p "$src" "$root/bin/release"

# Clean copy of the sources: tracked and new files, without ignored ones.
git ls-files -co --exclude-standard | grep -v '^bin/release/' \
    | tar -cf - -T - | (cd "$src" && tar -xf -)

cd "$src"
make clean >/dev/null
make FLTK_CONFIG="$fltk_config" FLTK_STATIC=1 ARCH_FLAGS="$ARCH_FLAGS" all test strip

if [ "$os" = linux ]; then
    name="mrswitcher-$version-linux-$(uname -m)"
    pkg="$work/pkg/$name"
    mkdir -p "$pkg"
    cp bin/mrswitcher bin/mrswitcher-cli dist/linux/60-mrswitcher.rules LICENSE.txt README.md "$pkg/"
    chmod 755 "$pkg" "$pkg/mrswitcher" "$pkg/mrswitcher-cli"
    chmod 644 "$pkg/60-mrswitcher.rules" "$pkg/LICENSE.txt" "$pkg/README.md"
    out="$root/bin/release/$name.tar.gz"
    rm -f "$out"
    tar --owner=0 --group=0 -czf "$out" -C "$work/pkg" "$name"
else
    # Re-sign after strip: arm64 programs must carry a valid (ad hoc) signature.
    codesign --force -s - bin/mrswitcher bin/mrswitcher-cli
    archs=$(lipo -archs bin/mrswitcher-cli)
    case "$archs" in
        *arm64*x86_64*|*x86_64*arm64*) arch=universal ;;
        *) arch=$archs ;;
    esac
    if otool -L bin/mrswitcher bin/mrswitcher-cli | grep -q -e /opt/homebrew -e /usr/local; then
        echo "Warning: the programs use Homebrew libraries and will not run on Macs without them." >&2
        echo "         Build FLTK with its bundled image libraries, as .github/workflows/macos.yml does." >&2
    fi
    name="mrswitcher-$version-macos-$arch"
    pkg="$work/pkg/$name"
    app="$pkg/MrSwitcher.app/Contents"
    mkdir -p "$app/MacOS" "$app/Resources"
    cp bin/mrswitcher "$app/MacOS/mrswitcher"
    icon=
    if sips -s format icns res/mainicon.ico --out "$app/Resources/MrSwitcher.icns" >/dev/null 2>&1; then
        icon="<key>CFBundleIconFile</key><string>MrSwitcher</string>"
    fi
    copyright=$(sed -n 's/^#define MSW_COPYRIGHT *"\(.*\)".*/\1/p' src/version.h | tr -d '\r')
    cat > "$app/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key><string>MrSwitcher</string>
    <key>CFBundleDisplayName</key><string>Mr.Switcher</string>
    <key>CFBundleIdentifier</key><string>com.retronicdesign.mrswitcher</string>
    <key>CFBundleExecutable</key><string>mrswitcher</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>$version</string>
    <key>CFBundleVersion</key><string>$version</string>
    <key>LSMinimumSystemVersion</key><string>11.0</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>NSHumanReadableCopyright</key><string>$copyright. Licensed under the GNU GPL v3.</string>
    $icon
</dict>
</plist>
EOF
    codesign --force -s - "$pkg/MrSwitcher.app"
    cp bin/mrswitcher-cli LICENSE.txt README.md "$pkg/"
    chmod 644 "$pkg/LICENSE.txt" "$pkg/README.md"
    out="$root/bin/release/$name.zip"
    rm -f "$out"
    (cd "$work/pkg" && ditto -c -k --keepParent "$name" "$out")
fi
echo "Built $out"
