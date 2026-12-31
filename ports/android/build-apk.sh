#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail

port_dir=$(cd -- "$(dirname -- "$0")" && pwd)
: "${ANDROID_SDK_ROOT:?Set ANDROID_SDK_ROOT to the Android SDK directory}"
: "${ANDROID_NDK_HOME:=$ANDROID_SDK_ROOT/ndk/28.2.13676358}"
: "${ANDROID_BUILD_TOOLS_DIR:=$ANDROID_SDK_ROOT/build-tools/35.0.0}"
: "${ANDROID_PORT_BUILD_DIR:=$port_dir/build}"
: "${ANDROID_ABI:=arm64-v8a}"
: "${JAVAC:=javac}"
mkdir -p "$ANDROID_PORT_BUILD_DIR"
build_dir=$(cd -- "$ANDROID_PORT_BUILD_DIR" && pwd)
build_tools=$ANDROID_BUILD_TOOLS_DIR
project="${ANDROID_PORT_CMAKE_DIR:-$build_dir/cmake-$ANDROID_ABI}"
apk_stage=$(mktemp -d -- "$build_dir/package.XXXXXXXX")
trap 'rm -rf -- "$apk_stage"' EXIT
version=$(sed -n 's/.*android:versionName="\([^"]*\)".*/\1/p' "$port_dir/AndroidManifest.xml")
apk="$build_dir/MuseScore-Android-$version-$ANDROID_ABI.apk"
if [[ "${MUSE_ANDROID_VST3_SIDELOAD:-0}" == 1 ]]; then
    apk="$build_dir/MuseScore-Android-$version-$ANDROID_ABI-vst3-sideload.apk"
fi

for required in "$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" "$build_tools/aapt2" "$build_tools/zipalign" \
    "$build_tools/apksigner" "$build_tools/d8" "$build_tools/core-lambda-stubs.jar" \
    "$ANDROID_SDK_ROOT/platforms/android-35/android.jar"; do
    if [[ ! -r $required ]]; then
        printf 'Missing Android SDK component %s\n' "$required" >&2
        exit 1
    fi
done
if ! command -v "$JAVAC" >/dev/null; then
    printf 'Missing Java compiler %s\n' "$JAVAC" >&2
    exit 1
fi

pack_fonts=${MUSE_ANDROID_PACK_FONTS:-OFF}
case "$pack_fonts" in ON|OFF) ;; *) echo "MUSE_ANDROID_PACK_FONTS must be ON or OFF" >&2; exit 1;; esac
solid_fonts=${MUSE_ANDROID_SOLID_FONTS:-OFF}
case "$solid_fonts" in ON|OFF) ;; *) echo "MUSE_ANDROID_SOLID_FONTS must be ON or OFF" >&2; exit 1;; esac
if [[ "$solid_fonts" == ON && "$pack_fonts" != ON ]]; then
    echo "Solid fonts require MUSE_ANDROID_PACK_FONTS=ON" >&2; exit 1
fi

vst3_options=(-DMUSE_ANDROID_VST3_SIDELOAD=OFF -DMUSE_NATIVE_VST3_SDK="")
if [[ "${MUSE_ANDROID_VST3_SIDELOAD:-0}" == 1 ]]; then
    : "${MUSE_NATIVE_VST3_SDK:?Set path to audited official Steinberg SDK}"
    if [[ "${MUSE_ANDROID_PLAY_DISTRIBUTION:-0}" == 1 ]]; then
        echo "External native VST3 downloads are not available in a Play distribution" >&2
        exit 1
    fi
    vst3_options=(-DMUSE_ANDROID_VST3_SIDELOAD=ON "-DMUSE_NATIVE_VST3_SDK=$MUSE_NATIVE_VST3_SDK")
fi
if [[ "${MUSE_ANDROID_PLAY_DISTRIBUTION:-0}" == 1 ]]; then
    vst3_options+=(-DMUSE_ANDROID_PLAY_DISTRIBUTION=ON)
else
    vst3_options+=(-DMUSE_ANDROID_PLAY_DISTRIBUTION=OFF)
fi
cmake -S "$port_dir" -B "$project" -G Ninja \
    -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$ANDROID_ABI" -DANDROID_PLATFORM=android-30 -DANDROID_STL=c++_static \
    -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DMUSE_ANDROID_PACK_FONTS="$pack_fonts" "${vst3_options[@]}"
cmake --build "$project" --target musescore_android --parallel "${ANDROID_BUILD_JOBS:-2}"

