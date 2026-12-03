# Multiview Director installer — revision 2 (test)

Build using Inno Setup 6.3+ or 7 and PowerShell. Uses the exact previously released ZIP and DLL; does not compile or download OBS or the plugin. Installer scripts are GPL-2.0-or-later. The included generated visual identity is intended for use with this project; do not imply endorsement by OBS Studio. The installer generator has its own license; review its terms before distributing.

1. Extract these files into a separate development directory.
2. Install Inno Setup from https://jrsoftware.org/inno-setup/downloads.
3. Run `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build-Installer.ps1` from that directory after reviewing the script. The bypass applies only to that PowerShell process. Alternatively run the script normally if your policy allows it.
4. Check the output EXE and SHA-256 in `C:\OBS-Dev\MultiviewDirector-Public`.

The wizard reads the installed OBS executable version, supports major versions 32 and 33 only, and writes the appropriate layout to ProgramData. It requires administrator rights to install and uninstall, but OBS itself need not run elevated. This installer is for regular installed OBS only. Use the published manual ZIP for portable OBS, custom plugin search paths, or multiple OBS versions on the same PC. Close OBS before setup or uninstall. Duplicate checks cover common paths, not all possible custom locations. Setup refuses a manual installation or a different managed layout rather than deleting anything automatically. For a change from OBS 32 to 33, uninstall the old managed plugin first. Uninstall does not remove OBS scenes, profiles or plugin settings.

## Required tests before publication

- Fresh installed OBS 32.2.1 and 33.0.3 on separate test environments; verify the detected version, resulting files, DLL hash, dock, switching and OBS shutdown.
- Running OBS: setup and uninstall must refuse. Unsupported OBS: setup must refuse. Portable marker: setup must refuse.
- Reinstall over the same managed layout; uninstall through Windows Installed apps; verify the plugin is absent and OBS settings remain; reinstall and verify settings return.
- Manual installation conflict: installer must refuse without deleting it. A switch of OBS major versions must require removing the old managed installation first.
- Check the installer EXE with antivirus. The installer is unsigned unless separately signed; do not bypass security warnings blindly.
- Publish the installer build scripts and matching plugin source alongside the binary; do not alter the existing release tag. The original ZIP is unchanged.

This source has been prepared but not compiled or executed on Windows in this environment. No claim of successful installer operation until the tests above pass.

## Revision 2

- Preserves the R1 AppId, target directories, payload checks and uninstall ownership. R2 can be installed over R1 when OBS is closed and the layout matches.
- Adds the new icon, branded welcome/completion artwork, optional readme and GitHub links (unchecked by default), and the first detected conflicting path in conflict messages. No automatic deletion or network activity is added to setup; the optional online links open only if selected.
- `assets/logo.png` and `assets/github-banner.png` are reusable in the repository and video; `wizard.png`, `wizard-small.png`, and `multiview-director.ico` are the installer resources.
- Re-run all R1 tests on R2, including R1-to-R2 upgrade and removal/reinstallation. Verify the welcome/completion screens and optional links, check conflict paths, and scan the exact R2 EXE before release. Verify on OBS 33 separately; the earlier manual ZIP test does not establish installer compatibility. Duplicate detection is limited to the common checked paths and the account running elevated setup; custom paths and multiple users require manual review.
- Build is pinned to the original public ZIP and DLL SHA-256. No plugin source or binary is modified. Do not publish until R2 tests pass.

## Final R2 branding

Uses the approved flat clapperboard / four-tile logo in all graphical resources. Only the artwork changed compared with the original R2 source; the installer code and release payload checks are unchanged. This is a source package, not a Windows-tested executable. If an earlier R2 test executable already exists, archive it and its checksum before building this version.
