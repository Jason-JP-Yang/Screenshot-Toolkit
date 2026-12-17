# The editing panel

[Wiki](README.md)

The editing panel is where a screenshot is cropped, turned, and marked up. It covers the whole monitor and sits above everything else. The other monitors are dimmed, and nothing underneath can be reached while it is open. It follows the Windows light or dark app theme.

<p align="center">
  <img src="../media/demo-editing.avif" alt="Asked in the team chat to sketch on the article's photograph, Win+Shift+S takes the screen into the editing panel, and the photograph with the start of the article under it is dragged out as the part to keep. The toolbar is dragged to the right edge, and the photograph zoomed in on. The ink brush letters a title and a yellow crayon draws a sun; zoomed in further, the eraser rubs out the part of the sun over the ridge. A pencil adds birds and a cloud, and the object eraser takes one bird away whole. The ink pen names the peaks and points out the ducks, the monoline pen dashes the trail, and zoomed in on the summit a flag goes up and the height is written and highlighted. The brush at 45% opacity lays mist over the water; the pen marks where the walk starts and inks a sailboat, which the brush washes in yellow and red, and red dashes take it to a house on the shore. A line is ruled under the title, the lasso moves the title up and turns it purple, and undo and redo compare. The length of the walk goes under the title, Ctrl 0 shows the whole picture, the highlighter marks the article's title and route, and the pen writes Friday on the page. The toolbar folds away, Done leaves a thumbnail, which is dragged into the chat and sent with a line of text, and the reply comes back." width="100%">
</p>

## Opening and closing

There are two ways in:

- **Click a thumbnail.** The panel grows out of the thumbnail, with the region it showed already chosen.
- **Press <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd>.** The screen flashes and shrinks into the panel, and you pick the part to keep first, as described below.

There are two ways out:

- **Done**, <kbd>Enter</kbd>, or <kbd>Esc</kbd> settles the result back into the corner as a thumbnail. The edited picture is what gets saved and copied, and clicking that thumbnail again carries on from where you left off.
- **Close**, the button at the top left, deletes the shot. The file goes to the Recycle Bin and the image leaves the clipboard, as with a drop on the rubbish bin.

## Choosing the part to keep

After <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd>, or after choosing **Custom** with no crop of your own yet, the panel waits for a choice:

- **Drag** across the picture to keep a rectangle of it.
- **Click a window.** The window under the pointer is outlined as you move, and a click keeps it, read by itself as on a thumbnail's region bar.
- **Pick a region** from the selector along the top.

<kbd>Esc</kbd> at this point throws the shot away when it came straight from the keys, or goes back to the crop you had when you chose **Custom** again.

## The controls along the top

From left to right:

| Control | What it does |
|---|---|
| **Close** | Deletes the shot, as described above |
| **Reset** | Goes back to the shot as it came: the region it was opened with, no markup, upright. Undo brings your work back |
| **Undo** and **Redo** | Step through every change, crops and turns included |
| **Selector** | The same regions as the thumbnail's bar, with **Custom** first. **Custom** is the crop you drew by hand. Choosing **Scrolling Screenshot** closes the panel into its thumbnail and starts recording |
| **Turn right** and **Turn left** | Turn the picture a quarter turn. Quick presses add up into one smooth motion |
| **Done** | Keeps the result |

## Cropping

Drag the crop frame's corners or edges. Changing the crop by hand makes the region **Custom**.

When a handle is dragged past the edge of the panel, the view zooms out with it, bringing more of the picture within reach. A moment after you let go, the view zooms in again until the crop fills the panel. The picture outside the crop stays visible under a dark layer, so you can see what you are leaving out.

## Marking up

The markup toolbar holds six tools that lay down color, two erasers, a lasso, and a ruler.

