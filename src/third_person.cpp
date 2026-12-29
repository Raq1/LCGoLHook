#include "third_person.h"

#include "engine.h"
#include "features.h"
#include "input.h"
#include "log.h"
#include "settings.h"

#include <intrin.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <iterator>
#include <utility>

// Guardian of Light's level camera (GameCamera) is Tomb Raider Underworld's Lara camera (LaraCameraRewrite), field by field
// and function by function; what makes it look down from afar is its settings: a "tune" (a settings block the character's
// data names), a group of settings for each state the player is in, and what the levels ask for. A camera can be given
// another tune (its field +0x390, which the levels' scripts use too), so with F5 on it gets one of ours: Underworld's, and
// for that camera this file hands out the settings, from Underworld's own groups (underworld_camera.inc), in the place of
// the game's function that does it. Everything else (how it follows, turns, eases and meets walls) is the game's own code.
// What Guardian of Light changed in that code is undone for this camera: it no longer kept the point it turns round under low
// ceilings, no longer looked at points of interest once she stands still for some seconds, moves back out from a wall four
// times as fast, turns while it is still on its way to its place, goes to one side of her before she has moved to one, and
// looks ahead of the players. docs\notes.md has the comparison.
namespace ThirdPerson {
namespace {
constexpr float kUnits = Features::kUnitsPerCentimetre;

// ---- Underworld's settings, in the form the game's functions read them ---------------------------------------------------
constexpr std::uint32_t F(float value) { return std::bit_cast<std::uint32_t>(value); }
struct Condition {   // when an auto-follow works, and how much
    std::uint32_t kind, data[16];
};
struct Follow {      // it turns by itself: to this angle, this fast (degrees, degrees a second)
    float angle, speed;
    std::int32_t mode;
    std::uint32_t conditions;
    const Condition* condition;
};
struct Turn {        // it turns once: to this angle, this fast, for this long
    float angle, speed, time;
};
struct Limit {       // how far it may be turned
    float middle, range, speed, soft;
    std::int32_t mode;
};
struct Target {      // a point on her: what the camera turns round, or looks at
    std::uint32_t bone;
    float offset[3];          // right, forward, up
    float reach[3];           // how far it may lag behind along each
    float speed;              // its highest speed there
    std::uint8_t curve[64];   // how its speed grows up to that
    std::uint32_t choices;
    const void* choice;
    std::uint32_t flags;
};
enum class What {
    FollowPitch, FollowYaw, Distance, TurnPitch, TurnYaw, TurnPitchBy, LimitYaw, LimitPitch, SpecialValue, TargetPlace, TargetLook, Snap,
    NoLook, PullIn, KeepInFront, CollisionValue,
    KeepPlace, KeepLook, KeepDistance, KeepFollowYaw, KeepFollowPitch, KeepLimitYaw, KeepLimitPitch   // (as the state before had it)
};
struct Setting {
    What what;
    const void* entry;
    float value[5];
};
struct Group {       // what the camera does in these states of hers
    const int* states;
    int stateCount;
    const Setting* settings;
    int settingCount;
};
#include "underworld_camera.inc"
static_assert(sizeof(Condition) == 0x44 && sizeof(Follow) == 0x14 && sizeof(Turn) == 0xC && sizeof(Limit) == 0x14 && sizeof(Target) == 0x6C &&
              sizeof(kTune) == 0x148);

// ---- the camera (GameCamera) ---------------------------------------------------------------------------------------------
constexpr std::uint32_t kGameCameraTable = 0x96F84C;
namespace Cam {
constexpr std::size_t kTransform = 0x10,       // its right, down, forward and position, one a row
    kLookAhead = 0x1F0, kLookAheadEnd = 0x310, kLookAheadTimer = 0x320, kInstance = 0x38C,
    kTuneId = 0x390,                           // a settings block's ID, -1: the character's own
    kPositionNow = 0x110, kPoint = 0x180, kPositionWanted = 0x1D0, kDistanceNow = 0x394,   // (kPoint: what it turns round)
    kDistanceSpeed = 0x398, kState = 0x3A0,    // (how fast the distance changes now)
    kStillFor = 0x3A4,                         // seconds since she moved or it was turned
    kInterestWeight = 0x3C4, kPlace = 0x570, kLook = 0x950, kMiddle = 0xBC0, kLimitYaw = 0xD30, kLimitPitch = 0xD64,
    kFollowYaw = 0xD98, kFollowPitch = 0x1240, kTurnYaw = 0x16E8, kTurnPitch = 0x1718, kFacing = 0x1750, kLevelTarget = 0x17C0,
    kDistance = 0x17E0, kLookScale = 0x17F8, kPullIn = 0x1800, kKeepInFront = 0x1811, kSpecialValue = 0x1814,
    kDistanceSpeedTop = 0x1818, kOwnYaw = 0x181C,
    kFollowSide = 0x238, kFollowNewSide = 0x470,   // (in each kFollow...)
    kCollision = 0x1850, kInterest = 0x19C0,
    kLookRateX = 0x19A4, kLookRateY = 0x19A8, kLookTime = 0x19B4;   // the mouse's movement still to be turned, and for how long
}  // namespace Cam
constexpr std::size_t kInstanceBones = 0x80;   // bone matrices: x, y, z, position, one a row
constexpr int kRootBone = 0, kHipsBone = 1;
// The tune's numbers (dword indices)
constexpr std::size_t kTunePlaces = 0x40 / 4, kTunePlace = 0x44 / 4, kTuneLooks = 0x48 / 4, kTuneLook = 0x4C / 4, kTuneDistance = 0x50 / 4,
                      kTuneFov = 0x54 / 4, kTuneDistanceSpeed = 0x5C / 4, kTuneDistanceRise = 0x60 / 4, kTuneRadius = 0x68 / 4,
                      kTuneStillFrom = 0xB4 / 4, kTuneStillFull = 0xB8 / 4, kTuneIdList = 0xD0 / 4, kTuneCollides = 0xE0 / 4;

// The game's settings blocks: a table of pointers by ID. A block's bytes begin 0x10 behind its head, the tune 0x10 later.
constexpr std::uint32_t kSettingsTable = 0xDE4C78;
constexpr int kSettingsLast = 0x7FFF;          // (the game's files use up to 0x5F70)
struct alignas(16) Block {
    std::uint16_t references;
    std::uint16_t size;
    std::uint8_t loading;                      // (0: there)
    std::uint8_t rest[0x1B];
    std::uint32_t tune[std::size(kTune)];
};
static_assert(offsetof(Block, tune) == 0x20);
struct TargetTable {
    std::uint32_t count;
    const Target* entries;
};
Block g_block{};
Target g_targets[std::size(kTargets)];         // kTargets, those on her hips as points of her root (RefreshTargets)
TargetTable g_targetTable{std::size(kTargets), g_targets};
int g_blockId = 0;

using CameraFn = void(__thiscall*)(void* object);
using TurnNowFn = void(__thiscall*)(void* camera, const void* tune, const void* turn);
using ApplySettingsFn = void(__thiscall*)(void* camera, void* instance);
using GiveFn = void(__thiscall*)(void* object, const void* entry);
using GiveValueFn = void(__thiscall*)(void* object, float value);
using TargetSetFn = void(__thiscall*)(void* tracker, void* player, const void* entry);
using ResetViewFn = void(__cdecl*)(void* player);
using TargetPointFn = float*(__cdecl*)(float* out, const float* point, void* instance, float radius);
using TrackedPointFn = float*(__thiscall*)(void* tracker, float* out, int withOffset);
struct alignas(16) Hit {
    std::int32_t kind[4];
    float position[4];
    float normal[4];
    std::uint8_t spare[0x40];
};
using LineTestFn = bool(__cdecl*)(std::uint32_t mask, const float* from, const float* to, Hit* hit, void* leftOut);

const auto g_defaults = reinterpret_cast<CameraFn>(Address::CameraDefaults);
const auto g_snap = reinterpret_cast<CameraFn>(Address::CameraSnap);
const auto g_reset = reinterpret_cast<CameraFn>(Address::CameraReset);
const auto g_followNone = reinterpret_cast<CameraFn>(Address::FollowNone);
const auto g_turnNone = reinterpret_cast<CameraFn>(Address::TurnNone);
const auto g_limitNone = reinterpret_cast<CameraFn>(Address::LimitNone);
const auto g_clearFacing = reinterpret_cast<CameraFn>(Address::ClearFacing);
const auto g_clearTarget = reinterpret_cast<CameraFn>(Address::ClearTarget);
const auto g_followSet = reinterpret_cast<GiveFn>(Address::FollowSet);
const auto g_turnSet = reinterpret_cast<GiveFn>(Address::TurnSet);
const auto g_limitSet = reinterpret_cast<GiveFn>(Address::LimitSet);
const auto g_pitchLimitFromTune = reinterpret_cast<GiveFn>(Address::PitchLimitFromTune);
const auto g_collisionValue = reinterpret_cast<GiveValueFn>(Address::CollisionValue);
const auto g_targetSet = reinterpret_cast<TargetSetFn>(Address::TargetSet);
const auto g_resetView = reinterpret_cast<ResetViewFn>(Address::ResetView);
const auto g_lineTest = reinterpret_cast<LineTestFn>(Address::LineTest);
const auto g_averagePoint = reinterpret_cast<GiveFn>(Address::AveragePoint);
ApplySettingsFn g_applySettings = nullptr;
CameraFn g_lookAhead = nullptr;
TurnNowFn g_turnNow = nullptr;
TargetPointFn g_targetPoint = nullptr;
TrackedPointFn g_trackedPoint = nullptr;

// ---- what is asked for -------------------------------------------------------------------------------------------------
constexpr Placement kDefaultPlacement{400.0f, 0.0f, 0.0f, 45.0f};   // (Underworld's: 1264.22 units, 45 degrees)
std::atomic_bool g_enabled{false};
bool g_available = false, g_collides = true;
std::string g_why;
Placement g_placement = kDefaultPlacement;
constexpr Aiming kDefaultAiming{true, 250.0f, 30.0f};               // (Underworld's: 250 cm from 75 cm above her hips, usually 45)
Aiming g_aiming = kDefaultAiming;
constexpr float kDefaultSensitivity = 0.0015f;
std::atomic<float> g_sensitivity{kDefaultSensitivity};   // radians a count of the mouse

// ---- the camera that has our tune -----------------------------------------------------------------------------------------
std::uintptr_t g_camera = 0;
int g_theirTune = -1;              // what it had before
float g_distance = 0.0f;           // Underworld's distance for the state she is in
float g_hips[3] = {};              // her hips, seen from her root
bool g_active = false;             // it is the camera in use
std::uintptr_t g_activePlayer = 0;
std::uint32_t g_activeFrame = 0;
float g_shift[3] = {}, g_shiftPart = 1.0f;   // the menu's height and side: this frame's, and how much there is room for
bool g_shiftKnown = false;
float g_raise = 0.0f;              // how far it has gone to its place while she aims, 0..1
float g_raiseHold = 0.0f;          // seconds it still stays there
float g_raisePart = 1.0f;          // how much of the height there is room for

template <class T>
T& At(std::uintptr_t address) {
    return Mem::At<T>(address);
}
void* P(std::uintptr_t address) { return reinterpret_cast<void*>(address); }
float Length(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

bool IsOurs(std::uintptr_t camera) {
    std::uint32_t table = 0;
    int id = 0;
    return g_blockId && camera && Mem::Read(camera, table) && table == kGameCameraTable && Mem::Read(camera + Cam::kTuneId, id) && id == g_blockId;
}
std::uintptr_t PlayerOf(std::uintptr_t instance) {
    const std::uintptr_t extra = instance ? At<std::uintptr_t>(instance + 0x300) : 0;
    const std::uintptr_t its = extra ? At<std::uintptr_t>(extra) : 0;
    return its ? At<std::uintptr_t>(its + 0x330) : 0;
}

// Our block in the game's table (made anew there when the game is started or a block of its own takes the place).
bool PutBlock() {
    auto* const table = reinterpret_cast<std::uint32_t*>(kSettingsTable);
    const auto ours = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&g_block));
    if (g_blockId && table[g_blockId] == ours) return true;
    for (int id = kSettingsLast; id > kSettingsLast - 0x1000; --id) {
        if (table[id]) continue;
        table[id] = ours;
        g_blockId = id;
        return true;
    }
    g_blockId = 0;
    return false;
}

void MakeTune() {
    std::memcpy(g_block.tune, kTune, sizeof(kTune));
    std::copy(std::begin(kTargets), std::end(kTargets), g_targets);
    for (Target& t : g_targets)
        if (t.bone == kHipsBone) t.bone = kRootBone;
    const auto address = [](const void* p) { return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p)); };
    g_block.references = 1;
    g_block.tune[kTunePlaces] = g_block.tune[kTuneLooks] = address(&g_targetTable);
    g_block.tune[kTuneIdList] = address(kTuneIds);
}

