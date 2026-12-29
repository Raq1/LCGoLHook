#pragma once
// The menu, as ROTTRFramework and LC2Hook draw theirs: the main menu bar (Outfits, Camera, World, Settings, Debug, Help),
// the "Menu" window with its tabs, About and Diagnostics. Drawn by the overlay while the menu is open.
#include <imgui.h>

namespace UI {
void Draw();

// Settings > UI scale and Theme (LCGoLHook.ini [UI] Scale, Theme): the scale 1.0 - 2.5 (the first run's from the game's
// picture: 1080 lines = 100%), the theme 0 Dark, 1 Light, 2 Classic.
void LoadSettings();
float Scale();
bool ScaleSaved();
void SetScale(float scale, bool usersChoice);
int Theme();
}  // namespace UI
