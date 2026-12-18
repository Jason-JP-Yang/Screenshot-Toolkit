// Default build settings: sizes, spacing, and type. Lengths are device independent pixels.
#pragma once

namespace sstk::config {

// Thumbnail deck.
inline constexpr float kCardMaxHeight = 160.0f;
inline constexpr float kCardMaxWidth = 340.0f;
inline constexpr float kEdgeMargin = 16.0f;
inline constexpr float kCardRadius = 12.0f;
inline constexpr float kCardBorder = 2.0f;
inline constexpr float kDeckPeek = 9.0f;
inline constexpr float kDeckShrinkPerLevel = 0.055f;
inline constexpr int kDeckVisibleBehind = 2;
// Plane a region switch passes over with no picture there, beside a window or scrolling screenshot reaching past the
// screen, shows the pictures around it carried over and blurred: this many cells along its longer side, blurred
// across this many.
inline constexpr int kBackfillCells = 64;
inline constexpr int kBackfillBlur = 2;

// Region selector.
inline constexpr float kCapsuleGap = 10.0f;
inline constexpr float kSegmentWidth = 38.0f;
inline constexpr float kSegmentHeight = 28.0f;
inline constexpr float kCapsulePadding = 3.0f;
inline constexpr int kFrostDownscale = 8;
inline constexpr float kFrostWidth = 640.0f;  // Wide enough for the widest selector.

// The selected option's label, and the states of a scrolling screenshot. Gaps measure between what is visibly drawn.
inline constexpr float kCapsuleFontSize = 13.0f;
inline constexpr float kLabelGap = 6.0f;
inline constexpr float kKeycapHeight = 15.0f;
inline constexpr float kKeycapGap = 2.5f;
inline constexpr float kKeycapTextGap = 5.0f;
inline constexpr float kShortcutGap = 8.0f;  // Between an option's name and the keycaps that start it.
inline constexpr float kRecordingDot = 8.0f;
inline constexpr float kStatusIconSize = 14.0f;
inline constexpr float kStatusGap = 8.0f;
inline constexpr float kFinishHintGap = 14.0f;
inline constexpr wchar_t kLabelFullscreen[] = L"Fullscreen";
inline constexpr wchar_t kLabelWindow[] = L"Window";
inline constexpr wchar_t kLabelNoTaskbar[] = L"No Taskbar";
inline constexpr wchar_t kLabelScrolling[] = L"Scrolling Screenshot";  // Offered, the keycaps of the scroll chord follow.
inline constexpr wchar_t kRecordingWaiting[] = L"Scroll to capture";
inline constexpr wchar_t kRecordingActive[] = L"Recording";
inline constexpr wchar_t kRecordingFinish[] = L"to finish";
inline constexpr wchar_t kResultSucceeded[] = L"Scrolling Screenshot Saved";
inline constexpr wchar_t kResultPartial[] = L"Stopped Early, Saved";
inline constexpr wchar_t kResultFailed[] = L"Scrolling Screenshot Failed";

// A thumbnail growing with a scrolling screenshot keeps its width, and stops growing at the lower of these.
inline constexpr float kScrollCardMaxHeight = 460.0f;
inline constexpr float kScrollCardMaxShare = 0.5f;  // Of the screen height left free by the taskbar.

// The badge on a thumbnail in the air.
inline constexpr float kDropBadgeSize = 22.0f;

// Rubbish bin. The insets measure to what is visibly drawn, not to the bitmaps carrying it.
inline constexpr float kBinHeight = 38.0f;
inline constexpr float kBinMargin = 18.0f;
inline constexpr float kBinIconSize = 20.0f;
inline constexpr float kBinFontSize = 14.0f;
inline constexpr float kBinTextGap = 7.5f;
inline constexpr float kBinTextInset = 13.5f;
inline constexpr wchar_t kBinLabel[] = L"Rubbish Bin";

// The editing panel's controls along the top, and the space the picture is fitted into.
inline constexpr float kEditorMargin = 16.0f;         // From the screen's edges to the controls.
inline constexpr float kEditorButton = 40.0f;         // A round button, and each cell of a cluster.
inline constexpr float kEditorIcon = 20.0f;
inline constexpr float kEditorControlGap = 10.0f;
inline constexpr float kEditorPictureTop = 22.0f;     // From the controls to the picture,
inline constexpr float kEditorPictureSide = 40.0f;    // from the screen's sides,
inline constexpr float kEditorPictureBottom = 22.0f;  // and from the toolbar.
inline constexpr float kEditorCornerArm = 22.0f;      // The crop frame's handles.
inline constexpr float kEditorEdgeArm = 30.0f;
inline constexpr float kEditorHandleWidth = 4.0f;
inline constexpr float kEditorFrameLine = 1.0f;
inline constexpr float kEditorCornerReach = 26.0f;    // How near the pointer must be to take a handle.
inline constexpr float kEditorEdgeReach = 16.0f;
inline constexpr float kEditorMinCrop = 28.0f;        // The smallest crop, on screen.
inline constexpr float kEditorPressSlop = 4.0f;
inline constexpr float kEditorBrushCursorMin = 6.0f;
// The brush's preview: a white ring in a soft dark halo along the edge of the mark the tool lays, a dot at its center.
inline constexpr float kBrushCursorRing = 1.4f;
inline constexpr float kBrushCursorHalo = 1.3f;   // Dark on each side of the ring and around the dot.
inline constexpr float kBrushCursorDot = 1.3f;    // The dot's radius.
inline constexpr float kBrushCursorDotFrom = 6.0f;  // The least radius of the ring that has room for the dot.
// Pixels across, past which the ring is drawn over the picture rather than as the pointer, which may not show so large.
inline constexpr int kBrushCursorLargest = 256;

// The markup toolbar, and its popovers.
inline constexpr float kToolbarHeight = 106.0f;
inline constexpr float kToolbarRadius = 34.0f;
inline constexpr float kToolbarPadding = 20.0f;
inline constexpr float kToolCell = 44.0f;
inline constexpr float kToolArtWidth = 30.0f;
inline constexpr float kToolArtHeight = 106.0f;
inline constexpr float kToolRest = 34.0f;    // From the toolbar's edge, past the grip, to a resting tool's tip.
inline constexpr float kToolGlowPad = 14.0f;  // Room around the AI eraser for its glow.
inline constexpr float kToolRaise = 15.0f;   // The chosen tool stands this much higher,
inline constexpr float kToolHover = 3.5f;    // and one under the pointer this much.
inline constexpr float kSwatch = 29.0f;
inline constexpr float kSwatchGap = 10.0f;
inline constexpr float kSwatchRing = 2.2f;
inline constexpr float kToolbarSection = 22.0f;  // Between the tools, the colors, and the button that folds the toolbar away.
inline constexpr float kToolbarFold = 34.0f;
// The grip, a short line in the middle of the edge the tools point to, which alone carries the toolbar.
inline constexpr float kToolbarGripLength = 36.0f;
inline constexpr float kToolbarGripThickness = 4.0f;
inline constexpr float kToolbarGripHeldLength = 48.0f;  // Stretched and thickened while held.
inline constexpr float kToolbarGripHeldThickness = 7.0f;
inline constexpr float kToolbarGripInset = 9.0f;   // From the edge to its middle.
inline constexpr float kToolbarGripReach = 84.0f;  // A press takes hold of it within this length,
inline constexpr float kToolbarGripDepth = 20.0f;  // and this far in from the edge.
inline constexpr float kToolbarGrid = 96.0f;       // About this far apart, the places a carried toolbar settles on.
inline constexpr float kToolbarSideReach = 48.0f;  // Let go within the toolbar's depth and this of a side, it stands along it.
inline constexpr float kToolbarTopGap = 12.0f;     // From the controls along the top to the highest place for the toolbar.
inline constexpr float kMarkupButton = 65.0f;
inline constexpr float kMarkupButtonTool = 0.70f;  // The tool in the folded button, against its size in the toolbar.
inline constexpr float kPopoverGap = 10.0f;
inline constexpr float kPopoverRadius = 20.0f;
inline constexpr float kPopoverPadding = 12.0f;
inline constexpr float kWidthCell = 46.0f;
inline constexpr float kOpacityTrack = 28.0f;
inline constexpr float kOpacityThumb = 26.0f;
inline constexpr float kModeHeight = 32.0f;
inline constexpr float kGridCell = 20.0f;
inline constexpr int kGridColumns = 12;
inline constexpr int kGridRows = 10;
inline constexpr float kRulerWidth = 80.0f;
inline constexpr float kRulerTick = 4.0f;          // Between the ruler's marks, every fifth and tenth longer.
inline constexpr float kRulerSnap = 26.0f;  // A stroke starting this near the ruler's edge runs along it.
inline constexpr float kRulerPivot = 6.0f;         // The radius of the ring where it turns.
inline constexpr float kRulerLever = 24.0f;        // Turned by hand, the pointer turns nothing nearer the pivot than this.
inline constexpr float kRulerLabelGap = 48.0f;     // Along the ruler from the pivot to the angle's readout,
inline constexpr float kRulerLabelMargin = 40.0f;  // which stays this far within the screen.
inline constexpr float kEditorFontSize = 13.0f;
inline constexpr float kRulerFontSize = 15.0f;
// A tool's opacity, printed on its barrel below 100, in a heavy cut that reads at this small size.
inline constexpr float kToolLabelSize = 10.5f;
inline constexpr const wchar_t* kToolLabelFaces[] = {L"Segoe UI Variable Display", L"Segoe UI"};
inline constexpr int kToolLabelWeight = 700;
inline constexpr float kToolLabelInk = 0.85f;
inline constexpr wchar_t kLabelCustom[] = L"Custom";
inline constexpr wchar_t kLabelPixelEraser[] = L"Pixel Eraser";
inline constexpr wchar_t kLabelObjectEraser[] = L"Object Eraser";
// The AI eraser's popover while its extension isn't ready: its name, where it stands, and a button on to Settings.
inline constexpr float kExtensionLine = 20.0f;
inline constexpr float kExtensionButton = 32.0f;
inline constexpr wchar_t kLabelAiEraser[] = L"AI eraser";
inline constexpr wchar_t kLabelExtensionSize[] = L"%.1f GB extension";
inline constexpr wchar_t kLabelDownloading[] = L"Downloading %d%%";
inline constexpr wchar_t kLabelRuntimeMissing[] = L"Runtime package is missing";
inline constexpr wchar_t kLabelModelMissing[] = L"Model is missing";
inline constexpr wchar_t kLabelGetExtension[] = L"Get Extension";
inline constexpr wchar_t kLabelOpenSettings[] = L"Open Settings";

// AI erase: the button beside the toolbar once something is painted, the light around what is painted, and the old
// picture breaking up as the erased one comes through. Lengths on screen.
inline constexpr float kEraseButtonHeight = 40.0f;
inline constexpr float kEraseButtonRim = 1.6f;
inline constexpr float kEraseButtonSide = 15.0f;  // From each end to what it shows.
inline constexpr float kEraseButtonIcon = 18.0f;
inline constexpr float kEraseButtonGap = 7.0f;    // Between the icon and the label.
inline constexpr float kEraseButtonFontSize = 14.0f;
inline constexpr float kEraseButtonGlow = 8.0f;   // The blur of the colored glow beneath it.
inline constexpr wchar_t kLabelErase[] = L"Erase";
inline constexpr wchar_t kLabelErasing[] = L"Erasing";
// The light over what is painted, drawn by the graphics card: half the edge's width, the glow past it near and far over
// a dark picture, the glow within it, and the size of the flowing light's features on the picture as shown at 100%.
inline constexpr float kLightEdge = 0.65f;
inline constexpr float kLightBloomNear = 2.5f;
inline constexpr float kLightBloomFar = 8.0f;
inline constexpr float kLightInner = 3.5f;
inline constexpr float kLightGrain = 110.0f;
inline constexpr float kLightFlareSoft = 10.0f;  // How far a fresh sweep's flare fades out across its edge.
// Motes drifting within, in three sizes: the cells each kind is scattered over, and its size.
inline constexpr float kLightDustCell = 7.0f;
inline constexpr float kLightDustSize = 0.65f;
inline constexpr float kLightMoteCell = 18.0f;
inline constexpr float kLightMoteSize = 1.15f;
inline constexpr float kLightSparkCell = 48.0f;
inline constexpr float kLightSparkSize = 2.6f;
inline constexpr float kLightReach = 40.0f;        // How far its distances are kept past what is painted, at the first view.
inline constexpr float kLightMargin = 0.25f;       // Of the screen, how far past what shows its layer reaches while the view moves,
inline constexpr float kLightRestMargin = 0.08f;   // and at rest.
inline constexpr int kLightBudget = 12000000;      // Pixels the light is drawn in at most; past that it is drawn coarser,
inline constexpr int kFieldBudget = 2000000;       // the cells its distances are kept in,
inline constexpr int kBackdropBudget = 300000;     // and the pixels of the picture it takes its tone from.
inline constexpr float kParticleTravel = 90.0f;    // How far a particle of the reveal flies at most.
inline constexpr int kParticleBudget = 40000;
inline constexpr float kParticleSpacing = 2.6f;    // On screen, about one particle to a square this wide.

// Type, tried in order. Windows 11's display cut is tighter and cleaner, and older systems have only the static face.
inline constexpr const wchar_t* kLabelFaces[] = {L"Segoe UI Variable Display Semib", L"Segoe UI Semibold"};
inline constexpr float kLabelWeight = 0.92f;  // Below 1 thickens light text on a saturated body.

// The setup and About window: the icon, the title, two lines under it, and wide buttons.
inline constexpr float kSetupWidth = 320.0f;
inline constexpr float kSetupLogoTop = 24.0f;
inline constexpr float kSetupLogoSize = 72.0f;
inline constexpr float kSetupTitleGap = 22.0f;      // From the icon to the top of the title's capitals.
inline constexpr float kSetupTitleSize = 26.0f;
inline constexpr float kSetupLineSize = 13.0f;
inline constexpr float kSetupFirstLineGap = 25.0f;  // Between the title's baseline and the first line's.
inline constexpr float kSetupLineGap = 19.0f;       // Between the two lines' baselines.
inline constexpr float kSetupButtonGap = 26.0f;     // From the last baseline to the first button.
inline constexpr float kSetupButtonWidth = 248.0f;
inline constexpr float kSetupButtonHeight = 36.0f;
inline constexpr float kSetupButtonSpacing = 8.0f;
inline constexpr float kSetupButtonFontSize = 14.0f;
inline constexpr float kSetupBottom = 34.0f;
// Buttons and choices, here and in Settings, are rectangles with soft corners.
inline constexpr float kControlRadius = 6.0f;
inline constexpr float kSetupProgressHeight = 4.0f;  // A button folds into a bar this thick while it works.
inline constexpr float kSetupFocusGap = 3.0f;        // Between a button and the ring the keyboard puts around it.
inline constexpr float kSetupFocusStroke = 2.0f;
inline constexpr const wchar_t* kSetupTitleFaces[] = {L"Sitka Heading", L"Sitka Display", L"Sitka", L"Georgia"};
inline constexpr const wchar_t* kSetupTextFaces[] = {L"Segoe UI Variable Text", L"Segoe UI"};
inline constexpr wchar_t kSetupTitleUpright[] = L"Screenshot ";
inline constexpr wchar_t kSetupTitleItalic[] = L"Toolkit";
inline constexpr wchar_t kSetupCaptionInstall[] = L"Screenshot Toolkit Setup";
inline constexpr wchar_t kSetupCaptionUninstall[] = L"Uninstall Screenshot Toolkit";
inline constexpr wchar_t kSetupCaptionAbout[] = L"About Screenshot Toolkit";
inline constexpr wchar_t kSetupInstall[] = L"Quick Install";
inline constexpr wchar_t kSetupUninstall[] = L"Uninstall";
inline constexpr wchar_t kSetupRestart[] = L"Quick Restart";
inline constexpr wchar_t kSetupQuit[] = L"Quit";
inline constexpr wchar_t kSetupCheckUpdates[] = L"Check for Updates";
inline constexpr wchar_t kSetupChecking[] = L"Checking for updates";
inline constexpr wchar_t kSetupDownloading[] = L"Downloading";  // The build's name follows, as on the next three.
inline constexpr wchar_t kSetupUpdating[] = L"Installing";
inline constexpr wchar_t kSetupUpdatedTo[] = L"Updated to";
inline constexpr wchar_t kSetupUpToDate[] = L"You have the newest build";
inline constexpr wchar_t kSetupUpdateFailed[] = L"Couldn't update";
inline constexpr wchar_t kSetupNoService[] = L"The Screenshot Toolkit service isn't running.";
inline constexpr wchar_t kSetupDone[] = L"Done";
inline constexpr wchar_t kSetupClose[] = L"Close";
inline constexpr wchar_t kSetupInstalling[] = L"Installing";
inline constexpr wchar_t kSetupUninstalling[] = L"Uninstalling";
inline constexpr wchar_t kSetupInstalled[] = L"Installed";  // The version installed follows.
inline constexpr wchar_t kSetupInstalledHint[] = L"Press PrintScreen to take a screenshot";
inline constexpr wchar_t kSetupOpenPanel[] = L"Open the Panel";  // A switch under Done, which on opens Settings.
inline constexpr wchar_t kSetupUninstalled[] = L"Uninstalled";
inline constexpr wchar_t kSetupUninstalledHint[] = L"Sorry to see you go. Hope to see you again.";
inline constexpr wchar_t kSetupInstallFailed[] = L"Not installed";
inline constexpr wchar_t kSetupUninstallFailed[] = L"Not uninstalled";
inline constexpr wchar_t kSetupRunning[] = L"Running";
inline constexpr wchar_t kSetupStopped[] = L"Not running";
inline constexpr wchar_t kSetupRestarting[] = L"Restarting";
inline constexpr wchar_t kSetupQuitting[] = L"Quitting";
inline constexpr wchar_t kSetupSettings[] = L"Settings";

// The window draws its own frame: a band along the top that carries it, and the close button in its corner. Windows 11
// rounds its corners, which the move into Settings draws itself while it runs.
inline constexpr float kCaptionHeight = 32.0f;
inline constexpr float kCloseWidth = 46.0f;
inline constexpr float kCloseHeight = 32.0f;
inline constexpr float kCloseGlyph = 10.0f;
inline constexpr float kCloseStroke = 1.0f;
inline constexpr float kWindowRadius = 8.0f;

// Settings, which the About window opens into, centered on its screen: a share of the work area, no wider than the
// aspect allows, and no smaller than the least size unless the screen is.
inline constexpr float kSettingsWidthShare = 0.66f;
inline constexpr float kSettingsHeightShare = 0.74f;
inline constexpr float kSettingsMaxAspect = 1.7f;
inline constexpr float kSettingsMinWidth = 860.0f;
inline constexpr float kSettingsMinHeight = 600.0f;
inline constexpr float kSettingsMaxShare = 0.94f;
// Settings can be made any size down to this, by its edges, which take the pointer this far in.
inline constexpr float kSettingsLeastWidth = 760.0f;
inline constexpr float kSettingsLeastHeight = 480.0f;
inline constexpr float kResizeEdge = 6.0f;
inline constexpr float kResizeCorner = 14.0f;
// Back to the About window: the heading takes a click, under a veil this far around it, and so does an arrow beside
// the close button, drawn as the close button is.
inline constexpr float kHeadingPad = 6.0f;
inline constexpr float kBackGlyph = 10.0f;
// The heading in its top-left corner: the icon, its tile in line with the sections' left edge, and beside it the title
// over the version. The band it sits in carries the window.
inline constexpr float kHeaderTop = 20.0f;
inline constexpr float kHeaderLogo = 40.0f;
inline constexpr float kHeaderGap = 12.0f;
inline constexpr float kHeaderTitleSize = 21.0f;
inline constexpr float kHeaderTitleBaseline = 18.0f;  // From the icon's top, as is the next.
inline constexpr float kHeaderLineSize = 12.0f;
inline constexpr float kHeaderLineBaseline = 36.0f;
inline constexpr float kHeaderBand = 68.0f;
// The sections down the left side, at least as wide as the heading, the first level with the page's first subheading.
inline constexpr float kSectionsLeft = 16.0f;
inline constexpr float kSectionsTop = 76.0f;
inline constexpr float kSectionsWidth = 200.0f;
inline constexpr float kSectionHeight = 34.0f;
inline constexpr float kSectionGap = 2.0f;
inline constexpr float kSectionIcon = 16.0f;
inline constexpr float kSectionIconLeft = 12.0f;
inline constexpr float kSectionTextGap = 10.0f;
inline constexpr float kSectionFontSize = 13.0f;
inline constexpr float kSectionRadius = 6.0f;
// The page of the chosen section, past a hairline that parts it from the sections. Its title stands in the band, in the
// labels' semibold display face, its capitals level with the middle of the icon's tile. Below, it scrolls under the band,
// fading out as it goes under: subheadings in the same face over cards of rows, each row a title over a few grey lines
// that say what it does, and its control at the right.
inline constexpr float kPageGap = 24.0f;       // From the sections to the page, the hairline halfway.
inline constexpr float kPageRight = 20.0f;
inline constexpr float kPageMaxWidth = 820.0f;
inline constexpr float kPageTop = kSectionsTop;
inline constexpr float kPageBottom = 28.0f;
inline constexpr float kPageTitleSize = 26.0f;
inline constexpr float kScrollFade = 24.0f;    // How far under the band the page fades out, once it is scrolled.
inline constexpr float kSubheadingSize = 15.0f;
inline constexpr float kSubheadingHeight = 34.0f;  // Its band, its capitals in the middle, the card right under it.
inline constexpr float kGroupRadius = 8.0f;
inline constexpr float kGroupGap = 14.0f;          // From a card to the next subheading.
inline constexpr float kRowHeight = 44.0f;         // A row with no description.
inline constexpr float kRowPadding = 12.0f;        // Above the title and below the description.
inline constexpr float kRowTitleLine = 18.0f;
inline constexpr float kRowTextSize = 12.0f;
inline constexpr float kRowTextLine = 16.0f;
inline constexpr float kRowTextGap = 28.0f;        // From the description's longest line to the control.
inline constexpr float kRowInset = 16.0f;
inline constexpr float kRowFontSize = 13.0f;
inline constexpr float kControlFontSize = 13.0f;
inline constexpr float kWheelStep = 72.0f;         // Scrolled per wheel notch.
inline constexpr float kScrollThumbWidth = 4.0f;
inline constexpr float kScrollThumbInset = 5.0f;   // From the window's right edge.
inline constexpr float kScrollThumbLeast = 32.0f;
// A hotkey's field shows its keys as keycaps, and while it waits for new ones, a prompt.
inline constexpr float kHotkeyWidth = 176.0f;
inline constexpr float kHotkeyCap = 20.0f;
inline constexpr float kHotkeyCapGap = 4.0f;
// A markup tool's row is carried by its grip.
inline constexpr float kGripSize = 16.0f;
inline constexpr float kGripGap = 10.0f;
inline constexpr float kToolDragSlop = 4.0f;
inline constexpr float kControlHeight = 28.0f;  // Of every button and choice.
inline constexpr float kSwitchWidth = 40.0f;
inline constexpr float kSwitchHeight = 20.0f;
inline constexpr float kSwitchKnob = 14.0f;
inline constexpr float kSwitchRadius = 5.0f;    // The knob's corners follow it, less the gap around the knob.
inline constexpr float kSwitchStretch = 4.0f;   // The knob widens this much while pressed.
inline constexpr float kChoicePadding = 2.0f;
inline constexpr float kChoiceInset = 12.0f;    // From a choice's label to its edges.
inline constexpr float kButtonWidth = 96.0f;    // All buttons share one width: this, or what the longest label needs.
inline constexpr float kButtonInset = 12.0f;
inline constexpr float kButtonGap = 8.0f;
inline constexpr wchar_t kSettingsCaption[] = L"Screenshot Toolkit Settings";
inline constexpr wchar_t kSectionGeneral[] = L"General";
inline constexpr wchar_t kSectionCapture[] = L"Capture";
inline constexpr wchar_t kSectionEditor[] = L"Editor";
inline constexpr wchar_t kSectionHotkeys[] = L"Hotkeys";
inline constexpr wchar_t kSectionExtensions[] = L"Extensions";
// Subheadings.
inline constexpr wchar_t kHeadAppearance[] = L"Appearance";
inline constexpr wchar_t kHeadRunning[] = L"Running";
inline constexpr wchar_t kHeadUpdates[] = L"Updates";
inline constexpr wchar_t kHeadDanger[] = L"Danger zone";
inline constexpr wchar_t kHeadKeys[] = L"Screenshot keys";
inline constexpr wchar_t kHeadTaking[] = L"Taking a screenshot";
inline constexpr wchar_t kHeadThumbnails[] = L"Thumbnails";
inline constexpr wchar_t kHeadParts[] = L"Choosing a part";
inline constexpr wchar_t kHeadScrolling[] = L"Scrolling screenshots";
inline constexpr wchar_t kHeadSaving[] = L"Saving";
inline constexpr wchar_t kHeadTools[] = L"Markup tools";
inline constexpr wchar_t kHeadEraser[] = L"AI eraser";
inline constexpr wchar_t kHeadEditor[] = L"Editor";
// Rows, and what they say they do. {} stands for a value or a hotkey, filled in as the row is drawn.
inline constexpr wchar_t kRowTheme[] = L"Theme";
inline constexpr wchar_t kDescTheme[] = L"System follows the light or dark mode Windows uses for apps.";
inline constexpr wchar_t kDescRunning[] =
    L"Waits in the background for your screenshot keys, and starts when you sign in. After Quit it stays off until Quick "
    L"Restart or your next sign-in.";
inline constexpr wchar_t kDescUpdates[] = L"New builds come from the project's releases on GitHub.";
inline constexpr wchar_t kRowAutoUpdate[] = L"Install updates automatically";
inline constexpr wchar_t kDescAutoUpdate[] =
    L"Looks for a new build at each start and every 12 hours, and installs it once the PC has been left alone for a "
    L"minute. This applies to everyone on this PC.";
inline constexpr wchar_t kRowReset[] = L"Reset all settings";
inline constexpr wchar_t kDescReset[] =
    L"Puts every setting on every page back as it came, hotkeys and markup tools included. Press Reset, then Confirm.";
inline constexpr wchar_t kRowPrintScreen[] = L"PrintScreen";
inline constexpr wchar_t kRowWinShiftS[] = L"Win+Shift+S";
inline constexpr wchar_t kDescKeyQuick[] =
    L"Takes the whole screen at once, saves it, and shows a thumbnail in the corner. Before it slides away, you can "
    L"switch it to a window or another part.";
inline constexpr wchar_t kDescKeyEditor[] = L"Takes the screen and opens it in the editor, to crop and mark up before it is saved.";
inline constexpr wchar_t kDescKeyOff[] = L"Does nothing here, and leaves {} to Windows and other apps.";
inline constexpr wchar_t kRowDelay[] = L"Delay";
inline constexpr wchar_t kDescDelayOff[] = L"Takes the screenshot the moment you press the key.";
inline constexpr wchar_t kDescDelay[] = L"Waits {} seconds after the key, time to open a menu or bring up a tooltip first.";
inline constexpr wchar_t kRowFlash[] = L"Screen flash";
inline constexpr wchar_t kDescFlash[] = L"The screen lights up for a moment as the screenshot is taken.";
inline constexpr wchar_t kRowPointer[] = L"Show the pointer";
inline constexpr wchar_t kDescPointer[] = L"Keeps the mouse pointer in screenshots, where it was.";
inline constexpr wchar_t kRowShowInShots[] = L"Show thumbnails";
inline constexpr wchar_t kDescShowInShots[] =
    L"Lets a screenshot taken while thumbnails are on screen show them in its corner. Off keeps them out, so each "
    L"screenshot shows only your desktop.";
inline constexpr wchar_t kRowCardSize[] = L"Size";
inline constexpr wchar_t kDescCardSize[] = L"How large thumbnails are in the bottom-left corner.";
inline constexpr wchar_t kRowDwell[] = L"Time on screen";
inline constexpr wchar_t kDescDwell[] = L"Stays {} seconds before it slides away, and for as long as the pointer rests on it.";
inline constexpr wchar_t kRowClick[] = L"Click opens";
inline constexpr wchar_t kDescClickEditor[] = L"A click on a thumbnail opens the screenshot in the editor.";
inline constexpr wchar_t kDescClickViewer[] = L"A click on a thumbnail opens the saved file in your default image viewer.";
inline constexpr wchar_t kRowNoTaskbar[] = L"Screen without the taskbar";
inline constexpr wchar_t kDescNoTaskbar[] =
    L"After a quick shot, {} and {} step through the parts of the screen to keep. This adds the screen less its taskbar "
    L"to them.";
inline constexpr wchar_t kRowOfferScrolling[] = L"Offer scrolling screenshots";
inline constexpr wchar_t kDescOfferScrolling[] =
    L"When a window can scroll, it joins the parts to keep. Step to it, press {}, and scroll: the screenshot grows as "
    L"you go.";
inline constexpr wchar_t kRowScrollStart[] = L"Time to start scrolling";
inline constexpr wchar_t kDescScrollStart[] = L"Gives up if no scrolling starts within {} seconds.";
inline constexpr wchar_t kRowScrollIdle[] = L"Finish after a pause";
inline constexpr wchar_t kDescScrollIdle[] = L"Finishes once scrolling has stopped for {} seconds. {} finishes it at once.";
inline constexpr wchar_t kRowScrollHeight[] = L"Maximum length";
inline constexpr wchar_t kDescScrollHeight[] = L"Stops growing once it is {} pixels long.";
inline constexpr wchar_t kRowGallery[] = L"Save to";
inline constexpr wchar_t kRowFormat[] = L"Format";
inline constexpr wchar_t kDescPng[] = L"Keeps every pixel exactly. Best for text and apps.";
inline constexpr wchar_t kDescJpeg[] = L"Makes much smaller files at high quality. Best for photos, though fine edges soften a little.";
inline constexpr wchar_t kRowFileName[] = L"File name";
inline constexpr wchar_t kDescFileName[] = L"New screenshots are named like {}";
inline constexpr wchar_t kRowClipboard[] = L"Copy to the clipboard";
inline constexpr wchar_t kDescClipboard[] = L"Puts each screenshot on the clipboard as well, ready to paste.";
inline constexpr wchar_t kRowBin[] = L"Rubbish bin";
inline constexpr wchar_t kDescRecycle[] = L"A thumbnail dropped on the rubbish bin goes to the Recycle Bin, where it can be restored.";
inline constexpr wchar_t kDescDelete[] = L"A thumbnail dropped on the rubbish bin is deleted for good, straight away.";
// The markup tools, in the order of config::kToolOrder's numbers.
inline constexpr const wchar_t* kToolNames[] = {L"Ink pen", L"Monoline pen", L"Highlighter", L"Pencil", L"Crayon",
                                                L"Ink brush", L"Eraser", L"AI eraser", L"Lasso", L"Ruler"};
inline constexpr const wchar_t* kToolTexts[] = {
    L"Ink that swells with a pen's pressure, and with a mouse thins as you speed up.",
    L"An even line, one width from end to end.",
    L"A see-through chisel tip for marking text. Shift and the wheel turn the chisel.",
    L"Graphite on a paper grain, darker where it passes again.",
    L"Wax with ragged edges that skips the hollows of the grain.",
    L"Bleeds when full, dries darker at its edges, and breaks into dry streaks as it runs out.",
    L"Rubs out marks, a little at a time or a whole stroke at once.",
    L"Paint over anything in the picture, and it is filled in as if it had never been there.",
    L"Draw around marks to move them or change their color.",
    L"A straight edge that strokes run along. The wheel turns it.",
};
inline constexpr wchar_t kRowEraseOn[] = L"Run on";
inline constexpr wchar_t kDescEraseCard[] = L"Uses the graphics card where there is one, which is much faster.";
inline constexpr wchar_t kDescEraseProcessor[] = L"Uses the processor alone. Slower, but it works the same on any PC.";
inline constexpr wchar_t kRowEraseModel[] = L"Model";
// The AI eraser extension. Its first row says where it stands, and while a part downloads, a bar stands at its end.
inline constexpr float kExtensionBar = 4.0f;
inline constexpr wchar_t kRowExtension[] = L"Extension";
inline constexpr wchar_t kDescExtension[] = L"Clears what you paint in the editor, on this PC. {}.";
inline constexpr wchar_t kDescRuntimeMissing[] = L"Runtime package is missing.";
inline constexpr wchar_t kDescModelMissing[] = L"Model is missing.";
inline constexpr wchar_t kDescNewer[] = L"A newer model is available, {}.";
inline constexpr wchar_t kDescInstalled[] = L"Installed. {}.";
inline constexpr wchar_t kDescCustomModel[] = L"Custom model: {}.";
inline constexpr wchar_t kDescFetched[] = L"{} of {}";
inline constexpr wchar_t kDescMinutesLeft[] = L"About {} minutes left";
inline constexpr wchar_t kDescMinuteLeft[] = L"About a minute left";
inline constexpr wchar_t kDescHoursLeft[] = L"About {} hours left";
inline constexpr wchar_t kDescPaused[] = L"Paused at {} of {}.";
inline constexpr wchar_t kDescChecking[] = L"Checking the download.";
inline constexpr wchar_t kDescMoving[] = L"Moving the model, {} of {}.";
inline constexpr wchar_t kDescRuntimeFetching[] = L"Downloading the runtime package.";
inline constexpr wchar_t kDescRuntimeInstalling[] = L"Installing the runtime package.";
inline constexpr wchar_t kRowThisPc[] = L"This PC";
inline constexpr wchar_t kDescCard[] = L"{}. About 5 seconds an erase.";
inline constexpr wchar_t kDescNoCard[] = L"No graphics card with 4 GB or more. About 2 to 3 minutes an erase.";
inline constexpr wchar_t kRowModelFolder[] = L"Save the model to";
inline constexpr wchar_t kDescFree[] = L"{} free on {}.";
inline constexpr wchar_t kDescSpinning[] = L" It\x2019s a hard disk, so each erase will be slower.";
inline constexpr wchar_t kRowLicense[] = L"License";
inline constexpr wchar_t kDescLicense[] = L"FLUX.1 [dev] Non-Commercial License. Downloading accepts it.";
inline constexpr wchar_t kRowRemoveExtension[] = L"Remove the extension";
inline constexpr wchar_t kDescRemoveExtension[] = L"Deletes the runtime and the downloaded model, freeing {}. Press Remove, then Confirm.";
inline constexpr wchar_t kNoticeRoom[] = L"Needs {} on {}, {} free. Choose another folder.";
inline constexpr wchar_t kNoticeFat[] = L"This drive can\x2019t hold files over 4 GB. Choose another folder.";
inline constexpr wchar_t kNoticeWritable[] = L"This folder can\x2019t be written to. Choose another folder.";
inline constexpr wchar_t kNoticeNeither[] = L"That file isn\x2019t a runtime package or a model.";
inline constexpr wchar_t kNoticeTwoModels[] = L"Choose one model at a time.";
inline constexpr wchar_t kNoticePackage[] = L"This runtime package doesn\x2019t match this version of Screenshot Toolkit.";
inline constexpr wchar_t kGigabytes[] = L"{} GB";
inline constexpr wchar_t kMegabytesASecond[] = L"{} MB/s";
inline constexpr wchar_t kPickLocal[] = L"Use local files";
inline constexpr wchar_t kPickLocalTypes[] = L"Runtime package or model";
inline constexpr wchar_t kPickAllTypes[] = L"All files";
inline constexpr wchar_t kPickModelFolder[] = L"Save the model to";
inline constexpr wchar_t kPickTransfer[] = L"Move the model to";
// Hotkeys.
inline constexpr wchar_t kDescLockedQuick[] = L"Takes a quick shot, as chosen under Capture. The key itself can't be changed.";
inline constexpr wchar_t kDescLockedEditor[] = L"Opens a screenshot in the editor, as chosen under Capture. The key itself can't be changed.";
inline constexpr wchar_t kDescLockedOff[] = L"Left to Windows, as chosen under Capture. The key itself can't be changed.";
inline constexpr const wchar_t* kHotkeyNames[] = {L"Previous part", L"Next part", L"Start or finish", L"Cancel a drag",
                                                  L"Done",          L"Back",      L"Undo",            L"Redo",
                                                  L"Zoom in",       L"Zoom out",  L"Fit",             L"Delete selection",
                                                  L"Pan"};
inline constexpr const wchar_t* kHotkeyTexts[] = {
    L"While a thumbnail offers parts of the screen, steps back to the one before. The mouse's Back button does too, with "
    L"the same modifiers held.",
    L"While a thumbnail offers parts of the screen, steps on to the next. The mouse's Forward button does too, with the "
    L"same modifiers held.",
    L"With Scrolling Screenshot chosen, starts it. While one runs, finishes it, as the screenshot keys do.",
    L"Puts a thumbnail you are dragging back where it was. The right mouse button does too.",
    L"Keeps the screenshot and closes the editor.",
    L"Steps back one thing at a time: closes a menu, drops a stroke or a selection, and with nothing left, closes the "
    L"editor.",
    L"Takes back the last change.",
    L"Puts back what was undone.",
    L"Enlarges the picture. The mouse wheel zooms too.",
    L"Makes the picture smaller.",
    L"Fits the whole picture back in view.",
    L"Deletes the marks chosen with the lasso.",
    L"Hold it and drag to move around the picture. Modifiers are left out.",
};
inline constexpr wchar_t kDescUndoShift[] = L" With Shift added, it redoes.";
inline constexpr wchar_t kDescDeleteBack[] = L" Backspace does too.";
inline constexpr wchar_t kRowRestoreHotkeys[] = L"Default hotkeys";
inline constexpr wchar_t kDescRestoreHotkeys[] = L"Puts every hotkey on this page back as it came.";
inline constexpr wchar_t kHotkeyPrompt[] = L"Press keys";
inline constexpr wchar_t kHotkeyTaken[] = L"Used for screenshots";
// Choices.
inline constexpr wchar_t kChoiceSystem[] = L"System";
inline constexpr wchar_t kChoiceLight[] = L"Light";
inline constexpr wchar_t kChoiceDark[] = L"Dark";
inline constexpr wchar_t kChoiceQuick[] = L"Quick shot";
inline constexpr wchar_t kChoiceEditor[] = L"Editor";
inline constexpr wchar_t kChoiceOff[] = L"Off";
inline constexpr wchar_t kChoiceShort[] = L"Short";
inline constexpr wchar_t kChoiceMedium[] = L"Medium";
inline constexpr wchar_t kChoiceLong[] = L"Long";
inline constexpr wchar_t kChoiceVeryLong[] = L"Very long";
inline constexpr wchar_t kChoiceCustom[] = L"Custom";  // A value set by hand in settings.ini.
inline constexpr wchar_t kChoiceSoft[] = L"Soft";
inline constexpr wchar_t kChoiceNormal[] = L"Normal";
inline constexpr wchar_t kChoiceBright[] = L"Bright";
inline constexpr wchar_t kChoiceSmall[] = L"Small";
inline constexpr wchar_t kChoiceLarge[] = L"Large";
inline constexpr wchar_t kChoiceViewer[] = L"Image viewer";
inline constexpr wchar_t kChoicePng[] = L"PNG";
inline constexpr wchar_t kChoiceJpeg[] = L"JPEG";
inline constexpr wchar_t kChoiceStandard[] = L"Standard";
inline constexpr wchar_t kChoiceDateOnly[] = L"Date only";
inline constexpr wchar_t kChoiceCompact[] = L"Compact";
inline constexpr wchar_t kChoiceRecycle[] = L"Recycle Bin";
inline constexpr wchar_t kChoiceDelete[] = L"Delete for good";
inline constexpr wchar_t kChoiceCard[] = L"Graphics card";
inline constexpr wchar_t kChoiceProcessor[] = L"Processor";
inline constexpr wchar_t kButtonOpen[] = L"Open";
inline constexpr wchar_t kButtonChange[] = L"Change";
inline constexpr wchar_t kButtonDefault[] = L"Default";
inline constexpr wchar_t kButtonReset[] = L"Reset";
inline constexpr wchar_t kButtonConfirm[] = L"Confirm";
inline constexpr wchar_t kButtonRestore[] = L"Restore";
inline constexpr wchar_t kButtonUseLocal[] = L"Use local files";
inline constexpr wchar_t kButtonDownload[] = L"Download";
inline constexpr wchar_t kButtonDownloadMissing[] = L"Download missing";
inline constexpr wchar_t kButtonUpdate[] = L"Update";
inline constexpr wchar_t kButtonPause[] = L"Pause";
inline constexpr wchar_t kButtonResume[] = L"Resume";
inline constexpr wchar_t kButtonCancel[] = L"Cancel";
inline constexpr wchar_t kButtonRetry[] = L"Retry";
inline constexpr wchar_t kButtonView[] = L"View";
inline constexpr wchar_t kButtonTransfer[] = L"Transfer";
inline constexpr wchar_t kButtonRemove[] = L"Remove";
inline constexpr wchar_t kPickFolder[] = L"Save screenshots to";

}  // namespace sstk::config
