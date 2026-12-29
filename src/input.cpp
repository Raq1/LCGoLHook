#include "input.h"

#include "engine.h"
#include "features.h"
#include "log.h"
#include "overlay.h"
#include "third_person.h"

// The game has two input systems (0xBAF7A8), one a controller. Each has a device (+8: a pad, the mouse and the keyboard as
// one, with the user's key settings) that it asks for everything that happened since the last frame, and that answers with
// the present value of every button and axis (0x6FA2F0). The devices get a function table with ours in it: the game's own
// function reads the keys, and while the game is to get nothing its answer is made "nothing held, nothing moved".
namespace Input {
namespace {
struct Event {
    int type;              // 1 a button, 2 an axis
    int index;
    std::uint32_t time;
    float value;
    std::uint32_t flags;   // 1 the keyboard, 2 a pad, 4 the mouse
};
using ReadDeviceFn = int(__thiscall*)(void* device, Event* events, int capacity, int wholeState);
ReadDeviceFn g_readDevice = nullptr;
Engine::FunctionTable g_table;
bool g_available = false;

constexpr std::size_t kSystemDevice = 8, kDeviceRead = 0x14;
constexpr int kButton = 1, kAxis = 2;
constexpr int kLookAxisX = 2, kLookAxisY = 3, kMouseAxisX = 0x10, kMouseAxisY = 0x11;
float g_mouse[2] = {}, g_look[2] = {};

std::uintptr_t DeviceOf(int system) {
    const auto object = Mem::At<std::uintptr_t>(Address::kInputSystems + system * 4);
    std::uintptr_t device = 0;
    return object && Mem::Read(object + kSystemDevice, device) ? device : 0;
}

int __fastcall HookReadDevice(void* device, void*, Event* events, int capacity, int wholeState) {
    const int count = g_readDevice(device, events, capacity, wholeState);
    // (the menu has the keys; the free camera is moved with them)
    const bool all = Overlay::OwnsInput() || Features::FreeCamera();
    // (Fly mode alone: the right stick and the mouse still turn the 3rd person camera)
    const bool moves = Overlay::PlayerInputLocked();
    const bool first = reinterpret_cast<std::uintptr_t>(device) == DeviceOf(0);
    const bool looks = first && !all && ThirdPerson::TakesMouse();
    const float scale = 0.001f * Mem::At<float>(Address::kMouseSensitivity);
    for (int i = 0; events && i < count && i < capacity; ++i) {
        Event& e = events[i];
        const bool mouse = e.type == kAxis && (e.index == kMouseAxisX || e.index == kMouseAxisY);
        if (mouse && first && scale > 1.0e-7f) {
            const float counts = e.value / scale;
            g_mouse[e.index - kMouseAxisX] += counts;
            if (looks) {
                g_look[e.index - kMouseAxisX] += counts;
                e.value = 0.0f;
            }
        }
        if (!all && !moves) continue;
        if (!all && (mouse || (e.type == kAxis && (e.index == kLookAxisX || e.index == kLookAxisY)))) continue;
        if (e.type != kButton && e.type != kAxis) continue;
        e.value = 0.0f;
        e.flags = 0;
    }
    return count;
}

// (made by the game some time after its start, and again with other controllers)
void PutTables() {
    for (int i = 0; i < 2; ++i) {
        static bool s_logged[2] = {};
        const std::uintptr_t device = DeviceOf(i);
        const bool done = device && g_table.PutInto(device);
        if (done && !s_logged[i]) {
            s_logged[i] = true;
            Log::Writef("Input: the device of input system %d answers through LCGoLHook", i + 1);
        }
    }
}
}  // namespace

void Init() {
    g_available = g_table.Make(Address::kInputDeviceTable, Address::kInputDeviceFunctions, "the input device") &&
                  g_table.Replace(kDeviceRead, Address::ReadDevice, reinterpret_cast<void*>(&HookReadDevice), reinterpret_cast<void**>(&g_readDevice)) &&
                  Engine::AddPumpTick(&PutTables);
    if (!g_available) Log::Write("Input: the game's keys cannot be held back: it also gets those meant for the menu");
}
bool Available() { return g_available; }
void TakeMouse(float& x, float& y) {
    x = g_mouse[0];
    y = g_mouse[1];
    g_mouse[0] = g_mouse[1] = 0.0f;
}
void TakeLook(float& x, float& y) {
    x = g_look[0];
    y = g_look[1];
    g_look[0] = g_look[1] = 0.0f;
}
}  // namespace Input
