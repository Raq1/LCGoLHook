// lcgol.exe's functions LCGoLHook uses: ADDRESS(name, address) is only called, HOOKED(name, address) is hooked.
// tools\make_expected.py reads this list and writes src\expected.inc, the first bytes of each as Steam's lcgol.exe has them;
// Engine::Init compares them with the running game's before anything is hooked or called, and a feature whose functions
// differ stays off.
// The exe checks most of its own code and tables while it runs (tools\checked_ranges.txt): nothing there may be changed. So
// only functions outside are hooked, and everything else is reached through the game's objects: a copy of their function
// table with ours in it (Engine::FunctionTable), or a function pointer they keep.

// ---- the frame
HOOKED(Pump, 0x784650)                    // cdecl(seconds): the window's messages, once a turn of the main loop (0x7A3B50) and of the loading loops
ADDRESS(FileSystemPoll, 0x566660)         // cdecl(): a step of the game's file loading
ADDRESS(OnlineSession, 0x5B03B0)          // cdecl(): the network session
ADDRESS(CinematicActive, 0x6848E0)        // thiscall(): the cinematic handler plays one
HOOKED(DeviceBusy, 0x40B840)              // cdecl(): the picture's device is lost (the game's window is not in front)

// ---- the window
ADDRESS(WindowProc, 0x8378D0)             // stdcall(window, message, wParam, lParam): the game window's procedure
HOOKED(PresentParameters, 0x5CE1F0)       // thiscall(options): PCDeviceManager: its present parameters for the graphics options
HOOKED(MonitorRect, 0x807F30)             // thiscall(adapter, RECT*): ... where the screen is that the game fills
ADDRESS(HoldSound, 0x7BB000)              // cdecl(): every sound held, as while the device is lost
ADDRESS(ReleaseSound, 0x7BA220)           // cdecl(): ... and goes on
ADDRESS(StepSound, 0x7FD1D0)              // cdecl(0): a step of the sound system

// ---- the menus' pages
ADDRESS(AskPage, 0x465F30)                // thiscall(page*): the page manager's next page
ADDRESS(FrontEndLeft, 0x427E80)           // stdcall(0, 0): the menus closed, as when a level starts: no page, and no way back to the last ones
ADDRESS(UsersPresent, 0x4829C0)           // thiscall(yes): UserManager: all four are there
ADDRESS(UsersAssigned, 0x444E80)          // thiscall(players, page): UserManagerPC: every controller is given to its player

// ---- the loading (nothing of it is hooked: the first five are places in the game's code, right before a loop's sleep of 5 ms)
ADDRESS(WaitFilesSleep, 0x84CC10)         // in 0x84CBF0(): until every file asked for is there
ADDRESS(WaitUnitSleep, 0x4ED1C9)          // in 0x4ED130(unit): until one level unit is
ADDRESS(WaitPartSleep, 0x5A5F68)          // in 0x5A5E50(): in play, until the unit somebody goes into is
ADDRESS(WaitAllSleep, 0x45CD57)           // in 0x45C8E0(level): a level's last loop: files, the cells' packs, shaders, and 15 s the first time
ADDRESS(WaitCheckpointSleep, 0x84C918)    // in 0x84C5E0(tracker): a level started again at its checkpoint: files, and 3 s
ADDRESS(FilesUpdate, 0x6CBAE0)            // thiscall(): the file system (ResolveDecompressor): one step
ADDRESS(CellsReady, 0x53E020)             // cdecl(): the packs of the cells of the level around the player are there (CSPCallback ticks them off)
ADDRESS(ClockNow, 0x63CED0)               // cdecl(): the game's clock, in microseconds (64 bits)
ADDRESS(FrameTimer, 0x78C240)             // cdecl(): the last picture's length from it
ADDRESS(RendererTarget, 0x5D4210)         // thiscall(): PCRenderDevice: the target drawn into
ADDRESS(WarmUpDone, 0x42589E)             // in 0x425700 (the scene drawn): one shader has been warmed up
ADDRESS(ShaderOfTable, 0x5C8910)          // thiscall(which), this = a shader table
ADDRESS(WarmUpShader, 0x5C2350)           // thiscall(two targets), this = the shader: a tiny triangle with each variant the level uses

