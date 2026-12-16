# Changelog

Built programs are kept per version in the local `release/` folder, created by `scripts\release.cmd`. Each version is also tagged in git as `vMajor.Minor.Patch`.

## Unreleased

### Added

- On the website's home page the brand in the bar is a PrtScn key. Under the pointer the name "Screenshot Toolkit" rolls up out of sight letter by letter while "PrtScn" rises into its place, a rim draws itself around the mark and the label from the middle of the bottom edge, and the keycap fills in and rises onto its depth. Clicking it sinks the key and takes a screenshot of the page instead of reloading it. On the other pages the brand stays a link home.
- At the very top of a page, scrolling on upward, or pulling down with a finger, draws a key out from under the bar. Its rim closes as the pull deepens and its reload arrow turns; once whole it fills with cobalt, and letting go reloads the page. At the very bottom, scrolling on downward draws a key with an upward arrow from the foot of the window, and letting go runs the page back to the top. Both take a deliberate pull, since the key's travel grows ever more slowly with the input, and only a scroll that began at that end counts, so momentum carried from further along never triggers either.
- The website's version badge also offers the developer build, the pre-release of `main`'s newest commit. Under the pointer the badge rolls over to that build's version and date in a deeper cobalt, and the download button below it splits along a slash, its second half downloading the developer build. Pressing the badge switches every download on the page to that build: the button reads Download developer build, the bar's version and Download button follow, and pressing it again switches back.
- Clicking a screenshot of the website in the corner doubles it where it lies, growing up and to the right from the corner in one smooth spring while the region bar rises above it. It shrinks back after three seconds, when the page scrolls, when the wheel turns, or when a click lands anywhere but on it or its region bar; clicking it again shrinks it at once.
- The website in `docs/web` is published by Cloudflare straight from this repository. Cloudflare's own GitHub integration builds every push: `main` goes to the site, and every other branch to a preview of its own. `wrangler.jsonc` at the repository root names the Worker, `screenshot-toolkit-web`, and the folder it serves.

### Changed

- A screenshot of the website answers the pointer only once it has landed in the corner, not while it is still shrinking out of the full screen. Over the region bar, the pointer closes around the one button under it, and follows it as the bar rearranges, instead of around an empty frame.
- Pressing anywhere on the website lets go of selected text, including on labels and spaces that cannot be selected themselves. Shift and a press still extends it.
- The Download button in the website's bar is set in the display face instead of spaced-out capitals, with the Windows mark beside it that rolls into a download arrow under the pointer.
- The Wiki and Developers page titles are no longer cut off at the top and bottom of their letters.
- Over a heading, the website's pointer marks the cap height and baseline of the word under it, exactly as long as the word, instead of lines running past both ends of the whole line. The lines are solid and thin, and the I-beam between them is slimmer.
- The opening's wordmark, the navigation, chapter labels, keycaps, the demos' logs, numbers, and captions, buttons, and the footer's large name can no longer be selected, and the pointer no longer offers a caret or type guides over them.
- The website's text columns no longer run past the window while a demo moves from one chapter to the next. Each chapter's text opens to its own height, so the one closing and the one opening never add up to more than the taller of the two, and each column is fitted to its tallest chapter.
- The title's flight from the middle of the home page into the rail is seamless: the dark halo the rail's names wear now gathers around each letter on the way instead of appearing at once as it leaves.

