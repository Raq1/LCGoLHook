# LCGoLHook

A mod menu for **Lara Croft and the Guardian of Light** (PC, Steam).

Current version: **1.0.0**

The mod has been tested with the current Steam build of the game (`lcgol.exe` 1.3.149.0, build 11395). Other builds are untested.

## Features

Everything is in the in-game menu (**F8**) unless a hotkey is given.

### Camera
- **3rd person camera** (F5): Tomb Raider Underworld's own camera behind Lara. Guardian of Light runs on Underworld's engine and still has its camera code; F5 gives that code Underworld's settings (distance, angles, what it does as she runs, jumps, climbs or swims). The mouse or the right stick turns it and walking follows it; she aims where it looks, up and down too. It comes in front of walls (the engine's own camera collision), comes nearer and higher while she aims, and leaves cutscenes and the levels' special cameras as they are. Its distance, height, side offset, field of view and mouse sensitivity can be set (Menu > General)
- **Free camera** (F4): fly anywhere, also while the game is paused, with its own speed, mouse sensitivity, roll and field of view

### Player
- **Outfits and characters** (F9, or the Outfits menu): the next one who can play the same part, right where you stand, with the same weapons, ammunition, score and health. Lara's part: her outfits (Default, Biker, Jungle, Heavy Jungle, Legend), the Doppelganger, Raziel and Kane. Totec's part: Totec, Lynch and Kain
- **Lara's part or Totec's** (F1): from one to the other and back, the same way
- **Rewards** you have not earned yet (outfits, the Doppelganger) can be played all the same, and your progress stays as it is. **Raziel, Kain, Kane and Lynch** need their DLC packs; with them they can be played in every level, each with their own voice
- **Infinite Health** for the players on this machine
- **Fly mode** (F2): fly with W A S D along the camera's view, through everything; nothing hurts her while flying
- **Lara's gear**: hide the weapon on her back, or the pistols at her thighs and what hangs at her hip, while they are put away
- **Kill Lara** (F11)

### World and display
- **Borderless full screen or window** (F7): by itself the game knows only exclusive full screen and loses its picture whenever another program comes to the front. LCGoLHook starts it as a borderless window over the whole screen, so Alt+Tab is instant; F7 changes to a window that can be moved and sized. Settings > Display has the game's own full screen, if you want it back
- **Faster loading**: levels and checkpoints load without the pauses the game makes between two files, and the loading picture goes as soon as everything is there (by itself it stays for at least 15 seconds the first time, and for 3 at a checkpoint)
- **Skip the intro**: right into the main menu, without the legal page, the logos and the intro film
- **Pause** (F3): the world stands still, without the pause menu
- **Hide UI** (F6)
- **Hide character rings**: the ring on the ground around each player's character
- **Do not pause on focus loss**: the game keeps running behind other windows

### Modding and research
- **Birth Instance**: create an object of the game's list by name or number where you stand; what the level does not have is loaded first
- **Diagnostics** window: frame rate, game build, what LCGoLHook found in the game, every player's health

### Hotkeys

| Key | Action |
|---|---|
| F1 | Lara's part / Totec's part |
| F2 | Fly mode |
| F3 | Pause |
| F4 | Free camera |
| F5 | 3rd person camera |
| F6 | Hide UI |
| F7 | Borderless full screen / window |
| F8 | Menu (Shift+F8: keep it on screen while you play) |
| F9 | Next outfit or character |
| F11 | Kill Lara |
| Alt+F4 | Close the game at once |

F1 and F9 are not available online, with a second player on the same machine, in a cutscene or while the game is paused. Birth Instance is not available online.

The levels were built to be seen from above: with the camera behind Lara you will see places that were never meant to be seen, with walls or skies missing.

## Install

