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
