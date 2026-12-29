// Written by tools\make_camera.py from Tomb Raider Underworld's pc-w\generalbank.drm (settings blocks 20 and 28 to 32):
// its third person camera's numbers. Lengths are in the engine's units (3.16056 a centimetre), angles in degrees.

const Condition kFollowYaw01When[] = {
    {2, {F(0.1f)}},
};
const Condition kFollowYaw04When[] = {
    {4, {0x03020100, 0x05050403, 0x09080706, 0x0E0D0B0A, 0x17151310, 0x221F1C1A, 0x2F2B2825, 0x3E3A3632,
         0x4F4A4642, 0x625D5853, 0x77716C67, 0x8E88827C, 0xA8A19A94, 0xC4BDB6AF, 0xE2DAD3CC, 0xFFF8F1E9}},
};
const Condition kFollowYaw05When[] = {
    {5, {F(200.0f)}},
};
const Condition kFollowYaw07When[] = {
    {5, {F(50.0f)}},
    {3, {0x00000000, 0x09000000, 0x57412C19, 0x9E91806C, 0xC4BBB2A8, 0xE2DBD4CC, 0xF6F2EDE8, 0xFFFEFCFA,
         0xFDFEFFFF, 0xF5F7F9FB, 0xEAEDF0F3, 0xDBDFE3E6, 0xCBCFD3D7, 0xBBBFC3C7, 0xABAFB3B7, 0x9DA0A4A7}},
};
const Condition kFollowYaw09When[] = {
    {4, {0x03020100, 0x05050403, 0x09080706, 0x0E0D0B0A, 0x17151310, 0x221F1C1A, 0x2F2B2825, 0x3E3A3632,
         0x4F4A4642, 0x625D5853, 0x77716C67, 0x8E88827C, 0xA8A19A94, 0xC4BDB6AF, 0xE2DAD3CC, 0xFFF8F1E9}},
};
const Condition kFollowYaw0AWhen[] = {
    {1, {F(0.1f)}},
};
const Condition kFollowYaw0BWhen[] = {
    {3, {0x00000000, 0x03000000, 0x1B140E09, 0x37302922, 0x534C453E, 0x6C655F59, 0x86807A73, 0x9794918C,
         0x90959798, 0x757D848B, 0x585E656D, 0x3D444B52, 0x21282F36, 0x080E141A, 0x00000003, 0x00000000}},
    {1, {F(0.02f)}},
};
const Condition kFollowYaw0CWhen[] = {
    {5, {F(10.0f)}},
};
const Condition kFollowYaw0FWhen[] = {
    {7, {F(20.0f)}},
};
const Follow kFollowYaw[] = {
    {0.0f, 20.0f, 0, 1, kFollowYaw01When},   // Underworld's 1
    {0.0f, 15.0f, 0, 1, kFollowYaw04When},   // Underworld's 4
    {0.0f, 70.0f, 0, 1, kFollowYaw05When},   // Underworld's 5
    {0.0f, 0.0f, 0, 0, nullptr},   // Underworld's 6
    {0.0f, 190.0f, 0, 2, kFollowYaw07When},   // Underworld's 7
    {0.0f, 225.0f, 0, 1, kFollowYaw09When},   // Underworld's 9
    {-55.0f, 150.0f, 1, 1, kFollowYaw0AWhen},   // Underworld's 10
    {0.0f, 180.0f, 0, 2, kFollowYaw0BWhen},   // Underworld's 11
    {0.0f, 100.0f, 0, 1, kFollowYaw0CWhen},   // Underworld's 12
    {-60.0f, 10.0f, 3, 1, kFollowYaw0FWhen},   // Underworld's 15
};

