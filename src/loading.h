#pragma once
// General > General: Faster loading. While a level, a checkpoint or the next part of a level is loaded, the game's own file
// system and its own warming up of shaders go on without the pauses the game makes between their steps, and the least time its
// loading picture stays (15 s the first time, 3 s at a checkpoint) is left out. Not in an online game. Kept between runs
// ([General] FasterLoading), on by default. How long each load took goes to the log either way.
#include <string>

namespace Loading {
void Init();                // (after Features::Init: it adds to the renderer's functions)
bool Available();
std::string Status();       // why not; or the last load and how long it took
bool Faster();
void SetFaster(bool on);
}  // namespace Loading
