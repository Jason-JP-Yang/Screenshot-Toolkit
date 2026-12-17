# Architecture

[Wiki](README.md)

## Repository layout

```text
.
├── CMakeLists.txt            Build definition; the version number is set here
├── CHANGELOG.md              User-facing changes, newest first, starting with "Unreleased"
├── include/sstk/<module>/    Headers, one folder per module
│   └── config/               Default values for the whole program (headers only)
├── src/<module>/             Sources, in the same folders as their headers
├── res/                      Application manifest (UI Access) and version resource
├── scripts/                  Build, local release, version stamping, signing, release notes
├── docs/
│   ├── wiki/                 This wiki
│   ├── media/                Demos and images for the README and this wiki, and source/ that renders them
│   └── web/                  The website, with its own rendered demos in media/
├── wrangler.jsonc            The website's Cloudflare Worker, built by Cloudflare from each push
└── .github/workflows/        The release pipeline
```

Headers are included by module, as in `#include "sstk/overlay/capsule.h"`. A new file goes into the module it belongs to, never directly under `src/`, and has to be added to the source list in `CMakeLists.txt`.

## Modules

| Module | Contents |
|---|---|
| `app` | `main.cpp`: choosing the mode from the arguments, the message loop, installing clipboard data, returning memory when idle |
| `base` | Win32 includes and tracing (`platform`), product names and install paths (`product`), reading `settings.ini` (`settings`), the worker threads used by scrolling screenshots (`workers`) |
| `brand` | `iconbake.cpp`, a build tool that draws the icon in code and saves it as an `.ico` |
| `capture` | The low-level keyboard and mouse hooks (`hook`), the capture thread (`capture`), window geometry, taskbar state, Snap layouts, and the list of regions (`screen`), and reading a window by itself through Windows Graphics Capture or its own rendering (`window`) |
| `config` | Default animation, colors, behavior, hotkeys, layout, and markup tools |
| `editor` | The editing panel (`editor`), its controls along the top (`chrome`), the markup toolbar (`toolbar`), what an edit holds (`document`), the picture with its markup in tiles (`canvas`), how each tool lays its marks (`brush`), drawn parts such as icons and tools (`art`), and sharpening and export on a thread of their own (`jobs`) |
| `graphics` | Resampling, frosted glass, shadows, icons, and text (`image`), pixel helpers (`pixels.h`), springs turned into DirectComposition animations (`motion`), the WARP device and frame pacing (`compositor`) |
| `overlay` | The thumbnails on each monitor (`overlay`), a single screenshot (`card`), the region bar (`capsule`), a thumbnail being dragged (`sprite`), the rubbish bin (`bin`), the drag loop thread (`dragdrop`) |
| `scroll` | Detecting content out of view (`scrollable`), checking that the app still shows the shot (`guard`), recording (`recorder`), measuring how far content moved between frames (`tracker`), building the long image (`stitcher`), and storing it compactly (`longimage`) |
| `service` | The LocalSystem service that starts the program in each session, restarts it, and installs updates |
| `setup` | The elevated install and uninstall steps (`installer`), and the setup, uninstall, and About window (`window`) |
| `storage` | PNG encoding, safe saving, clipboard data, and the in-memory copy of each frame (`store`) |
| `update` | Deciding when to check and what to download (`updater`), installing it (`apply.cpp`), progress shared through the registry (`state`), HTTPS with the user's proxy plus SHA-256 (`http`), and a small JSON reader (`json`) |

## One executable, several roles

Everything ships as a single file, and the command-line arguments decide what it does. Installing and updating replace one file, and the SYSTEM service loads nothing from disk beyond Windows' own DLLs.

```mermaid
flowchart LR
    GH[("GitHub releases")] --> SVC["Service<br/>session 0, LocalSystem<br/>supervises and updates"]
    SVC --> APP["Application<br/>each signed-in session<br/>as the user, with UI Access"]
    WIN["Setup, About, and<br/>Uninstall window"] --> SVC
    WIN --> ELEV["Install and uninstall steps<br/>elevated after one prompt"]
```

- The **service** starts the application in every session that signs in and watches it. See [The service, installing, and updating](service-and-updates.md).
- The **application** is everything a user sees while taking screenshots: hooks, capture, thumbnails, scrolling screenshots, and the editing panel.
- The **window** asks the service to restart the application or to check for updates, and runs the elevated install steps after a single UAC prompt.

## Inside the application

Each kind of work has its own thread, so nothing slow can delay the first frame of a screenshot.

```mermaid
flowchart TB
    HOOK["Hook thread<br/>keyboard hook, plus a mouse hook when needed"] --> CAP["Capture thread<br/>copies the monitor"]
    CAP --> UI["UI thread<br/>the overlay, the editing panel,<br/>and DirectComposition"]
    CAP --> WIN["Window reader<br/>each window region by itself"]
    WIN --> UI
    UI --> STORE["Store worker<br/>PNG encoding, saving, clipboard"]
    UI --> DET["Scroll detector<br/>UI Automation"]
    UI --> GUARD["Offer guard<br/>is the shot still current"]
    UI --> REC["Scroll recorder<br/>with its worker pool"]
    UI --> DRAG["Drag thread<br/>the system drag loop"]
    UI --> JOBS["Editor jobs<br/>sharpening and export"]
```

