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
