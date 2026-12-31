#!/usr/bin/env python3
"""
PidginU build and local installer.

Windows:
  - Uses the maintained Pidgin 2 Windows development environment (MSYS2 + pidgin2-windev).
  - Builds this checkout with the legacy MinGW Makefiles.
  - Installs the complete runtime tree under Program Files (x86) and creates a Start Menu shortcut.

Linux/macOS:
  - Uses the project's Autotools build system and installs under ~/.local/opt/PidginU.

Run this script from the repository root. On Windows, start an elevated terminal
because the final installation target is under Program Files.
"""

from __future__ import annotations

import argparse
import os
import platform
import shutil
import subprocess
import sys
from datetime import datetime
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parent
BUILD_ROOT = REPO_ROOT / "build"
WINDEV_ROOT = BUILD_ROOT / "windows-windev"
WINDEV_TOOL = BUILD_ROOT / "pidgin2-windev"
WINDEV_URL = "https://github.com/pidgin/pidgin2-windev.git"


LOG_FILE: Path | None = None


def run(command: list[str], *, cwd: Path | None = None, env=None) -> None:
    """Stream command output to the console and preserve it in the build log."""
    command = [str(x) for x in command]
    printable = subprocess.list2cmdline(command)
    print("+", printable, flush=True)

    log_handle = LOG_FILE.open("a", encoding="utf-8") if LOG_FILE else None
    try:
        if log_handle:
            log_handle.write(f"\\n$ {printable}\\n")
            log_handle.flush()
        process = subprocess.Popen(
            command, cwd=cwd, env=env,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, encoding="utf-8", errors="replace", bufsize=1,
        )
        assert process.stdout is not None
        for line in process.stdout:
            print(line, end="", flush=True)
            if log_handle:
                log_handle.write(line)
                log_handle.flush()
        return_code = process.wait()
        if return_code:
            raise subprocess.CalledProcessError(return_code, command)
    finally:
        if log_handle:
            log_handle.close()


def is_windows_admin() -> bool:
    try:
        import ctypes
        return bool(ctypes.windll.shell32.IsUserAnAdmin())
    except Exception:
        return False


def find_msys2() -> tuple[Path, Path]:
    candidates = [
        Path(os.environ.get("MSYS2_ROOT", r"C:\msys64")),
        Path(r"C:\msys64"),
        Path(r"C:\tools\msys64"),
    ]
    for root in candidates:
        bash = root / "usr" / "bin" / "bash.exe"
        if bash.is_file():
            return root, bash

    winget = shutil.which("winget")
    if not winget:
        raise RuntimeError(
            "MSYS2 wurde nicht gefunden und winget ist nicht verfügbar.\n"
            "Installiere MSYS2 von https://www.msys2.org/ nach C:\\msys64 "
            "und starte dieses Script danach erneut."
        )

    print("MSYS2 fehlt. Installation über winget wird gestartet …")
    run([winget, "install", "--id", "MSYS2.MSYS2", "--exact",
         "--source", "winget", "--accept-package-agreements",
         "--accept-source-agreements", "--silent"])
    for root in candidates:
        bash = root / "usr" / "bin" / "bash.exe"
        if bash.is_file():
            return root, bash

    raise RuntimeError(
        "MSYS2 wurde installiert, aber bash.exe wurde nicht gefunden. "
        "Prüfe die Installation und starte das Script erneut."
    )


