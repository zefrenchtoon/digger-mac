#!/usr/bin/env bash
# Builds Digger for Macintosh 68k inside the Retro68 Docker image.
set -euo pipefail

show_help() {
  cat <<'USAGE'
Usage: build.sh [options]

Options:
  --image <name>       Docker image (default: ghcr.io/autc04/retro68)
  --build-dir <dir>    Build output directory (default: build-retro68)
  --clean              Remove the build directory before configuring
  -h, --help           Show this help and exit

The project is mounted at /src in the container. The Retro68 toolchain is
provided by the Docker image at /Retro68-build/toolchain.
USAGE
}

DOCKER_IMAGE="${DOCKER_IMAGE:-ghcr.io/autc04/retro68}"
BUILD_DIR="${BUILD_DIR:-build-retro68}"
CLEAN=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --image)
      DOCKER_IMAGE="$2"
      shift 2
      ;;
    --build-dir)
      BUILD_DIR="$2"
      shift 2
      ;;
    --clean)
      CLEAN=1
      shift
      ;;
    -h|--help)
      show_help
      exit 0
      ;;
    *)
      echo "Unknown option: $1" >&2
      show_help
      exit 2
      ;;
  esac
done

cd "$(dirname "$0")"

if HOST_PWD_WIN="$(pwd -W 2>/dev/null)"; then
  HOST_PROJECT_DIR="${HOST_PWD_WIN}"
else
  HOST_PROJECT_DIR="$(pwd)"
fi

MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*' docker run --rm \
  -v "${HOST_PROJECT_DIR}:/src" \
  -e BUILD_DIR="${BUILD_DIR}" \
  -e CLEAN="${CLEAN}" \
  -i "${DOCKER_IMAGE}" /bin/bash <<"EOF"
    set -euo pipefail
    cd /src
    if [ "${CLEAN}" = "1" ]; then rm -rf "${BUILD_DIR}"; fi
    cmake -S . -B "${BUILD_DIR}" \
      -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
    cmake --build "${BUILD_DIR}"
    test -f "${BUILD_DIR}/Digger.bin"
    test -f "${BUILD_DIR}/DiggerMac.dsk"
EOF

echo "Build complete: ${BUILD_DIR}/DiggerMac.dsk"
