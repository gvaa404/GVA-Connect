# Security boundaries

This is development software. Keep tests on loopback and use only trusted local
networks for manual trials. No public listeners, port forwarding or firewall
changes. Never share invitation text, QR images or private keys in a bug report.
Only verify fingerprints on screens you control. Reject unexpected connections.

Follow [GLP](shared/protocol/GLP.md) for identity and authentication. Treat device
names, IPs, discovery records, paths, file contents and remote messages as
untrusted. Local browsing never grants network file access.
Do not grant remote execution. Destructive and system actions require confirmation.

Use a normal account. Protect local application data with user-only permissions.
Do not log credentials or payloads. Report vulnerabilities privately to the
maintainer with redacted, minimal reproduction steps. For transport background
see [TLS 1.3](https://www.rfc-editor.org/rfc/rfc8446.html) and
[Qt TLS sockets](https://doc.qt.io/qt-6/qsslsocket.html).

## Desktop development build

The application opens no GLP listener at startup. Each invitation or trusted
listener takes at most one connection. This limits attempts but lets another
machine on the subnet consume the invitation. Issue a new invitation if that
happens. GLP supports heartbeats and optional files-v1 and remote-v1 extensions.
The Linux implementation limits each connection to 16 handshake and heartbeat
records, 8,192 file records and 96 remote actions per second. Peers may have
one file request outstanding in each direction. Clipboard and notification
sync remain unavailable.

The local certificate and unencrypted private key are in
`$XDG_DATA_HOME/gva-connect/identity.pem` (default ~/.local/share/gva-connect).
The directory is user-only and the file must be mode 0600 or stricter.
Anyone with access to your account can impersonate this installation.
Trust is keyed by the remote certificate hash in trust.ini. Forgetting a
device removes its record and permissions, and closes the active link.
Keep the pairing code out of synchronized clipboards, screenshots and logs.
Development identities expire after five years. Automated rotation and
production security review are pending. Always pair again after identity
replacement and revoke stale trust on the other device.

## Remote control

* Android debugging authorization is independent of GLP pairing. Select the
  correct device before starting scrcpy. GVA defaults to view only, disables
  automatic clipboard sync when supported, and requires a fresh confirmation
  for input. ADB itself has broad privileges. **Stop mirror** ends scrcpy.
  To revoke debugging access, use Android Developer options. For wireless
  debugging use a trusted private network. GVA passes pairing codes through
  standard input and never enables legacy TCP debugging.
* Only explicit local selection saves a screenshot. Choose a new PNG path.
  Protected Android windows can appear blank. GVA does not record a mirror.
* A desktop remote grant belongs to one authenticated GLP session. Each grant
  replaces the previous selection. Stop, disconnect, expiry after ten minutes,
  changes to the peer's permissions and supported screensaver lock signals
  revoke control. Lock signal support varies across desktops. Stop control
  before leaving the computer. ADB and GLP have separate stop buttons.
* Only allow a device you trust with the whole desktop. X11 pointer and
  keyboard input can affect other applications, including terminals. Check
  the focused window and avoid sensitive text. The protocol accepts specific
  operations and bounded single-line text. It has no shell or command field.
* Opening Thunar or Calculator, locking, suspending, restarting or powering off
  stops remote control first. The desktop user must then confirm locally within
  30 seconds. An unanswered prompt defaults to denial. Linux policy still
  applies to the requested action.

## Shared folders

* Pairing leaves all folders private. Both parties must negotiate files-v1.
  The owner reviews one directory and its grants per live session. Saved
  choices prefill the dialog. Each share has a new opaque identifier.
  Stopping sharing, disconnecting or saving different permissions revokes
  access. Revocation cannot recover bytes already delivered or buffered.
* Share a dedicated folder with only the intended contents. Browse exposes
  visible names and metadata. Read permits copying, including media. Stream
  adds seekable playback to read access. Write allows new uploads without
  another prompt and could consume free space. The owner must confirm each
  new folder, move, rename or permanent deletion. A move requires write and
  delete. Only single files and empty directories can be deleted.
* Linux holds the selected directory open. Relative lookups use
  [openat2](https://man7.org/linux/man-pages/man2/openat2.2.html) with
  resolution beneath that descriptor, without symlinks or mount crossings.
  Hidden components, traversal, special files and multiply linked regular
  files are excluded. Never replace these checks with a string prefix test.
  Avoid moving a shared directory or editing files during a transfer.
* The receiver writes an unnamed mode-0600
  [temporary file](https://man7.org/linux/man-pages/man2/open.2.html).
  It checks the length and SHA-256, flushes the file and publishes it with
  `linkat` only if the destination is free. Moves use
  [renameat2](https://man7.org/linux/man-pages/man2/rename.2.html) with
  `RENAME_NOREPLACE`. Unsupported filesystems fail closed. A disconnect near
  completion can lose the acknowledgment after publication. Check the target
  before retrying. A matching hash verifies the transmitted bytes. Only
  open content from sources you trust.
* The remote viewer downloads up to 32 MiB into a private temporary directory
  and removes the file on closing the preview. A crash may leave a verified
  preview behind. The viewer disables external application launch for remote
  previews. Media ranges travel over GLP. A temporary HTTP listener on
  127.0.0.1 bridges them to local MPV. A fresh bearer token is supplied via
  standard input. The player disables scripts, external references and disk
  caching for streams. Close playback or disconnect to stop the bridge.

## Android development client

The app generates a P-256 identity through
[Android Keystore](https://developer.android.com/privacy-and-security/keystore).
It requires a self-signed server certificate matching the exact invitation
or saved desktop pin before sending the invitation token. The connection's
trust manager verifies the leaf's validity period, self-signature and
SHA-256 fingerprint. It requires a certificate authorized for digital
signatures and TLS server authentication. It rejects CA
certificates and chains with extra certificates. A discovered service is
only an address hint. Check the phone fingerprint on the desktop. The app
saves desktop pins, names and addresses in private preferences and excludes
its data from backup. Forget the peer at both ends when retiring a device.

The QR scanner asks for camera access on demand. Manual entry is available.
Phone files are selected via the
[system picker](https://developer.android.com/training/data-storage/shared/documents).
The app does not request broad storage access. A phone folder requires a
second confirmation, only grants reads and optionally allows random access
for media. Desktop uploads into the phone folder and file management requests
are refused. Android downloads use a new pending MediaStore row, published
after verification. An abrupt process death can leave a pending row for
provider cleanup. Media3 reads authenticated file blocks via a custom data
source. Playback pauses when the activity leaves the foreground. An active
folder grant remains available to the paired peer while the app is in the
background or the screen is locked. Stop sharing or disconnect to revoke it.

The non-exported connected device service runs only for a live connection.
The app declares CHANGE_WIFI_MULTICAST_STATE to satisfy the connected
device service prerequisite. It does not change Wi-Fi settings or request
a multicast lock. The optional notification shows a Disconnect action and
omits device names, paths and pairing information. Session state and grants
are never restored by restarting the service.
