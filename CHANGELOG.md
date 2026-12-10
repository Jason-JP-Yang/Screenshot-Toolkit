# Changelog

Built programs are kept per version in the local `release/` folder, created by `scripts\release.cmd`. Each version is also tagged in git as `vMajor.Minor.Patch`.

## Unreleased

### Added

- An AI eraser in the markup toolbar, after the eraser: a stylus with a faceted crystal point and a ring of light, which glows and breathes while it is chosen. It paints round sweeps, in five widths, over what to clear, inside the crop and past it, where the light shows dimmed with the picture and is erased as well. What is painted holds a veil of vivid, slowly flowing light in cyan, blue, indigo, and violet, its bands and fine threads running through it, with dust and motes drifting up and now and then a spark, inside a crisp edge whose hue runs round it and along which a sheen travels, with only a slight glow past it. The hues stay pure: over a light picture more of them is laid, and over a dark one light is added too, so it reads clearly on either. Each new sweep flares and settles, its flare fading out softly across its own edge, so sweeps that overlap light as one shape with no seam. Once something is painted, an **Erase** button stands beside the toolbar. Pressed, it sends the painted part with some of the picture around it to the OSOR-FLUX model; while it works, the button reads **Erasing**, and the flowing light grows richer as the erase goes on, from the edge inward along its own drifting shapes, its bands and threads brighter and fuller and its motes thicker, with nothing marking how far it has come. Done, the same light grows full over 0.45 seconds and holds for 0.3, and the button reads **Erasing** until then. Then, from that very light, over 1.25 seconds, a front opens within what is painted and spreads out with its shape, reaching every edge at once and never cutting across it, a little uneven and grainy so that it crumbles as it goes. Ahead of it the light flows on unchanged, gathering a little just before the front; where it passes, the light breaks into fine glittering particles of its own colors, about one to every 2.6 pixels on screen of what was painted, which drift out a little the way the front goes, float up and swirl, and twinkle as they fade. Past the painted edge the front fades on out through whatever else the erase changes, the stronger changes first and the faintest last. Behind the front the erased picture comes through, drawn in the light's layer over the picture as it still is, exactly as it will be laid in, and leaving any markup over it showing. Once the particles are gone and nothing moves, the erased picture is laid into the picture itself and the layer's copy fades from over it in 0.25 seconds, so nothing changes at any step but by the front. The particles show over light pictures as well as dark ones.
- The light is drawn by the graphics card, in a layer that moves with the picture. While the view zooms or pans, the layer is laid again whenever the view outgrows it, for where the view will be a moment later, so its edge stays sharp and whatever comes into sight is lit at once; at rest it is laid once more, exactly on the screen's pixels. A layer laid anew goes on screen only once the graphics card has finished drawing it, so the light never blinks out. Its distances are kept exact at the edge, and made again finer for a view that comes close, so the edge stays smooth however far it is zoomed. Its graphics device is made on a thread of its own, and painting never waits for it.
- Only the screenshot is erased: the markup stays on top and can still be edited and rubbed out, and undo, redo, and reset take an erase back like any other change. While the AI eraser is chosen and has painted something, they act on its sweeps instead. Choosing another tool, folding the toolbar, or Escape lets go of what is painted.
- The model runs in a process of its own, on the graphics card through Vulkan where there is one and on the processor otherwise, streaming its 12 GB of weights from disk through 3 GB of memory. It loads as soon as the AI eraser starts painting: the graphics card is set up, the model's head goes onto it, and the first blocks of weights are read and uploaded while the hand paints. Loading and waiting, it runs below normal priority on the processor, and on the graphics card its work always comes after the editing panel's and the screen's, so painting and the light stay smooth; while an erase runs on the graphics card, its processor work goes at the usual pace. After an erase, the next one's weights start coming in 3.5 seconds later, or at once if another erase is asked for first, so the graphics card is free while the result is shown. It stays loaded between erases, and is let go a minute after another tool is chosen, unless the AI eraser is chosen again first, or when the editing panel closes. On an RTX 4060 Laptop GPU a 634 by 959 picture takes about 5 seconds from **Erase** to the result, against 6 for OSOR's own program, with the same result. Its runtime, ggml with its Vulkan and CPU backends, goes in `ggml\` beside the program and its weights in `models\`; Setup links the weights there, or, on another drive, records where they are as `EraseModel` in the settings. The AI eraser shows only where both are present.
- Settings. The About window's second button is **Settings**, and pressed, the window opens into it in one motion: it grows from where it is to a window centered on its screen, about two thirds of the work area wide and three quarters high, no smaller than 860 by 600 and no wider than 1.7 times its height, while the icon, the title, and the version line shrink into the top-left corner, the icon beside the title and the version under it. The About window's lines and buttons fade and draw in a little toward the middle as the window grows, and the sections and the page rise into place, one after another. Its outline, rounded corners, ring, and shadow are the window's own all the way, drawn on a layer of their own that stays on screen while the window itself steps aside to take its new place and size, and once it is still, the heading is drawn sharp at its new size. With animation turned off in Windows, it opens straight into Settings.
- Settings has its sections down the left, each with its own line icon, the chosen one on a soft-cornered highlight that slides from one to the next, and the chosen section's page on the right: its name in the title's serif, at the title's size and on the title's baseline, in line with the left edge of the cards below it, and its rows on cards parted by hairlines. The icon's tile lines up with the sections' left edge, and the first section starts level with the first card. Rows are compact, 44 pixels tall, and each is set with a switch, a choice, or buttons, with rows that belong together on one card. Anything with more than two ways to go is a choice, so each key's whole behavior is one row. Up and Down, Page Up and Page Down, Home, and End move between sections. The pages change with a short fade as the new one rises into place. Between General and Updates the sections follow a screenshot from being taken to being saved and erased in.
  - **General**: Appearance, System, Light, or Dark, for the About and Settings window and the editing panel, which until now always followed Windows; whether Screenshot Toolkit is running, with Quit or Quick Restart beside it; and Reset all settings, which asks for a second press on a red **Confirm** before it takes back every choice made here but whether updates install by themselves.
  - **Capture**: what PrintScreen and what Win+Shift+S each do, **Quick** for a screenshot as a thumbnail, **Editor** to open it straight in the editor, or **Off** to give the key back to Windows at once; how brightly the screen flashes, **Off**, **Soft**, **Normal**, or **Bright**; whether screenshots show the pointer, drawn where it was in the whole screen and in windows read by themselves; whether they show Screenshot Toolkit's own thumbnails, which takes hold at once for thumbnails already on screen too; and whether the region bar and the editor offer No Taskbar.
  - **Thumbnails**: their size, **Small**, **Medium**, or **Large**, a fifth smaller or a quarter larger than before, the region bar moving with them; how long one stays, 1, 2, 3, 5, or 10 seconds; and whether a click opens it in the editor or opens the saved file in the Windows viewer, a scrolling screenshot still being made included once it is done.
  - **Scrolling Screenshots**, with a page and a downward arrow for its icon: whether the region bar and the editor offer one; how long it waits for the first scroll, 5, 8, or 15 seconds; how long without scrolling finishes it, 3, 5, or 8 seconds; and how tall it may grow, 10,000, 20,000, or 30,000 pixels. Each takes hold from the next scrolling screenshot.
  - **Files**: where screenshots are saved, with **Open**, **Change**, and, once another folder is chosen, **Default**; whether they are saved as **PNG** or **JPEG**, at quality 92 with color kept as sharp as the rest so that text stays clean; how they are named, each option showing the name a screenshot taken now would get, as `Screenshot 2026-12-10 134119`, `2026-12-10 134119`, or `20261210_134119`; whether each screenshot also goes on the clipboard; and whether the rubbish bin sends screenshots to the Recycle Bin or deletes them for good. A screenshot saved again after an edit keeps the format and name it was first saved with, and editing one saved as a JPEG still starts from the lossless picture, not from the file.
  - A time or height set by hand in `settings.ini` shows as an option of its own while it is the one chosen.
  - **AI Eraser**, where it is built in: whether it runs on the graphics card or the processor, and where its model is, with **Open**, **Change**, and **Default**.
  - **Updates**: the version or the last check's outcome with **Check for Updates**, which folds into its progress bar there as it does in the About window, and whether updates install by themselves.