def build_windows(*, require_admin: bool = True) -> Path:
    if require_admin and not is_windows_admin():
        raise RuntimeError(
            "Für die Installation unter Program Files bitte PowerShell "
            "oder Terminal mit 'Als Administrator ausführen' starten."
        )

    msys_root, bash = find_msys2()
    BUILD_ROOT.mkdir(parents=True, exist_ok=True)

    # Keep MSYS2's package database and core packages in a consistent state.
    run([str(bash), "-lc", "pacman -Syu --noconfirm"])
    run([str(bash), "-lc",
         "pacman -S --needed --noconfirm git ca-certificates gawk grep "
         "make patch tar unzip wget zip"])

    if not WINDEV_TOOL.exists():
        run([str(bash), "-lc",
             f'git clone --depth 1 "{WINDEV_URL}" '
             f'"$(cygpath -u "{WINDEV_TOOL}")"'])

    # The helper downloads the historical GTK2/MinGW dependency set expected
    # by Pidgin 2's Makefile.mingw. This can take a while on the first run.
    tool_unix = subprocess.check_output(
        [str(bash), "-lc", f'cygpath -u "{WINDEV_TOOL}"'], text=True
    ).strip()
    env_unix = subprocess.check_output(
        [str(bash), "-lc", f'cygpath -u "{WINDEV_ROOT}"'], text=True
    ).strip()
    source_unix = subprocess.check_output(
        [str(bash), "-lc", f'cygpath -u "{REPO_ROOT}"'], text=True
    ).strip()

    run([str(bash), "-lc",
         f'"{tool_unix}/pidgin-windev.sh" "{env_unix}"'])

    # Pidgin Windev creates a sibling pidgin-<version> directory next to
    # win32-dev, which is exactly what libpurple/win32/global.mak expects.
    find_source = (
        f'for d in "{env_unix}"/pidgin-*; do '
        f'[ -d "$d" ] && printf "%s\\n" "$d"; done | sort | tail -n 1'
    )
    source_dir = subprocess.check_output(
        [str(bash), "-lc", find_source], text=True
    ).strip()
    if not source_dir:
        raise RuntimeError("Pidgin-Windows-Quellverzeichnis wurde nicht angelegt.")
    source_dir_windows = subprocess.check_output(
        [str(bash), "-lc", f'cygpath -w "{source_dir}"'], text=True
    ).strip()

    build_command = f"""
set -e
SRC_DIR="{source_dir}"
SOURCE_DIR="{source_unix}"
# Replace the helper's upstream checkout with this PidginU repository,
# retaining the sibling win32-dev dependency directory.
find "$SRC_DIR" -mindepth 1 -maxdepth 1 ! -name .git -exec rm -rf {{}} +
# The destination lives under SOURCE_DIR/build. Exclude the whole build tree,
# otherwise tar copies its own destination recursively until path names overflow.
tar --exclude=.git --exclude=./build -C "$SOURCE_DIR" -cf - . | tar -C "$SRC_DIR" -xf -
printf '\\nEXTRAVERSION := PidginU\\n' >> "$SRC_DIR/local.mak"
cd "$SRC_DIR"
eval "$("$TOOL_DIR/pidgin-windev.sh" "$ENV_DIR" --path)"
make -f Makefile.mingw -j2 install
test -f "$SRC_DIR/win32-install-dir/pidgin.exe"
"""
    env = os.environ.copy()
    env["TOOL_DIR"] = tool_unix
    env["ENV_DIR"] = env_unix
    run([str(bash), "-lc", build_command], env=env)

    runtime_dir = Path(source_dir_windows) / "win32-install-dir"
    stage_windows_runtime(runtime_dir)
    return runtime_dir



