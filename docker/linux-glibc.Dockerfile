# The same build against glibc, which the musl one is measured against. Its GCC
# is of the same major version as Alpine's. Used by scripts/linux_build.sh.
FROM ubuntu:24.04
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        g++-14 gcc-14 make cmake ninja-build ca-certificates file \
    && rm -rf /var/lib/apt/lists/*
ENV CC=gcc-14 CXX=g++-14
