#!/usr/bin/env bash
#
# Builds the source tarball of an agentic-kicad release:
#   OUTDIR/agentic-kicad-VERSION-src.tar.gz
# with every tracked file of HEAD under one top folder agentic-kicad-VERSION/.  So that a build
# from it reports the release without git, the tarball's copy of the tree differs from HEAD in:
#   - cmake/KiCadVersion.cmake: KICAD_SEMANTIC_VERSION is 10.99.0-agentic-VERSION (upstream
#     reads the version from this file when there is no git; the file in git is not changed);
#   - agentic/VERSION.txt (the MCP server's version) and agentic/COMMIT.txt, which are added.
#
# Usage: tools/agentic/release-source.sh VERSION OUTDIR
# The tarball is reproducible: file order, owners and timestamps come from the commit.
set -euo pipefail

if [[ $# -ne 2 ]]; then
    echo "usage: $0 VERSION OUTDIR" >&2
    exit 2
fi

VERSION="$1"
NAME="agentic-kicad-${VERSION}"
mkdir -p "$2"
OUTDIR="$( realpath "$2" )"
cd "$( dirname "${BASH_SOURCE[0]}" )/../.."

if ! git diff --quiet HEAD --; then
    echo "error: tracked files differ from HEAD; release from a clean checkout" >&2
    exit 1
fi

if grep -q '^160000' <<< "$( git ls-files -s )"; then
    echo "error: the tree has submodules, which this script does not pack" >&2
    exit 1
fi

COMMIT="$( git rev-parse HEAD )"
MTIME="$( git log -1 --format=%cI HEAD )"
STAGE="$( mktemp -d -p "${OUTDIR}" .release-source.XXXXXX )"
trap 'rm -rf "${STAGE}"' EXIT

git archive --prefix="${NAME}/" HEAD | tar -xf - -C "${STAGE}"

VERSION_FILE="${STAGE}/${NAME}/cmake/KiCadVersion.cmake"
sed -i -E "s/^(set\( KICAD_SEMANTIC_VERSION \"[0-9]+\.[0-9]+\.[0-9]+)[^\"]*(\" \))/\1-agentic-${VERSION}\2/" \
    "${VERSION_FILE}"

if ! grep -q -- "-agentic-${VERSION}\" )" "${VERSION_FILE}"; then
    echo "error: cannot set the version in cmake/KiCadVersion.cmake; did upstream change it?" >&2
    exit 1
fi

printf '%s\n' "${VERSION}" > "${STAGE}/${NAME}/agentic/VERSION.txt"
printf '%s\n' "${COMMIT}" > "${STAGE}/${NAME}/agentic/COMMIT.txt"

LC_ALL=C tar -cf - -C "${STAGE}" --sort=name --mtime="${MTIME}" --owner=0 --group=0 --numeric-owner \
    --mode='u+rw,go+r,go-w' --format=gnu "${NAME}" | gzip -n -6 > "${STAGE}/src.tar.gz"
mv "${STAGE}/src.tar.gz" "${OUTDIR}/${NAME}-src.tar.gz"

echo "${OUTDIR}/${NAME}-src.tar.gz (commit ${COMMIT})"
