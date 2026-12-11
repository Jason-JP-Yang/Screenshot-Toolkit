# Installing and uninstalling

[Wiki](README.md)

## Requirements

64-bit Windows 11, or Windows 10 version 2004 or later.

## Installing

1. Download `ScreenshotToolkit-<version>.exe` from the [releases page](https://github.com/Jason-JP-Yang/Screenshot-Toolkit/releases), taking the release marked **Latest**. Builds marked as pre-releases are development builds of `main`, published ahead of the next release.
2. Run it and choose **Quick Install**. Windows asks for administrator approval once.
3. Press <kbd>PrtSc</kbd>.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../docs/media/setup-dark.png">
    <img alt="The setup window with its Quick Install button, and the uninstall window with a deep red Uninstall button." src="../../docs/media/setup-light.png" width="720">
  </picture>
</p>

The setup window and the uninstall window both follow the Windows light or dark app theme. The **Quick Install** button folds into a progress bar that reports each step, then unfolds into **Done** with the version installed.

> [!NOTE]
> Releases are signed with a self-signed certificate, so SmartScreen may describe the publisher as unknown the first time you run a download. Choose **More info**, then **Run anyway**. Each release also lists the file's SHA-256 if you would like to check it first.

### What Quick Install does

1. Stops any running copy, including one from an earlier version.
2. Copies the program to `Program Files\Screenshot Toolkit`.
3. Writes `%ProgramData%\Screenshot Toolkit\settings.ini`, unless one is already there.
4. Adds Screenshot Toolkit to **Settings › Apps** and to the Start menu for everyone on the PC. It doesn't add a desktop icon.
5. Allows the program through Microsoft Defender's **Controlled folder access**, so it can still save to Pictures when that protection is on. Updates renew this, and uninstalling removes it.
6. Registers and starts the **Screenshot Toolkit** service. From then on the service starts the program whenever someone signs in, and starts it again within a second if it is ended or crashes.

There are no options to choose. Installing, updating, and uninstalling never touch your screenshots.

### Updating by hand

The installed copy [updates itself](updates.md). To update by hand anyway, run a newer download the same way; it replaces the installed one.

## The About window

Opening Screenshot Toolkit from the Start menu shows its **About** window: the version, whether it is running, and two buttons, **Check for Updates** and **Quit**. While the program isn't running, the second button reads **Quick Restart** instead. While an update is being installed, the window shows its progress and hides the second button.

A quit lasts until you choose **Quick Restart** or sign in again. A crash or a program that is ended from Task Manager is different: the service brings it back within a second.

## Uninstalling

Open **Settings › Apps** and choose **Uninstall** next to Screenshot Toolkit. The window shown above opens with a deep red **Uninstall** button. It removes the service, the program, its settings, its Start menu and Settings entries, any update waiting to be installed, and anything earlier versions left behind. Your screenshots stay where they are.

The About and uninstall windows run from a temporary copy in `%TEMP%` that deletes itself when the window closes, so they never keep the installed file open.

## Command line

| Command | What it does |
|---|---|
| *(none)* | Opens the setup window, or the About window when run from the installed copy |
| `--install` | Opens the setup window. Add `--quiet` to install without it |
| `--uninstall` | Opens the uninstall window. Add `--quiet` to remove the program without it |
| `--about` | Opens the About window |
| `--quit` | Stops the running program until Quick Restart or the next sign-in |
| `--run` | Runs the program directly, without UI Access. The service starts it this way, adding `--takeover` to replace a running copy |
| `--apply-update` | Puts a downloaded update in place. Only the service uses it |
