#!/usr/bin/env bash
# Build a release-style APK without Gradle: NDK cmake -> javac -> d8 -> aapt2 -> zipalign -> apksigner
set -euo pipefail
cd "$(dirname "$0")/.."
NDK=${NDK:-/home/user/android-sdk/ndk/26.1.10909125}
SDK=${SDK:-/home/user/android-sdk}
BT=$SDK/build-tools/34.0.0
AJAR=$SDK/platforms/android-34/android.jar
OUT=build/apk
rm -rf $OUT && mkdir -p $OUT/classes $OUT/dex $OUT/pkg

echo "[1/6] native libraries (arm64-v8a + x86_64)"
for ABI in arm64-v8a x86_64; do
  cmake -S android/cpp -B build/android_$ABI \
    -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake \
    -DANDROID_ABI=$ABI -DANDROID_PLATFORM=android-26 \
    -DCMAKE_BUILD_TYPE=Release -DANDROID_STL=c++_static >/dev/null
  cmake --build build/android_$ABI -j2 >/dev/null
  echo "  $ABI $(du -h build/android_'$ABI'/libstarisle.so | cut -f1)"
done

echo "[2/6] java compile (ecj, falls back to javac)"
if command -v javac >/dev/null 2>&1; then
  javac -source 8 -target 8 -classpath "$AJAR" -d $OUT/classes android/java/com/starisle/game/*.java
else
  [ -f build/tools/ecj.jar ] || { mkdir -p build/tools; curl -sSL -o build/tools/ecj.jar \
     https://repo1.maven.org/maven2/org/eclipse/jdt/ecj/3.33.0/ecj-3.33.0.jar; }
  java -jar build/tools/ecj.jar -source 8 -target 8 -nowarn -proceedOnError \
    -bootclasspath "$AJAR" -d $OUT/classes android/java/com/starisle/game/*.java
fi

echo "[3/6] d8"
$BT/d8 --release --lib "$AJAR" --min-api 26 --output $OUT/dex $(find $OUT/classes -name '*.class')

echo "[4/6] aapt2"
$BT/aapt2 compile --dir android/res -o $OUT/res.zip >/dev/null
$BT/aapt2 link -o $OUT/base.apk -I "$AJAR" \
  --manifest android/AndroidManifest.xml \
  --min-sdk-version 26 --target-sdk-version 34 \
  --version-code 4 --version-name 0.2.4 \
  $OUT/res.zip

echo "[5/6] package"
cp $OUT/base.apk $OUT/pkg/app.apk
for ABI in arm64-v8a x86_64; do
  mkdir -p $OUT/pkg/lib/$ABI
  cp build/android_$ABI/libstarisle.so $OUT/pkg/lib/$ABI/
done
cp $OUT/dex/classes.dex $OUT/pkg/
(cd $OUT/pkg && zip -q -r app.apk lib classes.dex)
$BT/zipalign -f 4 $OUT/pkg/app.apk $OUT/aligned.apk

echo "[6/6] sign"
if [ ! -f android/debug.keystore ]; then
  keytool -genkeypair -keystore android/debug.keystore -alias androiddebugkey \
    -keyalg RSA -keysize 2048 -validity 10000 \
    -storepass android -keypass android \
    -dname "CN=StarIsle,O=Doubao,C=CN" >/dev/null 2>&1
fi
$BT/apksigner sign --ks android/debug.keystore --ks-pass pass:android \
  --key-pass pass:android --ks-key-alias androiddebugkey \
  --out StarIsle.apk $OUT/aligned.apk
$BT/apksigner verify --print-certs StarIsle.apk | head -3
ls -lh StarIsle.apk
