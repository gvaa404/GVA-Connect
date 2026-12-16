#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../android"
if [[ ! -x gradlew || ! -f gradle/wrapper/gradle-wrapper.jar || ! -f app/build.gradle.kts ]]; then
    echo 'Android project and Gradle wrapper pending Phase 4. See docs/android.md.' >&2
    exit 1
fi
exec ./gradlew :app:assembleDebug
