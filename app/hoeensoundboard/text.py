"""The window's language: the system's, or the one chosen in the settings. The translations are in po/, compiled by
po/build.sh to share/locale (in a checkout: locale/)."""

import gettext
import json
import os
import subprocess
import sys

DOMAIN = 'hoeen-soundboard'
FOLDER = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'locale')
# by their own names: whoever is lost in a foreign language finds theirs
LANGUAGES = {
    'ar': 'العربية', 'de': 'Deutsch', 'en': 'English', 'es': 'Español', 'fr': 'Français', 'hi': 'हिन्दी',
    'it': 'Italiano', 'ja': '日本語', 'ko': '한국어', 'nl': 'Nederlands', 'pl': 'Polski', 'pt_BR': 'Português (Brasil)',
    'ru': 'Русский', 'tr': 'Türkçe', 'zh_CN': '简体中文',
}
RIGHT_TO_LEFT = ('ar',)

language = 'en'         # the one in use
_LANGUAGE = os.environ.get('LANGUAGE')      # the user's own: `use` changes it for GTK
_translation = gettext.NullTranslations()


def _(text):
    return _translation.gettext(text) if text else text


def N_(text):
    """Marks a text that is translated later, where it is shown"""
    return text


def _of_system():
    """The system's languages, the wanted one first: 'de_DE', 'de', …"""
    if sys.platform == 'darwin':
        # a program started from the Finder has no LANG
        answer = subprocess.run(['defaults', 'read', '-g', 'AppleLanguages'], capture_output=True, text=True, check=False)
        names = [line.strip(' ",').replace('-', '_') for line in answer.stdout.splitlines() if '"' in line]
        if names:
            return names
    if sys.platform == 'win32':
        import ctypes
        size, count = ctypes.c_ulong(0), ctypes.c_ulong(0)
        ask = ctypes.windll.kernel32.GetUserPreferredUILanguages
        ask(8, ctypes.byref(count), None, ctypes.byref(size))       # MUI_LANGUAGE_NAME: "de-DE"
        names = ctypes.create_unicode_buffer(size.value)
        if size.value and ask(8, ctypes.byref(count), names, ctypes.byref(size)):
            return [name.replace('-', '_') for name in names[:size.value].split('\0') if name]
    from gi.repository import GLib
    return GLib.get_language_names()


def give_back():
    """The environment as it was: for asking the system, and for a program that is started"""
    if _LANGUAGE is None:
        os.environ.pop('LANGUAGE', None)
    else:
        os.environ['LANGUAGE'] = _LANGUAGE


def of_system():
    """The one of our languages that the system's settings mean"""
    ours = os.environ.get('LANGUAGE')
    give_back()
    try:
        return _best(_of_system())
    finally:
        if ours is not None:
            os.environ['LANGUAGE'] = ours


def _best(names):
    for name in names:
        name = name.split('.')[0].split('@')[0]
        short = name.split('_')[0]
        if name in LANGUAGES or short in LANGUAGES:
            return name if name in LANGUAGES else short
        for ours in LANGUAGES:
            if ours.split('_')[0] == short:     # pt_PT, zh_TW: better the sister than English
                return ours
    return 'en'


def use(chosen=''):
    """Speaks `chosen` from now on, '' for the system's language"""
    global language, _translation
    language = chosen if chosen in LANGUAGES else of_system()
    _translation = gettext.translation(DOMAIN, FOLDER, [language], fallback=True)
    give_back()
    if chosen in LANGUAGES or sys.platform != 'linux':
        os.environ['LANGUAGE'] = language       # GTK's own texts (when set before it starts)


# ---------- what the window itself remembers: before the service answers, or without it ----------

def _file():
    from gi.repository import GLib
    return os.path.join(GLib.get_user_config_dir(), DOMAIN, 'window.json')


def saved():
    try:
        with open(_file(), encoding='utf-8') as file:
            answer = json.load(file)
        return answer if isinstance(answer, dict) else {}
    except (OSError, ValueError):
        return {}


def save(**changes):
    os.makedirs(os.path.dirname(_file()), mode=0o700, exist_ok=True)
    with open(_file() + '.new', 'w', encoding='utf-8') as file:
        json.dump({**saved(), **changes}, file, indent=2)
    os.replace(_file() + '.new', _file())
