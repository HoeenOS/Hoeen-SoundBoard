#!/usr/bin/env python3
"""Puts together what the window and the service need to run on any Linux: appdir.py TARGET
TARGET has the compiled service in bin and files.sh's files. From this system (Arch) come Python, GTK, PipeWire's client
and every library that these load, down to the C library."""

import os
import re
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from bundle import Bundle  # noqa: E402

target = sys.argv[1]
bundle = Bundle('/usr', target)

loaded = [os.path.join(target, 'bin/hoeen-soundboard-service'), *bundle.copy_python('.so')]
loaded.append(bundle.copy(os.path.join('bin', bundle.python), 'bin/python3'))
for name in ('libgtk-4.so.1', 'libadwaita-1.so.0'):
    loaded.append(bundle.copy(f'lib/{name}'))
# where the desktop's settings are read (dark style, fonts) and written (the extension is turned on)
loaded.append(bundle.copy('lib/gio/modules/libdconfsettings.so'))
for name in ('support/libspa-support', 'audioconvert/libspa-audioconvert'):
    loaded.append(bundle.copy(f'lib/spa-0.2/{name}.so'))
for name in ('rt', 'protocol-native', 'client-node', 'client-device', 'adapter', 'metadata', 'session-manager'):
    loaded.append(bundle.copy(f'lib/pipewire-0.3/libpipewire-module-{name}.so'))
bundle.copy('share/pipewire/client.conf')
bundle.copy_data(('GioUnix-2.0', 'GLibUnix-2.0'))
subprocess.run(['glib-compile-schemas', os.path.join(target, 'share/glib-2.0/schemas')], check=True)

paths = set()
for path in loaded:
    out = subprocess.run(['ldd', path], capture_output=True, text=True, check=True).stdout
    if 'not found' in out:
        sys.exit(f'{path}: {out}')
    paths.update(re.findall(r'(?:=> |^\s*)(/\S+)', out, re.M))
with open(os.path.join(target, 'share/hoeen-soundboard/libraries'), 'w', encoding='utf-8') as told:
    packages = set()
    for path in sorted(paths):
        shutil.copy2(path, os.path.join(target, 'lib', os.path.basename(path)))
        name, version = subprocess.run(['pacman', '-Qo', os.path.realpath(path)], capture_output=True, text=True,
                                       check=True).stdout.split()[-2:]
        packages.add((name, version))
    packages.update(tuple(line.split()) for line in subprocess.run(
        ['pacman', '-Q', 'python', 'python-gobject', 'gtk4', 'libadwaita', 'adwaita-icon-theme', 'dconf', 'libpipewire'],
        capture_output=True, text=True, check=True).stdout.splitlines())
    # what is in here, for the licenses
    told.writelines(f'{name} {version}\n' for name, version in sorted(packages))
bundle.copy_licenses(name for name, _version in packages if os.path.isdir(f'/usr/share/licenses/{name}'))
bundle.copy_licenses(('spdx',))
# (miniaudio asks for it under this name first and would get the system's)
os.symlink('libpulse.so.0', os.path.join(target, 'lib', 'libpulse.so'))
# the programs start with their own loader; under these names they are among the system's processes
for name in ('hoeen-soundboard', 'hoeen-soundboard-service'):
    os.symlink('ld-linux-x86-64.so.2', os.path.join(target, 'lib', name))
