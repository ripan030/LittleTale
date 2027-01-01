#!/bin/sh
# Downloads the prebuilt ONNX Runtime for Linux x86-64 into third_party/, which
# Git ignores. The avatar and narration models are run with it. CMake runs this when needed.
# The version is the one the prebuilt sherpa-onnx was built against, so the two
# change together.
set -eu

version=1.28.2
sha256=d7209b8751b27b862b0c76332c2e20e203396edb5dab700ecf4bb485cf147415
name=onnxruntime-linux-x64-$version
url=https://github.com/microsoft/onnxruntime/releases/download/v$version/$name.tgz

folder=$(cd "$(dirname "$0")/.." && pwd)/third_party
mkdir -p "$folder"
temporary=$(mktemp -d "$folder/download.XXXXXX")
trap 'rm -rf "$temporary"' EXIT

curl -fL --retry 3 -o "$temporary/$name.tgz" "$url"
echo "$sha256  $temporary/$name.tgz" | sha256sum -c -
tar -xzf "$temporary/$name.tgz" -C "$temporary"
# The files keep their release dates, so without this a build folder made with
# another version would not notice the change and recompile
find "$temporary/$name" -type f -exec touch {} +
rm -rf "$folder/onnxruntime"
mv "$temporary/$name" "$folder/onnxruntime"
echo "ONNX Runtime $version is in $folder/onnxruntime"
