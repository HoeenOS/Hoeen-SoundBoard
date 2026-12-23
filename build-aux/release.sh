#!/bin/bash
# Makes a release out of the built packages: release.sh FOLDER NOTES
# Every file in FOLDER gets a name of the same kind, so that they stand in order on the release's page (the app finds its
# update by the name's ending: app/hoeensoundboard/update.py), and SHA256SUMS is added. NOTES: the page's text, which
# file is for which system and what CHANGELOG.md says of this version.
set -euo pipefail
source=$(cd "$(dirname "$0")/.." && pwd) folder=$1 notes=$2
version=$(cat "$source/VERSION")
name=Hoeen-Sound-Board-$version

rename() {      # what it ends with now, and then
    local found=("$folder"/*"$1")
    [ ${#found[@]} = 1 ] && [ -f "${found[0]}" ] || { echo "Not exactly one *$1 in $folder" >&2; exit 1; }
    [ "${found[0]}" = "$folder/$name$2" ] || mv "${found[0]}" "$folder/$name$2"
}
rename .pkg.tar.zst -arch-x86_64.pkg.tar.zst
rename .rpm -fedora-x86_64.rpm
rename .AppImage -linux-x86_64.AppImage
rename .tar.gz -linux-x86_64.tar.gz
rename .dmg -macos-arm64.dmg
rename .exe -windows-setup.exe
(cd "$folder" && sha256sum "$name"* > SHA256SUMS)

changes=$(awk -v version="## $version" '$0 == version {on = 1; next} /^## / {on = 0} on' "$source/CHANGELOG.md" \
    | sed -e ':all' -e 'N;$!b all' -e 's/\n  */ /g' -e 's/^\n*//')      # (GitHub keeps line breaks here)
[ -n "$changes" ] || { echo "CHANGELOG.md says nothing of $version" >&2; exit 1; }
cat > "$notes" << NOTES
## Which file?

| System | File |
|---|---|
| Windows 10 and 11 | \`$name-windows-setup.exe\` |
| macOS 15 and newer, Apple chips | \`$name-macos-arm64.dmg\` |
| Arch and its relatives | \`$name-arch-x86_64.pkg.tar.zst\` |
| Fedora, openSUSE Tumbleweed | \`$name-fedora-x86_64.rpm\` |
| any other Linux | \`$name-linux-x86_64.AppImage\` |
| any other Linux, installed | \`$name-linux-x86_64.tar.gz\` |

How to install each, and what to do when Windows or macOS warns: [README](https://github.com/HoeenOS/Hoeen-SoundBoard#download)

## What's new

$changes
NOTES
