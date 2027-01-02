#!/usr/bin/env bash
# Run at the repository root with Gradle 8.13 and JDK 17.
set -euo pipefail
variant=${1:-debug}
case "$variant" in
  debug) task=assembleDebug; suffix=debug; artifact_name=debug ;;
  release) task=assembleRelease; suffix=release-unsigned; artifact_name=unsigned ;;
  *) echo 'Usage: build.sh [debug|release]' >&2; exit 2 ;;
esac
build="$PWD/build-android"
ndk="${ANDROID_NDK_ROOT:-${ANDROID_HOME:?}/ndk/29.0.14206865}"
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-23 -DANDROID_STL=c++_static \
  -DHUXERUI_ANDROID_RESOURCE_OUTPUT_ROOT="$build/assets"
cmake --build "$build" --target Plumora --parallel 3
cmake --install "$build" --component Plumora --prefix "$build/licenses"
mkdir -p "$build/res/drawable-nodpi" "$build/jniLibs/arm64-v8a"
cp assets/plumora.png "$build/res/drawable-nodpi/"
# Retain symbols in the original native build, not in the APK payload.
strip=("$ndk"/toolchains/llvm/prebuilt/*/bin/llvm-strip)
"${strip[0]}" --strip-unneeded -o "$build/jniLibs/arm64-v8a/libPlumora.so" "$build/libPlumora.so"
test -s "$build/assets/arm64-v8a/package/huxerui/resources.bin"
gradle -p platform/android "$task" --no-daemon
version=$(awk '/^project\(Plumora VERSION / {print $3}' CMakeLists.txt)
artifact="$build/Plumora-${version:?}-android-arm64-$artifact_name.apk"
cp platform/android/build/outputs/apk/"$variant"/*-"$suffix".apk "$artifact"
unzip -Z1 "$artifact" > "$build/files.txt"
grep -Fx 'lib/arm64-v8a/libPlumora.so' "$build/files.txt"
grep -Fx 'assets/huxerui/resources.bin' "$build/files.txt"