float DistanceScale() { return g_placement.distance / kDefaultPlacement.distance; }

// Underworld's camera follows a marker that sits at her hips and never turns; Guardian of Light's characters have none that
// can be used. The same point is her hips as seen from her root, which is worked out anew every frame: the targets on her hips
// are points of the root bone with that added, also in the camera's two trackers, which keep copies.
void RefreshTargets(std::uintptr_t instance, std::uintptr_t camera) {
    const std::uintptr_t bones = At<std::uintptr_t>(instance + kInstanceBones);
    if (!bones) return;
    const auto* const root = reinterpret_cast<const float*>(bones) + 16 * kRootBone;
    const auto* const hips = reinterpret_cast<const float*>(bones) + 16 * kHipsBone;
    const float d[3]{hips[12] - root[12], hips[13] - root[13], hips[14] - root[14]};
    float now[3], moved[3];
    for (int i = 0; i < 3; ++i) {
        now[i] = d[0] * root[i * 4] + d[1] * root[i * 4 + 1] + d[2] * root[i * 4 + 2];
        if (!(std::fabs(now[i]) < 3000.0f)) return;   // (no pose yet)
        moved[i] = now[i] - g_hips[i];
    }
    std::memcpy(g_hips, now, sizeof(g_hips));
    for (std::size_t t = 0; t < std::size(kTargets); ++t)
        if (kTargets[t].bone == kHipsBone)
            for (int i = 0; i < 3; ++i) g_targets[t].offset[i] = kTargets[t].offset[i] + now[i];
    if (!camera) return;
    constexpr std::size_t kBlocks[] = {0x40, 0xF0, 0x1A0}, kBlockBone = 0x84;   // (the setting it comes from, the one it goes to, now)
    for (const std::size_t tracker : {Cam::kPlace, Cam::kLook})
        for (const std::size_t block : kBlocks) {
            const std::uintptr_t at = camera + tracker + block;
            if (At<int>(at + kBlockBone) != kRootBone) continue;
            for (int i = 0; i < 3; ++i) At<float>(at + i * 4) += moved[i];
        }
}