def stage_windows_runtime(runtime_dir: Path) -> None:
    """Bundle GTK2 and dependency DLLs so installed PidginU is self-contained."""
    dependency_root = WINDEV_ROOT / "win32-dev"
    gtk_root = dependency_root / "gtk_2_0-2.14"
    if not gtk_root.is_dir():
        raise RuntimeError(f"GTK2-Runtime wurde nicht gefunden: {gtk_root}")

    bundled_gtk = runtime_dir / "gtk"
    if bundled_gtk.exists():
        shutil.rmtree(bundled_gtk)
    shutil.copytree(gtk_root, bundled_gtk)

    # Bundle DLLs from the helper's dependency packages. Keep GTK's own DLLs
    # in gtk/bin so GTK's module and data paths remain relocatable.
    copied: list[str] = []
    for dll in dependency_root.glob("**/bin/*.dll"):
        if gtk_root in dll.parents:
            continue
        destination = runtime_dir / dll.name
        if not destination.exists():
            shutil.copy2(dll, destination)
            copied.append(dll.name)

    # A launcher establishes runtime paths independently of the caller's PATH.
    launcher = runtime_dir / "PidginU.cmd"
    launcher.write_text(
        "@echo off\\r\\n"
        "setlocal\\r\\n"
        'set "PIDGINU_DIR=%~dp0"\\r\\n'
        'set "PATH=%PIDGINU_DIR%;%PIDGINU_DIR%gtk\\bin;%PIDGINU_DIR%spellcheck;%PATH%"\\r\\n'
        'set "GTK2_RC_FILES=%PIDGINU_DIR%gtk\\etc\\gtk-2.0\\gtkrc"\\r\\n'
        'set "GTK_PATH=%PIDGINU_DIR%gtk\\lib\\gtk-2.0"\\r\\n'
        'set "GDK_PIXBUF_MODULE_FILE=%PIDGINU_DIR%gtk\\lib\\gtk-2.0\\2.10.0\\loaders.cache"\\r\\n'
        'set "GDK_PIXBUF_MODULEDIR=%PIDGINU_DIR%gtk\\lib\\gtk-2.0\\2.10.0\\loaders"\\r\\n'
        'start "" "%PIDGINU_DIR%pidgin.exe" %*\\r\\n',
        encoding="utf-8",
    )
    print(f"GTK2-Runtime gebündelt: {bundled_gtk}")
    print(f"Zusätzliche DLLs gebündelt: {len(copied)}")
    print(f"Launcher erstellt: {launcher}")

    dotnet = shutil.which("dotnet")
    if not dotnet:
        raise RuntimeError(
            "Für Updater.exe wird das .NET 8 SDK benötigt. "
            "Installiere es mit: winget install Microsoft.DotNet.SDK.8"
        )
    updater_project = REPO_ROOT / "updater" / "Updater.csproj"
    if not updater_project.is_file():
        raise RuntimeError(f"Updater-Projekt fehlt: {updater_project}")
    run([
        dotnet, "publish", str(updater_project), "-c", "Release",
        "-r", "win-x86", "--self-contained", "true",
        "-o", str(runtime_dir),
    ], cwd=REPO_ROOT)
    if not (runtime_dir / "Updater.exe").is_file():
        raise RuntimeError("Updater.exe wurde nicht erstellt.")
    print(f"Updater erstellt: {runtime_dir / 'Updater.exe'}")


def install_windows(runtime_dir: Path) -> Path:
    if not runtime_dir.is_dir() or not (runtime_dir / "pidgin.exe").is_file():
        raise RuntimeError(f"Build-Ausgabe fehlt oder ist unvollständig: {runtime_dir}")

    program_files = os.environ.get("ProgramFiles(x86)") or os.environ.get("ProgramFiles")
    if not program_files:
        raise RuntimeError("Windows-ProgramFiles-Pfad konnte nicht ermittelt werden.")

    target = Path(program_files) / "PidginU"
    if target.exists():
        backup = target.with_name(
            f"PidginU.backup-{datetime.now():%Y%m%d-%H%M%S}"
        )
        print(f"Vorhandene Installation wird gesichert: {backup}")
        target.rename(backup)

    print(f"Installiere Laufzeitdateien nach: {target}")
    shutil.copytree(runtime_dir, target)

    # Use the per-user Start Menu so no extra system-wide shell changes are made.
    powershell = shutil.which("powershell") or shutil.which("pwsh")
    if not powershell:
        raise RuntimeError("PowerShell wurde nicht gefunden; Startmenü-Link fehlt.")

    env = os.environ.copy()
    env["PIDGINU_INSTALL_DIR"] = str(target)
    ps = r"""
$ErrorActionPreference = 'Stop'
$programs = [Environment]::GetFolderPath('Programs')
$linkPath = Join-Path $programs 'PidginU.lnk'
$shell = New-Object -ComObject WScript.Shell
$link = $shell.CreateShortcut($linkPath)
$link.TargetPath = Join-Path $env:PIDGINU_INSTALL_DIR 'pidgin.exe'
$link.WorkingDirectory = $env:PIDGINU_INSTALL_DIR
$link.IconLocation = (Join-Path $env:PIDGINU_INSTALL_DIR 'pidgin.exe') + ',0'
$link.Description = 'PidginU – multiprotocol messenger'
$link.Save()
Write-Host "Startmenüeintrag erstellt: $linkPath"
"""
    run([powershell, "-NoProfile", "-ExecutionPolicy", "Bypass",
         "-Command", ps], env=env)

    print("\nPidginU wurde installiert.")
    print(f"Programm: {target / 'pidgin.exe'}")
    print("Startmenü: PidginU")
    print("Benutzerprofile bleiben im Benutzerprofil (%APPDATA%\\.purple).")
    return target


