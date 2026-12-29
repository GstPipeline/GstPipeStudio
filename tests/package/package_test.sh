#!/usr/bin/env bash
# package_test.sh – installs a package on a clean Ubuntu, in a container of its own, and uses it as a person would.
#
#   tests/package/package_test.sh <a .deb> <ubuntu, for example 24.04>      (needs docker and the network; some five minutes)
#
# Exit: 0 when everything held.
set -euo pipefail
[ $# = 2 ] && [ -f "$1" ] || { sed -n '2,6p' "${BASH_SOURCE[0]}" >&2; exit 2; }
DEB="$(realpath "$1")"
UBUNTU=$2
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec docker run --rm --init --volume "$DEB:/given/gstpipestudio.deb:ro" --volume "$HERE/in_container.sh:/given/test.sh:ro" \
    "ubuntu:$UBUNTU" bash /given/test.sh
