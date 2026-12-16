# GVA CONNECT

A native, local-first Linux and Android device companion in development.
The desktop targets Qt Widgets 6.4 and C++17. See [status](PROGRESS.md),
[roadmap](ROADMAP.md), [security](SECURITY.md), [protocol](shared/protocol/GLP.md)
and [Android prerequisites](docs/android.md).

## Build from the repository root

Use a normal user account. No automatic dependency installation. The environment
check lists missing tools and returns a failure for missing Linux prerequisites.
Use GCC, CMake ≥3.21, Ninja, pkg-config, Qt 6.4+ Widgets, Network, Concurrent, DBus
and Test, OpenSSL 3 and libqrencode 4 development packages. Install the Qt
OpenSSL, image and SVG runtime plugins. MPV provides local and streamed playback.
The playback tests use FFmpeg and MPV. Remote file access requires Linux
`openat2` and /proc. Receiving files requires a filesystem with `O_TMPFILE`
and hard-link support.

```bash
./scripts/check-environment.sh
./scripts/build-linux.sh
./scripts/test.sh
./scripts/run-linux.sh
```

Release is the default. Pass `Debug` to each build, test or run script to
use `build/Debug`. Tests rebuild first and use the offscreen Qt platform.
Set `CMAKE_BUILD_PARALLEL_LEVEL=1` on machines with little free memory.

## Desktop use

Use Ctrl+1 for Overview, Ctrl+2 for Devices, Ctrl+3 for Files, Ctrl+4 for Media,
Ctrl+5 for Remote Control, Ctrl+8 for Transfers and Ctrl+9 for Settings.
Unavailable modules are disabled.
In **Files → This computer**, use Ctrl+L to enter a path, Ctrl+F to filter, Alt+Left/Right
for history, Alt+Up for the parent and Ctrl+G for grid mode. Double-click to
preview. Text previews stop at 256 KiB. Images support dragging, +/− zoom,
0 to fit, R to rotate, F for fullscreen and Escape to leave. GIF and PDF show
the first frame or page. WebP uses FFmpeg and PDF uses pdftoppm. MPV opens
a separate player window and uses its normal keyboard controls.

## Remote control

* **See the phone on Linux** — Connect USB, unlock the phone and approve
  debugging for your computer. Open **Remote Control → Phone screen**,
  check the selected phone and choose **Start mirror**. This uses ADB and
  scrcpy independently of the GVA connection. The default is view only.
  GVA protects its own phone screen, so use Home on the phone to see a
  regular app. Choose **Stop mirror** to end the session.
* **Use the phone as a laptop remote** — Update both clients and connect
  them over the private network. On Linux open **Remote Control → Control
  this computer**, select controls and confirm **Allow for this session**.
  Open **Remote** on Android. Grants last up to ten minutes. Choose
  **Stop control** on either device to revoke them. With GVA focused on
  Linux, Ctrl+Shift+Esc stops both remote control and the mirror.

