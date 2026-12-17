# Checking, committing, and releasing

[Wiki](README.md)

## Before opening a pull request

Screenshot Toolkit is meant to stay small. For anything that adds something new to the interface, such as a window, a setting, or a gesture, please open an issue first to discuss whether it fits. For pull requests:

- Keep each change focused, and say what you checked and on which Windows version and display setup.
- Put new tunable values in `include/sstk/config/`, not in source files. See [Defaults in code](configuration.md).
- Performance changes should produce exactly the same results: the same pixels, the same decisions, and no lower sampling rates.
- Keep comments short, and use them to explain why rather than what.
- Keep new interface work within the [visual style](configuration.md#visual-style).

## Checking changes

There is no automated test suite. Most of the program sits between input hooks, the compositor, and other applications, so changes are checked by running them. Before opening a pull request, it helps to go through:

- **The build.** `scripts\build.cmd Release` finishes without warnings at `/W4`.
- **Capturing.** <kbd>PrtSc</kbd> and <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd> on each monitor, including monitors with different scaling, and quick bursts of presses.
- **Regions.** A Snap layout, a maximized window, a fullscreen app (no region bar), and the taskbar on another edge or set to hide automatically.
- **Gestures.** Dragging into Explorer, a browser, and a chat app; cancelling with right-click and <kbd>Esc</kbd>; the rubbish bin with `DeleteToRecycleBin` on and off; swiping and clicking.
- **The editing panel.** Opening from a thumbnail and from <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd>; cropping past the picture's edge; turning quickly in a row; every markup tool with a mouse and with a pen; undo and redo across crops and turns; the toolbar folded, moved, and along each side; both themes.
- **Shell surfaces.** With an installed build, thumbnails above Start, Task View, and Quick Settings, and the hotkeys while an administrator window has focus.
- **Scrolling screenshots.** A web page with scrolling boxes, a sticky header, and a fixed background; a native list; the Settings app with its translucent background; a terminal. And the cases that should not offer one: a game, a video, a page that fits.
- **Memory.** With `SSTK_TRACE` set, the log reports committed memory after each trim, which should return to its idle level once the thumbnails are gone.

## Commits and the changelog

- **Commits** follow [Conventional Commits](https://www.conventionalcommits.org/), such as `feat(scroll): …` or `fix(overlay): …`. The scope is usually a module name.
- **Every commit records its change in `CHANGELOG.md`**, in the same commit, under `## Unreleased` and the right heading: Added, Changed, Fixed, or Performance. The dev pre-release notes are taken from that section, so a commit without an entry leaves them silent about it.
- Entries are written for people who use the program: what they will notice, in plain sentences.

## Versions and releases

The version is set in `project(... VERSION X.Y.Z)` in `CMakeLists.txt`. The build number is the count of commits leading to `HEAD`, and installed copies only ever move to a higher one. See [Version names](building.md#version-names).

GitHub Actions publishes every release through `.github/workflows/release.yml`.

- Every push to `main` publishes the newest commit as the current dev build, a pre-release with the changelog's Unreleased section and a comparison link, and removes the previous dev build. When several pushes arrive close together, only the newest is published.
- Every `vX.Y.Z` tag that has no release yet is built from that tag and published with its section of the changelog, as a full release marked as the latest. The 0.x betas stay pre-releases. Running the workflow by hand with **rebuild** checked publishes every version again, for example after the signing certificate changes.

To release a version, move the Unreleased entries under a new `## X.Y.Z` heading, set the same version in `CMakeLists.txt`, commit, tag the commit `vX.Y.Z`, and push the branch and the tag. `scripts\release.cmd` builds the same thing locally into `release\<version>\`, which git ignores; tag first so the build name has no `dev`.

### Signing

Releases are signed with a self-signed certificate and timestamped by `scripts/sign.ps1`. The signature shows that the file hasn't changed and which certificate signed it, but Windows doesn't trust a self-signed certificate, so SmartScreen can still report an unknown publisher.

By default every build is signed with a certificate made just for it. To sign all releases with the same certificate, run this once on your own machine:

```powershell
powershell -File scripts\new-signing-cert.ps1
```

Then add the two values it prints as repository secrets named `SIGNING_PFX` and `SIGNING_PASSWORD`, under **Settings › Secrets and variables › Actions**. Importing its `signing.cer` into a machine's Trusted Root Certification Authorities makes that machine show the signature as valid.

## Images and demos

The images and demos in `docs/media` and `docs/web/media` are rendered by the pages in [`docs/media/source`](../media/source). They contain replicas of the overlay and the editing panel that use the springs, sizes, and colors from `include/sstk/config`, shown over a made-up desktop, and a script that renders each animation frame by frame in several headless Edge processes at once and encodes the result with ffmpeg. If the interface changes visibly, update the replica and run `node render.mjs jobs.json` in that folder. The folder's own README lists every page and output.

## Documentation

The [README](../../README.md) is the project's front page: what it is, why it is worth using, and how to install it and start. Everything in depth belongs in this wiki, under `docs/wiki/`. When a change alters what a user sees or how a part works, update the page that describes it in the same commit.
