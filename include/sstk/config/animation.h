// Default build settings: how everything moves. Springs are {response, damping}: response is the seconds
// for one undamped oscillation, so smaller is faster, and damping 1 never overshoots while less than 1 does.
// Times are in seconds, and lengths in device independent pixels.
#pragma once

#include "sstk/graphics/motion.h"

namespace sstk::config {

// Capture flash.
inline constexpr double kFlashRise = 0.06;
inline constexpr SpringSpec kFlashFall{0.62f, 1.0f};

// The screenshot flying into the deck.
inline constexpr SpringSpec kFlight{0.50f, 0.86f};
inline constexpr double kFlightHold = 0.02;
inline constexpr double kFlightLanding = 0.45;
inline constexpr double kFlightDecorationDelay = 0.22;
inline constexpr double kBaseFadeDelay = 0.13;
inline constexpr double kCrispFlightDelay = 0.26;
inline constexpr double kFullReleaseDelay = 0.45;

// The deck.
inline constexpr SpringSpec kReflow{0.42f, 0.86f};
inline constexpr SpringSpec kMorph{0.36f, 0.86f};
inline constexpr SpringSpec kMorphFade{0.24f, 1.0f};
inline constexpr double kCrispMorphDelay = 0.02;
inline constexpr SpringSpec kExit{0.38f, 1.0f};
inline constexpr float kExitOvershoot = 48.0f;
inline constexpr SpringSpec kSnapBack{0.34f, 0.82f};
inline constexpr SpringSpec kFade{0.16f, 1.0f};
inline constexpr SpringSpec kQuickFade{0.09f, 1.0f};

// The region selector.
inline constexpr SpringSpec kCapsuleEnter{0.42f, 0.78f};
inline constexpr SpringSpec kCapsuleLeave{0.26f, 1.0f};
inline constexpr double kCapsuleEnterDelay = 0.14;
inline constexpr float kCapsuleRise = 10.0f;
inline constexpr SpringSpec kPillLeading{0.24f, 0.80f};
inline constexpr SpringSpec kPillTrailing{0.34f, 0.84f};
inline constexpr SpringSpec kCapsuleResize{0.42f, 0.74f};  // The width, as labels come and go.
inline constexpr SpringSpec kSegmentSlide{0.34f, 0.82f};
inline constexpr double kLabelDelay = 0.05;

// The scrolling screenshot on the selector: the pill gathers into a breathing dot, and the outcome pops in.
inline constexpr SpringSpec kPillMorph{0.40f, 0.80f};
inline constexpr double kBreathDelay = 0.38;
inline constexpr float kBreathHertz = 0.75f;
inline constexpr float kBreathLow = 0.30f;
inline constexpr SpringSpec kResultPop{0.40f, 0.62f};
inline constexpr float kResultPopFrom = 0.45f;
inline constexpr double kResultReturnDelay = 0.06;

// The thumbnail following a scrolling screenshot as it grows.
inline constexpr SpringSpec kScrollFollow{0.26f, 1.0f};

// The thumbnail in the air.
inline constexpr float kMaxFrameTime = 0.05f;
inline constexpr float kDragScale = 0.72f;
inline constexpr SpringSpec kDragLift{0.36f, 0.72f};
inline constexpr SpringSpec kDragCatchUp{0.16f, 1.0f};
inline constexpr SpringSpec kDragTilt{0.46f, 0.50f};
inline constexpr float kDragTiltMaxDegrees = 2.6f;
inline constexpr float kDragTiltPerSpeed = 2.6f / 2600.0f;  // Degrees per DIP/s of horizontal speed.
inline constexpr float kDragSpeedSmoothing = 0.035f;
inline constexpr float kDragShadowRest = 0.78f;
inline constexpr float kDragShadowDrop = 5.0f;
inline constexpr float kDragLandingZone = 44.0f;
inline constexpr SpringSpec kFlyHome{0.52f, 0.80f};

// A drop that lands.
inline constexpr SpringSpec kDropVanish{0.30f, 1.0f};
inline constexpr float kDropVanishShrink = 0.20f;
inline constexpr float kDropDriftDecay = 16.0f;
inline constexpr float kDropShadowFade = 1.8f;
inline constexpr SpringSpec kDropBadgeIn{0.32f, 0.54f};
inline constexpr SpringSpec kDropBadgeOut{0.15f, 1.0f};
inline constexpr float kDropBadgeGrow = 0.22f;

// Being drawn into the rubbish bin and back out.
inline constexpr float kBinStretch = 0.45f;  // 0 shrinks the card evenly into the bin; 1 draws it out into a long funnel.
inline constexpr float kBinNeck = 24.0f;     // Wider keeps the card from pinching on its way in.
inline constexpr SpringSpec kBinPull{0.42f, 0.88f};
inline constexpr SpringSpec kBinSwallow{0.30f, 1.0f};
inline constexpr float kBinPullKick = 3.0f;
inline constexpr float kBinPullKickPerSpeed = 0.0012f;  // Per DIP/s of pointer speed.
inline constexpr float kBinPullKickMax = 6.0f;
inline constexpr float kBinMagnetFrom = 0.35f;  // How close the pointer must be, from 0 to 1, for the card to feel the bin.
inline constexpr float kBinMagnetPull = 0.14f;  // How far that draws the card in by the time the pointer arrives.
inline constexpr float kBinInsideAt = 0.85f;
inline constexpr float kBinGulpAt = 0.90f;
inline constexpr double kBinGulpHold = 0.30;
inline constexpr float kBinHideMargin = 0.05f;
inline constexpr float kBinShadowFade = 7.0f;
inline constexpr float kBinMeshCells = 170.0f;

// The rubbish bin's capsule and icon.
inline constexpr SpringSpec kBinMorph{0.34f, 0.84f};
inline constexpr SpringSpec kBinLid{0.26f, 0.58f};
inline constexpr SpringSpec kBinLidAim{0.30f, 0.62f};
inline constexpr SpringSpec kBinLidSlam{0.18f, 0.62f};
inline constexpr float kBinLidNearOpen = 0.34f;
inline constexpr float kBinLidTiltDegrees = 40.0f;
inline constexpr float kBinLidFullAimDegrees = 55.0f;
inline constexpr float kBinLidRiseAbove = 3.2f;  // In the icon's 24-unit grid, as are the next two.
inline constexpr float kBinLidRiseAside = 0.6f;
inline constexpr float kBinLidSlide = 0.9f;
inline constexpr float kBinLidClosedPastMin = -0.12f;
inline constexpr SpringSpec kBinCan{0.30f, 0.52f};
inline constexpr float kBinCanWidening = 0.55f;
inline constexpr float kBinCanSquashMax = 0.16f;
inline constexpr float kBinInsideImpulse = 2.2f;
inline constexpr float kBinOutsideImpulse = -1.6f;
inline constexpr float kBinGulpImpulse = 3.4f;

// The editing panel: the picture opening out of the thumbnail or the screen, settling back into the deck, and every
// change of view in between.
inline constexpr SpringSpec kEditorOpen{0.50f, 0.90f};
inline constexpr SpringSpec kEditorLand{0.46f, 0.92f};
inline constexpr SpringSpec kEditorView{0.42f, 1.0f};
inline constexpr SpringSpec kEditorZoom{0.20f, 1.0f};
inline constexpr SpringSpec kEditorFade{0.24f, 1.0f};
inline constexpr SpringSpec kEditorPress{0.16f, 0.90f};
inline constexpr float kEditorPressScale = 0.92f;
inline constexpr double kEditorChromeDelay = 0.12;
inline constexpr double kEditorOutsideDelay = 0.10;
inline constexpr double kEditorRefitDelay = 0.10;  // After a crop handle is let go, before the crop is fitted to the space.
inline constexpr double kEditorSharpDelay = 0.05;  // After the view comes to rest, before it is sharpened.
inline constexpr float kRulerGlide = 0.06f;        // Seconds the ruler takes to come most of the way to where the wheel sent it.
inline constexpr double kRulerPivotLinger = 0.8;   // Seconds the ring at its pivot stays after it stops turning.
inline constexpr float kEditorChromeRise = 10.0f;
inline constexpr SpringSpec kEditorToolbar{0.40f, 0.86f};
inline constexpr SpringSpec kToolbarGrip{0.30f, 0.50f};  // The grip stretching under a press and back, springing past.
inline constexpr SpringSpec kToolbarLift{0.34f, 0.60f};
inline constexpr float kToolbarLiftScale = 1.025f;       // The toolbar held by its grip.
inline constexpr SpringSpec kToolLift{0.30f, 0.72f};
inline constexpr SpringSpec kPopover{0.26f, 0.84f};
inline constexpr float kPopoverFrom = 0.94f;
// AI erase.
inline constexpr float kLightSweep = 5.0f;        // Seconds for the sheen to run once round the edge,
inline constexpr float kLightWorkSweep = 2.2f;    // and while it is erased.
inline constexpr float kLightFlare = 0.6f;        // Seconds over which what was just painted settles from its flare.
inline constexpr float kLightFade = 0.14f;        // Seconds for the light to come most of the way in or out.
inline constexpr float kLightWork = 0.45f;        // Seconds for it to change into the look of erasing and back.
inline constexpr float kChargeEase = 0.40f;       // Seconds the light filling it takes to catch up with the erase.
inline constexpr double kLightSettle = 0.08;      // After the view comes to rest, before the light is drawn for it again.
inline constexpr double kLightLead = 0.05;        // While the view moves, its layer is laid for where it will be this soon.
inline constexpr float kEraseRimTurn = 3.2f;      // The button's rim, a turn in this many seconds,
inline constexpr float kEraseRimWorkTurn = 1.2f;  // and while it erases.
inline constexpr SpringSpec kEraseButton{0.36f, 0.78f};
inline constexpr float kEraseButtonFrom = 0.86f;
inline constexpr float kToolGlowHertz = 0.5f;     // The chosen AI eraser's glow breathing.
inline constexpr float kToolGlowLow = 0.55f;
inline constexpr float kRevealFinish = 0.45f;     // Done, the light takes on the rest of its progress over this long,
inline constexpr float kRevealHold = 0.30f;       // holds full this long,
inline constexpr float kRevealTime = 1.25f;       // and gives way to the erased picture from the middle out over this long,
inline constexpr float kParticleLife = 0.80f;     // its particles flying for this long and up to half as long again;
inline constexpr float kRevealSettle = 0.25f;     // then, laid into the picture, the erased picture's copy in the light fades.
inline constexpr SpringSpec kEditorToBin{0.40f, 0.94f};
inline constexpr float kEditorBinScale = 0.22f;  // Of the screen's height, the picture's height on its way into the bin.
inline constexpr double kEditorBinPullDelay = 0.16;

// The setup and About window.
inline constexpr SpringSpec kSetupHover{0.20f, 1.0f};
inline constexpr SpringSpec kSetupPress{0.18f, 0.90f};
inline constexpr float kSetupPressScale = 0.97f;
inline constexpr SpringSpec kSetupMorph{0.44f, 0.86f};  // A button folding into its progress bar and back.
inline constexpr SpringSpec kSetupProgress{0.55f, 1.0f};
inline constexpr SpringSpec kSetupFade{0.26f, 1.0f};
inline constexpr double kSetupStepMinimum = 0.65;  // Each step shows at least this long, however fast it really was.
inline constexpr double kSetupFinishHold = 0.30;   // The full bar stays this long before it turns back into a button.
inline constexpr SpringSpec kCloseHoverFade{0.14f, 1.0f};

// The About window opening into Settings: the window grows to its new size as the icon, title and version settle into
// the corner, the About window's lines give way, and the sections and page rise in, one after another.
inline constexpr SpringSpec kSettingsOpen{0.58f, 0.92f};
inline constexpr SpringSpec kSettingsLeave{0.22f, 1.0f};
inline constexpr float kSettingsLeaveScale = 0.96f;
inline constexpr SpringSpec kSettingsArrive{0.46f, 0.90f};
inline constexpr double kSettingsArriveDelay = 0.16;
inline constexpr double kSettingsStagger = 0.03;    // Between one section rising and the next.
inline constexpr double kSettingsPageDelay = 0.08;  // After the first section, the page.
inline constexpr float kSettingsRise = 14.0f;
inline constexpr SpringSpec kSettingsTheme{0.30f, 1.0f};  // Drawn again in another theme, the window cross-fades.
inline constexpr double kSettingsRedrawDelay = 0.22;      // A theme chosen, its pill slides home before that.
// Inside Settings.
inline constexpr SpringSpec kSectionLeading{0.26f, 0.84f};
inline constexpr SpringSpec kSectionTrailing{0.36f, 0.86f};
inline constexpr SpringSpec kPageFade{0.18f, 1.0f};
inline constexpr SpringSpec kPageEnter{0.36f, 0.92f};
inline constexpr float kPageRise = 8.0f;
inline constexpr SpringSpec kSwitchLeading{0.22f, 0.78f};
inline constexpr SpringSpec kSwitchTrailing{0.32f, 0.84f};
inline constexpr SpringSpec kSwitchColor{0.20f, 1.0f};
inline constexpr SpringSpec kPathFade{0.24f, 1.0f};  // A description that changes, as a path or an example does.
inline constexpr SpringSpec kPageScroll{0.30f, 1.0f};
inline constexpr SpringSpec kToolSlide{0.30f, 0.86f};  // Markup tools making room for the one carried,
inline constexpr SpringSpec kToolSettle{0.34f, 0.80f};  // and that one settling where it was let go.

}  // namespace sstk::config