Desktop input requires X11 and xdotool. Media playback uses playerctl with
an MPRIS player, volume uses pactl and power requests use systemd-logind.
See [Android setup and remote tests](docs/android.md#remote-control-checks)
for wireless pairing, shortcuts and limitations.

## Optional installation

`./scripts/install-linux.sh` builds Release and installs the executable, launcher
and SVG icon under ~/.local. It refuses existing paths. Include ~/.local/bin in
the desktop PATH. `./scripts/uninstall-linux.sh` checks installed file hashes and
asks for confirmation. It retains configuration, local data and logs under the
gva-connect subdirectories of ~/.config, ~/.local/share and ~/.local/state.
`./scripts/profile-linux.py` samples the Release binary with a temporary home
directory. See [manual tests](docs/manual-tests.md).

See [troubleshooting](docs/troubleshooting.md) for setup and network issues.

## Test the connection locally

1. Run `./scripts/run-linux.sh`. Open **Devices**, leave **Loopback** selected
   and choose **Create invitation**. This opens one local listener for up to
   two minutes. Keep the invitation and QR code private.
2. In another terminal run `./build/Release/gva-test-peer`. This is a Linux
   development client with a temporary key. Enter the invitation at the prompt.
   Avoid recording it in shell history or sharing it through clipboard sync.
3. Compare the full fingerprint printed by the development client with the
   host approval dialog. Approve only a match. The peer reports a TLS heartbeat
   and exits. The desktop returns to disconnected status. Forget the temporary
   peer under **Trusted devices**.

To test file sharing, use `./build/Release/gva-test-peer --files` in step 2.
After approval, open **Files → Connected device → Refresh**. Double-click
`Welcome.txt` to preview it. Upload a disposable file and download it to a
different folder. The Linux development peer shares a temporary folder until
you disconnect. It discards uploads on normal exit and cannot approve folder
changes. Use **Forget** afterwards. This test needs no phone or second computer.

## Two Linux desktops

Use separate installations on the same private subnet. Select the host's
interface, create a private invitation, then choose **Enter invitation** on
the second desktop. Compare the client fingerprint on both screens before
accepting. A QR image encodes the invitation, but this build has no camera
scanner. For a later session select the saved peer on each side. Use
**Listen for peer** on one and **Connect by IP** on the other.

Advertising is off by default. Enable it before listening if you want devices
to find the endpoint. Avahi may advertise on all local links. UDP uses the
chosen subnet. Use **Find devices** on a private interface to see unverified
addresses. The configured TCP and UDP ports default to 45820 and 45821.
Discovery never replaces a fingerprint check. Use matching builds for files.
For the Android client, the Linux desktop creates the invitation.

## Android development

See [Android setup](docs/android.md) for SDK installation, hardware checks,
pairing and the limitations of the development build. Run the transport test
on Linux with the JDK, then build the Kotlin app with Android platform 35
and build tools 35.0.0.

```bash
./scripts/test-interop.sh
./scripts/build-android.sh
```

The transport test pairs a JVM client with a real Qt host over loopback.
The Android build targets `android/app/build/outputs/apk/debug/app-debug.apk`.
For a single authorized test phone, check its model and OS before installing.

```bash
adb devices -l
adb shell getprop ro.product.model
adb shell getprop ro.build.version.release
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

Use the laptop's private network interface for pairing. In Android, scan the
desktop QR code or enter the invitation. Compare the entire phone fingerprint
with the desktop approval prompt. Shared phone folders are read-only.

## Share and transfer files

Folder listings now tell both apps which operations the owner permits.
Refresh after changing a share. For phone-to-desktop playback, select
**Allow media streaming** on the phone before confirming **Share folder**.
Phone folders are read-only. For desktop-to-phone playback, enable both
**Read files** and **Stream media** on Linux. Switching apps pauses the
phone player. An active share stays available while the phone is locked
until you stop sharing or disconnect.

1. On the computer holding the files, open **Files → Connected device →
   Share folder…**. Choose one visible subfolder and review the permissions.
   Browsing reveals names, sizes and dates. Grant **Read files** to allow
   downloads and previews. Add **Stream media** to allow seekable MPV playback.
   Grant **Write files** only if you want the peer to add files.
2. On the other computer, choose **Files → Connected device → Refresh**.
   Double-click a folder to enter it. Use the up arrow to go back a level.
   **Load more** retrieves another page. Filter and sort apply to loaded items,
   up to 4,096 per folder. Double-click a supported file to preview or play it.
   Non-media previews use a verified temporary download capped at 32 MiB.
3. Select files and click **Download…** to choose a destination. Click
   **Upload…** or drag local files onto the remote browser. Existing files
   are preserved. Pick another destination or change the name before retrying.
   Transfers handle individual regular files, including multiple selections.
4. In **Transfers** (Ctrl+8), select a job to pause, resume or cancel. Failed
   and cancelled uploads and downloads can restart from zero. Pause works
   within one live connection. A disconnect discards partial data. Use
   **Clear finished** when idle to free space in the 256-entry session queue.
   A verified download offers **Open folder**.
5. **Manage** supports creating a folder with write permission, deleting a file
   or empty folder with delete permission, and renaming or moving an item with
   both. Enter move destinations relative to the shared folder. The owner must
   approve each operation. Deletions are permanent.

Either peer can share. **Stop sharing**, changing permissions in **Devices**,
or disconnecting ends that share. Permissions are saved per peer. Each new
session still requires an explicit folder choice and approval. See
[security boundaries](SECURITY.md) before sharing personal files.

## Debian package

Run `./scripts/package-linux.sh` with CPack, dpkg-dev and the build dependencies
available. It runs the Release tests and writes a local development package
under build/packages. Inspect the amd64 build without installing it.

```bash
dpkg-deb --info build/packages/gva-connect_0.2.0_amd64.deb
dpkg-deb --contents build/packages/gva-connect_0.2.0_amd64.deb
```

For an X11 sample run `./scripts/profile-linux.py Release --desktop`. It closes
the temporary window automatically. `python3 tests/check-install.py` exercises
the user installer in a disposable home. See the manual test plan for details.
