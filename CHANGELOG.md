# Changelog

## Unreleased

### Added
- Added a PidginU project README describing the Pidgin 2.14.14 codebase and project status.
- Added `build.py` for operating-system detection, source compilation, and local installation.
- Added a Windows build path based on the Pidgin project's maintained `pidgin2-windev` environment.
- Added Windows runtime deployment to Program Files and a per-user Start Menu shortcut named PidginU.
- Added Linux/macOS Autotools build support with a user-local installation prefix.

### Notes
- Windows builds use the legacy 32-bit MinGW/GTK2 toolchain expected by the existing Pidgin 2 makefiles.
- Build output has not yet been validated on a clean Windows machine. Treat this as an initial build helper, not a release installer.
- Existing upstream copyright and license files are retained.