asset_dir="$apk_stage/assets"
mkdir -p "$apk_stage/lib/$ANDROID_ABI"
asset_options=()
if [ "${MUSE_BUNDLE_LOCALES:-0}" = 1 ]; then asset_options+=(--bundle-locales); fi
python3 "$port_dir/stage_assets.py" "$asset_dir" "${asset_options[@]}"
if [[ "$pack_fonts" == ON ]]; then
    solid_options=()
    if [[ "$solid_fonts" == ON ]]; then solid_options+=(--solid); fi
    python3 "$port_dir/pack_fonts.py" "$asset_dir" --cache "$build_dir/font-cache" "${solid_options[@]}"
    brotli_source=$(sed -n 's/^FETCHCONTENT_SOURCE_DIR_BROTLI_FONTS:PATH=//p' "$project/CMakeCache.txt")
    cp "${brotli_source:-$project/_deps/brotli_fonts-src}/LICENSE" "$asset_dir/notices/Brotli.txt"
fi
cp -R "$port_dir/res" "$apk_stage/res"
mkdir -p "$apk_stage/res/drawable-nodpi" "$apk_stage/res/mipmap-nodpi" "$asset_dir/branding"
cp "$port_dir/branding/launcher_foreground.png" "$apk_stage/res/drawable-nodpi/musescore_icon_foreground.png"
cp "$port_dir/branding/launcher_fallback.png" "$apk_stage/res/mipmap-nodpi/musescore_icon.png"
cp "$port_dir/../../src/framework/learn/qml/Muse/Learn/resources/marc_sabatella.jpg" "$asset_dir/branding/"
"$build_tools/aapt2" compile --dir "$apk_stage/res" -o "$apk_stage/compiled-resources.zip"
openal_source=$(sed -n 's/^FETCHCONTENT_SOURCE_DIR_OPENAL_SOFT:PATH=//p' "$project/CMakeCache.txt")
cp "${openal_source:-$project/_deps/openal_soft-src}/COPYING" "$asset_dir/notices/OpenAL-Soft.txt"
cp "$port_dir/../../src/framework/audio/thirdparty/fluidsynth/fluidsynth-2.3.3/LICENSE" "$asset_dir/notices/FluidSynth.txt"
cp "$port_dir/../../src/framework/audio/thirdparty/flac/flac-1.4.3/COPYING.Xiph" "$asset_dir/notices/FLAC.txt"
cp "$port_dir/../../src/framework/audio/thirdparty/lame/COPYING" "$asset_dir/notices/LAME.txt"
cp "$port_dir/../../src/framework/audio/thirdparty/opus/opus-1.5.2/COPYING" "$asset_dir/notices/Opus.txt"
cp "$port_dir/../../src/framework/audio/thirdparty/opusenc/libopusenc-0.2.1/COPYING" "$asset_dir/notices/OpusEnc.txt"
cp "$port_dir/../../share/sound/MS Basic_License.md" "$asset_dir/notices/MS_Basic_License.md"
if [[ "${MUSE_ANDROID_VST3_SIDELOAD:-0}" == 1 ]]; then
    cp "$MUSE_NATIVE_VST3_SDK/LICENSE.txt" "$asset_dir/notices/Steinberg-VST3-SDK.txt"
