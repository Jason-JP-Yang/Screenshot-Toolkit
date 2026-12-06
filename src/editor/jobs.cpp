#include "sstk/editor/jobs.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace sstk {

namespace {

constexpr int kBandRows = 32;

}  // namespace

Image Sharpen(const CanvasSnapshot& canvas, int turns, const EditorView& view, const RECT& screen) {
  const int width = screen.right - screen.left;
  const int height = screen.bottom - screen.top;
  if (width <= 0 || height <= 0 || view.scale <= 0.0f || !canvas.base) return Image();
  const double left = (screen.left - view.x) / view.scale;
  const double right = (screen.right - view.x) / view.scale;
  const double top = (screen.top - view.y) / view.scale;
  const double bottom = (screen.bottom - view.y) / view.scale;
  // The footprint is read as a picture of its own, a band of rows at a time.
  const int first_column = static_cast<int>(std::floor(left));
  const int first_row = static_cast<int>(std::floor(top));
  const int columns = std::max(static_cast<int>(std::ceil(right)) - first_column, 1);
  const int rows = std::max(static_cast<int>(std::ceil(bottom)) - first_row, 1);
  Image out = Image::Allocate(width, height);
  if (!out) return out;
  const Resampler sampler(columns, rows, left - first_column, top - first_row, right - first_column, bottom - first_row, width, height);
  std::vector<uint32_t> band;
  for (int y = 0; y < height; y += kBandRows) {
    const int last = std::min(y + kBandRows, height);
    const int source_first = sampler.Row(y).first;
    const int source_last = sampler.Row(last - 1).last;
    band.resize(static_cast<size_t>(columns) * (source_last - source_first + 1));
    for (int row = source_first; row <= source_last; ++row) {
      canvas.TurnedRow(turns, first_row + row, first_column, columns, band.data() + static_cast<size_t>(row - source_first) * columns);
    }
    sampler.Make(y, last, reinterpret_cast<const uint8_t*>(band.data()), source_first, static_cast<ptrdiff_t>(columns) * 4, out.data(), out.stride());
  }
  return out;
}

EditorJobs::EditorJobs(HWND controller) : controller_(controller), thread_([this] { Main(); }) {}

EditorJobs::~EditorJobs() {
  {
    std::lock_guard lock(mutex_);
    stopping_ = true;
  }
  erase_worker_.Stop();
  wake_.notify_all();
  erase_wake_.notify_all();
  thread_.join();
  if (erase_thread_.joinable()) erase_thread_.join();
}

void EditorJobs::PrepareErase(bool load) {
  {
    std::lock_guard lock(mutex_);
    erase_unloading_ = false;
    if (!load) return;
    erase_wanted_ = true;
    if (!erase_thread_.joinable()) erase_thread_ = std::thread([this] { EraseMain(); });
  }
  erase_wake_.notify_all();
}

void EditorJobs::Erase(EraseJob job) {
  {
    std::lock_guard lock(mutex_);
    erases_.push_back(std::move(job));
    erase_wanted_ = true;
    erase_unloading_ = false;
    if (!erase_thread_.joinable()) erase_thread_ = std::thread([this] { EraseMain(); });
  }
  erase_wake_.notify_all();
}

void EditorJobs::CancelErase() {
  std::lock_guard lock(mutex_);
  erases_.clear();
  if (erase_busy_) {
    erase_cancelled_ = true;
    erase_worker_.Stop();
  }
}

void EditorJobs::ReleaseErase(double seconds) {
  {
    std::lock_guard lock(mutex_);
    if (!erase_thread_.joinable()) return;
    erase_unloading_ = true;
    erase_unload_at_ = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds));
  }
  erase_wake_.notify_all();
}