- The demos in the README and on the website are made anew, and separately for each. They run on a new desktop: Windows 11 in dark mode over a photo wallpaper, with floating windows and their shadows, a browser showing a hut-to-hut travel story illustrated with real photographs, and a team chat beside it. The story is built to put a scrolling screenshot to the test: a see-through header, a share bar and two floating buttons that stay put, a fixed map background, a photo carousel that keeps turning, and links and cards that light up under the pointer. The photographs are from Unsplash and are credited in `NOTICE`.
- The README has three demos, each with a line beside the keys that says what is happening, its words rising into place one by one. The capture demo stacks three shots in the corner while a teammate keeps typing, narrows the front one to the browser window and drags it into the chat, drops the next on the rubbish bin, and swipes the last away. The scrolling demo ends with its long image beside a frame-by-frame stitch of the same scroll and marks what differs: the fixed buttons once instead of repeated, the background rebuilt instead of broken at every seam, the carousel whole instead of torn, and hover effects left out. The editing demo turns the article's photograph into a hand-drawn postcard: it crops the shot to the photograph by two corners and drags the toolbar by its grip to the right edge, where it stands up. The ink brush letters "Alta Via 1" and a yellow crayon draws a sun; zoomed in with the wheel, a wider eraser chosen in its popover rubs out the sun along the ridge, following the rock found in the photograph, so the sun sits behind it and nothing else is touched. A pencil set finer in its popover adds birds and the object eraser takes one away whole. The ink pen names the peaks, the monoline pen dashes the trail up to them, and zoomed in again a flag goes on the summit and the height is written and highlighted before Ctrl 0 fits the picture again. The brush, wider and lowered to 45% opacity, lays white mist from the color grid over the water. A line is ruled under the title along the ruler, turned three degrees with the wheel to its slant; the lasso moves the title up clear of the mountains and recolors it orange from the grid, undo and redo compare the two colors, the toolbar folds into its round button, and Done lands the picture back in the corner. The banner at the top blurs the desktop behind the thumbnails and the region bar, so they are what the eye finds. The setup window, the separate rubbish bin GIF, and the feature table, which the capture demo now covers, are gone; the wiki's pages on capturing, scrolling screenshots, the editing panel, and installing use the new media.
- The editing panel's replica in `docs/media/source` is drawn as the program draws it. Every stroke is laid by `ink.js`, a port of `src/editor/brush.cpp`: the same stamps, pressure, speed and flick narrowing, paper grain, wet brush ink, and blending into the picture, so translucent ink mixes as light does over dark water, the highlighter multiplies, the eraser brings the photograph back, and the object eraser takes the pieces a pixel eraser cut. The markup toolbar settles on its grid when carried, rises about its grip as the grip stretches, stands along a side with its tools turned inward and its colors two by three, and folds into its round button showing the tool in hand. Its popovers show each tool's own marks as width samples, the opacity track and knob, the eraser's rings and its Pixel and Object choice, and the color grid with the chosen cell marked. The view zooms around the pointer, the crop takes its corners, the ruler turns with the wheel about its pivot and reads out its angle, the lasso draws its dashed outline, and the pointer changes to the brush's ring, the crosshair, and the move and resize pointers where the program does.
- The media pipeline in `docs/media/source` renders every output in about a minute instead of about twenty. Each job is cut into runs of frames that up to sixteen headless Edge processes render at once, composited on the graphics card, and each job is encoded as soon as its last run is in, the website's videos with the graphics card's H.264 encoder. The scenes run on a simulated clock whose springs are moved on every step rather than on the frames drawn, so a run can start anywhere and draw exactly what rendering every frame in order would. The desktop's title bars and taskbar show Mica the way Windows draws it, from the wallpaper blurred once, instead of a live blur in every thumbnail's copy of the desktop.
- The README's demos are animated AVIF images instead of GIFs: 60 frames a second instead of 20, full color instead of 256 colors, and rendered at 1.5 times the desktop's size instead of shrunk to 960 pixels, so text and photographs stay sharp on high-density screens. The capture and scrolling demos are also smaller, 5 to 6 MB each instead of 9 to 13 MB; the editing demo, nearly a minute long, is 14 MB.
- The documentation lives in one folder, `docs/`: the wiki in `docs/wiki/`, the README's images and the pipeline that renders them in `docs/media/`, and the website in `docs/web/`. The old promotional images for 0.3.1 are gone, and so are the scrolling screenshot's result picture and its sheet of outcome bars, which repeated what the demo and the table below it already show. The wiki no longer describes how the setup window looks, and its pages are reworded where they were vague: what Close does in the editing panel, how the crop zooms past the panel's edge, how the toolbar is placed, the ink brush, and why a window region's corners show what was behind them. The website's Wiki and Developers pages list the wiki's pages instead of standing empty, and its copy names the drawing tools instead of listing verbs, counts every window of a Snap layout, and says the program starts at sign-in.
- The website's demos are rendered videos instead of live replicas in frames, encoded with a key frame every six frames and no frames that refer ahead, and the scroll sets their moment directly: scrolling down plays them, scrolling up plays them backwards, and the page never waits for them. They show the keys alone. The Regions chapter is folded into Capture, which now also shows shots in a row, the rubbish bin, and a swipe; a new Editing chapter shows the editing panel; the Stitching chapter compares rendered long images of the new story; and the features drop the tiles the demos now show.