const Condition kFollowPitch04When[] = {
    {2, {F(1.0f)}},
};
const Condition kFollowPitch0BWhen[] = {
    {4, {0x03020100, 0x05050403, 0x09080706, 0x0E0D0B0A, 0x17151310, 0x221F1C1A, 0x2F2B2825, 0x3E3A3632,
         0x4F4A4642, 0x625D5853, 0x77716C67, 0x8E88827C, 0xA8A19A94, 0xC4BDB6AF, 0xE2DAD3CC, 0xFFF8F1E9}},
};
const Condition kFollowPitch0CWhen[] = {
    {5, {F(10.0f)}},
};
const Condition kFollowPitch10When[] = {
    {4, {0x03020100, 0x05050403, 0x09080706, 0x0E0D0B0A, 0x17151310, 0x221F1C1A, 0x2F2B2825, 0x3E3A3632,
         0x4F4A4642, 0x625D5853, 0x77716C67, 0x8E88827C, 0xA8A19A94, 0xC4BDB6AF, 0xE2DAD3CC, 0xFFF8F1E9}},
};
const Condition kFollowPitch11When[] = {
    {5, {F(1.0f)}},
};
const Follow kFollowPitch[] = {
    {-7.5f, 5.0f, 0, 1, kFollowPitch04When},   // Underworld's 4
    {-5.0f, 90.0f, 0, 0, nullptr},   // Underworld's 8
    {0.0f, 150.0f, 0, 1, kFollowPitch0BWhen},   // Underworld's 11
    {-4.0f, 100.0f, 0, 1, kFollowPitch0CWhen},   // Underworld's 12
    {-30.0f, 50.0f, 0, 0, nullptr},   // Underworld's 15
    {45.0f, 5.0f, 2, 1, kFollowPitch10When},   // Underworld's 16
    {-10.0f, 70.0f, 0, 1, kFollowPitch11When},   // Underworld's 17
};

const Turn kTurnPitch[] = {
    {-45.0f, 50.0f, 0.0f},   // Underworld's 6
    {-10.0f, 100.0f, 1.5f},   // Underworld's 8
    {-30.0f, 100.0f, 0.5f},   // Underworld's 10
};

#define CURVE_0 {0, 1, 2, 2, 2, 3, 3, 3, 4, 5, 6, 8, 10, 13, 16, 20, 24, 29, 34, 40, 46, 52, 58, 65, 72, 79, 86, 93, 101, 109, 118, 127, \
                 137, 146, 155, 164, 173, 181, 188, 195, 201, 207, 213, 218, 223, 228, 232, 236, 239, 241, 244, 245, 247, 248, 249, 250, 251, 251, 252, 252, 253, 253, 254, 255}
#define CURVE_1 {0, 1, 2, 3, 3, 4, 5, 5, 6, 7, 8, 9, 10, 11, 13, 14, 16, 19, 21, 23, 26, 28, 31, 34, 37, 40, 43, 47, 50, 54, 58, 62, \
                 66, 70, 74, 79, 83, 88, 93, 98, 103, 108, 113, 119, 124, 130, 136, 142, 148, 154, 161, 168, 175, 182, 189, 196, 204, 211, 218, 226, 233, 241, 248, 255}
