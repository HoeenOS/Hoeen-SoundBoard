#!/bin/bash
# Builds the macOS version (dmg) on a Mac with Homebrew and Xcode's command line tools:
#   build-aux/macos/build.sh [FOLDER]
# For Macs with Apple's own chips: Homebrew has no GTK for the older ones any more.
set -euo pipefail
SOURCE=$(cd "$(dirname "$0")/../.." && pwd) out=${1:-dist} WORK=${WORK:-$(mktemp -d)}
export SOURCE WORK HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_INSTALL_CLEANUP=1
MACOSX_DEPLOYMENT_TARGET=$(sw_vers -productVersion | cut -d. -f1).0        # Homebrew's libraries are for this one
export MACOSX_DEPLOYMENT_TARGET
version=$(cat "$SOURCE/VERSION") share=$WORK/share/hoeen-soundboard
mkdir -p "$out" "$share"; out=$(cd "$out" && pwd)

brew install --quiet cmake ninja pkgconf gettext gtk4 libadwaita pygobject3 python@3.14 librsvg adwaita-icon-theme

# the noise suppression, linked into the service
if [ ! -e "$WORK/rnnoise/lib/librnnoise.a" ]; then
    curl -fsSL -o "$WORK/rnnoise.tar.gz" https://github.com/xiph/rnnoise/releases/download/v0.2/rnnoise-0.2.tar.gz
    echo "90fce4b00b9ff24c08dbfe31b82ffd43bae383d85c5535676d28b0a2b11c0d37  $WORK/rnnoise.tar.gz" | shasum -a 256 -c
    tar -xzf "$WORK/rnnoise.tar.gz" -C "$WORK"
    # (its archive lacks this file, which only ARM's part asks for)
    printf '#include "common.h"\n#define OPUS_CLEAR(to, n) RNN_CLEAR(to, n)\n' > "$WORK/rnnoise-0.2/src/os_support.h"
    (cd "$WORK/rnnoise-0.2" && ./configure --quiet --prefix="$WORK/rnnoise" --disable-shared --enable-static \
        --disable-examples --disable-doc && make -s -j4 install CFLAGS='-O2 -w')
fi
export PKG_CONFIG_PATH=$WORK/rnnoise/lib/pkgconfig
cmake -S "$SOURCE" -B "$WORK/service" -G Ninja -DCMAKE_BUILD_TYPE=Release -Wno-dev
cmake --build "$WORK/service"

# the window's files, as on the other systems
cp -r "$SOURCE/app/hoeensoundboard" "$share/"
rm -rf "$share/hoeensoundboard/__pycache__"
cp "$SOURCE/VERSION" "$SOURCE/LICENSE" "$share/"
mkdir "$share/theme"; cp -r "$SOURCE"/data/theme/{*.css,assets,windows-assets} "$share/theme/"
echo macos > "$share/package"
"$SOURCE/po/build.sh" "$WORK/share/locale"

mkdir -p "$WORK/soundboard.iconset"
for size in 16 32 128 256 512; do
    for scale in 1 2; do
        name=$WORK/soundboard.iconset/icon_${size}x$size$([ $scale = 1 ] || echo @2x).png
        rsvg-convert -w $((size * scale)) -h $((size * scale)) -o "$name" \
            "$SOURCE/data/icons/hicolor/scalable/apps/io.github.hoeenos.SoundBoard.svg"
    done
done
iconutil -c icns -o "$WORK/soundboard.icns" "$WORK/soundboard.iconset"

"$(brew --prefix python@3.14)/bin/python3.14" -m venv --system-site-packages "$WORK/venv"
"$WORK/venv/bin/pip" install --quiet pyinstaller==6.22.3
"$WORK/venv/bin/pyinstaller" --noconfirm --log-level WARN --distpath "$WORK/dist" --workpath "$WORK/pyinstaller" \
    "$SOURCE/build-aux/macos/soundboard.spec"
app="$WORK/dist/Sound Board.app"

# the service, an application of its own without a place in the Dock, with the libraries of the window's
helper="$app/Contents/Helpers/Sound Board Service.app/Contents"
mkdir -p "$helper/MacOS" "$helper/Resources"
cp "$WORK/service/hoeen-soundboard-service" "$helper/MacOS/"
cp "$WORK/soundboard.icns" "$helper/Resources/"
cat > "$helper/Info.plist" << PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
    <key>CFBundleIdentifier</key><string>io.github.hoeenos.SoundBoard.Service</string>
    <key>CFBundleName</key><string>Sound Board</string>
    <key>CFBundleExecutable</key><string>hoeen-soundboard-service</string>
    <key>CFBundleIconFile</key><string>soundboard</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>$version</string>
    <key>CFBundleVersion</key><string>$version</string>
    <key>LSMinimumSystemVersion</key><string>$MACOSX_DEPLOYMENT_TARGET</string>
    <key>LSUIElement</key><true/>
    <key>NSMicrophoneUsageDescription</key><string>Your voice goes into the call together with the sounds.</string>
</dict></plist>
PLIST
service="$helper/MacOS/hoeen-soundboard-service"
otool -L "$service" | awk '/homebrew|usr\/local/ {print $1}' | while read -r library; do
    name=$(basename "$library")
    [ -e "$app/Contents/Frameworks/$name" ] || { echo "$name is not in the application" >&2; exit 1; }
    install_name_tool -change "$library" "@executable_path/../../../../Frameworks/$name" "$service"
done

# without a paid certificate: signed by nobody, but whole (Apple's chips run nothing without)
codesign --force --sign - "$app/Contents/Helpers/Sound Board Service.app"
codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app"

rm -rf "$WORK/dmg"; mkdir "$WORK/dmg"
cp -R "$app" "$WORK/dmg/"
ln -s /Applications "$WORK/dmg/Applications"
hdiutil create -quiet -ov -volname "Sound Board" -srcfolder "$WORK/dmg" -format ULFO \
    "$out/Hoeen-Sound-Board-$version-$(uname -m).dmg"
du -sh "$app"; ls -l "$out"
