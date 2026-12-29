#pragma once
// When the game crashes: where, the registers, the calls that led there and what was switched on, in LCGoLHook.log.
namespace Crash {
// The game sets a handler of its own while it starts (0x8377B0: a small dump for Steam): ours is set on the game's thread
// after that, and calls it when its lines are written.
void Init();
}  // namespace Crash
