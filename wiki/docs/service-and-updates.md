# The service, installing, and updating

[Wiki](README.md)

## Why there is a service

The application needs the **UI Access** right. Only that puts its topmost windows above Start and Task View, and lets its keyboard hook see keys typed into administrator windows. Setting the right takes SYSTEM, so the **Screenshot Toolkit** service, running as LocalSystem from Program Files where only administrators can write, starts the application in each signed-in session with it. The application itself runs as the signed-in user without administrator rights. `res/` holds the manifest that asks for UI Access.

## Supervising the application

The service (`src/service/`) starts the application with `--run` in every session that signs in, as that session's user, and watches it.

- Ended or crashed, the application is back within a second, more slowly if it keeps failing right away.
- Exited cleanly, as after **Quit** or at sign-out, it stays down until the next sign-in or until the About window asks for it again.
- If the service itself fails, Windows restarts it, and it picks up the applications already running.

The About window reaches the service through requests the service's security allows a signed-in user to make: restart the application, or check for updates now.

## Installing and uninstalling

`src/setup/installer.cpp` holds the steps. They run in an elevated copy of the program, started after one UAC prompt, which reports each step back to the setup window; messages may go from a higher integrity level to a lower one, but not the other way.

Installing copies the program to Program Files, writes `%ProgramData%\Screenshot Toolkit\settings.ini` if there is none, adds the entry in **Settings › Apps** and a Start menu shortcut for everyone, lets the program through Defender's Controlled folder access so it can save to Pictures, and registers and starts the service. Uninstalling removes all of that, and anything earlier versions left, apart from the screenshots.

The uninstall and About windows must never hold the installed file, which they may see removed or replaced. When the installed copy is opened, it hands off to a copy in `%TEMP%` with the same arguments, and that copy deletes itself once it exits.

## Updating

`src/update/` holds the updater. The service checks at each start of the application and every 12 hours, and an hour after a check fails, through the GitHub releases API.

### Choosing a release

Every release's notes end with a hidden line written by `scripts/release-notes.ps1`:

```text
<!-- sstk-update {...} -->
```

It carries the release's build number, which is the count of commits on `main`, and the SHA-256 of its file. A release is newer only when its build number is higher, so a copy built from a commit GitHub has not seen is never replaced. Dev builds of `main` count like any other release.

### Downloading

The download runs at background priority into `update\` under the install folder, where only administrators and SYSTEM can write, and takes its final name only once its size and hash match.

SYSTEM has no proxy settings of its own, so the service borrows those of the signed-in users, then falls back to Windows' own; a proxy tool such as Clash sets them for the user only. TLS is checked against Windows' trusted roots whatever the proxy, so a proxy can route a download but never change it.

### Applying

The update goes in when nothing is on screen and nobody has touched the keyboard or mouse for a minute, which the application reports, or at once when no application runs or the About window asked. The apply step then runs from the downloaded file as SYSTEM, with `--apply-update`:

1. It stops the service.
2. It hands each application over to the new copy, which starts fully before the old one lets go.
3. It replaces the installed file in one rename.
4. It starts the service again, which hands the applications back to the installed file and deletes the download.

The installed file is whole at every moment, whatever is stopped.

### Reporting progress

The service and the apply step write where an update stands to `HKLM\SOFTWARE\Screenshot Toolkit\Update`: idle, checking, downloading with progress, ready, installing, up to date, updated, or failed with a message. The application and the About window only read it, and a change wakes them through the registry's own change notification, so watching costs nothing.