fi
harfbuzz_source=$(sed -n 's/^FETCHCONTENT_SOURCE_DIR_HARFBUZZ:PATH=//p' "$project/CMakeCache.txt")
cp "${harfbuzz_source:-$project/_deps/harfbuzz-src}/COPYING" "$asset_dir/notices/HarfBuzz.txt"
nanosvg_source=$(sed -n 's/^FETCHCONTENT_SOURCE_DIR_NANOSVG:PATH=//p' "$project/CMakeCache.txt")
cp "${nanosvg_source:-$project/_deps/nanosvg-src}/LICENSE.txt" "$asset_dir/notices/NanoSVG.txt"
ndk_bin="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt"
for host_dir in "$ndk_bin"/*; do
    if [[ -x $host_dir/bin/llvm-strip ]]; then
        "$host_dir/bin/llvm-strip" -o "$apk_stage/lib/$ANDROID_ABI/libmusescore_android.so" \
            "$project/app/libmusescore_android.so"
        break
    fi
done

android_jar="$ANDROID_SDK_ROOT/platforms/android-35/android.jar"
activity_class="org/musescore/studio/androidport/FileActivity"
# Reuse the bridge only for identical sources, platform and compiler inputs.
java_sources=("$port_dir/java/${activity_class%/*}/"*.java)
dex_key=$(python3 - "$0" "$android_jar" "$build_tools/d8" "$build_tools/lib/d8.jar" "$build_tools/core-lambda-stubs.jar"     "$(command -v "$JAVAC")" "$("$JAVAC" -version 2>&1)" "${java_sources[@]}" <<'PYTHON'
import hashlib, pathlib, sys
digest = hashlib.sha256()
for arg in sys.argv[1:]:
    digest.update(arg.encode() + b"\0")
    path = pathlib.Path(arg)
    if path.is_file():
        digest.update(hashlib.sha256(path.read_bytes()).digest())
print(digest.hexdigest())
PYTHON
)
dex_cache="$build_dir/bridge-$dex_key.dex"
if [[ -s $dex_cache ]]; then
    cp "$dex_cache" "$apk_stage/classes.dex"
    echo "Reusing Android bridge"
else
    mkdir -p "$apk_stage/classes"
    # Android's API stub jar omits javac's lambda bootstrap signatures.
    # The matching build-tools provides these; D8 subsequently desugars the bridge.
    "$JAVAC" -source 8 -target 8 -encoding UTF-8 -proc:none -bootclasspath "$android_jar:$build_tools/core-lambda-stubs.jar" \
        -d "$apk_stage/classes" "$port_dir/java/${activity_class%/*}/"*.java
    "$build_tools/d8" --min-api 30 --lib "$android_jar" --output "$apk_stage" "$apk_stage/classes/${activity_class%/*}/"*.class
    cp "$apk_stage/classes.dex" "$apk_stage/bridge.dex"
    mv "$apk_stage/bridge.dex" "$dex_cache"
fi
mode=(--debug-mode)
if [[ -n ${ANDROID_RELEASE_SIGNING_DIR:-} ]]; then
    mode=()
fi
asset_compression=()
if [[ "$pack_fonts" == ON ]]; then asset_compression+=(-0 brfont); fi
"$build_tools/aapt2" link -I "$android_jar" \
    --manifest "$port_dir/AndroidManifest.xml" "${mode[@]}" "${asset_compression[@]}" "$apk_stage/compiled-resources.zip" -A "$asset_dir" -o "$apk_stage/unsigned.apk"
(
    cd -- "$apk_stage"
    zip -9 -q unsigned.apk "lib/$ANDROID_ABI/libmusescore_android.so"
    zip -9 -q unsigned.apk classes.dex
)
# Build-only optional compression; keep every ZIP entry byte-identical
# after inflation. Re-align and sign only after this transformation.
if [[ "${MUSE_APK_ZOPFLI:-OFF}" == ON ]]; then
    python3 "$port_dir/repack_apk.py" "$apk_stage/unsigned.apk" \
        "lib/$ANDROID_ABI/libmusescore_android.so" --cache "$build_dir/zopfli-cache"
elif [[ "${MUSE_APK_ZOPFLI:-OFF}" != OFF ]]; then
    echo "MUSE_APK_ZOPFLI must be ON or OFF" >&2; exit 1
fi
"$build_tools/zipalign" -P 16 -f 4 "$apk_stage/unsigned.apk" "$apk_stage/aligned.apk"

if [[ -n ${ANDROID_RELEASE_SIGNING_DIR:-} ]]; then
    # API 30+ verifies APK Signature Scheme v3 and its proof of rotation.
    # The old debug private key is not required when signing future releases.
    signing=$ANDROID_RELEASE_SIGNING_DIR
    for required in studio.p12 studio.lineage password; do
        test -s "$signing/$required" || { echo "Missing release signing file $required" >&2; exit 1; }
    done
    "$build_tools/apksigner" sign --ks "$signing/studio.p12" --ks-key-alias studio \
        --ks-pass "file:$signing/password" --lineage "$signing/studio.lineage" --rotation-min-sdk-version 28 \
        --v1-signing-enabled false --v2-signing-enabled false --v3-signing-enabled true \
        --out "$apk" "$apk_stage/aligned.apk"
else
    keystore="$build_dir/debug.keystore"
    if [[ ! -f $keystore ]]; then
        keytool -genkeypair -keystore "$keystore" -storepass android -keypass android \
            -alias androiddebugkey -dname 'CN=Android Debug,O=Android,C=US' -keyalg RSA -keysize 2048 -validity 10000
    fi
    "$build_tools/apksigner" sign --ks "$keystore" --ks-key-alias androiddebugkey \
        --ks-pass pass:android --key-pass pass:android --out "$apk" "$apk_stage/aligned.apk"
fi
"$build_tools/apksigner" verify --verbose "$apk"
"$build_tools/zipalign" -P 16 -c 4 "$apk"
printf '\n%s\n' "$apk"
