<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/hero-dark.png">
    <img alt="Screenshot Toolkit. Press PrintScreen and keep working. The screenshot is saved, copied, and waiting in the corner." src="docs/media/hero-light.png" width="100%">
  </picture>
</p>

<p align="center">
  <a href="https://github.com/Jason-JP-Yang/Screenshot-Toolkit/releases"><img alt="Latest release" src="https://img.shields.io/github/v/release/Jason-JP-Yang/Screenshot-Toolkit?sort=semver&display_name=tag&style=flat-square&label=latest&color=16171a"></a>
  <a href="https://github.com/Jason-JP-Yang/Screenshot-Toolkit/actions/workflows/release.yml"><img alt="Release pipeline" src="https://img.shields.io/github/actions/workflow/status/Jason-JP-Yang/Screenshot-Toolkit/release.yml?branch=main&style=flat-square&label=build"></a>
  <img alt="Windows 10 and 11, 64-bit" src="https://img.shields.io/badge/Windows-10%20%C2%B7%2011%20x64-16171a?style=flat-square">
  <img alt="C++20, no dependencies" src="https://img.shields.io/badge/C%2B%2B20-no%20dependencies-16171a?style=flat-square">
  <a href="LICENSE"><img alt="Apache License 2.0" src="https://img.shields.io/badge/license-Apache%202.0-16171a?style=flat-square"></a>
</p>

<p align="center">
  <a href="#install"><b>Install</b></a> &nbsp;·&nbsp;
  <a href="#quick-start"><b>Quick start</b></a> &nbsp;·&nbsp;
  <a href="wiki/docs/README.md"><b>Wiki</b></a> &nbsp;·&nbsp;
  <a href="#building-from-source"><b>Build from source</b></a>
</p>

<br>

Screenshot Toolkit is a screenshot tool for Windows that stays out of your way. Press <kbd>PrtSc</kbd> and the whole screen is captured at that instant. The screen doesn't freeze or dim, and there is no rectangle to draw. A thumbnail of the shot settles into the bottom-left corner, and by the time it lands, the PNG is saved and the image is on your clipboard.

You can leave it there and carry on. If you want only one window, change the region from the thumbnail. If the shot is meant for someone, drag the thumbnail into the conversation. After three seconds it slides away by itself.

<p align="center">
  <img src="docs/media/demo-capture.gif" alt="PrintScreen captures the screen while a teammate keeps typing in the chat, and two more presses stack two more shots in the corner. Win+Shift+Right twice narrows the front one to the browser window, and it is dragged into the chat, where it arrives as an image. The next is dropped on the rubbish bin and the last is swiped away." width="100%">
</p>

A page longer than the screen becomes one long image while you scroll. Sticky headers and floating buttons appear once, a fixed background is rebuilt instead of broken at every seam, moving parts stay whole, and nothing the pointer lit up on the way gets in.

<p align="center">
  <img src="docs/media/demo-scrolling.gif" alt="Win+Shift+Left selects Scrolling Screenshot, Win+Enter starts it, and the page is scrolled while the thumbnail grows. Win+Enter finishes, and the bar turns green: Scrolling Screenshot Saved. The long image then appears beside the one a frame-by-frame stitcher would make, with what differs marked: fixed buttons once instead of repeated, the background rebuilt instead of broken at seams, the carousel whole instead of torn, and the hover effect left out." width="720">
</p>

Click a thumbnail to crop it, turn it, and mark it up with an ink pen, a monoline pen, a highlighter, a pencil, a crayon, and an ink brush, each with its own width, opacity, and color, along with an eraser, a lasso, and a ruler.

<p align="center">
  <img src="docs/media/demo-editing.gif" alt="A thumbnail of the article is clicked and grows into the editing panel for a review. The browser's tabs are cropped away and the picture is turned and back. The ink pen circles the rough photo caption, the highlighter is widened to cover the line to keep, the pencil strikes a phrase and the eraser trims its overshoot, a green crayon ticks the figures, the monoline pen points at the photo's crop, and the ink brush braces a block. The lasso sets the arrow right and recolors it from the color grid, and the ruler is levelled with the wheel to underline the headline straight. Ctrl+Z and Ctrl+Y undo and redo the line, and Done lands the result back in the corner." width="100%">
