# Taking screenshots

[Wiki](README.md)

## Capturing

| Keys | What happens |
|---|---|
| <kbd>PrtSc</kbd> | Captures the monitor the pointer is on, saves it, copies it, and shows a thumbnail in the corner |
| <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd> | Captures the same way, then opens the shot in the [editing panel](editing.md) so you can pick the part to keep |
| <kbd>Alt</kbd> <kbd>PrtSc</kbd> and <kbd>Win</kbd> <kbd>PrtSc</kbd> | Left to Windows, as before |

The capture is taken the instant the key goes down. Nothing on screen freezes, dims, or waits for you, so you can scroll, type, or switch windows straight away. A short flash marks the shot, and about 50 ms after the press its thumbnail is in the bottom-left corner. By the time it lands, the PNG is saved and the image is on your clipboard.

Screenshots are saved as lossless PNGs in `Pictures\Screenshots`, with names like `Screenshot 2026-11-22 102412.png`. The folder can be changed in [settings.ini](settings.md).

Each press makes a new screenshot, so you can press again as soon as something changes. New thumbnails go on top of the ones still in the corner, each saved separately and each leaving on its own timer. The thumbnails themselves never appear in the next shot.

<p align="center">
  <img src="../../docs/media/demo-capture.gif" alt="PrintScreen captures the screen while a teammate keeps typing in the chat. Win+Shift+Right twice narrows the shot to the browser window, and the thumbnail is dragged into the chat, where it arrives as an image." width="100%">
</p>

## Choosing the region

The bar above the front thumbnail lists the regions the shot can be cropped to, from largest to smallest:

1. the **whole screen**,
2. the screen **without the taskbar**,
3. the **active window**,
4. each **window of a Snap layout**,
5. a **scrolling screenshot**, when the active window has more to scroll through. See [Scrolling screenshots](scrolling-screenshots.md).

Each icon is a small picture of the screen with that region filled in, drawn from where the windows really were, so two windows side by side are easy to tell apart. The chosen one shows its name beside the icon.

| Keys | What happens |
|---|---|
| <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>←</kbd> / <kbd>→</kbd> | Moves to the previous or next region, wrapping around at the ends |
| <kbd>Win</kbd> <kbd>Shift</kbd> with the mouse's side buttons | The same, with the back and forward buttons |
| Click an icon | Chooses that region |

These keys only do this while a thumbnail with more than one region is on screen. The rest of the time Windows handles them as usual.

Choosing a region updates the thumbnail, the saved file, and the clipboard together, and gives the thumbnail its full three seconds again. Regions that cover the same area are listed once. When only one is left, as with a fullscreen game, the bar doesn't appear at all.

A window region holds that window alone, read by itself a moment after the shot. A notification or the taskbar lying over it stays out, any part reaching past the edge of the screen is included, and rounded corners show what the screen showed there.

For any other part of the screen, open the shot in the [editing panel](editing.md) and crop it there.

## After the shot

| Gesture | What happens |
|---|---|
| **Hover** | The thumbnail stays for as long as the pointer is on it |
| **Click** | Opens the shot in the [editing panel](editing.md), growing out of the thumbnail |
| **Drag** into an app | Drops the PNG file there. A cobalt **+** appears when the window under the pointer will accept it. Let go anywhere else and the thumbnail flies back. Thumbnails don't time out while you drag |
| **Right-click** or <kbd>Esc</kbd> while dragging or swiping | Cancels it, and the thumbnail goes back. The app underneath never sees the click or the key |
| **Drop on the rubbish bin** | A red bin rises at the bottom of the screen during every drag. Releasing over it removes the image from the clipboard and moves the file to the Recycle Bin. Drag back out before releasing to keep it |
| **Swipe left** | Dismisses the thumbnail early. The file stays in your screenshots folder |

Left alone, a thumbnail slides away after three seconds. After a drop or a deletion, the thumbnails still in the corner get two more seconds.

<p align="center">
  <img src="../../docs/media/demo-bin.gif" alt="Three screenshots taken while reading stack up in the corner. The front one is dragged onto the rubbish bin, which opens its lid toward it and draws it in. The next is swiped away, and the last slides out on its own." width="100%">
</p>
