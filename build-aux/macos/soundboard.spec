# PyInstaller: Python, GTK and libadwaita from Homebrew into Sound Board.app (build.sh gives the folders)
import glob
import os
import sys

source, work = os.environ['SOURCE'], os.environ['WORK']
version = open(os.path.join(source, 'VERSION')).read().strip()
sys.path.insert(0, os.path.join(source, 'app', 'hoeensoundboard'))
from text import LANGUAGES  # noqa: E402

modules = [os.path.splitext(os.path.basename(path))[0] for path in glob.glob(f'{source}/app/hoeensoundboard/*.py')]
analysis = Analysis(
    [f'{source}/build-aux/macos/start.py'],
    pathex=[f'{source}/app'],
    hiddenimports=[f'hoeensoundboard.{name}' for name in modules],
    datas=[(f'{work}/share', 'share')],
    hooksconfig={'gi': {'icons': ['Adwaita'], 'themes': [], 'languages': list(LANGUAGES),
                        'module-versions': {'Gtk': '4.0', 'Gdk': '4.0', 'Adw': '1'}}},
    excludes=['tkinter', 'unittest', 'ssl', '_ssl', 'sqlite3', 'test'])
# found through the import above, but run from share like everywhere else
analysis.pure = [entry for entry in analysis.pure if not entry[0].startswith('hoeensoundboard')]

program = EXE(PYZ(analysis.pure), analysis.scripts, exclude_binaries=True, name='Sound Board', console=False,
              argv_emulation=False)
BUNDLE(
    COLLECT(program, analysis.binaries, analysis.datas, name='Sound Board'),
    name='Sound Board.app', icon=f'{work}/soundboard.icns', bundle_identifier='io.github.hoeenos.SoundBoard', version=version,
    info_plist={'CFBundleDisplayName': 'Sound Board', 'LSMinimumSystemVersion': os.environ['MACOSX_DEPLOYMENT_TARGET'],
                'LSApplicationCategoryType': 'public.app-category.entertainment', 'NSHighResolutionCapable': True,
                'NSHumanReadableCopyright': 'GPL-3.0'})
