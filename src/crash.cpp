#include "crash.h"

#include "character.h"
#include "engine.h"
#include "features.h"
#include "game.h"
#include "third_person.h"
#include "version.h"

#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>

namespace Crash {
namespace {
LPTOP_LEVEL_EXCEPTION_FILTER g_theirs = nullptr;
std::wstring g_path;
volatile LONG g_written = 0;

// (its own buffer and its own handle: the log's may be in use by the thread that crashed)
char g_text[8192];
int g_length = 0;
void Add(const char* format, ...) {
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(g_text + g_length, sizeof(g_text) - g_length, format, args);
    va_end(args);
    if (n > 0) g_length = g_length + n < int(sizeof(g_text)) ? g_length + n : int(sizeof(g_text)) - 1;
}

// "lcgol.exe 0077BE2B" (as in the notes: it always sits at 0x400000), "LCGoLHook.asi+1A2B0" (as in its .pdb)
void AddPlace(std::uint32_t address) {
    MEMORY_BASIC_INFORMATION info{};
    char path[MAX_PATH]{};
    if (!VirtualQuery(reinterpret_cast<const void*>(std::uintptr_t(address)), &info, sizeof(info)) || info.Type != MEM_IMAGE ||
        !GetModuleFileNameA(static_cast<HMODULE>(info.AllocationBase), path, MAX_PATH)) {
        Add("%08X", address);
        return;
    }
    const char* name = path;
    for (const char* p = path; *p; ++p)
        if (*p == '\\') name = p + 1;
    const auto base = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(info.AllocationBase));
    if (base == Game::kImageBase)
        Add("%s %08X", name, address);
    else
        Add("%s+%X", name, address - base);
}

bool Executable(std::uint32_t address) {
    MEMORY_BASIC_INFORMATION info{};
    return VirtualQuery(reinterpret_cast<const void*>(std::uintptr_t(address)), &info, sizeof(info)) && info.State == MEM_COMMIT &&
           (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) && !(info.Protect & PAGE_GUARD);
}
// A return address: a call ends right before it (its own length and, when it names one, its target must fit).
bool AfterCall(std::uint32_t address) {
    if (address < 0x10000 || !Executable(address - 7) || !Executable(address)) return false;
    std::uint8_t b[7]{};
    for (int i = 0; i < 7; ++i)
        if (!Mem::Read(address - 7 + i, b[i])) return false;
    if (b[2] == 0xE8) {   // call rel32
        std::uint32_t distance = 0;
        if (Mem::Read(address - 4, distance) && Executable(address + distance)) return true;
    }
    for (const int length : {2, 3, 4, 6, 7}) {   // call r/m32
        if (b[7 - length] != 0xFF) continue;
        const int form = b[8 - length], mod = form >> 6, rm = form & 7;
        if ((form & 0x38) != 0x10) continue;
        const int sib = mod != 3 && rm == 4 ? 1 : 0;
        const bool wide = mod == 2 || (mod == 0 && (rm == 5 || (sib && (b[9 - length] & 7) == 5)));
        if (length == 2 + sib + (wide ? 4 : mod == 1 ? 1 : 0)) return true;
    }
    return false;
}
// Two letters of a wide text: an address looks like that only by chance, two in a row do not.
bool Letters(std::uint32_t value) {
    const std::uint32_t low = value & 0xFFFF, high = value >> 16;
    return low >= 0x20 && low < 0x7F && high >= 0x20 && high < 0x7F;
}
bool Text(std::uint32_t at) {
    std::uint32_t before = 0, value = 0, after = 0;
    return Mem::Read(at, value) && Letters(value) &&
           ((Mem::Read(at - 4, before) && Letters(before)) || (Mem::Read(at + 4, after) && Letters(after)));
}

// (guarded: what the features look at may be what is broken)
void AddState() {
    __try {
        Add("on: fly %d, free camera %d, 3rd person %d (in use %d), paused %d, UI hidden %d, infinite health %d, character being changed %d\r\n",
            Features::FlyModeEnabled(), Features::FreeCamera(), ThirdPerson::Enabled(), ThirdPerson::Active(), Features::GamePaused(),
            Features::HudHidden(), Features::InfiniteHealth(), Character::Busy());
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Add("on: could not be read\r\n");
    }
}

void AddCalls(std::uint32_t stack) {
    Add("calls:");
    int calls = 0;
    for (std::uint32_t at = stack & ~3u, end = at + 0x4000; at < end && calls < 40; at += 4) {
        std::uint32_t value = 0;
        if (!Mem::Read(at, value)) break;
        if (!AfterCall(value) || Text(at)) continue;
        Add(calls % 6 ? ", " : "\r\n  ");
        AddPlace(value);
        ++calls;
    }
    Add("\r\n");
}

LONG WINAPI Filter(EXCEPTION_POINTERS* info) {
    if (info && info->ExceptionRecord && info->ContextRecord && InterlockedExchange(&g_written, 1) == 0) {
        const EXCEPTION_RECORD& r = *info->ExceptionRecord;
        const CONTEXT& c = *info->ContextRecord;
        const DWORD thread = GetCurrentThreadId();
        Add("---- the game crashed (LCGoLHook v%s) ----\r\nexception %08lX at ", LCGOLHOOK_VERSION, r.ExceptionCode);
        AddPlace(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(r.ExceptionAddress)));
        if (r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r.NumberParameters >= 2)
            Add(", %s %08X", r.ExceptionInformation[0] == 1 ? "writing" : r.ExceptionInformation[0] == 8 ? "running" : "reading",
                static_cast<std::uint32_t>(r.ExceptionInformation[1]));
        Add(", thread %lu%s\r\n", thread, thread == Engine::FrameThread() ? " (the game's own)" : "");
        Add("eax %08lX ebx %08lX ecx %08lX edx %08lX esi %08lX edi %08lX ebp %08lX esp %08lX eip %08lX\r\n", c.Eax, c.Ebx, c.Ecx, c.Edx, c.Esi, c.Edi,
            c.Ebp, c.Esp, c.Eip);
        AddState();
        AddCalls(c.Esp);
        const HANDLE file = CreateFileW(g_path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(file, g_text, DWORD(g_length), &written, nullptr);
            CloseHandle(file);
        }
    }
    return g_theirs ? g_theirs(info) : EXCEPTION_CONTINUE_SEARCH;
}

void Set() {
    const LPTOP_LEVEL_EXCEPTION_FILTER before = SetUnhandledExceptionFilter(&Filter);
    if (before != &Filter) g_theirs = before;
}
// With the first messages the game fetches, and again with the first frame of its main loop: its start is over by then.
void FirstPump() {
    static bool done = false;
    if (!done) Set();
    done = true;
}
void FirstFrame() {
    static bool done = false;
    if (!done) Set();
    done = true;
}
}  // namespace

void Init() {
    g_path = Game::Folder() + L"\\LCGoLHook.log";
    Engine::AddPumpTick(&FirstPump);
    Engine::AddFrameTick(&FirstFrame);
}
}  // namespace Crash
