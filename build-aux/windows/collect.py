#!/usr/bin/env python3
"""Puts together what the window needs to run on a computer without GTK and Python: collect.py MSYS2 TARGET PROGRAM…
From MSYS2's folder (…/ucrt64) to TARGET: Python and the part of its library that is used, GTK, their translations and
icons, and every DLL that any of these (and the PROGRAMs) loads."""

import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from bundle import Bundle  # noqa: E402

source, target, *programs = sys.argv[1:]
bundle = Bundle(source, target)

loaded = [*programs, *bundle.copy_python('.pyd'), bundle.copy(f'bin/lib{bundle.python}.dll')]
for name in ('libgtk-4-1.dll', 'libadwaita-1-0.dll', 'gspawn-win64-helper.exe', 'gspawn-win64-helper-console.exe'):
    loaded.append(bundle.copy(f'bin/{name}'))
bundle.copy_data(('GdkWin32-4.0', 'GioWin32-2.0', 'GLibWin32-2.0'))
subprocess.run(['glib-compile-schemas', os.path.join(target, 'share', 'glib-2.0', 'schemas')], check=True)
bundle.copy_licenses()

done = set()
while loaded:
    out = subprocess.run(['x86_64-w64-mingw32-objdump', '-p', loaded.pop()], capture_output=True, text=True, check=True).stdout
    for name in re.findall(r'DLL Name: (\S+)', out):
        if name.lower() not in done and os.path.exists(os.path.join(source, 'bin', name)):      # (else it is Windows' own)
            loaded.append(bundle.copy(f'bin/{name}'))
        done.add(name.lower())
