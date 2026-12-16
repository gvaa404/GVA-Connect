# Working on GVA CONNECT

Build a local-first, native device companion. Start with README.md, PROGRESS.md,
ROADMAP.md, SECURITY.md and shared/protocol/GLP.md. Inspect existing files and
the Git diff before editing. Keep milestone commits focused. Never push without
approval. Ask before sudo, major installations, or destructive operations.

## Architecture

* linux/ is C++17 and Qt 6.4 Widgets with CMake and Ninja. Keep src/ for startup,
  core/ for state and settings, ui/ for views and QSS, filemanager/ for browsing,
  files/ for approved folders and transfers, media/ for MPV and seekable streams,
  integrations/ for desktop hooks, security/ for identity and
  authorization, network/ for GLP, services/ for lifecycle, remote/ for adapters.
* android/app uses Kotlin, Compose, coroutines, Android Keystore and
  user-selected Storage Access Framework grants. Keep the Java GLP transport
  independent of Android APIs so the same implementation runs against Qt
  in the JVM test. No web UI, cloud dependency or privileged helpers.
* shared/ owns wire formats, schemas and cross-platform vectors. Update vectors
  and both clients together when the wire contract changes.

## Development

Use descriptive names, four spaces, RAII, typed signal connections, parent-owned
widgets, bounded buffers and asynchronous I/O. Keep platform code out of the
protocol. Use argument vectors for subprocesses. Show real states and accessible
errors. Hide or clearly label features that are unavailable. No fake peers.
Run ./scripts/check-environment.sh, ./scripts/build-linux.sh Debug and
./scripts/test.sh Debug from the repository root. Launch with
./scripts/run-linux.sh Debug. Check Release builds before packaging. Add Qt Test
coverage for new behavior including failure cases. Record evidence and limitations
in PROGRESS.md. Never infer hardware validation from a test peer or offscreen run.
For Android changes run ./scripts/test-interop.sh and ./scripts/build-android.sh.
Use docs/android.md for SDK setup, pairing and authorized device tests.

## Trust boundary

Run as the desktop user. Never modify firewall or desktop security settings.
Use authenticated TLS, out-of-band fingerprint verification, short-lived random
invitations and explicit approval. Discovery is untrusted. Default-deny per-device
permissions. Never accept arbitrary shell commands. Restrict file access to
approved roots, including during symlink races. Require confirmation for sensitive
actions. Never log secrets, clipboard data, notification contents or private keys.
Respect Android permission prompts. Keep credentials and generated files out of Git.
