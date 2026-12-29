#pragma once
// What the menu and the hotkeys switch: pause (F3), the free camera (F4), the UI (F6), Fly mode (F2), kill Lara (F11),
// Infinite Health, Do not pause on focus loss. Asked for from the window's thread or the menu; done on the game's thread
// between two frames.
#include <cstdint>
#include <string>
#include <vector>

namespace Engine {
class FunctionTable;
}

namespace Features {
void Init();

// Player > Misc
bool InfiniteHealthAvailable();
std::string InfiniteHealthStatus();
bool InfiniteHealth();
void SetInfiniteHealth(bool on);
struct PlayerInfo {
    int slot;
    int health, maxHealth;
    bool local;
    std::string character;   // its object's name
};
std::vector<PlayerInfo> Players();

// F3: the world stands still (its own freeze: people, objects, effects), the picture, the cameras and the menus go on
bool PauseAvailable();
std::string PauseStatus();
bool GamePaused();
bool SetGamePaused(bool on);

// The renderer's functions, for who else needs one of them replaced (before the first frame)
Engine::FunctionTable& RendererFunctions();

// F6: the game's UI
bool HudAvailable();
bool HudHidden();
void SetHudHidden(bool hidden);

// General > Do not pause on focus loss (the game's own two options, for this run only: its saved ones are kept)
bool DoNotPauseOnFocusLoss();
void SetDoNotPauseOnFocusLoss(bool on);

// F2: Fly mode (the developers' own, moved by W A S D, Q / Z, Shift along the camera)
bool FlyModeAvailable();
std::string FlyModeStatus();
bool FlyModeEnabled();
bool SetFlyMode(bool on);

// F11
bool PlayerKillAvailable();
std::string PlayerKillStatus();
bool RequestKillPlayer();

// F4: the free camera
bool FreeCameraAvailable();
std::string FreeCameraStatus();
bool FreeCamera();
bool SetFreeCamera(bool on);
float FreeCameraMoveSpeed();                 // centimetres a second
void SetFreeCameraMoveSpeed(float speed);
float FreeCameraMouseSensitivity();          // radians a count
void SetFreeCameraMouseSensitivity(float value);
float FreeCameraFovMultiplier();
void NotifyFreeCameraFocusLost();

// The camera the picture is drawn with: its position, its right, down and forward (one a row), its field of view (radians)
struct ViewCamera {
    float position[3];
    float right[3], down[3], forward[3];
    float fov;
};
bool GetViewCamera(ViewCamera& out);
// The key is down and it is the game's to see: its window in front, the menu not in the way.
bool KeyHeld(int key);
bool GameWindowInFront();
constexpr float kUnitsPerCentimetre = 3.16056f;   // (the game's data: 3160.56 for 10 m)
}  // namespace Features
