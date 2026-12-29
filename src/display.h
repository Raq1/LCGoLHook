#pragma once
// F7: borderless full screen or a window. The game knows only exclusive full screen, which is what made its window behave the
// way it did: each time another program came to the front the device was lost, the screen changed its mode, and everything on the
// graphics card was made again on the way back. In both of these modes its device is a window's: nothing is lost, the picture
// stays where it is behind the others, and the mouse is let go.
#include <windows.h>

#include <cstdint>

struct IDirect3DDevice9;

namespace Display {
enum Mode { kGames = 0, kBorderless = 1, kWindow = 2 };   // (kGames: exclusive, as without LCGoLHook)

// Before the game has made its window.
void Init();
bool Available();
Mode Current();
const char* Name(Mode mode);
// Any thread; done by the game's thread where it looks after its device. The choice is kept for the next start.
void Request(Mode mode);
void RequestToggle();
// The game's own full screen from the next start on (or not).
bool GamesNextTime();
void SetGamesNextTime(bool on);

// ---- the window's thread
// Before anything else is done with a message: true, it was dealt with, and `result` is the answer.
bool HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result);
// The game's own window procedure is about to get the message, and has had it.
void BeforeGames(UINT message);
void AfterGames(UINT message);
// Another program's window is in front: the game leaves the mouse alone.
bool Behind();
// ... and the game is to stand still until its own is back ("Do not pause on focus loss" off).
bool Waits();

// ---- the game's thread, around its device manager's functions (overlay.cpp has them)
void BeforeCheck(std::uintptr_t manager);
struct AroundDevice {   // (while it lives, the game's own functions make a device or look after it)
    explicit AroundDevice(std::uintptr_t manager);
    ~AroundDevice();
    AroundDevice(const AroundDevice&) = delete;
    AroundDevice& operator=(const AroundDevice&) = delete;

private:
    std::uintptr_t manager_;
};

// ---- the render thread
// Brightness and contrast: the game sets them for the whole screen, which Windows does for exclusive full screen only. In a
// window they are put over the picture before it is shown (when they are not in their middle: there they change nothing).
bool HasColours(std::uintptr_t manager);
// (the picture is the render target, `width` x `height`; the caller puts the device's state back)
void Colours(std::uintptr_t manager, IDirect3DDevice9* device, unsigned width, unsigned height);
struct Tone {
    float times, plus;   // colour * times + plus
};
Tone ToneOf(float brightness, float contrast);
}  // namespace Display
