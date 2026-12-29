#pragma once
// Player > Lara's gear: Hide Lower Gear (the pistols at her thighs, what hangs at her hip), Hide Upper Gear (the weapons on
// her back). In her hands they are drawn as ever. Kept between runs ([Player] HideLowerGear, HideUpperGear).
#include <string>

namespace Gear {
void Init();
bool Available();
std::string Status();   // why not, or how many are hidden
bool LowerHidden();
bool UpperHidden();
void SetLowerHidden(bool hidden);
void SetUpperHidden(bool hidden);
}  // namespace Gear
