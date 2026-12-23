#!/bin/bash
# Puts everything but the compiled parts in its place, for every Linux package:
#   files.sh PREFIX [KIND]     PREFIX: the package's /usr; KIND: the package comes from GitHub's releases and gets its
#                              updates there (pacman, rpm, appimage, tar)
set -euo pipefail
to=$1 kind=${2:-}
source=$(cd "$(dirname "$0")/../.." && pwd)
share=$to/share/hoeen-soundboard id=io.github.hoeenos.SoundBoard

install -Dm644 -t "$share/hoeensoundboard" "$source"/app/hoeensoundboard/{*.py,style.css}
install -Dm644 -t "$share" "$source/VERSION" "$source/data/clean-microphone.conf"
[ -z "$kind" ] || echo "$kind" > "$share/package"
install -Dm755 "$source/app/hoeen-soundboard" "$to/bin/hoeen-soundboard"
"$source/po/build.sh" "$to/share/locale"

install -Dm644 -t "$to/share/gnome-shell/extensions/soundboard-hoeen@hoeenos" "$source"/extension/{extension.js,metadata.json}
install -Dm644 -t "$to/share/applications" "$source/data/$id.desktop"
install -Dm644 -t "$to/share/dbus-1/services" "$source/data/$id.Service.service"
install -Dm644 -t "$to/lib/systemd/user" "$source"/data/hoeen-{soundboard,clean-microphone}.service
install -Dm644 -t "$to/share/icons/hicolor/scalable/apps" "$source/data/icons/hicolor/scalable/apps/$id.svg"
for lib in fancypp json lockpp miniaudio; do
    install -Dm644 "$source/lib/$lib"/LICENSE* "$to/share/licenses/hoeen-soundboard/LICENSE.$lib"
done
