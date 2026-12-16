# Manual test plan

Record app versions, hardware, session, observed result and logs with secrets
redacted. Steps for future phases are acceptance criteria, not available features.

## Desktop

1. At 1366×768 launch the Release build. Check keyboard focus, Ctrl+1 through
   Ctrl+4 and Ctrl+9, tray restoration, high DPI, dark/light/system selection
   after restart, reset cancellation and duplicate launch handling.
2. In Files, navigate back, forward and up, type a path, filter a folder, and
   switch grids. Open text above 256 KiB, unreadable paths, a rotated JPEG,
   GIF, WebP and a PDF. Check zoom, pan, fullscreen and Escape. Play a local
   MP4 in MPV. Stop it, close MPV manually and try a broken file.
3. Run `./scripts/profile-linux.py` for an isolated offscreen baseline. Compare
   with `ps -C gva-connect -o pid,rss,pcpu,etime` after a minute on the actual
   desktop. Record startup, idle and transfer measurements separately.

## Local networking and future hardware checks

* Router — put both devices on one private LAN. Verify the chosen addresses
  and GLP ports. Compare fingerprints directly. Reject a pairing, retry with
  a fresh invitation, then revoke. Confirm unrelated nearby devices cannot act.
* Moto G34 hotspot — join the phone's hotspot from Linux. Identify the new
  interface on Devices. Use explicit pairing details when multicast is absent.
  Turn the hotspot off mid-session and verify timeout and cleanup.
* USB tether — enable tethering on the phone, choose the new private adapter,
  test with Wi-Fi off, unplug and verify the session closes. Tethering and
  debugging are independent.
* USB debugging — unlock the phone, authorize only the displayed host key,
  check `adb devices -l`, verify the model and OS, then revoke and check denial.
* Wireless debugging — use the Android pairing screen and `adb pair` with the
  displayed pairing endpoint. Enter the temporary code at the interactive prompt.
  Use `adb connect` with the distinct connection endpoint. Never enable legacy TCP.
* Mirroring — inspect `scrcpy --version` and `scrcpy --help`. With authorization,
  verify rotation, input, fullscreen, bitrate and disconnect. Confirm loss of
  authorization stops control.
* Linux input — verify X11, deny input initially, explicitly grant one peer a
  touchpad session, test keys and immediate stop. Cancel power prompts.
* Streaming — seek in a multi-GB video over each link, verify bounded memory,
  permission denial, cancellation, reconnection and SHA-256 of transfers.
* Battery — compare matching 30-minute idle, connected and streaming intervals
  with fixed display brightness and network conditions. Record charge changes,
  CPU and thermal behavior. Avoid conclusions from a single run.

## Build and deployment checks

* `./scripts/profile-linux.py Release --desktop` opens an isolated X11 window,
  measures startup until the first event-loop callback, samples RSS and CPU,
  then closes the temporary process. This does not measure first pixel latency.
* Run `python3 tests/check-install.py` after building Release to test the
  user-level installer, existing-file guard, cancellation, modified-file guard
  and uninstall in a temporary home directory.
* Set `GVA_SNAPSHOT_DIR` to an existing absolute directory when running
  `./scripts/test.sh Debug` to capture isolated Qt pages. Keep captures private.
