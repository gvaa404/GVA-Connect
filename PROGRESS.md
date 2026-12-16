# Implementation record

## Phase 0 — workspace and tools

The initial tree contained empty directories and no commits. The visible system
is Linux Mint 22.3, x86_64, XFCE on X11. Inspection reported 7.6 GiB RAM and
159 GiB free on the project filesystem. The desktop toolchain includes GCC 13.3,
CMake 3.28.3, Ninja 1.11.1, Qt 6.4.2, OpenSSL 3.0.13, SQLite 3.45.1,
libqrencode 4.1.1, MPV 0.37 and FFmpeg 6.1.1. Avahi was active on the host.
The sandbox cannot query the system bus. Qt PDF development files are absent.

ADB 34.0.4 and scrcpy **2.7** are on PATH. Java 21 is available. The partial
system Android SDK lacks sdkmanager, API 35 and build tools 35.0.0. No Gradle
wrapper exists yet. See [Android setup](docs/android.md). No Android Studio
installation, system configuration changes or phone tests were performed.

The CMake Debug configuration and initial Qt Test executable built successfully.
The environment test passed TLS 1.3 and JPEG, GIF and PNG availability checks.

## Phase 1 — native Linux desktop

Implemented the Qt Widgets shell, sidebar, local device and interface details,
QSettings preferences and reset, light/dark/system palette, tray integration,
single-instance lock, XDG paths, bounded event logs and user launcher. Added
local list/grid browsing, history, filtering, text and image previews, PDF first
page and external MPV process management. See linux/, assets/icons/, packaging/,
scripts/ and tests/tst_desktop.cpp.

Debug and Release builds each passed both CTest suites. Qt offscreen tests
rendered the 1100×670 window, checked saved settings, decoded image, WebP and
PDF fixtures and ran MPV with null outputs on a generated MP4. The initial
Release offscreen sample reported 0.471 s to the event loop, 46,756 KiB RSS
and 0.00% of one core over five seconds at scheduler tick resolution. Network
interface enumeration was restricted in that sample. These are short runs.

Live XFCE tray, hardware playback, phone sessions and desktop scaling remain
manual checks. Browsing is local and read-only. No file leaves the computer.
Disabled pages mark later phases. The optional player uses a separate window.

## Phase 2 — Linux GLP implementation

Added the independent glp library in linux/network and linux/security, Devices
and QR views under linux/ui, the GLP schema and wire vectors in shared/, a Linux
development peer and Qt tests in tests/. See [GLP 1.0](shared/protocol/GLP.md)
for the implemented heartbeat profile and [security](SECURITY.md) for limits.

* Each side presents a persistent P-256 certificate. Explicit invitations use a
  random token, host certificate pin, one attempt and a fingerprint approval
  dialog. The code accepts only a self-signed leaf with a valid signature and
  checks pins before the client sends a token. Identity files require user-only
  access. Multiple peers can be remembered, with one live session in the UI.
* Trusted sessions require both saved fingerprints and an explicit listener.
  Settings persist TCP and discovery ports. Discovery uses optional Avahi
  tools and IPv4 announcements. Private IPv4, IPv6 ULA and loopback addresses
  are supported by the connection code. No network listener runs at startup.
* The first loopback test failed because Qt's self-signed check returned false
  for the generated end-entity certificate. The fix verifies the leaf signature
  using OpenSSL, preserving the CA restriction and the fingerprint checks.
  The separate Linux peer successfully completed a pinned TLS 1.3 heartbeat.
* The automated checks run with temporary homes or keys. The restricted sandbox
  blocks loopback and interface access, so network tests ran in the host context.
  Tests cover partial frames, invalid lengths and versions, identity persistence
  and permissions, invitations, wrong pins, stale tokens, denial, reconnect,
  discovery parsing, UI approval, cancellation and connection loss.
* The installer was exercised in a disposable home. It refused an existing
  installation and refused to remove a modified file. Cancellation and a clean
  uninstall passed. The generated amd64 package contains only the program,
  launcher and SVG icon. It was inspected without system installation.

