#pragma once
// World > Hide character rings: the coloured ring on the ground around each player's character (red for the first player,
// blue for the second) is not drawn. Kept between runs ([World] HideCharacterRings).
#include <string>

namespace Rings {
void Init();
bool Available();
std::string Status();   // why not, or how many are hidden
bool Hidden();
void SetHidden(bool hidden);
}  // namespace Rings
