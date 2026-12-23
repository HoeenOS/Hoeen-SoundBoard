#!/bin/bash
# On a Mac: takes the application out of the dmg in the first folder, starts it, plays. Pictures of the screen go to the
# second folder.
set -uo pipefail
folder=$1 pictures=$2 failed=0
mkdir -p "$pictures"
check() { if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=$((failed + 1)); fi; }
until_() { for _ in $(seq 80); do "$@" > /dev/null 2>&1 && return 0; sleep 0.25; done; return 1; }

at=$(mktemp -d)
hdiutil attach -quiet -nobrowse -readonly -mountpoint "$at" "$folder"/*.dmg
app="$HOME/Applications/Sound Board.app"
mkdir -p "$HOME/Applications"
ditto "$at/Sound Board.app" "$app"
hdiutil detach -quiet "$at"
program="$app/Contents/MacOS/Sound Board"

check "--version" test "$("$program" --version)" = "$(cat "$(dirname "$0")/../../VERSION")"
# nothing of Homebrew's may be needed: it isn't there on other Macs
find "$app" -type f \( -name '*.dylib' -o -name '*.so' -o -perm +111 \) -print0 | xargs -0 otool -L 2> /dev/null \
    | grep -E '^\s+(/opt/homebrew|/usr/local)' | sort | uniq -c > "$pictures/foreign.txt"
check "only its own libraries" test ! -s "$pictures/foreign.txt"
head "$pictures/foreign.txt"

mkdir -p "$HOME/Music/Soundboard"
cp /System/Library/Sounds/Glass.aiff /tmp/glass.aiff && afconvert -f WAVE -d LEI16 /tmp/glass.aiff "$HOME/Music/Soundboard/Glass.wav"
"$program" > "$pictures/window.txt" 2>&1 &
window=$!
check "the service starts" until_ pgrep -f hoeen-soundboard-service
sleep 6
check "the window stays open" kill -0 $window
screencapture -x "$pictures/1-window.png"
"$program" --play Glass; echo "--play: $? (1 without speakers)"
sleep 1
screencapture -x "$pictures/2-play.png"
cat "$pictures/window.txt"
service=$(pgrep -f hoeen-soundboard-service)
"$app/Contents/Helpers/Sound Board Service.app/Contents/MacOS/hoeen-soundboard-service" --quit
sleep 2
check "--quit ends the service" test -z "$(pgrep -f hoeen-soundboard-service)"
check "and the window" bash -c "! kill -0 $window 2> /dev/null"
echo "service was $service"
ls "$HOME/Library/Logs/DiagnosticReports" 2> /dev/null | grep -i sound && cp "$HOME"/Library/Logs/DiagnosticReports/*ound* "$pictures/"
exit $failed
