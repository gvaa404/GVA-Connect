#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")/.."
root=$PWD
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-"$root/build/android-sdk"}}
if [[ ! -d "$sdk" && -d "$HOME/Android/Sdk" ]]; then sdk="$HOME/Android/Sdk"; fi
if [[ ! -d "$sdk" && -d /usr/lib/android-sdk ]]; then sdk=/usr/lib/android-sdk; fi
for file in platforms/android-35/android.jar build-tools/35.0.0/aapt2; do
    if [[ ! -f "$sdk/$file" ]]; then
        echo "Missing $sdk/$file. See docs/android.md for SDK setup." >&2
        exit 1
    fi
done
export ANDROID_HOME="$sdk"
export GRADLE_USER_HOME=${GRADLE_USER_HOME:-"$root/build/android-gradle"}
export ANDROID_USER_HOME=${ANDROID_USER_HOME:-"$root/build/android-home"}
cd android
echo '498495120a03b9a6ab5d155f5de3c8f0d986a449153702fb80fc80e134484f17  gradle/wrapper/gradle-wrapper.jar' | sha256sum --check -
exec ./gradlew --no-daemon :app:testDebugUnitTest :app:assembleDebug "$@"
