// version.dll for Lara Croft and the Guardian of Light: lcgol.exe imports three functions from version.dll, which Windows
// looks for in the game's folder first (it is no KnownDLL). This one passes all 17 of its functions on to Windows' own
// version.dll (System32; SysWOW64 for this 32-bit process) and loads LCGoLHook.asi from its own folder, on a thread of its
// own (not under the loader lock of the game's start).
#include <windows.h>

namespace {
HMODULE g_self = nullptr;

enum Function {
    kGetFileVersionInfoA, kGetFileVersionInfoByHandle, kGetFileVersionInfoExA, kGetFileVersionInfoExW, kGetFileVersionInfoSizeA,
    kGetFileVersionInfoSizeExA, kGetFileVersionInfoSizeExW, kGetFileVersionInfoSizeW, kGetFileVersionInfoW, kVerFindFileA,
    kVerFindFileW, kVerInstallFileA, kVerInstallFileW, kVerLanguageNameA, kVerLanguageNameW, kVerQueryValueA, kVerQueryValueW,
    kFunctionCount
};
const char* const kNames[kFunctionCount] = {
    "GetFileVersionInfoA", "GetFileVersionInfoByHandle", "GetFileVersionInfoExA", "GetFileVersionInfoExW", "GetFileVersionInfoSizeA",
    "GetFileVersionInfoSizeExA", "GetFileVersionInfoSizeExW", "GetFileVersionInfoSizeW", "GetFileVersionInfoW", "VerFindFileA",
    "VerFindFileW", "VerInstallFileA", "VerInstallFileW", "VerLanguageNameA", "VerLanguageNameW", "VerQueryValueA", "VerQueryValueW"};
}  // namespace

extern "C" FARPROC g_real[kFunctionCount] = {};

// Windows' own functions, found at the first call of any (never from DllMain).
extern "C" void __cdecl LoadReal() {
    wchar_t path[MAX_PATH]{};
    const UINT n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n + 16 >= MAX_PATH) return;
    lstrcatW(path, L"\\version.dll");
    HMODULE real = LoadLibraryW(path);
    if (!real) return;
    // (the last one written first is the one every stub below tests: its own)
    for (int i = 0; i < kFunctionCount; ++i) g_real[i] = GetProcAddress(real, kNames[i]);
}

// Each export jumps to Windows' function with the caller's own arguments on the stack.
#define PROXY(name)                                                 \
    extern "C" __declspec(naked) void Proxy_##name() {              \
        __asm { cmp dword ptr [g_real + 4 * k##name], 0 }           \
        __asm { jne ready }                                         \
        __asm { pushad }                                            \
        __asm { pushfd }                                            \
        __asm { call LoadReal }                                     \
        __asm { popfd }                                             \
        __asm { popad }                                             \
        __asm { ready: }                                            \
        __asm { jmp dword ptr [g_real + 4 * k##name] }              \
    }
PROXY(GetFileVersionInfoA)
PROXY(GetFileVersionInfoByHandle)
PROXY(GetFileVersionInfoExA)
PROXY(GetFileVersionInfoExW)
PROXY(GetFileVersionInfoSizeA)
PROXY(GetFileVersionInfoSizeExA)
PROXY(GetFileVersionInfoSizeExW)
PROXY(GetFileVersionInfoSizeW)
PROXY(GetFileVersionInfoW)
PROXY(VerFindFileA)
PROXY(VerFindFileW)
PROXY(VerInstallFileA)
PROXY(VerInstallFileW)
PROXY(VerLanguageNameA)
PROXY(VerLanguageNameW)
PROXY(VerQueryValueA)
PROXY(VerQueryValueW)

static DWORD WINAPI Boot(void*) {
    wchar_t path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(g_self, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return 0;
    wchar_t* slash = path;
    for (wchar_t* p = path; *p; ++p)
        if (*p == L'\\' || *p == L'/') slash = p + 1;
    *slash = 0;
    if (lstrlenW(path) + 14 >= MAX_PATH) return 0;
    lstrcatW(path, L"LCGoLHook.asi");
    LoadLibraryW(path);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = instance;
        DisableThreadLibraryCalls(instance);
        if (HANDLE thread = CreateThread(nullptr, 0, &Boot, nullptr, 0, nullptr)) CloseHandle(thread);
    }
    return TRUE;
}
