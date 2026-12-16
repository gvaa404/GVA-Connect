# Troubleshooting

* Missing desktop libraries — run `./scripts/check-environment.sh`. Check
  pkg-config and CMake agree on Qt 6.4 or newer. On Mint, relevant packages
  include qt6-base-dev, qt6-svg-dev or the SVG image plugin, libssl-dev and
  libqrencode-dev. No Linux component needs Android Studio.
* No desktop display — launch in the logged-in XFCE session. The offscreen
  tests can run headless. A hidden tray icon depends on the desktop panel and
  is unavailable offscreen.
* Cannot open a second window — check the tray for the running instance and
  verify the user runtime directory is writable.
* Missing previews — verify ffmpeg, poppler-utils and Qt image plugins. Use
  the default app action for unsupported formats. MPV must be on PATH.
* Network unavailable — refresh the interface list after changing networks.
  Check both devices are on the same private subnet. Hotspots can suppress
  multicast or isolate clients. Use the invitation address directly. If local
  policy permits, allow only inbound TCP to the chosen local port from the
  intended peer IP on the chosen interface for the session. Do not disable
  the firewall, expose a public listener or forward ports.
* Avahi status unknown — the environment may block access to the system bus.
  Check `systemctl is-active avahi-daemon` in the desktop session.
* If an invitation closes without a prompt, create a fresh one. The listener
  permits a single connection attempt. Verify both clocks, host fingerprint,
  subnet and port. A missed heartbeat ends the session. Use **Listen for peer**
  and **Connect by IP** for an explicitly trusted reconnect.
* If local TCP tests cannot bind inside a restricted build environment, use
  a normal user terminal with loopback networking. The test peer accepts
  loopback invitations only. The system firewall should remain enabled.