// ---- the settings for the state she is in ----------------------------------------------------------------------------------
enum : unsigned {
    kSetPlace = 1, kSetLook = 2, kSetDistance = 4, kSetFollowYaw = 8, kSetFollowPitch = 0x10, kSetLimitYaw = 0x20, kSetLimitPitch = 0x40,
    kSetTurnYaw = 0x80, kSetTurnPitch = 0x100, kSetSnap = 0x200
};
void SetDistance(std::uintptr_t camera, float distance) {
    g_distance = distance;
    At<float>(camera + Cam::kDistance) = distance * DistanceScale();
    At<float>(camera + Cam::kDistance + 0x4) = 0.0f;
    At<float>(camera + Cam::kDistance + 0xC) = 0.0f;
    At<float>(camera + Cam::kDistance + 0x10) = 0.5f;
}
unsigned Apply(const Setting& s, std::uintptr_t camera, void* player) {
    const Limit limit{s.value[0], s.value[1], s.value[2], s.value[3], static_cast<std::int32_t>(s.value[4])};
    const auto target = [&] { return &g_targets[static_cast<const Target*>(s.entry) - kTargets]; };
    switch (s.what) {
        case What::TargetPlace: g_targetSet(P(camera + Cam::kPlace), player, target()); return kSetPlace;
        case What::TargetLook: g_targetSet(P(camera + Cam::kLook), player, target()); return kSetLook;
        case What::Distance: SetDistance(camera, s.value[0]); return kSetDistance;
        case What::FollowYaw: g_followSet(P(camera + Cam::kFollowYaw), s.entry); return kSetFollowYaw;
        case What::FollowPitch: g_followSet(P(camera + Cam::kFollowPitch), s.entry); return kSetFollowPitch;
        case What::LimitYaw: g_limitSet(P(camera + Cam::kLimitYaw), &limit); return kSetLimitYaw;
        case What::LimitPitch: g_limitSet(P(camera + Cam::kLimitPitch), &limit); return kSetLimitPitch;
        case What::TurnYaw: g_turnSet(P(camera + Cam::kTurnYaw), s.value); return kSetTurnYaw;
        case What::TurnPitch: g_turnSet(P(camera + Cam::kTurnPitch), s.entry); return kSetTurnPitch;
        case What::TurnPitchBy: g_turnSet(P(camera + Cam::kTurnPitch), s.value); return kSetTurnPitch;
        case What::Snap: return kSetSnap;
        case What::NoLook: At<float>(camera + Cam::kLookScale) = 0.0f; return 0;
        case What::PullIn: At<std::int32_t>(camera + Cam::kPullIn) = static_cast<std::int32_t>(s.value[0]); return 0;
        case What::KeepInFront: At<std::uint8_t>(camera + Cam::kKeepInFront) = s.value[0] != 0.0f; return 0;
        case What::SpecialValue: At<float>(camera + Cam::kSpecialValue) = s.value[0]; return 0;
        case What::CollisionValue: g_collisionValue(P(camera + Cam::kCollision), s.value[0]); return 0;
        case What::KeepPlace: return kSetPlace;
        case What::KeepLook: return kSetLook;
        case What::KeepDistance: return kSetDistance;
        case What::KeepFollowYaw: return kSetFollowYaw;
        case What::KeepFollowPitch: return kSetFollowPitch;
        case What::KeepLimitYaw: return kSetLimitYaw;
        case What::KeepLimitPitch: return kSetLimitPitch;
    }
    return 0;
}
const Group* GroupOf(int state) {
    for (const Group& group : kGroups)
        for (int i = 0; i < group.stateCount; ++i)
            if (group.states[i] == state) return &group;
    return nullptr;
}

// Where it goes to the side she moves to (along a ledge, say), Underworld's camera stays behind her until she has moved to
// one; Guardian of Light's (0x71F2D0) goes to one side at once. The side is a number, -1 or 1, and 0 is "none yet": taken as
// 1 there when it is below 0.001, and kept when it is not.
void WaitForASide(std::uintptr_t camera) {
    for (const std::size_t follow : {Cam::kFollowYaw, Cam::kFollowPitch})
        for (const std::size_t side : {Cam::kFollowSide, Cam::kFollowNewSide})
            if (float& now = At<float>(camera + follow + side); std::fabs(now) < 0.00101f) now = 0.00101f;
}

// GameCamera's "settings applied" (0x596FF0). For our camera in Underworld's way (its 0x6019D0): the defaults, the state's
// group, and the tune's own where the group has none. What a level asks its camera for is left out: it is made for the view
// from above.
void __fastcall HookApplySettings(void* object, void*, void* instance) {
    const auto camera = reinterpret_cast<std::uintptr_t>(object);
    if (!IsOurs(camera)) {
        g_applySettings(object, instance);
        return;
    }
    const std::uintptr_t player = PlayerOf(At<std::uintptr_t>(camera + Cam::kInstance));
    if (!player || !At<std::uintptr_t>(player + Engine::kPlayerCamera)) return;   // (as the game's)
    RefreshTargets(At<std::uintptr_t>(camera + Cam::kInstance), camera);   // (a reset of the game's may come between two frames)
    g_defaults(object);
    unsigned set = 0;
    if (const Group* const group = GroupOf(At<int>(camera + Cam::kState)))
        for (int i = 0; i < group->settingCount; ++i) set |= Apply(group->settings[i], camera, P(player));
    g_clearFacing(P(camera + Cam::kFacing));
    g_clearTarget(P(camera + Cam::kLevelTarget));
    const std::uint32_t* const tune = g_block.tune;
    if (!(set & kSetPlace)) g_targetSet(P(camera + Cam::kPlace), P(player), &g_targets[tune[kTunePlace]]);
    if (!(set & kSetLook)) g_targetSet(P(camera + Cam::kLook), P(player), &g_targets[tune[kTuneLook]]);
    if (!(set & kSetDistance)) SetDistance(camera, std::bit_cast<float>(kTune[kTuneDistance]));
    if (!(set & kSetFollowYaw)) g_followSet(P(camera + Cam::kFollowYaw), &kFollowYaw[kDefaultFollowYaw]);
    if (!(set & kSetFollowPitch)) g_followNone(P(camera + Cam::kFollowPitch));
    if (!(set & kSetLimitYaw)) g_limitNone(P(camera + Cam::kLimitYaw));
    if (!(set & kSetLimitPitch)) g_pitchLimitFromTune(object, tune);
    if (!(set & kSetTurnYaw)) g_turnNone(P(camera + Cam::kTurnYaw));
    if (!(set & kSetTurnPitch)) g_turnNone(P(camera + Cam::kTurnPitch));
    At<std::uint8_t>(camera + Cam::kOwnYaw) = 1;   // (the angle it is worked out from is hers, as always in Underworld)
    WaitForASide(camera);
    if (set & kSetSnap) g_snap(object);
}

