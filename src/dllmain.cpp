// LCGoLHook: a mod menu for Lara Croft and the Guardian of Light (Steam, lcgol.exe). version.dll in the game's folder loads
// this file (bootstrap\version_proxy.cpp); everything is hooked from here once the exe is known to be Steam's.
#include "birth.h"
#include "character.h"
#include "crash.h"
#include "display.h"
#include "engine.h"
#include "features.h"
#include "game.h"
#include "gear.h"
#include "input.h"
#include "intro.h"
#include "loading.h"
#include "log.h"
#include "overlay.h"
#include "rings.h"
#include "third_person.h"
#include "unseen.h"
#include "version.h"

#include <MinHook.h>
#include <windows.h>

namespace {
DWORD WINAPI Start(void*) {
    std::string error;
    if (!Game::Init(error)) return 0;   // (another program: nothing is touched)
    Log::Init();
    Log::Writef("LCGoLHook v%s, lcgol.exe time stamp %08X (%s)", LCGOLHOOK_VERSION, unsigned(Game::TimeStamp()),
                Game::SteamBuild() ? "Steam build 11395" : "another build");
    if (MH_Initialize() != MH_OK) {
        Log::Write("MinHook could not start: nothing is changed in the game");
        return 0;
    }
    if (!Engine::Init()) {
        Log::Write("This lcgol.exe is not the one LCGoLHook knows: nothing is changed in the game");
        return 0;
    }
    Display::Init();   // (first: the game makes its window soon)
    Input::Init();
    Intro::Init();
    Features::Init();
    Loading::Init();   // (after it: one more of the renderer's functions)
    Character::Init();
    ThirdPerson::Init();
    Unseen::Init();   // (before the two that use it)
    Rings::Init();
    Gear::Init();
    Birth::Init();
    Overlay::Install();
    Crash::Init();
    Engine::EnableHooks();
    return 0;
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        if (HANDLE thread = CreateThread(nullptr, 0, &Start, nullptr, 0, nullptr)) CloseHandle(thread);
    }
    return TRUE;
}
