#pragma once
// Things of the world that are left out of the picture though the game shows them: the rings around the players (rings.cpp)
// and put-away weapons (gear.cpp). To the game itself they stay as they are.
#include <cstdint>
#include <string>

namespace Unseen {
struct Kind {
    bool (*wanted)();                                // anything to leave out now?
    bool (*is)(std::uintptr_t instance);             // is this one of it?
    void (*told)(int hidden, int found);             // after each frame: how many of them were left out, and how many there are
};
void Init();                       // hooks the start of the game's drawing
bool Available(std::string& why);
void Add(const Kind& kind);        // (before the hook is enabled: at the start only)
}  // namespace Unseen
