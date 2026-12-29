LCGoLHook - a mod menu for Lara Croft and the Guardian of Light (Steam, lcgol.exe build 11395)
===============================================================================================

Install: copy version.dll and LCGoLHook.asi (from the release's zip, or from package\ after a build) into the game's folder (the
         one with lcgol.exe).
Remove:  delete those two files (and LCGoLHook.ini, LCGoLHook.log and imgui.ini if you like).

LCGoLHook does not change the game's own files.

In the game:
  F8          the menu (Shift + F8: the menu stays drawn, the game gets the keys and mouse back)
  F1          from Lara's part to Totec's and back, where you stand, with the same weapons, ammunition, score and health.
              It comes back to whoever you last played of that part
  F2          Fly mode: W A S D along the camera's view, Q up, Z down, Shift 3x faster; nothing hurts her and she goes
              through everything; the game gets no keys while it is on. Turned off, she drops from where she is
  F3          pause the game: the world stands still, without the pause menu. F4 flies through it, and with F5 the mouse
              still turns the camera behind her
  F4          free camera: mouse to look, W A S D to fly, E / Q up and down, Shift faster, Ctrl slower, Z / X roll,
              numpad + / - the field of view; the game gets no keys or mouse while it is on. It flies while the game is
              paused too, with F3 or by the game's own pause
  F5          3rd person camera: Tomb Raider Underworld's own camera behind her. Guardian of Light runs on Underworld's
              engine and still has its camera code; F5 gives that code Underworld's settings (distance, angles, what it
              does as she runs, jumps, climbs or swims) and undoes what was changed in it since. The mouse or the right
              stick turns it and walking follows it; how fast the mouse turns it is set in the Menu window, not by the
              game's own option. She aims where it looks, up and down too, while the fire (or aim)
              button is held, and the camera comes nearer and higher then, as Underworld's does (can be turned off).
              The game's target cursor is hidden while it has the mouse, and it still turns in Fly mode.
              It comes in front of walls (the engine's own camera collision). The game holds its players inside the
              picture and pushes them back from its lower edge; that is a rule for its own camera and is off here. Sounds
              are heard from near her, as from above. Cutscenes and the special cameras of a level stay as they are. F5
              again gives the game's own camera back. Kept between runs. Its place can be set in the Menu window's
              General tab
  F6          hide the game's UI (all of it, the menus too; F6 again shows it)
  F7          the game's window: borderless full screen, or a window with a frame that can be moved and sized. Kept
              between runs. More about it below
  F9          the next one who can play the same part, the same way. Lara's: her outfits (Default, Biker, Jungle, Heavy
              Jungle, Legend, and Wetsuit with its mod), the Doppelganger, Raziel, Kane. Totec's: Totec, Lynch, Kain.
              More about F1 and F9 below
  F11         kill Lara (the game's own death)
  Alt + F4    the game closed at once (its quit question skipped)

The menu (version 1.0.0, laid out as ROTTRFramework's and LC2Hook's):
  Outfits     everybody who can play the part you are playing (pick one; F9 goes to the next): Lara's outfits, then the
              others. Wetsuit is there with its mod only
  Camera      Free camera (F4), 3rd Person Camera (F5), Freecam speed, Freecam mouse sensitivity
  World       Pause game (F3), Fly mode (F2), Hide UI (F6), Hide character rings (the red and blue ring on the ground
              around the players; kept between runs)
  Settings    Display (borderless full screen, window, or the game's own full screen from its next start on), UI scale,
              Theme
  Debug       Diagnostics (frame rate, game build, what LCGoLHook found, every player's health, the camera's place)
  Help        About, the keys
  Menu window General: Birth Instance: an object of the game's list made where you stand, facing the same way: type a
              part of its name (or its number), choose one of the list, press Birth. What the level has not got is
              loaded first, with everything it needs;
              Do not pause on focus loss (on to start with: the game keeps running behind other windows, the mouse
              cursor let go);
              Skip the intro (off to start with): from the next start on the game opens its main menu at once, without the
              legal page, the logos and the intro film;
              Faster loading (on to start with): more about it below;
              3rd Person Camera: on or off (F5), its place (distance 400 cm, height 0, side 0, field of view 45 to start
              with, which is Underworld's own), Mouse sensitivity (1.5 to start with), Camera collides with walls (on to
              start with), Raise the camera while aiming (on to start with) with its distance (250 cm) and height (30 cm
              more), Reset camera place; all kept between runs
              Player: Infinite Health (players on this machine), Character (F1); Lara's gear: Hide Lower Gear (the
              pistols at her thighs, what hangs at her hip), Hide Upper Gear (the weapon on her back), both kept between
              runs; Kill Lara (F11)

The window (F7)
  By itself the game knows only exclusive full screen: each time another program came to the front it lost its
  picture, the screen changed its mode, and everything on the graphics card was made again on the way back. LCGoLHook
  starts it as a borderless window over the whole screen instead: Alt + Tab changes nothing any more, the picture
  stays where it is, and the mouse belongs to whichever program is in front. The resolution chosen in the game's
  options stays; the picture is stretched to the screen. In the window the picture has the window's own size. Settings
  > Display has the game's own full screen for its next start, if you want it back.
  With "Do not pause on focus loss" off the game stands still behind other windows, its sound held; minimised it does
  too.
  The game's option for half the screen's refresh rate works in its own full screen only.

Lara's gear
  What is hidden is drawn again as soon as she has it in her hands. Holsters, belts and packs are part of the clothes
  and cannot be hidden.
  The two options count for whoever is played, and for a second player.

Faster loading
  The game reads its files one small step per picture, however fast the disk is, and its loading picture stays for at
  least 15 seconds at the first level after its start and for 3 seconds each time a level goes on from a checkpoint.
  With this option it does as many steps as fit into a picture's time, prepares the level's shaders the same way, and
  goes on as soon as everything is there. The same files are read by the same code of the game's own. Off, or in an
  online game, it loads as ever. LCGoLHook.log says how long each load took, either way.

The Wetsuit
  Tomb Raider Underworld's Wetsuit can be one more outfit of Lara's, with a mod of its own ("Wetsuit Outfit") that is not a
  part of LCGoLHook. Without it the menu does not show it, and LCGoLHook.log says that the mod is not installed.

The characters (F1, F9)
  - Rewards that you have not earned yet (Biker and Jungle, Heavy Jungle and Legend, the Doppelganger) can be played all the
    same. Your progress stays as it is: the game's own menu goes on showing them as locked until you have earned them.
  - Raziel and Kain, Kane and Lynch need their packs. The game itself has them only in the packs' own modes; here they can be
    played in every level, and in all of them they speak their own lines, in the levels' cutscenes and in the films too.
  - The picture beside the health changes with the character.
  - Whoever you play goes on into the next levels. From the main menu you start as Lara or whom you choose there, as ever.
    When you go online the game gets back whom you had chosen there, if it does not let you choose this one itself.
  - Not online, not with a second player on this machine, not in a cutscene or while the game is paused or loading.
  - To and from Raziel, Kain or Kane the game stands still for a moment (not between Raziel and Kane): their files keep
    different animations under the same numbers, so one has to go before the other loads.
  - Alone with Totec, Lynch or Kain the second person of a cutscene is Lara: the game has nobody else for that. With Lynch
    and Kain she speaks Kane's or Raziel's lines then.
  - Once you have played both sides (Lara's and Totec's), the files of both stay loaded until the level ends, as in a game
    with two players.
  - A mod that changes a shared texture or model in only one outfit's file: the version loaded first stays until the
    next level.

What Birth Instance cannot do:
  - Playable characters (F1 and F9 change to those), and the lists of the game's that are no things. 24 names of its list
    have no file. The menu does not offer any of these.
  - Not online, and not while the game is paused or in a cutscene: then it comes when the game goes on.
  - What was made is gone with the level, or when you start again at a checkpoint. What the level's own scripts do with a
    thing (a door that opens, a boss's stages) does not come with it.

The levels were built to be seen from above: with the camera behind her you will see places that were never meant to be
seen, with walls or skies missing. They also leave out everything closer to the camera than 1.6 m; with F4 and F5 that is
5 cm, as in Underworld.

LCGoLHook.log (the game's folder) says what LCGoLHook found in the game and what it did, and where it was if the game
crashes; LCGoLHook.ini keeps the menu's choices, imgui.ini the places of its windows.

How it loads: lcgol.exe imports three functions from version.dll, which Windows looks for in the game's folder first.
LCGoLHook's version.dll passes every call on to Windows' own and loads LCGoLHook.asi from the same folder.

The game checks its own code while it runs. LCGoLHook changes nothing in the parts it checks: it works from 22 functions
outside them, from tables and objects in memory, and by calling the game's own functions. Every address is compared with
Steam's lcgol.exe at the start; what does not fit stays off, and the log says so.

Source
  bootstrap\        version.dll (the loader)
  src\              LCGoLHook.asi: dllmain, game (lcgol.exe in memory), engine (the game's functions and objects),
                    input (its keys held back), features (F2, F3, F4, F6, F11, Infinite Health), character (F1, F9,
                    the pictures and voices that go with them, when the Wetsuit can be chosen),
                    third_person (F5; underworld_camera.inc: Underworld's settings), display (F7, the window), rings (Hide
                    character rings), gear (Lara's gear), unseen (what both leave out of the picture), intro (Skip the
                    intro), loading (Faster loading), objects (the game's list of objects), birth (Birth Instance),
                    overlay (Direct3D 9 + Dear ImGui), ui, settings, log, crash (the log's lines when the game crashes)
  tools\            make_expected.py (addresses.inc checked against lcgol.exe, expected.inc made), checked_ranges.txt
                    (the parts the game checks), make_camera.py (underworld_camera.inc made from an installed
                    Underworld)
  third_party\      Dear ImGui 1.92.2b, MinHook 1.3.4 (no network needed to build)
Kept out of the public repository: docs\notes.md (what lcgol.exe was found to do: addresses, structures), tools\dev\ (offline
tests in the game's own code, scripts to read the exe), tools\wetsuit\ (makes the mod Wetsuit Outfit from two installed games;
what it makes holds parts of both).

Build (Visual Studio 2026, 32-bit):
  cmake -S . -B build -G "Visual Studio 18 2026" -A Win32
  cmake --build build --config Release
The outputs are copied into package\.