### X11 measurements

The first Release run on X11 during a build reported 1.677 s startup,
67,616 KiB RSS and 3.40% of a core over five seconds. The temporary profile
could not authenticate to the session manager. A second run after compilation
omitted session restoration for the temporary home. It reached the first
event-loop callback in 0.892 s, used 67,456 KiB RSS and averaged 0.20% of one
core over ten seconds after a three-second settling period. These are short
local measurements, not sustained performance or transfer benchmarks.

### Open items at the end of Phase 2

Test two physical hosts, QR scanning, multicast, directed broadcasts, IPv6,
firewall policy, hotspot isolation and USB tethering. The Linux app generates a
QR code and accepts manual text. It does not scan codes. Trust grants are
stored but all privileged protocols remain unavailable. Automatic reconnect,
live interface-change monitoring, richer capability negotiation and structured
wire error responses are pending. Discovery currently refreshes on demand.

File access and streaming were deferred to Phase 3. Remote input, notifications
and clipboard operations remain unavailable. Phase 4 needs the Android setup above.
No physical Moto G34, cross-device or production security validation was performed.

### Final verification for this milestone

Both Debug and Release compiled. All four CTest suites passed in each build,
with zero skips in the Qt logs. Added regression coverage for attempts to
list files before authentication and reuse a heartbeat ID after authentication.
The four suites cover environment, desktop behavior, GLP and the pairing dialog.
The Release package was generated under build/packages. The install and
uninstall checks passed using a temporary home. Nothing was installed globally.

From the repository root run

```bash
./scripts/check-environment.sh
./scripts/build-linux.sh
./scripts/test.sh
./scripts/run-linux.sh
```

Use `./scripts/package-linux.sh` to regenerate the development package.
The [README](README.md) includes loopback testing instructions.

## Phase 3 — Linux peer file sharing and streaming

The 0.2.0 development build adds a negotiated files-v1 extension in
linux/network, the [wire contract](shared/protocol/GLP.md) and
[binary examples](shared/test-vectors/files.json). Heartbeat-only sessions
remain supported. A new `--files` mode in tests/peer.cpp shares a disposable
directory on loopback using its own temporary identity.

* linux/files contains the approved directory boundary, paging, permission
  checks and transfer queue. A peer can browse one explicitly approved
  directory per session. Creating folders, moving, renaming and deleting
  require a second confirmation on the owner device. A new share rotates
  the directory identifier. The saved grants never auto-share a folder.
* Each peer may originate one request at a time while serving the other.
  Disk work runs through Qt Concurrent with blocks up to 60 KiB. Receivers
  publish a new file only after length and SHA-256 checks. Cancellation and
  failed transfers drop the anonymous temporary file.
* linux/ui adds the Connected device tab, sharing indicator and Transfers
  page. The queue shows progress, average speed, estimated time remaining,
  pause, resume, cancel, retry and access to the local download folder.
  Non-media previews use verified temporary copies up to 32 MiB.
* linux/media adds seekable GLP reads and an authenticated loopback adapter
  for MPV. The first test exposed an incompatibility between a standard-input
  playlist and MPV's external reference restrictions. The player now receives
  its private authorization header on standard input with external references
  still disabled.

### Linux verification

* All eight CTest suites passed in Debug (10.45 seconds) and Release
  (10.77 seconds) with zero Qt skips. The sandbox blocks sockets, so the tests used the host loopback
  interface. The four added suites are tst_storage, tst_files, tst_stream
  and tst_file_ui. Qt offscreen screenshots covered the 1100×670 desktop and
  845×500 connected browser and queue. UI tests exercised folder navigation,
  text preview, the owner's Yes and No buttons, stopping sharing and clearing
  the listing on disconnect.
