#!/bin/bash
set -eu
src="$1"
output="$2"
shift 2
objects=()
for arch in "$@"; do
  obj="$output.$arch.o"
  xcrun swiftc -target "$arch-apple-macosx12.0" -module-name FreeSCP -parse-as-library -O \
    -module-cache-path "$PWD/shortcut-cache" -emit-object "$src" -o "$obj"
  objects+=("$obj")
done
xcrun lipo -create "${objects[@]}" -output "$output"