## 1.1.1

### Added

- The editor always offers a scrolling screenshot, whether Win+Shift+S opened it straight away or it was opened from a thumbnail after Print Screen, and whatever the app reports of its scrolling. Pressing the option no longer starts at once: the whole screen shows as shot, without markup or turns, the markup toolbar and the ruler are put away, and the area to scroll is chosen the way a part is chosen when Win+Shift+S opens the editor, by dragging across it or clicking a window, the whole screen where no window is clicked. Its frame then adjusts as a crop does: its handles size it, and a drag moves it over the picture, as with the toolbar folded. In the selector, the option's name is followed by a quieter line of guidance, "Drag to choose the area, or press again to start", and once an area is chosen, "Press again to start", the pill widening and narrowing to hold it. Done is dimmed until then; with an area chosen it widens to the left into a button named Start Screenshot, with its tick at its left end, and the turn buttons give it their place, so it never reads as finishing the picture. Pressing the option again, Win+Enter, Enter, or Start Screenshot starts the scrolling screenshot; Escape or any other option goes back to what was there before. The editor's option shows Win and Enter beside its name, as the thumbnail's does.
- A chosen area is followed exactly as it is: only what scrolls inside it is read, it is the image all the way across, and nothing above or below it goes on the ends. It is read from the window holding all of it, and from the screen where no one window does. Started without an area chosen, or with Win+Enter from the picture being edited, it finds what scrolls in the app window by what moves, together with the bars above and below it, as the thumbnail's option does.
- A chosen area waits as long for its first scroll as a found one does, 8 seconds, before 5 seconds without scrolling end it.

### Added

