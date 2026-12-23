#!/usr/bin/env bash
#
# Checks that a release source tarball builds on its own: unpacks it into an empty folder (no
# git), builds the programs and the agentic unit tests, checks the reported version, and runs the
# unit and end-to-end tests.  Needs the packages of install-deps.sh, ninja-build, python3-pytest
# and xvfb.  ccache is used when it is installed.
#
# Usage: tools/agentic/release-test-source.sh TARBALL VERSION WORKDIR
set -euo pipefail

if [[ $# -ne 3 ]]; then
    echo "usage: $0 TARBALL VERSION WORKDIR" >&2
    exit 2
fi

TARBALL="$( realpath "$1" )"
VERSION="$2"
mkdir -p "$3"
WORK="$( realpath "$3" )"
JOBS="${JOBS:-$( nproc )}"
SRC="${WORK}/agentic-kicad-${VERSION}"
BUILD="${WORK}/build"

if [[ -e "${SRC}" || -e "${BUILD}" ]]; then
    echo "error: ${WORK} already holds an unpacked release" >&2
    exit 1
fi

tar -xzf "${TARBALL}" -C "${WORK}"
test -d "${SRC}" || { echo "error: ${SRC} is missing from the tarball" >&2; exit 1; }
test ! -e "${SRC}/.git" || { echo "error: the tarball contains .git" >&2; exit 1; }

# Without this, git would find a repository that happens to hold WORKDIR and use its version.
export GIT_CEILING_DIRECTORIES="${WORK}"

LAUNCHER=()

if command -v ccache > /dev/null; then
    LAUNCHER=( -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache )
fi

cmake -S "${SRC}" -B "${BUILD}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DKICAD_AGENTIC=ON \
    -DKICAD_BUILD_QA_TESTS=ON -DKICAD_USE_CMAKE_FINDPROTOBUF=ON "${LAUNCHER[@]}"
ninja -C "${BUILD}" -j "${JOBS}" kicad kicad-cli eeschema_kiface pcbnew_kiface gerbview_kiface \
    pl_editor_kiface pcb_calculator_kiface cvpcb_kiface qa_agentic_core \
    api_schema_build_copy schema_build_copy bitmap_archive_build

export KICAD_RUN_FROM_BUILD_DIR=1
"${SRC}/tools/agentic/release-check-version.py" "${VERSION}" "${BUILD}/kicad/kicad-cli"
xvfb-run -a ctest --test-dir "${BUILD}" -R '^qa_agentic_(core|e2e)$' --output-on-failure

echo "source tarball OK: it builds without git and passes the agentic tests"
