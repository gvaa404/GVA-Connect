# Troubleshooting

* Missing desktop libraries — run `./scripts/check-environment.sh`. Check
  pkg-config and CMake agree on Qt 6.4 or newer. On Mint, relevant packages
  include qt6-base-dev, qt6-svg-dev or the SVG image plugin, libssl-dev and
  libqrencode-dev. No Linux component needs Android Studio.
* If VS Code underlines Qt headers such as `QCryptographicHash` in
  `linux/files/Storage.h`, run `./scripts/build-linux.sh Debug` from the
  repository root. CMake exports the Qt include paths and C++17 flags in
  `build/Debug/compile_commands.json`. In the C/C++ extension, set
  `C_Cpp.default.compileCommands` to `${workspaceFolder}/build/Debug/compile_commands.json`.
  With CMake Tools, set `cmake.sourceDirectory` to `${workspaceFolder}/linux`
  and select `ms-vscode.cmake-tools` as the configuration provider. Run
  **CMake: Configure** after switching kits. If diagnostics persist, compare
  **C/C++: Log Diagnostics** with the compile entry for `Storage.cpp`.
* No desktop display — launch in the logged-in XFCE session. The offscreen
  tests can run headless. A hidden tray icon depends on the desktop panel and
  is unavailable offscreen.
* Cannot open a second window — check the tray for the running instance and
  verify the user runtime directory is writable.
* Missing previews — verify ffmpeg, poppler-utils and Qt image plugins. Use
  the default app action for unsupported local formats. Download a trusted
  remote file first if it exceeds 32 MiB or has no built-in preview. MPV
  must be on PATH for local playback and streaming.
* Network unavailable — refresh the interface list after changing networks.
  Check both devices are on the same private subnet. Hotspots can suppress
  multicast or isolate clients. Use the invitation address directly. If local
  policy permits, allow only inbound TCP to the chosen local port from the
  intended peer IP on the chosen interface for the session. Do not disable
  the firewall, expose a public listener or forward ports.
* For a phone hotspot, select the laptop's Wi-Fi address in **Devices**.
  Loopback only reaches the laptop. For a saved pairing choose **Listen for
  peer** on Linux and **Reconnect** on Android. Update the saved address
  before connecting if the hotspot assigned the laptop a new address.
* If Play is unavailable, check **Allow media streaming** when sharing on
  Android, or **Read files** and **Stream media** on Linux. Refresh the
  other device. A provider that cannot seek may allow a full download.
  To copy a desktop file to a phone, use **Save** in the phone browser.
  Uploaded files cannot be written into a phone's read-only shared tree.
* If the phone reports that the background service is unavailable, keep
  the app visible during the session. A paused phone video resumes from
  the player. A dropped connection requires reconnecting and sharing again.
  Report the error text, playback direction, whether the phone was locked
  and whether the desktop still showed Connected. Keep pairing data private.
* **Start mirror** disabled — check `adb devices -l` and `scrcpy --version`.
  Unlock the phone, approve the debugging prompt for your laptop and choose
  **Refresh**. The selected phone must show as `device`. Use a USB data cable.
  Hotspot pairing alone does not authorize ADB.
* Black mirror — GVA protects its Android window. Go to the Home screen on
  the phone and try an ordinary app. If the mirror closes, reconnect USB,
  refresh and try a smaller resolution. See [remote checks](android.md#remote-control-checks).
* Missing Android **Remote** tab — update both apps, then reconnect to the
  Linux host over GLP. On Linux, choose **Control this computer** and approve
  the required controls. Check X11 and xdotool for touchpad or typing. Media
  commands require playerctl and a running MPRIS player.
* Avahi status unknown — the environment may block access to the system bus.
  Check `systemctl is-active avahi-daemon` in the desktop session.
* If an invitation closes without a prompt, create a fresh one. The listener
  permits a single connection attempt. Verify both clocks, host fingerprint,
  subnet and port. A missed heartbeat ends the session. Use **Listen for peer**
  and **Connect by IP** for an explicitly trusted reconnect.
* If local TCP tests cannot bind inside a restricted build environment, use
  a normal user terminal with loopback networking. The test peer accepts
  loopback invitations only. The system firewall should remain enabled.
* No shared folder — use matching builds. Choose a visible subfolder on the
  owner device. The filesystem root, your entire home, hidden directories
  and symlink paths are refused. Choose **Refresh** on the other device.
  After changing grants, approve the folder again. Stream needs both read
  and streaming permissions.
* Cannot receive a file — choose a writable Linux filesystem with free space,
  `O_TMPFILE` and hard-link support. Check for an existing item of the same
  name. Change the name or destination and start a new job. If you lose
  the connection, check the destination before sending again.
