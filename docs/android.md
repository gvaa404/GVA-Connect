# Android build prerequisites for Phase 4

Target a local development build with compile/target API 35, build tools 35.0.0,
Android Gradle Plugin 8.7.3, Gradle 8.9 and the installed JDK 21. Proposed minSdk
26 keeps notification channels and modern background limits available. Verify
the phone's actual OS and TLS 1.3 provider before pairing. Android 10 or newer
is the intended platform for native TLS 1.3. Do not downgrade GLP to fit a device.

No APK or Android client exists yet. With approval, unpack the official Android
command-line tools under ~/Android/Sdk/cmdline-tools/latest, then run

```bash
export ANDROID_HOME="$HOME/Android/Sdk"
export PATH="$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/platform-tools:$PATH"
sdkmanager --licenses
sdkmanager 'platform-tools' 'platforms;android-35' 'build-tools;35.0.0'
./scripts/check-environment.sh
```

Review licenses interactively. Android Studio is optional. Phase 4 must add the
verified Gradle wrapper and Kotlin/Compose project, tests and signing configuration.
Keep release credentials outside the repository. Only after a debug build and
USB authorization, check `adb devices -l`, `adb shell getprop ro.build.version.release`
and `adb install -r android/app/build/outputs/apk/debug/app-debug.apk`.
Grant storage only via the system picker and request sensitive permissions in context.

References include [sdkmanager](https://developer.android.com/tools/sdkmanager),
[AGP 8.7 compatibility](https://developer.android.com/build/releases/agp-8-7-0-release-notes)
and [Gradle JVM support](https://docs.gradle.org/current/userguide/compatibility.html).
