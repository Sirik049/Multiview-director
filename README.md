# Multiview Director

### See what you control.

**Visual scene switching and source control for OBS Studio.**

![Version](https://img.shields.io/badge/version-0.15.0--beta.1-blue)
![Platform](https://img.shields.io/badge/platform-Windows%20x64-blue)
![License](https://img.shields.io/badge/license-GPL--2.0-green)
![Status](https://img.shields.io/badge/status-Beta-orange)

Developed by **SirikStudios**.

## Introduction

Multiview Director is an integrated OBS Studio plugin
designed to provide visual control over scenes, sources,
cameras and production workflows.

Instead of relying exclusively on traditional text-based
scene and source lists, Multiview Director provides
live visual tiles directly within the OBS interface.

Inspired by professional live production workflows,
it brings visual switching and source management
into a customizable OBS dock.

The plugin is designed to complement the existing
OBS interface rather than replace it.

## Key Features

### Live Scene Previews

- GPU-rendered live scene thumbnails.
- Visual identification of scenes.
- Direct scene switching.
- Integrated scene status indicators.
- Customizable tile sizes and arrangement.

### Live Source Control

Control individual sources directly from their
visual previews.

- Live source thumbnails.
- Source visibility control.
- Visual source status indicators.
- Camera switching within a single scene.
- Control of graphic overlays and titles.
- Optional integrated scene preview tile.

This is particularly useful for productions where
multiple cameras and graphics are combined within
a single OBS scene.

### Native OBS Auto-follow

Multiview Director can automatically follow
scene changes made directly in OBS.

When a scene is selected in the native OBS
interface, its sources can automatically appear
in the Multiview Director dock.

The scene does not need to be assigned to any
Multiview Director group.

This allows the plugin to function as an
independent visual source controller without
requiring users to reorganize their existing
OBS projects.

### Protect Program

An optional protection mechanism designed
to reduce unintended changes to the live
Program output during production.

### Exclusive Mode

An alternative source control workflow
particularly useful for multi-camera productions.

Designed for situations where operators need
to switch between alternative sources within
a single scene.

### Pinning

Pin scenes and sources to support more
controlled and flexible production workflows.

### Scene Organization

Organize large OBS projects into logical,
customizable groups.

- Multiple scene groups.
- Expandable and collapsible groups.
- Drag-and-drop organization.
- Adjustable tile scaling.
- Three visual tile styles.

Create separate groups for cameras, interviews,
presentations, graphics, breaks or other
production segments.

### Studio Mode Integration

Multiview Director supports the OBS Studio
Mode workflow.

- Preview and Program operation.
- Visual switching controls.
- CUT and AUTO controls.
- Optional integrated monitors.
- Optional transition controls.

The Monitors and Transitions sections can
be enabled or disabled independently.

### Customizable Workspace

Adapt Multiview Director to your production
requirements.

Use it as a compact source controller,
a visual scene switcher or a larger
production-oriented workspace.

- Dockable OBS interface.
- Independent preview scaling.
- Customizable tile organization.
- Optional interface sections.
- Persistent plugin configuration.

## Native OBS Integration

Multiview Director works alongside the
standard OBS interface.

Users can continue managing and editing
their scenes and sources through the
native OBS controls.

The plugin does not require replacing
the existing OBS production workflow.

## Use Cases

The following illustrative interface mockups
demonstrate example production workflows.
The preview content has been added for
demonstration purposes.

### Live Streaming

Organize introductory screens, gameplay,
interviews and other streaming scenes
using live visual previews.

![Live Streaming](docs/images/streaming.png)

### Multi-Camera Interviews

Manage individual camera angles, wide shots
and graphic overlays within a single scene.

![Creator Talk](docs/images/creator-talk.png)

### Independent News Production

Manage cameras and sources while continuing
to work with the native OBS interface.

Auto-follow allows operators to access
the sources of scenes selected directly
in OBS.

![News Studio](docs/images/news-studio.png)

### Other Production Workflows

Multiview Director can also be useful for:

- Podcasts
- Live concerts
- Online education
- Conferences
- Independent television production
- Video interviews
- Multi-camera recordings
- Product demonstrations
- Live presentations

## Compatibility

- Windows x64
- OBS Studio 32.2.1 - tested
- OBS Studio 33.0.3 - tested

The plugin is built using OBS Studio 31.1.1
development dependencies.

Compatibility with other versions and
operating systems is not currently guaranteed.

## Download

Binary packages will be available from
the GitHub Releases section.

https://github.com/Sirik049/Multiview-director/releases

## Development

Multiview Director is developed using:

- C++
- Qt 6
- OBS Frontend API
- libobs
- CMake
- Microsoft Visual Studio

The source code is available in this repository.

## Development Status

**Current version: 0.15.0-beta.1**

Multiview Director is currently in beta.

Users are encouraged to test the plugin
before using it in critical live productions.

Feedback, bug reports and suggestions
are welcome.

## License

GNU General Public License, version 2.
See the LICENSE file for details.

## Credits

Developed by SirikStudios.

Based on the official OBS Studio Plugin Template:

https://github.com/obsproject/obs-plugintemplate

---

**Multiview Director**

*See what you control.*
