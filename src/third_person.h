#pragma once
// F5: the 3rd person camera: Tomb Raider Underworld's own. Guardian of Light's level camera is Underworld's Lara camera
// with other settings (docs\notes.md); with F5 on it is given Underworld's.
#include <cstdint>
#include <string>

namespace ThirdPerson {
void Init();
bool Available();
std::string Status();
bool Enabled();
void SetEnabled(bool on);
// The camera is on and the level's camera is the one in use now: the mouse turns it.
bool Active();
bool Shows();      // the picture is this camera's: also while the world stands still and no camera is worked out
bool TakesMouse();

// Its place, on top of Underworld's own numbers (centimetres, degrees)
struct Placement {
    float distance;     // from the point it turns round
    float height;       // of that point, added to Underworld's
    float side;         // of that point, to her right
    float fov;
};
Placement GetPlacement();
Placement DefaultPlacement();
void SetPlacement(const Placement& placement, bool save);
// How far the mouse turns it: radians a count, as the free camera's
float MouseSensitivity();
float DefaultMouseSensitivity();
void SetMouseSensitivity(float value, bool save);
bool Collides();
void SetCollides(bool on);

// While she aims or shoots it stands nearer and higher, as Underworld's does with the weapons up: the picture's middle, which
// is where she aims, is then right above her head instead of on her neck.
struct Aiming {
    bool on;
    float distance;     // centimetres; no farther away than it is anyway
    float height;       // of the point it turns round, on top of the usual
};
Aiming GetAiming();
Aiming DefaultAiming();
void SetAiming(const Aiming& aiming, bool save);
// features.cpp, in the camera step: the view to show in the place of the camera's own. False: the camera's own.
bool RaisedView(std::uintptr_t camera, float matrix[16]);

// character.cpp, right before the player is made anew: what the camera changed in the character's data is put back
void BeforeChange();
// character.cpp, right after the game has made a player (a level's start, a checkpoint, F1 and F9)
void NewPlayer(std::uintptr_t player);

// features.cpp's hook of the camera manager's Process: before and after the game's own
void BeforeProcess(std::uintptr_t manager);
void AfterProcess(std::uintptr_t manager);
}  // namespace ThirdPerson