* A separate Linux test process paired and returned matching uploaded bytes.
  In-process TLS tests sent a 5 MiB + 22 byte file in both directions, checked
  SHA-256, empty files, simultaneous uploads in opposite directions, pause
  and resume, cancellation, retry and connection loss. Tests also exercised
  grant denial, stale shares, invalid paths, hard links, symlink replacement,
  checksum mismatch, a concurrent name conflict and same-size source edits.
  A sparse file test read four bytes at a 5 GiB offset.
* An FFmpeg-generated MP4 played through real MPV with null audio and video
  output. The stream test rejected missing permissions and missing local
  authorization, then compared three byte ranges including a backwards seek.
* Both builds launched under XFCE on X11 using disposable profiles. Release
  reached its first event-loop callback in 0.452 seconds. After settling for
  three seconds it averaged 0.00% of one core at scheduler tick resolution
  over ten idle seconds and used 69,800 KiB RSS. This short sample excludes
  active transfers and playback.
* The user installer and uninstaller passed the disposable-home checks,
  including cancellation and protection of existing or modified files.
  CPack generated build/packages/gva-connect_0.2.0_amd64.deb. Inspection
  confirmed the package contains the executable, launcher and SVG icon.
  No system installation was performed.

### Current limits

Remote browsing loads at most 4,096 entries per folder. Sorting and filtering
cover loaded items. The session queue holds 256 records. Pause and resume
require the same live connection. Reconnect, reapprove and restart interrupted
transfers from zero. There is no recursive folder transfer, persistent
SQLite history, remote grid or remote thumbnail cache yet. A Linux filesystem
with anonymous temporary file and hard-link support is required to receive.

At the end of Phase 3 the environment lacked sdkmanager, Android platform
35, build-tools 35.0.0 and the project Gradle wrapper.
Two physical hosts, long multi-GB transfers, hardware playback, a Moto G34,
router, hotspot and tethering tests, and production security review remain open.

### Desktop editor follow-up

The reported Storage.h editor error had no accompanying diagnostic. GCC
accepted the header on its own with Qt flags. CMake now exports the compile
database for editor integration, and Storage.h directly includes the Qt
types and POSIX time declaration it uses. The isolated header check passed
with the generated Debug command and `-Werror`. Both builds passed all eight
suites afterwards. See [editor setup](docs/troubleshooting.md) for the local
VS Code settings. The live Problems panel was unavailable for inspection.

## Phase 4 — Android companion

The Kotlin/Compose app lives in android/app. Its Java transport is also
compiled by scripts/test-interop.sh so it can run on the JDK against a
separate Qt process built from tests/interop/host.cpp. The Qt host is a
loopback test target and is excluded from the normal build and package.

* The phone initiates a TLS 1.3 connection using an Android Keystore key.
  The app supports a private QR or manual invitation, a fingerprint check
  on Linux, saved desktop pins and addresses, explicit reconnect, forgetting
  a desktop and untrusted NSD address hints.
* The file browser supports paged listings, uploads from the document picker,
  verified downloads to Downloads/GVA Connect, transfer progress and
  cancellation. A pending MediaStore row protects partial downloads from
  normal browsing. Media3 reads GLP ranges through a custom data source.
* A phone owner can select and confirm a read-only document tree for one
  connection. The client denies desktop writes and file management. Random
  access for streaming is optional. The phone may still upload individual
  files to a Linux folder with write permission.

### Toolchain and checks

The project-local SDK uses Android platform 35 revision 2, build tools 35.0.0
and command-line tools 24.0.0. The two SDK archives and the command-line tools
were checked against Google's package metadata. The SDK links to the system
platform tools, which provide ADB 34.0.4. The Gradle 8.9 distribution and
wrapper JAR passed their SHA-256 checks. The build uses JDK 21, Android Gradle
Plugin 8.7.3 and Kotlin 2.0.21. The SDK, build caches, debug keys and IDE paths
are ignored by Git. See [Android setup](docs/android.md).