// Erases first, then an unload that has come due, then loading what is wanted. A worker stopped with an erase comes
// back loaded as long as it is still wanted.
void EditorJobs::EraseMain() {
  std::unique_lock lock(mutex_);
  for (;;) {
    const auto due = [&] { return erase_unloading_ && std::chrono::steady_clock::now() >= erase_unload_at_; };
    const auto work = [&] { return stopping_ || !erases_.empty() || due() || (erase_wanted_ && !erase_loaded_); };
    if (erase_unloading_) {
      erase_wake_.wait_until(lock, erase_unload_at_, work);
    } else {
      erase_wake_.wait(lock, work);
    }
    if (stopping_) break;
    if (!erases_.empty()) {
      EraseJob job = std::move(erases_.front());
      erases_.pop_front();
      erase_busy_ = true;
      erase_cancelled_ = false;
      lock.unlock();
      const uint64_t ticket = job.ticket;
      auto result = std::make_unique<EditorJobResult>();
      result->kind = EditorJobResult::Kind::kErase;
      result->ticket = ticket;
      result->pixels = erase_worker_.Run(*job.picture, job.mask, [&](float progress) {
        auto update = std::make_unique<EditorJobResult>();
        update->kind = EditorJobResult::Kind::kEraseProgress;
        update->ticket = ticket;
        update->progress = progress;
        Post(std::move(update));
      });
      job = EraseJob{};
      const bool loaded = erase_worker_.running();
      lock.lock();
      erase_busy_ = false;
      erase_loaded_ = loaded;
      if (!erase_cancelled_ && !stopping_) Post(std::move(result));
      continue;
    }
    if (due()) {
      erase_unloading_ = false;
      erase_wanted_ = false;
      erase_loaded_ = false;
      lock.unlock();
      erase_worker_.Unload();
      Trace("editor: AI erase unloaded");
      lock.lock();
      continue;
    }
    if (erase_wanted_ && !erase_loaded_) {
      lock.unlock();
      const bool started = erase_worker_.Start();
      lock.lock();
      erase_loaded_ = started;
      if (!started) erase_wanted_ = false;
    }
  }
  lock.unlock();
  erase_worker_.Unload();
}

void EditorJobs::Sharpen(SharpenJob job) {
  {
    std::lock_guard lock(mutex_);
    sharpen_ = std::move(job);
  }
  wake_.notify_all();
}

void EditorJobs::Export(ExportJob job) {
  {
    std::lock_guard lock(mutex_);
    exports_.push_back(std::move(job));
  }
  wake_.notify_all();
}

void EditorJobs::Post(std::unique_ptr<EditorJobResult> result) {
  if (PostMessageW(controller_, kMsgEditorJob, 0, reinterpret_cast<LPARAM>(result.get()))) result.release();
}

void EditorJobs::Main() {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
  std::unique_lock lock(mutex_);
  for (;;) {
    wake_.wait(lock, [&] { return stopping_ || sharpen_.has_value() || !exports_.empty(); });
    if (stopping_) break;
    // The file waits on an export, and nothing waits on a sharper view.
    if (!exports_.empty()) {
      ExportJob job = std::move(exports_.front());
      exports_.pop_front();
      lock.unlock();
      Run(job);
      lock.lock();
      continue;
    }
    SharpenJob job = std::move(*sharpen_);
    sharpen_.reset();
    lock.unlock();
    Run(job);
    lock.lock();
  }
}

void EditorJobs::Run(SharpenJob& job) {
  auto result = std::make_unique<EditorJobResult>();
  result->kind = EditorJobResult::Kind::kSharp;
  result->ticket = job.ticket;
  result->screen = job.screen;
  result->pixels = sstk::Sharpen(job.canvas, job.turns, job.view, job.screen);
  job.canvas = CanvasSnapshot{};
  if (result->pixels) Post(std::move(result));
}

void EditorJobs::Run(ExportJob& job) {
  const double started = NowSeconds();
  const RECT turned = TurnRect(job.crop, job.turns);
  const int width = turned.right - turned.left;
  const int height = turned.bottom - turned.top;
  if (width <= 0 || height <= 0) return;

  // The thumbnail goes first, as the card waits for it to come back into the deck.
  auto thumbnail = std::make_unique<EditorJobResult>();
  thumbnail->kind = EditorJobResult::Kind::kThumbnail;
  thumbnail->ticket = job.version;
  thumbnail->shot = job.shot;
  const float scale = static_cast<float>(job.thumbnail.cx) / static_cast<float>(width);
  thumbnail->pixels = sstk::Sharpen(job.canvas, job.turns, EditorView{scale, -turned.left * scale, -turned.top * scale},
                                    RECT{0, 0, job.thumbnail.cx, job.thumbnail.cy});
  Post(std::move(thumbnail));

  auto picture = std::make_shared<LongImage>(width);
  std::vector<uint32_t> rows(static_cast<size_t>(width) * LongImage::kStripRows);
  for (int y = 0; y < height; y += LongImage::kStripRows) {
    const int count = std::min(LongImage::kStripRows, height - y);
    for (int row = 0; row < count; ++row) {
      job.canvas.TurnedRow(job.turns, turned.top + y + row, turned.left, width, rows.data() + static_cast<size_t>(row) * width);
    }
    picture->Add(y, count, rows.data());
  }
  picture->Seal(0, height, 0, width);
  job.canvas = CanvasSnapshot{};
  Trace("editor: %dx%d picture made in %.1f ms", width, height, (NowSeconds() - started) * 1000.0);

  auto result = std::make_unique<EditorJobResult>();
  result->kind = EditorJobResult::Kind::kPicture;
  result->ticket = job.version;
  result->shot = std::move(job.shot);
  result->picture = std::move(picture);
  Post(std::move(result));
}

}  // namespace sstk
