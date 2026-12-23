#!/bin/bash
# Installs or updates Hoeen Sound Board (the hoeen-soundboard package). Run as your normal user from this folder; it
# asks for your password to install. Log out and back in afterwards once: GNOME Shell finds the extension with the
# shortcuts only when it starts. The folders, volumes and the output app of an installed Soundux are taken over on the
# first start; Soundux itself stays (remove it with "sudo pacman -R soundux").
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
CACHE=${XDG_CACHE_HOME:-$HOME/.cache}/hoeen-soundboard-build
UUID=soundboard-hoeen@hoeenos

if [ "$(id -u)" = 0 ]; then
    echo "Run this as your normal user; it uses sudo itself." >&2
    exit 1
fi

(cd "$HERE/build-aux/arch" && BUILDDIR="$CACHE/build" PKGDEST="$CACHE/pkg" \
    makepkg --force --cleanbuild --syncdeps --install --noconfirm)

# a running service keeps its old code until it starts again (D-Bus starts it when it is needed)
systemctl --user daemon-reload
systemctl --user stop hoeen-soundboard.service 2> /dev/null || true

enabled=$(gsettings get org.gnome.shell enabled-extensions)
if [[ $enabled != *"'$UUID'"* ]]; then
    if [[ $enabled == "@as []" || $enabled == "[]" ]]; then
        enabled="['$UUID']"
    else
        enabled="${enabled%]}, '$UUID']"
    fi
    gsettings set org.gnome.shell enabled-extensions "$enabled"
fi

echo "Done. Sound Board is in the apps. Log out and back in once for its shortcuts."
