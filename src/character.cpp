// F1 and F9. The game chooses its characters in its menus, before a level, and makes them when the level starts and when a
// checkpoint is loaded again (0x84BAE0). A change here does the same for one player, between two frames: the character is
// loaded while the old one plays, what the old one has is saved the way a checkpoint saves it, the old instance is taken out
// of the level, the new one is born in its place from the same record and gets the saved things back (message 0x23, as after
// a checkpoint). The checkpoint's own save is put back as it was. docs\notes.md has the details.
#include "character.h"

#include "engine.h"
#include "features.h"
#include "log.h"
#include "objects.h"
#include "script_links.h"
#include "third_person.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>

namespace Character {
namespace {
using Ptr = std::uintptr_t;
using ObjectId = Objects::Id;
using Mem::At;

template <class R, class... Args>
R Call(std::uint32_t address, Args... args) {
    return reinterpret_cast<R(__cdecl*)(Args...)>(static_cast<Ptr>(address))(args...);
}
template <class R, class... Args>
R CallThis(std::uint32_t address, Ptr self, Args... args) {
    return reinterpret_cast<R(__thiscall*)(void*, Args...)>(static_cast<Ptr>(address))(reinterpret_cast<void*>(self), args...);
}
template <class R, class... Args>
R CallSlot(Ptr object, std::size_t offset, Args... args) {
    return CallThis<R>(At<std::uint32_t>(At<Ptr>(object) + offset), object, args...);
}

// ---- the characters ----------------------------------------------------------------------------------------------------
// Files of one build share their animations and data; those of two builds have different ones under the same numbers.
enum class Build { Lara, Totec, Raziel, Kain };
struct Known {
    const char* object;    // its object's name
    const char* figure;    // the character
    const char* outfit;    // Lara's: the outfit
    Build build;
    int side;              // 0 plays Lara's part (the ring, the pistols), 1 Totec's (the shield, the spear)
    int pack;              // the game's number of the pack that brings it, 0 none
};
constexpr int kKaneAndLynch = 4, kRazielAndKain = 5;
constexpr Known kKnown[] = {
    {"player_lara", "Lara", "Default", Build::Lara, 0, 0},
    {"player_lara_biker", "Lara", "Biker", Build::Lara, 0, 0},
    {"player_lara_jungle", "Lara", "Jungle", Build::Lara, 0, 0},
    {"player_lara_jungle_heavy", "Lara", "Heavy Jungle", Build::Lara, 0, 0},
    {"player_lara_legend", "Lara", "Legend", Build::Lara, 0, 0},
    {"lara", "Lara", "Wetsuit", Build::Lara, 0, 0},   // (a mod's: "the wetsuit" below)
    {"player_guard", "Totec", nullptr, Build::Totec, 1, 0},
    {"player_raziel", "Raziel", nullptr, Build::Raziel, 0, kRazielAndKain},
    {"player_kain", "Kain", nullptr, Build::Kain, 1, kRazielAndKain},
    {"player_kane_small", "Kane", nullptr, Build::Raziel, 0, kKaneAndLynch},
    {"player_lynch_large", "Lynch", nullptr, Build::Totec, 1, kKaneAndLynch},
    {"player_doppelganger", "Doppelganger", nullptr, Build::Lara, 0, 0},
};
constexpr int kKnownCount = static_cast<int>(std::size(kKnown));
constexpr int kOutfits = 6;            // the first ones: Lara's
constexpr int kWetsuit = kOutfits - 1; // ... the last of them only with its mod
constexpr int kTotec = kOutfits;
// F9 goes through everybody who can play the part that is being played, in this order: first those whose files go side by side
// with the first one's ("resources of two builds"), which leaves two short stops in a round.
constexpr int kRound[] = {0, 1, 2, 3, 4, kWetsuit, 11, 7, 9, kTotec, 10, 8};
static_assert(std::size(kRound) == kKnownCount);

// ---- globals and fields
constexpr Ptr kFreeInstances = 0xFE54DC;         // the first free instance (+8 next, +0xC previous)
constexpr Ptr kStreamTrackers = 0x100CB10;       // the units: 32 of 0xD8 bytes: +0 number, +4 (byte) 2 loaded, +8 the level
constexpr int kStreamTrackerCount = 32;
constexpr std::size_t kStreamTrackerBytes = 0xD8;
constexpr Ptr kSaveHeader = 0xE084E8;            // the running game's save: its header
constexpr std::size_t kSaveHeaderBytes = 0x340;
constexpr Ptr kProgress = 0x10EB680;             // each player's challenges of the level: PlayerProgression* [4]
constexpr std::size_t kProgressFrom = 8, kProgressTo = 0xF8;
constexpr Ptr kSectionManagers = 0xE04D18;       // what keeps each kind of resource
constexpr Ptr kPlayerFunctions = 0xA4F9E8;       // the players' functions: made and cleaned up, processed, ...
constexpr Ptr kSelectedRow = 8;                  // Address::kSelectedCharacters: {object number, controller}
constexpr int kSelectedRows = 4;
constexpr Ptr kPacks = 0x10AD5CC;                // the packs: +4 * number: its files, once Steam has said that it is there
constexpr Ptr kActivePack = 0x10EB3B0;           // the pack whose own mode is played, 0 the game itself
constexpr Ptr kLines = 0xA4FA9C, kLinesCount = 0xA4FA94;   // by pack: {how many, {a line, the pack's in its place} ...}, 0 none
constexpr int kPackNumbers = 6;                  // (the game itself is 0)
constexpr Ptr kCutscenes = 0xFF2270;             // the levels' own cutscenes whose files are open: +0 it, +4 its number, +0x18 (float) how
constexpr int kCutsceneCount = 8;                // long it waits yet
constexpr std::size_t kCutsceneBytes = 0x30, kCutsceneNumber = 4, kCutsceneWaits = 0x18;
constexpr Ptr kCutscenePlayed = 0xFE5718;        // the number of the one that has been told to play, 0 none
constexpr Ptr kHud = 0x1180A50;                  // the HUD: +4 its script object, 0 while there is none
constexpr Ptr kScriptTable = 0xE74200, kScriptCollector = 0xE74210, kScriptPhase = 0xE741FC, kScriptAnotherRound = 0xE7420D;
constexpr Ptr kScriptThreadFunctions = 0x96CB40;
constexpr std::uint32_t kScriptHolder = 0x80000; // (a script object's flags: how many hold it, from this bit on)
constexpr std::size_t kScriptType = 8, kScriptFields = 0xC;   // of a script object
constexpr std::size_t kTypeAbout = 8, kTypeFields = 0x2C;     // a type, and what is said of it; -4 of the fields: how many
constexpr std::size_t kFieldKind = 0, kFieldPlace = 0xC, kFieldBytes = 0x14;

constexpr std::size_t kInstanceIntroId = 0x50, kInstanceIntro = 0x54, kInstancePlayer = 0x330;
constexpr std::size_t kObjectBlock = 0, kObjectNumber = 0x14, kObjectData = 0x5C;
// a player object's data
constexpr std::size_t kItemsTogether = 0x1174, kItemsAlone = 0x118C, kItemsBytes = 0x18;   // {count, numbers} of weapons, left out, others
constexpr std::size_t kCompanion = 0x11D4;                                                 // who plays the second one's part in cutscenes
// a player
constexpr std::size_t kPlayerSpecialWeapon = 0xE30, kPlayerScore = 0x1F2C, kPlayerUpgrades = 0x1F4C, kUpgradesBytes = 0x38;
// an inventory: its weapons are the list 1
constexpr std::size_t kWeaponCount = 0x20, kWeaponHandles = 0x28, kWeaponInHand = 0x2C, kWeaponNext = 0x30, kHandlesBytes = 0x10;
// what is kept of a player in the save
constexpr std::size_t kRecordFrom = 0x2588, kRecordTo = 0x26C8, kRecordValid = 0x2588, kRecordWeapon = 0x259C, kRecordItems = 0x25A0;
constexpr int kRecordItemCount = 32;
struct RecordItem {
    std::uint32_t objectPlus1;
    std::uint8_t placePlus1;
    std::uint8_t unused[3];
};
static_assert(sizeof(RecordItem) == 8);

constexpr int kMessageRestore = 0x23;
constexpr ULONGLONG kLoadLimit = 40000, kWaitLimit = 120000;   // milliseconds
constexpr int kFramesBeforeRelease = 8;
constexpr unsigned kReportsAfter[] = {500, 2000, 5000, 10000};   // milliseconds

// ---- what goes on ------------------------------------------------------------------------------------------------------
bool g_available = false;
std::string g_why;
std::mutex g_sayMutex;
std::string g_said;                      // what the last request came to
std::atomic_int g_request{0};            // the object asked for
struct {
    ObjectId object = 0;                 // loaded in the background, one reference of ours on it
    ULONGLONG since = 0;
    bool told = false;
} g_load;
struct {
    ObjectId object = 0;                 // the character left behind, released some frames later
    int frames = 0;
    bool stays = false;                  // ... all of it but one reference: its files are wanted until the level ends
    std::vector<ObjectId> weapons;       // its weapons: one reference each
    bool fly = false;                    // fly mode was on
} g_leaving;
ObjectId g_lastLara = 0;                 // the outfit that "Lara" is
ObjectId g_lastOf[2] = {};               // who was played last of each part: F1 comes back to that one
struct {
    int ours = 0;                        // the last one put into the game's table of who is chosen
    int before = -1;                     // whom the game had there
} g_chosen;
std::vector<RecordItem> g_carried[2];    // the weapons each side carried when it was left, in this level

void Say(const std::string& text, bool log = true) {
    {
        std::lock_guard lock(g_sayMutex);
        g_said = text;
    }
    if (log && !text.empty()) Log::Write("Character: " + text);
}

// ---- objects -----------------------------------------------------------------------------------------------------------
using Objects::Loaded, Objects::NameOf, Objects::NumberOf, Objects::Ready, Objects::References, Objects::TrackerOf;
ObjectId NumberOf(int known) {   // (the list stays as it is once the game has read it)
    static ObjectId numbers[kKnownCount];
    if (!numbers[known]) numbers[known] = NumberOf(kKnown[known].object);
    return numbers[known];
}
int KnownOf(ObjectId object) {
    for (int i = 0; object && i < kKnownCount; ++i)
        if (NumberOf(i) == object) return i;
    return -1;
}

// ---- the wetsuit -------------------------------------------------------------------------------------------------------
// Underworld's, from the mod Wetsuit Outfit (tools\wetsuit makes it): a twelfth row in the game's own table of characters, and a
// file for the object "lara", which the game has a name for and nothing else. The game's menus show what the table has and ask
// CharacterUnlocked about each row, which reads a bit of the player's profile. For this row the answer comes from here and nothing
// is put into the profile: without the mod, or without LCGoLHook, it cannot be chosen.
// Never online: the game waits for ever for a file that is not there, and a partner has none. A lobby counts as online from the
// moment it is there; what its menu chooses goes through LobbyCharacter, and one chosen before is put back (WatchChosen).
bool WetsuitInGame() {
    const ObjectId object = NumberOf(kWetsuit);
    return Objects::IsPlayable(object) && Objects::HasFile(object);
}
bool WetsuitAllowed() { return WetsuitInGame() && !Engine::Online(); }

using CharacterUnlockedFn = bool(__thiscall*)(const int* object, int controller);
CharacterUnlockedFn g_characterUnlocked = nullptr;
bool __fastcall HookCharacterUnlocked(const int* object, void*, int controller) {
    const int wetsuit = NumberOf(kWetsuit);
    if (!wetsuit || *object != wetsuit) return g_characterUnlocked(object, controller);
    const bool allowed = WetsuitAllowed();
    static int said = -1;
    if (said != int(allowed)) Log::Writef("Character: the game's menu asks for the wetsuit: %s", allowed ? "it can be chosen" : "not now");
    said = allowed;
    return allowed;
}
using LobbyCharacterFn = int(__cdecl*)(void* type, void* script, const int* arguments);
LobbyCharacterFn g_lobbyCharacter = nullptr;
int __cdecl HookLobbyCharacter(void* type, void* script, const int* arguments) {
    const int wetsuit = NumberOf(kWetsuit), her = NumberOf(0);
    if (!wetsuit || (*arguments & 0xFFFF) != wetsuit) return g_lobbyCharacter(type, script, arguments);
    Log::Write("Character: Lara's own outfit in the online game: a partner has no file of the wetsuit");
    return g_lobbyCharacter(type, script, &her);
}
// The character screen (for one player) goes on to the next screen by itself when nobody but the game's own two is unlocked, by the
// bits of the profile. With the wetsuit it is there, the way it is with any of the packs' characters.
constexpr Ptr kScreens = 0x13076B8, kCharacterScreen = 4 + 3 * 4;   // the menus' screens: +4 a pointer to each; the number of this one is 3
constexpr std::uint32_t kCharacterScreenTable = 0x9731C0;
constexpr std::size_t kScreenFunctions = 7, kScreenEntered = 0x10;
constexpr std::uint16_t kScreenCount = 0x36;
Engine::FunctionTable g_characterScreen;
using ScreenEnteredFn = bool(__thiscall*)(void* screen, const std::uint16_t* from, const std::uint16_t* to);
ScreenEnteredFn g_characterScreenEntered = nullptr;
bool __fastcall HookCharacterScreenEntered(void* screen, void*, const std::uint16_t* from, const std::uint16_t* to) {
    if (*to >= kScreenCount || !WetsuitAllowed()) return g_characterScreenEntered(screen, from, to);
    reinterpret_cast<ScreenEnteredFn>(static_cast<Ptr>(Address::ScreenEntered))(screen, from, to);
    return true;
}
void WatchWetsuit() {   // (in the loading loops too)
    static bool said = false;
    if (!said && Objects::Count() && Objects::FilesReady()) {
        said = true;
        const ObjectId object = NumberOf(kWetsuit);
        Log::Writef("Character: the wetsuit (object %u): %s", unsigned(object),
                    WetsuitInGame()                 ? "in the game's table, with its file"
                    : Objects::IsPlayable(object)   ? "in the game's table, but its file is missing: left out"
                                                    : "not in the game: the mod Wetsuit Outfit is not installed");
    }
    if (const Ptr screens = At<Ptr>(kScreens)) g_characterScreen.PutInto(At<Ptr>(screens + kCharacterScreen));
}

// ---- who can be played -------------------------------------------------------------------------------------------------
// The game's own answer: its menus let this player choose it. That is a bit of the profile for each: Lara and Totec have theirs,
// the others get them as rewards. Raziel, Kain, Kane and Lynch never do: the game has them in their packs' own modes only.
bool Unlocked(int known, int controller) {
    if (known == 0 || known == kTotec) return true;
    const int number = NumberOf(known);
    if (!number || !At<Ptr>(Address::kCharactersBank) || controller < 0) return false;
    return CallThis<bool>(Address::CharacterUnlocked, reinterpret_cast<Ptr>(&number), controller);
}
bool PackThere(int pack) {
    const Ptr packs = At<Ptr>(kPacks);
    return !pack || (packs && CallThis<bool>(Address::PackOpen, packs, pack));
}
// F1 and F9 (since 0.1.8): everybody whose files are there, a pack's characters with their pack. The profile stays as it is, and the
// game's own menus go on asking it. Up to 0.1.7 this was the game's answer as well.
bool CanPlay(int known) {
    if (known == kWetsuit) return WetsuitAllowed();
    static bool files[kKnownCount];   // (the game's files stay as they are)
    const ObjectId object = NumberOf(known);
    if (!files[known]) files[known] = object && Objects::IsPlayable(object) && Objects::HasFile(object);
    return files[known] && PackThere(kKnown[known].pack);
}
const char* PackName(int pack) { return pack == kKaneAndLynch ? "Kane & Lynch" : "Raziel and Kain"; }
std::string WhyNot(int known) {
    if (known == kWetsuit) return WetsuitInGame() ? "the wetsuit is not for an online game" : "the mod Wetsuit Outfit is not installed";
    if (!PackThere(kKnown[known].pack)) return std::string("the pack ") + PackName(kKnown[known].pack) + " is not installed";
    return std::string("the game has no file of ") + kKnown[known].figure;
}

// Whoever is chosen here stays so for the next levels: it is in the game's own table. Online that is only for one the game itself lets
// this player choose, and for whoever its own menus chose in a pack's mode: anybody else makes room again for whom the game had there,
// as soon as the level it was played in has let go of it (by this number).
void WatchChosen() {
    if (!Engine::Online()) return;
    const int wetsuit = NumberOf(kWetsuit);
    for (int i = 0; i < kSelectedRows; ++i) {
        const Ptr row = Address::kSelectedCharacters + Ptr(i) * kSelectedRow;
        int& chosen = At<int>(row);
        const int known = chosen > 0 ? KnownOf(ObjectId(chosen)) : -1;
        if (known < 0 || TrackerOf(ObjectId(chosen))) continue;
        const bool ours = i == 0 && chosen == g_chosen.ours && !(kKnown[known].pack && kKnown[known].pack == At<int>(kActivePack));
        if (known != kWetsuit && (!ours || Unlocked(known, At<int>(row + 4)))) continue;
        chosen = ours && g_chosen.before != wetsuit ? g_chosen.before : NumberOf(0);
        if (i == 0) g_chosen = {};
        Log::Writef("Character: the game goes online: %s chosen again instead of %s",
                    chosen > 0 ? NameOf(ObjectId(chosen)) : "the level's own character", kKnown[known].object);
    }
}

// With two players the game has the files of both sides loaded from a level's start to its end. The same here since 0.1.4:
// whatever a change would have let go of stays until the level's units are gone. Up to 0.1.3 F1 freed what only Lara's files
// have (387 animations, 179 sounds, 35 blocks of data, textures, materials) a few frames after she had left, and read it again,
// to other places, when she came back; the game never does that in the middle of a level, and F9 did not either: the next
// outfit has the same ones. One reference of ours on each.
std::vector<ObjectId> g_staying;
int g_units[kStreamTrackerCount];        // the units that were loaded when last looked
int g_unitCount = 0;

bool Stays(ObjectId object) { return std::find(g_staying.begin(), g_staying.end(), object) != g_staying.end(); }
void ReleaseOne(ObjectId object) {
    if (const Ptr tracker = TrackerOf(object)) Call<void>(Address::ObjectRelease, tracker);
}
void Stay(ObjectId object) {             // takes over a reference; one of ours is enough
    if (!TrackerOf(object)) return;
    if (Stays(object)) ReleaseOne(object);
    else g_staying.push_back(object);
}
void StayNoLonger(ObjectId object) {
    const auto at = std::find(g_staying.begin(), g_staying.end(), object);
    if (at == g_staying.end()) return;
    g_staying.erase(at);
    ReleaseOne(object);
}
void ReleaseAllBut(int left, ObjectId object) {
    // (No level lists a player's object itself: the references are of the level loads and ours. A game started without a
    // choice of character leaves one behind with every level.)
    for (int i = 0; i < 64 && References(object) > left; ++i) Call<void>(Address::PlayerObjectRelease, int(object));
}
void ReleaseAll(ObjectId object) {
    g_staying.erase(std::remove(g_staying.begin(), g_staying.end(), object), g_staying.end());
    ReleaseAllBut(0, object);
}

// ---- now ---------------------------------------------------------------------------------------------------------------
struct Now {
    Ptr player = 0, instance = 0, object = 0, data = 0, inventory = 0, health = 0;
    ObjectId number = 0;
    int known = -1;
    int index = 0, slot = 0;
    int controller = -1, controller2 = -1;
    int unit = 0;
};
bool Look(Now& now, std::string& why) {
    if (!Engine::LocalPlayer(now.player, now.instance)) return why = "no player of this machine in the game now", false;
    if (Engine::Online()) return why = "not in an online game", false;
    if (Engine::PlayerCount() != 1) return why = "only when you play alone: with two players both characters are in the game already", false;
    if (Engine::Loading()) return why = "the game loads", false;
    if (Engine::CinematicPlaying()) return why = "not in a cutscene", false;
    if (Engine::IsPlayerDead(now.player)) return why = "not while the character is dead", false;
    if (Engine::GamePaused() || Features::GamePaused()) return why = "not while the game is paused", false;
    if (At<std::uint8_t>(Address::kGameMode) != 0 || (At<std::uint32_t>(now.player + Engine::kPlayerFlags) & 0x20))
        return why = "not while the game has taken the controls", false;
    now.object = At<Ptr>(now.instance + Engine::kInstanceObject);
    now.data = At<Ptr>(now.instance + Engine::kInstanceData);
    now.inventory = At<Ptr>(now.player + Engine::kPlayerInventory);
    now.health = At<Ptr>(now.instance + Engine::kInstanceHealth);
    now.number = now.object ? At<ObjectId>(now.object + kObjectNumber) : ObjectId(0);
    now.known = KnownOf(now.number);
    now.unit = At<int>(now.instance + Engine::kInstanceUnit);
    now.controller = At<int>(now.player + Engine::kPlayerController);
    now.controller2 = At<int>(now.player + Engine::kPlayerController2);
    now.index = CallThis<int>(Address::PlayerIndex, Engine::PlayerManager(), now.player);
    now.slot = CallThis<int>(Address::SaveSlot, now.player);
    if (now.known < 0 || !now.data || !now.inventory || !now.health || now.index != 0 || now.slot < 0 || now.slot > 1 ||
        !At<Ptr>(kSaveHeader) || now.controller < 0)
        return why = "this character is not one LCGoLHook knows", false;
    return true;
}

// ---- resources of two builds -------------------------------------------------------------------------------------------
// Lara's files and Totec's differ in the bones' numbers of some transitions, and so do Raziel's and Kain's: the game itself
// has both of a pair loaded with two players. Any other two have different animations and sound lists under the same numbers:
// those of the character that leaves have to go before the other's file is read, or it would get them. (Compared in all
// eleven files: docs\notes.md.)
bool SideBySide(Build a, Build b) {
    const auto pair = [](Build build) { return build == Build::Lara || build == Build::Totec ? 0 : 1; };
    return pair(a) == pair(b);
}
constexpr std::uint16_t kDifferentAnimations[] = {
    6,   7,   8,   9,   10,  11,  12,  14,  16,  17,  19,  21,  22,  23,  24,  25,  27,  28,  29,  30,  31,   32,
    34,  35,  37,  38,  39,  40,  41,  42,  44,  46,  47,  48,  49,  50,  51,  52,  53,  55,  56,  57,  58,   59,
    60,  61,  62,  63,  64,  65,  66,  67,  68,  69,  70,  71,  74,  75,  76,  77,  78,  79,  80,  81,  82,   83,
    84,  85,  86,  87,  89,  90,  91,  92,  93,  94,  95,  96,  97,  99,  100, 101, 102, 103, 104, 105, 1049};
constexpr std::uint16_t kDifferentData[] = {
    431, 432, 433, 452, 453, 454, 455, 456, 457, 458, 459, 460, 461, 462, 463, 464, 465, 466, 468, 469, 470, 471, 472, 473, 474,
    475, 479, 480, 481, 484, 488, 489, 490, 491, 493, 494, 495, 496, 497, 498, 499, 500, 502, 503, 504, 505, 507, 508, 509, 511,
    513, 514, 515, 516, 517, 519, 520, 521, 523, 524, 525, 527, 528, 529, 530, 531, 532, 533, 534, 535, 536, 537, 538, 539, 544,
    545, 546, 547, 548, 549, 550, 553, 554, 556, 558, 559, 560, 561, 563, 564, 565, 568, 569, 575, 576, 577, 578, 584, 585, 587,
    588, 589, 590, 591, 592, 593, 594, 595, 596, 597, 598, 599, 600, 601, 602, 603, 604, 605, 606, 607, 608, 609, 610, 611, 612,
    613, 614, 615, 616, 617, 618, 619, 623, 624, 626, 627, 628, 629, 630, 631, 632, 633, 634, 635, 636, 637, 639, 643, 644, 648,
    649, 650, 651, 652, 656, 657, 658, 659, 660, 662, 663, 664, 665, 666, 668, 669, 670, 671, 672, 673, 674, 677, 678, 679, 680,
    681, 682, 684, 685, 748, 795, 805, 809, 811, 821, 822, 840};
constexpr int kAnimations = 2, kData = 7;   // kinds of resource

void LetGoOfDifferences(ObjectId object) {
    const Ptr tracker = TrackerOf(object), loaded = tracker ? At<Ptr>(tracker) : 0, list = loaded ? At<Ptr>(loaded + 0xC) : 0;
    if (!list) return;
    struct Entry {
        int id;
        std::uint16_t kind, more;
    };
    auto* entries = At<Entry*>(list);
    const int count = At<int>(list + 4);
    int gone = 0, held = 0;
    for (int i = 0; i < count; ++i) {
        Entry& e = entries[i];
        const bool different =
            e.kind == kAnimations ? std::binary_search(std::begin(kDifferentAnimations), std::end(kDifferentAnimations), e.id)
            : e.kind == kData     ? std::binary_search(std::begin(kDifferentData), std::end(kDifferentData), e.id)
                                  : false;
        if (!different) continue;
        const Ptr keeper = At<Ptr>(kSectionManagers + Ptr(e.kind) * 4);
        if (CallSlot<int>(keeper, 0x3C, e.id) != 1) {   // (another object uses it as well)
            ++held;
            continue;
        }
        CallSlot<void>(keeper, 0x14, e.id);
        e.id = -1;
        ++gone;
    }
    Log::Writef("Character: %d animations and data of %s that the next one has others of let go, %d kept by other objects", gone,
                NameOf(object), held);
}

// The characters that stay loaded, for one whose file cannot be loaded beside theirs
void LetGoOfOthers(Build next) {
    for (const ObjectId object : std::vector<ObjectId>(g_staying)) {
        const int known = KnownOf(object);
        if (known < 0 || SideBySide(kKnown[known].build, next)) continue;
        ReleaseAll(object);
        Log::Writef("Character: %s released%s", NameOf(object), TrackerOf(object) ? " (still loaded)" : "");
    }
}

// Loaded at once, while the game waits (the game does the same for a weapon)
bool LoadNow(ObjectId object) {
    const ULONGLONG since = GetTickCount64();
    if (!Call<Ptr>(Address::ObjectLoad, int(object))) return false;
    while (!Ready(object)) {
        if (!TrackerOf(object) || GetTickCount64() - since > kLoadLimit) return false;
        if (!Call<bool>(Address::FileSystemPoll)) Sleep(1);
    }
    Log::Writef("Character: %s loaded in %u ms", NameOf(object), unsigned(GetTickCount64() - since));
    return true;
}

// ---- the players' set-up -----------------------------------------------------------------------------------------------
// Totec, Kain and Lynch have no weapons of their own for playing alone, and nobody for the second part in cutscenes (which
// then never start). They get the weapons they have with two players, and Lara for the other part.
void Complete(Ptr data, int known) {
    if (known < 0 || kKnown[known].side != 1 || !data) return;
    if (At<int>(data + kItemsAlone) == 0 && At<int>(data + kItemsTogether) > 0)
        std::memcpy(reinterpret_cast<void*>(data + kItemsAlone), reinterpret_cast<const void*>(data + kItemsTogether), kItemsBytes);
    if (At<ObjectId>(data + kCompanion) == 0) At<ObjectId>(data + kCompanion) = NumberOf("co_lara");
}
using PlayerInitFn = void(__cdecl*)(Ptr instance, Ptr tracker);
PlayerInitFn g_playerInit = nullptr;
void __cdecl HookPlayerInit(Ptr instance, Ptr tracker) {
    const bool born = !(At<std::uint32_t>(instance + Engine::kInstanceFlags) & 0x4000);   // (0x4000: it is cleaned up)
    if (born)
        if (const Ptr object = At<Ptr>(instance + Engine::kInstanceObject))
            Complete(At<Ptr>(object + kObjectData), KnownOf(At<ObjectId>(object + kObjectNumber)));
    g_playerInit(instance, tracker);
    if (const Ptr player = born ? At<Ptr>(instance + kInstancePlayer) : 0) ThirdPerson::NewPlayer(player);
}

// A cutscene with both: the first player is given Lara's part (-1), the second one, or who stands in for it, Totec's (-2).
// Alone with Totec's side they change parts. (The players are taken over right after this says yes.)
using ActorsReadyFn = bool(__fastcall*)(Ptr handler, void*);
ActorsReadyFn g_actorsReady = nullptr;
constexpr std::size_t kActorCount = 0x40, kActors = 0x44, kActorBytes = 0xB0;
bool __fastcall HookActorsReady(Ptr handler, void*) {
    if (!g_actorsReady(handler, nullptr)) return false;
    const Ptr player = Engine::PlayerCount() == 1 ? Engine::PlayerAt(0) : 0, instance = player ? At<Ptr>(player + Engine::kPlayerInstance) : 0,
              object = instance ? At<Ptr>(instance + Engine::kInstanceObject) : 0;
    const int known = object ? KnownOf(At<ObjectId>(object + kObjectNumber)) : -1;
    if (known < 0 || kKnown[known].side != 1) return true;
    const int count = At<int>(handler + kActorCount);
    const Ptr actors = At<Ptr>(handler + kActors);
    bool first = false, second = false;
    for (int i = 0; i < count; ++i) {
        const int who = At<int>(actors + Ptr(i) * kActorBytes);
        first = first || who == -1;
        second = second || who == -2;
    }
    if (!first || !second) return true;
    for (int i = 0; i < count; ++i) {
        int& who = At<int>(actors + Ptr(i) * kActorBytes);
        if (who == -1 || who == -2) who = -3 - who;
    }
    Log::Writef("Character: a cutscene: %s plays Totec's part, Lara her own", kKnown[known].figure);
    return true;
}

// ---- what the player has -----------------------------------------------------------------------------------------------
struct Kept {
    Ptr record = 0, progress = 0;
    std::uint8_t headerBytes[kSaveHeaderBytes], recordBytes[kRecordTo - kRecordFrom], progressBytes[kProgressTo - kProgressFrom],
        upgrades[kUpgradesBytes];
    float health = 1.0f;             // of the highest
    std::uint8_t specialWeapon = 0;
};
RecordItem* ItemsOf(Ptr record) { return reinterpret_cast<RecordItem*>(record + kRecordItems); }

bool InList(Ptr list, ObjectId object) {   // {count, numbers}
    const auto* numbers = At<const ObjectId*>(list + 4);
    for (int i = 0; numbers && i < At<int>(list); ++i)
        if (numbers[i] == object) return true;
    return false;
}

// The game's own save of a player (its answer to the query 0x17), and copies of what it writes over
void Keep(const Now& now, Kept& kept) {
    const Ptr header = At<Ptr>(kSaveHeader);
    kept.record = CallThis<Ptr>(Address::PlayerRecord, header, now.index);
    kept.progress = At<Ptr>(kProgress + Ptr(now.index) * 4);
    std::memcpy(kept.headerBytes, reinterpret_cast<const void*>(header), sizeof(kept.headerBytes));
    std::memcpy(kept.recordBytes, reinterpret_cast<const void*>(kept.record + kRecordFrom), sizeof(kept.recordBytes));
    if (kept.progress) std::memcpy(kept.progressBytes, reinterpret_cast<const void*>(kept.progress + kProgressFrom), sizeof(kept.progressBytes));
    std::memcpy(kept.upgrades, reinterpret_cast<const void*>(now.player + kPlayerUpgrades), sizeof(kept.upgrades));
    kept.specialWeapon = At<std::uint8_t>(now.player + kPlayerSpecialWeapon);
    const int health = At<int>(now.health + 8), highest = At<int>(now.health + 0xC);
    kept.health = highest > 0 ? std::clamp(float(health) / float(highest), 0.0f, 1.0f) : 1.0f;

    std::memset(ItemsOf(kept.record), 0, sizeof(RecordItem) * kRecordItemCount);   // (the save leaves old ones after its last)
    At<std::uint8_t>(kept.record + kRecordValid) = 1;
    CallThis<void>(Address::SaveInventory, now.inventory);
    CallThis<void>(Address::SaveScore, now.player + kPlayerScore, now.slot);
    CallThis<void>(Address::SaveHealth, header, now.slot, &kept.health);
}
// The saved things for the next character. What everybody gets at their birth and that is no weapon (the ring, the grapple) is
// not for it to have from the save as well: the second one is refused and left behind in the level (up to 0.1.3 with every
// F9). A weapon the game leaves out for a character of the other side (Lara's pistols for Totec) comes back to its place when
// the first side is played again.
void Carry(const Now& now, const Kept& kept, int side, const std::vector<ObjectId>& weapons) {
    RecordItem* items = ItemsOf(kept.record);
    const Ptr others = now.data + kItemsAlone + 0x10;
    for (int i = 0; i < kRecordItemCount; ++i)
        if (items[i].objectPlus1 && InList(others, static_cast<ObjectId>(items[i].objectPlus1 - 1))) items[i] = {};
    const auto isWeapon = [&](const RecordItem& item) {
        return item.objectPlus1 && std::find(weapons.begin(), weapons.end(), static_cast<ObjectId>(item.objectPlus1 - 1)) != weapons.end();
    };
    const int from = kKnown[now.known].side;
    if (from == side) return;
    g_carried[from].clear();
    for (int i = 0; i < kRecordItemCount; ++i)
        if (isWeapon(items[i])) g_carried[from].push_back(items[i]);
    for (const RecordItem& old : g_carried[side]) {
        RecordItem* free = nullptr;
        bool there = false;
        for (int i = 0; i < kRecordItemCount && !there; ++i) {
            if (!items[i].objectPlus1) {
                if (!free) free = &items[i];
            } else there = items[i].objectPlus1 == old.objectPlus1 || (items[i].placePlus1 == old.placePlus1 && isWeapon(items[i]));
        }
        if (!there && free) *free = old;
    }
}
void PutSaveBack(const Kept& kept) {   // the checkpoint's save as it was
    std::memcpy(reinterpret_cast<void*>(At<Ptr>(kSaveHeader)), kept.headerBytes, sizeof(kept.headerBytes));
    std::memcpy(reinterpret_cast<void*>(kept.record + kRecordFrom), kept.recordBytes, sizeof(kept.recordBytes));
}
void GiveBack(const Kept& kept, Ptr player, Ptr instance) {
    At<std::uint8_t>(player + kPlayerSpecialWeapon) = kept.specialWeapon;
    Call<std::intptr_t>(Address::PostMessage, reinterpret_cast<void*>(instance), kMessageRestore, std::intptr_t(0));
    // the level's challenges as far as they are now, not as at the checkpoint
    if (kept.progress) std::memcpy(reinterpret_cast<void*>(kept.progress + kProgressFrom), kept.progressBytes, sizeof(kept.progressBytes));
    if (std::memcmp(reinterpret_cast<const void*>(player + kPlayerUpgrades), kept.upgrades, sizeof(kept.upgrades)) != 0) {
        std::memcpy(reinterpret_cast<void*>(player + kPlayerUpgrades), kept.upgrades, sizeof(kept.upgrades));
        CallThis<void>(Address::UpgradesChanged, player + kPlayerUpgrades);
    }
    if (const Ptr health = At<Ptr>(instance + Engine::kInstanceHealth)) {
        const int highest = At<int>(health + 0xC);
        At<int>(health + 8) = std::clamp(int(std::lround(kept.health * float(highest))), 1, (std::max)(highest, 1));
    }
    // a hand on a place this character has nothing in takes the first weapon
    const Ptr inventory = At<Ptr>(player + Engine::kPlayerInventory);
    const int count = At<int>(inventory + kWeaponCount), hand = At<int>(inventory + kWeaponInHand);
    const Ptr handles = At<Ptr>(inventory + kWeaponHandles);
    if (hand != 0 && (hand < 0 || hand >= count || !Call<Ptr>(Address::HandleGet, handles + Ptr(hand) * kHandlesBytes)))
        At<int>(inventory + kWeaponInHand) = At<int>(inventory + kWeaponNext) = 0;
    PutSaveBack(kept);
}
std::vector<ObjectId> WeaponsOf(Ptr inventory) {
    std::vector<ObjectId> out;
    const int count = At<int>(inventory + kWeaponCount);
    const Ptr handles = At<Ptr>(inventory + kWeaponHandles);
    for (int i = 0; handles && i < count && i < 32; ++i) {
        const Ptr weapon = Call<Ptr>(Address::HandleGet, handles + Ptr(i) * kHandlesBytes), object = weapon ? At<Ptr>(weapon + Engine::kInstanceObject) : 0;
        if (object) out.push_back(At<ObjectId>(object + kObjectNumber));
    }
    return out;
}

// ---- the level's scripts -----------------------------------------------------------------------------------------------
// Many look the player up when the level starts and keep it: their links go to the new one.
std::uint32_t& ScriptFlags(Ptr object) { return At<std::uint32_t>(At<Ptr>(kScriptTable) + (At<std::uint32_t>(object + 4) >> 1) * 8); }
void TellCollector(Ptr object) {   // (links made while it marks)
    if (At<int>(kScriptPhase) == 1) Call<void>(Address::MarkScriptObject, object);
}
Ptr HoldScript(Ptr instance) {
    const Ptr script = At<Ptr>(instance + Engine::kInstanceScript);
    if (!script) return 0;
    TellCollector(script);
    ScriptFlags(script) += kScriptHolder;
    return script;
}
void LetGoOfScript(Ptr script) {
    if (!script) return;
    std::uint32_t& flags = ScriptFlags(script);
    flags -= kScriptHolder;
    if (flags < kScriptHolder && At<int>(kScriptPhase)) At<std::uint8_t>(kScriptAnotherRound) = 1;
}
void MoveScriptLinks(Ptr old, Ptr instance) {
    if (!old) return;
    const Ptr now = At<Ptr>(instance + Engine::kInstanceScript);
    if (now && now != old) {
        const ScriptLinks::Objects objects{At<std::uint32_t>(kScriptTable), At<std::uint32_t>(At<Ptr>(kScriptCollector) + 8),
                                           Address::ScriptNameFunction, static_cast<std::uint32_t>(kScriptThreadFunctions)};
        const int links = ScriptLinks::Redirect(objects, static_cast<std::uint32_t>(old), static_cast<std::uint32_t>(now));
        if (links) TellCollector(now);
        Log::Writef("Character: %d of the level's script links go to the new character", links);
    }
    LetGoOfScript(old);
}

// ---- out and in --------------------------------------------------------------------------------------------------------
// The record an instance is born from (0x5E3270)
struct alignas(16) Intro {
    float rotation[4];
    float position[4];
    float unused20[8];
    float scale[4];
    ObjectId object;
    std::uint16_t one;
    const char* name;
    std::int32_t id;
    float zero5C;
    std::uint16_t animation;
    std::uint8_t rest[0x3E];
};
static_assert(sizeof(Intro) == 0xA0 && offsetof(Intro, object) == 0x50 && offsetof(Intro, id) == 0x58 && offsetof(Intro, animation) == 0x60);
Intro g_intro;   // (the instance keeps its address)

// The level's own record of the player, when it was born from one: the game puts whoever is chosen into the same one
Intro* LevelIntro(Ptr instance) {
    const Ptr intro = At<Ptr>(instance + kInstanceIntro);
    for (int i = 0; intro && i < kStreamTrackerCount; ++i) {
        const Ptr unit = kStreamTrackers + Ptr(i) * kStreamTrackerBytes;
        if (At<std::uint8_t>(unit + 4) != 2) continue;
        const Ptr level = At<Ptr>(unit + 8), list = level ? At<Ptr>(level + 0x74) : 0;
        if (!list) continue;
        const Ptr first = At<Ptr>(list + 0x10);
        const std::uint32_t count = At<std::uint32_t>(list + 0xC);
        if (intro >= first && intro < first + count * sizeof(Intro) && (intro - first) % sizeof(Intro) == 0) return reinterpret_cast<Intro*>(intro);
    }
    return nullptr;
}
Ptr Birth(Intro* levels, int unit, ObjectId object, const float (&position)[4], const float (&rotation)[4]) {
    const Ptr loaded = Objects::Get(object), block = loaded ? At<Ptr>(loaded + kObjectBlock) : 0;
    if (!block) return 0;
    for (Intro* intro : {levels, &g_intro}) {
        if (!intro) continue;
        if (intro == &g_intro) {
            g_intro = {};
            g_intro.scale[0] = g_intro.scale[1] = g_intro.scale[2] = 1.0f;
            g_intro.one = 1;
            g_intro.name = "DebugPlayer";   // (the game's own name for one)
            g_intro.id = -1;
        }
        std::memcpy(intro->position, position, sizeof(intro->position));
        std::memcpy(intro->rotation, rotation, sizeof(intro->rotation));
        intro->object = object;
        if (At<std::uint8_t>(block) & 1) intro->animation = At<std::uint16_t>(block + 0xBC);
        if (const Ptr born = Call<Ptr>(Address::IntroduceInstance, intro, unit, 0, 0)) return born;
        Log::Writef("Character: %s was not born from %s record", NameOf(object), intro == &g_intro ? "its own" : "the level's");
    }
    return 0;
}

// The free instance goes first in the list, so that the next one born is at the same address: what points at the player
// without a handle goes on doing so.
void PutFirst(Ptr instance) {
    const Ptr first = At<Ptr>(kFreeInstances);
    if (first == instance) return;
    Ptr found = 0;
    for (Ptr at = first; at; at = At<Ptr>(at + 8))
        if (at == instance) found = at;
    if (!found) return;
    const Ptr next = At<Ptr>(instance + 8), previous = At<Ptr>(instance + 0xC);
    if (previous) At<Ptr>(previous + 8) = next;
    if (next) At<Ptr>(next + 0xC) = previous;
    At<Ptr>(instance + 8) = first;
    At<Ptr>(instance + 0xC) = 0;
    At<Ptr>(first + 0xC) = instance;
    At<Ptr>(kFreeInstances) = instance;
}

bool TakeOut(const Now& now) {
    At<std::uint8_t>(now.player + Engine::kPlayerOwnsCamera) = 0;   // its cameras go on with the next one
    Call<void>(Address::RemoveChildren, reinterpret_cast<void*>(now.instance));
    std::uint32_t& flags = At<std::uint32_t>(now.instance + Engine::kInstanceFlags);
    flags = (flags & ~Engine::kInstanceKeep) | Engine::kInstanceRemove;
    Call<void>(Address::CleanUpInstances);
    if (Engine::PlayerCount()) Call<void>(Address::CleanUpInstances);
    if (Engine::PlayerCount()) {   // (never seen)
        At<std::uint8_t>(now.player + Engine::kPlayerOwnsCamera) = 1;
        return false;
    }
    PutFirst(now.instance);
    return true;
}

// The cameras of the player that left, with where they are and what the level told them, instead of new ones
void HandCameras(Ptr player, Ptr instance, Ptr oldInstance, Ptr cameras) {
    const Ptr own = At<Ptr>(player + Engine::kPlayerCamera);
    if (!cameras || own == cameras || !At<std::uint8_t>(player + Engine::kPlayerOwnsCamera)) return;
    int places = 0;
    for (std::size_t at = 0; at < Engine::kPlayerBytes; at += 4)
        if (At<Ptr>(player + at) == own) {
            At<Ptr>(player + at) = cameras;
            ++places;
        }
    CallSlot<void>(own, 0, 1);   // deletes it
    Call<void>(Address::SetCameraInstance, reinterpret_cast<void*>(instance));
    const Ptr camera = At<Ptr>(cameras + Engine::kManagerGameCamera);
    if (instance != oldInstance)   // (never seen: another address: every camera starts anew)
        CallSlot<void>(cameras, 0xF0, reinterpret_cast<void*>(instance));
    else if (camera) CallThis<void>(Address::GameCameraApplySettings, camera, reinterpret_cast<void*>(instance));
    Log::Writef("Character: the cameras go on with the new character (%d places)", places);
}

// How the one who plays is, for the log: before a change and a few times after it
struct {
    ULONGLONG since = 0;                 // 0: none asked for
    std::size_t next = 0;
    float from[3] = {};
} g_reports;
constexpr std::size_t kInstanceFlags2 = 0x18, kInstanceBones = 0x80, kInstanceAnimation = 0x2B0, kPlayerState = 4, kBoneBytes = 0x40;
constexpr std::size_t kCameraPosition = 0x40;    // (its matrix' last row)
constexpr int kHips = 1, kHead = 7;
void Report(const char* when) {
    Ptr player = 0, instance = 0;
    if (!Engine::LocalPlayer(player, instance)) return Log::Writef("Character: %s: nobody plays", when);
    const auto* const at = reinterpret_cast<const float*>(instance + Engine::kInstancePosition);
    const float moved = std::hypot(at[0] - g_reports.from[0], at[1] - g_reports.from[1], at[2] - g_reports.from[2]);
    const Ptr object = At<Ptr>(instance + Engine::kInstanceObject), health = At<Ptr>(instance + Engine::kInstanceHealth),
              inventory = At<Ptr>(player + Engine::kPlayerInventory), bones = At<Ptr>(instance + kInstanceBones);
    const auto held = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
    Log::Writef("Character: %s: %s at (%.0f, %.0f, %.0f), %.0f units moved, keys %s%s%s%s, state %08X, animation %d, flags %08X %08X, "
                "instance %08X %08X, controls %s, health %d / %d",
                when, NameOf(object ? At<ObjectId>(object + kObjectNumber) : ObjectId(0)), at[0], at[1], at[2], moved, held('W') ? "W" : "-",
                held('A') ? "A" : "-", held('S') ? "S" : "-", held('D') ? "D" : "-", unsigned(At<std::uint32_t>(player + kPlayerState)),
                At<Ptr>(instance + kInstanceAnimation) ? int(Call<std::uint16_t>(Address::AnimationOf, reinterpret_cast<void*>(instance), 0)) : -1,
                unsigned(At<std::uint32_t>(player + Engine::kPlayerFlags)), unsigned(At<std::uint32_t>(player + Engine::kPlayerFlags2)),
                unsigned(At<std::uint32_t>(instance + Engine::kInstanceFlags)), unsigned(At<std::uint32_t>(instance + kInstanceFlags2)),
                Call<bool>(Address::PlayerMayAct, reinterpret_cast<void*>(player)) ? "on" : "off", health ? At<int>(health + 8) : 0,
                health ? At<int>(health + 0xC) : 0);
    const std::vector<ObjectId> weapons = inventory ? WeaponsOf(inventory) : std::vector<ObjectId>{};
    std::string has, stay;
    for (const ObjectId weapon : weapons) has += std::string(has.empty() ? "" : ", ") + NameOf(weapon);
    for (const ObjectId one : g_staying) stay += std::string(stay.empty() ? "" : ", ") + NameOf(one);
    const auto height = [&](int bone) { return bones ? At<float>(bones + bone * kBoneBytes + 0x38) - at[2] : 0.0f; };
    const Ptr manager = Engine::CameraManagerOf(player), camera = manager ? At<Ptr>(manager + Engine::kManagerCurrent) : 0;
    const auto* const eye = reinterpret_cast<const float*>(camera + kCameraPosition);
    Log::Writef("Character: ... hips %.0f and head %.0f above the root; place %d in hand of (%s); camera at (%.0f, %.0f, %.0f), %.0f units "
                "away%s%s; time %.2f; %d units loaded; staying: %s",
                height(kHips), height(kHead), inventory ? At<int>(inventory + kWeaponInHand) : -1, has.c_str(),
                camera ? eye[0] : 0.0f, camera ? eye[1] : 0.0f, camera ? eye[2] : 0.0f,
                camera ? std::hypot(eye[0] - at[0], eye[1] - at[1], eye[2] - at[2]) : 0.0f, ThirdPerson::Active() ? " (F5)" : "",
                Features::FreeCamera() ? " (F4)" : "", At<float>(Address::kTimeMult), g_unitCount, stay.empty() ? "nothing" : stay.c_str());
}
void TickReports() {
    if (!g_reports.since) return;
    if (GetTickCount64() - g_reports.since < kReportsAfter[g_reports.next]) return;
    char when[32];
    std::snprintf(when, sizeof(when), "%.1f s later", kReportsAfter[g_reports.next] / 1000.0f);
    Report(when);
    if (++g_reports.next >= std::size(kReportsAfter)) g_reports.since = 0;
}

// ---- the pictures in the HUD -------------------------------------------------------------------------------------------
// The HUD's script asks once for the first player's pictures, when the HUD is made at a level's start: the plate with the name, and
// the face, dark and bright. Up to 0.1.8 they stayed those of whoever was played then. Here the same three get new pictures, by the
// functions that the script calls. (The other screens are made anew each time they open, and ask then.)
constexpr std::uint32_t kHudPlate = 0xAB0, kHudFaces[] = {0x19C, 0x1B4}, kHudPictures[] = {kHudPlate, kHudFaces[0], kHudFaces[1]};
constexpr std::uint32_t kInPlace = 0xA;          // a field's kind (its low 4 bits): a thing of the game's own, right there
constexpr Ptr kPictureFunctions = 0x935DFC;      // a script's picture (uibitmap) begins with these; +4 what draws it, once it has one
constexpr std::size_t kPictureDrawn = 4, kDrawnTexture = 0x210;   // (what draws it: +0x210, and there +4, the texture)
bool g_pictures = false;

int PictureShown(Ptr picture) {
    const Ptr drawn = At<Ptr>(picture + kPictureDrawn), texture = drawn ? At<Ptr>(drawn + kDrawnTexture) : 0;
    return texture ? At<int>(texture + 4) : -1;
}
// Its script is the one these places are from: there is a picture at each of them, by its class's list of fields and by what is there.
// (A mod's script may be another one.) Its class's number, 0x1B, is no part of this: that is in the file only, for the loader puts
// a class's address in the place of each number. 0.1.8 asked for the number and so left every HUD alone.
bool HudIsKnown(Ptr script, Ptr values, std::string& why) {
    const Ptr type = At<Ptr>(script + kScriptType), about = type ? At<Ptr>(type + kTypeAbout) : 0, fields = about ? At<Ptr>(about + kTypeFields) : 0;
    const int count = fields ? At<int>(fields - 4) : 0;
    for (const std::uint32_t place : kHudPictures) {
        Ptr field = 0;
        for (int i = 0; i < count && !field; ++i)
            if (At<std::uint16_t>(fields + Ptr(i) * kFieldBytes + kFieldPlace) == place) field = fields + Ptr(i) * kFieldBytes;
        const std::uint32_t kind = field ? At<std::uint32_t>(field + kFieldKind) : 0;
        const Ptr there = (kind & 0xF) == kInPlace ? At<Ptr>(values + place) : 0;
        if (there == kPictureFunctions) continue;
        char text[128];
        std::snprintf(text, sizeof(text), "no picture at +%X (%d fields, that one's kind %X, %08X there)", place, count, kind, unsigned(there));
        why = text;
        return false;
    }
    return true;
}
void ShowInHud(ObjectId object) {
    const Ptr hud = At<Ptr>(kHud), script = hud ? At<Ptr>(hud + 4) : 0, fields = script ? At<Ptr>(script + kScriptFields) : 0;
    if (!g_pictures || !fields || !At<Ptr>(Address::kCharactersBank)) return;   // (no HUD now: it asks when it is made)
    std::string why;
    if (!HudIsKnown(script, fields, why)) return Log::Write("Character: the HUD keeps its pictures: its script is not the game's own, " + why);
    const int number = object;
    const Ptr self = reinterpret_cast<Ptr>(&number);
    const int plate = CallThis<int>(Address::CharacterPlate, self), faces[] = {CallThis<int>(Address::CharacterFace, self, 0),
                                                                              CallThis<int>(Address::CharacterFace, self, 1)};
    const auto show = [&](std::uint32_t place, int picture) {
        if (picture != -1) CallThis<int>(Address::SetPicture, fields + place, picture);
    };
    const int before = PictureShown(fields + kHudFaces[0]);
    show(kHudPlate, plate);
    for (int i = 0; i < 2; ++i) show(kHudFaces[i], faces[i]);
    Log::Writef("Character: the HUD shows %s (face %X, before %X; bright %X, plate %X)", NameOf(object), PictureShown(fields + kHudFaces[0]), before,
                PictureShown(fields + kHudFaces[1]), PictureShown(fields + kHudPlate));
}

// ---- the packs' characters speak their own words -----------------------------------------------------------------------
// The packs "Kane & Lynch" and "Raziel and Kain" have their own recordings: lines in place of Lara's and Totec's in the levels, and
// the levels' cutscenes and two films once more (_kl, _rk), with their subtitles in them. The game takes them by the pack that is
// active. One is so only in its own mode, for it decides about the levels and the scores as well: so none is made active here. The
// active pack's lines (the game itself has none) make room for those of the pack whose character is played, and a cutscene or a film
// is looked up as if that pack was the active one. For one player alone: with two, everybody has Lara's and Totec's words.
int PackPlayed() {   // whose words are right now: a pack's, 0 the game's own; -1: as the game has it
    Ptr player = 0, instance = 0;
    if (Engine::PlayerCount() != 1 || Engine::Online() || !Engine::LocalPlayer(player, instance)) return -1;
    const Ptr object = At<Ptr>(instance + Engine::kInstanceObject);
    const int known = object ? KnownOf(At<ObjectId>(object + kObjectNumber)) : -1;
    return known >= 0 && PackThere(kKnown[known].pack) ? kKnown[known].pack : -1;
}
struct {
    int pack = -1, active = -1;          // when last looked
    Ptr place = 0, its = 0;              // the active pack's place in the list, and what the game has there; 0: nothing changed
} g_lines;
void WatchLines() {
    const int pack = PackPlayed(), active = At<int>(kActivePack);
    if (pack == g_lines.pack && active == g_lines.active) return;
    if (g_lines.place) At<Ptr>(g_lines.place) = g_lines.its;
    g_lines = {pack, active};
    const Ptr lines = At<Ptr>(kLines);
    if (pack < 0 || pack == active || active < 0 || active >= kPackNumbers || !lines || At<int>(kLinesCount) != kPackNumbers) return;
    g_lines.place = lines + Ptr(active) * 4;
    g_lines.its = At<Ptr>(g_lines.place);
    const Ptr theirs = At<Ptr>(lines + Ptr(pack) * 4);
    At<Ptr>(g_lines.place) = theirs;
    if (pack) Log::Writef("Character: %d lines of the pack %s in place of the game's own", theirs ? At<int>(theirs) : 0, PackName(pack));
}

struct AsPack {   // one look-up as in the mode of the pack whose character is played
    const int active = At<int>(kActivePack);
    AsPack() {
        if (const int pack = PackPlayed(); pack >= 0) At<int>(kActivePack) = pack;
    }
    ~AsPack() { At<int>(kActivePack) = active; }
};
using CutscenePrepareFn = bool(__fastcall*)(void* cutscene, void*);
CutscenePrepareFn g_cutscenePrepare = nullptr;
bool __fastcall HookCutscenePrepare(void* cutscene, void*) {
    const AsPack words;
    return g_cutscenePrepare(cutscene, nullptr);
}
using CutscenePlayFn = bool(__fastcall*)(void* cutscene, void*, bool open);
CutscenePlayFn g_cutscenePlay = nullptr;
bool __fastcall HookCutscenePlay(void* cutscene, void*, bool open) {
    const AsPack words;
    return g_cutscenePlay(cutscene, nullptr, open);
}
using FilmAskedFn = void(__cdecl*)(void* film, bool option);
FilmAskedFn g_filmAsked = nullptr;
void __cdecl HookFilmAsked(void* film, bool option) {
    const AsPack words;
    g_filmAsked(film, option);
}
// One that a level has open already has the words of whoever left. The game lets go of a cutscene that has waited for 15 seconds, and
// the level's script opens it again: that much sooner.
void OpenCutscenesAgain() {
    for (int i = 0; i < kCutsceneCount; ++i) {
        const Ptr cutscene = kCutscenes + Ptr(i) * kCutsceneBytes;
        if (At<Ptr>(cutscene) && At<int>(cutscene + kCutsceneNumber) != At<int>(kCutscenePlayed)) At<float>(cutscene + kCutsceneWaits) = 0.0f;
    }
}

struct Step {   // where a change is, in the log: the last line tells what a crash came from
    const char* what;
    explicit Step(const char* text) : what(text) { Log::Writef("Character: ... %s", what); }
};

// Between two frames. The new character is loaded already, or can only be loaded once the old one is gone.
void Change(const Now& now, ObjectId object, bool loadInBetween) {
    const int to = KnownOf(object);
    const Known &old = kKnown[now.known], &next = kKnown[to];
    Log::Writef("Character: %s -> %s, health %d / %d%s", old.object, next.object, At<int>(now.health + 8), At<int>(now.health + 0xC),
                loadInBetween ? " (loaded in between)" : "");
    std::memcpy(g_reports.from, reinterpret_cast<const void*>(now.instance + Engine::kInstancePosition), sizeof(g_reports.from));
    Report("before");
    const bool fly = Features::FlyModeEnabled();
    if (fly) Features::SetFlyMode(false);
    ThirdPerson::BeforeChange();
    if (const Ptr device = At<Ptr>(Address::kDeviceManager)) CallThis<void>(Address::WaitForDrawing, At<Ptr>(device + 0x28C));

    Step{"what it carries"};
    static Kept kept;
    const std::vector<ObjectId> weapons = WeaponsOf(now.inventory);
    Keep(now, kept);
    Carry(now, kept, next.side, weapons);
    float position[4], rotation[4] = {};
    std::memcpy(position, reinterpret_cast<const void*>(now.instance + Engine::kInstancePosition), sizeof(position));
    rotation[2] = At<float>(now.instance + Engine::kInstanceRotation + 8);
    const Ptr cameras = At<Ptr>(now.player + Engine::kPlayerCamera);
    Intro* const intro = LevelIntro(now.instance);
    const Ptr script = HoldScript(now.instance);
    bool ours = !loadInBetween;   // the next one is loaded, one reference of ours on it
    const auto giveUp = [&](const std::string& why) {   // (never seen) begun, and cannot be ended: from the checkpoint again
        PutSaveBack(kept);
        LetGoOfScript(script);
        if (ours) Stay(object);
        Say(why + ": the checkpoint is loaded again");
        At<std::uint32_t>(Address::kStreamFlags) |= 0x80000;
    };

    Step{"the old one out"};
    if (!TakeOut(now)) return giveUp("the game did not let " + std::string(old.figure) + " go");
    ObjectId played = object;
    if (loadInBetween) {
        LetGoOfOthers(next.build);
        LetGoOfDifferences(now.number);
        ours = LoadNow(object);
        if (!ours) {
            Log::Writef("Character: %s could not be loaded: back to %s", next.object, old.object);
            Call<void>(Address::PlayerObjectRelease, int(object));
            ReleaseAll(now.number);
            played = now.number;
            LoadNow(played);
        }
    }

    Step{"the new one in"};
    Ptr instance = Birth(intro, now.unit, played, position, rotation);
    if (!instance && !loadInBetween) {   // (never seen) the old one again: it is still loaded
        played = now.number;
        instance = Birth(intro, now.unit, played, position, rotation);
    }
    const Ptr player = instance ? At<Ptr>(instance + kInstancePlayer) : 0;
    if (!player) return giveUp(std::string(next.figure) + " could not be made");
    At<int>(player + Engine::kPlayerController) = now.controller;
    At<int>(player + Engine::kPlayerController2) = now.controller2;
    Call<void>(Address::ResetView, reinterpret_cast<void*>(player));
    const ObjectId stands = At<ObjectId>(At<Ptr>(instance + Engine::kInstanceData) + kCompanion);
    if (stands && !TrackerOf(stands) && Call<Ptr>(Address::ObjectLoad, int(stands))) g_staying.push_back(stands);   // for the cutscenes

    Step{"its cameras"};
    HandCameras(player, instance, now.instance, cameras);
    Step{"its things"};
    GiveBack(kept, player, instance);
    Step{"the scripts"};
    MoveScriptLinks(script, instance);
    Call<void>(Address::FocusInstance, reinterpret_cast<void*>(instance));

    // The level lets go of who is in this table when it ends
    const Known& in = kKnown[KnownOf(played)];
    int& chosen = At<int>(Address::kSelectedCharacters + Ptr(now.index) * kSelectedRow);
    if (chosen != g_chosen.ours) g_chosen.before = chosen;
    chosen = g_chosen.ours = played;
    if (now.known < kOutfits) g_lastLara = now.number;
    if (KnownOf(played) < kOutfits) g_lastLara = played;
    g_lastOf[old.side] = now.number;
    g_lastOf[in.side] = played;
    Step{"its pictures and words"};
    ShowInHud(played);
    if (in.pack != old.pack) OpenCutscenesAgain();
    g_leaving.object = played == object ? now.number : loadInBetween ? ObjectId(0) : object;
    g_leaving.stays = played == object && !loadInBetween && old.build != next.build;
    g_leaving.frames = 0;
    g_leaving.weapons = weapons;
    g_leaving.fly = fly;
    StayNoLonger(played);   // (it has a reference of its own now)
    g_reports.since = GetTickCount64();
    g_reports.next = 0;
    Say(played != object ? std::string(next.figure) + " could not be loaded" : "", played != object);
    Log::Writef("Character: %s is in the game (instance %08X, was %08X), health %d / %d, %d weapons", in.object, unsigned(instance),
                unsigned(now.instance), At<int>(At<Ptr>(instance + Engine::kInstanceHealth) + 8),
                At<int>(At<Ptr>(instance + Engine::kInstanceHealth) + 0xC), int(WeaponsOf(At<Ptr>(player + Engine::kPlayerInventory)).size()));
}

// ---- once a frame ------------------------------------------------------------------------------------------------------
int CurrentKnown(int& controller) {
    Ptr player = 0, instance = 0;
    controller = -1;
    if (!Engine::LocalPlayer(player, instance)) return -1;
    controller = At<int>(player + Engine::kPlayerController);
    const Ptr object = At<Ptr>(instance + Engine::kInstanceObject);
    return object ? KnownOf(At<ObjectId>(object + kObjectNumber)) : -1;
}
bool Leaving() { return g_leaving.object || !g_leaving.weapons.empty(); }
void TickLeaving() {   // (the last pictures with it are drawn by then)
    if (++g_leaving.frames < kFramesBeforeRelease) return;
    for (const ObjectId weapon : g_leaving.weapons) Stay(weapon);
    if (g_leaving.object && g_leaving.stays) {
        ReleaseAllBut(1, g_leaving.object);
        if (!Stays(g_leaving.object)) g_staying.push_back(g_leaving.object);
        // one of each build is enough, and one of them is played
        int controller = -1;
        const int played = CurrentKnown(controller);
        for (const ObjectId object : std::vector<ObjectId>(g_staying)) {
            const int known = KnownOf(object);
            if (known >= 0 && played >= 0 && kKnown[known].build == kKnown[played].build) StayNoLonger(object);
        }
        Log::Writef("Character: %s stays loaded until the level ends", NameOf(g_leaving.object));
    } else if (g_leaving.object) {
        ReleaseAll(g_leaving.object);
        Log::Writef("Character: %s released%s", NameOf(g_leaving.object), TrackerOf(g_leaving.object) ? " (still loaded)" : "");
    }
    if (g_leaving.fly) Features::SetFlyMode(true);
    g_leaving = {};
}
void DropLoad(const std::string& why) {
    if (TrackerOf(g_load.object)) Call<void>(Address::PlayerObjectRelease, int(g_load.object));
    g_load = {};
    Say(why);
}
void TickLoad() {
    const ObjectId object = g_load.object;
    const ULONGLONG spent = GetTickCount64() - g_load.since;
    if (!TrackerOf(object)) return DropLoad("the game stopped loading it");   // (a level's start does)
    if (Engine::Loading() || Engine::PlayerCount() != 1) return DropLoad("not while a level loads");
    if (!Ready(object)) {
        if (spent > kLoadLimit) return DropLoad(std::string(NameOf(object)) + " could not be loaded");
        // the game reads its files a step a frame: a few more bring it sooner
        const ULONGLONG until = GetTickCount64() + 8;
        while (!Ready(object) && GetTickCount64() < until)
            if (!Call<bool>(Address::FileSystemPoll)) SwitchToThread();
        if (!Ready(object)) return;
    }
    if (!g_load.told) {
        Log::Writef("Character: %s loaded beside the one played in %u ms", NameOf(object), unsigned(spent));
        g_load.told = true;
    }
    Now now;
    std::string why;
    if (!Look(now, why)) {   // (a cutscene, a death: when it is over)
        if (spent > kWaitLimit) DropLoad(why);
        return;
    }
    if (now.number == object) return DropLoad("");
    g_load = {};
    Change(now, object, false);
}
void Begin(ObjectId object) {
    Now now;
    std::string why;
    if (!Look(now, why)) return Say(why);
    const int to = KnownOf(object);
    if (to < 0 || now.number == object) return;
    MEMORYSTATUSEX memory{sizeof(memory)};   // (the one who leaves is let go of some frames later)
    if (!TrackerOf(object) && GlobalMemoryStatusEx(&memory) && memory.ullAvailVirtual < (220ull << 20))
        return Say("not enough memory left in the game for a second character (" + std::to_string(memory.ullAvailVirtual >> 20) + " MB)");
    if (!SideBySide(kKnown[now.known].build, kKnown[to].build)) return Change(now, object, true);
    if (!Call<Ptr>(Address::ObjectLoad, int(object))) return Say(std::string(NameOf(object)) + " could not be loaded");
    g_load = {object, GetTickCount64(), false};
    Say("", false);
}
void Tick() {
    TickReports();
    if (Leaving()) return TickLeaving();
    if (g_load.object) return TickLoad();
    if (const int object = g_request.exchange(0)) Begin(static_cast<ObjectId>(object));
}
// What stays goes with its level: when none of the units that were there is loaded any more. (The units come and go one by one
// as a level is walked through.) That is after the game has let go of its own characters and before it reads those of the next
// level, which may be Raziel's or Kain's: other things under Lara's numbers.
void WatchUnits() {
    int now[kStreamTrackerCount], count = 0;
    bool same = g_unitCount == 0;
    for (int i = 0; i < kStreamTrackerCount; ++i) {
        const Ptr unit = kStreamTrackers + Ptr(i) * kStreamTrackerBytes;
        if (At<std::uint8_t>(unit + 4) != 2) continue;
        now[count] = At<int>(unit);
        same = same || std::find(g_units, g_units + g_unitCount, now[count]) != g_units + g_unitCount;
        ++count;
    }
    std::copy(now, now + count, g_units);
    g_unitCount = count;
    if (same) return;
    if (Leaving()) {   // (the level ended right after a change)
        for (const ObjectId weapon : g_leaving.weapons) ReleaseOne(weapon);
        if (g_leaving.object) ReleaseAll(g_leaving.object);
        g_leaving = {};
    }
    if (g_staying.empty()) return;
    Log::Writef("Character: the level is gone: %d objects that stayed loaded for it given back", int(g_staying.size()));
    for (const ObjectId object : g_staying) ReleaseOne(object);
    g_staying.clear();
}
void Watch() {   // (in the loading loops too)
    WatchUnits();
    WatchWetsuit();
    WatchChosen();
    WatchLines();
    if (!Engine::Loading()) return;
    g_carried[0].clear();
    g_carried[1].clear();
}

// ---- for the menu and the keys -----------------------------------------------------------------------------------------
bool Request(int known) {
    std::string why;
    Now now;
    if (!g_available || Busy()) return false;
    if (!Look(now, why)) {
        Say(why, false);
        return false;
    }
    const ObjectId object = NumberOf(known);
    if (!object) return false;
    if (!CanPlay(known)) {
        Say(WhyNot(known), false);
        return false;
    }
    g_request = object;
    return true;
}
// Figures: Lara, then the others in the order of the table
constexpr int kFigures = kKnownCount - kOutfits + 1;
int KnownOfFigure(int figure) {
    if (figure > 0) return kOutfits + figure - 1;
    const int last = KnownOf(g_lastLara);
    return last >= 0 && last < kOutfits ? last : 0;
}
// Who can play the part that is being played (nobody plays: Lara's). The wetsuit only when it is in the game.
std::vector<int> Part(int current) {
    std::vector<int> part;
    for (const int known : kRound)
        if (kKnown[known].side == (current < 0 ? 0 : kKnown[current].side) && (known != kWetsuit || WetsuitInGame())) part.push_back(known);
    return part;
}
bool Nobody() {   // a key was pressed, and there is nobody to change: says why
    Now now;
    std::string why;
    if (g_available && !Look(now, why)) Say(why, false);
    return false;
}
}  // namespace

void Init() {
    g_available = Engine::Matches(
        {Address::ObjectLoad, Address::ObjectRelease, Address::PlayerObjectRelease, Address::IntroduceInstance, Address::RemoveChildren,
         Address::CleanUpInstances, Address::ResetView, Address::SetCameraInstance, Address::CharacterUnlocked, Address::MarkScriptObject,
         Address::ScriptNameFunction, Address::PlayerInit, Address::PlayerIndex, Address::SaveSlot, Address::PlayerRecord,
         Address::SaveInventory, Address::SaveScore, Address::SaveHealth, Address::UpgradesChanged, Address::HandleGet,
         Address::FocusInstance, Address::PostMessage, Address::FileSystemPoll, Address::WaitForDrawing, Address::GameCameraApplySettings,
         Address::AnimationOf, Address::PlayerMayAct, Address::PackOpen},
        g_why);
    if (g_available && At<std::uint32_t>(kPlayerFunctions) != Address::PlayerInit) {
        g_available = false;
        g_why = "the players' functions are not as in Steam's lcgol.exe";
    }
    if (g_available && !(Engine::AddFrameTick(&Tick) && Engine::AddPumpTick(&Watch))) {
        g_available = false;
        g_why = "no room in the game's frame";
    }
    if (g_available) {
        g_playerInit = reinterpret_cast<PlayerInitFn>(static_cast<Ptr>(Address::PlayerInit));
        At<std::uint32_t>(kPlayerFunctions) = static_cast<std::uint32_t>(reinterpret_cast<Ptr>(&HookPlayerInit));
        if (!Engine::Hook(Address::ActorsReady, reinterpret_cast<void*>(&HookActorsReady), reinterpret_cast<void**>(&g_actorsReady)))
            Log::Write("Character: Totec's side plays Lara's part in cutscenes when it is played alone");
        // (offered by the game's menus only when the lobby cannot be told of it; F9 has it anyway)
        if (!Engine::Hook(Address::LobbyCharacter, reinterpret_cast<void*>(&HookLobbyCharacter), reinterpret_cast<void**>(&g_lobbyCharacter)) ||
            !Engine::Hook(Address::CharacterUnlocked, reinterpret_cast<void*>(&HookCharacterUnlocked), reinterpret_cast<void**>(&g_characterUnlocked)))
            Log::Write("Character: the wetsuit cannot be chosen in the game's menus, only with F9");
        else if (!Engine::Matches(Address::ScreenEntered) || !g_characterScreen.Make(kCharacterScreenTable, kScreenFunctions, "the character screen") ||
                 !g_characterScreen.Replace(kScreenEntered, Address::CharacterScreenEntered, reinterpret_cast<void*>(&HookCharacterScreenEntered),
                                            reinterpret_cast<void**>(&g_characterScreenEntered)))
            Log::Write("Character: without one of the packs the game's menu goes past the character screen (F9 has the wetsuit)");
        std::string why;
        g_pictures = Engine::Matches({Address::SetPicture, Address::CharacterFace, Address::CharacterPlate}, why);
        if (!g_pictures) Log::Write("Character: the HUD keeps the pictures of the first one played: " + why);
        const bool cutscenes =
            Engine::Hook(Address::CutscenePrepare, reinterpret_cast<void*>(&HookCutscenePrepare), reinterpret_cast<void**>(&g_cutscenePrepare)) &&
            Engine::Hook(Address::CutscenePlay, reinterpret_cast<void*>(&HookCutscenePlay), reinterpret_cast<void**>(&g_cutscenePlay));
        const bool films = Engine::Hook(Address::FilmAsked, reinterpret_cast<void*>(&HookFilmAsked), reinterpret_cast<void**>(&g_filmAsked));
        if (!cutscenes || !films) Log::Write("Character: the packs' characters have Lara's and Totec's words in cutscenes or films");
    }
    Log::Writef("Character: F1 and F9 %s", g_available ? "available" : ("unavailable: " + g_why).c_str());
}

bool Available() { return g_available; }
bool Busy() { return g_request || g_load.object || Leaving(); }
std::string Status() {
    if (!g_available) return g_why;
    Now now;
    std::string why;
    if (!Busy() && !Look(now, why)) return why;
    std::lock_guard lock(g_sayMutex);
    return g_said;
}

std::vector<Figure> Figures() {
    std::vector<Figure> out;
    int controller = -1;
    const int current = CurrentKnown(controller);
    for (int i = 0; i < kFigures; ++i) {
        const int known = KnownOfFigure(i);
        Figure figure;
        figure.name = kKnown[known].figure;
        figure.object = NumberOf(known);
        figure.allowed = figure.object && CanPlay(known);
        figure.taken = false;
        figure.current = i == 0 ? current >= 0 && current < kOutfits : current == known;
        out.push_back(figure);
    }
    return out;
}
bool RequestFigure(int index) { return index >= 0 && index < kFigures && Request(KnownOfFigure(index)); }
bool RequestNext() {
    int controller = -1;
    const int current = CurrentKnown(controller);
    if (current < 0) return Nobody();
    const int other = 1 - kKnown[current].side, last = KnownOf(g_lastOf[other]);
    return Request(last >= 0 && CanPlay(last) ? last : other ? kTotec : 0);
}

std::vector<Outfit> Outfits() {
    std::vector<Outfit> out;
    int controller = -1;
    const int current = CurrentKnown(controller);
    for (const int i : Part(current)) {
        const Known& known = kKnown[i];
        Outfit outfit{known.outfit ? known.outfit : known.figure, known.object, NumberOf(i), CanPlay(i), i == current, i == kWetsuit, i < kOutfits, ""};
        if (!outfit.allowed) outfit.note = "It cannot be played: " + WhyNot(i);
        else if (i == kWetsuit) outfit.note = "Underworld's, from the mod Wetsuit Outfit. Never in an online game: a partner does not have it";
        else if (known.pack) outfit.note = std::string("From the pack ") + PackName(known.pack) + ", with the character's own voice";
        else if (current < 0 || Unlocked(i, controller)) outfit.note = "The game's own menu lets you choose it";
        else outfit.note = "A reward you have not earned yet. It can be played here all the same; your progress stays as it is";
        out.push_back(outfit);
    }
    return out;
}
bool RequestOutfit(int index) {
    int controller = -1;
    const std::vector<int> part = Part(CurrentKnown(controller));
    return index >= 0 && index < static_cast<int>(part.size()) && Request(part[index]);
}
bool RequestNextOutfit() {
    int controller = -1;
    const int current = CurrentKnown(controller);
    if (current < 0) return Nobody();
    const std::vector<int> part = Part(current);
    const std::size_t at = std::find(part.begin(), part.end(), current) - part.begin();
    for (std::size_t step = 1; step < part.size(); ++step)
        if (const int next = part[(at + step) % part.size()]; CanPlay(next)) return Request(next);
    Say("there is nobody else to play this part", false);   // (never seen)
    return false;
}
}  // namespace Character
