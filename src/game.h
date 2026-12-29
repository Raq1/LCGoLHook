#pragma once
// lcgol.exe in memory. The exe has no relocations (its image base 0x400000 is where it always is), so LCGoLHook's
// addresses are the exe's own, as a disassembly of the file shows them.
#include <cstddef>
#include <cstdint>
#include <string>

namespace Game {
constexpr std::uint32_t kImageBase = 0x400000;
constexpr std::uint32_t kSteamTimeStamp = 0x4CFD752C;   // lcgol.exe, Steam's build (2010-12-06)

bool Init(std::string& error);
std::uintptr_t Base();
std::wstring Folder();          // the game's folder (lcgol.exe's)
std::uint32_t TimeStamp();      // the exe's PE time stamp
bool SteamBuild();              // the build these addresses are from, at its image base
// Memory that can be read (a few bytes) without a fault.
bool Readable(const void* address, std::size_t bytes);
}  // namespace Game
