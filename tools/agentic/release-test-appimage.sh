#!/usr/bin/env bash
#
# Tests a release AppImage on the machine it runs on: the reported version, that no Python is
# bundled, that ngspice's code models are, and the end-to-end tests of qa/tests/agentic_e2e,
# headless and with viewers.  Needs python3 with pytest, and xvfb-run.
#
# The version check starts the AppImage itself.  The end-to-end tests start its programs some
# hundred times, so they run from one extracted copy.  FUSE is not needed.
#
# Usage: tools/agentic/release-test-appimage.sh APPIMAGE VERSION
set -euo pipefail

if [[ $# -ne 2 ]]; then
    echo "usage: $0 APPIMAGE VERSION" >&2
    exit 2
fi

APPIMAGE="$( realpath "$1" )"
VERSION="$2"
HERE="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
WORK="$( mktemp -d )"
trap 'rm -rf "${WORK}"' EXIT

# Test the bundled files and defaults, not a KiCad of this machine.
for name in $( compgen -e | grep -E '^(KICAD|AGENTIC)' || true ); do
    unset "${name}"
done

# The tests take a program path, and the AppImage takes the program as its first argument.
wrap() {
    printf '#!/bin/sh\nexec "%s" %s "$@"\n' "$1" "$2" > "$3"
    chmod +x "$3"
}

wrap "${APPIMAGE}" kicad-cli "${WORK}/appimage-kicad-cli"
APPIMAGE_EXTRACT_AND_RUN=1 "${HERE}/release-check-version.py" "${VERSION}" "${WORK}/appimage-kicad-cli"

( cd "${WORK}" && "${APPIMAGE}" --appimage-extract > /dev/null )
APPDIR_COPY="$( dirname "$( find "${WORK}" -maxdepth 2 -name AppRun | head -1 )" )"

if find "${APPDIR_COPY}" \( -name 'libpython*' -o -name 'python3*' \) | grep .; then
    echo "error: the AppImage bundles Python" >&2
    exit 1
fi

test -f "${APPDIR_COPY}/lib/ngspice/spice2poly.cm" || { echo "error: no ngspice code models" >&2; exit 1; }
echo "no Python bundled; ngspice code models present"

wrap "${APPDIR_COPY}/AppRun" kicad-cli "${WORK}/kicad-cli"
wrap "${APPDIR_COPY}/AppRun" kicad "${WORK}/kicad"

KICAD_CLI="${WORK}/kicad-cli" KICAD_BIN="${WORK}/kicad" xvfb-run -a python3 -m pytest -v -p no:cacheprovider \
    "${HERE}/../../qa/tests/agentic_e2e"

echo "AppImage OK"