def build_unix(system: str) -> Path:
    configure = REPO_ROOT / "configure"
    if not configure.is_file():
        raise RuntimeError(
            "configure fehlt. Dieses Repository enthält derzeit kein "
            "autogen.sh-Bootstrap für einen Git-Checkout."
        )

    prefix = Path.home() / ".local" / "opt" / "PidginU"
    jobs = str(max(1, os.cpu_count() or 1))
    run(["sh", str(configure), f"--prefix={prefix}"], cwd=REPO_ROOT)
    run(["make", f"-j{jobs}"], cwd=REPO_ROOT)
    run(["make", "install"], cwd=REPO_ROOT)
    print(f"Installiert nach: {prefix}")
    print("Hinweis: Linux/macOS benötigen die passenden GTK2- und "
          "Entwicklungsabhängigkeiten des Betriebssystems.")
    return prefix


def main() -> int:
    global LOG_FILE

    parser = argparse.ArgumentParser(description="Build and install PidginU")
    parser.add_argument("--build-only", action="store_true",
                        help="Windows: nur kompilieren, nicht nach Program Files kopieren")
    parser.add_argument("--no-pause", action="store_true",
                        help="Bei Fehlern nicht auf eine Eingabe warten")
    args = parser.parse_args()

    system = platform.system()
    log_dir = BUILD_ROOT / "logs"
    log_dir.mkdir(parents=True, exist_ok=True)
    LOG_FILE = log_dir / f"pidginu-build-{datetime.now():%Y%m%d-%H%M%S}.log"

    print(f"Erkanntes Betriebssystem: {system}")
    print(f"Build-Log: {LOG_FILE}")
    print("Die Ausgabe wird live angezeigt und parallel protokolliert.\\n")

    exit_code = 0
    try:
        if system == "Windows":
            runtime_dir = build_windows(require_admin=not args.build_only)
            if args.build_only:
                print(f"Build fertig: {runtime_dir}")
            else:
                install_windows(runtime_dir)
        elif system in {"Linux", "Darwin"}:
            if args.build_only:
                print("--build-only ist nur für Windows relevant.")
            build_unix(system)
        else:
            raise RuntimeError(f"Nicht unterstütztes Betriebssystem: {system}")
    except subprocess.CalledProcessError as exc:
        print(f"\\nBuild-Schritt fehlgeschlagen (Exit-Code {exc.returncode}).",
              file=sys.stderr)
        print(f"Vollständiges Log: {LOG_FILE}", file=sys.stderr)
        exit_code = exc.returncode or 1
    except Exception as exc:
        print(f"\\nFEHLER: {exc}", file=sys.stderr)
        print(f"Vollständiges Log: {LOG_FILE}", file=sys.stderr)
        exit_code = 1

    if exit_code and system == "Windows" and not args.no_pause and sys.stdin.isatty():
        try:
            input("\\nBuild fehlgeschlagen. Enter drücken, um dieses Fenster zu schließen ...")
        except EOFError:
            pass
    return exit_code

if __name__ == "__main__":
    raise SystemExit(main())
