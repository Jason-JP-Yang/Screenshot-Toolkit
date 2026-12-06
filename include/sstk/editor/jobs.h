// The editing panel's heavy work, on a thread of its own: the picture sharpened for a view at rest, which the
// compositor's own filtering would leave rough when it shrinks the picture, and the finished picture packed for the file.
#pragma once

#include "sstk/editor/canvas.h"
#include "sstk/erase/client.h"
#include "sstk/scroll/longimage.h"
#include "sstk/storage/store.h"

#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace sstk {

struct EditorJobResult {
  enum class Kind { kSharp, kThumbnail, kPicture, kErase, kEraseProgress };
  Kind kind = Kind::kSharp;
  uint64_t ticket = 0;  // The sharpening or erase it answers, or the version of the edit it was made from.
  std::shared_ptr<Shot> shot;
  Image pixels;  // The sharpened view, the thumbnail, or the erase's result, empty when it failed.
  RECT screen{};  // Where the sharpened view goes, in monitor pixels.
  std::shared_ptr<const LongImage> picture;
  float progress = 0.0f;
};

// A view of the turned picture: screen = scale * turned + offset.
struct EditorView {
  float scale = 1.0f;
  float x = 0.0f;
  float y = 0.0f;
};

struct SharpenJob {
  uint64_t ticket = 0;
  CanvasSnapshot canvas;
  int turns = 0;
  EditorView view;
  RECT screen{};  // The monitor pixels to fill.
};

struct ExportJob {
  uint64_t version = 0;
  std::shared_ptr<Shot> shot;
  CanvasSnapshot canvas;
  int turns = 0;
  RECT crop{};  // Plane pixels.
  SIZE thumbnail{};
};

struct EraseJob {
  uint64_t ticket = 0;
  std::shared_ptr<const Image> picture;  // The part of the screenshot the model sees.
  std::vector<uint8_t> mask;             // A byte per pixel of it, nonzero where to clear.
};

// Area-averaged pixels of the turned picture under `screen`, for a view that shrinks it.
Image Sharpen(const CanvasSnapshot& canvas, int turns, const EditorView& view, const RECT& screen);

class EditorJobs {
 public:
  explicit EditorJobs(HWND controller);
  ~EditorJobs();
  EditorJobs(const EditorJobs&) = delete;
  EditorJobs& operator=(const EditorJobs&) = delete;

  // Replaces a sharpening not started yet. Results come back to the controller as kMsgEditorJob.
  void Sharpen(SharpenJob job);
  void Export(ExportJob job);

  // AI erases, one at a time on a thread of their own, as each takes seconds. Progress comes back as kEraseProgress.
  // The worker that runs them stays loaded from when it is first wanted until it is let go, and a while after if asked.
  void PrepareErase(bool load);  // Keeps it loaded, and loads it now when `load`.
  void Erase(EraseJob job);
  void CancelErase();  // Drops those waiting and stops the one running, which then answers nothing.
  void ReleaseErase(double seconds);  // Unloads it this long from now, unless wanted again before.

 private:
  void Main();
  void EraseMain();
  void Run(SharpenJob& job);
  void Run(ExportJob& job);
  void Post(std::unique_ptr<EditorJobResult> result);

  HWND controller_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::optional<SharpenJob> sharpen_;
  std::deque<ExportJob> exports_;
  bool stopping_ = false;
  std::thread thread_;
  std::condition_variable erase_wake_;
  std::deque<EraseJob> erases_;
  EraseWorker erase_worker_;
  bool erase_wanted_ = false;  // Loaded, or to be.
  bool erase_loaded_ = false;
  bool erase_busy_ = false;    // An erase is running.
  bool erase_cancelled_ = false;
  bool erase_unloading_ = false;
  std::chrono::steady_clock::time_point erase_unload_at_{};
  std::thread erase_thread_;
};

}  // namespace sstk
