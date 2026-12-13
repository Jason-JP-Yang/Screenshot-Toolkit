# Scrolling screenshots

[Wiki](README.md)

When the active window has more content than fits on screen, the region bar offers one more option at the end, **Scrolling Screenshot**. Choose it, scroll the way you normally would, and the thumbnail grows as the page is stitched together.

<p align="center">
  <img src="../../docs/media/demo-scrolling.gif" alt="Win+Shift+Left selects Scrolling Screenshot, Win+Enter starts it, and the page is scrolled while the thumbnail grows. Win+Enter finishes, and the bar turns green: Scrolling Screenshot Saved. The long image then appears beside the one a frame-by-frame stitcher would make, with what differs marked: fixed buttons once instead of repeated, the background rebuilt instead of broken at seams, the carousel whole instead of torn, and the hover effect left out." width="560">
</p>

## Taking one

1. **Start.** Select the option on the thumbnail's bar, then click it again or press <kbd>Win</kbd> <kbd>Enter</kbd>. <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>Enter</kbd> also works, so <kbd>Shift</kbd> can stay down after choosing the region with <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>←</kbd>. Choosing it in the [editing panel](editing.md) closes the panel into the thumbnail and starts straight away.
2. **Scroll.** The bar gathers into a softly pulsing dot beside *Scroll to capture*, which becomes *Recording* once the first scroll picks the area. Use the mouse wheel, the touchpad, the scroll bar, or the keyboard. Whatever you scroll first is what gets captured. The thumbnail grows to about half the height of the screen and then follows along. Scrolling up past where you started adds content above as well.
3. **Finish.** Press <kbd>Win</kbd> <kbd>Enter</kbd>, <kbd>PrtSc</kbd>, or <kbd>Win</kbd> <kbd>Shift</kbd> <kbd>S</kbd>, click the bar, or stop scrolling for five seconds.

You can also end the capture by pressing the thumbnail. It responds at once, so you can drag, swipe, or open it while the long image is still being finished in the background. A drop or the editing panel gets the long image as soon as it is saved.

## What it gets right

Long pages are where scrolling captures usually go wrong: floating buttons repeat every screen, backgrounds break at every seam, moving parts are cut in two, and whatever sat under the pointer ends up in the picture. This is the long image from the demo above, shown at half size.

<table>
  <tr>
    <td width="40%" valign="top"><img src="../../docs/media/scroll-result.png" alt="The stitched article: the site header and share bar once at the top, the page content continuous, the map background unbroken behind it, the photo carousel whole, and the floating Listen and chat buttons once at the bottom." width="100%"></td>
    <td width="60%" valign="top">
      <b>Sticky and floating elements appear once.</b> The site header and the share bar sit at the top of the image, and the floating <i>Listen</i> and chat buttons at the bottom, where they were when scrolling stopped. None of them is repeated down the page.
      <br><br>
      <b>Fixed backgrounds are rebuilt, not smeared.</b> The map behind the article never moved while the page scrolled. It is reconstructed from everywhere it showed between and beside the content, and continues behind the whole image without seams.
      <br><br>
      <b>Moving parts stay whole.</b> The photo carousel kept turning while the page scrolled. Its picture comes from one moment, not from two cut together.
      <br><br>
      <b>See-through bars don't tint the content.</b> Text and photos that passed under the translucent header are taken from where they were seen clearly.
      <br><br>
      <b>Hover effects stay out.</b> The pointer rested over the article the whole time, and the links and cards that passed under it lit up. They are taken from frames where they weren't.
      <br><br>
      <b>Fast or uneven scrolling is fine.</b> Each frame is matched against everything captured so far, so errors don't add up. Frames blurred by motion are replaced once the page settles.
      <br><br>
      <b>Nothing passing over the window gets in.</b> The window is read by itself, so a notification sliding over it stays out, and an area reaching past the edge of the screen is captured whole.
    </td>
  </tr>
</table>

## How it ends

When it ends, the bar shows the result for a moment, then turns back into the region bar with the long image kept as a region of its own.

<p align="center"><img src="../../docs/media/scroll-outcomes.png" alt="Three outcomes: green, Scrolling Screenshot Saved; dark green, Stopped Early, Saved; red, Scrolling Screenshot Failed." width="560"></p>

| Result | Meaning |
|---|---|
| **Saved** | It finished normally. The long image is saved and on the clipboard |
| **Stopped Early, Saved** | It ended before you finished, but had already grown by at least 10%, so what it had is kept |
| **Failed** | There was nothing worth keeping. The thumbnail returns to the region chosen before |

A capture ends early if the window moves or closes, if you turn the wheel outside the window, or if the content stops matching for a moment, for example after a click opens a different page. A video playing inside the page doesn't end it. Each screenshot can hold one scrolling screenshot.

## When the option is offered

Right after a shot, the program checks in the background whether the active window has content out of view. It never scrolls or clicks anything to find out, so nothing on screen reacts. It relies only on what the app reports through UI Automation:

- A control reports that it shows only part of its content. This covers native lists and documents, and in browsers and apps built on them, any element that scrolls.
- Items in a container run past the edge that clips them, or a list reports more items than it has drawn.
- A text document, such as a terminal or a code editor, reports text out of view.

The candidate also has to be what is actually visible at that spot. A page behind a dialog, behind a fullscreen video, or under another window doesn't count. Games, videos, short pages, and dialogs that already fit get no scrolling option. Scroll bars play no part in the decision.

The option stays while the window still shows what the shot did. After a click, a scroll, or a key press anywhere but on the thumbnail or its region bar, the window is compared with the shot a few times a second. Scrolling within reach of it, typing, or a part changing by itself, such as a playing video, keeps the option. Content replaced across nearly all of what scrolls, as when a link opens another page, takes it away, and so does the window moving or changing size.

For how detection and stitching work inside, see [How scrolling screenshots work](scrolling-internals.md).
