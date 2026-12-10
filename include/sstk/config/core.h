// Default build settings: what the program does and when. Everything down to the scrolling screenshot's heights can also
// be changed without a rebuild, in the Settings window or settings.ini (see base/settings.h), which offer the choices
// listed here.
#pragma once

#include <array>
#include <cstdint>

namespace sstk::config {

// What each capture key does: take a screenshot as a thumbnail, open it straight in the editing panel, or nothing,
// which leaves the key to Windows.
enum class KeyAction { kQuick, kEditor, kOff };
inline constexpr KeyAction kPrintScreenAction = KeyAction::kQuick;
inline constexpr KeyAction kWinShiftSAction = KeyAction::kEditor;

// Seconds between the key and the screenshot, so that a menu or a tooltip can be opened first, and the waits Settings
// offers.
inline constexpr double kCaptureDelay = 0.0;
inline constexpr double kCaptureDelayChoices[] = {0.0, 3.0, 5.0, 10.0};

// How brightly the screen flashes as a screenshot is taken. See kFlashPeaks in colors.h.
enum class FlashStrength { kOff, kSoft, kNormal, kBright };
inline constexpr FlashStrength kFlash = FlashStrength::kNormal;

// Whether screenshots show the pointer where it was.
inline constexpr bool kCapturePointer = false;

// Whether screenshots show Screenshot Toolkit's own thumbnails and selector.
//   false: consecutive shots contain only what is really on the desktop.
//   true:  a shot taken while thumbnails are on screen shows them, in the bottom-left corner.
// The capture flash is never included either way.
inline constexpr bool kCaptureIncludesThumbnails = false;

// Whether the selector offers the screen without its taskbar.
inline constexpr bool kOfferNoTaskbar = true;

// How large thumbnails are, against kCardMaxWidth and kCardMaxHeight in layout.h.
enum class CardSize { kSmall, kMedium, kLarge };
inline constexpr CardSize kCardSize = CardSize::kMedium;
inline constexpr float kCardScales[] = {0.8f, 1.0f, 1.25f};

// What a click on a thumbnail opens: the editing panel, or the saved file in the Windows viewer.
enum class ClickAction { kEditor, kViewer };
inline constexpr ClickAction kThumbnailClick = ClickAction::kEditor;

// How long thumbnails stay, in seconds, and the times Settings offers. A time set by hand in settings.ini joins them
// while it is the one chosen, as do the scrolling screenshot's times and heights below.
inline constexpr double kDwellSeconds = 3.0;
inline constexpr double kDwellChoices[] = {2.0, 3.0, 5.0, 10.0};
inline constexpr double kDropDwellBonus = 2.0;

// Whether each screenshot goes on the clipboard too.
inline constexpr bool kCopyToClipboard = true;

// Where a screenshot dropped on the rubbish bin goes.
//   true:  the Windows Recycle Bin, so an accidental drop can be undone.
//   false: deleted for good straight away.
inline constexpr bool kDeleteToRecycleBin = true;

// Saved files: their format, and their names, which take the year, month, day, hour, minute, and second. A JPEG is
// saved at this quality, with color kept as sharp as the rest so that text stays clean.
enum class FileFormat { kPng, kJpeg };
inline constexpr FileFormat kFileFormat = FileFormat::kPng;
inline constexpr float kJpegQuality = 0.92f;
enum class FileNaming { kScreenshot, kDate, kCompact };
inline constexpr FileNaming kFileNaming = FileNaming::kScreenshot;
inline constexpr const wchar_t* kFileNameFormats[] = {
    L"Screenshot %04d-%02d-%02d %02d%02d%02d",
    L"%04d-%02d-%02d %02d%02d%02d",
    L"%04d%02d%02d_%02d%02d%02d",
};

// The markup toolbar's tools, as editor/document.h numbers them, the first kMarkupInkTools laying down ink: the order
// they stand in, and which of them it shows. At least one that lays down ink always stays.
inline constexpr int kMarkupTools = 10;
inline constexpr int kMarkupInkTools = 6;
inline constexpr int kAiEraserTool = 7;  // Offered only in builds with the AI eraser.
inline constexpr std::array<int, kMarkupTools> kToolOrder{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
inline constexpr std::array<bool, kMarkupTools> kToolsShown{true, true, true, true, true, true, true, true, true, true};

// Whether the AI eraser runs on the processor even where there is a graphics card.
inline constexpr bool kEraseOnProcessor = false;

// Whether updates install by themselves. See the timing below.
inline constexpr bool kAutoUpdate = true;

// Scrolling screenshots: whether the selector offers one, how long it waits for the first scroll, how long without
// scrolling finishes it, and in physical pixels how tall it may grow, at most kScrollMaxHeight.
inline constexpr bool kOfferScrolling = true;
inline constexpr double kScrollStartSeconds = 8.0;
inline constexpr double kScrollStartChoices[] = {5.0, 8.0, 15.0};
inline constexpr double kScrollIdleSeconds = 5.0;
inline constexpr double kScrollIdleChoices[] = {3.0, 5.0, 8.0};
inline constexpr int kScrollMaxHeight = 30000;
inline constexpr int kScrollHeightChoices[] = {10000, 20000, 30000};

// Updates. A newer build is looked for at each start and every 12 hours, and again an hour after a check fails. One
// downloaded is installed once nothing is on screen and no key or button has been touched for kUpdateIdleSeconds.
inline constexpr unsigned kUpdateCheckHours = 12;
inline constexpr unsigned kUpdateRetryMinutes = 60;
inline constexpr unsigned kUpdateIdleSeconds = 60;

// Pressing and swiping a thumbnail. Lengths are device independent pixels.
inline constexpr float kPressSlop = 5.0f;
inline constexpr float kSwipeDismissFraction = 0.35f;
inline constexpr float kSwipeDismissVelocity = 900.0f;
inline constexpr float kRubberBand = 0.28f;

// How near the pointer must come to the rubbish bin. "Near" opens the capsule; "hot" draws the card in.
inline constexpr float kBinNearDistance = 170.0f;
inline constexpr float kBinNearHysteresis = 30.0f;
inline constexpr float kBinHotMargin = 16.0f;
inline constexpr float kBinHotMarginEngaged = 38.0f;

// Reading a window by itself, for its region and for scrolling screenshots: how long to wait for its first picture,
// and how long the capture device stays open after the last shot.
inline constexpr unsigned kWindowPictureWaitMs = 500;
inline constexpr unsigned kScrollPictureWaitMs = 1000;
inline constexpr unsigned kCaptureDeviceKeepSeconds = 30;

// Which windows become selector options. Lengths are physical pixels.
inline constexpr int kMinimumWindowExtent = 48;
inline constexpr double kMinimumVisibleFraction = 0.5;
inline constexpr int kSameRectTolerance = 2;
inline constexpr int kTaskbarHiddenThickness = 4;

// Scrolling screenshots. Times are in seconds, and lengths in physical pixels unless they say otherwise.
inline constexpr double kScrollMismatchSeconds = 1.5;  // Content that cannot be stitched for this long ends it early,
inline constexpr double kScrollMismatchWheelSeconds = 4.0;  // or this long with a wheel still turning,
inline constexpr double kScrollWheelActiveSeconds = 0.5;    // as it counts as doing for this long after each notch.
inline constexpr double kScrollResultSeconds = 1.5;    // How long the selector shows the outcome.
inline constexpr double kScrollPartialShare = 0.10;    // An early end still keeps a capture grown by this share.
inline constexpr double kScrollGuardSeconds = 0.25;    // How often an app touched since its shot is checked on.
inline constexpr unsigned kScrollActiveMs = 25;        // Sampling while content moves,
inline constexpr unsigned kScrollRestingMs = 90;       // and while it rests.
inline constexpr unsigned kScrollCatchUpMs = 12;       // While it cannot be lined up.
inline constexpr double kScrollActiveHold = 0.6;
inline constexpr int kScrollMaxPixels = 90'000'000;  // The most a scrolling screenshot may hold, whatever its height.

// How readings are compared.
inline constexpr int kScrollPixelSlack = 6;             // Per color channel, for two readings of a pixel to show the same.
inline constexpr double kScrollReplacedShare = 0.9;     // Changes across this much of an area replace it, rather than animate in it.
inline constexpr int kScrollMinStep = 24;               // Rows a view must move, or stop short of, before it is read: slow and fast scrolls then read alike.

// Device independent pixels.
inline constexpr float kScrollPointerBand = 56.0f;      // Above and below the pointer, where hover effects are taken for granted.
inline constexpr float kScrollBarWidth = 24.0f;         // The widest a scroll bar may be.
inline constexpr float kScrollClusterGap = 48.0f;       // Fixed things nearer than this to each other are one cluster.
inline constexpr float kScrollBottomReach = 64.0f;      // A cluster reaching this near the bottom of the view sits at the bottom.
inline constexpr float kScrollAreaMinWidth = 120.0f;    // The smallest area worth following.
inline constexpr float kScrollAreaMinHeight = 96.0f;
inline constexpr float kScrollHiddenMinHeight = 48.0f;  // How much must be hidden to say content overflows without a scroller.
inline constexpr float kScrollEdgeReach = 8.0f;         // How near the edge of its box content must reach to run on past it.

// What the app says about its content. Nothing else counts, so a window that says nothing, such as a game, has no
// scrolling screenshot.
inline constexpr double kScrollMaxViewPercent = 99.0;   // A scroller showing more than this has nothing left to scroll to.
inline constexpr int kScrollHiddenSetItems = 3;         // Items a list's size must exceed what is rendered by.
inline constexpr double kScrollTextMinShare = 0.15;     // Of the window, for a text document's hidden text to count.
inline constexpr unsigned kScrollDetectTimeoutMs = 1500;
inline constexpr unsigned kScrollDetectRetryMs[] = {150, 350, 700, 1200};  // Some apps build what they tell only once asked.

// The editing panel.
inline constexpr double kEditorZoomStep = 1.2;     // Per wheel notch, and per Ctrl+ or Ctrl-.
inline constexpr float kEditorMaxZoom = 8.0f;      // Screen pixels per picture pixel.
inline constexpr float kEditorMaxFit = 2.0f;       // A small crop is enlarged no further than this to fill the space.
// A crop handle drawn out past the picture's space into the margin widens the view as it goes, so that by the screen's
// edge the whole picture on that side is within reach. The handle stays under the pointer throughout, and the view
// changes only as it moves.
inline constexpr float kEditorEdgeInset = 12.0f;  // How near the screen's edge a handle may come, in device independent pixels.
inline constexpr float kEditorEdgeEase = 1.6f;    // Above 1, the first part of the margin widens the view gently.
inline constexpr unsigned kEditorHeartbeatMs = 400;
inline constexpr unsigned kEditorKeyTimeoutMs = 2000;  // Keys go back to the system once the panel has been silent this long.
// The ruler turns about the place on it under the pointer, and comes to rest on a whole degree, or a tenth with Shift.
// The wheel turns it a degree a notch at an easy pace and up to twelve spun fast, stopping at every 45 degrees on the
// way; with Shift, a tenth of a degree and no stops. Dragged round with the right button, it turns about where it was
// pressed and settles on every 45 degrees near enough.
inline constexpr float kRulerWheelDegrees = 1.0f;
inline constexpr float kRulerWheelFastDegrees = 12.0f;
inline constexpr float kRulerWheelSlow = 6.0f;     // Notches a second, up to which a notch turns the least,
inline constexpr float kRulerWheelFast = 30.0f;    // and from which it turns the most.
inline constexpr double kRulerWheelPause = 0.25;   // Seconds without a notch that end a spin.
inline constexpr float kRulerFineDegrees = 0.1f;
inline constexpr float kChiselStepDegrees = 5.0f;  // Per wheel notch with Shift, turning the highlighter's chisel.
inline constexpr float kRulerSnapDegrees = 2.0f;

// Housekeeping.
inline constexpr unsigned kTickIntervalMs = 40;
inline constexpr int kTaskbarPollTicks = 3;
inline constexpr unsigned kTrimDelayMs = 1500;
inline constexpr unsigned kClipboardRetryMs = 20;
inline constexpr int kClipboardMaxRetries = 25;

}  // namespace sstk::config
