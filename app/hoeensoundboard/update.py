"""Looks for a new version among the releases on GitHub and installs it the way this one came: with the package
manager, as a new AppImage, with the installer. curl does the downloads: every system has it, with the system's own
certificates."""

import hashlib
import json
import os
import platform
import shutil
import subprocess
import tempfile
import threading
import time

from gi.repository import GLib, GObject

from . import system
from .text import _, save, saved

LATEST = 'https://api.github.com/repos/HoeenOS/Hoeen-SoundBoard/releases/latest'
DOWNLOADS = 'https://github.com/HoeenOS/Hoeen-SoundBoard/releases/download/'
CURL = ['curl', '--fail', '--silent', '--show-error', '--location', '--proto', '=https', '--max-redirs', '5',
        '--user-agent', 'hoeen-soundboard']
DAY = 20 * 3600
ENDS = {'pacman': '.pkg.tar.zst', 'rpm': '.rpm', 'appimage': '.AppImage', 'tar': '-linux-x86_64.tar.gz',
        'windows': '-setup.exe',
        'macos': '-arm64.dmg' if platform.machine() in ('arm64', 'aarch64') else '-x86_64.dmg'}


def number(version):
    """'v1.10.2' → (1, 10, 2)"""
    parts = version.lstrip('v').split('-')[0].split('.')
    return tuple(int(part) if part.isdigit() else 0 for part in parts)


