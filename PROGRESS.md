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