// ---- the picture (through function tables)
ADDRESS(Present, 0x617E30)                // thiscall(source, dest, window): PCRenderContext::Present
ADDRESS(DeviceInit, 0x60BEC0)             // thiscall(window, options): PCDeviceManager: the device for new graphics options
ADDRESS(DeviceCheck, 0x5C26D0)            // thiscall(): ... the device lost, reset or made again
ADDRESS(WaitForDrawing, 0x5A2EC0)         // thiscall(), this = [device manager + 0x28C]: until the render thread is done
HOOKED(ShowInstances, 0x554060)           // cdecl(): a frame's drawing begins: every instance tells the picture whether and where it is shown
HOOKED(SetView, 0x7049C0)                 // cdecl(view, first, clear): a frame's view made from its camera, right before it is drawn
HOOKED(DrawCursor, 0x502EB0)              // cdecl(): the game's own cursor drawn over its UI: the aiming cross, or the menus' pointer
ADDRESS(RendererEndFrame, 0x680D80)       // thiscall(): PCRenderDevice: the frame handed to the render thread
ADDRESS(RendererEndScene, 0x726AC0)       // thiscall(): ... one scene of it finished

// ---- the players
ADDRESS(PlayerAt, 0x7478D0)               // thiscall(index): the player manager's player
ADDRESS(PostMessage, 0x6D8C40)            // cdecl(instance, message, data)
ADDRESS(KillPlayer, 0x7379E0)             // thiscall(type): the game's own death of a player
ADDRESS(BeforeDamage, 0x5EDEB0)           // cdecl(instance, damage): a player's say in a hit, a pointer in its health
ADDRESS(MoveMatrices, 0x51F840)           // cdecl(instance, float4* delta)

// ---- the input (through its device's function table)
ADDRESS(ReadDevice, 0x6FA2F0)             // thiscall(events, capacity, whole state): an input system's device: its keys and axes

// ---- the cameras
ADDRESS(CameraProcess, 0x4253A0)          // thiscall(): CameraManager::Process (through the manager's function table)
ADDRESS(CameraIsFree, 0x408BE0)           // thiscall(): the manager's camera in use is the game's own free camera (through its table)
ADDRESS(CameraSetPlayerMode, 0x4A0D60)    // thiscall(mode)
ADDRESS(CameraRestoreGameplay, 0x4B0470)  // thiscall()
HOOKED(CameraStep, 0x584AC0)              // cdecl(player): the player's camera manager processed, its view made
ADDRESS(CameraRotation, 0x630690)         // stdcall(out*, matrix*): a camera's rotation from its matrix
HOOKED(GameCameraApplySettings, 0x596FF0) // thiscall(instance): GameCamera: its settings from the tune, the level and the state
HOOKED(GameCameraLookAhead, 0x77BDE0)     // thiscall(): ... the point ahead of the players, right before its update
HOOKED(GameCameraTurnNow, 0x75D710)       // thiscall(tune, turn*): ... the turn asked for this frame, put into its place at once
ADDRESS(FollowSet, 0x44B9F0)              // thiscall(entry): the camera's auto-follow
ADDRESS(TurnSet, 0x44BEC0)                // thiscall(entry): its one-shot turn
ADDRESS(LimitSet, 0x6FFAC0)               // thiscall(entry): its limit
ADDRESS(TargetSet, 0x4D77E0)              // thiscall(player, entry): its target tracker
ADDRESS(CameraDefaults, 0x65DB70)         // thiscall(): GameCamera: every setting as before any is applied
ADDRESS(FollowNone, 0x490F40)             // thiscall(): no auto-follow
ADDRESS(TurnNone, 0x5DB6C0)               // thiscall(): no one-shot turn
ADDRESS(LimitNone, 0x539CB0)              // thiscall(): no limit
ADDRESS(PitchLimitFromTune, 0x747B20)     // thiscall(tune): GameCamera: how far it may look up and down
ADDRESS(ClearFacing, 0x720830)            // thiscall(): no place that the level wants it to face
ADDRESS(ClearTarget, 0x7433A0)            // thiscall(): no target of the level's
ADDRESS(CollisionValue, 0x52B4D0)         // thiscall(value): its collision's
ADDRESS(CameraSnap, 0x410780)             // thiscall(): GameCamera: at its place at once
ADDRESS(CameraReset, 0x5B43F0)            // thiscall(): ... straight behind her, its settings applied anew
ADDRESS(AveragePoint, 0x6A9E20)           // thiscall(point): a running average of points gets one more: the middle of the players
ADDRESS(LineTest, 0x7E2CD0)               // cdecl(mask, from, to, hit, instance left out): the world between two points
HOOKED(TargetPoint, 0x4AD2F0)             // cdecl(out, point, instance, radius): a point the camera turns round, before it is used
HOOKED(TrackedPoint, 0x807970)            // thiscall(out, with its offset): a target tracker's point

