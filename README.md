# PidginU

**PidginU** is a community-maintained continuation of the classic Pidgin 2.x codebase. The project keeps the familiar GTK-based client and libpurple architecture while providing a place for compatibility fixes, protocol maintenance, security work, and build-system improvements.

This repository currently starts from the Pidgin **2.14.14** source tree. Pidgin 3 is a separate development line and is not the base of PidginU.

## Build and install

Run the build helper from the repository root:

```powershell
py .\build.py
```

### Windows

- Run PowerShell or Windows Terminal **as Administrator** because the installer copies the runtime bundle into Program Files.
- If MSYS2 is missing, the script attempts to install it using `winget`.
- The script uses the Pidgin project's `pidgin2-windev` environment to provision the legacy GTK2/MinGW dependencies expected by `Makefile.mingw`.
- It builds this checkout (not the helper's upstream checkout), copies the complete `win32-install-dir` runtime bundle to `Program Files (x86)\PidginU`, and creates a per-user Start Menu shortcut named **PidginU**.
- First-time dependency setup downloads a substantial toolchain and may take a while.

Build without copying into Program Files:

```powershell
py .\build.py --build-only
```

The classic Windows 2.x build uses the project's legacy 32-bit MinGW/GTK2 toolchain. The executable remains named `pidgin.exe`; the installed directory and Start Menu entry are named **PidginU**.

**User data is not stored in Program Files.** Pidgin's profile remains in `%APPDATA%\.purple`, so it is writable without administrator rights and is not overwritten by an application update.

### Linux and macOS

```sh
python3 build.py
```

The helper invokes the existing Autotools `configure` and `make` build and installs to `~/.local/opt/PidginU`. GTK2 and the required development libraries must already be installed through the operating system's package manager.

## Build notes

- The Windows build follows the upstream Pidgin 2 Windows build layout because the checked-in `Makefile.mingw` expects the historical `win32-dev` dependency tree beside the source directory.
- No signing certificate is included. Locally built binaries are unsigned.
- A successful compilation is not the same as a tested release. Verify account login, TLS certificate handling, plugins, and runtime DLL loading before distributing a build.
- The upstream copyright notices and GPL license files are retained. See `COPYING`, `COPYRIGHT`, and `LICENSE`.

## Project status

PidginU is under active development. Not every planned modernization or protocol fix is implemented yet. See the source tree and commit history for the current state.


## Windows updater

The Windows installation includes `Updater.exe`. Run it from the PidginU
installation directory (normally `C:\\Program Files (x86)\\PidginU`). It
opens a console, checks the latest GitHub Release, downloads the
`PidginU-windows-x86.zip` package, validates archive paths, and updates the
installed application files. User data in `%APPDATA%\\.purple` is not touched.

The updater requires administrator rights because the installation is under
Program Files. It only updates from published GitHub Releases; commits on
`main` are not installed directly. A release must be published before the
updater can find an update.
