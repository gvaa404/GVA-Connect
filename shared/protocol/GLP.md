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

Each control record starts with a four-byte unsigned big-endian byte count, excluding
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

## Extensions

The files-v1 extension below covers directory listings, transfers, file
management and seekable media. The remote-v1 extension covers approved desktop
input, media and system requests. Device information, screen sharing, clipboard,
notification and permission management messages remain reserved. No remote shell
or arbitrary command messages are allowed.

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
no significance. The baseline capability array is `["heartbeat"]`. A file-capable client offers
`["heartbeat","files-v1"]` in PAIR or AUTH. The updated Android client offers
`["heartbeat","files-v1","remote-v1"]`. ACCEPT returns the intersection in
the same order. A host accepting a heartbeat-only client does not enable the
file extension. A client rejects an unoffered extension. Use matching versions
on both devices since pre-extension hosts may reject an extended offer.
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
A missing heartbeat or response for 25 seconds ends the session. File operations require an authenticated session with files-v1 negotiated.

## Desktop controls (remote-v1)

The Linux host and Android client must finish authentication and negotiate
remote-v1. All actions start disabled, including after trusted reconnect.
The two counters below are independent of heartbeat and file IDs. Each
starts at 1 and advances by one per message with no leading zeros.

| Sender | Type | ID | Payload |
| --- | --- | --- | --- |
| Host | REMOTE_STATE | g1, g2, … | `actions` array of unique permitted operation names. An empty array revokes control. |
| Client | REMOTE_ACTION | a1, a2, … | `grant` equal to the current state ID and `op` with the arguments below |

* `move` takes integer `x` and `y` deltas from −512 to 512 inclusive.
* `text` takes `text` containing 1–256 UTF-8 bytes on one printable line.
* No arguments accompany `left`, `right`, `double`, `scroll_up`, `scroll_down`,
  `backspace`, `space`, `arrow_left`, `arrow_right`, `previous`, `play_pause`,
  `next`, `quieter`, `louder`, `mute`, `dimmer`, `brighter`, `files`,
  `calculator`, `lock`, `suspend`, `restart` or `shutdown`. The last six
  require a second local confirmation after the host revokes the grant.
* The client may request `stop` without arguments on any active grant.
  Stop and expiry cause the host to issue a new, empty state.

The host ignores well-formed actions outside the current selection or sent
with a stale grant. Invalid action frames, out-of-order IDs and more than
96 actions in a one-second window end the connection. Delivery has no
per-action acknowledgement. Android screen mirroring uses a separate ADB
connection and carries no screen frames over GLP.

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

## File extension files-v1

Each direction has an independent request counter starting at 1. Control IDs
are `f` followed by the unsigned decimal counter, with no leading zeros. The
response echoes the ID. Only one outstanding request per direction is allowed.
A peer may upload and serve the other peer concurrently. Sequence violations,
unexpected responses and timeouts close the session. The normal request
deadline is 30 seconds, raised to 65 seconds for confirmation dialogs.
Heartbeats remain independent. The transport limits heartbeat and handshake
traffic to 16 records per second and file traffic to 8192 records per second.

All paths are UTF-8 relative to one session-specific directory. An empty
path denotes its root for listing only. Reject absolute paths, backslashes,
empty components, hidden names (including dot and dot-dot), control characters,
components over 255 bytes and paths over 2048 bytes. Do not normalize Unicode.
File sizes and offsets are decimal strings in JSON, with values from zero
through 2^63−1. Modification times are Unix seconds as signed decimal strings.

| Type | Payload | Response |
| --- | --- | --- |
| FILE_LIST | `root`, `path`, `next` boolean | FILE_OK with `root`, `entries`, `more` boolean and optional `access` |
| FILE_OPEN | `root`, `path`, `mode` of read, write or stream, `size` (zero except on writes) | FILE_OK with `size` |
| FILE_GET | `offset` | Binary D record with the same offset |
| Binary U | Offset and file bytes | FILE_OK with next `offset` |
| FILE_FINISH | For uploads `sha256` in lowercase hex, otherwise empty object | FILE_OK with `sha256` |
| FILE_CANCEL | Empty object | FILE_OK and discard any partial bytes |
| FILE_MANAGE | `root`, `action` of mkdir, move or remove, `path`, `target` (empty except for moves) | FILE_OK after explicit approval |

The initial listing is `{"root":"","path":"","next":false}`. The returned root
is an opaque 64-digit lowercase hex value regenerated on every share. Include
it in subsequent requests. Entries have `name`, `directory` boolean, `size` and
`modified`. At most 64 entries and 512 examined names per page. Set `next` to
true on the same folder to advance its cursor. An empty page may have more
results. Restart from the root after a share change. Discovery and trust alone
do not grant access. Each side must explicitly choose its own shared folder.

New list responses include an `access` object on every page. Its `read`,
`write`, `delete` and `stream` fields are booleans for the current share.
Streaming requires read access. Renaming or moving requires both write and
delete. Clients use these hints to show available actions. The owner still
authorizes every request against the active share. Old clients ignore the
object. When it is absent, clients can attempt an action and handle a denial.
A malformed object fails the listing. See the FILE_OK example in the
[control vectors](../test-vectors/control.json).

### Binary data

The most significant bit of the four-byte length prefix marks a binary frame.
The bottom 31 bits count the remaining bytes. Integers are unsigned big-endian.

| Byte offset including prefix | Bytes | Field |
| --- | --- | --- |
| 4 | 1 | ASCII U (upload request) or D (download response) |
| 5 | 8 | Request counter, nonzero |
| 13 | 8 | File offset, high bit clear |
| 21 | 1–61440 | File bytes |

See [binary test vectors](../test-vectors/files.json). A missing type means
reject the record. FILE_PUT and FILE_BLOCK are internal names for U and D.
They are forbidden as JSON. No binary frames are accepted before authentication.

A single open file per direction binds the following frames. Start sequential
transfers at offset zero. Wait for the current response before sending more.
Reject a competing FILE_OPEN with BUSY and retain the original file. A player
that changes its mind about an outstanding range must consume that reply
before sending the next request. The request deadline still applies.
When paused, retain the session and both offsets while heartbeats continue.
After the last byte, including for empty files, finish with SHA-256 of the
whole byte sequence. A receiver only publishes a verified file at an unused
name. Never retry a publication automatically after an ambiguous disconnect.
Cancellation or disconnect drops incomplete files. Restart interrupted jobs
from zero on a new session. A stream instead allows random offsets below the
file size and ends with FILE_CANCEL. TLS protects range data in transit.
Whole-file digests apply to completed file transfers.

FILE_ERROR carries a `code`. Defined codes are NOT_SHARED, DENIED, PATH,
EXISTS, MISSING, NO_SPACE, UNSUPPORTED, CHANGED, INTEGRITY, BUSY, INVALID, IO
and REJECTED. Responses do not contain local absolute paths or error traces.
