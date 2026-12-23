#!/bin/bash
# Builds the rpm, in the container of the Containerfile:
#   podman build -t hoeen-soundboard-rpm build-aux/rpm
#   podman run --rm -v .:/source:ro -v ./dist:/dist hoeen-soundboard-rpm bash /source/build-aux/rpm/build.sh
set -euo pipefail
source=$(cd "$(dirname "$0")/../.." && pwd) out=${1:-/dist} work=${WORK:-/tmp/work}
mkdir -p "$out"
rpmbuild -bb --define "_topdir $work/rpm" --define "board_version $(cat "$source/VERSION")" --define "board_source $source" \
    "$source/build-aux/rpm/hoeen-soundboard.spec"
cp "$work"/rpm/RPMS/x86_64/*.rpm "$out/"
ls -l "$out"/*.rpm
