# Builds the engine side against musl, to be linked statically. Used by
# scripts/linux_build.sh.
FROM alpine:3.22
RUN apk add --no-cache build-base cmake ninja linux-headers file