- Switches are rectangles with soft corners, and their knob, cornered to match, slides across with a stretch, which widens while held. Choices and buttons are soft-cornered rectangles 28 pixels tall. Choices slide their highlight from one option to the next, turning each label over as it passes, as the region bar's does. Every button in Settings, Check for Updates and Quit or Quick Restart included, is one width, the width its longest label needs. Sections, choices, and buttons lighten under the pointer.
- Every choice in Settings is saved the moment it is made and taken up at once by Screenshot Toolkit if it is running, with no restart. Choices are kept for each user in `%LOCALAPPDATA%\Screenshot Toolkit\settings.ini`, which takes the place of the same lines in `%ProgramData%\Screenshot Toolkit\settings.ini`, so they need no administrator rights. Install updates automatically is everyone's, so the service writes it. Neither file is touched by an update or by Setup run again, and a setting a file leaves out keeps its default, so settings added later need nothing done to either. Uninstall removes the user's own file along with everyone's.
- `settings.ini` has sixteen new settings, all as before by default: `Theme`, `PrintScreen`, `WinShiftS`, `CaptureFlash`, `CapturePointer`, `OfferNoTaskbar`, `ThumbnailSize`, `ThumbnailClick`, `OfferScrolling`, `ScrollStartSeconds`, `ScrollIdleSeconds`, `ScrollMaxHeight`, `FileFormat`, `FileName`, `CopyToClipboard`, and `EraseOnProcessor`. A choice is written as a word, such as `PrintScreen=Quick` or `FileFormat=JPEG`, and the file Setup writes lists each one's words. The scrolling screenshot's times are held to 1 to 60 seconds, and `ScrollMaxHeight` to 2,000 to 30,000 pixels.

