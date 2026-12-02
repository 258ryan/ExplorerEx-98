// Stand-ins for the Windows 9x functions the 98 shell libraries ask for.
// Nearly all serve calls into 16-bit code, which 64-bit Windows cannot run, so
// they only let the libraries load. Each use is noted in shim.log.
#pragma once
#include <windows.h>

static void __stdcall Note(const char* name)
{
    const DWORD error = GetLastError();
    char path[MAX_PATH];
    DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    while (length && path[length - 1] != '\\')
        --length;
    lstrcpynA(path + length, "shim.log", MAX_PATH - length);
    HANDLE file = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE)
    {
        DWORD written;
        WriteFile(file, name, lstrlenA(name), &written, nullptr);
        WriteFile(file, "\r\n", 2, &written, nullptr);
        CloseHandle(file);
    }
    SetLastError(error);
}

#define SHIM(result, name) extern "C" result __stdcall Shim_##name

#define STUB_ThunkConnect32 SHIM(BOOL, ThunkConnect32)(void*, const char*, const char*, const char*, HINSTANCE, DWORD) { Note("ThunkConnect32"); return TRUE; }
// 9x also used this to set up a section for the first time
#define STUB_ReinitializeCriticalSection SHIM(void, ReinitializeCriticalSection)(CRITICAL_SECTION* section) { Note("ReinitializeCriticalSection"); if (!section->DebugInfo && !section->LockCount && !section->OwningThread) InitializeCriticalSection(section); }
#define STUB_UninitializeCriticalSection SHIM(void, UninitializeCriticalSection)(CRITICAL_SECTION*) { Note("UninitializeCriticalSection"); }
#define STUB_ConvertToGlobalHandle SHIM(HANDLE, ConvertToGlobalHandle)(HANDLE handle) { Note("ConvertToGlobalHandle"); return handle; }
#define STUB_MapLS SHIM(DWORD, MapLS)(void*) { Note("MapLS"); return 0; }
#define STUB_UnMapLS SHIM(void, UnMapLS)(DWORD) { Note("UnMapLS"); }
#define STUB_MapSLFix SHIM(void*, MapSLFix)(DWORD) { Note("MapSLFix"); return nullptr; }
#define STUB_UnMapSLFixArray SHIM(void, UnMapSLFixArray)(DWORD, DWORD*) { Note("UnMapSLFixArray"); }
#define STUB_SetObjectOwner SHIM(void, SetObjectOwner)(HGDIOBJ, HANDLE) { }

// KERNEL32's unnamed 9x exports, meanings inferred from how they are called
#define STUB_Ord18 SHIM(DWORD, Ord18)(DWORD, DWORD) { Note("#18 GetProcessDword"); return 0; }
#define STUB_Ord35 SHIM(DWORD, Ord35)(const char*) { Note("#35 LoadLibrary16"); return 2; }
#define STUB_Ord36 SHIM(void, Ord36)(DWORD) { Note("#36 FreeLibrary16"); }
#define STUB_Ord37 SHIM(void*, Ord37)(DWORD, const char*) { Note("#37 GetProcAddress16"); return nullptr; }
#define STUB_Ord91 SHIM(void, Ord91)(void*) { Note("#91"); }
#define STUB_Ord99 SHIM(DWORD, Ord99)(DWORD) { Note("#99"); return 0; }
#define STUB_Ord100 SHIM(DWORD, Ord100)(HANDLE handle, DWORD time, BOOL alertable) { Note("#100 wait"); return WaitForSingleObjectEx(handle, time, alertable); }

// These pass values in registers and take nothing on the stack
#define REGISTER_STUB(name) \
    static const char note_##name[] = #name; \
    extern "C" __declspec(naked) void Shim_##name() { \
        __asm { pushad } __asm { pushfd } \
        __asm { push offset note_##name } __asm { call Note } \
        __asm { popfd } __asm { popad } __asm { ret } }

// A real jump into 16-bit code cannot be continued: stop with a known code
#define TRAP_STUB(name) \
    static void __cdecl Trap_##name() { Note(#name " (16-bit call, stopping)"); ExitProcess(9816); } \
    extern "C" __declspec(naked) void Shim_##name() { \
        __asm { and esp, 0FFFFFFF0h } \
        __asm { call Trap_##name } }
