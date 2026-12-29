#include "unseen.h"

#include <array>
#include <vector>

#include "engine.h"
#include "log.h"
#include "objects.h"

namespace {
using Ptr = std::uintptr_t;
using Mem::At;

constexpr Ptr kCurrentUnit = 0x10A8DF4;                   // none: nothing is shown (as in the function hooked)
constexpr std::uint32_t kNotShown = 0x200;                // (an instance's flag: the game hides a thing by it)

std::array<Unseen::Kind, 4> g_kinds{};
std::size_t g_count = 0;
bool g_available = false;
std::string g_why = "not started";

using SceneFn = void(__cdecl*)();
SceneFn g_showInstances = nullptr;

// A frame's drawing begins with this, on the game's thread, the world's step done: every instance tells the picture whether it
// is shown. What is to be left out says no for as long as that takes and has its flag back right after it. So what the game
// wants of it (an option it saves, a cutscene, another weapon chosen) is never touched, and nothing it shows anew is seen for a
// frame.
void __cdecl HookShowInstances() {
    static std::vector<Ptr> shown;   // (it keeps its room from frame to frame)
    shown.clear();
    const bool level = At<Ptr>(kCurrentUnit) != 0;
    for (std::size_t k = 0; k < g_count; ++k) {
        const Unseen::Kind& kind = g_kinds[k];
        int found = 0, hidden = 0;
        if (level && kind.wanted())
            for (const Ptr list : Objects::kInstanceLists)
                for (Ptr instance = At<Ptr>(list); instance; instance = At<Ptr>(instance + Objects::kNextInstance)) {
                    if (!kind.is(instance)) continue;
                    ++found;
                    std::uint32_t& flags = At<std::uint32_t>(instance + Engine::kInstanceFlags);
                    if (flags & kNotShown) continue;   // (the game's own wish, or the kind before had it)
                    flags |= kNotShown;
                    shown.push_back(instance);
                    ++hidden;
                }
        kind.told(hidden, found);
    }
    g_showInstances();
    for (const Ptr instance : shown) At<std::uint32_t>(instance + Engine::kInstanceFlags) &= ~kNotShown;
}
}  // namespace

namespace Unseen {
void Init() {
    g_why.clear();
    g_available = Engine::Matches({Address::ShowInstances}, g_why) &&
                  Engine::Hook(Address::ShowInstances, reinterpret_cast<void*>(&HookShowInstances), reinterpret_cast<void**>(&g_showInstances));
    if (!g_available && g_why.empty()) g_why = "the start of the game's drawing could not be hooked";
    if (!g_available) Log::Writef("Unseen: off: %s", g_why.c_str());
}
bool Available(std::string& why) {
    why = g_why;
    return g_available;
}
void Add(const Kind& kind) {
    if (g_count < g_kinds.size()) g_kinds[g_count++] = kind;
}
}  // namespace Unseen
