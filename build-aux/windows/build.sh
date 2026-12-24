#!/bin/bash
# Builds the Windows version: the program's folder and its installer. On Linux, in the container of the Containerfile:
#   podman build -t hoeen-soundboard-windows build-aux/windows
#   podman run --rm -v .:/source:ro -v ./dist:/dist hoeen-soundboard-windows bash /source/build-aux/windows/build.sh
set -euo pipefail
source=$(cd "$(dirname "$0")/../.." && pwd) out=${1:-/dist} work=${WORK:-/tmp/work} msys=/win/ucrt64
version=$(cat "$source/VERSION")
app=$work/app
rm -rf "${work:?}/app"; mkdir -p "$app/bin" "$app/share/hoeen-soundboard" "$work/res" "$out"

# the icon, in the sizes Windows asks for
for size in 16 24 32 48 64 128 256; do
    rsvg-convert -w $size -h $size "$source/data/icons/hicolor/scalable/apps/io.github.hoeenos.SoundBoard.svg" \
        -o "$work/res/$size.png"
done
magick "$work"/res/{16,24,32,48,64,128,256}.png "$work/res/soundboard.ico"
cp "$source"/build-aux/windows/*.{rc,manifest} "$work/res/"

export PKG_CONFIG_LIBDIR=$msys/lib/pkgconfig PKG_CONFIG_SYSROOT_DIR=/win
cmake -S "$source" -B "$work/service" -G Ninja -DCMAKE_BUILD_TYPE=Release -DHOEEN_RESOURCES="$work/res" \
    -DCMAKE_TOOLCHAIN_FILE="$source/build-aux/windows/toolchain.cmake" -Wno-dev > "$work/cmake.log" \
    || { cat "$work/cmake.log"; exit 1; }
cmake --build "$work/service"
cp "$work/service/hoeen-soundboard-service.exe" "$app/bin/"

python=$(basename "$(ls $msys/bin/libpython3.??.dll)")
x86_64-w64-mingw32-windres -DVERSION_NUMBERS="${version//./,}" -I "$work/res" "$work/res/launcher.rc" "$work/launcher.o"
x86_64-w64-mingw32-gcc -O2 -Wall -municode -mwindows -DPYTHON_DLL="L\"$python\"" "$source/build-aux/windows/launcher.c" \
    "$work/launcher.o" -o "$app/Sound Board.exe" -lshell32 -lole32 -luuid
# the virtual microphone: VB-CABLE's own package, not changed, and what sets it up
x86_64-w64-mingw32-windres -DVERSION_NUMBERS="${version//./,}" -I "$work/res" "$work/res/virtual-microphone.rc" "$work/virtual-microphone.o"
x86_64-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wextra -municode -mwindows -fno-exceptions -fno-rtti -static \
    "$source/build-aux/windows/virtual-microphone.cpp" "$work/virtual-microphone.o" -o "$app/bin/virtual-microphone.exe" \
    -lole32 -luuid -lshell32 -ladvapi32
x86_64-w64-mingw32-strip "$app/Sound Board.exe" "$app"/bin/{hoeen-soundboard-service,virtual-microphone}.exe
cp -r /win/vb-cable "$app/share/vb-cable"

share=$app/share/hoeen-soundboard
cp -r "$source/app/hoeensoundboard" "$share/"
rm -rf "$share/hoeensoundboard/__pycache__"
cp "$source/VERSION" "$share/"
echo windows > "$share/package"
cp -r "$source/data/theme" "$share/theme"
rm "$share/theme/make.py"
printf 'import sys\nfrom hoeensoundboard.start import main\nsys.exit(main(sys.argv))\n' > "$share/start.py"
"$source/po/build.sh" "$app/share/locale"
install -Dm644 -t "$app/share/icons/hicolor/scalable/apps" "$source"/data/icons/hicolor/scalable/apps/*.svg
install -Dm644 "$source/LICENSE" "$app/share/licenses/hoeen-soundboard/LICENSE"

python3 "$source/build-aux/windows/collect.py" $msys "$app" "$app/bin/hoeen-soundboard-service.exe"
find "$app" -name '*.dll' -o -name '*.pyd' | xargs x86_64-w64-mingw32-strip --strip-unneeded 2> /dev/null || true

# compiled ahead: the installed folder isn't written to
export WINEDEBUG=-all WINEPREFIX=$work/wine WINEDLLOVERRIDES='mscoree,mshtml='
wineboot --init > /dev/null 2>&1
WINEPATH="Z:$msys/bin" PYTHONHOME="Z:$msys" wine $msys/bin/python.exe -m compileall -q -j 4 --invalidation-mode unchecked-hash \
    -s "Z:$app" "Z:$app/lib" "Z:$app/share/hoeen-soundboard" > "$work/compile.log" 2>&1 || cat "$work/compile.log"

du -sh "$app" | cut -f1
python3 "$source/build-aux/windows/texts.py" "$app/share/locale" "$work/texts.nsh"
installer="$out/Hoeen-Sound-Board-$version-windows-setup.exe"
WINEPATH="Z:$msys/bin" NSISDIR="Z:$msys/share/nsis" wine $msys/bin/makensis.exe -V2 -DVERSION="$version" -DTEXTS="Z:${work//\//\\}\\texts.nsh" -DICON="Z:$work/res/soundboard.ico" \
    -DFILES="Z:$app" -DOUT="Z:$installer" "Z:$source/build-aux/windows/installer.nsi"
wineserver -w
ls -l "$installer"
