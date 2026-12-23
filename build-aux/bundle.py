"""What the builds that bring their own Python and GTK have in common (Windows, AppImage, tar.gz)"""

import os
import re
import shutil
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
sys.path.insert(0, os.path.join(ROOT, 'app', 'hoeensoundboard'))
from text import LANGUAGES  # noqa: E402

# Python without what the window never needs: tests, Tk, servers, OpenSSL (curl does the downloads)
PYTHON_OUT = {'test', 'idlelib', 'tkinter', 'turtledemo', 'ensurepip', 'pydoc_data', 'site-packages', 'sqlite3', 'curses',
              'dbm', 'venv', 'unittest', 'wsgiref', 'xmlrpc', 'multiprocessing', 'http', '_pyrepl', 'lib-dynload', 'email',
              'html'}
PYTHON_MODULES_OUT = re.compile(
    r'^(_ssl|_hashlib|_sqlite3|_tkinter|_curses|_lzma|_bz2|_dbm|_gdbm|_test|_ctypes_test|_xx|xx|_decimal'
    r'|_multiprocessing|_remote_debugging|_zstd|readline|syslog|ossaudiodev|nis|_crypt)')
TYPELIBS = ('Adw-1', 'Gdk-4.0', 'GdkPixbuf-2.0', 'Gio-2.0', 'GLib-2.0', 'GModule-2.0', 'GObject-2.0', 'Graphene-1.0', 'Gsk-4.0',
            'Gtk-4.0', 'HarfBuzz-0.0', 'Pango-1.0', 'PangoCairo-1.0', 'cairo-1.0', 'freetype2-2.0')
# besides those that the window's code names: what libadwaita's and GTK's own widgets use
ICONS = {'window-close-symbolic', 'window-minimize-symbolic', 'window-maximize-symbolic', 'window-restore-symbolic',
         'pan-down-symbolic', 'pan-up-symbolic', 'pan-end-symbolic', 'pan-start-symbolic', 'go-previous-symbolic',
         'go-next-symbolic', 'object-select-symbolic', 'edit-find-symbolic', 'edit-clear-symbolic', 'open-menu-symbolic',
         'dialog-warning-symbolic', 'dialog-error-symbolic', 'image-missing-symbolic', 'folder-symbolic',
         'folder-new-symbolic', 'document-open-recent-symbolic', 'user-home-symbolic', 'user-desktop-symbolic',
         'user-trash-symbolic', 'drive-harddisk-symbolic', 'starred-symbolic'}


class Bundle:
    def __init__(self, source, target):
        self.source, self.target = source, target
        self.python = next(name for name in sorted(os.listdir(os.path.join(source, 'lib')), reverse=True)
                           if re.fullmatch(r'python3\.\d+', name))

    def copy(self, path, to=None):
        """From the source to the same place in the target; returns where it is now"""
        to = os.path.join(self.target, to or path)
        os.makedirs(os.path.dirname(to), exist_ok=True)
        shutil.copy2(os.path.join(self.source, path), to)
        return to

    def copy_python(self, ending):
        """Its library and PyGObject; returns the compiled modules, which end in `ending`"""
        compiled = []
        library = os.path.join('lib', self.python)
        for folder, folders, files in os.walk(os.path.join(self.source, library)):
            inside = os.path.relpath(folder, self.source)
            if inside == library:
                folders[:] = [name for name in folders if name not in PYTHON_OUT and not name.startswith('config-')]
            folders[:] = [name for name in folders if name != '__pycache__']
            for name in files:
                if name.endswith('.py') or name == 'LICENSE.txt':
                    self.copy(os.path.join(inside, name))
        dynamic = os.path.join(library, 'lib-dynload')
        for name in os.listdir(os.path.join(self.source, dynamic)):
            if name.endswith(ending) and not PYTHON_MODULES_OUT.match(name):
                compiled.append(self.copy(os.path.join(dynamic, name)))
        for folder, folders, files in os.walk(os.path.join(self.source, library, 'site-packages', 'gi')):
            folders[:] = [name for name in folders if name != '__pycache__']
            for name in files:
                if name.endswith(('.py', ending)) and 'cairo' not in name:
                    path = self.copy(os.path.relpath(os.path.join(folder, name), self.source))
                    if name.endswith(ending):
                        compiled.append(path)
        return compiled

    def copy_data(self, typelibs):
        """What GTK reads: type libraries, settings (not compiled yet), translations, icons"""
        for name in (*TYPELIBS, *typelibs):
            self.copy(f'lib/girepository-1.0/{name}.typelib')
        for name in os.listdir(os.path.join(self.source, 'share/glib-2.0/schemas')):
            if name.startswith('org.gtk.gtk4') and name.endswith('.xml'):
                self.copy(f'share/glib-2.0/schemas/{name}')
        for language in LANGUAGES:
            for domain in ('gtk40', 'libadwaita', 'glib20'):
                path = f'share/locale/{language}/LC_MESSAGES/{domain}.mo'
                if os.path.exists(os.path.join(self.source, path)):
                    self.copy(path)

        used = set(ICONS)
        for folder, _folders, files in os.walk(os.path.join(ROOT, 'app')):
            for name in files:
                if name.endswith('.py'):
                    with open(os.path.join(folder, name), encoding='utf-8') as file:
                        used.update(re.findall(r"'([a-z0-9-]+-symbolic)'", file.read()))
        missing = set(used)
        for folder, _folders, files in os.walk(os.path.join(self.source, 'share/icons/Adwaita')):
            for name in files:
                if name.removesuffix('.svg') in used:
                    self.copy(os.path.relpath(os.path.join(folder, name), self.source))
                    missing.discard(name.removesuffix('.svg'))
        self.copy('share/icons/Adwaita/index.theme')
        if missing:
            sys.exit(f'Adwaita does not have these icons: {", ".join(sorted(missing))}')

    def copy_licenses(self, names=None):
        licenses = os.path.join(self.source, 'share', 'licenses')
        for name in sorted(names or os.listdir(licenses)):
            if os.path.isdir(os.path.join(licenses, name)):
                shutil.copytree(os.path.join(licenses, name), os.path.join(self.target, 'share', 'licenses', name),
                                ignore_dangling_symlinks=True, dirs_exist_ok=True)
