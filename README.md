Hoeen Sound Board
=================

A sound board for Linux, Windows and macOS: your sounds (MP3, WAV, FLAC) as pads, played with a click or a keyboard
shortcut, on your speakers and into a call (Discord, a browser, any app that uses a microphone).

A fork of [Soundux](https://github.com/Soundux/Soundux) 0.2.7 with a new window and most of its bugs fixed.

Download
--------

From the [newest release](https://github.com/HoeenOS/Hoeen-SoundBoard/releases/latest):

| System | File | Install |
|---|---|---|
| Windows 10 and 11 | `…-windows-setup.exe` | open it; only the virtual microphone in it needs an administrator |
| macOS 15 and newer, Apple chips | `…-macos-arm64.dmg` | open it, pull Sound Board onto Applications |
| Arch and its relatives | `…-arch-x86_64.pkg.tar.zst` | `sudo pacman -U FILE` |
| Fedora, openSUSE Tumbleweed | `…-fedora-x86_64.rpm` | `sudo dnf install FILE` or `sudo zypper install FILE` |
| any other Linux | `…-linux-x86_64.AppImage` | make it executable, open it |
| any other Linux, installed | `…-linux-x86_64.tar.gz` | unpack it, run `./install.sh` in it (`./install.sh --remove` takes it away) |

- **Windows** warns of an unknown publisher (the installer has no paid signature): *More info*, *Run anyway*.
- **macOS** refuses the first start for the same reason: *System Settings → Privacy & Security → Open Anyway*.
- **Linux** needs PipeWire, which every current distribution has. The AppImage and the tar.gz bring everything else along.
  With GNOME, log out and in once after installing: only then it finds the extension for the shortcuts.

New versions: the app looks once a day, tells you and installs them when you press *Update*. *Settings → Updates* turns
that off.

On Windows and macOS: into a call
---------------------------------

There a program can't play into another one's microphone. A virtual microphone does it, which takes your sounds and your
own voice into the call:

1. **Windows:** the installer brings it along (leave *Virtual Microphone* ticked). Later: *Microphone for Calls…* in the
   menu. **macOS:** install [BlackHole 2ch](https://existential.audio/blackhole/) and restart the computer.
2. **Choose it in the app you talk in**, in Discord under *Settings → Voice & Video → Input Device*:
   *Hoeen Virtual Mic (VB-Audio Virtual Cable)* or *BlackHole 2ch*. Sound Board shows the name.

On Linux nothing of this is needed: choose the app at the microphone button below.

The virtual microphone on Windows is **VB-CABLE by VB-Audio**, [www.vb-cable.com](https://www.vb-cable.com/): donationware,
all participations are welcome. It comes unchanged, only its name in Windows' list is set after the installation. In a
company it needs [licenses](https://vb-audio.com/Services/licensing.htm).

What it does
------------

- **In the background:** the window can be closed, the shortcuts go on, also in games. Quit it at its icon in the tray or
  menu bar; on Linux it ends by itself after ten minutes without a sound.
- **Shortcuts with other keys held:** Num 1 plays its sound with Shift, Ctrl or W held too, and the game keeps its keys. A
  shortcut has Ctrl, Alt or Super in it, or is a function, media or number pad key.
- **Volumes:** one for your speakers and one for the call, and for every sound its own (0 to 200 % each, or off on one
  side).
- **Folders:** the first start makes `Music/Soundboard` and opens it. Add sounds with the button, drop them on the board
  or put them into the folder. More folders can be added and turned on and off in the settings.
- **Nothing forgotten:** a sound keeps its shortcut, volume and star by its file's name: also when the file is moved,
  replaced, or deleted and added again.
- **Noise suppression** that leaves your sounds alone: a call app's own (Krisp in Discord) takes them out along with the
  noise. Turn that off and this one on in the settings. (On Linux with the pacman or rpm package only.)
- **Languages:** Arabic, Chinese (simplified), Dutch, English, French, German, Hindi, Italian, Japanese, Korean, Polish,
  Portuguese, Russian, Spanish and Turkish; your system's, or another one in the settings. Something sounds wrong in
  yours? The texts are in `po/`.
- **Also:** favorites, search, sorting, pads or a list, a sound from a video's link (with yt-dlp and ffmpeg installed),
  another app's sound sent along (Linux).

Good to know
------------

- **Linux without GNOME:** the shortcuts come from a small GNOME extension, because no program sees the keys of other
  windows on Wayland. In another desktop, give a key in its settings the command `hoeen-soundboard --play "NAME"`
  (`--stop` stops everything). The AppImage and the tar.gz's `AppRun` take the same options.
- **Linux, a virtual machine or a game takes every key:** when you allowed a window that ("inhibit shortcuts"), it gets
  these too. Super+Escape ends it.
- **Windows, a game that runs as administrator** keeps its keys to itself. Start it normally.
- **Coming from Soundux on Linux:** its folders, volumes and favorites are taken over at the first start (the folders
  turned off, in the settings). The shortcuts have to be set again.

| Where | Linux | Windows | macOS |
|---|---|---|---|
| Settings | `~/.config/hoeen-soundboard` | `%LOCALAPPDATA%\hoeen-soundboard` | `~/.config/hoeen-soundboard` |
| Messages | `journalctl --user -u hoeen-soundboard` | `service.log` in the same folder | — |

What was broken in Soundux and works here
-----------------------------------------

| Soundux 0.2.7 | Here |
|---|---|
| hotkeys do nothing on Wayland (it read X11's keyboard) | GNOME Shell takes them |
| a black window with NVIDIA's driver (WebKit) | a GTK window, no web view |
| the hotkey window swallows the first key | the first press counts, Enter sets it |
| crashes at the start without speakers or a microphone | runs; speakers plugged in later are found |
| "Failed to create link: unknown output port" | the ports are waited for, links are found by their id |
| nothing to hear when the chosen app isn't in a call | plays on the speakers and says so once |
| the sound board is dead after PipeWire restarts | it connects again |
| "Mute during playback": a microphone plugged in later isn't muted, one you had muted is on after the sound | the current one is muted, and only one that was on is switched on again |
| the call missed the first and last 40 to 60 ms of a sound, and very short ones altogether | first the way into the call, then the sound, and its end is waited for: also 40 ms arrive whole |
| a folder on a drive that isn't there at the start lost all its hotkeys | they stay until it is back |
| with a microphone of one channel the call got the sounds twice as loud | as loud as they are |
| a volume above 100 % did nothing | up to 200 % for a sound of its own, louder without crackling |
| settings and hotkeys lost after a crash (saved at the end only) | saved right after each change |
| a link was put into a shell command | yt-dlp gets it as a link, without a shell |

Left out: PulseAudio without PipeWire, and push-to-talk (use voice activity in the call).

Build it yourself
-----------------

| Folder | What it is |
|---|---|
| `src`, `CMakeLists.txt` | the service in the background (C++): sounds, folders, the way into the call (`src/helper/audio`), keys and tray (`src/platform`) |
| `app` | the window (Python, GTK 4, libadwaita); it talks to the service over D-Bus |
| `extension` | the shortcuts in GNOME |
| `po` | the translations |
| `data` | the desktop file, the icon, the D-Bus and systemd files; `theme`: the look of the Hoeen desktop for Windows and macOS |
| `lib` | what the service brings along, each with its license: miniaudio (six checks added for computers without speakers or a microphone), nlohmann's json, lockpp, fancypp |
| `build-aux` | the packages: `linux` (Arch, AppImage, tar.gz), `rpm`, `windows`, `macos`; how to run each is at the top of its `build.sh` |

On Arch, `./install.sh` builds and installs the package from this folder. A release: raise `VERSION`, describe it in
`CHANGELOG.md`, push the tag `v` + version; GitHub builds every package and publishes them (`.github/workflows`).

Soundux is by the Soundux team, GPL-3.0 (`LICENSE`); so is this fork. The look on Windows and macOS is
[MacTahoe](https://github.com/vinceliuice/MacTahoe-gtk-theme) by vinceliuice (GPL-3.0), its font on Windows
[Inter](https://rsms.me/inter/) by Rasmus Andersson (SIL Open Font License).
