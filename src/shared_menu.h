// SPDX-License-Identifier: GPL-3.0-or-later
// Shared Mod UI v2 adapter (Brake Fade's embedded frontend): one settings menu
// for every Rhaiderr plugin in the game process. Built only when CMake is given
// SHARED_MOD_UI_DIR (defines TIREWEAR_SHARED_MOD_UI); see docs/MENU-COMPARTILHADO.md.
#pragma once

#include <string>

namespace shared_menu {

struct Hooks {
    std::wstring ini;               // settings file the menu reads and writes
    bool ats = false;
    void (*reload)() = nullptr;     // any thread: ask the game thread to re-read the INI
    void (*log)(const char*) = nullptr;
};

void Start(const Hooks& hooks);
void Stop();

// Game thread, once per frame: Shift+F12 opens the menu; `paused` hides the notice.
void Poll(bool paused);

// Game thread: the blown tire notice (UTF-8, '\n' splits the body).
void ShowNotice(const std::string& title, const std::string& body, double seconds);

}  // namespace shared_menu