// How fast the distance grows again after a wall: in Underworld its speed rises by the tune's +0x60 each second, up to the
// tune's +0x5C. Guardian of Light (0x5F9160) takes the camera's +0x1818 for both, so that gets, each frame, the number with
// which the game's sum comes out as Underworld's.
void SetDistanceSpeed(std::uintptr_t camera) {
    const float rise = std::bit_cast<float>(g_block.tune[kTuneDistanceRise]), top = std::bit_cast<float>(g_block.tune[kTuneDistanceSpeed]);
    const float slow = At<float>(Address::kWorldSlow), dt = At<float>(Address::kTimeMult) / 30.0f / (slow > 0.0f ? slow : 1.0f);
    const float speed = At<float>(camera + Cam::kDistanceSpeed), step = speed * dt;
    const float left = std::fabs(At<float>(camera + Cam::kDistance) - At<float>(camera + Cam::kDistanceNow));
    const float part = std::clamp((left - 2.0f * step) / std::max(step, 1.0f), -1.0f, 1.0f);   // (it brakes in the last two frames)
    At<float>(camera + Cam::kDistanceSpeedTop) = std::clamp(speed + rise * part * dt, rise, top);
}

// The view from above looks at the middle of the players, a running average over the last 20 frames, and what the sound hears
// goes by it: its listener stands at nine tenths of the way from the camera to that point (0x584AC0 hands it over, 0x824290).
// Our camera looks at a point on her instead, so nothing would keep the middle up: it stayed where she was when F5 came on,
// and 30 m from there no effect could be heard any more.
void KeepMiddle(std::uintptr_t camera) {
    if (const std::uintptr_t instance = At<std::uintptr_t>(camera + Cam::kInstance))
        g_averagePoint(P(camera + Cam::kMiddle), P(instance + Engine::kInstancePosition));
}

// The mouse. Both games turn their camera by a quarter of the mouse's axis, spread over a thirtieth of a second (0x416B70),
// and the axis is a thousandth of the mouse's counts, 0.4 to 2 times by the game's option: some 17 degrees for a thousand
// counts, an eighth of the free camera's, and what is left when the mouse stops is only turned with its next movement. With F5
// that axis is 0 (input.cpp), and what is to be turned in this frame is put where the game keeps its rest: as many radians a
// count as the menu says, spread the same way, none kept back.
float g_turn[2] = {};
bool g_turnGiven = false;
std::uint32_t g_turnFrame = 0;
void TurnByMouse(std::uintptr_t camera) {
    constexpr float kSpread = 0.03333f, kPart = 0.25f;
    float counts[2]{};
    Input::TakeLook(counts[0], counts[1]);
    const std::uint32_t frame = At<std::uint32_t>(Address::kFrameCounter);
    if (frame - std::exchange(g_turnFrame, frame) > 3)   // (this camera stood still meanwhile: what was moved then is old)
        counts[0] = counts[1] = g_turn[0] = g_turn[1] = 0.0f;
    const float sensitivity = g_sensitivity.load(std::memory_order_relaxed);
    for (int i = 0; i < 2; ++i) g_turn[i] += counts[i] * sensitivity;
    const bool turns = g_turn[0] != 0.0f || g_turn[1] != 0.0f;
    if (!turns && !g_turnGiven) return;
    const float slow = At<float>(Address::kWorldSlow);
    const float time = std::min(At<float>(Address::kTimeMult) / 30.0f / (slow > 0.0f ? slow : 1.0f), kSpread);
    if (!(time > 1.0e-5f)) return;
    const float part = std::fabs(g_turn[0]) + std::fabs(g_turn[1]) < 0.0005f ? 1.0f : time / kSpread;
    for (int i = 0; i < 2; ++i) {
        const float now = g_turn[i] * part;
        g_turn[i] -= now;
        At<float>(camera + (i ? Cam::kLookRateY : Cam::kLookRateX)) = now / (kPart * time / kSpread);
    }
    At<float>(camera + Cam::kLookTime) = turns ? kSpread : 0.0f;
    g_turnGiven = turns;
}

// The point between the players, ahead of the way they go (0x77BDE0): Guardian of Light's own, worked out right before the
// camera's update.
void __fastcall HookLookAhead(void* object, void*) {
    const auto camera = reinterpret_cast<std::uintptr_t>(object);
    if (IsOurs(camera)) {
        SetDistanceSpeed(camera);
        KeepMiddle(camera);
        TurnByMouse(camera);
    } else {
        g_lookAhead(object);
    }
}

// The turn asked for with the stick or the mouse goes into the camera's place at once (0x75D710): in Underworld only when it
// has reached its place, not while it is on its way there (0x600710; from under a ceiling, say).
void __fastcall HookTurnNow(void* object, void*, const void* tune, const void* turn) {
    const auto camera = reinterpret_cast<std::uintptr_t>(object);
    if (IsOurs(camera)) {
        const auto* const now = reinterpret_cast<const float*>(camera + Cam::kPositionNow);
        const auto* const wanted = reinterpret_cast<const float*>(camera + Cam::kPositionWanted);
        const float left[3]{wanted[0] - now[0], wanted[1] - now[1], wanted[2] - now[2]};
        if (Length(left) > 0.05f) return;   // (as near as numbers this large get)
    }
    g_turnNow(object, tune, turn);
}

// ---- the point it turns round, and the one it looks at ------------------------------------------------------------------------
constexpr std::uint32_t kWorldForCameras = 0x302C5981;      // (what both games' cameras meet)
constexpr std::uintptr_t kTargetOfCamera = 0x46F1FC;        // GameCamera asks for the point it turns round
constexpr std::uintptr_t kLookStepAsks = 0x8154F4;          // GameCamera is about to look at the tracked point