The first Android test compilation exposed a call to JSONObject.similar()
that only existed in the JVM test library. The vector reader now compares
objects and arrays recursively with Android-compatible methods. All four
debug unit tests passed without skips. They cover shared control and file
vectors, paths, malformed invitations, truncated blocks and invalid offsets.

The offline Gradle build produced the debug APK at
`android/app/build/outputs/apk/debug/app-debug.apk`. The SDK tools
confirmed package `org.gvaconnect.companion` version 0.1.0-dev, minimum
API 29, target API 35, the launcher activity and ARM64 support. The v2
debug signature, ZIP alignment and archive integrity checks passed.
The Java transport also compiled against the Android 35 API with warnings
treated as errors.

The heartbeat uses a fixed delay to avoid a burst of missed heartbeats
when Android resumes the app. The manifest disables backup and references
explicit exclusions for Android 10–11 and Android 12+ so pairing preferences
are excluded from cloud backups and device transfers. Both rule sets were
checked inside the APK.

Android Lint reported zero errors and eight warnings. Seven suggest newer
versions of the Android Gradle plugin and AndroidX dependencies. This build
keeps the tested versions pinned. One flags the custom X509TrustManager
used for per-device certificate pinning. The wrong-pin test passed. This
code still needs a security review before release.

All eight Linux Debug suites passed without skips. The separate JVM-to-Qt
test passed certificate rejection, pairing, listing, two-way transfer,
SHA-256, ranged reads, name conflicts, cancellation, trusted reconnect and
default denial of file requests after reconnect.

### Moto G34 hotspot test on 2026-12-16

ADB detected one authorized Moto G34 5G running Android 15 (API 35).
The signature-checked 0.1.0-dev APK installed over USB and MainActivity
launched. The Linux Debug app reported an authenticated TLS 1.3 session
with GVA Android at the phone's Wi-Fi hotspot gateway. The session was
still active 74 seconds after authentication. TCP byte counts increased
in both directions during a 12-second observation. USB was used for ADB.
The app connection used Wi-Fi. This check required no folder grants.

### Remaining checks after the first hotspot test

QR scanning, NSD discovery, saved identity reuse after restart, Compose
layouts, document providers, file integrity and Media3 playback need
dedicated physical tests. Router and USB tethering trials remain open.
The current phone UI runs one transfer at a time. Background transfers,
resumption after connection loss, persistent history and release signing
remain open.

### Streaming and connection fixes on 2026-12-16

The first six observed Moto sessions ended after 10–155 seconds. The old
event log did not distinguish manual disconnects from errors. Two independent
failures were reproduced with test data.

* Interrupting a Java media loader could close the whole TLS connection
  while waiting for a file reply. GLP now drains that reply within its
  original deadline and restores the caller's interrupt flag.
* An overlapping HTTP range request could give MPV an empty response.
  The Linux adapter now tracks each local reader's position separately
  while allowing only one remote block request at a time. Both file owners
  retain the current handle if a second open is refused.

Android 0.1.1-dev uses a connected device foreground service for active
sessions. Rotation keeps the same player. Leaving the app pauses the phone
player. The share confirmation explains that a grant stays active while
the phone is locked. Both clients now use optional listing access hints
to avoid offering unavailable actions. The owner still checks every request.

The Debug build and all eight Qt suites passed. The MPV suite passed three
additional runs with overlapping requests, share revocation and immediate
stop. The Java-to-Qt test passed concurrent reads in both directions using
synthetic data, interrupted reads and cancellation, repeated seeks, verified
transfers, wrong-pin rejection and trusted reconnect. Five Android unit
tests passed. The offline APK build and Lint completed with zero errors and
the same eight warnings documented above.

The 0.1.1-dev APK passed signature, alignment and ZIP checks. ADB updated
the Moto G34 in place and launched MainActivity. The Linux Debug app ran
on XFCE. Android reported the connected device service in the foreground.
One 45-second hotspot sample showed 62,282,917 bytes received on the
laptop while GVA's MPV process was running, with no session loss. During a
second 45-second sample MPV had closed and both sides still exchanged
traffic. The same connection remained active 184 seconds after authentication.
Visual playback quality was outside the scope of the traffic check. Sustained
desktop-to-phone playback, rotation and locked-screen behavior still need
separate confirmation on hardware.

