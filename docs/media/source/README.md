# Documentation media

These pages render every image and animation in `docs/media`, used by the README and the wiki, and the demos in `docs/web/media`, used by the website. Nothing here is part of the program or its build.

- `stage.html` with `engine.js` is a replica of the overlay: the thumbnail, the region bar, the rubbish bin, dragging, and the key overlay. It uses the springs, sizes, and colors from `include/sstk/config` and the layout rules in `src/overlay`, and runs on a simulated clock, so the same frame always comes out the same.
- `editor.js` with `art.js` is a replica of the editing panel in its dark theme: the screen shrinking into it after Win+Shift+S to have a part chosen, the controls along the top, the crop frame and its corners, zooming around the pointer, the markup toolbar carried by its grip and settling on its grid, standing along a side with its tools turned inward, or folded into its round button, its popovers for widths, opacity, and the kind of eraser, the color grid, the ruler turned by the wheel, the lasso, and the brush's ring. `art.js` draws the icons, the tools, and the swatches with the shapes and shading of `src/editor/art.cpp`. `ink.js` lays every stroke the way `src/editor/brush.cpp` does, stamp by stamp, and blends it into the article's photograph as the program does, so the eraser brings the photograph back and the object eraser takes the pieces a pixel eraser cut; on the text around the photograph it is multiplied with the page. `hand.js` holds the demo's letters and times every stroke as a hand moves it, fast down straight runs and slow round turns.
- `desktop.js` builds the desktop it runs on: Windows 11 in dark mode over a photo wallpaper, a browser with a long travel story, and a team chat. The story has a see-through header, a share bar and two floating buttons that stay put, a fixed map background, a carousel that keeps turning, and links and cards that light up under the pointer. `photos.js` loads the photographs in `photos/`, which are real ones from Unsplash credited in `NOTICE`, and draws the map pattern. The people, sites, and text are made up.
- `scenes.js` scripts the demos: capture, scrolling, and editing, which takes the top of the article in with Win+Shift+S, draws all over its photograph by hand, and sends it into the chat. Each has two cuts. The README's, with `?cut=readme`, says in a line beside the keys what is happening, and the scrolling one ends with its long image beside a frame-by-frame stitch of the same scroll. The website's shows the keys alone.
- `banner.html` lays out the README's banner, and `result.html` renders both long images for the website.
- `render.mjs` cuts every job into runs of frames that up to sixteen headless Microsoft Edge processes render at once over the DevTools protocol, composited on the graphics card, and encodes each job with ffmpeg as soon as its frames are in: for the README, animated AVIFs at 60 frames a second, in full color at the rendered size; for the website, MP4s on the graphics card's H.264 encoder, with a key frame every six frames and no frames that refer ahead, so the page can show any moment while the scroll moves it in either direction. A job with `split` is encoded in parts cut at those seconds, so no file passes the 25 MiB the website's host serves. Since the scenes run on a simulated clock, a run can start anywhere and still draw what rendering every frame in order would. `SSTK_WORKERS` sets the number of processes and `SSTK_H264=libx264` encodes without NVIDIA hardware. `jobs.json` lists every output.
- `promo.html` lays out the Instagram images and videos. `promo.json` renders them to `promo/` at the repository root, which is not versioned.

## Rendering

Needs Node.js 22 or later, Microsoft Edge, and ffmpeg built with libsvtav1 on `PATH`.

```powershell
node render.mjs jobs.json
```

```powershell
node render.mjs jobs.json capture
```

```powershell
node render.mjs promo.json
```

```powershell
node render.mjs jobs.json --motion
```

The second form renders the jobs named, and the third renders the Instagram set. Frames and the browser profiles are kept in `%TEMP%\sstk-media`. Everything takes about a minute.

The website's demos also need `docs/web/media/motion.js`: the frames where each demo may rest between movements, and its stills. Rendering a website demo measures it again; the fourth form measures the frames already rendered and renders none, and `--encode` in its place encodes them again.

When the overlay, the editing panel, or a tool's marks change visibly, update the matching numbers or drawing code in `engine.js`, `editor.js`, `art.js`, or `ink.js` before rendering again.