// Underworld's rule (its 0x5EA050) that Guardian of Light no longer has: with a ceiling less than 1.5 m above her root, the
// point stays on her side of whatever is between it and her hips.
void UnderCeiling(float point[3], std::uintptr_t instance, float radius) {
    const std::uintptr_t bones = At<std::uintptr_t>(instance + kInstanceBones);
    if (!bones) return;
    alignas(16) float from[4], to[4];
    Hit hit{};
    std::memcpy(from, P(bones + 0x30), sizeof(from));
    std::memcpy(to, from, sizeof(to));
    to[2] += 150.0f * 3.1605f;
    if (!g_lineTest(kWorldForCameras, from, to, &hit, nullptr)) return;
    std::memcpy(from, P(bones + 0x70), sizeof(from));
    float way[3]{point[0] - from[0], point[1] - from[1], point[2] - from[2]};
    const float length = Length(way);
    if (length < 1.0e-3f) return;
    for (int i = 0; i < 3; ++i) {
        way[i] *= radius / length;
        to[i] = point[i] + way[i];
    }
    to[3] = from[3];
    if (!g_lineTest(kWorldForCameras, from, to, &hit, nullptr)) return;
    for (int i = 0; i < 3; ++i) point[i] = hit.position[i] - way[i];
}

// The menu's height and side: both points moved by as much, so it looks the same way. Kept short of what is in the way.
void AddShift(float point[3], std::uintptr_t camera) {
    const float side = g_placement.side * kUnits, height = g_placement.height * kUnits;
    if (side == 0.0f && height == 0.0f) return;
    if (!g_shiftKnown) {   // (once a frame)
        g_shiftKnown = true;
        const auto* const m = reinterpret_cast<const float*>(camera + Cam::kTransform);
        const float flat = std::sqrt(m[0] * m[0] + m[1] * m[1]);
        float whole[3]{0.0f, 0.0f, height};
        if (flat > 0.01f) {
            whole[0] = m[0] / flat * side;
            whole[1] = m[1] / flat * side;
        }
        const float length = Length(whole);
        constexpr float kRoom = 20.0f * kUnits;
        float part = 1.0f;
        if (g_collides && length > 1.0f) {
            alignas(16) const float from[4]{point[0], point[1], point[2], 1.0f};
            alignas(16) float to[4]{0.0f, 0.0f, 0.0f, 1.0f};
            for (int i = 0; i < 3; ++i) to[i] = point[i] + whole[i] * ((length + kRoom) / length);
            Hit hit{};
            if (g_lineTest(kWorldForCameras, from, to, &hit, nullptr)) {
                const float d[3]{hit.position[0] - point[0], hit.position[1] - point[1], hit.position[2] - point[2]};
                part = std::clamp((Length(d) - kRoom) / length, 0.0f, 1.0f);
            }
        }
        const float dt = std::min(Engine::RealFrameSeconds(), 0.1f);
        g_shiftPart += (part - g_shiftPart) * (1.0f - std::exp(-dt * (part < g_shiftPart ? 20.0f : 4.0f)));
        for (int i = 0; i < 3; ++i) g_shift[i] = whole[i] * g_shiftPart;
    }
    for (int i = 0; i < 3; ++i) point[i] += g_shift[i];
}

float* __cdecl HookTargetPoint(float* out, const float* point, void* instance, float radius) {
    const auto asker = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    float* const result = g_targetPoint(out, point, instance, radius);
    if (asker != kTargetOfCamera || !IsOurs(g_camera) || At<std::uintptr_t>(g_camera + Cam::kInstance) != reinterpret_cast<std::uintptr_t>(instance))
        return result;
    UnderCeiling(result, reinterpret_cast<std::uintptr_t>(instance), radius);
    AddShift(result, g_camera);
    return result;
}

// Underworld looks at the tracked point, and at the point of interest the more the longer she stands still (from five
// seconds on). Guardian of Light still works out both the weight and the point, and looks at the tracked point only.
float* __fastcall HookTrackedPoint(void* tracker, void*, float* out, int withOffset) {
    const auto asker = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    float* const result = g_trackedPoint(tracker, out, withOffset);
    if (asker != kLookStepAsks) return result;
    const std::uintptr_t camera = reinterpret_cast<std::uintptr_t>(tracker) - Cam::kLook;
    if (!IsOurs(camera)) return result;
    UnderCeiling(result, At<std::uintptr_t>(camera + Cam::kInstance), 2.0f * std::bit_cast<float>(g_block.tune[kTuneRadius]));
    AddShift(result, camera);
    const float weight = std::clamp(At<float>(camera + Cam::kInterestWeight), 0.0f, 1.0f);
    const auto* const interest = reinterpret_cast<const float*>(camera + Cam::kInterest);
    const float way[3]{interest[0] - result[0], interest[1] - result[1], interest[2] - result[2]};
    if (weight > 0.0f && Length(way) < 10000.0f * kUnits)
        for (int i = 0; i < 3; ++i) result[i] += way[i] * weight;
    return result;
}

// ---- the aim --------------------------------------------------------------------------------------------------------------------
// The game aims in one of three ways, by two bytes in the character's data: along a stick, on the ground plane under the
// cursor or the stick (its characters' way), or, with neither byte set, as Underworld: at what the view's middle looks at.
// While our camera is in use the second byte is 0, the cursor does not aim, and the aiming begins with the fire or the aim
// button instead of the stick, which turns the camera.
constexpr std::size_t kDataPlaneAim = 0x4F8, kDataNearest = 0xB24;   // (1 and 1.0 in the data of all its characters)
constexpr std::size_t kActionFire = 0x21, kActionAim = 0x26, kActionBytes = 0x30;
using AimAxisFn = float(__cdecl*)(void* player);
using MouseAimsFn = bool(__cdecl*)();
const auto g_mayAct = reinterpret_cast<bool(__cdecl*)(void*)>(Address::PlayerMayAct);
AimAxisFn g_aimX = nullptr, g_aimY = nullptr;
MouseAimsFn g_mouseAims = nullptr;

bool AimIsOurs(void* player) { return g_activePlayer && reinterpret_cast<std::uintptr_t>(player) == g_activePlayer && Active(); }
bool AimHeld(void* playerObject) {
    const int controller = At<int>(reinterpret_cast<std::uintptr_t>(playerObject) + Engine::kPlayerController);
    if (controller < 0 || controller > 1 || !g_mayAct(playerObject)) return false;
    const std::uintptr_t system = At<std::uintptr_t>(Address::kInputSystems + controller * 4);
    const std::uintptr_t object = system ? At<std::uintptr_t>(system + 0x18) : 0;
    const std::uintptr_t actions = object ? At<std::uintptr_t>(object + 4) : 0;
    return actions && ((At<std::uint8_t>(actions + kActionFire * kActionBytes) | At<std::uint8_t>(actions + kActionAim * kActionBytes)) & 4);
}
// Her combat part's flags: the state she is in allows aiming (message 0xFC of the states' data: on the ground, not on a ledge).
constexpr std::size_t kCombatFlags = 0x208;
constexpr std::uint32_t kCombatMayAim = 0x800;
bool Aims(std::uintptr_t player) {
    const std::uintptr_t combat = At<std::uintptr_t>(player + Engine::kPlayerCombat);
    return combat && (At<std::uint32_t>(combat + kCombatFlags) & kCombatMayAim) && AimHeld(P(player));
}
float __cdecl HookAimX(void* player) { return AimIsOurs(player) ? 0.0f : g_aimX(player); }
float __cdecl HookAimY(void* player) {
    const auto asker = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    if (!AimIsOurs(player)) return g_aimY(player);
    // (the aiming's beginning, 0x4F2CE0 and 0x4731D0, and the animations' "how far is the aim stick", 0x77B230 and 0x7DDE90;
    // the others turn it into a direction, for which the view's stands)
    const bool begins = asker == 0x4F2D19 || asker == 0x473205 || asker == 0x77B260 || asker == 0x7DDEC0;
    return begins && AimHeld(player) ? 1.0f : 0.0f;
}
bool __cdecl HookMouseAims() { return Active() ? false : g_mouseAims(); }