### Changed

- The setup and About window draws its own frame: no title bar, a close button drawn as Windows draws its own, red under the pointer, and on Windows 11 the rounded corners and a ring in the window's own colors. The About window is carried by anything but its buttons, and Settings by the band along its top.
- The setup and About window's buttons are rectangles with soft corners instead of pills, and the window is more compact: 320 pixels wide instead of 380, with a smaller icon and title, closer lines, and lower buttons, so it is about a quarter shorter. The keyboard's focus ring follows the buttons' corners.
- Quit and Quick Restart moved from the About window to General in Settings.
- Screenshot Toolkit has a brand color, cobalt (#2342FF), used in only three places so that the rest stays graphite and porcelain. The main button of the setup and About windows, Quick Install or Check for Updates, is cobalt with white text, and so is the progress bar it turns into. The editor's Done button is cobalt with a white tick. The + badge that shows a drop will land is cobalt instead of the lighter system blue, so the interface has one blue. In the dark theme, the buttons use a lighter cobalt (#3D5AFF). The icon, the region bar's chosen option, the editor's other controls, the chosen width, the crop frame, the markup colors, and the deep red of the rubbish bin and Uninstall are unchanged.

## 1.1.0

### Added

- Dragged over the markup toolbar or its folded button, the ruler goes faint, and let go there it is put away as its button would.
- With the highlighter chosen, Shift and the wheel turn its chisel, five degrees a notch, and the pointer shows it turning. For any other tool they do nothing.
- The ink brush soaks in where it rests. After 0.3 seconds held still, the longer it stays, the wider and farther it bleeds, the darker its bleed, and the deeper its middle, past the ink color itself. It shows live while the brush is held, and moving on leaves the soaked ink behind for a little way.
- A pixel eraser stroke that rubs out a stroke's whole width, alone or with erasers before it, cuts the stroke into a piece on each side, and the object eraser then takes only the piece it touches. An eraser that only nibbles an edge leaves the stroke whole, and nothing on screen changes when the pieces are made.
- With a pen, the eraser's pressure sizes it, from 40% of its set size at the lightest touch. With a mouse it is its set size at an ordinary pace, exactly as its preview shows, and grows smoothly as the mouse sweeps faster: from 250 pixels a second on screen to twice its size at 1600, over about 0.15 seconds as the sweep picks up and 0.45 seconds back. Once grown, it keeps half of its largest growth for the rest of the stroke. The pointer's preview grows and shrinks with it, eases back while the mouse is held still, and returns to the set size once the stroke is let go. The object eraser keeps its set size.
- With the object eraser chosen, the eraser in the markup toolbar shows a cross on its barrel, where the other tools show their opacity.

### Changed

- The ruler has no ends: it crosses every edge of the screen wherever it goes, and its marks never jump. It comes out level, at 0 degrees, across the middle of the space, instead of at 45 degrees.
- The ruler turns about the place on its middle line under the pointer, marked by a small ring while it turns, instead of about its center. The wheel turns it a degree a notch at an easy pace and up to twelve when spun fast, gliding there rather than jumping, and stops at every 45 degrees on the way; with Shift, a tenth of a degree a notch and no stops. Dragged round with the right button, it turns about where it was pressed, finer the farther out the pointer goes, and settles on every 45 degrees near enough unless Shift is held. It comes to rest on a whole degree, or a tenth with Shift.
- The ruler's angle reads out beside its pivot to a tenth of a degree, and stays on the screen.
- With a mouse, the ink pen and the brush narrow at an end only where the stroke was flicked: moving fast, with no rest before moving off or after stopping. A short pause keeps the end full. The first mark waits for the mouse to move, so a stroke starts as wide as it goes instead of as a full-width dot.
- With a mouse, the ink pen thins more gently, by the hand's own speed on screen, to no less than 74% of its width. The pen's and the brush's widths follow the speed gradually along the stroke, over about 28 pixels, and a rest no longer counts as slow movement, so a quick moment between the mouse's reports shows no bump and a pause no swelling.
- Shift and the wheel no longer pan the picture sideways; a sideways wheel still does.
- The markup toolbar is carried only by its grip, a short line in the middle of the edge its tools point to, and a press anywhere else on it no longer moves it. Pressed, the grip stretches and thickens on a springy bounce and the toolbar rises a little about it, then follows the pointer, with nothing marking where it will land. The toolbar is 8 pixels deeper to make room for the grip.
- Let go, the toolbar settles on the nearest place of an even grid over the screen, about 96 pixels apart, which includes every edge and the very middle, so it rests anywhere rather than only along the edges. Let go with the pointer near a side, it stands along that side. Its tools point toward the middle of the screen. Against an edge the picture is fitted clear of it; anywhere else it floats over the picture.
- Folded, the toolbar goes into whichever of the four corners is nearest to it, the top ones just below the controls. The round button stays in its corner: it no longer drags, and letting go over it unfolds the toolbar back where it was.
- New icons for reset, turn left, and turn right. Reset is a ring open at the left that turns anticlockwise into a solid head. The turn buttons show a rounded square with an arrow curving round its upper corner into a solid head leaning down, anticlockwise for left and mirrored for right.

### Fixed

- The pointer showed a tool's nominal width and stopped growing at 124 pixels, so zoomed in it fell well short of the mark. It now shows the mark the tool lays where a mouse sets it down, following every change of zoom: the share of the width a mouse presses, the highlighter's chisel as turned and with the picture, with its corners in full, and the crayon's ragged edge. The ink pen's shows round. It is a white ring in a soft dark halo with a dot at its center, so it reads on light and dark pictures alike. Past 256 pixels across, the ring is drawn over the picture and follows the pointer, which becomes the dot alone.
- The highlighter vanished on dark pictures, and translucent ink there turned muddy. A stroke now looks at the picture where it begins: over a dark ground the highlighter lifts the dark toward its color, leaving light text light, translucent ink mixes as light does and keeps its color bright, and a soaked brush goes denser rather than darker. Over a light ground every tool is as before.
- The picture past the crop dimmed unevenly, in blocks around markup, and looked washed out in the light theme. It now shows in full under one black layer: 50% in the light theme, 66% in the dark.
- The highlighter's edges came out in fine steps. Each mark is now its chisel swept on to the next, so the edges are as smooth as the stroke's path.
- Clicking fast or drawing in the editing panel fell behind the hand. Each frame was queued ahead of the mouse and the pen, so while the markup kept frames busy, clicks waited and were still being carried out after the hand had stopped. Frames now wait for any input already queued. The thread that paces them stays ready between strokes instead of being started and stopped for each one, and a stroke sends the screen its points once a frame rather than at every movement of the mouse.
- Turning the picture again before the last turn had finished snapped it back and started over. A turn now carries on from wherever the picture is and however fast it is moving, about the same point, so quick presses add up into one smooth motion: two in a row turn it half way round. Undo, redo, and reset turn it the same way. Pressed faster than it can follow, the picture never has more than one whole turn still to go: the whole turns beyond that are dropped, and it slows as much as it must to stop in its new way up rather than spin on after the last press.
- Every turn made the picture vanish for a moment, leaving the crop filled with the frame's color, before it came back. The picture is laid in its new way up at once and turned back to where it was by springs, which were timed from the next frame as estimated. Once the screen sped up for the motion, that frame came sooner, and in it the springs had not yet set off, so the picture lay off the crop in its new way up. The springs now start at the moment of the press, and the first frame already shows the picture where it was.
- Switching regions or turning the picture made it flash white. At rest the picture shows sharpened for its size, and any change of view dropped the sharpened picture at once for the picture as taken, shrunk without smoothing, which lost the dark of fine lines and text, until a sharpened one came back. The sharpened picture now lies on the picture itself and moves, grows, and turns with it, and the one made for the new view comes in over it once the view is still. It also covers the picture past the crop, under the same darkening.
- Switching to a region taken from another picture, such as a window read by itself, made the whole picture flash. The darkening past the crop jumped to the new picture's bounds at once, so the old picture around it showed undimmed while it faded, and both pictures faded at the same time, letting what lay behind show through them. Each picture now carries its own darkening and fades with it, and the new one comes in over the old, which stays whole beneath until covered.
- The editing panel's controls stood out from the picture differently: the markup toolbar and its folded button cast a wide, faint shadow, and the buttons along the top none at all. They now all cast the selector's shadow and carry its hairline edge, which in the light theme is a little fainter on the toolbar and its popovers than before.

## 1.0.0

The first production release.

### Added

- An editing panel, over the whole monitor and above everything else, with the other monitors dimmed and nothing under it reachable while it is open. It follows the Windows light or dark app theme.
- Clicking a thumbnail opens it in the panel, growing out of the thumbnail. **Done** settles the result back into the deck, where it is saved and copied; the close button pulls the shot into the rubbish bin.
- Along the top: close, then reset, undo, and redo; the region selector, with **Custom** first; turn right, turn left, and **Done**. Choosing **Scrolling Screenshot** closes the panel into its thumbnail and starts recording.
- Cropping by the frame's corners and edges. Dragged past the picture's edge, the picture shrinks to bring more of it within reach, in step with the handle, and the crop settles to fill the space a moment after it is let go. Changing the crop by hand makes the region **Custom**.
- A markup toolbar with an ink pen, a monoline pen, a highlighter, a pencil, a crayon, and an ink brush, each with five widths, an opacity, five colors, and a grid of more; a pixel and an object eraser; a lasso that moves and recolors marks; and a ruler that strokes run along. A pen's pressure and tilt shape the marks; with a mouse, the ink pen and the brush thin with speed. Pencil and crayon take a paper grain fixed to the picture, and the ink brush bleeds when full, dries darker at its edges, and breaks into dry streaks as it runs out.
- The toolbar folds into a round button in the nearer bottom corner, and can be dragged to rest along the bottom or the top, at the left, middle, or right, or standing along either side. The picture is fitted clear of it, and the place is kept for next time.
- With the toolbar open, the wheel and Ctrl+Plus or Ctrl+Minus zoom the picture, up to eight times, without changing the crop.

### Changed

- Win+Shift+S opens the editing panel: the screen flashes, shrinks into the panel, and a region is chosen by dragging, by clicking a window, or with the selector. PrintScreen captures straight to a thumbnail as before.
- Builds are named `vX.Y.Z[-dev]-<commit>`, without `-beta`. Each version is published as a full release, the newest marked as the latest; dev builds of main stay pre-releases.

## 0.3.1

### Changed

- A window region, and the scrolling option before it starts, hold the window alone: it is read by itself a moment after the shot, through Windows Graphics Capture without its border, or where Windows would draw one, by the window rendering itself. A notification or the taskbar over it stays out, and a part past the edge of the screen is included. Rounded corners show what the screen showed there. The picture is packed as a long image is, and saved and copied as it is.
- A scrolling screenshot reads the window by itself too, so a notification passing over it stays out, and an area reaching past the edge of the screen is captured whole. Where the window can't be read, the screen is, as before.
- The scrolling option stands only while the app still shows what the shot did. Once a click, a scroll, or a key press has reached anything but the thumbnail or its region bar, the app is compared with the shot four times a second, on a thread of its own: as it was, scrolled within reach, or changed in parts, as by typing or a playing video, it keeps the option. Replaced across nearly all of what scrolls, as by another page, it loses it, and so it does by moving or changing size.
- Esc or a right-click while swiping or pressing a thumbnail calls it off, as during a drag, and the thumbnail goes back.
- Switching to or from a region that reaches past the screen, a window read by itself or a scrolling screenshot, shows no white space and fades nothing in from nowhere. The switch stays one straight move on one spring, with no zooming back and forth and an even pace. A copy of the picture beneath the screen's own shows what lies past the edge at full strength as the move slides over it, and a corner no picture covers shows the colors around it carried across and blurred.

### Fixed

- A video played fullscreen in a browser was offered a scrolling screenshot, because the page under it scrolls. In a window covering its monitor, something inside the area as large as all of it now counts as covering the content.

## 0.3.0

### Added

- An icon: three viewfinder corners on a graphite tile, the fourth a screenshot landing there. It is drawn in code and fitted to whole pixels at each size from 16 to 256, then baked into the program at build time.
- A setup window in the style of an About box: the icon, "Screenshot *Toolkit*" in Sitka, the version, the build's time in UTC, and one wide **Quick Install** button. It follows the Windows light or dark app theme, title bar included, and the button folds into a progress bar that reports each step, then unfolds into **Done** with the version installed. Each step stays up for at least 0.65 seconds, so a fast install still reads as one.
- Installing, after one administrator prompt, copies the program to Program Files, writes `%ProgramData%\Screenshot Toolkit\settings.ini` if there is none, adds an entry in Settings > Apps and a Start menu shortcut for everyone without a desktop icon, and registers the Screenshot Toolkit service. Earlier versions' logon tasks and their folder go.
- The service starts the program with UI Access in every signed-in session. The program comes back within a second if it is ended or crashes, more slowly if it keeps failing at once, and Windows restarts the service should it fail.
- Uninstall in Settings > Apps opens the same window with a deep red **Uninstall** button. It removes the service, the program, its settings, its entries, and what earlier versions left, and the copy that runs it deletes itself afterward. Screenshots stay.
- Opened from Start, the program shows its About window, with **Check for Updates** and **Quit**, which reads **Quick Restart** while the program is not running. A quit lasts until Quick Restart or the next sign-in. The About and uninstall windows run from a copy in `%TEMP%` that deletes itself, so they never hold the installed file.
- Automatic updates from the GitHub releases, dev builds included. The service looks at each start and every 12 hours, an hour after a failed check, or at once from Check for Updates. A release is newer when its build number, the count of commits on main, is higher. The download runs in the background through the user's proxy, and is kept only once its size and SHA-256 match. It goes in, without an administrator prompt, when nothing is on screen and the keyboard and mouse have been still for a minute: the new copy starts before the old one lets go, the installed file is replaced in one rename, and the download is deleted. The About window shows an update under way and hides its second button meanwhile. `AutoUpdate=0` in settings.ini turns the automatic checks off.
- `settings.ini` changes the gallery folder, the dwell time, whether shots show the thumbnails, and whether deleting goes to the Recycle Bin, without a rebuild.
- Every build is named `vX.Y.Z[-dev]-<commit>-beta`, with `dev` unless it was built from the commit tagged for its version.
- GitHub Actions builds, signs, and publishes releases, all as pre-releases, keeping compiled objects between runs with ccache. Each push to main publishes its newest commit as the one dev build, and each version tag is published with its section of this changelog and a link comparing it with the version before. Builds are signed with a self-signed certificate and timestamped.
- The project is licensed under the Apache License 2.0.

### Changed

- With no arguments the program opens its window. The program itself now runs with `--run`.
- `--install` and `--uninstall` open the window, and take `--quiet` to run without it.

### Fixed

- With Microsoft Defender's Controlled folder access turned on, screenshots couldn't be saved to Pictures, and Defender reported the program as blocked. Installing and every update now add the installed program to the apps allowed through it, and uninstalling takes it off the list.

## 0.2.0

### Added

- Scrolling screenshots. When the top app has content out of view, nested areas included, the selector offers a scrolling option. It is found in the background without touching any window, from what the app itself reports in UI Automation's raw view, where plain boxes in browsers count too: scrollers that show only part of their content, content stacked past the edge of the box that clips it, lists longer than what they render, and text documents such as terminals with text out of view. Each must be what the screen really shows at that place, so a page under a dialog, an overlay, or a fullscreen video does not count. A window that reports none of this, such as a game, gets no scrolling option, and neither does a short page or a dialog that fits. Scroll bars play no part.
- Its icon is the area it scrolls, drawn like the other options, with a chevron pointing down cut out of it. An area too small to hold the chevron grows around its middle until it does. Selected, it shows "Scrolling Screenshot" with the Win and Enter keycaps after it, quieter, as a shortcut beside a menu item. Pressing it again or pressing Win+Enter starts recording. Shift may still be held from the selector chord.
- A press on the growing thumbnail finishes the capture and acts on the thumbnail at once: it drags, swipes away, or opens without waiting for the image. A drop or the viewer gets the scrolling screenshot as soon as it is saved, and a thumbnail swiped away keeps its scrolling screenshot. Released over the rubbish bin before the file is ready, it goes in at once.
- While recording, the selector's pill gathers into a breathing dot beside "Scroll to capture", which turns into "Recording" once the first scroll picks the area. What really moves decides which area is scrolled, with the pointer settling it when several could be. An area the app reports is kept whole, as wide as its layout makes it however its content is arranged, less a scroll bar at its edge. Otherwise the display's own divisions bound it, around everything seen to move.
- The image is built in layers, pixel by pixel. Content enters it where readings agree it followed the scroll, and where it was only seen under something, from wherever it was seen clear of it, as under a see-through bar. Fixed headers, floating buttons of any shape, composers, and bars that only stick partway appear once, at the end of the image nearer to where they sit, just as the screen showed them there. Something reaching down the whole view is split between the two ends. Scrolling above the start adds content there too.
- A background that scrolls with the content is content. A plain one keeps its color. A fixed one is rebuilt from wherever it showed between and beside the content, and repeats down the image a view at a time, without a seam where it is a pattern. When it changes as a whole, the repeats from the next one on show it as it then was. Nothing in the image is left black.
- Hover effects stay out of the image, whatever their size: content near the pointer is taken from where it was seen clear of it.
- Readings are lined up by where brightness steps, cell by cell and against the rows already held, so see-through windows such as Settings stitch as well as any other, frames blurred in motion are followed and retaken at rest, and errors cannot add up.
- The thumbnail grows with the capture at an unchanged width and scale, up to about half the screen, and then follows the part on screen.
- PrintScreen, Win+Shift+S, Win+Enter, a click on the selector, or 5 seconds without scrolling finish it. Moving or closing the window, turning the wheel outside the window, or content that stops matching ends it early. A video playing in the page does not.
- The outcome fills the selector for 1.5 seconds: green when saved, dark green when it ended early after growing by at least 10%, and red when nothing was kept. The selector then returns, with the scrolling screenshot as an option of its own. Each screenshot takes at most one.

### Changed

- The selected option shows its name beside its icon, laid out by what is visibly drawn, and the selector springs to its new width as the selection moves.
- Options run from the whole screen, to the screen without the taskbar, to windows, with the scrolling option last.
- The selector's shadow is cut into caps and a stretching middle, so it follows any width without being stretched.
- The selector's labels are drawn after the first frame of a shot, which they never delay.
- Text on the selector is centered by the true height of its capitals, read off the letter's outline, and the option names on the glyph beside them as drawn. Segoe UI Variable reports its capitals as half the font size, well short of their real height, which set the labels a few pixels high.
- Clicking a thumbnail opens the image without holding anything up: the thumbnail goes at once, and the viewer opens once the file is saved.
- The source tree is split into modules: headers in `include/sstk/<module>/`, sources in `src/<module>/`, and the build scripts in `scripts/`. The default build's settings moved with it to `include/sstk/config/`.

### Performance

- A scrolling screenshot takes about a third less memory for the same area, and hardly grows as the capture gets longer. Rows held until the capture finishes are kept packed instead of as plain pixels, the screens at the two ends share the readings they were taken from instead of copying them, the first screen is kept packed, and less is kept for each pixel of the view. The image comes out exactly as before.
- The work of each reading is shared with worker threads that exist only while recording, instead of resting on one core: comparing readings, lining them up, telling the view apart pixel by pixel, making rows, drawing the thumbnail, and packing the image. Rows held near the ends are drawn for the thumbnail again only when something they are drawn from has changed. Sampling keeps its pace while the content moves.

## 0.1.2

### Added

- Thumbnails are now really dragged. A thumbnail shrinks into the pointer's hand, follows it directly with a slight lean, and can be dropped anywhere the system's drag and drop can.
- A blue plus appears on the thumbnail's top-left corner while the window under the pointer accepts the drop. On a drop the thumbnail shrinks and fades away. Anywhere else it flies back to its place in the stack.
- The right mouse button or Escape cancels a drag at once, and the thumbnail flies back. Neither press reaches the application under the pointer.
- Win+Shift+Left and Win+Shift+Right step through the region selector, as do Win+Shift with side buttons 4 and 5. The steps wrap around. With nothing to switch, the keys keep their Windows meaning.
- A rubbish bin appears at the bottom center of the screen during a drag, above the taskbar: a deep red disc that opens into a capsule with its label as the pointer nears. Releasing over it deletes the screenshot from the clipboard and sends its file to the Recycle Bin. `kDeleteToRecycleBin` in `src/config/core.h` makes the deletion permanent instead.
- The thumbnail is drawn into the bin from wherever it is. Each point runs straight at the bin, nearer ones first, and the card stays on the pointer, so the shape follows the pointer the whole way. The card keeps most of its shape instead of drawing out into a long funnel. It starts as the pointer arrives, and leaving plays the same motion backward. Coming close, the near edge already reaches toward the bin.
- The bin's lid opens toward the thumbnail, as seen from the capsule's center, and follows it around: it pivots on its far end from the side, and lifts off level from above. It starts to open as the pointer comes close. The can squats as things go in, and the lid drops shut on a deletion.

### Changed

- The capsule stays put. It no longer leans toward the pointer, grows, or squashes, and its text stays sharp as a result.
- The capsule is laid out by what is visibly drawn. The icon is concentric with the left cap, the text ends as far from the right edge as the icon's body starts from the left, and both are centered on their ink. The label uses Segoe UI Variable.
- The capture flash lasts about four times as long at a lower peak. It eases in instead of appearing at full strength.
- The default build's settings now live in headers under `src/config/`: animation, colors, core behavior, hook triggers, and layout. They replace `src/theme.h` and `src/config.h`.
- The region selector sinks away while a thumbnail is held. It returns for the new front card after a drop or deletion, and for the original card if the drop fails.
- The cards behind a held thumbnail move up to take its place. If the drop fails, they step back, and shots taken in the meantime stay on top.
- Every thumbnail's timer stands still during a drag. A drop or deletion then gives the remaining thumbnails 2 more seconds, up to the 3-second dwell.
- The system's own drag image and drop cursors are gone.

### Performance

- The drag loop runs on its own thread, so a slow application under the pointer can no longer stall the thumbnail. New screenshots and timers keep working during a drag.

## 0.1.1

### Fixed

- Switching regions now affects only the latest screenshot. Cards behind it keep their shape, place, and timer.
- The taskbar no longer drops behind other windows during a capture. The overlay was large enough to count as a fullscreen app, which also let the top window's shadow fall across the taskbar.
- Opening Start, Task View, or another taskbar panel no longer makes the thumbnail lose track of the taskbar and overlap it.
- Thumbnails now appear above Start, Task View, and other shell surfaces instead of being hidden until they close.
- Thumbnail shadows no longer fall on the taskbar.

### Changed

- Region switches crossfade between thumbnails in exact registration over a properly filtered base image, so the picture stays clean throughout the move.
- The shadow now follows every region switch and flight continuously, without its blur or corners being stretched.
- The selector icon for the screen without the taskbar leaves a clear gap along the taskbar's edge, so it can no longer be mistaken for the whole screen.
- Thumbnails have a thin white border, 2 DIP wide.
- Installation leaves one background process instead of two. The application now holds the UI Access right, set by a logon task that exits at once, so the elevated hook process is gone.
- A swiped or expiring thumbnail keeps nearly all of its opacity as it leaves.
- The capture flash is much softer.

### Added

- `kCaptureIncludesThumbnails` in `src/config.h` chooses at build time whether screenshots show the thumbnails. Off by default.

### Performance

- One screenshot on screen uses about 15 MB of private memory instead of about 40 MB, and a burst of five uses about 8 MB. Raw pixels are released as soon as the file is saved, and later crops decode the in-memory archive.
- Region switches no longer resample anything on click, because every region's thumbnail is prepared with the shot.
- The application returns idle memory every five minutes.

## 0.1.0

First version: instant capture with PrintScreen and Win+Shift+S, animated thumbnail deck, region selector for Snap layouts, automatic save and clipboard copy, and logon tasks.
