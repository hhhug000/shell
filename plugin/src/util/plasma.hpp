#pragma once

#include <functional>

namespace util::plasma {

// Whether this is a KDE Plasma session, where KWin is asked for what Hyprland is asked for elsewhere
bool isSession();

// Until Plasma 6.8, KWin only let a program use what it keeps to itself (the list of windows, pictures of
// the screen) when a .desktop file with the program's exact path asks for it. This writes that file. It
// counts from the next start of the shell on, so it is no use to wait for it
void requestAccess();

// Runs this once before the shell ends, for what has to be put back in KDE. Logging out ends the shell
// with a signal, which on its own leaves no time for anything, so that is waited for as well
void beforeExit(const std::function<void()>& action);

} // namespace util::plasma
