#!/bin/bash
# Runs the Android app's library, front.c, Core.java and Inputs.java on this computer: `include` and `android` stand in
# for what they use of Android. Needs a JDK and, for its constants, a platform of the Android SDK.
set -e
cd "$(dirname "$0")/../.."
JAR=${ANDROID_JAR:-${ANDROID_HOME:-$HOME/Library/Android/sdk}/platforms/android-36/android.jar}
JDK=$(java -XshowSettings:properties -version 2>&1 | sed -n 's/^ *java.home = //p')
[ -f "$JAR" ] && [ -f "$JDK/include/jni.h" ] || { echo "no Android SDK or JDK"; exit 77; }
T=$(mktemp -d)
trap 'find "$T" -delete' EXIT
H=$PWD/guest/droidcheck
# The same package, but for where C looks for Android.
mkdir "$T/w"
cp -R workspace.blood core desktop android "$T/w/"
cp -R "$H"/include/* "$JDK"/include/jni.h "$JDK"/include/*/jni_md.h "$T/w/android/csrc/"
sed 's|"-O3"|"-O2", "-Icsrc"|; s|libs: \[[^]]*\], ||; s|"csrc/front.c"|&, "csrc/aaudio.c"|' android/package.blood > "$T/w/android/package.blood"
(cd "$T/w" && PATH="$HOME/.blood/bin:$PATH" blood build droid --release --emit cdylib -o "$T/libgekko.dylib" >&2)
mkdir "$T/app" "$T/stubs"
javac -nowarn --release 17 -d "$T/stubs" "$H"/android/*/*.java
javac -nowarn --release 17 -cp "$JAR" -d "$T/app" android/java/org/dolphinblood/{Core,Inputs}.java
javac -nowarn --release 17 -cp "$T/stubs:$T/app" -d "$T/app" "$H/Check.java"
# Without the GPU, then with Vulkan if it is here, in a window that shows nothing.
for how in software fast; do
    [ $how = fast ] && ! ls /opt/homebrew/lib/libvulkan* >/dev/null 2>&1 && continue
    mkdir "$T/files-$how"
    for again in "" again; do
        GEKKO_VK=surface DYLD_LIBRARY_PATH=/opt/homebrew/lib java --enable-native-access=ALL-UNNAMED -Djava.library.path="$T" -cp "$T/stubs:$T/app" org.dolphinblood.Check "$PWD/guest/gxSprites.dol" "$T/files-$how" $how $again
    done
    # The app hosts and the Mac's build joins, with another GPU's language where there is one.
    [ -x out/gekko ] || continue
    mkdir "$T/files-net-$how"
    [ $how = fast ] && other=metal-fast || other=software
    GEKKO_VK=surface DYLD_LIBRARY_PATH=/opt/homebrew/lib java --enable-native-access=ALL-UNNAMED -Djava.library.path="$T" -cp "$T/stubs:$T/app" org.dolphinblood.Check "$PWD/guest/gxSprites.dol" "$T/files-net-$how" $how "$PWD/out/gekko" $((27000 + $$ % 1000)) $other
done
# What the sound's output is told to do, by a program that plays music.
mkdir "$T/files-sound"
head -c 64 /dev/zero > "$T/sound"
DROIDCHECK_SOUND="$T/sound" java --enable-native-access=ALL-UNNAMED -Djava.library.path="$T" -cp "$T/stubs:$T/app" org.dolphinblood.Check "$PWD/guest/snd_modplay.dol" "$T/files-sound" software sound "$T/sound"
