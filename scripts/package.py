#!/usr/bin/env python3
"""Build RF Coordination install archives with CPack or a relocatable conda env."""

from __future__ import annotations

import argparse
import os
import pathlib
import platform
import shutil
import subprocess
import sys
import zipfile


ROOT = pathlib.Path(__file__).resolve().parents[1]


def run(command: list[str]) -> None:
    subprocess.run(command, check=True)


def write_launcher(prefix: pathlib.Path, mingw: bool = False) -> None:
    if sys.platform == "win32":
        launcher = prefix / "run-rf-coordination.bat"
        if mingw:
            launcher.write_text(
                "@echo off\r\n"
                "setlocal\r\n"
                'set "ROOT=%~dp0"\r\n'
                'set "PATH=%ROOT%bin;%PATH%"\r\n'
                'set "QT_PLUGIN_PATH=%ROOT%bin\\plugins"\r\n'
                'set "QT_QPA_PLATFORM_PLUGIN_PATH=%ROOT%bin\\plugins\\platforms"\r\n'
                '"%ROOT%bin\\rf-coordination.exe" %*\r\n',
                encoding="utf-8",
            )
        else:
            launcher.write_text(
                "@echo off\r\n"
                "setlocal\r\n"
                'set "ROOT=%~dp0"\r\n'
                'if not exist "%ROOT%.rf-coordination-unpacked" (\r\n'
                '  if exist "%ROOT%Scripts\\conda-unpack.exe" "%ROOT%Scripts\\conda-unpack.exe"\r\n'
                '  if exist "%ROOT%Scripts\\conda-unpack-script.py" python "%ROOT%Scripts\\conda-unpack-script.py"\r\n'
                '  type nul > "%ROOT%.rf-coordination-unpacked"\r\n'
                ')\r\n'
                'set "PATH=%ROOT%Library\\bin;%ROOT%bin;%PATH%"\r\n'
                'set "QT_PLUGIN_PATH=%ROOT%Library\\plugins"\r\n'
                'set "QT_QPA_PLATFORM_PLUGIN_PATH=%ROOT%Library\\plugins\\platforms"\r\n'
                '"%ROOT%bin\\rf-coordination.exe" %*\r\n',
                encoding="utf-8",
            )
    else:
        launcher = prefix / "run-rf-coordination.command"
        launcher.write_text(
            "#!/bin/sh\n"
            'ROOT="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"\n'
            'if [ ! -e "$ROOT/.rf-coordination-unpacked" ]; then\n'
            '  if [ -x "$ROOT/bin/conda-unpack" ]; then "$ROOT/bin/conda-unpack"; fi\n'
            '  touch "$ROOT/.rf-coordination-unpacked"\n'
            "fi\n"
            'export QT_PLUGIN_PATH="$ROOT/plugins"\n'
            'export QT_QPA_PLATFORM_PLUGIN_PATH="$ROOT/plugins/platforms"\n'
            'export DYLD_FALLBACK_LIBRARY_PATH="$ROOT/lib${DYLD_FALLBACK_LIBRARY_PATH:+:$DYLD_FALLBACK_LIBRARY_PATH}"\n'
            'exec "$ROOT/bin/rf-coordination" "$@"\n',
            encoding="utf-8",
        )
        launcher.chmod(0o755)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("format", choices=("DEB", "RPM", "TGZ", "ZIP", "ENVZIP", "ENVTGZ", "MINGWZIP"))
    parser.add_argument("build_dir", nargs="?", default=str(ROOT / "build" / "package"))
    parser.add_argument("flavor", nargs="?", default="")
    parser.add_argument("version", nargs="?", default="")
    args = parser.parse_args()

    build_dir = pathlib.Path(args.build_dir).resolve()
    build_dir.mkdir(parents=True, exist_ok=True)
    flavor = args.flavor or platform.system().lower()
    version = args.version or "0.1.0"

    configure = [
        "cmake",
        "-S", str(ROOT),
        "-B", str(build_dir),
        "-DCMAKE_BUILD_TYPE=Release",
        f"-DRF_PACKAGE_FLAVOR={flavor}",
        f"-DRF_PACKAGE_VERSION={version}",
    ]
    if sys.platform == "win32" and args.format != "MINGWZIP":
        configure.extend(("-G", "Visual Studio 17 2022", "-A", "x64"))
    else:
        configure.extend(("-G", "Ninja"))
    if args.format == "MINGWZIP" and os.environ.get("MINGW_PREFIX"):
        configure.append(f"-DCMAKE_PREFIX_PATH={os.environ['MINGW_PREFIX']}")
    run(configure)
    run(("cmake", "--build", str(build_dir), "--config", "Release", "--parallel"))

    packages_dir = build_dir / "packages"
    packages_dir.mkdir(parents=True, exist_ok=True)
    if args.format == "MINGWZIP":
        stage = build_dir / "stage"
        if stage.exists():
            shutil.rmtree(stage)
        run(("cmake", "--install", str(build_dir), "--prefix", str(stage), "--config", "Release"))
        gcc = shutil.which("gcc")
        if not gcc:
            raise RuntimeError("MINGWZIP requires an active MinGW-w64 environment with gcc on PATH")
        mingw_prefix = pathlib.Path(gcc).resolve().parent.parent
        binary_dir = stage / "bin"
        binary_dir.mkdir(parents=True, exist_ok=True)
        for dll in (mingw_prefix / "bin").glob("*.dll"):
            shutil.copy2(dll, binary_dir / dll.name)
        qt_plugins = mingw_prefix / "share" / "qt6" / "plugins"
        if not qt_plugins.is_dir():
            raise RuntimeError(f"Qt plugins were not found at {qt_plugins}")
        shutil.copytree(qt_plugins, binary_dir / "plugins", dirs_exist_ok=True)
        write_launcher(stage, mingw=True)
        output = packages_dir / f"rf-coordination-{version}-{flavor}.zip"
        with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
            for path in stage.rglob("*"):
                if path.is_file():
                    archive.write(path, path.relative_to(stage))
    elif args.format in ("ENVZIP", "ENVTGZ"):
        prefix_value = os.environ.get("CONDA_PREFIX")
        packer = shutil.which("conda-pack")
        if not prefix_value or not packer:
            raise RuntimeError("ENVZIP/ENVTGZ requires an active conda or micromamba environment with conda-pack")
        prefix = pathlib.Path(prefix_value).resolve()
        run(("cmake", "--install", str(build_dir), "--prefix", str(prefix), "--config", "Release"))
        write_launcher(prefix)
        suffix = "zip" if args.format == "ENVZIP" else "tar.gz"
        output = packages_dir / f"rf-coordination-{version}-{flavor}.{suffix}"
        pack_format = "zip" if args.format == "ENVZIP" else "tar.gz"
        run((packer, "-p", str(prefix), "-o", str(output), "--format", pack_format, "--force"))
    else:
        run(("cpack", "--config", str(build_dir / "CPackConfig.cmake"), "-G", args.format, "-B", str(packages_dir)))

    print(f"Packages written to {packages_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