// ---- while she aims ------------------------------------------------------------------------------------------------------------
// In Underworld another camera takes over while the weapons are up (LaraCombatCamera, 0x604470): 250 cm instead of 400 from a
// point 75 cm above her hips instead of 45, within a quarter of a second, and back as fast. The enemy she is locked on to, that
// point, right above her head, and the camera are in one line, so he is always seen over her. With F5 she aims at the picture's
// middle, so it is the middle that has to be there: the view is moved in and up without being turned, and her shots do not turn
// with it either. The camera itself knows nothing of it: the view is another one only while the player's step reads it.
constexpr float kRaiseSeconds = 0.25f;      // (a change of cameras in Underworld: block 12 of its generalbank.drm)
constexpr float kRaiseHold = 1.0f;          // (there: half a second with the weapons still up, then she puts them away)

float Raised() { return g_raise * g_raise * (3.0f - 2.0f * g_raise); }
void StepRaise(std::uintptr_t player, std::uintptr_t camera) {
    if (!g_active) {
        g_raise = g_raiseHold = 0.0f;
        g_raisePart = 1.0f;
        return;
    }
    if (Engine::WorldFrozen()) return;   // (time stands still, for this too)
    const float dt = std::min(Engine::RealFrameSeconds(), 0.1f);
    if (g_aiming.on && Aims(player)) {
        g_raiseHold = kRaiseHold;
        At<float>(camera + Cam::kStillFor) = 0.0f;   // (nor does it look round for something of interest)
    } else {
        g_raiseHold = g_aiming.on ? std::max(g_raiseHold - dt, 0.0f) : 0.0f;
    }
    g_raise = std::clamp(g_raise + (g_raiseHold > 0.0f ? dt : -dt) / kRaiseSeconds, 0.0f, 1.0f);
    if (g_raise <= 0.0f) {
        g_raisePart = 1.0f;
        return;
    }
    // room above it
    float m[16];
    if (!g_collides || !RaisedView(camera, m)) {
        g_raisePart = 1.0f;
        return;
    }
    constexpr float kRoom = 20.0f * kUnits;
    const float height = g_aiming.height * kUnits * Raised();
    alignas(16) float from[4]{m[12], m[13], m[14] - height * g_raisePart, 1.0f}, to[4]{from[0], from[1], from[2] + height + kRoom, 1.0f};
    Hit hit{};
    const float part = height > 1.0f && g_lineTest(kWorldForCameras, from, to, &hit, nullptr)
                           ? std::clamp((hit.position[2] - from[2] - kRoom) / height, 0.0f, 1.0f)
                           : 1.0f;
    g_raisePart = part < g_raisePart ? part : g_raisePart + (part - g_raisePart) * (1.0f - std::exp(-dt * 4.0f));
}

// What the view's middle looks at is searched from the camera on: nothing nearer than a metre past her counts.
void SetAim(bool ours, std::uintptr_t instance, std::uintptr_t camera) {
    const std::uintptr_t data = At<std::uintptr_t>(instance + Engine::kInstanceData);
    if (!data) return;
    if (!ours) {
        if (At<std::uint8_t>(data + kDataPlaneAim) == 0) {   // (it was)
            At<std::uint8_t>(data + kDataPlaneAim) = 1;
            At<float>(data + kDataNearest) = 1.0f;
        }
        return;
    }
    At<std::uint8_t>(data + kDataPlaneAim) = 0;
    const std::uintptr_t bones = At<std::uintptr_t>(instance + kInstanceBones);
    if (!bones) return;
    float m[16];
    if (!RaisedView(camera, m)) std::memcpy(m, P(camera + Cam::kTransform), sizeof(m));
    const auto* const hips = reinterpret_cast<const float*>(bones) + 16 * kHipsBone;
    const float past = (hips[12] - m[12]) * m[8] + (hips[13] - m[13]) * m[9] + (hips[14] - m[14]) * m[10];
    At<float>(data + kDataNearest) = std::clamp(past + 100.0f * kUnits, 1.0f, 8000.0f);
}

// ---- on and off -----------------------------------------------------------------------------------------------------------------
// How far she is drawn above or below her place while a step in the ground is evened out (0x4E79A0; 0 when none is)
constexpr std::size_t kPlayerEvened = 0x24;

int g_reportIn = 0;   // frames until its numbers are written to the log

