// Default build settings: the keys and buttons the low-level hooks act on. Keys are virtual key codes.
// Modifiers must match exactly, so a chord with extra modifiers held keeps its Windows meaning.
#pragma once

#include "sstk/base/platform.h"

#include <array>
#include <cstdint>

namespace sstk::config {

struct Modifiers {
  bool win = false;
  bool shift = false;
  bool control = false;
  bool alt = false;
  bool operator==(const Modifiers&) const = default;
};

struct Chord {
  DWORD key;
  Modifiers modifiers;
  bool operator==(const Chord&) const = default;
};

enum class MouseButton { kRight, kMiddle, kBack, kForward };  // Back and forward are side buttons 4 and 5.

// The capture keys, PrintScreen and Win+Shift+S as Settings names them. What each does is chosen there (see KeyAction
// in core.h), but the keys themselves stay. Always active, but while the editing panel is open, which has every key to
// itself.
inline constexpr Chord kPrintScreenChord{VK_SNAPSHOT, {}};
inline constexpr Chord kWinShiftSChord{'S', {.win = true, .shift = true}};

// The keys Settings lets each user change, in the order it lists them. The first four act through the hooks:
//   kPreviousPart, kNextPart  step the region selector while a thumbnail with options is on screen. The mouse's back and
//                             forward buttons step it too, with the same modifiers held.
//   kScroll                   starts a scrolling screenshot while its option is selected, and finishes one. While one
//                             runs, the capture chords finish it as well instead of taking a screenshot.
//   kCancelDrag               calls off a drag while a thumbnail is held, as the right button does.
// The rest are the editing panel's, which reads Ctrl, Shift, and Alt but never Win. kPan is held, and takes no modifiers.
enum class Hotkey { kPreviousPart, kNextPart, kScroll, kCancelDrag, kDone, kBack, kUndo, kRedo, kZoomIn, kZoomOut, kFit, kDelete, kPan };
inline constexpr int kHotkeyCount = 13;
inline constexpr int kEditorHotkeys = 4;  // The first hotkey that is the editing panel's.
inline constexpr std::array<Chord, kHotkeyCount> kHotkeys{{
    {VK_LEFT, {.win = true, .shift = true}},
    {VK_RIGHT, {.win = true, .shift = true}},
    {VK_RETURN, {.win = true}},
    {VK_ESCAPE, {}},
    {VK_RETURN, {}},
    {VK_ESCAPE, {}},
    {'Z', {.control = true}},
    {'Y', {.control = true}},
    {VK_OEM_PLUS, {.control = true}},
    {VK_OEM_MINUS, {.control = true}},
    {'0', {.control = true}},
    {VK_DELETE, {}},
    {VK_SPACE, {}},
}};

inline constexpr MouseButton kSelectorPreviousButton = MouseButton::kBack;
inline constexpr MouseButton kSelectorNextButton = MouseButton::kForward;
// Whether Shift may be held with the scroll chord too, as it still is right after the selector chord picked the option.
inline constexpr bool kScrollChordTakesShift = true;
inline constexpr MouseButton kDragCancelButton = MouseButton::kRight;

// A chord in one number, for sharing between threads.
constexpr uint32_t PackChord(const Chord& chord) {
  return (chord.key & 0xFFFF) | (chord.modifiers.win ? 1u << 16 : 0u) | (chord.modifiers.shift ? 1u << 17 : 0u) |
         (chord.modifiers.control ? 1u << 18 : 0u) | (chord.modifiers.alt ? 1u << 19 : 0u);
}

constexpr Chord UnpackChord(uint32_t packed) {
  return Chord{packed & 0xFFFF, {.win = (packed >> 16 & 1) != 0, .shift = (packed >> 17 & 1) != 0, .control = (packed >> 18 & 1) != 0,
                                 .alt = (packed >> 19 & 1) != 0}};
}

// Windows silently removes hooks that once ran too slowly, so the keyboard hook is refreshed this often.
inline constexpr DWORD kHookRefreshMs = 5 * 60 * 1000;

}  // namespace sstk::config
