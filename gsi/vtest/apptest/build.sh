#!/bin/sh
# Builds vtest.apk: SDK build-tools + platform 30, the NDK (dectest), the clips
# in ../clips (any *.mp4/*.webm; ../clips/mkclips.sh makes them).
# usage: SDK=<sdk> NDK=<ndk> sh build.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd); W=$HERE/out; rm -rf $W; mkdir -p $W/lib/arm64-v8a $W/assets $W/classes
BT=$(ls -d $SDK/build-tools/* | sort -V | tail -1); JAR=$SDK/platforms/android-30/android.jar
"$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android30-clang" -O2 -Wall \
	-o $W/lib/arm64-v8a/libdectest.so "$HERE/../../dectest/dectest.c" -lmediandk -landroid -ldl
cp "$HERE"/../clips/*.mp4 "$HERE"/../clips/*.webm $W/assets/ 2>/dev/null || :
javac -source 8 -target 8 -bootclasspath $JAR -classpath $JAR -d $W/classes $(find "$HERE/src" -name '*.java') 2>&1 | grep -v "warning" || :
"$BT/d8" --lib $JAR --min-api 30 --output $W $(find $W/classes -name '*.class')
"$BT/aapt2" link -o $W/base.apk -I $JAR --manifest "$HERE/AndroidManifest.xml" -A $W/assets
(cd $W && zip -q -0 base.apk lib/arm64-v8a/libdectest.so && zip -q base.apk classes.dex)
"$BT/zipalign" -f -p 4 $W/base.apk $W/aligned.apk
[ -f "$HERE/debug.keystore" ] || keytool -genkeypair -keystore "$HERE/debug.keystore" -storepass android \
	-keypass android -alias vtest -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=vtest" >/dev/null 2>&1
"$BT/apksigner" sign --ks "$HERE/debug.keystore" --ks-pass pass:android --out "$HERE/vtest.apk" $W/aligned.apk
echo "built $HERE/vtest.apk"
