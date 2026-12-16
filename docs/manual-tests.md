# Manual test plan

Record app versions, hardware, session, observed result and logs with secrets
redacted. Steps for future phases are acceptance criteria, not available features.

## Desktop

1. At 1366×768 launch the Release build. Check keyboard focus, Ctrl+1 through
   Ctrl+5, Ctrl+8 and Ctrl+9, tray restoration, high DPI, dark/light/system selection
   after restart, reset cancellation and duplicate launch handling.
2. In Files, navigate back, forward and up, type a path, filter a folder, and
   switch grids. Open text above 256 KiB, unreadable paths, a rotated JPEG,
   GIF, WebP and a PDF. Check zoom, pan, fullscreen and Escape. Play a local
   MP4 in MPV. Stop it, close MPV manually and try a broken file.
3. Run `./scripts/profile-linux.py` for an isolated offscreen baseline. Compare
   with `ps -C gva-connect -o pid,rss,pcpu,etime` after a minute on the actual
   desktop. Record startup, idle and transfer measurements separately.

## Linux file sharing

1. Follow the [loopback instructions](../README.md#test-the-connection-locally)
   with `./build/Release/gva-test-peer --files`. Preview `Welcome.txt`.
   Drop two local files onto the listing. Check progress in Transfers, then
   download to a fresh folder. Compare SHA-256 on both copies. Try a duplicate
   and confirm that the existing file is unchanged.
2. On two Linux desktops, verify no share on connect. Share a disposable
   subfolder with browse alone. Verify metadata is visible and downloads,
   uploads and playback fail. Stop sharing. Add read and stream, refresh on
   the other desktop and seek backwards in a video. Stop sharing during
   playback and check that no new data arrives after buffered bytes run out.
3. Add write and delete. Reject a folder request, then approve one. Move a
   file into it and verify that deletion of the nonempty folder fails.
   Delete the file and the empty folder only after reviewing each prompt.
4. Pause and resume a large upload. Cancel another, disconnect during a
   download and check both destinations for partial files. Reconnect using
   saved pins and verify both folders stay private until approved again.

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
* Wireless debugging — follow the [remote checks](android.md#remote-control-checks)
  in **Phone screen → Wireless debugging…**. Test an expired pairing code,
  an invalid endpoint and the separate connection port. Never enable legacy TCP.
* Mirroring — inspect `scrcpy --version` and `scrcpy --help`. With authorization,
  verify rotation, input, fullscreen, bitrate and disconnect. Confirm loss of
  authorization stops control.
* Linux input — verify X11, deny input initially, explicitly grant one peer a
  touchpad session, test keys and immediate stop. Cancel power prompts.
  Reconnect with the same name during approval and verify that the old
  prompt closes. Verify automatic revocation after ten minutes.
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
