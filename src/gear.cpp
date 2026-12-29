#include "gear.h"

#include <atomic>
#include <cstdint>

#include "engine.h"
#include "log.h"
#include "settings.h"
#include "unseen.h"

namespace {
using Ptr = std::uintptr_t;
using Mem::At;

// The game shows the weapon chosen and hides the others. That one is a child of the character: a weapon's data names the
// marker it hangs from in the hand and the one it hangs from put away, and drawing or putting it away links it anew. Every
// character has the same numbers: 1 and 10 (Totec's shield 6) are the hands, 9 and 4 the thighs, 3 the hip, 2 and 5 the back,
// 7 the shield's place there. The holsters and straps themselves are part of the bodies' meshes, not things of their own.
constexpr std::size_t kLinkParent = 0x244, kLinkKind = 0x250, kLinkPlace = 0x252;
constexpr std::uint8_t kLinkMarker = 1;                   // (0: a bone)
constexpr int kDepth = 4;                                 // what hangs on a put-away weapon goes with it

std::atomic_bool g_lower{false}, g_upper{false};
std::atomic_int g_hiddenNow{0};
bool g_available = false;
std::string g_why;

bool Hides(int marker) {
    switch (marker) {
        case 3: case 4: case 9: return g_lower.load(std::memory_order_relaxed);
        case 2: case 5: case 7: return g_upper.load(std::memory_order_relaxed);
        default: return false;
    }
}

bool Wanted() { return g_lower.load(std::memory_order_relaxed) || g_upper.load(std::memory_order_relaxed); }

bool PutAway(Ptr instance) {
    for (int link = 0; link < kDepth; ++link) {
        const Ptr parent = At<Ptr>(instance + kLinkParent);
        if (!parent) return false;
        if (At<std::uint32_t>(parent + Engine::kInstanceFlags) & Engine::kInstanceIsPlayer)
            return At<std::uint8_t>(instance + kLinkKind) == kLinkMarker && Hides(At<std::int16_t>(instance + kLinkPlace));
        instance = parent;
    }
    return false;
}

void Told(int hidden, int) { g_hiddenNow.store(hidden, std::memory_order_relaxed); }

void Set(std::atomic_bool& setting, const wchar_t* key, const char* what, bool hidden) {
    setting = hidden;
    Settings::SetBool(L"Player", key, hidden);
    Log::Writef("Player: the %s gear %s", what, hidden ? "hidden" : "shown");
}
}  // namespace

namespace Gear {
void Init() {
    g_lower = Settings::GetBool(L"Player", L"HideLowerGear", false);
    g_upper = Settings::GetBool(L"Player", L"HideUpperGear", false);
    g_available = Unseen::Available(g_why);
    if (g_available) Unseen::Add({&Wanted, &PutAway, &Told});
    Log::Writef("Gear: %s%s%s%s", g_available ? "ready" : "off: ", g_available ? "" : g_why.c_str(), g_available && g_lower ? ", lower hidden" : "",
                g_available && g_upper ? ", upper hidden" : "");
}

bool Available() { return g_available; }
std::string Status() {
    if (!g_available) return g_why;
    if (!Wanted()) return "";
    return std::to_string(g_hiddenNow.load(std::memory_order_relaxed)) + " hidden in the last frame";
}
bool LowerHidden() { return g_lower; }
bool UpperHidden() { return g_upper; }
void SetLowerHidden(bool hidden) { Set(g_lower, L"HideLowerGear", "lower", hidden); }
void SetUpperHidden(bool hidden) { Set(g_upper, L"HideUpperGear", "upper", hidden); }
}  // namespace Gear
