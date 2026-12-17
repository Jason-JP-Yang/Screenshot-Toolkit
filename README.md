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
  <a href="https://screenshot-toolkit.jason-yang.top/"><b>Website</b></a> &nbsp;·&nbsp;
  <a href="#install"><b>Install</b></a> &nbsp;·&nbsp;
  <a href="#quick-start"><b>Quick start</b></a> &nbsp;·&nbsp;
  <a href="docs/wiki/README.md"><b>Wiki</b></a> &nbsp;·&nbsp;
  <a href="#building-from-source"><b>Build from source</b></a>
</p>

<br>

Screenshot Toolkit is a screenshot tool for Windows. Press <kbd>PrtSc</kbd> and the whole screen is captured at that instant. Nothing freezes or dims, and there is no rectangle to draw, so you can keep scrolling or typing. A thumbnail of the shot appears in the bottom-left corner, and by then the PNG is saved and the image is on your clipboard.

Each press is a separate screenshot, so you can press again as soon as the screen changes; the thumbnails stack in the corner. To keep only one window, switch the front thumbnail's region with <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>→</kbd>. To send it, drag the thumbnail into a chat or an email. Thumbnails you leave alone slide away after three seconds.

<p align="center">
  <img src="docs/media/demo-capture.avif" alt="PrintScreen captures the screen while a teammate keeps typing in the chat, and two more presses stack two more shots in the corner. Win+Shift+Right twice narrows the front one to the browser window, and it is dragged into the chat, where it arrives as an image. The next is dropped on the rubbish bin and the last is swiped away." width="100%">
</p>

When the active window has more to scroll through, the region bar also offers **Scrolling Screenshot**. Start it and scroll as usual, and the page is stitched into one long image. Headers and buttons that stay in place on screen appear once, not on every screenful. A fixed background is filled in behind the whole page without seams. A carousel that turns during the scroll is taken from a single moment, and links lit up by the pointer are taken from frames where they weren't.

<p align="center">
  <img src="docs/media/demo-scrolling.avif" alt="Win+Shift+Left selects Scrolling Screenshot, Win+Enter starts it, and the page is scrolled while the thumbnail grows. Win+Enter finishes, and the bar turns green: Scrolling Screenshot Saved. The long image then appears beside the one a frame-by-frame stitcher would make, with what differs marked: fixed buttons once instead of repeated, the background rebuilt instead of broken at seams, the carousel whole instead of torn, and the hover effect left out." width="720">
</p>

Click a thumbnail to open it in the editing panel, where you can crop it, rotate it, and mark it up. Win+Shift+S takes the screenshot straight into the panel, to choose the part to keep there. Six drawing tools (ink pen, monoline pen, highlighter, pencil, crayon, and ink brush) each keep their own width, opacity, and color. The toolbar also has an eraser, a lasso for moving and recoloring marks, and a ruler for drawing straight lines.

<p align="center">
  <img src="docs/media/demo-editing.avif" alt="Asked in the team chat to sketch on the article's photograph, Win+Shift+S takes the screen into the editing panel, and the photograph with the start of the article under it is dragged out as the part to keep. The toolbar is dragged to the right edge, and the photograph zoomed in on. The ink brush letters a title and a yellow crayon draws a sun; zoomed in further, the eraser rubs out the part of the sun over the ridge. A pencil adds birds and a cloud, and the object eraser takes one bird away whole. The ink pen names the peaks and points out the ducks, the monoline pen dashes the trail, and zoomed in on the summit a flag goes up and the height is written and highlighted. The brush at 45% opacity lays mist over the water; the pen marks where the walk starts and inks a sailboat, which the brush washes in yellow and red, and red dashes take it to a house on the shore. A line is ruled under the title, the lasso moves the title up and turns it purple, and undo and redo compare. The length of the walk goes under the title, Ctrl 0 shows the whole picture, the highlighter marks the article's title and route, and the pen writes Friday on the page. The toolbar folds away, Done leaves a thumbnail, which is dragged into the chat and sent with a line of text, and the reply comes back." width="100%">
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

Every key, gesture, and setting is in the [wiki](docs/wiki/README.md).

## Documentation

<table>
  <tr>
    <td width="50%" valign="top">
      <b>Using it</b>
      <br><br>
      <a href="docs/wiki/installation.md">Installing and uninstalling</a><br>
      <a href="docs/wiki/capturing.md">Taking screenshots</a><br>
      <a href="docs/wiki/editing.md">The editing panel</a><br>
      <a href="docs/wiki/scrolling-screenshots.md">Scrolling screenshots</a><br>
      <a href="docs/wiki/shortcuts.md">Keys and gestures</a><br>
      <a href="docs/wiki/updates.md">Updates</a><br>
      <a href="docs/wiki/settings.md">Settings, privacy, and permissions</a>
    </td>
    <td width="50%" valign="top">
      <b>Developing it</b>
      <br><br>
      <a href="docs/wiki/building.md">Building and running</a><br>
      <a href="docs/wiki/architecture.md">Architecture</a><br>
      <a href="docs/wiki/scrolling-internals.md">How scrolling screenshots work</a><br>
      <a href="docs/wiki/editor-internals.md">How the editing panel works</a><br>
      <a href="docs/wiki/service-and-updates.md">The service, installing, and updating</a><br>
      <a href="docs/wiki/configuration.md">Defaults in code</a><br>
      <a href="docs/wiki/contributing.md">Checking, committing, and releasing</a>
    </td>
  </tr>
</table>

## Building from source

Screenshot Toolkit is a single native Win32 program in C++20 with no third-party dependencies. With Visual Studio 2022 or later (the **Desktop development with C++** workload), CMake, Ninja, and Git installed:

```powershell
scripts\build.cmd Release
```

The program is written to `build\Release\ScreenshotToolkit.exe`. Running it next to an installed copy is covered in [Building and running](docs/wiki/building.md).

## Contributing

Issues and pull requests are welcome. For anything that adds to the interface, please open an issue first. The [contributing guide](docs/wiki/contributing.md) covers how changes are checked, committed, and released.

## License

Licensed under the [Apache License 2.0](LICENSE). See [NOTICE](NOTICE) for attribution.
