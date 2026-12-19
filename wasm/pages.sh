#!/bin/sh
# Put together the GitHub Pages site for the wasm demo in DIR (default
# wasm/site): the page, the host, the kernel and the gzipped disk.
#
#   ./build.sh && wasm/build.sh && wasm/pages.sh [DIR]
set -e
cd "$(dirname "$0")"
DIR=${1:-site}
[ -f linux.wasm ] || { echo "pages.sh: run wasm/build.sh first" >&2; exit 1; }
[ -f ../out/hd.img ] || { echo "pages.sh: run ./build.sh first" >&2; exit 1; }
mkdir -p "$DIR"
cp index.html host.mjs linux.wasm "$DIR/"
gzip -9 -n -c ../out/hd.img > "$DIR/hd.img.gz"
touch "$DIR/.nojekyll"
ls -l "$DIR"