</p>

## Install

1. Download `ScreenshotToolkit-<version>.exe` from the [releases page](https://github.com/Jason-JP-Yang/Screenshot-Toolkit/releases), taking the release marked **Latest**.
2. Run it and choose **Quick Install**. Windows asks for administrator approval once.
3. Press <kbd>PrtSc</kbd>.

It runs on 64-bit Windows 11, or Windows 10 version 2004 or later, and keeps itself up to date. To uninstall, use **Settings › Apps**; your screenshots stay where they are.

> [!NOTE]
> Releases are signed with a self-signed certificate, so SmartScreen may describe the publisher as unknown the first time you run a download. Choose **More info**, then **Run anyway**.

## Quick start

| Keys | What happens |
|---|---|
| <kbd>PrtSc</kbd> | Captures the monitor the pointer is on, saves it to `Pictures\Screenshots`, and copies it |
| <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd> | Captures, then opens the editing panel to pick the part to keep |
| <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>←</kbd> / <kbd>→</kbd> | Switches the thumbnail between regions. **Scrolling Screenshot** comes last when the window has more to scroll through |
| <kbd>Win</kbd> <kbd>Enter</kbd> | Starts a scrolling screenshot once it is selected, and finishes it. Stopping scrolling for five seconds also finishes it |

| On the thumbnail | What happens |
|---|---|
| **Click** | Opens it in the editing panel |
| **Drag** | Drops the PNG into another app, or onto the rubbish bin to delete it |
| **Swipe left** | Dismisses it early |

Every key, gesture, and setting is in the [wiki](wiki/docs/README.md).

## Documentation

<table>
  <tr>
    <td width="50%" valign="top">
      <b>Using it</b>
      <br><br>
      <a href="wiki/docs/installation.md">Installing and uninstalling</a><br>
      <a href="wiki/docs/capturing.md">Taking screenshots</a><br>
      <a href="wiki/docs/editing.md">The editing panel</a><br>
      <a href="wiki/docs/scrolling-screenshots.md">Scrolling screenshots</a><br>
      <a href="wiki/docs/shortcuts.md">Keys and gestures</a><br>
      <a href="wiki/docs/updates.md">Updates</a><br>
      <a href="wiki/docs/settings.md">Settings, privacy, and permissions</a>
    </td>
    <td width="50%" valign="top">
      <b>Developing it</b>
      <br><br>
      <a href="wiki/docs/building.md">Building and running</a><br>
      <a href="wiki/docs/architecture.md">Architecture</a><br>
      <a href="wiki/docs/scrolling-internals.md">How scrolling screenshots work</a><br>
      <a href="wiki/docs/editor-internals.md">How the editing panel works</a><br>
      <a href="wiki/docs/service-and-updates.md">The service, installing, and updating</a><br>
      <a href="wiki/docs/configuration.md">Defaults in code</a><br>
      <a href="wiki/docs/contributing.md">Checking, committing, and releasing</a>
    </td>
  </tr>
</table>

## Building from source

Screenshot Toolkit is a single native Win32 program in C++20 with no third-party dependencies. With Visual Studio 2022 or later (the **Desktop development with C++** workload), CMake, Ninja, and Git installed:

```powershell
scripts\build.cmd Release
```

The program is written to `build\Release\ScreenshotToolkit.exe`. Running it next to an installed copy is covered in [Building and running](wiki/docs/building.md).

## Contributing

Issues and pull requests are welcome. For anything that adds to the interface, please open an issue first. The [contributing guide](wiki/docs/contributing.md) covers how changes are checked, committed, and released.

## License

Licensed under the [Apache License 2.0](LICENSE). See [NOTICE](NOTICE) for attribution.
