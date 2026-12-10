#!/bin/sh
# Build Linux 0.01 inside an amd64 Debian container (gcc -m32 + bin86).
cd "$(dirname "$0")"
exec docker run --rm --platform linux/amd64 -v "$PWD":/work -w /work/src linux001-build make "$@"
