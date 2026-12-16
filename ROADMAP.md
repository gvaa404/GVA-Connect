# GVA CONNECT roadmap

See [progress](PROGRESS.md) for evidence. Each phase needs a build, automated
tests, manual checks where possible and an explicit record of remaining gaps.

Phase 5 includes a managed scrcpy window and session-only controls for Linux.
A Moto G34 5G connected to Linux over its Wi-Fi hotspot using TLS 1.3.
[Phone file, media and control checks](docs/android.md), router and USB
tethering trials remain open. Sharing the Linux screen is a separate Phase 5b.

| Phase | Deliverable | Acceptance check |
| --- | --- | --- |
| 0 | Environment audit, CMake, repository layout, GLP 1.0 and trust design | Reproducible Qt dependency check and build |
| 1 | Qt Widgets desktop, navigation, settings and themes, local browser and preview, MPV, tray | Launch at laptop resolution, test persistence, browse files and exercise playback |
| 2 | LAN interfaces, mDNS, UDP fallback, manual addressing, QR pairing, TLS identities, permissions, Linux peer | Refuse untrusted peers and replay, authenticate two real processes, detect link loss |
| 3 | Approved roots, remote listing and operations, streaming queue, previews and seekable media | Verify SHA-256, backpressure, cancel, resume, no overwrite, reject traversal and symlink races |
| 4 | Android SDK, Kotlin/Compose MVVM, NSD, Keystore, SAF, Media3 | Build debug APK, pass shared vectors, test on Moto G34 over router, hotspot and USB tether |
| 5 | Authorized ADB and scrcpy, X11 touchpad and keyboard, D-Bus media controls, restricted system actions | Verify consent, revocation, visible disconnect and version-specific capabilities |
| 5b | Linux screen sharing and optional Android MediaProjection | Measure encoding cost and verify immediate stop |
| 6 | Explicit clipboard and link sharing, optional notification listener, device info, automatic reconnect, SQLite history and Android share sheet | Enforce grants, avoid loops and minimize stored metadata |
| 7 | Performance, accessibility, security review, Debian packaging and Android signing | Profile on target hardware, test clean installs and releases before 1.0 |
