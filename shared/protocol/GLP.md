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

## Linux heartbeat profile

A host opens one listener on an explicitly selected private IP or loopback.
It accepts one attempt within two minutes. A failed attempt closes it.
The UTF-8 invitation is `GLP1|address|port|pin|token` with a canonical numeric
IP, decimal port in 1024–65535, and 64 lowercase hex digits for each of the
last two fields. The token is confidential. The QR contains the same text.
Never interpret this as a URL or command. The certificate identifies itself
as gva-connect.local. That name alone grants no trust.

Use the [envelope schema](../schemas/control.schema.json) and
[wire examples](../test-vectors/control.json). Hex examples include the
length prefix. Missing decoded fields mean rejection. Object key order has
no significance. The current profile accepts exactly one capability, heartbeat.
The first request ID is a fresh 32-byte random value encoded in hex.

| Sender | Type | Payload and precondition |
| --- | --- | --- |
| Client | PAIR | name, capabilities array containing heartbeat, token from invitation |
| Client | AUTH | name and capabilities only, in place of PAIR if both sides explicitly select saved pins |
| Host | ACCEPT | name and capabilities, echo request ID after approval or verified reconnect |
| Client | ACK | Empty object with original ID |
| Client | PING | Empty object, IDs count up as decimal strings from 1 |
| Host | PONG | Empty object echoing the outstanding PING ID |

Names are trimmed, 1–48 characters without control, format or angle bracket
characters. The certificate fingerprint is authoritative. The host prompts
only after a matching token. Reject a mismatched greeting, replayed ID,
unauthorized type or extra payload fields by closing the socket. Host approval
has a 60-second deadline. The TLS handshake has a 10-second deadline. The
client measures the first heartbeat immediately and repeats every 10 seconds.
A missing heartbeat or response for 25 seconds ends the session. No application
data other than this profile is accepted.

## Discovery

Advertising is optional. The mDNS DNS-SD type is `_gva-connect._tcp.local.`.
The instance label is random, the service port is the GLP TCP port and the
TXT field is `v=1`. Avahi advertises on local links where the daemon allows
it. For an IPv4 subnet with a directed broadcast address, send the ASCII
bytes `GLP1|` followed by the decimal TCP port every three seconds to the
subnet broadcast on the discovery port. Use the source IP as the address.
No credentials or device names are in the application advertisement.
Never use discovery to select a trust anchor. Resolve within the selected
network, cap the result list at 32, and require explicit user selection.
Discovery is best effort. Always allow manual entry.