## Phase 5 — Remote Control on 2026-12-16

Linux now manages scrcpy in a separate window. The Phone screen tab checks
ADB device authorization, scrcpy version and supported flags. It offers USB
and wireless debugging, quality controls, fullscreen and explicit local PNG
capture. View only is the default. Sending input to the phone requires a
separate confirmation. ADB trust remains independent of the GLP session.

Android 0.2.0-dev adds a Remote tab after negotiating remote-v1. Linux
offers touchpad, keyboard, playback, volume, brightness, two approved
applications, lock and power actions according to available helpers.
Each selection requires desktop confirmation and expires after ten minutes.
Opening an app, locking or making a power request revokes input before
asking for separate approval. Reconnecting starts with no grants.

### Changes and automated checks

* Linux changes are in `linux/remote/`, `linux/network/Remote.*`,
  `linux/network/Link.*`, `linux/ui/RemotePanel.*`, Devices, Window, CMake
  and the environment check. Qt DBus is now required. The host reported
  Qt 6.4.2, scrcpy 2.7, xdotool, playerctl and pactl. Qt PDF remains optional.
* Android changes cover the build version, RemotePanel, MainActivity,
  ConnectModel, Remote, Session and WireTest. The protocol and examples are
  in `shared/protocol/GLP.md` and `shared/test-vectors/control.json`.
* The Debug build and all nine Qt suites passed. The remote suite covers
  unauthorized devices, argument compatibility, invalid operations, consent
  cancellation on disconnect, same-name reconnect, a simulated screen lock
  signal and mirror start/stop with isolated helper scripts. The Java-to-Qt
  test passed remote negotiation, denial, motion, revocation, private
  reconnect, transfers and simultaneous streams. It dispatches no real input.
* The offline Android build passed six unit tests. Lint reported zero errors
  and the same eight warnings described in Phase 4. APK signature, alignment
  and ZIP integrity checks passed.

### Moto G34 and XFCE checks

The initial idle check saw 170 bytes each way over 18 seconds without MPV.
ADB upgraded the USB-connected Moto G34 5G running Android 15 in place and
launched MainActivity. Both apps ran and a hotspot session reconnected.
An accessibility action highlighted Remote Control but left Overview open.
The sidebar now changes pages on selection. A regression test covers that
path. After 30 seconds of idle traffic with no playback or active control,
Linux restarted with the fix. The same action opened the correct page,
which detected the authorized Moto and scrcpy 2.7 with phone input off.

A GVA-managed mirror was already running at the start of the hardware
check. The same process and window were present ten seconds apart for
the correct USB device. The arguments confirmed view only, audio off,
automatic clipboard sync off and no recording. The check left the existing
mirror untouched. No screen content was examined or captured and no input
was sent to the phone. GVA protects its own Android activity, so use the
phone's Home screen or an ordinary app to view unprotected content.

Image quality, sustained mirroring, physical stop and input behavior,
wireless ADB, screenshot saving, actual desktop controls, ten-minute expiry
on hardware and system actions still need hands-on verification. Linux
screen video to Android is Phase 5b. See [remote checks](docs/android.md#remote-control-checks).

### Rebuild and launch

Run from the repository root. The offline Android command uses the existing
project-local SDK and Gradle cache. Only run the last two commands for the
intended, authorized USB phone when GVA is idle.

```bash
./scripts/check-environment.sh
./scripts/build-linux.sh Debug
./scripts/test.sh Debug
./scripts/test-interop.sh
./scripts/build-android.sh --offline --max-workers=1 :app:lintDebug
./scripts/run-linux.sh Debug &
adb -d install -r android/app/build/outputs/apk/debug/app-debug.apk
adb -d shell am start -W -n org.gvaconnect.companion/.MainActivity
```
