# GVA CONNECT

A native, local-first Linux and Android device companion in development.
The desktop targets Qt Widgets 6.4 and C++17. See [status](PROGRESS.md),
[roadmap](ROADMAP.md), [security](SECURITY.md), [protocol](shared/protocol/GLP.md)
and [Android prerequisites](docs/android.md).

## Build from the repository root

Use a normal user account. No automatic dependency installation. The environment
check lists missing tools and returns a failure for missing Linux prerequisites.
Use GCC, CMake ≥3.21, Ninja, pkg-config, Qt 6.4+ Widgets, Network, Concurrent
and Test, OpenSSL 3 and libqrencode 4 development packages. Install the Qt
OpenSSL, image and SVG runtime plugins. MPV provides local audio and video.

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

Use Ctrl+1 for Overview, Ctrl+2 for Devices, Ctrl+3 for Files, Ctrl+4 for Media
and Ctrl+9 for Settings. Unavailable modules are disabled. The browser reads
local files only. Use Ctrl+L to enter a path, Ctrl+F to filter, Alt+Left/Right
for history, Alt+Up for the parent and Ctrl+G for grid mode. Double-click to
preview. Text previews stop at 256 KiB. Images support dragging, +/− zoom,
0 to fit, R to rotate, F for fullscreen and Escape to leave. GIF and PDF show
the first frame or page. WebP uses FFmpeg and PDF uses pdftoppm. MPV opens
a separate player window and uses its normal keyboard controls.

## Optional installation

`./scripts/install-linux.sh` builds Release and installs the executable, launcher
and SVG icon under ~/.local. It refuses existing paths. Include ~/.local/bin in
the desktop PATH. `./scripts/uninstall-linux.sh` checks installed file hashes and
asks for confirmation. It retains configuration, local data and logs under the
gva-connect subdirectories of ~/.config, ~/.local/share and ~/.local/state.
`./scripts/profile-linux.py` samples the Release binary with a temporary home
directory. See [manual tests](docs/manual-tests.md). `./scripts/build-android.sh`
reports the missing Phase 4 project until the wrapper and app exist.

See [troubleshooting](docs/troubleshooting.md) for setup and network issues.
