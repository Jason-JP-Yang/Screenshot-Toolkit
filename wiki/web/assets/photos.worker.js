// Paints the demos' photos off the page's main thread, once for all the frames on the page.
importScripts('../../../docs/media/source/photos.js');

(async () => {
  const out = {};
  for (const [name, make, type] of PHOTO_LIST) {
    const blob = await make().convertToBlob({ type, quality: PHOTO_QUALITY });
    out[name] = new FileReaderSync().readAsDataURL(blob);
  }
  postMessage(out);
})().catch(() => postMessage(null));
