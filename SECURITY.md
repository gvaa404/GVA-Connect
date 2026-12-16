# Security boundaries

This is development software. Keep tests on loopback and use only trusted local
networks for manual trials. No public listeners, port forwarding or firewall
changes. Never share invitation text, QR images or private keys in a bug report.
Only verify fingerprints on screens you control. Reject unexpected connections.

Follow [GLP](shared/protocol/GLP.md) for identity and authentication. Treat device
names, IPs, discovery records, paths, file contents and remote messages as
untrusted. Local browsing never grants network file access. Future transfers
must resolve relative to an approved directory descriptor, reject traversal and
symlink escapes, and use exclusive temporary files and no-replace finalization.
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
happens. GLP currently allows only the heartbeat profile. A socket exceeding
16 incoming control messages in one second is dropped. No file, clipboard,
notification or remote input operations are dispatched. Do not rely on a
future grant until the associated feature is implemented and reviewed.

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
