#!/bin/sh
# Downloads the prebuilt sherpa-onnx library for Linux x86-64, and its C header,
# into third_party/, which Git ignores. Narration uses it. CMake runs this when
# needed.
set -eu

version=1.13.8
library_sha256=3892d184be41027e18165e67f549cd4e4cdd8dcd73ac5579e97afd55e14e30b6
header_sha256=2a1b95084be8fd1deb3228fcad2fd3f7f0258b64582f7402281ec174c7b7f4ce
name=sherpa-onnx-v$version-linux-x64-shared-lib
library_url=https://github.com/k2-fsa/sherpa-onnx/releases/download/v$version/$name.tar.bz2
header_url=https://raw.githubusercontent.com/k2-fsa/sherpa-onnx/v$version/sherpa-onnx/c-api/c-api.h

folder=$(cd "$(dirname "$0")/.." && pwd)/third_party
mkdir -p "$folder"
temporary=$(mktemp -d "$folder/download.XXXXXX")
trap 'rm -rf "$temporary"' EXIT

curl -fL --retry 3 -o "$temporary/$name.tar.bz2" "$library_url"
echo "$library_sha256  $temporary/$name.tar.bz2" | sha256sum -c -
curl -fL --retry 3 -o "$temporary/c-api.h" "$header_url"
echo "$header_sha256  $temporary/c-api.h" | sha256sum -c -
tar -xjf "$temporary/$name.tar.bz2" -C "$temporary"

# Only the C library is kept. The package's own ONNX Runtime is left out, so
# that the app has one: the one in third_party/onnxruntime.
new="$temporary/sherpa-onnx"
mkdir -p "$new/lib" "$new/include/sherpa-onnx/c-api"
mv "$temporary/$name/lib/libsherpa-onnx-c-api.so" "$new/lib/"
mv "$temporary/c-api.h" "$new/include/sherpa-onnx/c-api/"
find "$new" -type f -exec touch {} +  # So that builds notice a new version
echo "$version" > "$new/VERSION"
rm -rf "$folder/sherpa-onnx"
mv "$new" "$folder/sherpa-onnx"
echo "sherpa-onnx $version is in $folder/sherpa-onnx"
