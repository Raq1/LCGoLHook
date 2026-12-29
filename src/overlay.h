#pragma once
// The in-game menu: Dear ImGui drawn over the game's picture just before it is shown (Direct3D 9), its keys and mouse taken
// from the game's window while it is open (LC2Hook's and ROTTRFramework's overlay).
//   F1 Lara's part / Totec's   F2 Fly mode          F3 pause (the world stands still)   F4 the free camera
//   F5 3rd person camera       F6 the game's UI     F7 borderless full screen / a window
//   F8 the menu (Shift + F8: visible pass-through: the menu stays drawn, the game gets the keys and mouse)
//   F9 the next outfit or character of this part    F11 kill Lara        Alt + F4 the game closed at once
namespace Overlay {
bool Install();
bool MenuOpen();
const char* RendererName();
// The menu takes the keys and mouse (open, not passed through).
bool OwnsInput();
// The free camera and Fly mode: on, the game's keys and mouse are held back from it until both are off again.
bool SetFreeCameraEnabled(bool on);
bool SetFlyModeEnabled(bool on);
bool PlayerInputLocked();
}  // namespace Overlay
