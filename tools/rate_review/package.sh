#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
sdk=${ANDROID_HOME:-/opt/android-sdk}
tools=$sdk/build-tools/35.0.0
api=$sdk/platforms/android-36/android.jar
out=$1
name=$2
key=$3
mkdir -p "$out/classes"
javac --release 8 -classpath "$api" -d "$out/classes" Review.java
jar cf "$out/review.jar" -C "$out/classes" .
"$tools/d8" --min-api 28 --lib "$api" --output "$out" "$out/review.jar"
"$tools/aapt2" compile --dir res -o "$out/res.zip"
"$tools/aapt2" link -I "$api" --manifest AndroidManifest.xml --min-sdk-version 28 --target-sdk-version 35 -o "$out/raw.apk" "$out/res.zip"
(cd "$out" && zip -qr -0 raw.apk assets)
zip -qj "$out/raw.apk" "$out/classes.dex"
"$tools/zipalign" -f 4 "$out/raw.apk" "$out/aligned.apk"
if [[ ! -f $key ]]; then
 keytool -genkeypair -keystore "$key" -storetype PKCS12 -alias lab -storepass android -keyalg RSA -keysize 2048 -validity 10000 -dname 'CN=Local Rate Review'
fi
"$tools/apksigner" sign --ks "$key" --ks-pass pass:android --v4-signing-enabled false --out "$name" "$out/aligned.apk"
"$tools/apksigner" verify --verbose "$name"
"$tools/zipalign" -c 4 "$name"
"$tools/aapt2" dump badging "$name" | grep -E 'package:|Version:|launchable|permission'
unzip -tq "$name"
ls -lh "$name"
sha256sum "$name"
