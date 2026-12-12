#!/bin/sh
# Builds and tests the engine side for Linux in a container, from this tree,
# which is not written to. The build stays in a Docker volume, so that the next
# one is quick.
#
#   scripts/linux_build.sh <musl|glibc> <x64|arm64>
#
# JOBS sets how many compile at once: 4 if it is not set, as a compiler can
# take 1 GB.
set -eu

usage() {
  echo "usage: $0 <musl|glibc> <x64|arm64>" >&2
  exit 2
}

[ $# -eq 2 ] || usage
libc=$1
arch=$2
case $libc in musl | glibc) ;; *) usage ;; esac
case $arch in
  x64) platform=linux/amd64 ;;
  arm64) platform=linux/arm64 ;;
  *) usage ;;
esac

root=$(cd "$(dirname "$0")/.." && pwd)
image=iv-linux-$libc:$arch
volume=iv-linux-$libc-$arch
jobs=${JOBS:-4}

docker build --platform "$platform" -t "$image" \
  -f "$root/docker/linux-$libc.Dockerfile" "$root/docker"
docker run --rm --platform "$platform" \
  -v "$root:/src:ro" -v "$volume:/build" -w /src "$image" sh -c "
    cmake --preset linux-$libc-release -B /build \
    && cmake --build /build -j $jobs -- -k 0 \
    && ctest --test-dir /build -j $jobs --timeout 300 --output-on-failure"