const Target kTargets[] = {
    {1, {0.0f, 0.0f, 0.0f}, {3.1605563f, 126.42226f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 0
    {1, {0.0f, 0.0f, 142.22504f}, {3.1605563f, 126.42226f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 1
    {1, {0.0f, 0.0f, 0.0f}, {126.42226f, 3.1605563f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 2
    {1, {0.0f, 0.0f, 142.22504f}, {126.42226f, 3.1605563f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 3
    {1, {0.0f, -63.21113f, 79.01391f}, {3.1605563f, 126.42226f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 7
    {1, {0.0f, 63.21113f, 316.05563f}, {3.1605563f, 126.42226f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 8
    {1, {0.0f, 0.0f, 79.01391f}, {3.1605563f, 126.42226f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 10
    {1, {0.0f, 0.0f, 79.01391f}, {126.42226f, 3.1605563f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 11
    {1, {0.0f, 0.0f, 158.02782f}, {126.42226f, 3.1605563f, 252.84451f}, 632.11127f, CURVE_1, 0, nullptr, 0},   // Underworld's 22
    {7, {0.0f, 0.0f, 0.0f}, {126.42226f, 3.1605563f, 252.84451f}, 632.11127f, CURVE_0, 0, nullptr, 2},   // Underworld's 25
    {1, {0.0f, 0.0f, 158.02782f}, {126.42226f, 3.1605563f, 252.84451f}, 632.11127f, CURVE_0, 0, nullptr, 3},   // Underworld's 26
    {1, {0.0f, 0.0f, 221.23894f}, {0.0f, 0.0f, 0.0f}, 4740.8345f, CURVE_1, 0, nullptr, 1},   // Underworld's 35
    {1, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 41
    {1, {0.0f, 0.0f, 158.02782f}, {0.0f, 0.0f, 0.0f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 48
    {1, {0.0f, 0.0f, 158.02782f}, {0.0f, 0.0f, 0.0f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 49
    {1, {0.0f, -63.21113f, 79.01391f}, {126.42226f, 3.1605563f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 50
    {1, {0.0f, 63.21113f, 316.05563f}, {252.84451f, 3.1605563f, 126.42226f}, 1580.2782f, CURVE_0, 0, nullptr, 2},   // Underworld's 51
    {1, {0.0f, 0.0f, 632.11127f}, {3.1605563f, 126.42226f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 53
    {1, {0.0f, 0.0f, 316.05563f}, {126.42226f, 3.1605563f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 54
    {1, {0.0f, 0.0f, 158.02782f}, {3.1605563f, 126.42226f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 56
    {1, {0.0f, 0.0f, 158.02782f}, {126.42226f, 3.1605563f, 252.84451f}, 1896.3339f, CURVE_0, 0, nullptr, 2},   // Underworld's 57
};

const std::uint32_t kTuneIds[] = {0x4E, 0x4F, 0x51, 0x52, 0x53, 0x50, 0x4B, 0x63, 0x49, 0x55, 0x56, 0x57, 0x54, 0x4C, 0x4D, 0x4A, 0x59, 0x5A, 0x5B, 0x58};

// The tune in Guardian of Light's layout. Its pointers and tables (0 here) are filled in when the game runs.
const std::uint32_t kTune[] = {
    /* 000 */ 3, F(130.0f), F(1000.0f), F(1000.0f), F(130.0f), F(1.0f), F(0.5f), 1,
    /* 020 */ F(90.0f), F(1000.0f), F(1000.0f), F(70.0f), F(1.0f), F(0.5f), F(60.0f), F(60.0f),
    /* 040 */ 0, 1, 0, 3, F(1264.2225f), F(45.0f), F(13.906448f), F(4740.8345f),
    /* 060 */ F(1106.1947f), F(3792.6677f), F(0.5f), F(97.97725f), 0, 0, 0, 0,
    /* 080 */ 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0A0 */ 0, 0, 0, 0, F(47.408344f), F(5.0f), F(2.0f), F(1.0f),
    /* 0C0 */ 0, F(63211.125f), F(1.5f), 0x14, 0, 0xB, 7, 9,
    /* 0E0 */ 1, 2, 0x3F000000, 0x03020100, 0x05050403, 0x09080706, 0x0E0D0B0A, 0x17151310,
    /* 100 */ 0x221F1C1A, 0x2F2B2825, 0x3E3A3632, 0x4F4A4642, 0x625D5853, 0x77716C67, 0x8E88827C, 0xA8A19A94,
    /* 120 */ 0xC4BDB6AF, 0xE2DAD3CC, 0xFFF8F1E9, 1, F(2054.3616f), F(1.5f), 0, 0,
    /* 140 */ 0, 0,
};
constexpr int kDefaultFollowYaw = 7;

const int kStates0[] = {0xB, 0xF, 0xE};
const Setting kSettings0[] = {
    {What::LimitYaw, nullptr, {0.0f, 90.0f, 70.0f, 25.0f, 1.0f}},
    {What::FollowYaw, &kFollowYaw[9], {}},
    {What::TargetLook, &kTargets[16], {}},
    {What::TargetPlace, &kTargets[5], {}},
    {What::LimitPitch, nullptr, {0.0f, 55.0f, 0.0f, 30.0f, 0.0f}},
    {What::PullIn, nullptr, {1.0f}},
    {What::Distance, nullptr, {1896.3339f}},
};
const int kStates1[] = {0x15, 0x16};
const Setting kSettings1[] = {
    {What::LimitYaw, nullptr, {0.0f, 90.0f, 70.0f, 25.0f, 1.0f}},
    {What::FollowYaw, &kFollowYaw[9], {}},
    {What::TargetPlace, &kTargets[4], {}},
    {What::TargetLook, &kTargets[15], {}},
    {What::Distance, nullptr, {1580.2782f}},
    {What::PullIn, nullptr, {1.0f}},
    {What::LimitPitch, nullptr, {0.0f, 55.0f, 0.0f, 30.0f, 0.0f}},
};
const int kStates2[] = {0x25, 0x27, 0x26};
const Setting kSettings2[] = {
    {What::LimitYaw, nullptr, {0.0f, 90.0f, 70.0f, 25.0f, 1.0f}},
    {What::FollowYaw, &kFollowYaw[9], {}},
    {What::TargetPlace, &kTargets[5], {}},
    {What::TargetLook, &kTargets[16], {}},
    {What::Distance, nullptr, {1896.3339f}},
    {What::PullIn, nullptr, {1.0f}},
    {What::LimitPitch, nullptr, {0.0f, 55.0f, 0.0f, 30.0f, 0.0f}},
};
const int kStates3[] = {0x11};
const Setting kSettings3[] = {
    {What::FollowPitch, &kFollowPitch[5], {}},
    {What::PullIn, nullptr, {1.0f}},
    {What::FollowYaw, &kFollowYaw[0], {}},
    {What::LimitPitch, nullptr, {0.0f, 55.0f, 0.0f, 30.0f, 0.0f}},
};
const int kStates4[] = {0x10};
const Setting kSettings4[] = {
    {What::FollowYaw, &kFollowYaw[2], {}},
    {What::FollowPitch, &kFollowPitch[6], {}},
    {What::PullIn, nullptr, {1.0f}},
    {What::TargetLook, &kTargets[10], {}},
};
const int kStates5[] = {9};
const Setting kSettings5[] = {
    {What::FollowYaw, &kFollowYaw[1], {}},
    {What::PullIn, nullptr, {1.0f}},
};
const int kStates6[] = {3};
const Setting kSettings6[] = {
    {What::FollowYaw, &kFollowYaw[3], {}},
    {What::TargetLook, &kTargets[9], {}},
    {What::PullIn, nullptr, {1.0f}},
    {What::KeepInFront, nullptr, {1.0f}},
};
const int kStates7[] = {0xA};
const Setting kSettings7[] = {
    {What::LimitPitch, nullptr, {0.0f, 55.0f, 0.0f, 30.0f, 0.0f}},
    {What::LimitYaw, nullptr, {0.0f, 90.0f, 70.0f, 25.0f, 1.0f}},
    {What::Distance, nullptr, {1896.3339f}},
    {What::TargetLook, &kTargets[3], {}},
    {What::TargetPlace, &kTargets[1], {}},
    {What::PullIn, nullptr, {1.0f}},
    {What::FollowPitch, &kFollowPitch[5], {}},
};
const int kStates8[] = {4};
const Setting kSettings8[] = {
    {What::LimitPitch, nullptr, {0.0f, 55.0f, 20.0f, 200.0f, 0.0f}},
    {What::LimitYaw, nullptr, {0.0f, 90.0f, 70.0f, 25.0f, 1.0f}},
    {What::TargetLook, &kTargets[7], {}},
    {What::TargetPlace, &kTargets[6], {}},
    {What::PullIn, nullptr, {1.0f}},
    {What::FollowYaw, &kFollowYaw[9], {}},
};
const int kStates9[] = {1, 2};
const Setting kSettings9[] = {
    {What::FollowPitch, &kFollowPitch[0], {}},
    {What::TargetLook, &kTargets[3], {}},
    {What::KeepInFront, nullptr, {1.0f}},
    {What::TargetPlace, &kTargets[1], {}},
};
const int kStates10[] = {0x29};
const Setting kSettings10[] = {
    {What::NoLook, nullptr, {}},
};
const int kStates11[] = {0x14};
const Setting kSettings11[] = {
    {What::LimitPitch, nullptr, {-40.0f, 30.0f, 0.0f, 30.0f, 0.0f}},
};
const int kStates12[] = {7};
const Setting kSettings12[] = {
    {What::FollowPitch, &kFollowPitch[2], {}},
    {What::FollowYaw, &kFollowYaw[5], {}},
    {What::TargetLook, &kTargets[14], {}},
    {What::TargetPlace, &kTargets[13], {}},
    {What::PullIn, nullptr, {1.0f}},
};
const int kStates13[] = {0x2E};
const Setting kSettings13[] = {
    {What::TargetPlace, &kTargets[1], {}},
    {What::TargetLook, &kTargets[3], {}},
    {What::TurnPitch, &kTurnPitch[1], {}},
};
const int kStates14[] = {0x2B};
const Setting kSettings14[] = {
    {What::CollisionValue, nullptr, {158.02782f}},
    {What::TurnPitch, &kTurnPitch[0], {}},
};
const int kStates15[] = {0x2F};
const Setting kSettings15[] = {
    {What::PullIn, nullptr, {1.0f}},
    {What::KeepInFront, nullptr, {1.0f}},
    {What::TargetLook, &kTargets[18], {}},
    {What::TargetPlace, &kTargets[17], {}},
    {What::Distance, nullptr, {1580.2782f}},
    {What::FollowYaw, &kFollowYaw[8], {}},
    {What::LimitYaw, nullptr, {0.0f, 90.0f, 70.0f, 25.0f, 1.0f}},
    {What::FollowPitch, &kFollowPitch[3], {}},
};
const int kStates16[] = {0x13};
const Setting kSettings16[] = {
    {What::TargetPlace, &kTargets[12], {}},
    {What::LimitPitch, nullptr, {-5.0f, 80.0f, 0.0f, 30.0f, 0.0f}},
};
const int kStates17[] = {0x2A, 0x39};
const Setting kSettings17[] = {
    {What::TurnYaw, nullptr, {0.0f, 500.0f, 0.25f}},
    {What::TargetLook, &kTargets[16], {}},
    {What::TargetPlace, &kTargets[5], {}},
};
const int kStates18[] = {0x12};
const Setting kSettings18[] = {
    {What::TurnPitch, &kTurnPitch[2], {}},
    {What::FollowPitch, &kFollowPitch[4], {}},
};
const int kStates19[] = {5};
const Setting kSettings19[] = {
    {What::TargetPlace, &kTargets[19], {}},
    {What::Distance, nullptr, {1580.2782f}},
    {What::FollowYaw, &kFollowYaw[6], {}},
    {What::TargetLook, &kTargets[20], {}},
    {What::LimitYaw, nullptr, {0.0f, 70.0f, 180.0f, 30.0f, 1.0f}},
};
const int kStates20[] = {0x17};
const Setting kSettings20[] = {
    {What::Distance, nullptr, {632.11127f}},
    {What::TargetLook, &kTargets[11], {}},
    {What::TargetPlace, &kTargets[8], {}},
};
const int kStates21[] = {0xC, 0xD};
const Setting kSettings21[] = {
    {What::KeepFollowPitch, nullptr, {}},
    {What::KeepLook, nullptr, {}},
    {What::KeepFollowYaw, nullptr, {}},
    {What::KeepDistance, nullptr, {}},
    {What::KeepLimitPitch, nullptr, {}},
    {What::KeepPlace, nullptr, {}},
    {What::KeepLimitYaw, nullptr, {}},
};
const int kStates22[] = {0x33};
const int kStates23[] = {8};
const Setting kSettings23[] = {
    {What::Distance, nullptr, {948.16693f}},
    {What::TargetLook, &kTargets[0], {}},
    {What::TargetPlace, &kTargets[2], {}},
};
const int kStates24[] = {6};
const Setting kSettings24[] = {
    {What::SpecialValue, nullptr, {1.0f}},
    {What::FollowYaw, &kFollowYaw[4], {}},
    {What::FollowPitch, &kFollowPitch[1], {}},
};
const Group kGroups[] = {
    {kStates0, 3, kSettings0, 7},
    {kStates1, 2, kSettings1, 7},
    {kStates2, 3, kSettings2, 7},
    {kStates3, 1, kSettings3, 4},
    {kStates4, 1, kSettings4, 4},
    {kStates5, 1, kSettings5, 2},
    {kStates6, 1, kSettings6, 4},
    {kStates7, 1, kSettings7, 7},
    {kStates8, 1, kSettings8, 6},
    {kStates9, 2, kSettings9, 4},
    {kStates10, 1, kSettings10, 1},
    {kStates11, 1, kSettings11, 1},
    {kStates12, 1, kSettings12, 5},
    {kStates13, 1, kSettings13, 3},
    {kStates14, 1, kSettings14, 2},
    {kStates15, 1, kSettings15, 8},
    {kStates16, 1, kSettings16, 2},
    {kStates17, 2, kSettings17, 3},
    {kStates18, 1, kSettings18, 2},
    {kStates19, 1, kSettings19, 5},
    {kStates20, 1, kSettings20, 3},
    {kStates21, 2, kSettings21, 7},
    {kStates22, 1, nullptr, 0},
    {kStates23, 1, kSettings23, 3},
    {kStates24, 1, kSettings24, 3},
};
