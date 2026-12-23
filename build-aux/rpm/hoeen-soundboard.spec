# Built by build.sh beside it, which gives the version and the source's folder
Name:           hoeen-soundboard
Version:        %{board_version}
Release:        1
Summary:        Sound board: plays sounds with a click or a shortcut, on the speakers and into calls
License:        GPL-3.0-only
URL:            https://github.com/HoeenOS/Hoeen-SoundBoard
BuildRequires:  cmake gcc-c++ gettext ninja-build python3 pkgconfig(gio-unix-2.0) pkgconfig(libpipewire-0.3) pkgconfig(libpulse) pkgconfig(rnnoise)
# (Fedora's names, openSUSE's. The linked libraries are found by themselves, the service loads PipeWire's when it starts)
Requires:       (pipewire-libs or libpipewire-0_3-0)
Requires:       (gtk4 or libgtk-4-1)
Requires:       (libadwaita or typelib(Adw))
Requires:       (python3-gobject or python3-gobject-Gdk)
Requires:       curl
Requires:       wireplumber
Requires:       pipewire-pulseaudio
Suggests:       yt-dlp

%global debug_package %{nil}
%global source_date_epoch_from_changelog 0
%global _build_id_links none

%description
Plays sounds with a click or a shortcut, on your speakers and into the app that you talk in. The shortcuts go on when the
window is closed, also in games. A fork of Soundux.

%build
cmake -S %{board_source} -B . -G Ninja -DCMAKE_BUILD_TYPE=None -DCMAKE_INSTALL_PREFIX=/usr -Wno-dev
cmake --build .

%install
DESTDIR=%{buildroot} cmake --install .
%{board_source}/build-aux/linux/files.sh %{buildroot}/usr rpm
install -Dm644 %{board_source}/LICENSE %{buildroot}/usr/share/licenses/hoeen-soundboard/LICENSE
python3 -m compileall -q -s %{buildroot} %{buildroot}/usr/share/hoeen-soundboard/hoeensoundboard

%files
/usr/bin/hoeen-soundboard
/usr/lib/hoeen-soundboard/
/usr/lib/systemd/user/hoeen-*.service
/usr/share/applications/*.desktop
/usr/share/dbus-1/services/*.service
/usr/share/gnome-shell/extensions/soundboard-hoeen@hoeenos/
/usr/share/hoeen-soundboard/
/usr/share/icons/hicolor/scalable/apps/*.svg
/usr/share/licenses/hoeen-soundboard/
/usr/share/locale/*/LC_MESSAGES/hoeen-soundboard.mo
