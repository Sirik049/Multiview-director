# Multiview Director

![Multiview Director](docs/images/github-banner.png)

## Video Demonstration

See Multiview Director in action.

[![Watch the demo](https://img.youtube.com/vi/5BhjqNNBiK8/hqdefault.jpg)](https://youtu.be/5BhjqNNBiK8)

Click the image to watch the demo.


**Visual scene switching and source control for OBS Studio.**

![Version](https://img.shields.io/badge/version-0.15.0--beta.1-blue)
![Platform](https://img.shields.io/badge/platform-Windows%20x64-blue)
![License](https://img.shields.io/badge/license-GPL--2.0--or--later-green)
![Status](https://img.shields.io/badge/status-Beta-orange)

Developed by **SirikStudios**.

Multiview Director brings live visual scene and source control into a customizable OBS dock. Use it as a scene switcher, a multi-camera source controller, or a more extensive production workspace. It works alongside the native OBS interface rather than replacing it.

- [Features and controls](#features-and-controls)
- [Production examples](#production-examples)
- [Download and compatibility](#download-and-compatibility)
- [Installation](#installation)
- [Uninstallation and reset](#uninstallation-and-reset)
- [Building from source](#building-from-source)
- [Support and license](#support-and-license)

## Features and controls

### Live scene and source previews

- GPU-rendered live thumbnails for scenes and individual sources.
- Visual scene selection and switching without relying solely on text-based lists.
- Source visibility controls and visual status indicators.
- An optional whole-scene tile alongside individual source tiles.
- Dockable workspace with independently configurable sections.

### Organize your scenes

Open **Organize** to create and manage scene groups, choose which OBS scenes appear in each group, and reorder scenes or groups. Groups can be expanded or collapsed independently. The same OBS scene can be assigned to more than one group.

Adjust thumbnail size using the percentage control: click to cycle through **75%, 100%, and 150%**, or right-click to cycle in reverse. Scene groups and source previews have separate size controls.

Choose one of three tile appearances:

| Appearance | Style |
| --- | --- |
| Classic | Colored frame and footer |
| Minimal | Thin status outline |
| Strip | Bottom status accent |

These groups organize the Director workspace; they are not a replacement for OBS scene collections.

### Direct Mode and Studio Mode

In **Direct Mode**, scene selection operates on the current Program scene. In **Studio Mode**, use the Preview/Program workflow to prepare a scene before taking it live.

- **Monitors** shows the optional integrated Preview and Program monitor section.
- **Transitions** shows the central transition controls independently of Monitors.
- **CUT** takes a scene immediately, subject to OBS transition constraints.
- **AUTO** takes a scene using the selected OBS transition.
- Tile-level CUT/AUTO controls remain available when the central transition section is hidden, where supported by the current mode and state.

Source-tile CUT/AUTO controls operate on source visibility, not on the entire scene. AUTO uses the source's OBS visibility transition or a temporary Fade when appropriate.

### Native OBS Auto-follow

Enable **Auto-follow** to automatically display the sources of the current OBS scene:

| Mode | Auto-follow tracks |
| --- | --- |
| Direct Mode | Program |
| Studio Mode | Preview |

This works even when a scene is selected using the native OBS Scenes dock and has never been added to a Multiview Director group. You can collapse the Director's scene groups and use it purely as a visual source controller.

**Studio Mode note:** OBS has an option called **Swap Preview/Program Scenes After Transitioning**. When enabled, a normal transition between different scenes usually returns Preview to the previous Program scene, and Auto-follow follows that Preview. Disable this option in OBS's Studio Mode transition menu if you prefer the newly transitioned scene to remain in Preview.

### Protect Program

Protect Program is enabled by default. When recording, streaming, Replay Buffer or Virtual Camera is active, it blocks Director source visibility actions that would affect the live Program output. Offline preparation remains editable. A separate virtual camera mix may be locked more conservatively.

- It does not prevent intentional whole-scene takes.
- It does not control changes made through native OBS controls, scripts or other plugins.
- It is not a guarantee against every possible change to live output.

If you intentionally need to switch sources within the live Program scene, review the protection state and disable Protect Program only when appropriate. Source controls may still be unavailable during transitions or other busy states.

### Exclusive Mode

Exclusive Mode is useful when several alternative cameras or other sources share one OBS scene. Showing an unpinned source hides the other unpinned sources in that scene. Gold-pinned sources keep independent visibility.

- Click an unpinned thumbnail to take that source.
- The eye, CUT and AUTO controls toggle source visibility.
- Enabling Exclusive or changing a pin does not itself change the picture.
- The whole-scene tile is not affected by Exclusive Mode.

**Example:** Add Camera A, Camera B, Camera C and a lower-third graphic to a scene. Enable Exclusive and gold-pin the lower third. Switching between unpinned cameras leaves the graphic's visibility unchanged. You can still show or hide the graphic independently.

### Two types of pinning

| Pin | Purpose |
| --- | --- |
| Scene / source-panel pin (blue when active) | Keeps a scene's source panel available independently of Auto-follow. Pinning does not switch the scene. |
| Exclusive source pin (gold when active) | Keeps a source outside exclusive switching, allowing independent visibility control. |

Pinning a source does not automatically make it visible and does not guarantee that it will appear above another source in the OBS layer order. OBS source transforms and stacking order still apply.

### Whole-scene tile

Enable **Scene tile** to display the entire scene composition as the first tile in each open source panel. It provides access to the whole scene alongside the individual source previews. Select the scene or use its CUT/AUTO controls to take the complete composition. This tile is independent of Exclusive Mode; its blue pin controls the source panel.

### Persistent workspace

Director saves its own configuration separately from OBS scene definitions. Source-panel pins, Auto-follow, source scaling, Exclusive settings, and whole-scene tile preferences are stored per scene collection. Native OBS scene and source management remains available.

## Production examples

The following are illustrative interface mockups with demonstration content added to the previews. They are not unedited captures of a running production.

### Live streaming

Organize introductions, gameplay, interviews and breaks using visual scene previews.

![Live streaming example](docs/images/streaming.png)

### Multi-camera interviews

Switch between camera angles and manage graphics within one OBS scene using Exclusive Mode and independent source pins.

![Multi-camera interview example](docs/images/creator-talk.png)

### Independent news production

Use the native OBS Scenes dock together with Director's visual source controls. Auto-follow also works for scenes outside the Director's own groups.

![Independent news studio example](docs/images/news-studio.png)

Other potential workflows include podcasts, concerts, education, conferences, product demonstrations and live presentations.

## Download and compatibility

Get binary packages from [GitHub Releases](https://github.com/Sirik049/Multiview-director/releases). If no release is listed yet, a binary package has not been published.

| Platform / version | Status |
| --- | --- |
| Windows x64, OBS Studio 32.2.1 | Tested |
| Windows x64, OBS Studio 33.0.3 | Tested |
| Other OBS versions | Not guaranteed |
| macOS / Linux | Not tested; no supported binary release at present |

The plugin is built using OBS Studio 31.1.1 development dependencies. The build dependency version is not a compatibility guarantee.

## Installation

### Automatic Windows installation (recommended)

Download the Windows Setup EXE from
[GitHub Releases](https://github.com/Sirik049/Multiview-director/releases).

- Close OBS Studio.
- Run the installer.
- Select your installed OBS directory.
- Setup automatically selects the OBS 32 or 33 layout.
- Start OBS and open Docks > Multiview Director.

To uninstall, use Windows Installed apps.
Your Director settings are retained.

The installer is unsigned.

[Installer source code](installer/)

For portable OBS, use the manual ZIP package.

### Manual Windows installation

1. Close OBS Studio completely.
2. Download and extract the Windows x64 release ZIP.
3. Choose the package layout matching your OBS major version (32 or 33). Do not combine both layouts.
4. Copy the corresponding **multiview-director** plugin folder into:

   ```text
   C:\ProgramData\obs-studio\plugins\
   ```

   You can also enter `%ProgramData%\obs-studio\plugins` in File Explorer. Create the directory if needed. Administrator permission may be required.
5. Check the directory structure below, then start OBS.
6. Open **Docks → Multiview Director**.
7. Select **Organize** to add scenes, or enable Auto-follow and select a scene using the native OBS Scenes dock.

For OBS 32, the installed layout is:

```text
plugins/
└── multiview-director/
    ├── bin/64bit/multiview-director.dll
    └── data/locale/en-US.ini
```

For OBS 33, the installed layout is:

```text
plugins/
└── multiview-director/
    ├── multiview-director.dll
    └── data/locale/en-US.ini
```

Do not install multiple copies of the DLL in different OBS plugin locations. Keep the matching data directory together with the plugin.

### Portable OBS 33

For an OBS 33 portable installation, use the matching OBS 33 layout in the `plugins` directory under the portable OBS root. If creating a separate portable test environment, make sure OBS is actually running in portable mode (for example, with `portable_mode.txt` in the portable OBS root). Do not assume that merely extracting OBS into another folder isolates its configuration.

### Updating

Close OBS, replace the previous plugin folder with the matching layout from the new release, and restart OBS. Keep the plugin configuration if you want to retain your workspace. Back up your OBS and Director settings before updating.

## Uninstallation and reset

### Remove the plugin

1. Close OBS completely.
2. Remove only the `multiview-director` folder from the plugin location used during installation.
3. Restart OBS and confirm that Multiview Director no longer appears in Docks.

Your Director settings can be retained for later reinstallation. This does not require deleting any OBS scene collections or profiles.

### Optional complete settings reset

For a standard Windows installation, Director stores its settings in:

```text
%APPDATA%\obs-studio\plugin_config\multiview-director\settings.ini
```

For a portable installation, use the corresponding directory inside that installation's portable OBS configuration root. The exact settings path is also reported in the OBS log when Director loads.

With OBS closed, back up and then remove only the `multiview-director` configuration directory if you deliberately want to discard Director preferences. Do not remove the entire `plugin_config` directory or your OBS profiles and scene collections.

## Building from source

The project uses C++, Qt 6, libobs, OBS Frontend API and CMake. OBS Studio 31.1.1 development dependencies are specified in `buildspec.json`.

The included Windows preset targets Visual Studio 2022 and requires the matching toolchain and Windows SDK. The verified development build was made with Visual Studio 2026 using a local CMake user preset. Other toolchain configurations have not been independently verified here.

Clone the repository and consult `CMakePresets.json` for the supplied presets. For a machine configured with the Visual Studio 2022 preset's required dependencies:

```sh
git clone https://github.com/Sirik049/Multiview-director.git
cd Multiview-director
cmake --preset windows-x64
cmake --build --preset windows-x64
```

For Visual Studio 2026, create a local `CMakeUserPresets.json` containing an appropriate generator, installed Windows SDK and toolset. Do not commit machine-specific settings. The verified local build used the `windows-x64-local` preset with RelWithDebInfo.

## Support and license

### Beta status

**Current version: 0.15.0-beta.1.** Multiview Director is beta software. Test it in a non-critical production before relying on it live. Compatibility and behavior with every OBS configuration or third-party plugin have not been verified.

If the dock is missing, verify the plugin directory layout, OBS version, and whether a duplicate DLL is installed. Check **Help → Log Files → View Current Log** for `multiview-director` and its loading status.

When reporting an issue, include the OBS version, Director version, operating system, reproduction steps and relevant OBS log excerpts. Remove sensitive information before sharing logs. Report issues through [GitHub Issues](https://github.com/Sirik049/Multiview-director/issues) when available.

### License and credits

GNU General Public License, version 2 or (at your option) any later version. See [LICENSE](LICENSE) for the license text. Developed by **SirikStudios**, based on the [official OBS Studio Plugin Template](https://github.com/obsproject/obs-plugintemplate). OBS Studio is a separate project; Multiview Director is an independent plugin.

---

**Multiview Director. See what you control.**



