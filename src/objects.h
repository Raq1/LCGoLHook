#pragma once
// The game's objects (what instances are made of): the list of their names and numbers, and which are loaded.
// On the game's thread only.
#include <cstddef>
#include <cstdint>

namespace Objects {
using Id = std::uint16_t;   // its place in the game's list, from 1 on

int Count();                      // 0 until the game has read its list; it stays as it is from then on
Id NumberOf(const char* name);    // 0: none of that name (whatever its case)
const char* NameOf(Id object);    // "?" for none
bool FilesReady();                // the game can be asked about files
bool HasFile(Id object);          // (some names of the list have none)
bool IsPlayable(Id object);       // one of the playable characters: the game's own list of them

std::uintptr_t TrackerOf(Id object);         // what the game knows of a loaded one, or one being loaded; 0 none
int References(Id object);
bool Loaded(std::uintptr_t tracker);
bool Ready(Id object);                       // it, every object it needs, and what those need
std::uintptr_t Get(Id object);               // the loaded object itself, or 0
int FreeTrackers();                          // how many more can be loaded (the game ends itself when there is no room)
int Models(std::uintptr_t object);           // how many it has; 0: one of the game's lists, nothing that can stand in a level
bool IsPlayers(std::uintptr_t object);       // an instance made of it is a player

// The instances: those in the world, and those of them asleep: each list's first, and what comes next to each
constexpr std::uintptr_t kInstanceLists[] = {0xFE54D4, 0x100E698};
constexpr std::size_t kNextInstance = 0x8;
Id Of(std::uintptr_t instance);              // what it is made of, 0 none
bool InWorld(Id object);                     // one is made of this
}  // namespace Objects
