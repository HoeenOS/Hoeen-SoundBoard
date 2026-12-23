#!/bin/bash
# Builds for Linux: the Arch package, the AppImage and the tar.gz. In the container of the Containerfile:
#   podman build -t hoeen-soundboard-linux build-aux/linux
#   podman run --rm -v .:/source:ro -v ./dist:/dist hoeen-soundboard-linux bash /source/build-aux/linux/build.sh
# The rpm is built on Fedora: build-aux/rpm/build.sh
set -euo pipefail
source=$(cd "$(dirname "$0")/../.." && pwd) out=${1:-/dist} work=${WORK:-/tmp/work}
version=$(cat "$source/VERSION") id=io.github.hoeenos.SoundBoard
name=Hoeen-Sound-Board-$version
mkdir -p "$work" "$out"

# ---------- Arch ----------
arch() {
    mkdir -p "$work/arch"
    cp -r "$source"/{CMakeLists.txt,VERSION,LICENSE,app,build-aux,data,extension,lib,po,src} "$work/arch/"
    chown -R builder "$work/arch"
    (cd "$work/arch/build-aux/arch" && RELEASE=1 PKGDEST="$work/arch" CMAKE_GENERATOR=Ninja \
        setpriv --reuid=builder --regid=builder --init-groups env HOME=/home/builder makepkg --nodeps --force)
    cp "$work/arch"/hoeen-soundboard-"$version"-*.pkg.tar.zst "$out/"
}

# ---------- with everything it needs, for every distribution ----------
bundle() {
    local app=$work/$name-linux-x86_64
    rm -rf "${app:?}"; mkdir -p "$app/bin"
    cmake -S "$source" -B "$work/service" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/ -Wno-dev > /dev/null
    cmake --build "$work/service"
    install -s -m755 "$work/service/hoeen-soundboard-service" "$app/bin/"
    "$source/build-aux/linux/files.sh" "$app" tar
    # not here: the units and the D-Bus file (install.sh writes one), the noise suppression (needs its unit)
    rm -r "$app/lib/systemd" "$app/share/dbus-1" "$app/share/applications" "$app/bin/hoeen-soundboard" \
        "$app/share/hoeen-soundboard/clean-microphone.conf"
    printf 'import sys\nfrom hoeensoundboard.start import main\nsys.exit(main(sys.argv))\n' > "$app/share/hoeen-soundboard/start.py"
    install -Dm644 "$source/LICENSE" "$app/share/licenses/hoeen-soundboard/LICENSE"
    python "$source/build-aux/linux/appdir.py" "$app"
    python -m compileall -q -j 0 --invalidation-mode unchecked-hash -s "$app" "$app"/lib/python3.* "$app/share/hoeen-soundboard"
    cp "$source/data/$id.desktop" "$source/data/icons/hicolor/scalable/apps/$id.svg" "$app/"
    install -m755 "$source"/build-aux/linux/{AppRun,install.sh} "$app/"
    du -sh "$app"
    tar -C "$work" --owner=0 --group=0 -cf - "$(basename "$app")" | gzip -9 > "$out/$name-linux-x86_64.tar.gz" &

    local image=$work/appimage
    rm -rf "${image:?}"; cp -r "$app" "$image"
    rm "$image/install.sh"; ln -s "$id.svg" "$image/.DirIcon"
    echo appimage > "$image/share/hoeen-soundboard/package"
    mksquashfs "$image" "$work/image" -root-owned -noappend -no-progress -quiet -comp zstd -Xcompression-level 19 > /dev/null
    cat /opt/appimage-runtime "$work/image" > "$out/$name-x86_64.AppImage"
    chmod 755 "$out/$name-x86_64.AppImage"
    wait
}

if [ $# -gt 1 ]; then "$2"; else arch; bundle; fi
ls -l "$out"
