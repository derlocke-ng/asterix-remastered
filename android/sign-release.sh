#!/usr/bin/env bash
# Sign a CI-built, zipaligned APK. Only the release job receives the secrets.
set -euo pipefail
umask 077
: "${ANDROID_KEYSTORE_BASE64:?Missing release keystore}"
: "${ANDROID_KEYSTORE_PASSWORD:?Missing release password}"
[[ $# == 2 ]] || { echo "Usage: $0 unsigned.apk signed.apk" >&2; exit 2; }
root=$(cd "$(dirname "$0")/.." && pwd)
export PATH="$ANDROID_HOME/build-tools/36.0.0:$PATH"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
printf '%s' "$ANDROID_KEYSTORE_BASE64" | base64 --decode > "$work/release.p12"
unset ANDROID_KEYSTORE_BASE64
apksigner sign --v4-signing-enabled false --ks "$work/release.p12" --ks-type PKCS12 \
    --ks-key-alias asterix-release --ks-pass env:ANDROID_KEYSTORE_PASSWORD \
    --out "$work/signed.apk" "$1"
unset ANDROID_KEYSTORE_PASSWORD
apksigner verify --verbose --print-certs "$work/signed.apk" > "$work/cert.txt"
actual=$(sed -n 's/^Signer #[0-9]* certificate SHA-256 digest: //p' "$work/cert.txt")
if [[ "$actual" != "$(<"$root/android/release-cert.sha256")" ]]; then
    echo "Unexpected Android signing certificate. Refusing to publish an incompatible update." >&2
    exit 1
fi
zipalign -c -P 16 4 "$work/signed.apk"
aapt2 dump badging "$work/signed.apk" > "$work/package.txt"
grep -F "package: name='io.github.derlockeng.asterix' versionCode='$("$root/android/version-code.sh")' versionName='$(<"$root/VERSION")'" "$work/package.txt"
echo "Verified Android certificate SHA-256: $actual"
install -m 644 "$work/signed.apk" "$2"
