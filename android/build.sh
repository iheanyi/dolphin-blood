#!/bin/bash
# Builds out/dolphin-blood.apk. Needs the Android SDK (build tools, a platform, the NDK) and a JDK.
set -e
cd "$(dirname "$0")/.."
SDK=${ANDROID_HOME:-$HOME/Library/Android/sdk}
export ANDROID_NDK_HOME=${ANDROID_NDK_HOME:-$(ls -d "$SDK"/ndk/* | sort -V | tail -1)}
TOOLS=$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)
JAR=${ANDROID_JAR:-$SDK/platforms/android-36/android.jar}
O=out/android
mkdir -p $O/classes $O/lib/arm64-v8a
# Whole-program optimisation matters here: without it every memory access is a call.
blood build droid --target android-arm64 --release --lto full --emit cdylib -o $O/lib/arm64-v8a/libgekko.so
javac -nowarn --release 17 -cp "$JAR" -d $O/classes android/java/org/dolphinblood/*.java
"$TOOLS/d8" --release --min-api 28 --lib "$JAR" --output $O $(find $O/classes -name '*.class')
"$TOOLS/aapt2" compile --dir android/res -o $O/res.zip
"$TOOLS/aapt2" link -I "$JAR" --manifest android/AndroidManifest.xml -o $O/app.apk $O/res.zip
(cd $O && zip -q app.apk classes.dex && zip -q -0 app.apk lib/arm64-v8a/libgekko.so)
"$TOOLS/zipalign" -f -P 16 4 $O/app.apk $O/aligned.apk
# Kept outside the project: an app signed with another key can't replace this one without losing its saves.
KEY=${KEYSTORE:-$HOME/.android/dolphin-blood.keystore}
[ -f $KEY ] || keytool -genkeypair -keystore $KEY -storepass android -alias debug -dname CN=debug -keyalg RSA -validity 10000 >/dev/null 2>&1
"$TOOLS/apksigner" sign --ks $KEY --ks-pass pass:android --out out/dolphin-blood.apk $O/aligned.apk
ls -l out/dolphin-blood.apk
