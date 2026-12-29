#pragma once
// The game's keys, mouse and pads held back from it while the menu has them, or while the free camera or Fly mode is on.
// The game reads them through DirectInput and XInput (its window's messages carry only text): what its input systems'
// devices answer is emptied then.
namespace Input {
void Init();
bool Available();
// The mouse's movement since the last call, in its own counts (right and down are more than 0), as the game's DirectInput
// mouse gave it; the game's thread.
void TakeMouse(float& x, float& y);
// The same, but only what was moved while the 3rd person camera had the mouse: that camera turns by it, and the game's own
// two axes of the mouse, which nothing else asks for, stay at 0 meanwhile.
void TakeLook(float& x, float& y);
}  // namespace Input
