// Installing and removing Screenshot Toolkit. The steps run in an elevated copy of this program, which reports each
// one to the setup window; messages may go from a higher integrity level to a lower one.
//
// Installing copies the program to Program Files, writes %ProgramData%\Screenshot Toolkit\settings.ini if there is
// none, adds the entry in Settings > Apps and a Start menu shortcut for everyone, lets the program through Defender's
// Controlled folder access so it can save to Pictures, and registers and starts the service.
// Uninstalling removes all of that, and anything earlier versions left, apart from the screenshots themselves. The AI
// eraser's runtime goes with the program's folder, and the model with it where the user uninstalling downloaded it.
#pragma once

#include "sstk/base/platform.h"

#include <string>

namespace sstk {

enum class SetupAction { kInstall, kUninstall };

inline constexpr UINT kMsgSetupStep = WM_APP + 64;  // wParam: the step starting, lParam: how many steps there are.

inline constexpr int kSetupDone = 0;
inline constexpr int kSetupCancelled = ERROR_CANCELLED;  // The user declined the administrator prompt.

int SetupStepCount(SetupAction action);
const wchar_t* SetupStepText(SetupAction action, int step);
std::wstring SetupFailureText(int code);

bool IsElevated();

// Runs every step in this process, which must be elevated. `window`, when not null, hears each step.
int RunSetupSteps(SetupAction action, HWND window);

// Starts this program elevated to run the steps for `window`. Null if it could not start, or if the user declined.
HANDLE StartElevatedSetup(SetupAction action, HWND window, bool* cancelled);

// For --quiet: runs the steps without a window, through the administrator prompt if needed.
int RunQuietSetup(SetupAction action);

// Ends every process running `image` in any session, apart from this one and the one that started it.
void EndProcessesRunning(const std::wstring& image);

// Writes the entry in Settings > Apps for the installed file, with this build's version.
bool RecordUninstallEntry();

// Adds the installed file to the programs Microsoft Defender's Controlled folder access lets write to protected
// folders such as Pictures, or takes it off that list. Needs administrator rights or SYSTEM. Where Defender is not
// the antivirus, nothing changes.
void AllowThroughFolderProtection(bool allow);

// The uninstall and About windows must not hold the installed file, which they may see removed or replaced. When this
// is the installed copy, a copy in %TEMP% takes over with `arguments` and this returns true.
bool HandOffToTemporaryCopy(const wchar_t* arguments);

// A copy started by HandOffToTemporaryCopy removes itself once it exits.
void RemoveTemporaryCopyAtExit();

// Opens the About window gone on into Settings at its Extensions page. Started through Explorer, so that it takes
// nothing of the application's rights, as a window it started itself would.
void OpenExtensionsPage();

}  // namespace sstk