Messages between threads are posted to a hidden controller window on the UI thread; their names are listed in `include/sstk/base/platform.h`.

This is what happens after a press of <kbd>PrtSc</kbd>:

```mermaid
sequenceDiagram
    participant H as Hook
    participant C as Capture
    participant U as UI
    participant D as DWM
    participant S as Store
    H->>C: PrintScreen
    C->>U: start flash
    U->>D: flash curve
    C->>C: copy monitor
    C->>U: frame and regions
    U->>D: card and bar curves
    U->>S: encode and save
    S-->>U: saved
```

The flash is on screen about 4 ms after the key press. Copying a 2560×1600 monitor takes 25 to 40 ms, and the thumbnail is on screen about 50 ms after the press. Encoding, saving, and preparing the clipboard happen after that first frame, so they never delay it.

<kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd> takes the same path, except that the shot is marked to open in the editing panel, and the UI thread opens the panel from the full-screen frame instead of flying it into the corner.

## Rendering and motion

Everything you see is a DirectComposition visual. Spring motion has an exact formula, so each animated value is handed to DWM once as a chain of curve segments, and DWM plays it at the display's refresh rate. The process sleeps while things move, and CPU load can't make an animation stutter. Values that follow the pointer, such as a thumbnail being dragged or a stroke in the editing panel, are updated once per composed frame instead. Those frame requests always yield to input already waiting, so frames never hold input back.

A thumbnail is a moving window over the whole screenshot, an "image plane", so switching regions is one camera move: every point of the picture travels in a straight line, all on the same spring, and nothing reverses on the way. The plane holds several bitmaps in exact registration, so crossfading between them only ever changes sharpness: the full frame for the start of the flight, a base copy filtered for thumbnail scales that is always underneath, and a crisp 1:1 thumbnail per region.

Past the screen's edge only a window read by itself or a scrolling screenshot has anything to show, and a copy of it lies there at full strength beneath the screen's own picture, so what lies past the edge slides in with the move instead of fading in. Where a move passes over a corner that no picture covers, the colors around it are carried across and blurred until the move ends.

The program draws with WARP, a software device that only passes finished pixels to DirectComposition, while DWM composes them on the GPU. On an RTX 4060 laptop this makes creating the device about ten times faster than using the graphics driver (8 to 18 ms instead of 100 to 200 ms) and saves about 80 MB of committed memory.

## Where the time and memory go

- **Idle.** After each screenshot the process hands its working set back to Windows, leaving about 0.2 MB of private working set. The pages stay cached in RAM, so the next press only takes soft page faults. The only recurring wake-up is a keyboard hook refresh every five minutes, because Windows silently drops hooks it once found slow.
- **With a screenshot on screen.** A thumbnail is prepared for every region when the shot is taken, and the raw frame is released as soon as the PNG is saved. That leaves about 15 MB for one screenshot, and five in a row stay around 8 MB. Switching regions uploads nothing new; crops come from the PNG kept in memory.
- **Dragging.** The system drag loop calls into whatever app is under the pointer, which can block, so it runs on its own thread. The UI thread wakes once per frame only while a thumbnail is being dragged.
- **Window regions.** Each is read by itself on its own thread once the thumbnail is up, and packed like a long image. Windows Graphics Capture needs a hardware device, which is opened for it and closed 30 seconds after the last shot. Where Windows would draw a capture border around the window, the window renders itself into a bitmap instead.
- **The mouse hook.** A low-level mouse hook wakes the process on every pointer move, so it is only installed while a thumbnail with several regions, a scrolling screenshot on offer, a drag, or the editing panel is on screen.
- **Scrolling screenshots.** See [How scrolling screenshots work](scrolling-internals.md).
- **The editing panel.** The picture is kept in tiles that are made only where a stroke reaches, and the sharpened picture for a view at rest is made on the editor's job thread. See [How the editing panel works](editor-internals.md).
- **Leaving the taskbar alone.** The overlay stops one pixel short of covering the whole monitor. A window that covers it entirely counts as a fullscreen app, and Windows would push the taskbar behind everything.

## Why a single executable

One file keeps installing and updating simple and gives the service nothing extra to load. Each part already lives in its own module, so splitting it up would be mechanical. It becomes worthwhile when one of these comes along:

- **A larger interface**, such as a settings window. It would move into its own executable running as the user, so the program that stays resident gets smaller.
- **Updating while the program runs.** A small separate service executable could replace the program's file without stopping itself.
- **Code shared with other programs**, such as plugins. That code would become a DLL with a plain C interface, loaded only from the install folder.

A split would also need a list of installed files for the uninstaller, which today simply removes one folder.
