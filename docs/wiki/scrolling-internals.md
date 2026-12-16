# How scrolling screenshots work

[Wiki](README.md)

A scrolling screenshot passes through four stages, each in its own file under `src/scroll/`: detection decides whether to offer one, the guard decides whether the offer still stands, the recorder reads the window while it scrolls, and the tracker and stitcher turn those readings into one long image. The tunable numbers for all of them are in [`include/sstk/config/core.h`](../../include/sstk/config/core.h).

```mermaid
flowchart LR
    SHOT["Screenshot"] --> DET["Detection<br/>scrollable"]
    DET --> OFFER["Option on the bar"]
    OFFER --> GUARD["Guard<br/>guard"]
    OFFER --> REC["Recorder<br/>recorder"]
    REC --> TRK["Tracker<br/>tracker"]
    TRK --> STI["Stitcher<br/>stitcher"]
    STI --> LONG["Long image<br/>longimage"]
```

## Detection

`ScrollDetector` runs on its own thread after the thumbnail is on screen. It never scrolls, clicks, or sends input to the app. It only reads what the app reports through UI Automation, and it reads the **raw view** rather than the default control view, because the control view leaves out the plain `overflow: auto` boxes that most web pages scroll in. In the raw view, Chromium reports every real scroller with its true rectangle and view percentage.

Four kinds of report count:

- A scroller showing less than `kScrollMaxViewPercent` of its content.
- Content stacked past the edge of the box that clips it, by at least `kScrollHiddenMinHeight`. This catches lists driven by script that report no scroll pattern.
- A list whose reported size exceeds what it has rendered by more than `kScrollHiddenSetItems` items.
- A text document, such as a terminal, with hidden text covering at least `kScrollTextMinShare` of the window.

An app that describes none of its content is taken at its windows' word instead, when a window says it scrolls further than it shows. A window that reports none of this, such as a game, gets no offer. Drawn content that nobody describes is never enough on its own, because that is exactly what games look like.

Each candidate must also be what the screen really shows at that spot. It is checked with `WindowFromPoint` and UI Automation's `ElementFromPoint`, walking up from the element found to the candidate. A page behind a dialog, an overlay, or a fullscreen video fails this check. Inside a window that covers its monitor, something as large as the whole area counts as covering the content.

Only areas that overflow vertically are hints. A code block or table that scrolls sideways must never win as the smallest hint and shrink the area. A hinted area is kept whole, as wide as the app lays it out, less a scroll bar at its edge.

Some apps only build their accessibility tree once asked, so the detector asks again after the delays in `kScrollDetectRetryMs`, and posts what it finds whenever it learns more.

Scroll bars play no part in any of this.

## The offer guard

Once something reaches the app after the shot, such as a click, a scroll, or a key press anywhere but on the thumbnail or its bar, `OfferGuard` compares the app with the shot's own pixels every `kScrollGuardSeconds`, on its own thread. The app keeps its offer while it shows the shot as it was, scrolled within reach of it, or changed only in parts, as by typing or a playing video. Content replaced across `kScrollReplacedShare` or more of what scrolls, as when a link opens another page, withdraws the offer, and so does the window moving or changing size.

## Recording

`ScrollRecorder` owns a thread for the length of the capture. It reads the window by itself through Windows Graphics Capture, falling back to the screen where the window can't be read, so a notification passing over the window stays out and an area reaching past the screen is captured whole.

It samples every `kScrollRestingMs` while the content rests and every `kScrollActiveMs` while it moves, and faster still while a reading can't be lined up. A view must have moved at least `kScrollMinStep` rows, or stopped short of that, before it is read, so slow and fast scrolls read alike.

What really moves decides which area is being scrolled, with the pointer settling it when several could be. The area the app reported is used whole. Without a report, the display's own divisions around everything seen to move bound it. Whatever the window shows right above and below the area, across the same columns, goes on the two ends of the image as it is.

The heavy loops are shared with worker threads that exist only while a capture runs (`base/workers`), each taking rows or columns of its own.

