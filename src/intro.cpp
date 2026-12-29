#include "intro.h"

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "engine.h"
#include "log.h"
#include "settings.h"

// How the game starts by itself: its main loop opens page 0 of its menus, the legal screens. Their end opens page 1, "press
// start", which plays the film "intro" from first to last as it is entered; the logos are in that film. Then comes page 2,
// the main menu. A task of its own reads the save meanwhile, from the program's start on.
// After a level is quit, page 2 is opened without the two others, and the menus' script knows that way ("returning to main
// menu"). So page 0 is closed here right after the first frame, as the game closes its menus when a level starts, and page 2
// is opened once the save is read.
namespace {
using Ptr = std::uintptr_t;
using Mem::At;

constexpr Ptr kPages = 0x13076B8;                         // the menus' page manager
constexpr std::size_t kPageObjects = 4, kPageNow = 0x11C;
constexpr std::int16_t kNoPage = -1, kLegalPage = 0, kMainMenu = 2;
constexpr Ptr kUsers = 0x13077D0;                         // UserManagerPC: whose keyboard and controllers are whose
constexpr Ptr kUsersTable = 0x973828;
constexpr Ptr kSaveTask = 0x1301C90, kSaveStep = 0x1301C94;   // what is being done with the save: steps of 16 bytes, {function, ...}
constexpr Ptr kSaveAsks = 0x492A80;                       // ... the step that asks the player something
constexpr ULONGLONG kLongestWait = 10000;                 // ms

enum class Step { kStart, kSave, kDone };
Step g_step = Step::kStart;                               // (the game's thread)
ULONGLONG g_since = 0;
std::atomic_bool g_skip{false};
bool g_available = false;
std::string g_why;

bool SaveBeingRead() {
    const Ptr task = At<Ptr>(kSaveTask);
    return task && At<Ptr>(task + At<std::uint32_t>(kSaveStep) * 16) != kSaveAsks;
}

int PageNow(Ptr pages) { return At<std::int16_t>(pages + kPageNow); }

void Tick() {
    if (g_step == Step::kDone) return;
    const Ptr pages = At<Ptr>(kPages);
    if (!pages) return;
    if (g_step == Step::kStart) {
        const int first = PageNow(pages);
        if (first == kNoPage) return;                     // not that far yet
        g_step = Step::kDone;
        if (!g_skip || first != kLegalPage || !At<Ptr>(pages + kPageObjects + kMainMenu * 4)) return;   // (another page: right into a level)
        reinterpret_cast<void(__stdcall*)(const void*, const void*)>(Address::FrontEndLeft)(nullptr, nullptr);
        g_since = GetTickCount64();
        g_step = Step::kSave;
    }
    if (PageNow(pages) != kNoPage) {                      // it did not close, or the game itself went on somewhere
        g_step = Step::kDone;
        Log::Write("Intro: not skipped, the game went its own way");
        return;
    }
    const ULONGLONG waited = GetTickCount64() - g_since;
    if (SaveBeingRead() && waited < kLongestWait) return;
    g_step = Step::kDone;
    // what page 1 does with the players' controllers, as it is entered and as it is left
    if (const Ptr users = At<Ptr>(kUsers); users && At<Ptr>(users) == kUsersTable) {
        reinterpret_cast<void(__thiscall*)(Ptr, bool)>(Address::UsersPresent)(users, true);
        reinterpret_cast<bool(__thiscall*)(Ptr, int, int)>(Address::UsersAssigned)(users, 1, -1);
    }
    const std::int16_t page = kMainMenu;
    reinterpret_cast<bool(__thiscall*)(Ptr, const std::int16_t*)>(Address::AskPage)(pages, &page);
    Log::Writef("Intro: skipped, the main menu after %u ms (the save %s)", unsigned(waited), SaveBeingRead() ? "is still being read" : "is read");
}
}  // namespace

namespace Intro {
void Init() {
    g_skip = Settings::GetBool(L"General", L"SkipIntro", false);
    g_available = Engine::Matches({Address::FrontEndLeft, Address::AskPage, Address::UsersPresent, Address::UsersAssigned}, g_why) &&
                  Engine::AddFrameTick(&Tick);
    if (!g_available && g_why.empty()) g_why = "no room for it in the game's frame";
    Log::Writef("Intro: %s%s", g_available ? (g_skip ? "will be skipped" : "plays") : "off: ", g_available ? "" : g_why.c_str());
}
bool Available() { return g_available; }
std::string Status() { return g_why; }
bool Skipped() { return g_skip; }
void SetSkipped(bool skipped) {
    g_skip = skipped;
    Settings::SetBool(L"General", L"SkipIntro", skipped);
    Log::Writef("Intro: %s from the next start on", skipped ? "skipped" : "plays");
}
}  // namespace Intro
