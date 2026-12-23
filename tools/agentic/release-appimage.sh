#!/usr/bin/env bash
#
# Builds the x86_64 AppImage of an agentic-kicad release from its source tarball
# (tools/agentic/release-source.sh):
#   OUTDIR/agentic-kicad-VERSION-x86_64.AppImage
#
# It uses KiCad's own AppImage recipe (gitlab.com/kicad/packaging/kicad-appimage, GPLv3) and its
# prebuilt dependency images, both pinned below, with these differences:
#   - KICAD_AGENTIC is on, and the build type is Release;
#   - no Python: the MCP server runs no scripts (capability `code`), and nothing else needs it;
#   - no self-update (patches 0006 and 0007) and no update check: they would replace the fork with
#     KiCad's own AppImage;
#   - no crash reporting to KiCad (patch 0019).
#
# After merging upstream, move RECIPE_COMMIT and the images to ones of the merge's date.  KiCad
# deletes its dated library images after some months; the pull then fails and needs a newer pin.
#
# Usage: tools/agentic/release-appimage.sh TARBALL VERSION OUTDIR
# Needs docker with buildx, git, and network access.
set -euo pipefail

if [[ $# -ne 3 ]]; then
    echo "usage: $0 TARBALL VERSION OUTDIR" >&2
    exit 2
fi

TARBALL="$( realpath "$1" )"
VERSION="$2"
mkdir -p "$3"
OUTDIR="$( realpath "$3" )"
FILE="agentic-kicad-${VERSION}-x86_64.AppImage"

RECIPE_URL="https://gitlab.com/kicad/packaging/kicad-appimage.git"
RECIPE_COMMIT="6b3bfc4e6abb2c57b7230f7a83d19617b6f99fb3"
REGISTRY="registry.gitlab.com/kicad/packaging/kicad-appimage"

BASE_TAG="base-722a638a0c19@sha256:7234b8d178504e2f10aa4385babe14fd94246016926be29db719ce31d59c1702"
WX_TAG="wx-3e3ccab35c6cf37b989c1f1e3340a3eb731317e8-pa4db4301-b22356c038010-egl@sha256:e232fecf88539e3764d534cf3f3b9d7b4a4bd50c6c33e246326f0d16f795981f"
OCCT_TAG="occt-V7_9_1-b22356c038010@sha256:2825c26182777882a779accd9dde5321e83331621e10ac363c537b00b735d4c1"
NGSPICE_TAG="ngspice-45.2-b22356c038010@sha256:b39adf626270ca1a6d7ddf50bda99a5e500c55f0c7db9adf89f4d3fb3f889c15"
LIBS_TAG="libs-master-20261109@sha256:2f6f48691954141437bec77602b9d0fa34e38f6dbc8658c90ebdb44a7dd0b3cd"
PACKAGES3D_TAG="packages3d-master-20261109@sha256:54801da05b110cdc1a2f069d83643cde378b15eea00e56e2953668f6620d2fb3"

PATCHES=(
    0001-Add-AppImage-to-platform-string.patch
    0014-Allow-EGL-backend-in-AppImage-on-X11.patch
    0015-Fix-intermittent-OpenGL-failure-on-GTK-realize-race.patch
    0018-Fix-Python-child-environment-for-IPC-API-plugins-master.patch
    0020-Use-bundled-certificates-for-native-HTTPS-master.patch
)

WORK="$( mktemp -d -p "${OUTDIR}" .release-appimage.XXXXXX )"
trap 'rm -rf "${WORK}"' EXIT

git init -q "${WORK}/recipe"
git -C "${WORK}/recipe" fetch -q --depth 1 "${RECIPE_URL}" "${RECIPE_COMMIT}"
git -C "${WORK}/recipe" checkout -q FETCH_HEAD

tar -xzf "${TARBALL}" -C "${WORK}"
SRC="${WORK}/agentic-kicad-${VERSION}"
MAJOR="$( sed -nE 's/^set\( KICAD_SEMANTIC_VERSION "([0-9]+)\..*/\1/p' "${SRC}/cmake/KiCadVersion.cmake" )"

# An empty build context named like the wxPython image replaces it.
mkdir "${WORK}/empty" "${WORK}/out"

docker buildx build --progress=plain --target build-kicad --output "type=local,dest=${WORK}/out" \
    --build-context "kicad-src=${SRC}" \
    --build-context "${REGISTRY}/wxpython:none=${WORK}/empty" \
    --build-arg "REGISTRY=${REGISTRY}" \
    --build-arg "BASE_TAG=${BASE_TAG}" \
    --build-arg "WX_TAG=${WX_TAG}" \
    --build-arg "WXPYTHON_TAG=none" \
    --build-arg "OCCT_TAG=${OCCT_TAG}" \
    --build-arg "NGSPICE_TAG=${NGSPICE_TAG}" \
    --build-arg "LIBS_TAG=${LIBS_TAG}" \
    --build-arg "PACKAGES3D_TAG=${PACKAGES3D_TAG}" \
    --build-arg "KICAD_PATCHES=${PATCHES[*]}" \
    --build-arg "CMAKE_EXTRA_ARGS=-DCMAKE_BUILD_TYPE=Release -DKICAD_AGENTIC=ON -DKICAD_UPDATE_CHECK=OFF" \
    --build-arg "KICAD_BUILD_TYPE=Release" \
    --build-arg "KICAD_BUILD_RELEASE=${VERSION}" \
    --build-arg "KICAD_BUILD_MAJVERSION=${MAJOR}" \
    --build-arg "APPIMAGE_PREFIX=agentic-kicad" \
    --build-arg "ENABLE_PYTHON_BUNDLE=0" \
    --build-arg "SHARUN_VERSION=v0.8.1" \
    --build-arg "SHARUN_SHA256=18d970f56eca2c527ffd3993b161b6bc340055129db14b394a77cb67d8bbfff9" \
    --build-arg "URUNTIME_VERSION=v0.5.6" \
    --build-arg "URUNTIME_SHA256=6416a112fac1e9983b1c0738cd140f17dc1205f515b9bdb36b4607ef98ee2a70" \
    --build-arg "DWARFS_VERSION=v0.14.1" \
    --build-arg "DWARFS_SHA256=f3a117fd6d5b7304944b199af7fdb8086a48c509ea2e9832255d8f9a54c98587" \
    "${WORK}/recipe"

mv "${WORK}/out/${FILE}" "${OUTDIR}/${FILE}"
chmod 755 "${OUTDIR}/${FILE}"
ls -l "${OUTDIR}/${FILE}"