1. Download the [release zip](https://github.com/Raq1/LCGoLHook/releases/latest) (or build LCGoLHook, see below).
2. Copy `LCGoLHook.asi` and `version.dll` into the game folder, next to `lcgol.exe`.
3. Start the game and press **F8** for the menu.

To remove it, delete those two files (and `LCGoLHook.ini`, `LCGoLHook.log` and `imgui.ini` if you like).

The log is written to `LCGoLHook.log` and the menu's choices are kept in `LCGoLHook.ini`, both in the game folder. The game's own files are not changed.

`version.dll` is a small loader: the game imports `version.dll`, and this copy passes the game's calls on to Windows' own and loads the `.asi`. Windows Defender sometimes flags such loaders as a false positive.

## Settings

Most options are in the F8 menu, which writes them to `LCGoLHook.ini`. Some useful entries:

| Section | Key | Default | What it does |
|---|---|---|---|
| `[Camera]` | `ThirdPerson` | `0` | The 3rd person camera (F5) |
| `[Camera]` | `Distance` / `Height` / `Side` | `400` / `0` / `0` | Its place, in cm |
| `[Camera]` | `FieldOfView` | `45` | Its field of view, in degrees |
| `[Camera]` | `ThirdPersonMouseSensitivity` | `0.0015` | How far the mouse turns it (the menu shows a thousand times the number) |
| `[Camera]` | `Collides` | `1` | It comes in front of walls |
| `[Camera]` | `RaiseWhileAiming` | `1` | It comes nearer and higher while she aims |
| `[Camera]` | `AimingDistance` / `AimingHeight` | `250` / `30` | Its distance then, and how much higher it is, in cm |
| `[Camera]` | `FreeCameraSpeed` / `MouseSensitivity` | `256` / `0.0025` | The free camera's speed and mouse sensitivity |
| `[Player]` | `InfiniteHealth` | `0` | Infinite Health |
| `[Player]` | `HideLowerGear` / `HideUpperGear` | `0` | The pistols and what hangs at the hip / the weapon on the back not drawn while put away |
| `[World]` | `HideCharacterRings` | `0` | No rings around the characters |
| `[Display]` | `Mode` | `1` | `1`: borderless full screen, `2`: window, `0`: the game's own full screen |
| `[General]` | `DoNotPauseOnFocusLoss` | `1` | The game keeps running behind other windows |
| `[General]` | `SkipIntro` | `0` | Right into the main menu |
| `[General]` | `FasterLoading` | `1` | Faster loading |
| `[UI]` | `Scale` / `Theme` | `1` / `0` | The menu's size and theme |

## Build

You need Visual Studio 2026 with **Desktop development with C++** and the **C++ CMake tools**. The libraries are included in `third_party\`, so the build does not need a network connection. The game is 32-bit, so LCGoLHook is too:

```bat
cmake -S . -B build -G "Visual Studio 18 2026" -A Win32
cmake --build build --config Release
```

The outputs (`LCGoLHook.asi`, `version.dll`) are copied into `package\`.

## Repository layout

| Folder | Contents |
|---|---|
| `src\` | LCGoLHook's source (C++20), one module per feature |
| `bootstrap\` | The `version.dll` loader |
| `tools\` | Scripts that write two of the source's files from installed games: the first bytes of the functions LCGoLHook uses, and Underworld's camera settings |
| `third_party\` | Dear ImGui 1.92.2b, MinHook 1.3.4 |

[README.txt](README.txt) has the details of every feature.

## Game version

LCGoLHook targets the current Steam build of `lcgol.exe` (1.3.149.0, build 11395). When the game starts, it compares every game function it uses with that build's; if one is different (another build), the features that need it stay off, and the menu shows them as unavailable instead of patching the wrong place. The log says what it found.

The game checks most of its own code while it runs. LCGoLHook changes nothing in the parts it checks.

## Credits

- **Raq**: LCGoLHook
- **Claude** (Anthropic's AI): contributor, writing and researching much of LCGoLHook's code

## License

LCGoLHook's own code is under the [MIT License](LICENSE). The libraries in `third_party\` keep their own licenses (included in each folder). No game files are included: you need your own copy of Lara Croft and the Guardian of Light.

Lara Croft, Tomb Raider and Lara Croft and the Guardian of Light are trademarks of their respective owners. This project is not affiliated with or endorsed by them.
