#!/usr/bin/env python3
"""The look of the Hoeen desktop for systems that don't have it (Windows, macOS): vinceliuice's MacTahoe for libadwaita
(https://github.com/vinceliuice/MacTahoe-gtk-theme, GPL-3.0) without what this window never shows.
  make.py FOLDER    from FOLDER (gtk-Dark.css, gtk-Light.css, assets, as its install.sh -l writes them) to beside this file"""

import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
# other apps' widgets, scales with marks
OUT = re.compile(r'nautilus|chromium|has-marks|marks-(before|after)|conversation-|bit-panel|math-buttons|'
                 r'context-tile|review-row|theme-selector|style-variant|emoji-picker|background-preview')


def rules(css):
    depth = start = 0
    for place, letter in enumerate(css):
        if letter == ';' and depth == 0:
            yield css[start:place + 1].strip()
            start = place + 1
        elif letter == '{':
            depth += 1
        elif letter == '}':
            depth -= 1
            if depth == 0:
                yield css[start:place + 1].strip()
                start = place + 1


def needed(rule):
    """The rule without the selectors that aren't needed, '' if none is left"""
    if 'has-marks' in rule:
        return ''
    selectors, brace, rest = rule.partition('{')
    if not brace or not OUT.search(selectors):
        return rule
    if '(' in selectors:        # (a comma may belong to :not(…))
        parts = re.split(r',(?![^(]*\))', selectors)
    else:
        parts = selectors.split(',')
    left = ','.join(part for part in parts if not OUT.search(part)).strip()
    return f'{left} {{{rest}' if left else ''


def solid(css):
    """Without the few percent that shine through: nothing blurs what is behind the window there"""
    css = re.sub(r'color-mix\(in srgb, (@\w+|#\w+) 9\d%, transparent\)', r'\1', css)
    css = re.sub(r'alpha\((#\w+|@\w+), ?0\.9\d\)', r'\1', css)
    return re.sub(r'rgba\((\d+), (\d+), (\d+), 0\.9\d\)', r'rgb(\1, \2, \3)', css)


def main(folder):
    used = set()
    for name in ('Dark', 'Light'):
        with open(os.path.join(folder, f'gtk-{name}.css'), encoding='utf-8') as file:
            css = re.sub(r'/\*.*?\*/', '', file.read(), flags=re.S)
        css = solid('\n'.join(rule for rule in map(needed, rules(css)) if rule))
        css = re.sub(r'(color-mix\(in srgb, \w+ \d+%) #', r'\1, #', css)      # (a comma that the theme forgets)
        used.update(re.findall(r'url\("([^"]+)"\)', css))
        with open(os.path.join(HERE, f'{name.lower()}.css'), 'w', encoding='utf-8') as file:
            file.write('/* MacTahoe by vinceliuice, GPL-3.0; written by make.py */\n' + css + '\n')
    shutil.rmtree(os.path.join(HERE, 'assets'), ignore_errors=True)
    for path in sorted(used):
        if os.path.exists(os.path.join(folder, path)):
            os.makedirs(os.path.dirname(os.path.join(HERE, path)), exist_ok=True)
            shutil.copy(os.path.join(folder, path), os.path.join(HERE, path))
        else:
            print('the theme itself lacks', path)


if __name__ == '__main__':
    main(sys.argv[1])
