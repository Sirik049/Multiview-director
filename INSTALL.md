# Installation — Windows x64

Use the ZIP layout matching your OBS version. Both layouts contain the same CFG-enabled DLL. Install only one copy. Close OBS first and back up your profiles and scene collections. For initial testing, prefer a clean portable instance.

## Installed OBS 32

Copy the `OBS32/multiview-director` folder from the ZIP into `C:\ProgramData\obs-studio\plugins\`. The resulting files must be:

```text
C:\ProgramData\obs-studio\plugins\multiview-director\bin\64bit\multiview-director.dll
C:\ProgramData\obs-studio\plugins\multiview-director\data\locale\en-US.ini
```

## Installed OBS 33

Copy the `OBS33/multiview-director` folder into `C:\ProgramData\obs-studio\plugins\`. The resulting files must be:

```text
C:\ProgramData\obs-studio\plugins\multiview-director\multiview-director.dll
C:\ProgramData\obs-studio\plugins\multiview-director\data\locale\en-US.ini
```

Administrative permission may be needed to copy into ProgramData. Running OBS itself as administrator is not required for this plugin.

## Portable OBS

Extract the official OBS Windows ZIP into its own writable folder, outside Program Files. Create an empty `portable_mode.txt` in the OBS root (next to `bin` and `data`), not inside `bin\64bit`. Alternatively launch `obs64.exe --portable` from `bin\64bit`.

- **OBS 32:** Copy the DLL from `OBS32/multiview-director/bin/64bit/` to `<OBS root>\obs-plugins\64bit\`. Copy the contents of `OBS32/multiview-director/data/` to `<OBS root>\data\obs-plugins\multiview-director\`.
- **OBS 33:** Copy the entire `OBS33/multiview-director` folder into `<OBS root>\plugins\`.

Launch `<OBS root>\bin\64bit\obs64.exe`. The title bar or current OBS log should confirm portable mode. Portable instances keep separate configurations; a second folder alone does not activate portable mode.

## First launch

Open **Docks > Multiview Director**. Use **Organize** to arrange scene groups. If the panel is not visible, check the OBS log for `Multiview Director 0.15.0-beta.1 (V015.2) loaded`. An empty scene has a black preview; this is normal. The UI is English; a missing non-English locale warning may be logged (observed for cs-CZ) without preventing startup.

## Upgrade from the private development version

Close OBS. Move any previous Multiview Director DLL outside all plugin search paths, including `plugintemplate-for-obs.dll` if and only if it is the old Multiview Director. Do not remove unrelated plugins. Do not load old and new copies simultaneously. Settings are migrated from the previous module in the same OBS configuration root when no new settings file exists; the old configuration is retained.

## Uninstall / reinstall

Close OBS. Remove the installed `multiview-director` folder, or the DLL and its own data folder for OBS 32 portable. If you also have an old manually installed copy, remove only that plugin's files. Do not delete the whole OBS installation or profile directory.

Your native scenes and sources should remain. Reinstalling normally restores the plugin's saved settings. To reset those settings, back up and move only its configuration directory out of the OBS config root while OBS is closed:

- Installed: `%APPDATA%\obs-studio\plugin_config\multiview-director\`
- Portable: `<OBS root>\config\obs-studio\plugin_config\multiview-director\`

If upgrading from a private build, also back up and move the old `plugintemplate-for-obs` configuration (only if it belongs to Multiview Director), to avoid triggering migration again.

## Troubleshooting

If Plugin Manager shows Missing, check that the DLL is in the correct layout and that portable mode is active when intended. Do not delete unrelated plugins or disable security software. If OBS fails to launch, close it and move the plugin outside the search path, then report a redacted log. Check OBS Help > Log Files for logs.

References: [OBS Plugins Guide](https://obsproject.com/kb/plugins-guide), [OBS 33 plugin layouts](https://obsproject.com/kb/legacy-plugin-developer-info), [Portable Mode](https://obsproject.com/kb/portable-mode).
