#!/bin/bash
# The translations of the window.
#   po/build.sh FOLDER    compiles them to FOLDER/<language>/LC_MESSAGES (in a checkout: locale)
#   po/build.sh --update  reads the texts out of the window's code again and marks what is new in every language
set -euo pipefail
to=${1:?a folder, or --update}
[ "$to" = --update ] || { mkdir -p "$to"; to=$(cd "$to" && pwd); }
cd "$(dirname "$0")"
if [ "$to" = --update ]; then
    (cd ../app && xgettext --language=Python --from-code=UTF-8 --keyword=_ --keyword=N_ --no-wrap --sort-by-file \
        --package-name=hoeen-soundboard --output=../po/hoeen-soundboard.pot hoeensoundboard/*.py ../build-aux/windows/texts.py)
    sed -i '/^"POT-Creation-Date/d' hoeen-soundboard.pot
    for po in *.po; do
        [ -f "$po" ] && msgmerge --quiet --update --backup=none --no-wrap --no-fuzzy-matching "$po" hoeen-soundboard.pot
    done
    exit
fi
for po in *.po; do
    folder="$to/${po%.po}/LC_MESSAGES"
    mkdir -p "$folder"
    msgfmt --check-format --output-file="$folder/hoeen-soundboard.mo" "$po"
done