void Begin(std::uintptr_t camera, std::uintptr_t player, std::uintptr_t instance, bool inUse) {
    g_theirTune = At<int>(camera + Cam::kTuneId);
    RefreshTargets(instance, 0);
    At<int>(camera + Cam::kTuneId) = g_blockId;
    std::memset(P(camera + Cam::kLookAhead), 0, Cam::kLookAheadEnd - Cam::kLookAhead);
    At<std::uint32_t>(camera + Cam::kLookAheadTimer) = 0;
    // A turn goes over from the one before it (its +4: angle, speed, time). The camera's constructor leaves these numbers out,
    // and one that is none would stay in every turn after it (0x44BEC0, 0x5DB6C0): it begins with no turn.
    for (const std::size_t turn : {Cam::kTurnYaw, Cam::kTurnPitch}) std::memset(P(camera + turn + 4), 0, 3 * sizeof(float));
    g_camera = camera;
    g_shiftKnown = false;
    g_shiftPart = 1.0f;
    Input::TakeLook(g_turn[0], g_turn[1]);   // (dropped)
    g_turn[0] = g_turn[1] = 0.0f;
    g_reset(P(camera));   // (straight behind her, every setting applied)
    At<float>(camera + Cam::kStillFor) =   // (Underworld's begins as if she had stood there for long)
        std::bit_cast<float>(g_block.tune[kTuneStillFrom]) + std::bit_cast<float>(g_block.tune[kTuneStillFull]);
    if (inUse) g_resetView(P(player));
    g_reportIn = 120;
    Log::Writef("Camera: the 3rd person camera begins%s: tune %d -> %d, her state %d, %.0f units away, hips (%.0f, %.0f, %.0f) from her root",
                inUse ? "" : " (another camera is in use)", g_theirTune, g_blockId, At<int>(camera + Cam::kState), At<float>(camera + Cam::kDistance),
                g_hips[0], g_hips[1], g_hips[2]);
}
void End(std::uintptr_t camera, std::uintptr_t player, bool inUse) {
    At<int>(camera + Cam::kTuneId) = g_theirTune;
    g_camera = 0;
    g_reset(P(camera));
    if (inUse) g_resetView(P(player));
    Log::Writef("Camera: the game's own camera again (tune %d, %.0f units away)", g_theirTune, At<float>(camera + Cam::kDistance));
}
void Report(std::uintptr_t camera, std::uintptr_t instance) {
    const auto* const m = reinterpret_cast<const float*>(camera + Cam::kTransform);
    const auto* const p = reinterpret_cast<const float*>(instance + Engine::kInstancePosition);
    Log::Writef("Camera: 3rd person: at (%.0f, %.0f, %.0f) looking (%.2f, %.2f, %.2f), she at (%.0f, %.0f, %.0f), distance %.0f of %.0f, "
                "field of view %.1f, state %d",
                m[12], m[13], m[14], m[8], m[9], m[10], p[0], p[1], p[2], At<float>(camera + Cam::kDistanceNow), At<float>(camera + Cam::kDistance),
                At<float>(camera + 0x130) * 57.29578f, At<int>(camera + Cam::kState));
}
// Each of the camera's steps goes on from what the last one left. A number in it that is none ("not a number") would stay for
// good, through F1 as well (the cameras are handed on), and the game would draw and listen from the world's origin: nothing to
// see, nothing to hear until the level is started again. The camera's own reset works everything out anew, from her.
bool Lost(std::uintptr_t camera) {
    constexpr float kFar = 1.0e7f;   // (over 30 km)
    for (const std::size_t vector : {Cam::kTransform, Cam::kTransform + 0x10, Cam::kTransform + 0x20, Cam::kTransform + 0x30, Cam::kPositionNow,
                                     Cam::kPositionWanted, Cam::kPlace, Cam::kLook})
        for (int i = 0; i < 3; ++i)
            if (!(std::fabs(At<float>(camera + vector + i * 4)) < kFar)) return true;
    return false;
}
void FindAgain(std::uintptr_t camera, std::uintptr_t player) {
    static ULONGLONG said = 0;
    const auto* const place = reinterpret_cast<const float*>(camera + Cam::kPlace);
    const float was[3]{place[0], place[1], place[2]};
    g_reset(P(camera));
    if (const ULONGLONG now = GetTickCount64(); !said || now - said > 5000) {
        said = now;
        Log::Writef("Camera: the 3rd person camera had lost its place (%g, %g, %g; player +24 %08X, state %d): it starts anew%s", was[0], was[1],
                    was[2], unsigned(At<std::uint32_t>(player + kPlayerEvened)), At<int>(camera + Cam::kState), Lost(camera) ? ", and is lost still" : "");
    }
}
// This machine's first player, its instance and its level camera, when this is its manager.
bool OwnCamera(std::uintptr_t manager, std::uintptr_t& player, std::uintptr_t& instance, std::uintptr_t& camera) {
    if (!g_available || !manager || !Engine::LocalPlayer(player, instance) || Engine::CameraManagerOf(player) != manager) return false;
    camera = At<std::uintptr_t>(manager + Engine::kManagerGameCamera);
    std::uint32_t table = 0;
    return camera && Mem::Read(camera, table) && table == kGameCameraTable && At<std::uintptr_t>(camera + Cam::kInstance) == instance;
}
}  // namespace

void Init() {
    MakeTune();
    using namespace Address;
    g_available = Engine::Matches({TargetSet, FollowSet, TurnSet, LimitSet, CameraDefaults, FollowNone, TurnNone, LimitNone, PitchLimitFromTune,
                                   ClearFacing, ClearTarget, CollisionValue, CameraSnap, CameraReset, LineTest, ResetView, PlayerMayAct, AveragePoint,
                                   GameCameraApplySettings, GameCameraLookAhead, GameCameraTurnNow, TargetPoint, TrackedPoint, AimX, AimY,
                                   MouseAims, CameraProcess},
                                  g_why);
    if (!g_available) {
        g_why = "this lcgol.exe differs from Steam's at " + g_why;
    } else {
        const struct {
            std::uint32_t address;
            void* detour;
            void** original;
        } hooks[] = {
            {GameCameraApplySettings, reinterpret_cast<void*>(&HookApplySettings), reinterpret_cast<void**>(&g_applySettings)},
            {GameCameraLookAhead, reinterpret_cast<void*>(&HookLookAhead), reinterpret_cast<void**>(&g_lookAhead)},
            {GameCameraTurnNow, reinterpret_cast<void*>(&HookTurnNow), reinterpret_cast<void**>(&g_turnNow)},
            {TargetPoint, reinterpret_cast<void*>(&HookTargetPoint), reinterpret_cast<void**>(&g_targetPoint)},
            {TrackedPoint, reinterpret_cast<void*>(&HookTrackedPoint), reinterpret_cast<void**>(&g_trackedPoint)},
            {AimX, reinterpret_cast<void*>(&HookAimX), reinterpret_cast<void**>(&g_aimX)},
            {AimY, reinterpret_cast<void*>(&HookAimY), reinterpret_cast<void**>(&g_aimY)},
            {MouseAims, reinterpret_cast<void*>(&HookMouseAims), reinterpret_cast<void**>(&g_mouseAims)},
        };
        for (const auto& hook : hooks)
            if (!Engine::Hook(hook.address, hook.detour, hook.original)) {
                g_available = false;
                g_why = "one of the camera's functions could not be hooked";
            }
    }
    Placement p{Settings::GetFloat(L"Camera", L"Distance", kDefaultPlacement.distance), Settings::GetFloat(L"Camera", L"Height", kDefaultPlacement.height),
                Settings::GetFloat(L"Camera", L"Side", kDefaultPlacement.side), Settings::GetFloat(L"Camera", L"FieldOfView", kDefaultPlacement.fov)};
    SetPlacement(p, false);
    SetMouseSensitivity(Settings::GetFloat(L"Camera", L"ThirdPersonMouseSensitivity", kDefaultSensitivity), false);
    g_collides = Settings::GetBool(L"Camera", L"Collides", true);
    SetAiming({Settings::GetBool(L"Camera", L"RaiseWhileAiming", kDefaultAiming.on),
               Settings::GetFloat(L"Camera", L"AimingDistance", kDefaultAiming.distance),
               Settings::GetFloat(L"Camera", L"AimingHeight", kDefaultAiming.height)},
              false);
    g_enabled = Settings::GetBool(L"Camera", L"ThirdPerson", false);
    if (!g_available) Log::Write("Camera: 3rd person camera unavailable: " + g_why);
}

