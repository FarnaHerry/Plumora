#!/usr/bin/env bash
# Runs on a fresh GitHub-hosted runner. Gradle never receives the release key.
set -euo pipefail
umask 077
: "${ANDROID_KEYSTORE_BASE64:?}" "${ANDROID_STORE_PASSWORD:?}" "${ANDROID_KEY_ALIAS:?}" "${ANDROID_KEY_PASSWORD:?}"
tools="$ANDROID_HOME/build-tools/35.0.0"
unsigned=unsigned/Plumora-android-arm64-unsigned.apk
signed=Plumora-android-arm64.apk
# SHA-256 of the public signing certificate. Keep this stable across Android updates.
expected=5cb47b9082fae1b43fc811223f10f371ca559a8aa4076358bec710d4e3afb82a

"$tools/zipalign" -c -P 16 4 "$unsigned"
info=$("$tools/aapt" dump badging "$unsigned")
version=$(awk '/versionName / {print $2}' platform/android/build.gradle)
code=$(awk '/versionCode / {print $2}' platform/android/build.gradle)
grep -Fq "package: name='dev.farna.plumora' versionCode='$code' versionName=$version " <<< "$info"
grep -Fq "native-code: 'arm64-v8a'" <<< "$info"
if grep -q '^application-debuggable' <<< "$info"; then
  echo 'Refusing a debuggable APK' >&2
  exit 1
fi

keystore=$(mktemp "$RUNNER_TEMP/plumora-XXXXXXXX.jks")
trap 'rm -f -- "$keystore"' EXIT
printf '%s' "$ANDROID_KEYSTORE_BASE64" | tr -d '\r\n' | base64 --decode > "$keystore"
unset ANDROID_KEYSTORE_BASE64
"$tools/apksigner" sign --ks "$keystore" --ks-type JKS --ks-key-alias "$ANDROID_KEY_ALIAS" \
  --ks-pass env:ANDROID_STORE_PASSWORD --key-pass env:ANDROID_KEY_PASSWORD \
  --v4-signing-enabled false --out "$signed" "$unsigned"
unset ANDROID_STORE_PASSWORD ANDROID_KEY_PASSWORD ANDROID_KEY_ALIAS
rm -f -- "$keystore"

report=$("$tools/apksigner" verify --verbose --print-certs "$signed")
actual=$(awk '/^Signer #[0-9]+ certificate SHA-256 digest:/ {print $NF}' <<< "$report")
if [[ $actual != "$expected" ]]; then
  echo 'Unexpected Android signing certificate' >&2
  exit 1
fi
echo "Verified Plumora ARM64 $version (build $code), certificate SHA-256 $actual"
