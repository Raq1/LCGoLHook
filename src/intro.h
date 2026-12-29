#pragma once
// General > General: Skip the intro. The game opens its main menu as soon as it has started: no legal page, no logos, no intro
// film. The films of the story still play. Kept between runs ([General] SkipIntro), off by default.
#include <string>

namespace Intro {
void Init();
bool Available();
std::string Status();       // why not
bool Skipped();             // the setting: it counts at the game's start
void SetSkipped(bool skipped);
}  // namespace Intro
