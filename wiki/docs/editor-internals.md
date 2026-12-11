# How the editing panel works

[Wiki](README.md)

The editing panel lives in `src/editor/`. `Editor` owns the panel and its phases; the other files each hold one part of it.

| File | Role |
|---|---|
| `editor` | The panel: opening and landing, choosing a part, cropping, turning, zoom and pan, strokes, the lasso, the ruler, undo |
| `chrome` | The controls along the top. The selector between them is the overlay's own `Capsule` |
| `toolbar` | The markup toolbar, its popovers, its grip, and where it rests |
| `document` | `EditDocument`, what an edit holds, and `ToolBox`, the tools as last left |
| `canvas` | The picture with its markup laid in, kept in tiles |
| `brush` | How each tool turns a stroke's points into marks |
| `art` | Icons, the tools as they stand in the toolbar, swatches, handles, the ruler |
| `jobs` | Sharpening and export, on a thread of their own |

## Phases

```mermaid
stateDiagram-v2
    [*] --> Opening
    Opening --> Choosing
    Opening --> Editing
    Choosing --> Editing
    Editing --> Choosing
    Editing --> Landing
    Editing --> Deleting
    Choosing --> Deleting
    Landing --> Gone
    Deleting --> Gone
```

- **Opening** grows the picture out of the thumbnail, or shrinks the whole screen into the panel when the capture keys asked for it.
- **Choosing** waits for a part to be dragged out, a window clicked, or a region picked. It is entered first after <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd>, and again when **Custom** is chosen with no crop of its own.
- **Editing** is everything else.
- **Landing** settles the result into the card the overlay has made for it. **Deleting** pulls it into the rubbish bin.

While the panel is open the hook is in its editor mode, which sends every key and wheel turn to the panel and to nothing else. The panel calls `EditorHeartbeat` as it runs, and should it stop answering, keys go back to Windows after `kEditorKeyTimeoutMs`. The other monitors are covered by shields that dim and block them.

The overlay and the panel talk through `EditorHost`: the overlay makes or updates the card for an outcome out of sight, the panel lands exactly on it, and only then does the card show.

## Coordinates

The picture lies in **plane pixels**, the same numbering a card uses: the screen's own pixels, reaching past the screen for a window read by itself or a scrolling screenshot. A picture is turned by quarter turns and shown at `screen = scale × turned + offset`, inside a rotor that animates a quarter turn about the middle of the picture's space. The crop frame is drawn in screen pixels and moves on the same springs as the picture, so both agree at rest.

A turn lays the picture in its new orientation at once and turns it back to where it was with springs that start at the moment of the press, so the first frame already shows it where it was. Turning again mid-turn carries on from the current angle and speed, and no more than one whole turn is ever left to go.

## The document and undo

`EditDocument` is small: a list of strokes, the crop, which option it came from (0 for **Custom**), which picture it is cut from, and the number of quarter turns. Strokes are immutable and shared through `shared_ptr`, so a document is cheap to copy, and undo and redo are simply stacks of whole documents. Reset applies the document the panel opened with, as one more undoable step.

A card keeps the document it was edited into, so opening the panel again carries on where it was left. `ToolBox` keeps each tool's width, opacity, and color, the eraser's kind, the highlighter's chisel angle, and the toolbar's place for every panel that follows.

## Strokes and the canvas

A stroke is its input points, with pressure, tilt, and time, and the **stamps** laid along a smooth path through them. Each tool's spacing, pressure response, flow, paper grain, and taper are in [`include/sstk/config/markup.h`](../../include/sstk/config/markup.h).

- With a mouse, the ink pen and the brush take their width from the hand's speed on screen, followed gradually along the stroke so a gap between mouse reports shows no bump. Ends narrow only where the stroke was flicked.
- The highlighter's chisel is swept from each mark to the next, so its edges run as smooth as the path.
- Pencil, crayon, and brush take a paper grain fixed to the picture, so going over a mark finds the same grain.
- The ink brush keeps a wetness that makes it bleed, soak in where it rests, darken at its edges, and break into dry streaks.
- A stroke looks at how light the picture is where it begins. Over a dark ground the highlighter lifts the dark toward its color, and translucent ink mixes as light does.

`InkCanvas` keeps the picture with its markup laid in, in 256×256 tiles. A tile is made the first time a stroke reaches it and holds the finished pixels there, so markup multiplied into the picture or rubbed out of it shows exactly as it will be saved. A stroke in progress is laid over the tiles as they were when it began, and only the parts of tiles it changed are uploaded. Shared tiles are never changed in place, so a `CanvasSnapshot` can be read safely on another thread.

The pixel eraser is a stroke like any other that rubs out to the picture underneath. Where eraser strokes cut across a stroke's whole width, the stroke is split into pieces that draw exactly as the whole did, so the object eraser can then take one piece.

## Sharpening and export

DirectComposition's own filtering leaves a shrunken picture rough and loses the dark of fine text. Once a view comes to rest, `EditorJobs` makes an area-averaged copy of exactly what the screen shows, and it comes in over the moving picture. The sharpened copy lies on the picture and moves, grows, and turns with it, so changing the view never drops it before its replacement is ready. A newer sharpening replaces one not yet started.

On **Done**, an export job lays the crop of the turned canvas into a `LongImage` and makes the card's thumbnail, and the store saves and copies the result like any other shot.

## Frame pacing

Strokes, pans, and the ruler follow the pointer, so they are drawn once per composed frame rather than handed to DWM as curves. The compositor's pacing thread asks the UI thread for a frame each time DWM composes one; a request yields to input already waiting, and a stroke sends its new points once a frame rather than on every mouse move. The pacing thread stays idle between strokes instead of being started and stopped for each.