class Updates(GObject.Object):
    """`version` is the one that can be had (None: none known), `busy` what it does now"""

    __gsignals__ = {'changed': (GObject.SignalFlags.RUN_FIRST, None, ()),
                    'failed': (GObject.SignalFlags.RUN_FIRST, None, (str,)),
                    'installed': (GObject.SignalFlags.RUN_FIRST, None, ())}

    def __init__(self):
        super().__init__()
        self.version = None
        self.asset = None
        self.busy = ''              # '', 'check', 'load' or 'install'
        self.progress = 0           # percent
        self.checked = False        # asked and answered since the start

    @staticmethod
    def possible():
        return system.PACKAGE in ENDS

    @staticmethod
    def automatic():
        return saved().get('updates', True)

    def look_daily(self):
        if system.WINDOWS:      # what the installer of the last update was run from
            for name in os.listdir(tempfile.gettempdir()):
                if name.startswith('hoeen-soundboard-'):
                    shutil.rmtree(os.path.join(tempfile.gettempdir(), name), ignore_errors=True)
        last = saved().get('updatesLooked', 0)
        if self.possible() and self.automatic() and not 0 <= time.time() - last < DAY:
            self.look(quiet=True)

    def look(self, quiet=False):
        if self.busy or not self.possible():
            return
        self._now('check')

        def answered(text, error):
            self._now('')
            if error is not None:
                if not quiet:
                    self.emit('failed', _('GitHub can’t be reached'))
                return
            save(updatesLooked=int(time.time()))
            try:
                release = json.loads(text)
                version = release['tag_name'].lstrip('v')
                self.asset = next((asset for asset in release['assets'] if asset['name'].endswith(ENDS[system.PACKAGE])),
                                  None)
            except (ValueError, KeyError, TypeError):
                return
            self.checked = True
            self.version = version if self.asset and number(version) > number(system.VERSION) else None
            self.emit('changed')
        self._run([*CURL, '--max-time', '20', '--header', 'Accept: application/vnd.github+json', LATEST], answered)

    def install(self):
        """Downloads it, compares it with the sum that GitHub has of it, installs it"""
        if self.busy or not self.version:
            return
        url, kind_and_sum = self.asset['browser_download_url'], str(self.asset.get('digest') or '')
        if not url.startswith(DOWNLOADS) or not kind_and_sum.startswith('sha256:'):
            self.emit('failed', _('The update can’t be verified'))
            return
        size = max(int(self.asset.get('size') or 0), 1)
        folder = tempfile.mkdtemp(prefix='hoeen-soundboard-')
        path = os.path.join(folder, os.path.basename(self.asset['name']))
        self.progress = 0
        self._now('load')

        def grown():
            if self.busy != 'load':
                return GLib.SOURCE_REMOVE
            if os.path.exists(path):
                self.progress = min(100 * os.path.getsize(path) // size, 100)
                self.emit('changed')
            return GLib.SOURCE_CONTINUE
        GLib.timeout_add(300, grown)

        def ended(error=None):
            shutil.rmtree(folder, ignore_errors=True)
            self._now('')
            if error is not None:
                self.emit('failed', error or _('The update could not be installed'))
            else:
                self.version = None
                self.emit('installed')

        def loaded(_text, error):
            if error is not None:
                ended(_('The download failed'))
                return
            with open(path, 'rb') as file:
                same = hashlib.file_digest(file, 'sha256').hexdigest() == kind_and_sum.removeprefix('sha256:')
            if not same:
                ended(_('The update can’t be verified'))
                return
            self._now('install')
            getattr(self, f'_install_{system.PACKAGE}')(path, ended)
        self._run([*CURL, '--output', path, url], loaded)

    # ---------- one for every package ----------

    def _command(self, command, ended):
        self._run(command, lambda _text, error: ended(error))

    def _install_pacman(self, path, ended):
        self._command(['pkexec', 'pacman', '-U', '--noconfirm', path], ended)

    def _install_rpm(self, path, ended):
        if GLib.find_program_in_path('dnf'):
            command = ['dnf', 'install', '-y', path]
        elif GLib.find_program_in_path('zypper'):
            command = ['zypper', '--non-interactive', 'install', '--allow-unsigned-rpm', path]
        else:
            command = ['rpm', '--upgrade', path]
        self._command(['pkexec', *command], ended)

    def _install_appimage(self, path, ended):
        try:
            # next to the old one, then in its place in one step: a crash leaves a whole one
            new = system.APPIMAGE + '.new'
            shutil.copyfile(path, new)
            os.chmod(new, 0o755)
            os.replace(new, system.APPIMAGE)
        except OSError as error:
            ended(error.strerror)
            return
        ended()

    def _install_tar(self, path, ended):
        folder = os.path.dirname(path)
        name = os.path.basename(path).removesuffix('.tar.gz')
        self._command(['sh', '-c', 'tar -xzf "$1" -C "$2" && exec "$2/$3/install.sh" --quiet', 'sh', path, folder, name],
                      ended)

    def _install_windows(self, path, _ended):
        # it ends the window and the service, and starts the window again; it is run from a folder that stays
        subprocess.Popen([path, '/S', '/UPDATE'], creationflags=subprocess.DETACHED_PROCESS)

    def _install_macos(self, path, ended):
        script = ('set -e; at=$(mktemp -d); hdiutil attach -quiet -nobrowse -readonly -mountpoint "$at" "$1"; '
                  'trap \'hdiutil detach -quiet "$at"\' EXIT; app=$(ls -d "$at"/*.app); rm -rf "$2.new"; '
                  'ditto "$app" "$2.new"; mv "$2" "$2.old"; mv "$2.new" "$2"; rm -rf "$2.old"')
        self._command(['sh', '-c', script, 'sh', path, system.MAC_APP], ended)

    # ---------- helpers ----------

    def _now(self, busy):
        self.busy = busy
        self.emit('changed')

    @staticmethod
    def _run(command, then):
        """`then` gets the output and None, or what went wrong"""
        def work():
            text, error = '', None
            try:
                process = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True, encoding='utf-8', errors='replace',
                                         check=False, creationflags=subprocess.CREATE_NO_WINDOW if system.WINDOWS else 0)
                text = process.stdout
                if process.returncode:
                    error = (process.stderr.strip().splitlines() or [''])[-1][:160]
                if command[0] == 'pkexec' and process.returncode in (126, 127):
                    error = _('Not installed: it needs your password')
            except OSError as problem:
                error = problem.strerror or ''
            GLib.idle_add(lambda: then(text, error) or GLib.SOURCE_REMOVE)
        threading.Thread(target=work, daemon=True).start()
