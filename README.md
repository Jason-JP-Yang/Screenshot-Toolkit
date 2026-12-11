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
  <img src="docs/media/demo-capture.gif" alt="PrintScreen captures the screen while a teammate keeps typing in the chat. Win+Shift+Right twice narrows the shot to the browser window, and the thumbnail is dragged into the chat, where it arrives as an image." width="100%">
</p>

<br>

<table>
  <tr>
    <td width="33%" valign="top"><b>Your work keeps going</b><br><br>The capture is taken the moment the key goes down, and nothing on screen stops or waits for you.</td>
    <td width="33%" valign="top"><b>As many as you like</b><br><br>Every press is its own screenshot. They stack up in the corner, each saved separately.</td>
    <td width="33%" valign="top"><b>Choose the region afterwards</b><br><br>Whole screen, screen without the taskbar, the active window, or either side of a Snap layout, one key press apart.</td>
  </tr>
  <tr>
    <td valign="top"><b>Scrolling screenshots that hold up</b><br><br>Sticky headers and floating buttons appear once, and fixed backgrounds are rebuilt instead of smeared.</td>
    <td valign="top"><b>Crop and mark up</b><br><br>Click a thumbnail to crop, turn, and draw on it with pens, a highlighter, pencil, crayon, and an ink brush.</td>
    <td valign="top"><b>Drag it where it's needed</b><br><br>Drop the thumbnail into a chat, an email, or a folder, or onto the rubbish bin to delete it.</td>
  </tr>
</table>

## Install

1. Download `ScreenshotToolkit-<version>.exe` from the [releases page](https://github.com/Jason-JP-Yang/Screenshot-Toolkit/releases), taking the release marked **Latest**.
2. Run it and choose **Quick Install**. Windows asks for administrator approval once.
3. Press <kbd>PrtSc</kbd>.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/setup-dark.png">
    <img alt="The setup window with its Quick Install button, and the uninstall window with a deep red Uninstall button." src="docs/media/setup-light.png" width="720">
  </picture>
</p>

It runs on 64-bit Windows 11, or Windows 10 version 2004 or later, and keeps itself up to date. To uninstall, use **Settings › Apps**; your screenshots stay where they are.

> [!NOTE]
> Releases are signed with a self-signed certificate, so SmartScreen may describe the publisher as unknown the first time you run a download. Choose **More info**, then **Run anyway**.

## Quick start

| Keys | What happens |
|---|---|
| <kbd>PrtSc</kbd> | Captures the monitor the pointer is on, saves it to `Pictures\Screenshots`, and copies it |
| <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd> | Captures, then opens the editing panel to pick the part to keep |
| <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>←</kbd> / <kbd>→</kbd> | Switches the thumbnail between regions |

| On the thumbnail | What happens |
|---|---|
| **Click** | Opens it in the editing panel |
| **Drag** | Drops the PNG into another app, or onto the rubbish bin to delete it |
| **Swipe left** | Dismisses it early |

<table>
  <tr>
    <td width="52%" valign="top">
      <img src="docs/media/demo-scrolling.gif" alt="Win+Shift+Left selects Scrolling Screenshot, Win+Enter starts it, and the page is scrolled while the thumbnail grows. Win+Enter finishes, and the bar turns green: Scrolling Screenshot Saved." width="100%">
    </td>
    <td width="48%" valign="top">
      <b>Scrolling screenshots</b>
      <br><br>
      When a window has more to scroll through, the region bar offers <b>Scrolling Screenshot</b> last.
      <br><br>
      <b>1.</b> Select it and press <kbd>Win</kbd> <kbd>Enter</kbd>.
      <br>
      <b>2.</b> Scroll as you normally would.
      <br>
      <b>3.</b> Press <kbd>Win</kbd> <kbd>Enter</kbd> again, or just stop scrolling.
    </td>
  </tr>
</table>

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
