# Defaults in code

[Wiki](README.md)

The default behavior is defined in six headers under [`include/sstk/config/`](../../include/sstk/config). Change a value and rebuild. Tunable values belong in these headers, not in source files, so the whole default build can be read and changed in one place.

| Header | What it controls |
|---|---|
| `animation.h` | Every spring, written as `{response, damping}`, and the timing of the flash, the stack of thumbnails, the region bar, dragging, the rubbish bin, and the editing panel |
| `colors.h` | The palette, shadows, the result colors for scrolling screenshots, the icon, the setup window, and the editing panel, in both themes |
| `core.h` | How long thumbnails stay, what a screenshot includes, how deleting works, which windows become regions, how scrolling screenshots sample, match, and end, and the editing panel's zoom and ruler |
| `hooks.h` | The keys and mouse buttons for capturing, switching regions, starting and finishing a scrolling screenshot, and cancelling a drag |
| `layout.h` | Sizes, spacing, label text, and fonts, including those of the setup window and the editing panel |
| `markup.h` | Each markup tool's widths, color, and opacity, and how it lays its marks: pressure, grain, taper, the brush's ink, and smoothing |

A spring's response is the seconds for one undamped oscillation, so smaller is faster. A damping of 1 never overshoots, and less than 1 does.

## Overridden at run time

A few values in `core.h` can also be changed without rebuilding, in [settings.ini](settings.md):

| settings.ini | Header value |
|---|---|
| `DwellSeconds` | `kDwellSeconds` |
| `CaptureIncludesThumbnails` | `kCaptureIncludesThumbnails` |
| `DeleteToRecycleBin` | `kDeleteToRecycleBin` |
| `AutoUpdate` | `kAutoUpdate` |
| `GalleryFolder` | *(Pictures\Screenshots when empty)* |

`src/base/settings.cpp` reads them once at start.

## Visual style

The visual style is deliberately quiet: warm graphite and off-white, so the screenshot is the most colorful thing on screen.

- The one brand color is cobalt, `#2342FF`, lightened to `#3D5AFF` on dark faces. It appears in only a few places: the action that finishes a window (Quick Install, Check for Updates, and the editor's Done), and the badge that says a drop will land.
- Red, a deep `#8E1519`, says a drop will delete.
- The icon and every selection, including the region bar's, stay graphite and off-white.
- Colors are flat, shadows are neutral, and there are no gradients or glows.

Please keep new interface work within that style.