bool Available() { return g_available; }
std::string Status() { return g_available ? "ready" : g_why; }
bool Enabled() { return g_enabled.load(std::memory_order_acquire); }
void SetEnabled(bool on) {
    if (!g_available) on = false;
    if (g_enabled.exchange(on, std::memory_order_acq_rel) != on) Settings::SetBool(L"Camera", L"ThirdPerson", on);
}
bool Active() { return g_active && At<std::uint32_t>(Address::kFrameCounter) - g_activeFrame <= 3; }
bool Shows() { return g_active && (Active() || Engine::GamePaused() || Engine::WorldFrozen()); }
bool TakesMouse() {
    const std::uint8_t mode = At<std::uint8_t>(Address::kGameMode);   // (0 playing, 4 no controls)
    return Active() && (mode == 0 || mode == 4) && !Engine::GamePaused() && !Engine::Loading() && !Engine::CinematicPlaying();
}

Placement GetPlacement() { return g_placement; }
Placement DefaultPlacement() { return kDefaultPlacement; }
void SetPlacement(const Placement& placement, bool save) {
    const auto within = [](float value, float low, float high, float otherwise) {
        return std::isfinite(value) ? std::clamp(value, low, high) : otherwise;
    };
    g_placement.distance = within(placement.distance, 100.0f, 1200.0f, kDefaultPlacement.distance);
    g_placement.height = within(placement.height, -100.0f, 200.0f, kDefaultPlacement.height);
    g_placement.side = within(placement.side, -150.0f, 150.0f, kDefaultPlacement.side);
    g_placement.fov = within(placement.fov, 20.0f, 100.0f, kDefaultPlacement.fov);
    if (!save) return;
    Settings::SetFloat(L"Camera", L"Distance", g_placement.distance);
    Settings::SetFloat(L"Camera", L"Height", g_placement.height);
    Settings::SetFloat(L"Camera", L"Side", g_placement.side);
    Settings::SetFloat(L"Camera", L"FieldOfView", g_placement.fov);
}
float MouseSensitivity() { return g_sensitivity; }
float DefaultMouseSensitivity() { return kDefaultSensitivity; }
void SetMouseSensitivity(float value, bool save) {
    g_sensitivity = std::isfinite(value) ? std::clamp(value, 0.0001f, 0.02f) : kDefaultSensitivity;
    if (save) Settings::SetFloat(L"Camera", L"ThirdPersonMouseSensitivity", g_sensitivity);
}
bool Collides() { return g_collides; }
void SetCollides(bool on) {
    g_collides = on;
    Settings::SetBool(L"Camera", L"Collides", on);
}

Aiming GetAiming() { return g_aiming; }
Aiming DefaultAiming() { return kDefaultAiming; }
void SetAiming(const Aiming& aiming, bool save) {
    g_aiming.on = aiming.on;
    g_aiming.distance = std::isfinite(aiming.distance) ? std::clamp(aiming.distance, 100.0f, 800.0f) : kDefaultAiming.distance;
    g_aiming.height = std::isfinite(aiming.height) ? std::clamp(aiming.height, 0.0f, 150.0f) : kDefaultAiming.height;
    if (!save) return;
    Settings::SetBool(L"Camera", L"RaiseWhileAiming", g_aiming.on);
    Settings::SetFloat(L"Camera", L"AimingDistance", g_aiming.distance);
    Settings::SetFloat(L"Camera", L"AimingHeight", g_aiming.height);
}
bool RaisedView(std::uintptr_t camera, float matrix[16]) {
    if (!g_active || g_raise <= 0.0f || camera != g_camera || !IsOurs(camera)) return false;
    const auto* const point = reinterpret_cast<const float*>(camera + Cam::kPoint);
    std::memcpy(matrix, P(camera + Cam::kTransform), 16 * sizeof(float));
    const float how = Raised();
    const float way[3]{point[0] - matrix[12], point[1] - matrix[13], point[2] - matrix[14]}, length = Length(way);
    const float nearer = length > 1.0f ? std::max(1.0f - g_aiming.distance * kUnits / length, 0.0f) * how : 0.0f;
    for (int i = 0; i < 3; ++i) matrix[12 + i] += way[i] * nearer;
    matrix[14] += g_aiming.height * kUnits * how * g_raisePart;
    return true;
}

void BeforeChange() {
    std::uintptr_t player = 0, instance = 0;
    if (Engine::LocalPlayer(player, instance)) SetAim(false, instance, 0);
    g_active = false;
    g_activePlayer = 0;
    g_camera = 0;   // (found again in the next BeforeProcess)
    g_raise = g_raiseHold = 0.0f;
}

// A player's memory is as somebody else left it: the game's allocator (0x709660) clears nothing, and the player's constructor
// (0x5532E0) leaves out one number that this camera reads, kPlayerEvened, which is first worked out after the camera's first step.
// Underworld's settings add it to the height of the point the camera goes by (0x7C8560), times 0 in most of her states: but 0
// times "not a number" is none either, and an old -1 is such a thing when read as a float. So up to 0.1.4 F1, F9 or a level's
// start could lose the camera with F5, now and then. The game's own view from above never looks at it.
void NewPlayer(std::uintptr_t player) {
    float& evened = At<float>(player + kPlayerEvened);
    if (!(std::fabs(evened) < 1.0f))
        Log::Writef("Camera: the new player's memory had %08X for a height this camera reads, and the game had not set it: 0 now",
                    unsigned(std::bit_cast<std::uint32_t>(evened)));
    evened = 0.0f;
}

void BeforeProcess(std::uintptr_t manager) {
    std::uintptr_t player = 0, instance = 0, camera = 0;
    if (!OwnCamera(manager, player, instance, camera)) return;
    const bool on = Enabled(), inUse = At<std::uintptr_t>(manager + Engine::kManagerCurrent) == camera;
    if (on && !PutBlock()) return;
    // what the menu asks for
    g_block.tune[kTuneFov] = F(g_placement.fov);
    g_block.tune[kTuneDistance] = F(std::bit_cast<float>(kTune[kTuneDistance]) * DistanceScale());
    g_block.tune[kTuneCollides] = (kTune[kTuneCollides] & ~0xFFu) | (g_collides ? 1u : 0u);
    const bool ours = IsOurs(camera);
    if (on && !ours) {
        Begin(camera, player, instance, inUse);
    } else if (!on && ours) {
        End(camera, player, inUse);
    } else if (ours) {
        g_camera = camera;
        RefreshTargets(instance, camera);
        At<float>(camera + Cam::kDistance) = g_distance * DistanceScale();
    }
    g_shiftKnown = false;
}

void AfterProcess(std::uintptr_t manager) {
    std::uintptr_t player = 0, instance = 0, camera = 0;
    if (!OwnCamera(manager, player, instance, camera)) return;
    g_active = IsOurs(camera) && At<std::uintptr_t>(manager + Engine::kManagerCurrent) == camera;
    if (g_active && Lost(camera)) FindAgain(camera, player);
    g_activePlayer = g_active ? player : 0;
    g_activeFrame = At<std::uint32_t>(Address::kFrameCounter);
    StepRaise(player, camera);
    SetAim(g_active, instance, camera);
    if (g_active && g_reportIn > 0 && --g_reportIn == 0) Report(camera, instance);
}
}  // namespace ThirdPerson
