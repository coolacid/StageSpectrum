# RF Coordination

RF Coordination is an early-stage desktop application for planning wireless microphone, instrument, and in-ear monitor assignments. It provides a band plan, overlap warnings, a receive-only SDR monitor and RF sweep. Catalog entries without a verified occupied bandwidth use a provisional 200 kHz default.

## Build on Linux

You need CMake 3.21 or newer, a C++20 compiler, Qt 6.4 or newer (Widgets), yaml-cpp, SQLite 3, and SoapySDR development files. For example, on Debian or Ubuntu, install the packages below (package availability and Qt versions depend on your distribution):

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build python3 qt6-base-dev libyaml-cpp-dev libsqlite3-dev libsoapysdr-dev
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

The CMake install tree is packaged with CPack. The same script is used locally and by GitHub Actions; it configures a Release build, compiles it, and creates the selected package format:

```sh
./scripts/package.sh DEB   # Debian or Ubuntu .deb
./scripts/package.sh RPM   # CentOS Stream / Enterprise Linux .rpm
./scripts/package.sh TGZ   # generic .tar.gz install tree
./scripts/package.sh ZIP   # generic .zip install tree
```

Packages are written to `build/package/packages/`. Choose the native format for the operating system where you run the script and install the matching development dependencies listed above. DEB and RPM packages record shared-library dependencies; SoapySDR hardware drivers remain separate system packages because users need different modules for different radios. The TGZ and ZIP archives contain the install tree but rely on the target system's Qt, yaml-cpp, SQLite, and SoapySDR runtime libraries.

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

See [data formats](docs/data-formats.md), [catalog research](docs/catalog-research-tracker.md), and [TODO](TODO.md) for details and outstanding work. The project license has not yet been selected; a license should be added before publishing if reuse is intended.
