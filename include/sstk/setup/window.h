// The one window Screenshot Toolkit has: the icon, the name, two lines of status, and wide buttons, in a frame it draws
// itself. It follows the theme chosen in Settings, and its buttons fold into a progress bar while setup works.
//   kInstall    Quick Install. Shown when a copy other than the installed one is opened.
//   kUninstall  Uninstall. Opened from Settings > Apps.
//   kAbout      Check for Updates and Settings. Shown when the installed copy is opened, as from Start. Settings grows
//               the window into the Settings page, where Quit and Quick Restart are found under General.
#pragma once

namespace sstk {

enum class SetupWindowMode { kInstall, kUninstall, kAbout };

// Shows the window until it closes, and returns the process exit code. With `extensions` the About window goes on into
// Settings at its Extensions page as it opens.
int RunSetupWindow(SetupWindowMode mode, bool extensions = false);

}  // namespace sstk
