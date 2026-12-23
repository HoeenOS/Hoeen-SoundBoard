#!/bin/sh
# Installs Hoeen Sound Board for you alone (no administrator needed), or updates it:
#   ./install.sh             to ~/.local/lib/hoeen-soundboard, with its entry among the apps
#   ./install.sh --remove    takes it away again; your sounds, shortcuts and settings stay
set -eu
here=$(dirname "$(readlink -f "$0")")
data=${XDG_DATA_HOME:-$HOME/.local/share}
to=$HOME/.local/lib/hoeen-soundboard
id=io.github.hoeenos.SoundBoard uuid=soundboard-hoeen@hoeenos

stop() { [ ! -x "$to/AppRun" ] || "$to/AppRun" --service --quit > /dev/null 2>&1 || true; }

if [ "${1:-}" = --remove ]; then
    stop
    rm -rf "$to" "$data/gnome-shell/extensions/$uuid"
    rm -f "$HOME/.local/bin/hoeen-soundboard" "$data/applications/$id.desktop" "$data/dbus-1/services/$id.Service.service" \
        "$data/icons/hicolor/scalable/apps/$id.svg"
    echo "Sound Board is removed."
    exit
fi

mkdir -p "$HOME/.local/lib" "$HOME/.local/bin" "$data/applications" "$data/dbus-1/services" \
    "$data/icons/hicolor/scalable/apps" "$data/gnome-shell/extensions/$uuid"
# whole or not at all: the old one stays until the new one lies beside it
rm -rf "$to.new" "$to.old"
cp -r "$here" "$to.new"
stop
[ ! -e "$to" ] || mv "$to" "$to.old"
mv "$to.new" "$to"
rm -rf "$to.old"

ln -sf "$to/AppRun" "$HOME/.local/bin/hoeen-soundboard"
sed "s|^Exec=.*|Exec=\"$to/AppRun\"|" "$to/$id.desktop" > "$data/applications/$id.desktop"
cp "$to/$id.svg" "$data/icons/hicolor/scalable/apps/"
cp "$to/share/gnome-shell/extensions/$uuid"/* "$data/gnome-shell/extensions/$uuid/"
printf '[D-BUS Service]\nName=%s.Service\nExec="%s/AppRun" --service\n' "$id" "$to" > "$data/dbus-1/services/$id.Service.service"
[ "${1:-}" != --quiet ] || exit 0

if on=$(gsettings get org.gnome.shell enabled-extensions 2> /dev/null); then
    case $on in
        *"'$uuid'"*) ;;
        '@as []' | '[]') gsettings set org.gnome.shell enabled-extensions "['$uuid']" ;;
        *) gsettings set org.gnome.shell enabled-extensions "${on%]}, '$uuid']" ;;
    esac
    echo "Done: Sound Board is among the apps. Log out and in once, then its shortcuts work too."
else
    echo "Done: Sound Board is among the apps. Its shortcuts need GNOME; elsewhere give a key in your desktop's settings the command"
    echo "  $to/AppRun --play \"NAME OF THE SOUND\""
fi