## Tracking

`Tracker` finds how far content moved between two readings. Whole-row matching was tried first and failed: a single fixed element in a row, such as a sticky sidebar, kills the match for the whole row. The tracker instead works only with pixels that changed, so whatever holds still, a background or a bar, can't pull the answer toward "nothing moved".

1. Rows are hashed in 32-pixel pieces. Pieces of changed rows are looked up among the earlier reading's rows, and each one found votes for a shift.
2. The best candidates are verified pixel by pixel. A shift counts when it explains nearly everything that changed, clearly better than any other.
3. Something that changes by itself, like a video, need not be explained: a shift also counts when whole 32×32 blocks of the view follow it exactly, whatever the rest does.
4. Rows in a band around the pointer (`kScrollPointerBand`) have no say, since hover effects change them.

Each reading is placed against everything captured so far, not just the previous reading, so small errors never add up.

## Stitching

`Stitcher` builds the long image a row at a time without ever holding it as one bitmap. Every pixel of a reading is compared with the reading before it, which the tracker has placed a known number of rows away:

- a pixel that shows what scrolled to it is **content**,
- one that holds still although something else scrolled to it shows something **still** in the view,
- one that does neither **changed by itself**.

Over the capture, each pixel of the view settles into one of three layers.

**Content.** The image shows it as it last looked when seen to scroll, or else as most clear sights of it showed it. Pixels keep a running majority vote, so a first sight under a see-through bar loses to later clear ones. A see-through bar makes two tinted readings appear to follow the scroll, so viewport pixels that keep dissenting from a settled majority are treated as an overlay. Readings at rest never vote, and readings near the pointer or outside the range that followed the scroll only fill gaps. Blur is judged on sharp edges only, so a hover tint over a plain area doesn't count as blur, and frames blurred in motion are retaken once the page rests.

**A fixed background** behind the content, such as a chat's wallpaper or a page's pattern. It is found where content was seen to pass in front of it, and rebuilt from wherever it showed between and beside the content. It repeats down the image one band of the view at a time, top-aligned at the top end and bottom-aligned at the bottom end, so it meets each end's screen exactly. When the background changes as a whole, later bands show it as it then was. A plain background just keeps its color, and nothing in the image is ever left black.

**Something fixed in front** of the content, such as a header, a bar to type in, a sidebar, or a floating button. It shows once, whole, as the screen at its end showed it: what reaches the bottom of the view without reaching its top belongs at the bottom end, and everything else at the top end. Fixed things are found by hiding content, by tinting it, or by standing out from a plain column or from the fixed background's palette. Ones closer together than `kScrollClusterGap` are treated as one cluster.

Within a view of each end, the image is that end's screen as it was, less what belongs at the other end. Content that changes by itself is taken whole from the last reading that shows all of it. A scroll bar runs down the whole image as its plain track, with its arrows at the ends; its thumb, which only said where the view was, is left out.

## Memory

- Readings are shared, not copied. The screens at the two ends are the readings they were, until something changes them in place.
- Rows within a view of either end are held until the capture finishes, packed 32 rows to a block once rows stop coming to it. All other rows are handed on as they leave the view.
- `RowPlane` reserves address space for the whole height up front and commits pages only where rows are written.
- The finished `LongImage` is kept in strips of 128 rows, each row stored as the difference from the row above and then compressed. A scrolling screenshot of any length takes the memory of a small part of its pixels, and readers unpack a few rows at a time.
- Only the thumbnail rows that changed are drawn again, and held rows near the ends are redrawn only when something they come from has changed.

The longest image is capped by `kScrollMaxHeight` and `kScrollMaxPixels`.

## Ending

The recorder finishes after `kScrollIdleSeconds` without scrolling, or when asked. It ends early when the window moves or closes, when the wheel turns outside the window, or when content can't be lined up for `kScrollMismatchSeconds` (longer while a wheel is still turning). An early end keeps the image if it had grown by at least `kScrollPartialShare` of a view.
