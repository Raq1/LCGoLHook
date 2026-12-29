#include "rings.h"

#include <array>
#include <atomic>
#include <cstdint>

#include "engine.h"
#include "log.h"
#include "objects.h"
#include "settings.h"
#include "unseen.h"

namespace {
using Ptr = std::uintptr_t;

// The ring is an object of its own, carried by the player: born with it as its child and put on the list of what it has. The
// game's own switch (0x6EE9B0, for the variable 0xA0) and version 0.1.2 went by those lists. But a ring can be in the world
// and on nobody's list: the game puts none there that the character has already, or that its level says no to (0x6026C0 leaves
// the ring as it is then), and a player taken out of the level lets go of its children (0x426630), which are only gone once
// their own unit is cleared. After a death or two there can be more of them than players. So here every instance made of one
// of the two objects counts, whoever has it.
constexpr const char* kRingObjects[] = {"player1ring", "player2ring"};

std::atomic_bool g_hidden{false};
std::atomic_int g_hiddenNow{0}, g_inWorld{0};
bool g_available = false;
std::string g_why;

bool Wanted() { return g_hidden.load(std::memory_order_relaxed); }

bool IsRing(Ptr instance) {
    static std::array<Objects::Id, std::size(kRingObjects)> numbers{};
    if (!numbers[0])
        for (std::size_t i = 0; i < numbers.size(); ++i) numbers[i] = Objects::NumberOf(kRingObjects[i]);
    const Objects::Id object = Objects::Of(instance);
    return object && (object == numbers[0] || object == numbers[1]);
}

// What the game's lists had not told: how many rings there are for how many players
void Note(int rings) {
    static int told = 0;
    if (rings <= told) return;
    told = rings;
    Log::Writef("Rings: %d in the world, %d player%s", rings, Engine::PlayerCount(), Engine::PlayerCount() == 1 ? "" : "s");
}

void Told(int hidden, int rings) {
    Note(rings);
    g_hiddenNow.store(hidden, std::memory_order_relaxed);
    g_inWorld.store(rings, std::memory_order_relaxed);
}
}  // namespace

namespace Rings {
void Init() {
    g_hidden = Settings::GetBool(L"World", L"HideCharacterRings", false);
    g_available = Unseen::Available(g_why);
    if (g_available) Unseen::Add({&Wanted, &IsRing, &Told});
    Log::Writef("Rings: %s%s", g_available ? "ready" : "off: ", g_available ? (g_hidden ? ", hidden" : "") : g_why.c_str());
}

bool Available() { return g_available; }
std::string Status() {
    if (!g_available) return g_why;
    if (!g_hidden) return "";
    return std::to_string(g_hiddenNow.load(std::memory_order_relaxed)) + " of " +
           std::to_string(g_inWorld.load(std::memory_order_relaxed)) + " hidden in the last frame";
}
bool Hidden() { return g_hidden; }
void SetHidden(bool hidden) {
    g_hidden = hidden;
    Settings::SetBool(L"World", L"HideCharacterRings", hidden);
    Log::Writef("World: the rings around the players %s", hidden ? "hidden" : "shown");
}
}  // namespace Rings
