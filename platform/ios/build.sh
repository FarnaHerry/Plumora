#!/usr/bin/env bash
# Build an arm64 Simulator app with the framework's generated link response file.
set -euo pipefail
sdk=$(xcrun --sdk iphonesimulator --show-sdk-path)
core="$PWD/build-ios/huxerui-ios/Plumora"
app="$PWD/build-ios/Plumora.app"
cmake -S . -B build-ios -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT="$sdk" \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=17.0 \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build-ios --target Plumora_huxerui_ios_core --parallel 3
mkdir -p "$app/HuxerUI"
cmake --install build-ios --component Plumora --prefix "$app"
xcrun --sdk iphonesimulator clang++ -target arm64-apple-ios17.0-simulator -isysroot "$sdk" \
  @"$core/link.rsp" -o "$app/Plumora"
cp platform/ios/Info.plist "$app/"
cp assets/plumora.png "$app/Icon.png"
cp -R "$core/resources/package/." "$app/HuxerUI/"
test -s "$app/HuxerUI/huxerui/resources.bin"
plutil -lint "$app/Info.plist"
codesign --force --sign - "$app"
version=$(plutil -extract CFBundleShortVersionString raw "$app/Info.plist")
ditto -c -k --keepParent "$app" "build-ios/Plumora-${version:?}-ios-arm64-simulator.zip"
