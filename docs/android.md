# Android companion development

## Toolchain

The project uses Kotlin 2.0.21, Jetpack Compose, Android Gradle Plugin 8.7.3,
the Gradle 8.9 wrapper and JDK 17–22. The development machine has JDK 21.
The compile and target SDK is 35 with build tools 35.0.0. The minimum is
API 29 (Android 10) to use platform TLS 1.3 and pending MediaStore downloads.
See [AGP compatibility](https://developer.android.com/build/releases/agp-8-7-0-release-notes),
[Android 10 TLS](https://developer.android.com/about/versions/10/behavior-changes-all#tls-1.3)
and [shared storage](https://developer.android.com/training/data-storage/shared/media).

Use a normal Linux account from the repository root. If the required packages
are already available, set ANDROID_HOME to that SDK. Otherwise, after reviewing
the SDK terms, unpack Google's [command-line tools](https://developer.android.com/studio)
so the executable is at build/android-sdk/cmdline-tools/latest/bin/sdkmanager.
Check the archive against Google's published checksum before using it.

```bash
export ANDROID_HOME="$PWD/build/android-sdk"
export ANDROID_USER_HOME="$PWD/build/android-home"
"$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" --sdk_root="$ANDROID_HOME" \
    'platforms;android-35' 'build-tools;35.0.0'
./scripts/check-environment.sh
./scripts/build-android.sh
```

Review any requested licenses interactively. The script verifies the wrapper
JAR, runs the shared wire examples as Android JVM unit tests and assembles
a debug APK. By default the local Gradle cache, SDK settings and generated
debug key live under build/. The first build needs access to Google Maven,
Maven Central and Gradle. Once cached, use `./scripts/build-android.sh --offline`.
Install platform tools through the SDK manager if ADB is missing. This
workspace reuses the system platform tools under /usr/lib/android-sdk.
For IDE builds, set `sdk.dir` in the ignored android/local.properties file
to the absolute SDK path. Keep it consistent with ANDROID_HOME.
The APK target is `android/app/build/outputs/apk/debug/app-debug.apk`.
The build does not install anything on a phone.

For a full debug check, include Android Lint. Run the first command online
once to cache its dependencies. Subsequent runs can use the offline command.

```bash
./scripts/build-android.sh :app:lintDebug
./scripts/build-android.sh --offline --max-workers=1 :app:lintDebug
apk=android/app/build/outputs/apk/debug/app-debug.apk
"$ANDROID_HOME/build-tools/35.0.0/apksigner" verify --verbose "$apk"
"$ANDROID_HOME/build-tools/35.0.0/zipalign" -c 4 "$apk"
```

## Test without a phone

```bash
./scripts/test-interop.sh
```

This builds the Qt test host and compiles the same Java transport that ships
inside the Kotlin app. It needs the Linux dependencies, JDK, curl and OpenSSL.
The first invocation fetches a checksum-pinned JVM implementation of org.json.
The Android runtime provides its own implementation. The test uses temporary
keys, private pipes and loopback TCP. It covers the shared GLP examples, a
wrong certificate, pairing, uploads and downloads, hashes, media ranges,
conflicts, cancellation, trusted reconnect and default denial in both
directions. It does not exercise Android Keystore, Compose, document providers,
camera access, discovery or media decoding.

## Phone validation

With the intended phone unlocked and USB debugging explicitly authorized,
check the attached model and OS before installing the debug build. The
commands below assume a single authorized device.

```bash
adb devices -l
adb shell getprop ro.product.model
adb shell getprop ro.build.version.release
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

1. Join the same private network. In desktop **Devices**, select its LAN or
   tether interface and create an invitation. Loopback is for local tests only.
   On Android scan the QR code or enter the private invitation. Compare the
   full phone fingerprint on both screens before approving on Linux.
2. From Linux share one test folder with the appropriate permissions in
   **Files → Connected device**. On the phone choose **Browse desktop files**.
   Open a subfolder, upload a disposable document, save a file and verify the
   contents in **Downloads → GVA Connect**. Try cancelling a large transfer.
3. Share a phone folder through the system picker and review the read-only
   confirmation. Refresh on Linux and try downloading a visible file. Test
   revocation and verify the desktop cannot create, rename or delete items.
   The app only uses the selected provider tree for that connection.
4. Test playback with both read and stream permissions. Seek in both
   directions, rotate the phone and press Back to stop the player. Refresh
   the file listing without reconnecting. Leave the phone app for a minute
   during desktop playback, then check that the desktop still has access.
   Try a missing permission and stop the share during playback.
   A provider that cannot seek may still support sequential downloads.
5. Reconnect via **Listen for peer** on Linux and the saved desktop on Android.
   Android NSD can supply untrusted address hints when Linux advertises. If it
   is unavailable, enter the current numeric IP and port. Confirm that no
   folder is shared until selected again. Forget the test pairing on both ends.

The phone initiates connections to Linux. While connected, a
[connected device foreground service](https://developer.android.com/develop/background-work/services/fgs/service-types#connected-device)
keeps the session active. The phone player pauses when you switch apps.
Return and tap Play to resume. To see a Disconnect shortcut on Android 13+,
choose **Show connection and Disconnect in notifications** and allow
[notifications](https://developer.android.com/develop/ui/views/notifications/notification-permission).
You can also disconnect in the app. Removing the app from Recents ends
the session. The phone runs one transfer at a time. There is no automatic
reconnect or resumption after connection loss. Use a private network and test data. See the
[hardware plan](manual-tests.md) and [security boundaries](../SECURITY.md).

## Remote control checks

Update both apps together. An older host may reject the new capability
list. Use the same Android signing key for an in-place upgrade. Reconnect
using the saved desktop if its fingerprint is unchanged. Re-select any
folders you want to share.

### See the phone on the laptop

1. Use a data cable and accept USB debugging only for your computer.
   In **Remote Control → Phone screen**, select the phone and choose
   **Start mirror**. Verify that input is off by default. A black area in
   a protected app is expected. GVA protects its own activity to keep
   pairing data private. Press Home on the phone to try a normal screen.
2. Use Left Alt+F in scrcpy for fullscreen. Close the window or choose
   **Stop mirror**. If video stalls, try a smaller longest edge, lower
   frame rate or lower bitrate before starting again.
3. To use the mouse and keyboard, explicitly enable and confirm phone
   input when starting a new mirror. Try Left Alt+H for Home, Left Alt+B
   for Back, Left Alt+S for Recents and Left Alt+R for rotation where
   supported. GVA hides unsupported controls or leaves them disabled.
   **Save screenshot…** requires a new filename and saves a PNG locally.
4. For wireless ADB, enable **Wireless debugging** on the phone on a
   trusted Wi-Fi network. In GVA choose **Wireless debugging… → Pair new
   device**. Enter the private IPv4 address, pairing port and six-digit
   code from **Pair device with pairing code**. Then use **Connect paired
   device** with the separate connection port on the main Wireless
   debugging screen. Choose **Disconnect wireless ADB** with that address
   and port when finished. To revoke trust, forget the computer on Android.

### Use the phone to control Linux

1. Connect over the hotspot as above. On Linux, select the Wi-Fi interface
   and trusted phone under **Devices**, then **Listen for peer**. Choose
   **Reconnect** on the phone. USB debugging is unnecessary for this direction.
2. On Linux, open **Remote Control → Control this computer**, choose just
   the controls needed and confirm **Allow for this session**. In the
   phone's **Remote** tab, slide one finger, tap for left click, hold for
   right click or scroll with two fingers. Try typing in a disposable
   text editor. Keyboard layout and available characters depend on X11.
3. **Stop control** from either side, then reconnect and verify the grant
   is gone. Opening an approved app, locking or making a power request ends
   the grant first. Decline the separate Linux prompt during testing.
   Linux screen video on Android is planned for Phase 5b.

## Release signing

Debug keys are for development. For release packaging, create a dedicated
keystore outside the repository, keep a protected backup and inject signing
credentials through local signing tools or protected CI. The release variant
has no embedded signing configuration. Before distribution, align the
unsigned APK, sign it with the SDK's apksigner using the release key, verify
the signature and certificate fingerprint, and test an upgrade on hardware.
No release key or signed release is included.
