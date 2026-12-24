#!/usr/bin/env python3
"""The installer's texts in every language, from the window's translations: texts.py LOCALE FILE.nsh"""

import gettext
import sys

LANGUAGES = {'en': 'ENGLISH', 'de': 'GERMAN', 'es': 'SPANISH', 'fr': 'FRENCH', 'it': 'ITALIAN', 'nl': 'DUTCH', 'pl': 'POLISH',
             'pt_BR': 'PORTUGUESEBR', 'ru': 'RUSSIAN', 'tr': 'TURKISH', 'ar': 'ARABIC', 'hi': 'HINDI', 'ja': 'JAPANESE',
             'ko': 'KOREAN', 'zh_CN': 'SIMPCHINESE'}


def _(text):        # (for xgettext, which reads this file too)
    return text


TEXTS = {
    'SOUNDBOARD': _('Sound Board'),
    'CABLE': _('Virtual Microphone (VB-CABLE)'),
    'CABLE_ABOUT': _('So that others hear your sounds in Discord and other apps. Made by VB-Audio (www.vb-cable.com), '
                     'donations welcome. Windows asks for permission.'),
    'CABLE_INSTALLS': _('Installing the Virtual Microphone…'),
    'CABLE_REMOVE': _('Remove the virtual microphone (VB-CABLE) too? Other programs may use it as well.'),
}


def main(locale, to):
    with open(to, 'w', encoding='utf-8-sig') as file:
        for language, name in LANGUAGES.items():
            translation = gettext.translation('hoeen-soundboard', locale, [language], fallback=True)
            for key, text in TEXTS.items():
                text = translation.gettext(text).replace('$', '$$').replace('"', '$\\"')
                file.write(f'LangString {key} ${{LANG_{name}}} "{text}"\n')


if __name__ == '__main__':
    main(*sys.argv[1:])
