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
