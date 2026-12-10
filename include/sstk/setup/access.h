// What a screen reader finds in a window that draws its own text: each piece of text it shows, as UI Automation text
// elements under the window, asked for afresh whenever they are looked at.
#pragma once

#include "sstk/base/platform.h"

#include <functional>
#include <string>
#include <vector>

namespace sstk {

struct ReadableText {
  std::wstring text;
  RECT rect{};             // In client pixels.
  int heading = 0;         // 1 for a page's title, 2 for a subheading.
  bool offscreen = false;  // Scrolled out of view.
};

class TextAccess {
 public:
  using Source = std::function<std::vector<ReadableText>()>;

  TextAccess(HWND window, Source source);
  ~TextAccess();
  TextAccess(const TextAccess&) = delete;
  TextAccess& operator=(const TextAccess&) = delete;

  // For WM_GETOBJECT. Returns 0 when it is not UI Automation asking.
  LRESULT OnGetObject(WPARAM wparam, LPARAM lparam);
  // Before the window goes.
  void Disconnect();

  struct Root;

 private:
  Root* root_ = nullptr;
};

}  // namespace sstk
