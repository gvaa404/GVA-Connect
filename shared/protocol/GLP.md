# GVA Link Protocol 1.0

GLP uses TCP port 45820 by default. A deployment may choose another unprivileged
port. UDP 45821 is reserved for discovery. Discovery records and manual addresses
are untrusted hints. Never send invitation codes over discovery.

## Transport and pairing design

Use TLS 1.3 with a distinct self-signed P-256 certificate per installation, both
sides presenting a certificate. The device ID is lowercase hex SHA-256 over the
DER leaf certificate. No early data. A new host invitation contains a numeric
local address, port, exact host fingerprint and a fresh 256-bit random token.
Transfer it privately via QR or manual entry. The client verifies the pin before
sending the token. The host checks the single-use token and asks its user to
compare the client fingerprint and explicitly approve. Persist the peer ID only
after approval. Reconnection must check both stored identities. Trust grants no
file, input or system privileges by default. Revoke by fingerprint.

## Control record

Each record starts with a four-byte unsigned big-endian byte count, excluding
the prefix, then 1 to 65536 bytes of UTF-8 JSON. Receivers must accumulate
partial reads, handle coalesced records and reject invalid lengths before
allocation. A record is an object with exactly these keys.

| Key | Value |
| --- | --- |
| version | Integer 1 for GLP 1.0 |
| type | Uppercase operation name |
| request_id | Unique per sender in the session, echoed by the response |
| payload | Object with fields specific to the operation |

Fail closed on invalid messages, unknown versions, invalid state and authentication
errors. Never dispatch privileged requests before authentication and grants.
See [test vectors](../test-vectors/) and [progress](../../PROGRESS.md) for the
implemented subset. Further operations require explicit negotiation.

## Reserved categories

Discovery, pairing, authentication, device info and heartbeat precede file
listing, upload, download, operations, streaming, media control, remote input and
screen, clipboard, notifications and permission management. Future file streams
need a negotiated binary frame type, transfer ID, offset, bounded chunks,
backpressure, cancellation and final SHA-256. No raw paths or shell commands.
