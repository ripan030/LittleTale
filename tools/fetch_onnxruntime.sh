#!/bin/sh
# Downloads the prebuilt ONNX Runtime for Linux x86-64 into third_party/, which
# Git ignores. The avatar models are run with it. CMake runs this when needed.
set -eu

version=1.32.0
sha256=bb169b7e374731730d2ae406fb39de7be4b315f413a9132efe896261c31bb503
name=onnxruntime-linux-x64-$version
url=https://github.com/microsoft/onnxruntime/releases/download/v$version/$name.tgz

folder=$(cd "$(dirname "$0")/.." && pwd)/third_party
mkdir -p "$folder"
temporary=$(mktemp -d "$folder/download.XXXXXX")
trap 'rm -rf "$temporary"' EXIT

curl -fL --retry 3 -o "$temporary/$name.tgz" "$url"
echo "$sha256  $temporary/$name.tgz" | sha256sum -c -
tar -xzf "$temporary/$name.tgz" -C "$temporary"
rm -rf "$folder/onnxruntime"
mv "$temporary/$name" "$folder/onnxruntime"
echo "ONNX Runtime $version is in $folder/onnxruntime"