| Tool | How it draws |
|---|---|
| **Ink pen** | A slanted nib. Pressure and tilt shape it; with a mouse it thins a little with speed and narrows where a stroke is flicked |
| **Monoline** | One even width from end to end |
| **Highlighter** | A translucent chisel. <kbd>Shift</kbd> with the wheel turns the chisel five degrees a notch |
| **Pencil** | A fine paper grain. The grain is fixed to the picture, so a second pass over a line lands on the same grain |
| **Crayon** | A coarser grain and a ragged edge |
| **Ink brush** | Simulated wet ink. It spreads while the brush is full, pools where the brush rests, is darker at its edges, and breaks into dry streaks as the ink runs out |
| **Eraser** | Rubs out markup pixel by pixel, or with **Object** chosen in its popover, removes whole strokes it touches. A pixel eraser that cuts right across a stroke splits it, so the object eraser then takes only the piece it touches |
| **Lasso** | Draw around marks to select them. Drag the selection to move it, pick a color to recolor it, or press <kbd>Delete</kbd> to remove it |
| **Ruler** | Stays on while another tool draws, and strokes near it run along its edge |

Pressing the chosen tool again opens its popover: five widths and an opacity for the tools that lay down color, and five widths and the kind of eraser for the eraser. Each tool keeps its own width, opacity, and color. Five colors sit beside the tools, and the last swatch opens a grid of more.

With a pen, the eraser end erases, and pressure sizes the eraser. With a mouse, the eraser grows as you sweep faster.

The pointer shows the mark the tool will lay at the current zoom, as a white ring in a soft dark halo, so it reads on light and dark pictures alike.

Each stroke adapts to how light the picture is where it begins. Over a dark background the highlighter lightens the dark toward its color and leaves light text light, so it stays visible on dark themes.

### The ruler

- Drag it to move it.
- Turn the wheel over it to rotate it about the point under the pointer: one degree a notch at an easy pace, up to twelve when spun fast, stopping at every 45 degrees. With <kbd>Shift</kbd>, a tenth of a degree a notch, without stops.
- Drag with the right button to turn it about where you pressed. It settles on every 45 degrees when near, unless <kbd>Shift</kbd> is held.

The ruler has no ends, and its angle reads out beside the pivot to a tenth of a degree. Drag it over the toolbar and let go to put it away.

### Placing the toolbar

Drag the toolbar by its grip, the short line in the middle of the edge its tools point to. When you let go, it moves to the nearest point of a grid over the screen, about 96 pixels apart, or stands along a side if you let go near one. Its tools always point toward the middle of the screen. Along a side, the picture is fitted so the toolbar doesn't cover it; anywhere else, the toolbar floats over the picture.

The fold button tucks the toolbar into a round button in the nearest corner, and pressing that button brings it back where it was. The toolbar's place and every tool's settings are kept for the next time the panel opens.

## Zooming and panning

| With the toolbar open | What happens |
|---|---|
| Wheel, or <kbd>Ctrl</kbd> <kbd>+</kbd> / <kbd>Ctrl</kbd> <kbd>−</kbd> | Zooms the view, up to eight times, without changing the crop |
| Pinch on a touch screen | The same |
| Drag with the middle or right button, or hold <kbd>Space</kbd> and drag | Pans the view |
| Sideways wheel | Pans sideways |
| <kbd>Ctrl</kbd> <kbd>0</kbd> | Fits the picture to the space again |

With the toolbar folded, the crop frame stays put and the picture moves under it, as in a photo app's crop tool. Dragging the picture pans the crop, and the wheel or a pinch zooms it.

## Keys

| Keys | What happens |
|---|---|
| <kbd>Enter</kbd> | Done |
| <kbd>Esc</kbd> | Closes an open popover, cancels a stroke in progress, or clears a selection. With none of those, Done |
| <kbd>Ctrl</kbd> <kbd>Z</kbd> | Undo |
| <kbd>Ctrl</kbd> <kbd>Y</kbd> or <kbd>Ctrl</kbd> <kbd>Shift</kbd> <kbd>Z</kbd> | Redo |
| <kbd>Delete</kbd> or <kbd>Backspace</kbd> | Removes the lasso's selection |

While the panel is open it has every key to itself, including the capture keys. Should it ever stop answering, keys go back to Windows after two seconds.
