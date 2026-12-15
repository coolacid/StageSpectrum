# StageSpectrum

StageSpectrum helps live production teams coordinate wireless microphones and in-ear monitors, catch frequency conflicts, review regional restrictions, and monitor RF activity with receive-only SDRs.

This is an early prototype. Assignments are entered manually; the app currently detects direct occupied-bandwidth overlaps but does not propose a conflict-free plan. Near-channel spacing and intermodulation checks are not implemented. Included regional data is an incomplete screening aid, not a complete assessment of legal frequency availability. Architecture decisions describe intended behavior, and planned work is tracked in [TODO](TODO.md).

## AI-assisted development and disclaimer

StageSpectrum was built with substantial assistance from AI coding tools. It is an early prototype and may contain bugs, incorrect catalog entries, incomplete regulatory data, or unsafe behavior. It is provided “as is,” without promises or warranties of any kind. Verify the code and data before relying on them, especially for RF coordination, equipment operation, or regulatory decisions.

## Build on Linux

You need CMake 3.21 or newer, a C++20 compiler, Qt 6.4 or newer (Widgets), yaml-cpp, SQLite 3, and SoapySDR development files. For example, on Debian or Ubuntu, install the packages below (package availability and Qt versions depend on your distribution):

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build python3 qt6-base-dev libyaml-cpp-dev libsqlite3-dev libsoapysdr-dev dpkg-dev
```

Configure and build from the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/rf-coordination
```

The build copies `data/catalog` and `data/regions` next to the executable. The application can be used for planning without SDR hardware. To monitor or sweep, install the appropriate **SoapySDR device module** and system drivers for your radio. For example, Debian-family distributions provide modules such as `soapysdr-module-rtlsdr`, `soapysdr-module-lms7`, and `soapysdr-module-hackrf`; check your distribution for availability. `SoapySDRUtil --find` can help confirm that SoapySDR can discover the device (the utility may be packaged separately).

To install under a chosen prefix:

```sh
cmake --install build --prefix "$HOME/.local"
"$HOME/.local/bin/rf-coordination"
```

The installation includes both the catalog and regional data under `share/rf-coordination`. Qt and the other libraries remain external runtime dependencies. Package formats and current platform coverage are described below.

## Build packages

The shared Python script configures and builds a Release version of the app. On Linux it packages the CMake install tree with CPack; Windows and macOS use platform-specific steps to include runtime libraries. `scripts/package.sh` is a Linux/macOS shell wrapper for the script:

```sh
./scripts/package.sh DEB   # Debian or Ubuntu .deb
./scripts/package.sh RPM   # CentOS Stream / Enterprise Linux .rpm
./scripts/package.sh TGZ   # generic .tar.gz install tree
./scripts/package.sh ZIP   # generic .zip install tree
```

Packages are written to `build/package/packages/`. Choose the native format for the operating system where you run the script and install the matching development dependencies listed above. DEB packages also require `dpkg-dev`; RPM packages require `rpmbuild` (provided by `rpm-build` on CentOS Stream). DEB and RPM packages record shared-library dependencies; SoapySDR hardware drivers remain separate system packages because users need different modules for different radios. Generic TGZ and ZIP archives contain the install tree but rely on the target system's Qt, yaml-cpp, SQLite, and SoapySDR runtime libraries.

Pushing a semantic version tag such as `v0.1.1` runs [the package workflow](.github/workflows/packages.yml). It builds DEB packages for Debian 12 and Ubuntu 24.04, and RPM packages for CentOS Stream 9, each on x86_64 and ARM64. It also builds a Windows x86_64 MinGW-w64/UCRT64 ZIP, plus macOS Intel and Apple Silicon archives. The Windows and macOS archives carry their Qt, yaml-cpp, SQLite, and SoapySDR runtime libraries. SoapySDR radio driver modules remain separate. The package and app versions follow the tag. Actions artifacts are available for 90 days, and the same files are attached to the GitHub release. ARM64 Linux packages can run on 64-bit Raspberry Pi OS installations when their system libraries are compatible; this does not produce 32-bit ARM packages.

For a local Windows MinGW-w64 build, open an MSYS2 UCRT64 shell, install the same `mingw-w64-ucrt-x86_64-*` dependencies listed in the workflow, then run `python scripts/package.py MINGWZIP`. Extract the resulting ZIP and launch `run-rf-coordination.bat`. For a local macOS bundle, create and activate the included conda-forge environment before building:

```sh
conda env create -f .github/native-build-environment.yml
conda activate rf-build
python scripts/package.py ENVTGZ
```

Extract the macOS archive and run `run-rf-coordination.command`.

These native archives are produced by the same Python packaging script as the Linux CPack packages. Docker is useful for reproducing Linux distribution builds locally; Windows and macOS packages still need native runners and toolchains.

## Data and use

- `data/catalog/*.yaml` contains manufacturer device definitions and channel setup instructions. See [the catalog model](docs/rf-catalog-model.md).
- `data/regions/*.yaml` contains government-sourced restrictions. Select a country in **File → Settings**. Coverage is incomplete; local channel availability and licensing conditions require further research.
- Show projects are SQLite files opened and saved through the File menu. Right-click an assignment to edit it, remove it, or tune the SDR monitor.
- The band plan displays devices, sweep interference, and regional restrictions. The SDR monitor displays an FFT and waterfall; a sweep can use the selected SDR to survey active bands.

See [data formats](docs/data-formats.md), [catalog research](docs/catalog-research-tracker.md), and [TODO](TODO.md) for details and outstanding work. Licensing remains provisional: [ADR 0007](docs/adr/0007-provisional-code-and-catalog-licenses.md) proposes AGPL-3.0-or-later for application code and CC BY-SA 4.0 for project-authored catalog data, pending review. No license files have been added; choose the licenses and add their notices before the first release.
