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

### Remaining verification and work

Test two physical hosts, QR scanning, multicast, directed broadcasts, IPv6,
firewall policy, hotspot isolation and USB tethering. The Linux app generates a
QR code and accepts manual text. It does not scan codes. Trust grants are
stored but all privileged protocols remain unavailable. Automatic reconnect,
live interface-change monitoring, richer capability negotiation and structured
wire error responses are pending. Discovery currently refreshes on demand.

Next implement the Phase 3 approved-root boundary and transfer tests before
allowing remote file access. No remote files, streaming, input, notifications
or clipboard operations are available. Phase 4 needs the Android setup above.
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
