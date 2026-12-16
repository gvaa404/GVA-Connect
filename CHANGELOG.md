# Changes

## Unreleased

### Remote Control and Android 0.2.0-dev

* Added an ADB device picker, wireless debugging setup, view-only mirroring,
  optional phone input, quality settings and explicit PNG capture.
* Added the Android Remote tab and the GLP remote-v1 extension. Linux grants
  selected controls for up to ten minutes. Opening approved applications,
  locking and power actions each need a separate desktop confirmation.
* Update both apps together. Existing desktop pairings can reconnect, with
  remote control off by default.

### Streaming fixes and Android 0.1.1-dev

* Keep the TLS session alive when a Media3 loader is interrupted. Preserve
  separate ranges for overlapping MPV requests and preserve the open file
  when a competing request is rejected.
* Keep the phone connection active with a connected device service. Retain
  the player across rotation, pause on backgrounding and use Back to stop
  playback or return to the parent folder.
* Show the operations available on the current share. Distinguish heartbeat
  and file timeouts, and explain when a provider cannot seek.

### Android companion development

* Added the Kotlin/Compose client, Android Keystore identity, private pairing,
  NSD discovery, trusted reconnect, file browsing, transfers, session-only
  read-only folder sharing and Media3 playback code.
* Added shared protocol checks and a JVM-to-Qt interoperability test.
  Physical phone validation is pending.

### Linux 0.2.0 development build

* Added the optional GLP files-v1 extension, shared binary vectors and a
  temporary file-sharing mode in the Linux development peer.
* Added an approved folder per session, paged remote browsing, per-peer
  permissions and owner confirmation for folder creation, moves and deletion.
* Added queued uploads and downloads with SHA-256 verification, no-replace
  publication, pause, resume, cancellation, retry and progress reporting.
* Added bounded remote previews and seekable MPV playback over GLP.

### Linux 0.1.0 development build

* Established the Linux build, dependency audit and GLP 1.0 design.
* Added a Qt desktop, persistent themes and settings, local browser, bounded
  previews, MPV integration, tray support and user-level install scripts.
* Added GLP control frames, mutual TLS pairing, private QR invitations, local
  discovery, heartbeat, trust management and a loopback Linux development peer.
* Added a Debian development package target and disposable install checks.