- A website in `wiki/web/` for people deciding whether to download Screenshot Toolkit. It opens with the icon's brackets spreading to the corners of the screen around the name, which is then taken as a screenshot and flies into the corner as a thumbnail. Underneath, "Screenshot Toolkit" stands large in the middle of the page in the wordmark's serif at its heaviest weight, framed by a viewfinder, with the latest release and its date above it and "Press PrtSc", a short description, and the download buttons below, over a WebGL field of sensor dots and a slowly turning dial. A strip along the bottom lists the four keys. The navigation bar holds only the site's pages (Home, Wiki, Developers, and Resources), and the home page's chapters live on a rail at the right edge instead: a ruler that runs with the page under a cobalt mark showing how far down it is, and beside it the chapter names, the ones passed small at the top, the current one large below them, and the ones ahead at the bottom. While the section before is still on screen, the next name is pulled out of the list at the bottom, last letter first, and parked on the ruler below the scroll mark, reading upward; when its own section slides in, it runs on up the ruler and turns into place under the current name, which then joins the ones passed. The large title flies straight from the middle of the page into the rail and keeps its serif there. All of it is tied to the scroll, so it runs backwards too. The rail can be dragged and its names clicked. Each page fits the window: the demos use the full width up to the ruler, sized to the space between the names at the top and bottom, and a column that would run past the window is scaled to fit. Scrolling is smoothed and has a top speed, and the page never locks: each demo, the program's own overlay from the replica in `docs/media/source`, plays the chapter the page has reached at its own speed, plays faster to catch up when the page runs ahead, and replays a chapter when the page goes back to it, while the scroll slows for as long as the demo on screen is behind. Each demo shows its time, chapter, playback speed, and a log of what the program does, line by line, and the scrolling one a scale beside it with the long image's height as it grows. The demos are a capture narrowed to the browser window and dragged into a chat, the four regions of a shot with their sizes on a moving viewfinder, a scrolling screenshot of an article with a see-through header, a floating button, and a fixed background, and that long image panning beside a frame-by-frame stitch of the same scroll, which shows three seams and the button four times. The features are a grid of nine cells in hairline frames, each with its number and an icon that turns cobalt under the pointer: the burst and rubbish bin demo, crop and markup with the editing panel's tools, saved and copied, the gestures, updates, privacy, the program's size, `settings.ini`, and capturing the monitor under the pointer. Pressing PrtSc, or one of the keycaps on the page, takes a screenshot of the page itself with the program's flash, thumbnail flight, deck, region bar, hover hold, swipe, and three-second dwell. Sections slide over one another as sheets. The system pointer is replaced by a viewfinder that closes around the word under it with a caret at the exact place a drag would start, lays type guides over a heading's line instead (a dashed cap line and a baseline drawn out from an I-beam caret that moves letter by letter), frames text as it is dragged across without copying it, keeps a drag inside the paragraph it started in, closes around buttons and links, reads the replica's own coordinates over a demo and the row over a long image, and shows where a drag on the ruler would take the page. The demos load one at a time once the opening is over, so the opening and its thumbnail run without stalls. The download buttons take the newest release's installer from GitHub. The Wiki and Developers pages are left empty for now.

### Changed

- The editor's scroll option no longer depends on the app's report. The thumbnail's own option is unchanged: it still appears once the app reports content to scroll to, and Win+Enter there still starts it straight away.
- A key held down from the editor, such as Enter after Win+Enter, no longer repeats into the app being scrolled once the editor has gone.
- Screenshot Toolkit has a brand color, cobalt (#2342FF), used in only three places so that the rest stays graphite and porcelain. The main button of the setup and About windows, Quick Install or Check for Updates, is cobalt with white text, and so is the progress bar it turns into. The editor's Done button is cobalt with a white tick. The + badge that shows a drop will land is cobalt instead of the lighter system blue, so the interface has one blue. In the dark theme, the buttons use a lighter cobalt (#3D5AFF). The icon, the region bar's chosen option, the editor's other controls, the chosen width, the crop frame, the markup colors, and the deep red of the rubbish bin and Uninstall are unchanged.
- The documentation is split in two. The README is now a short front page: what Screenshot Toolkit is, what it does well, how to install it, and the keys to start with. Everything in depth moved to a wiki in `wiki/docs/`, with a page for each part of the program (installing, taking screenshots, the editing panel, scrolling screenshots, keys and gestures, updates, and settings) and pages for developers on building, the architecture, how scrolling screenshots and the editing panel work inside, the service and updates, the defaults in code, and how changes are checked and released. The editing panel added in 1.0.0 is documented for the first time, and the descriptions of Win+Shift+S and of clicking a thumbnail, which still told how they worked before 1.0.0, are corrected.

### Performance

- The website no longer stalls for several seconds after its opening. Each of its seven demos painted the replica's procedural photos on the page's own thread, about a second each; they are now painted once, in a worker, and shared by every demo. Where a worker isn't available, the first demo paints them and lends them to the rest.
- Pressing PrtSc on the website several times in a row no longer stalls. A screenshot of the page used to load every demo in it again as a new frame, which rebuilt the replica and painted its photos from scratch; it now copies each demo as it stands on screen. The thumbnail's picture also keeps a fixed size, so its flight doesn't lay the copy out again on every frame.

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