// ---- the aim
HOOKED(AimX, 0x596440)                    // cdecl(player)
HOOKED(AimY, 0x5D1470)                    // cdecl(player)
HOOKED(MouseAims, 0x7372C0)               // cdecl(): the mouse's cursor aims
ADDRESS(PlayerMayAct, 0x61A670)           // cdecl(player): its controls are on

// ---- the objects, and what is made of them
ADDRESS(ObjectFileName, 0x5A5A00)         // cdecl(out, name): an object's file
ADDRESS(BirthInstance, 0x5BB470)          // cdecl(unit, position*, rotation*, intro*, object*, model, effects, 0, 0): a new instance, as the levels' scripts make theirs

// ---- the characters
ADDRESS(ObjectLoad, 0x6A3590)             // cdecl(object id): one more reference, its load started; returns its tracker
ADDRESS(ObjectRelease, 0x6619B0)          // cdecl(tracker): one reference less
ADDRESS(IntroduceInstance, 0x5E3270)      // cdecl(intro*, stream unit, 0, 0)
ADDRESS(RemoveChildren, 0x7A7BC0)         // cdecl(instance)
ADDRESS(CleanUpInstances, 0x695F30)       // cdecl()
ADDRESS(ResetView, 0x65AEE0)              // cdecl(player)
ADDRESS(PairPlayers, 0x6D4710)            // thiscall(other player's instance)
ADDRESS(SetCameraInstance, 0x666B60)      // cdecl(instance): the instance's camera manager and its cameras given the instance
HOOKED(CharacterUnlocked, 0x5A32A0)       // thiscall(controller), this = {object id}: the game lets this player play it
HOOKED(LobbyCharacter, 0x44B490)          // cdecl(script type, script, arguments*: object id): the character chosen in the online lobby
ADDRESS(CharacterScreenEntered, 0x6AEA60) // thiscall(from*, to*): the menu's character screen: goes on by itself when none of the packs' is unlocked
ADDRESS(ScreenEntered, 0x59A220)          // thiscall(from*, to*): what every screen of the menus does when it is entered
ADDRESS(MarkScriptObject, 0x646160)       // cdecl(object)
ADDRESS(ScriptNameFunction, 0x7EB990)     // thiscall(): the scripts' names, as the redirect finds script objects by
ADDRESS(PlayerInit, 0x5CBA80)             // cdecl(instance, game tracker): a player instance made, or cleaned up (a pointer in .data)
ADDRESS(PlayerObjectRelease, 0x5BE5F0)    // cdecl(object id): one reference of a player's object less, as at a level's end
ADDRESS(PlayerIndex, 0x5092E0)            // thiscall(player), this = the player manager
ADDRESS(SaveSlot, 0x4022A0)               // thiscall(), this = a player
ADDRESS(PlayerRecord, 0x6F1A50)           // thiscall(index), this = the save's header: what is kept of a player
ADDRESS(SaveInventory, 0x57D720)          // thiscall(), this = an inventory: into the record
ADDRESS(SaveScore, 0x796350)              // thiscall(slot), this = a player's score
ADDRESS(SaveHealth, 0x563FF0)             // thiscall(slot, ratio*), this = the save's header
ADDRESS(UpgradesChanged, 0x661850)        // thiscall(), this = a player's upgrades: the highest health and ammunition from them
ADDRESS(HandleGet, 0x713D80)              // cdecl(handle*): the instance, or null when it is gone
ADDRESS(FocusInstance, 0x6631E0)          // cdecl(instance): whose place decides the fog and the water
ADDRESS(AnimationOf, 0x70D5F0)            // cdecl(instance, section): the number of the animation it plays
HOOKED(ActorsReady, 0x5020F0)             // thiscall(): a cutscene's people are there; its players are taken over right after
ADDRESS(SetPicture, 0x7DB580)             // thiscall(texture), this = a script's picture (uibitmap): what it shows from now on
ADDRESS(CharacterFace, 0x7C72A0)          // thiscall(which), this = {object id}: its face in the HUD, 0 dark, 1 bright; -1 it has none
ADDRESS(CharacterPlate, 0x7E58D0)         // thiscall(), this = {object id}: the plate with its name in the HUD
ADDRESS(PackOpen, 0x7982D0)               // thiscall(pack), this = the packs: Steam has it and the game has opened its files
HOOKED(CutscenePrepare, 0x709B20)         // thiscall(): one of a level's own cutscenes: its file opened, by the active pack
HOOKED(CutscenePlay, 0x80DA10)            // thiscall(open it now if it is not): ... played
HOOKED(FilmAsked, 0x5AB550)               // cdecl(film*: its name, bool): a film, by the active pack: played once the frame is over
