// Host98: ask Windows 98's own browser library to open a window, the way 98's
// IEXPLORE.EXE does it: LoadLibrary(shdocvw), then ordinal 101 (path, show).
//
// usage: host98.exe [folder]     everything that happens goes to host98.log
#include <windows.h>
#include <objbase.h>
#include <intrin.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <commctrl.h>
#include <stdarg.h>
#include <stdio.h>

static wchar_t g_folder[MAX_PATH];
static HANDLE g_log = INVALID_HANDLE_VALUE;

static void Log(const char* format, ...)
{
    char text[1024];
    va_list args;
    va_start(args, format);
    int length = _vsnprintf_s(text, sizeof(text) - 2, _TRUNCATE, format, args);
    va_end(args);
    if (length < 0)
        length = static_cast<int>(strlen(text));
    text[length++] = '\r';
    text[length++] = '\n';
    DWORD written;
    SetFilePointer(g_log, 0, nullptr, FILE_END); // two processes share the file
    WriteFile(g_log, text, length, &written, nullptr);
}

// "module+offset" for an address, to find the spot in the file
static void Describe(const void* address, char (&text)[128])
{
    HMODULE module = nullptr;
    char path[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            static_cast<LPCSTR>(address), &module) && GetModuleFileNameA(module, path, MAX_PATH))
    {
        const char* name = strrchr(path, '\\');
        sprintf_s(text, "%s+0x%X", name ? name + 1 : path,
            static_cast<unsigned>(static_cast<const BYTE*>(address) - reinterpret_cast<BYTE*>(module)));
    }
    else
        sprintf_s(text, "%p", address);
}

static void Report(const char* kind, EXCEPTION_POINTERS* fault)
{
    char where[128];
    Describe(fault->ExceptionRecord->ExceptionAddress, where);
    Log("%s: exception 0x%08lX at %s, thread %lu", kind, fault->ExceptionRecord->ExceptionCode, where, GetCurrentThreadId());
    if (fault->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION)
        Log("  %s address 0x%08X", fault->ExceptionRecord->ExceptionInformation[0] == 8 ? "running code at" : fault->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading",
            static_cast<unsigned>(fault->ExceptionRecord->ExceptionInformation[1]));
    // Callers, following the frame pointers
    DWORD* frame = reinterpret_cast<DWORD*>(fault->ContextRecord->Ebp);
    for (int depth = 0; depth < 16; ++depth)
    {
        DWORD next = 0, back = 0;
        SIZE_T read = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), frame, &next, 4, &read) || !ReadProcessMemory(GetCurrentProcess(), frame + 1, &back, 4, &read) || !back)
            break;
        Describe(reinterpret_cast<void*>(back), where);
        Log("  from %s", where);
        if (next <= reinterpret_cast<DWORD>(frame))
            break;
        frame = reinterpret_cast<DWORD*>(next);
    }
}

// Faults the 98 code may catch itself are noted too, the first few of them
static LONG CALLBACK FirstChance(EXCEPTION_POINTERS* fault)
{
    static LONG count;
    const DWORD code = fault->ExceptionRecord->ExceptionCode;
    if ((code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_ILLEGAL_INSTRUCTION || code == EXCEPTION_PRIV_INSTRUCTION)
        && InterlockedIncrement(&count) <= 12)
        Report("fault", fault);
    return EXCEPTION_CONTINUE_SEARCH;
}

static LONG WINAPI Fatal(EXCEPTION_POINTERS* fault)
{
    Report("CRASH", fault);
    return EXCEPTION_EXECUTE_HANDLER;
}

// ---- What the 98 libraries ask Windows for ----------------------------------

static bool Room()
{
    static LONG lines;
    return InterlockedIncrement(&lines) <= 1500;
}

#define CALLER char who[128]; Describe(_ReturnAddress(), who)

// True the first time something is seen, so repeats do not fill the log
static bool First(const void* data, size_t size, const void* more)
{
    static DWORD seen[4096];
    static LONG count;
    DWORD hash = 2166136261u ^ reinterpret_cast<DWORD>(more);
    for (size_t i = 0; i < size; ++i)
        hash = (hash ^ static_cast<const BYTE*>(data)[i]) * 16777619u;
    for (LONG i = 0; i < count && i < ARRAYSIZE(seen); ++i)
        if (seen[i] == hash)
            return false;
    const LONG at = InterlockedIncrement(&count) - 1;
    if (at < ARRAYSIZE(seen))
        seen[at] = hash;
    return true;
}

// Requests for Windows' own copy of a library are answered with the 98 one.
// windows.storage is where Windows 10 now keeps classes shell32 used to have.
static const char* Redirect(const char* name, char (&path)[MAX_PATH])
{
    if (!name)
        return name;
    const char* file = strrchr(name, '\\');
    file = file ? file + 1 : name;
    static const struct { const char* windows; const char* ours; } table[] =
    {
        { "shell32", "SHEL98.DLL" }, { "shlwapi", "SHLW98.DLL" }, { "comctl32", "COMC98.DLL" },
        { "shdocvw", "SHDV98.DLL" }, { "browseui", "BRUI98.DLL" }, { "shdoc401", "SHDOC401.DLL" }, { "windows.storage", "SHEL98.DLL" },
    };
    for (const auto& entry : table)
    {
        const size_t length = strlen(entry.windows);
        if (!_strnicmp(file, entry.windows, length) && (!file[length] || !_stricmp(file + length, ".dll")))
        {
            sprintf_s(path, "%ls\\%s", g_folder, entry.ours);
            return path;
        }
    }
    return name;
}

static const char* Narrow(const wchar_t* name, char (&text)[MAX_PATH])
{
    if (!name)
        return nullptr;
    text[0] = 0;
    WideCharToMultiByte(CP_ACP, 0, name, -1, text, sizeof(text) - 1, nullptr, nullptr);
    return text;
}

static HMODULE WINAPI HookGetModuleHandleA(LPCSTR name)
{
    char path[MAX_PATH];
    return GetModuleHandleA(Redirect(name, path));
}

static HMODULE WINAPI HookGetModuleHandleW(LPCWSTR name)
{
    char text[MAX_PATH], path[MAX_PATH];
    const char* wanted = Narrow(name, text);
    const char* used = Redirect(wanted, path);
    return used == wanted ? GetModuleHandleW(name) : GetModuleHandleA(used);
}

static void NoteLibrary(const char* name, HMODULE module, DWORD error, const char* who)
{
    if (First(name, strlen(name), module) && Room())
        Log("LoadLibrary %s -> %p (error %lu) from %s", name, module, module ? 0 : error, who);
}

static HMODULE WINAPI HookLoadLibraryA(LPCSTR name)
{
    CALLER;
    char path[MAX_PATH];
    HMODULE module = LoadLibraryA(Redirect(name, path));
    const DWORD error = GetLastError();
    NoteLibrary(name ? name : "(null)", module, error, who);
    SetLastError(error);
    return module;
}

static HMODULE WINAPI HookLoadLibraryExA(LPCSTR name, HANDLE file, DWORD flags)
{
    CALLER;
    char path[MAX_PATH];
    HMODULE module = LoadLibraryExA(Redirect(name, path), file, flags);
    const DWORD error = GetLastError();
    NoteLibrary(name ? name : "(null)", module, error, who);
    SetLastError(error);
    return module;
}

static HMODULE WINAPI HookLoadLibraryW(LPCWSTR name)
{
    CALLER;
    char text[MAX_PATH], path[MAX_PATH];
    const char* wanted = Narrow(name, text);
    const char* used = Redirect(wanted, path);
    HMODULE module = used == wanted ? LoadLibraryW(name) : LoadLibraryA(used);
    const DWORD error = GetLastError();
    NoteLibrary(wanted ? wanted : "(null)", module, error, who);
    SetLastError(error);
    return module;
}

static HMODULE WINAPI HookLoadLibraryExW(LPCWSTR name, HANDLE file, DWORD flags)
{
    CALLER;
    char text[MAX_PATH], path[MAX_PATH];
    const char* wanted = Narrow(name, text);
    const char* used = Redirect(wanted, path);
    HMODULE module = used == wanted ? LoadLibraryExW(name, file, flags) : LoadLibraryExA(used, file, flags);
    const DWORD error = GetLastError();
    NoteLibrary(wanted ? wanted : "(null)", module, error, who);
    SetLastError(error);
    return module;
}

typedef HRESULT(WINAPI* ClassObjectProc)(REFCLSID, REFIID, void**);
static const wchar_t* const c_classLibraries[] = { L"SHEL98.DLL", L"SHDV98.DLL", L"BRUI98.DLL", L"SHDOC401.DLL" };
static ClassObjectProc g_classObject[4];

template <int Library>
static HRESULT WINAPI HookClassObject(REFCLSID clsid, REFIID iid, void** object)
{
    HRESULT result = g_classObject[Library](clsid, iid, object);
    // Windows 10's registry may name another library than 98 kept the class in
    for (const wchar_t* other : c_classLibraries)
    {
        if (result != CLASS_E_CLASSNOTAVAILABLE)
            break;
        HMODULE library = GetModuleHandleW(other);
        auto get = library ? reinterpret_cast<ClassObjectProc>(GetProcAddress(library, "DllGetClassObject")) : nullptr;
        const HRESULT second = get ? get(clsid, iid, object) : result;
        if (SUCCEEDED(second))
        {
            result = second;
            if (First(&clsid, sizeof(clsid), other) && Room())
                Log("  that class came from %ls", other);
        }
    }
    if (First(&clsid, sizeof(clsid), reinterpret_cast<void*>(result + Library)) && Room())
    {
        wchar_t id[40];
        StringFromGUID2(clsid, id, 40);
        Log("%ls DllGetClassObject %ls -> 0x%08lX", c_classLibraries[Library], id, result);
    }
    return result;
}

static FARPROC WINAPI HookGetProcAddress(HMODULE module, LPCSTR name)
{
    CALLER;
    FARPROC result = GetProcAddress(module, name);
    const DWORD error = GetLastError();
    if (result && !IS_INTRESOURCE(name) && !strcmp(name, "DllGetClassObject"))
    {
        static const FARPROC hooks[] = { reinterpret_cast<FARPROC>(HookClassObject<0>),
            reinterpret_cast<FARPROC>(HookClassObject<1>), reinterpret_cast<FARPROC>(HookClassObject<2>),
            reinterpret_cast<FARPROC>(HookClassObject<3>) };
        for (int i = 0; i < 4; ++i)
        {
            if (module == GetModuleHandleW(c_classLibraries[i]))
            {
                g_classObject[i] = reinterpret_cast<ClassObjectProc>(result);
                SetLastError(error);
                return hooks[i];
            }
        }
    }
    if (!result && Room())
    {
        char from[128];
        Describe(module, from);
        if (IS_INTRESOURCE(name))
            Log("GetProcAddress %s #%u MISSING, from %s", from, LOWORD(name), who);
        else
            Log("GetProcAddress %s %s MISSING, from %s", from, name, who);
    }
    SetLastError(error);
    return result;
}

static HRESULT WINAPI HookCoCreateInstance(REFCLSID clsid, IUnknown* outer, DWORD context, REFIID iid, void** object)
{
    CALLER;
    const HRESULT result = CoCreateInstance(clsid, outer, context, iid, object);
    if (First(&clsid, sizeof(clsid), reinterpret_cast<void*>(result)) && Room())
    {
        wchar_t id[40], wanted[40];
        StringFromGUID2(clsid, id, 40);
        StringFromGUID2(iid, wanted, 40);
        Log("CoCreateInstance %ls as %ls -> 0x%08lX from %s", id, wanted, result, who);
    }
    return result;
}

// Windows 98 had no permissions, so its code asks to write machine-wide keys it
// only means to read. When Windows refuses, hand back a read-only key.
static LSTATUS ReadOnly(HKEY key, LPCSTR path, REGSAM access, PHKEY result, LSTATUS status, const char* who)
{
    if (status == ERROR_ACCESS_DENIED)
    {
        status = RegOpenKeyExA(key, path, 0, KEY_READ | (access & (KEY_WOW64_32KEY | KEY_WOW64_64KEY)), result);
        if (path && First(path, strlen(path), result) && Room())
            Log("read-only instead for %p \"%s\" -> %ld from %s", key, path, status, who);
    }
    else if (status && path && First(path, strlen(path), key) && Room())
        Log("RegOpenKey %p \"%s\" -> %ld from %s", key, path, status, who);
    return status;
}

static LSTATUS WINAPI HookRegOpenKeyExA(HKEY key, LPCSTR path, DWORD options, REGSAM access, PHKEY result)
{
    CALLER;
    return ReadOnly(key, path, access, result, RegOpenKeyExA(key, path, options, access, result), who);
}

static LSTATUS WINAPI HookRegOpenKeyA(HKEY key, LPCSTR path, PHKEY result)
{
    CALLER;
    return ReadOnly(key, path, 0, result, RegOpenKeyA(key, path, result), who);
}

static LSTATUS WINAPI HookRegCreateKeyA(HKEY key, LPCSTR path, PHKEY result)
{
    CALLER;
    return ReadOnly(key, path, 0, result, RegCreateKeyA(key, path, result), who);
}

static LSTATUS WINAPI HookRegCreateKeyExA(HKEY key, LPCSTR path, DWORD reserved, LPSTR type, DWORD options, REGSAM access,
    LPSECURITY_ATTRIBUTES security, PHKEY result, LPDWORD disposition)
{
    CALLER;
    const LSTATUS status = RegCreateKeyExA(key, path, reserved, type, options, access, security, result, disposition);
    if (status == ERROR_ACCESS_DENIED && disposition)
        *disposition = REG_OPENED_EXISTING_KEY;
    return ReadOnly(key, path, access, result, status, who);
}

static DWORD WINAPI HookGetFileAttributesA(LPCSTR path)
{
    CALLER;
    const DWORD result = GetFileAttributesA(path);
    const DWORD error = GetLastError();
    if (path && First(path, strlen(path), reinterpret_cast<void*>(result)) && Room())
        Log("GetFileAttributes \"%s\" -> 0x%lX (error %lu) from %s", path, result, result == INVALID_FILE_ATTRIBUTES ? error : 0, who);
    SetLastError(error);
    return result;
}

static HANDLE WINAPI HookFindFirstFileA(LPCSTR path, LPWIN32_FIND_DATAA data)
{
    CALLER;
    HANDLE result = FindFirstFileA(path, data);
    const DWORD error = GetLastError();
    if (path && First(path, strlen(path), who) && Room())
        Log("FindFirstFile \"%s\" -> %s (error %lu) from %s", path, result == INVALID_HANDLE_VALUE ? "failed" : "ok",
            result == INVALID_HANDLE_VALUE ? error : 0, who);
    SetLastError(error);
    return result;
}

// Points one import of a library somewhere else, returning what was there
static void* Repoint(HMODULE module, const char* wanted, void* replacement)
{
    BYTE* base = reinterpret_cast<BYTE*>(module);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const DWORD table = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    for (auto entry = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + table); table && entry->Name; ++entry)
    {
        auto names = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + entry->OriginalFirstThunk);
        auto slots = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + entry->FirstThunk);
        for (; entry->OriginalFirstThunk && names->u1.AddressOfData; ++names, ++slots)
        {
            DWORD old;
            if (IMAGE_SNAP_BY_ORDINAL32(names->u1.Ordinal)
                || strcmp(reinterpret_cast<const char*>(base + names->u1.AddressOfData + 2), wanted)
                || !VirtualProtect(&slots->u1.Function, 4, PAGE_EXECUTE_READWRITE, &old))
                continue;
            void* was = reinterpret_cast<void*>(slots->u1.Function);
            slots->u1.Function = reinterpret_cast<DWORD>(replacement);
            VirtualProtect(&slots->u1.Function, 4, old, &old);
            return was;
        }
    }
    return nullptr;
}

// 98 keeps icons in 16 colours unless "Show icons using all possible colors" is
// on. Report it as on, without writing to the registry.
static bool HighColour(LPCSTR name, LPDWORD type, LPBYTE data, LPDWORD size)
{
    if (!name || _stricmp(name, "Shell Icon BPP") || !size)
        return false;
    if (type)
        *type = REG_SZ;
    if (data && *size >= 3)
        memcpy(data, "16", 3);
    *size = 3;
    return true;
}

static LSTATUS WINAPI HookRegQueryValueExA(HKEY key, LPCSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data, LPDWORD size)
{
    if (HighColour(name, type, data, size))
        return ERROR_SUCCESS;
    return RegQueryValueExA(key, name, reserved, type, data, size);
}

// The same through shlwapi, which 98's shell32 may use for it
typedef LSTATUS(WINAPI* QueryValue)(HKEY, LPCSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);
static QueryValue g_shellQuery;

static LSTATUS WINAPI HookSHQueryValueExA(HKEY key, LPCSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data, LPDWORD size)
{
    if (HighColour(name, type, data, size))
        return ERROR_SUCCESS;
    return g_shellQuery(key, name, reserved, type, data, size);
}

static HWND WINAPI HookCreateWindowExA(DWORD ex, LPCSTR type, LPCSTR title, DWORD style, int x, int y, int w, int h,
    HWND parent, HMENU menu, HINSTANCE instance, LPVOID data)
{
    CALLER;
    HWND window = CreateWindowExA(ex, type, title, style, x, y, w, h, parent, menu, instance, data);
    const DWORD error = GetLastError();
    if (Room())
        Log("CreateWindow %s -> %p (error %lu) from %s", IS_INTRESOURCE(type) ? "(atom)" : type, window, window ? 0 : error, who);
    SetLastError(error);
    return window;
}

static HWND WINAPI HookCreateWindowExW(DWORD ex, LPCWSTR type, LPCWSTR title, DWORD style, int x, int y, int w, int h,
    HWND parent, HMENU menu, HINSTANCE instance, LPVOID data)
{
    CALLER;
    HWND window = CreateWindowExW(ex, type, title, style, x, y, w, h, parent, menu, instance, data);
    const DWORD error = GetLastError();
    if (Room())
        Log("CreateWindow %ls -> %p (error %lu) from %s", IS_INTRESOURCE(type) ? L"(atom)" : type, window, window ? 0 : error, who);
    SetLastError(error);
    return window;
}

static int WINAPI HookMessageBoxA(HWND owner, LPCSTR text, LPCSTR title, UINT type)
{
    CALLER;
    Log("MessageBox \"%s\" / \"%s\" from %s", title ? title : "", text ? text : "", who);
    return MessageBoxA(owner, text, title, type);
}

static void WINAPI HookExitProcess(UINT code)
{
    CALLER;
    Log("ExitProcess(%u) from %s", code, who);
    ExitProcess(code);
}

static BOOL WINAPI HookTerminateProcess(HANDLE process, UINT code)
{
    CALLER;
    Log("TerminateProcess(%p, %u) from %s", process, code, who);
    return TerminateProcess(process, code);
}

static HANDLE WINAPI HookCreateThread(LPSECURITY_ATTRIBUTES security, SIZE_T stack, LPTHREAD_START_ROUTINE start,
    LPVOID argument, DWORD flags, LPDWORD id)
{
    CALLER;
    DWORD own = 0;
    HANDLE thread = CreateThread(security, stack, start, argument, flags, &own);
    const DWORD error = GetLastError();
    char what[128];
    Describe(reinterpret_cast<void*>(start), what);
    if (Room())
        Log("CreateThread %s -> thread %lu from %s", what, own, who);
    if (id)
        *id = own;
    SetLastError(error);
    return thread;
}

// Points a library's imports at the functions above
static void Watch(HMODULE module)
{
    struct Hook { const char* name; void* replacement; };
    static const Hook hooks[] =
    {
        { "LoadLibraryA", HookLoadLibraryA }, { "LoadLibraryExA", HookLoadLibraryExA }, { "LoadLibraryW", HookLoadLibraryW },
        { "LoadLibraryExW", HookLoadLibraryExW }, { "GetModuleHandleA", HookGetModuleHandleA }, { "GetModuleHandleW", HookGetModuleHandleW },
        { "GetProcAddress", HookGetProcAddress }, { "CoCreateInstance", HookCoCreateInstance },
        { "CreateWindowExA", HookCreateWindowExA }, { "CreateWindowExW", HookCreateWindowExW },
        { "MessageBoxA", HookMessageBoxA }, { "ExitProcess", HookExitProcess }, { "TerminateProcess", HookTerminateProcess },
        { "CreateThread", HookCreateThread }, { "RegOpenKeyExA", HookRegOpenKeyExA }, { "RegOpenKeyA", HookRegOpenKeyA },
        { "GetFileAttributesA", HookGetFileAttributesA }, { "FindFirstFileA", HookFindFirstFileA },
        { "RegCreateKeyA", HookRegCreateKeyA }, { "RegCreateKeyExA", HookRegCreateKeyExA },
    };
    BYTE* base = reinterpret_cast<BYTE*>(module);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const DWORD table = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!table)
        return;
    for (auto entry = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + table); entry->Name; ++entry)
    {
        if (!entry->OriginalFirstThunk)
            continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + entry->OriginalFirstThunk);
        auto slots = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + entry->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots)
        {
            if (IMAGE_SNAP_BY_ORDINAL32(names->u1.Ordinal))
                continue;
            const char* name = reinterpret_cast<const char*>(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name);
            for (const Hook& hook : hooks)
            {
                DWORD old;
                if (!strcmp(name, hook.name) && VirtualProtect(&slots->u1.Function, 4, PAGE_READWRITE, &old))
                {
                    slots->u1.Function = reinterpret_cast<DWORD>(hook.replacement);
                    VirtualProtect(&slots->u1.Function, 4, old, &old);
                }
            }
        }
    }
}

// ---- Where every thread is, when nothing has finished after a while ---------

static BOOL CALLBACK ListWindow(HWND window, LPARAM depth)
{
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process != GetCurrentProcessId())
        return TRUE;
    char type[128] = {}, title[128] = {};
    RECT area = {};
    GetClassNameA(window, type, sizeof(type));
    DWORD_PTR ignored;
    SendMessageTimeoutA(window, WM_GETTEXT, sizeof(title), reinterpret_cast<LPARAM>(title), SMTO_ABORTIFHUNG, 200, &ignored);
    GetWindowRect(window, &area);
    Log("%*swindow %p %s \"%s\" %s %ld,%ld %ldx%ld", static_cast<int>(depth) * 2 + 2, "", window, type, title,
        IsWindowVisible(window) ? "visible" : "hidden", area.left, area.top, area.right - area.left, area.bottom - area.top);
    if (!depth)
        EnumChildWindows(window, ListWindow, 1);
    return TRUE;
}

static void Snapshot()
{
    Log("---- state ----");
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 entry = { sizeof(entry) };
    for (BOOL more = Thread32First(list, &entry); more; more = Thread32Next(list, &entry))
    {
        if (entry.th32OwnerProcessID != GetCurrentProcessId() || entry.th32ThreadID == GetCurrentThreadId())
            continue;
        HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, entry.th32ThreadID);
        if (!thread)
            continue;
        // Collect first and describe after resuming, which needs locks the thread may hold
        DWORD found[200];
        int count = 0;
        if (SuspendThread(thread) != static_cast<DWORD>(-1))
        {
            CONTEXT context = {};
            context.ContextFlags = CONTEXT_CONTROL;
            if (GetThreadContext(thread, &context))
            {
                found[count++] = context.Eip;
                for (DWORD at = context.Esp; count < ARRAYSIZE(found) && at < context.Esp + 0x6000; at += 4)
                {
                    DWORD value = 0;
                    SIZE_T read = 0;
                    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), &value, 4, &read))
                        break;
                    MEMORY_BASIC_INFORMATION region;
                    if (value > 0x10000 && VirtualQuery(reinterpret_cast<void*>(value), &region, sizeof(region))
                        && region.Type == MEM_IMAGE && (region.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
                        found[count++] = value;
                }
            }
            ResumeThread(thread);
        }
        CloseHandle(thread);
        Log("thread %lu", entry.th32ThreadID);
        for (int i = 0, shown = 0; i < count && shown < 12; ++i, ++shown)
        {
            char where[128];
            Describe(reinterpret_cast<void*>(found[i]), where);
            Log("  %s", where);
        }
    }
    CloseHandle(list);
    EnumWindows(ListWindow, 0);
    for (HWND window = nullptr; (window = FindWindowExW(HWND_MESSAGE, window, nullptr, nullptr)) != nullptr;)
        ListWindow(window, 1);
}

static BOOL CALLBACK FindFileList(HWND window, LPARAM found)
{
    char type[64] = {};
    GetClassNameA(window, type, sizeof(type));
    HWND parent = GetParent(window);
    char above[64] = {};
    GetClassNameA(parent, above, sizeof(above));
    if (!_stricmp(type, "SysListView32") && !_stricmp(above, "SHELLDLL_DefView"))
    {
        *reinterpret_cast<HWND*>(found) = window;
        return FALSE;
    }
    EnumChildWindows(window, FindFileList, found);
    return TRUE;
}

static BOOL CALLBACK FindList(HWND window, LPARAM found)
{
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process == GetCurrentProcessId())
        EnumChildWindows(window, FindFileList, found);
    return !*reinterpret_cast<HWND*>(found);
}

// With HOST98_OPEN set to an item number, presses Enter on that item
static void OpenItemForTesting()
{
    char which[16] = {};
    if (!GetEnvironmentVariableA("HOST98_OPEN", which, sizeof(which)))
        return;
    HWND list = nullptr;
    EnumWindows(FindList, reinterpret_cast<LPARAM>(&list));
    if (!list)
    {
        Log("test: no file list found");
        return;
    }
    LVITEMA item = {};
    item.stateMask = item.state = LVIS_SELECTED | LVIS_FOCUSED;
    SendMessageA(list, LVM_SETITEMSTATE, atoi(which), reinterpret_cast<LPARAM>(&item));
    Log("test: opening item %s", which);
    PostMessageA(list, WM_KEYDOWN, VK_RETURN, 0x001C0001);
    PostMessageA(list, WM_KEYUP, VK_RETURN, 0xC01C0001);
}

static DWORD WINAPI Watchdog(void*)
{
    Sleep(8000);
    OpenItemForTesting();
    Sleep(60000);
    Snapshot();
    return 0;
}

typedef HRESULT(WINAPI* GetClassObject)(REFCLSID, REFIID, void**);

static CLSID g_done[2048];
static int g_doneCount;

// Makes COM in this process create the class from the 98 library, not Windows'
static bool Offer(GetClassObject get, REFCLSID clsid)
{
    for (int i = 0; i < g_doneCount; ++i)
        if (g_done[i] == clsid)
            return false;
    IUnknown* factory = nullptr;
    if (FAILED(get(clsid, IID_IClassFactory, reinterpret_cast<void**>(&factory))) || !factory)
        return false;
    DWORD cookie;
    const bool ok = SUCCEEDED(CoRegisterClassObject(clsid, factory, CLSCTX_INPROC_SERVER, REGCLS_MULTIPLEUSE, &cookie));
    factory->Release();
    if (ok && g_doneCount < ARRAYSIZE(g_done))
        g_done[g_doneCount++] = clsid;
    return ok;
}

// Class ids come from the library's own setup text and from this PC's registry
static void RegisterClasses(HMODULE module, const char* name)
{
    auto get = reinterpret_cast<GetClassObject>(GetProcAddress(module, "DllGetClassObject"));
    if (!get)
        return;
    int count = 0;
    auto base = reinterpret_cast<const BYTE*>(module);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const DWORD size = nt->OptionalHeader.SizeOfImage;
    MEMORY_BASIC_INFORMATION region;
    for (const BYTE* at = base; at < base + size && VirtualQuery(at, &region, sizeof(region)); at = static_cast<const BYTE*>(region.BaseAddress) + region.RegionSize)
    {
        if (region.State != MEM_COMMIT || (region.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
            continue;
        const char* p = static_cast<const char*>(region.BaseAddress);
        const char* end = p + region.RegionSize - 38;
        for (; p < end; ++p)
        {
            if (p[0] != '{' || p[37] != '}' || p[9] != '-')
                continue;
            wchar_t text[39] = {};
            for (int i = 0; i < 38; ++i)
                text[i] = static_cast<unsigned char>(p[i]);
            CLSID clsid;
            if (SUCCEEDED(CLSIDFromString(text, &clsid)) && Offer(get, clsid))
                ++count;
        }
    }
    HKEY classes;
    if (!RegOpenKeyExW(HKEY_CLASSES_ROOT, L"CLSID", 0, KEY_READ, &classes))
    {
        wchar_t key[64];
        for (DWORD i = 0; ; ++i)
        {
            DWORD length = ARRAYSIZE(key);
            const LSTATUS status = RegEnumKeyExW(classes, i, key, &length, nullptr, nullptr, nullptr, nullptr);
            if (status == ERROR_NO_MORE_ITEMS)
                break;
            CLSID clsid;
            if (!status && SUCCEEDED(CLSIDFromString(key, &clsid)) && Offer(get, clsid))
                ++count;
        }
        RegCloseKey(classes);
    }
    Log("%s: %d classes offered to COM", name, count);
}

// While building the desktop folder, 98 adds the "All Users" desktop as a
// second source and gives up entirely if that fails, which it does on Windows 10.
// A policy lets 98 skip it: this makes the skip unconditional. A stopgap, until
// the reason it fails is known. The place belongs to shell32.dll 4.72.3812.600.
static void SkipSharedDesktop(HMODULE shell)
{
    BYTE* jump = reinterpret_cast<BYTE*>(shell) + 0xCD8C;
    DWORD old;
    if (jump[0] != 0x75 || !VirtualProtect(jump, 1, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("shared desktop: not the expected build, left alone");
        return;
    }
    jump[0] = 0xEB;
    VirtualProtect(jump, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), jump, 1);
    Log("shared desktop: skipped");
}

#include "trace98.h"

// Every call 98's shell32 makes into its 16-bit half goes through one pointer,
// which Windows 9x filled in and nothing does here, so the first such call runs
// data as code. Answer instead. CL holds the function's number. Only number 11,
// asked before starting anything, must say yes: it appears to be the 9x check
// for free resources. The others report failure.
static int __cdecl SixteenBitAnswer(int number)
{
    const int answer = number == 11 ? 1 : 0;
    if (First(&number, sizeof(number), SixteenBitAnswer) && Room())
        Log("16-bit shell function %d called, answering %d", number, answer);
    return answer;
}

static __declspec(naked) void SixteenBit()
{
    __asm
    {
        push ecx
        push edx
        movzx eax, cl
        push eax
        call SixteenBitAnswer
        add esp, 4
        pop edx
        pop ecx
        ret
    }
}

static void Catch16Bit(HMODULE shell)
{
    void** slot = reinterpret_cast<void**>(reinterpret_cast<BYTE*>(shell) + 0x1D044);
    DWORD old;
    if (*slot != reinterpret_cast<BYTE*>(shell) + 0x87518 || !VirtualProtect(slot, 4, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("16-bit calls: not the expected build, left alone");
        return;
    }
    *slot = reinterpret_cast<void*>(SixteenBit);
    VirtualProtect(slot, 4, old, &old);
    Log("16-bit calls: caught");
}

// Double-clicking a folder. 98 hands this to Explorer through registry commands
// that Windows 10 no longer has in that form. Do what Explorer would: have this
// window's browser go to the folder. Anything else is left to 98.
typedef void(__fastcall* OpenSelected)(BYTE*, void*, BYTE*);
static OpenSelected g_openSelected; // the original, reached past the patched bytes

static bool BrowseToSelection(BYTE* view)
{
    HWND list = *reinterpret_cast<HWND*>(view + 0xB0);
    if (!IsWindow(list) || SendMessageA(list, LVM_GETSELECTEDCOUNT, 0, 0) != 1)
        return false;
    LVITEMA item = {};
    item.mask = LVIF_PARAM;
    item.iItem = static_cast<int>(SendMessageA(list, LVM_GETNEXTITEM, static_cast<WPARAM>(-1), LVNI_SELECTED));
    if (item.iItem < 0 || !SendMessageA(list, LVM_GETITEMA, 0, reinterpret_cast<LPARAM>(&item)))
        return false;
    // The item's identifier: a folder, a drive, or one of the desktop's own places
    auto id = reinterpret_cast<const BYTE*>(item.lParam);
    BYTE start[3] = {};
    SIZE_T read = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), id, start, 3, &read) || read != 3)
        return false;
    const BYTE kind = start[2];
    if (!((kind & 0x70) == 0x20 || (kind & 0x37) == 0x31 || (kind & 0x37) == 0x35 || kind == 0x1F))
        return false;
    // The frame window hands out its browser on this message, as Explorer's does
    auto browser = reinterpret_cast<IShellBrowser*>(SendMessageA(GetAncestor(list, GA_ROOT), WM_USER + 7, 0, 0));
    if (!browser)
        return false;
    const HRESULT result = browser->BrowseObject(reinterpret_cast<LPCITEMIDLIST>(id), SBSP_SAMEBROWSER | SBSP_RELATIVE);
    Log("browsing to a folder (kind 0x%02X) -> 0x%08lX", kind, result);
    return SUCCEEDED(result);
}

static void __fastcall HookOpenSelected(BYTE* view, void* unused, BYTE* how)
{
    if (!(how[0x2C] & 1) && BrowseToSelection(view)) // bit 0 asks for properties
        return;
    g_openSelected(view, unused, how);
}

static void BrowseFolders(HMODULE shell)
{
    BYTE* entry = reinterpret_cast<BYTE*>(shell) + 0x6990D;
    const DWORD whole = 6; // push ebp; mov ebp,esp; sub esp,0x4c
    BYTE* copy = static_cast<BYTE*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    DWORD old;
    if (entry[0] != 0x55 || entry[3] != 0x83 || !copy || !VirtualProtect(entry, whole, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("folder opening: not the expected build, left alone");
        return;
    }
    memcpy(copy, entry, whole);
    copy[whole] = 0xE9;
    *reinterpret_cast<LONG*>(copy + whole + 1) = static_cast<LONG>((entry + whole) - (copy + whole + 5));
    g_openSelected = reinterpret_cast<OpenSelected>(copy);
    entry[0] = 0xE9;
    *reinterpret_cast<LONG*>(entry + 1) = static_cast<LONG>(reinterpret_cast<BYTE*>(HookOpenSelected) - (entry + 5));
    entry[5] = 0x90;
    VirtualProtect(entry, whole, old, &old);
    FlushInstructionCache(GetCurrentProcess(), entry, whole);
    Log("folder opening: browses in the same window");
}

// 98 packs a folder's icon number into the same value as its feature flags. When
// the icon cannot be had the lookup returns -1, which then reads as "every flag
// set" and turns drives into web documents. Answering 0, the first icon, avoids
// that. The place belongs to shell32.dll 4.72.3812.600.
typedef int(WINAPI* IconIndex)(const char*, int, UINT);
static IconIndex g_iconIndex; // the original, reached past the patched bytes

// Windows 10 moved the icons out of its shell32.dll and imageres.dll, and 98
// reads icon files itself, so it finds none there. Ask 98's own shell32 instead:
// its numbers are the same for shell32, and imageres ids are matched to the
// nearest 98 picture.
static const char* Icons98(const char* file, int& index)
{
    static char ours[MAX_PATH];
    if (!ours[0])
        sprintf_s(ours, "%ls\\SHEL98.DLL", g_folder);
    if (!file)
        return file;
    const char* name = strrchr(file, '\\');
    name = name ? name + 1 : file;
    if (!_stricmp(name, "shell32.dll"))
        return ours;
    if (_stricmp(name, "imageres.dll"))
        return file;
    static const struct { int windows, win98; } table[] =
    {
        { -27, 8 }, { -30, 8 }, { -31, 8 }, { -32, 8 }, { -36, 8 }, { -35, 7 }, { -23, 6 }, { -25, 17 }, { -26, 9 },
        { -29, 9 }, { -109, 15 }, { -54, 32 }, { -55, 31 }, { -2, 0 }, { -11, 2 }, { -15, 2 }, { -102, 3 }, { -6, 4 },
    };
    int result = 3; // a closed folder, which most of the rest are
    for (const auto& entry : table)
    {
        if (entry.windows == index)
            result = entry.win98;
    }
    index = result;
    return ours;
}

static int WINAPI SafeIconIndex(const char* file, int index, UINT flags)
{
    int wanted = index;
    const char* source = Icons98(file, wanted);
    int result = g_iconIndex(source, wanted, flags);
    if (result != -1)
        return result;
    if (First(&index, sizeof(index), file) && Room())
        Log("no icon for %s #%d, answering 0", file ? file : "?", index);
    return 0;
}

static void GuardIconIndex(HMODULE shell)
{
    BYTE* entry = reinterpret_cast<BYTE*>(shell) + 0x8E6B;
    const DWORD whole = 10; // push ebp (1); mov ebp,esp (2); cmp [initialised],0 (7)
    BYTE* copy = static_cast<BYTE*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    DWORD old;
    if (entry[0] != 0x55 || entry[3] != 0x83 || !copy || !VirtualProtect(entry, whole, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("icon lookup: not the expected build, left alone");
        return;
    }
    memcpy(copy, entry, whole);
    copy[whole] = 0xE9;
    *reinterpret_cast<LONG*>(copy + whole + 1) = static_cast<LONG>((entry + whole) - (copy + whole + 5));
    g_iconIndex = reinterpret_cast<IconIndex>(copy);
    entry[0] = 0xE9;
    *reinterpret_cast<LONG*>(entry + 1) = static_cast<LONG>(reinterpret_cast<BYTE*>(SafeIconIndex) - (entry + 5));
    VirtualProtect(entry, whole, old, &old);
    FlushInstructionCache(GetCurrentProcess(), entry, whole);
    Log("icon lookup: guarded");
}

// How many pixels of a 32-bit picture differ from the colour it was filled with
static int Painted(const DWORD* pixels, int count, DWORD fill)
{
    int changed = 0;
    for (int i = 0; i < count; ++i)
        changed += (pixels[i] & 0xFFFFFF) != fill;
    return changed;
}

// Are the pictures stored in the list, and does drawing them leave anything?
static void CheckList(const char* what, void* list, int picture)
{
    HMODULE controls = GetModuleHandleW(L"COMC98.DLL");
    typedef BOOL(WINAPI* Draw)(void*, int, HDC, int, int, UINT);
    typedef BOOL(WINAPI* Info)(void*, int, IMAGEINFO*);
    typedef HICON(WINAPI* GetIcon)(void*, int, UINT);
    auto draw = reinterpret_cast<Draw>(GetProcAddress(controls, "ImageList_Draw"));
    auto info = reinterpret_cast<Info>(GetProcAddress(controls, "ImageList_GetImageInfo"));
    auto icon = reinterpret_cast<GetIcon>(GetProcAddress(controls, "ImageList_GetIcon"));
    if (!list || !draw || !info || !icon)
    {
        Log("%s: no list", what);
        return;
    }
    BITMAPINFO shape = {};
    shape.bmiHeader.biSize = sizeof(shape.bmiHeader);
    shape.bmiHeader.biWidth = 32;
    shape.bmiHeader.biHeight = -32;
    shape.bmiHeader.biPlanes = 1;
    shape.bmiHeader.biBitCount = 32;
    DWORD* pixels = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP canvas = CreateDIBSection(dc, &shape, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
    HGDIOBJ before = SelectObject(dc, canvas);
    const DWORD fill = 0x123456;

    IMAGEINFO stored = {};
    int inside = -1;
    BITMAP source = {};
    if (info(list, picture, &stored))
    {
        GetObjectA(stored.hbmImage, sizeof(source), &source);
        const int width = stored.rcImage.right - stored.rcImage.left, height = stored.rcImage.bottom - stored.rcImage.top;
        // Read the stored picture straight from the list's own bitmap
        DWORD copy[32 * 32] = {};
        HDC screen = GetDC(nullptr);
        BITMAPINFO whole = shape;
        whole.bmiHeader.biWidth = source.bmWidth;
        whole.bmiHeader.biHeight = -source.bmHeight;
        DWORD* all = static_cast<DWORD*>(calloc(static_cast<size_t>(source.bmWidth) * source.bmHeight, 4));
        if (all && GetDIBits(screen, stored.hbmImage, 0, source.bmHeight, all, &whole, DIB_RGB_COLORS))
        {
            for (int y = 0; y < height && y < 32; ++y)
                for (int x = 0; x < width && x < 32; ++x)
                    copy[y * 32 + x] = all[(stored.rcImage.top + y) * source.bmWidth + stored.rcImage.left + x];
            inside = Painted(copy, 32 * 32, 0);
        }
        free(all);
        ReleaseDC(nullptr, screen);
    }
    for (int i = 0; i < 32 * 32; ++i)
        pixels[i] = fill;
    SetLastError(0);
    const BOOL drawn = draw(list, picture, dc, 0, 0, ILD_NORMAL);
    const DWORD error = GetLastError();
    GdiFlush();
    const int after = Painted(pixels, 32 * 32, fill);
    // The same picture taken out as an icon and drawn by Windows itself
    for (int i = 0; i < 32 * 32; ++i)
        pixels[i] = fill;
    HICON taken = icon(list, picture, ILD_NORMAL);
    if (taken)
        DrawIconEx(dc, 0, 0, taken, 0, 0, 0, nullptr, DI_NORMAL);
    GdiFlush();
    Log("%s #%d: stored %d lit pixels (list bitmap %ldx%ld %d bit); draw -> %d painted %d, error %lu; as icon %p painted %d",
        what, picture, inside, source.bmWidth, source.bmHeight, source.bmBitsPixel, drawn, after, error, taken,
        Painted(pixels, 32 * 32, fill));
    if (taken)
        DestroyIcon(taken);
    SelectObject(dc, before);
    DeleteObject(canvas);
    DeleteDC(dc);
}

// Is the icon lookup repaired, and can 98's comctl32 build the toolbar's
// picture list from 98's browseui?
static void TestPictures(HMODULE shell)
{
    auto lookup = reinterpret_cast<IconIndex>(reinterpret_cast<BYTE*>(shell) + 0x8E6B);
    Log("icons: folder %d, drive %d", lookup("shell32.dll", 3, 0), lookup("shell32.dll", 8, 0));
    HMODULE controls = GetModuleHandleW(L"COMC98.DLL");
    HMODULE browser = GetModuleHandleW(L"BRUI98.DLL");
    typedef void*(WINAPI* LoadList)(HINSTANCE, LPCSTR, int, int, COLORREF, UINT, UINT);
    typedef int(WINAPI* Count)(void*);
    auto load = reinterpret_cast<LoadList>(GetProcAddress(controls, "ImageList_LoadImageA"));
    auto count = reinterpret_cast<Count>(GetProcAddress(controls, "ImageList_GetImageCount"));
    static const UINT kinds[] = { 0, LR_CREATEDIBSECTION };
    for (UINT kind : kinds)
    {
        SetLastError(0);
        void* list = load ? load(browser, MAKEINTRESOURCEA(276), 20, 0, RGB(255, 0, 255), IMAGE_BITMAP, kind) : nullptr;
        Log("toolbar list (flags 0x%X) -> %p, %d pictures, error %lu", kind, list, list && count ? count(list) : -1, GetLastError());
    }
    void* large = nullptr;
    void* little = nullptr;
    typedef BOOL(WINAPI* ImageLists)(void**, void**);
    auto lists = reinterpret_cast<ImageLists>(GetProcAddress(shell, MAKEINTRESOURCEA(71)));
    if (lists)
        lists(&large, &little);
    CheckList("shell large icons", large, 3);
    CheckList("shell small icons", little, 3);
    CheckList("toolbar", load ? load(browser, MAKEINTRESOURCEA(276), 20, 0, RGB(255, 0, 255), IMAGE_BITMAP, 0) : nullptr, 0);
    SetLastError(0);
    HANDLE bitmap = LoadImageA(browser, MAKEINTRESOURCEA(276), IMAGE_BITMAP, 0, 0, 0);
    BITMAP shape = {};
    if (bitmap)
        GetObjectA(bitmap, sizeof(shape), &shape);
    Log("toolbar bitmap -> %p %ldx%ld %d bits, error %lu; screen %d bits", bitmap, shape.bmWidth, shape.bmHeight,
        shape.bmBitsPixel, GetLastError(), GetDeviceCaps(GetDC(nullptr), BITSPIXEL));
}

// Asks 98's shell32 for the things a folder window needs, one at a time
static void TestShell()
{
    HMODULE shell = GetModuleHandleW(L"SHEL98.DLL");
    typedef HRESULT(WINAPI* GetDesktop)(IShellFolder**);
    auto get = reinterpret_cast<GetDesktop>(GetProcAddress(shell, "SHGetDesktopFolder"));
    IShellFolder* desktop = nullptr;
    HRESULT result = get(&desktop);
    // The desktop object's parts, at their places in this build of shell32
    const DWORD* parts = reinterpret_cast<DWORD*>(reinterpret_cast<BYTE*>(shell) + 0x87030);
    Log("SHGetDesktopFolder -> 0x%08lX %p (own folder %08lX, shared folder %08lX, merged %08lX)",
        result, desktop, parts[2], parts[4], parts[3]);
    typedef BOOL(WINAPI* SpecialPath)(HWND, LPSTR, int, BOOL);
    auto folder = reinterpret_cast<SpecialPath>(GetProcAddress(shell, "SHGetSpecialFolderPathA"));
    static const int wanted[] = { CSIDL_DESKTOPDIRECTORY, CSIDL_COMMON_DESKTOPDIRECTORY };
    for (int id : wanted)
    {
        char where[MAX_PATH] = {};
        const BOOL ok = folder && folder(nullptr, where, id, FALSE);
        Log("special folder 0x%02X -> %d \"%s\"", id, ok, where);
    }
    typedef void*(WINAPI* Clone)(const void*);
    auto clone = reinterpret_cast<Clone>(GetProcAddress(shell, MAKEINTRESOURCEA(18)));
    const WORD empty = 0;
    Log("ILClone -> %p", clone(&empty));
    if (!desktop)
        return;
    // Each step on the way to the folder 98 could not set up
    char shared[MAX_PATH] = {};
    DWORD size = sizeof(shared);
    RegGetValueA(HKEY_LOCAL_MACHINE, "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\User Shell Folders",
        "Common Desktop", RRF_RT_REG_SZ, nullptr, shared, &size);
    wchar_t sharedWide[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, shared, -1, sharedWide, MAX_PATH - 1);
    const wchar_t* paths[] = { L"C:\\", L"C:\\Users", L"C:\\Users\\Public", sharedWide };
    for (const wchar_t* each : paths)
    {
        wchar_t path[MAX_PATH];
        wcscpy_s(path, each);
        LPITEMIDLIST pidl = nullptr;
        const bool record = false;
        result = desktop->ParseDisplayName(nullptr, nullptr, path, nullptr, &pidl, nullptr);
        if (record)
        {
            Trace::Stop();
            Log("calls made reading C:\\Users written to trace.log");
        }
        Log("ParseDisplayName \"%ls\" -> 0x%08lX %p", path, result, pidl);
    }
    IEnumIDList* items = nullptr;
    result = desktop->EnumObjects(nullptr, SHCONTF_FOLDERS, &items);
    Log("EnumObjects desktop -> 0x%08lX %p", result, items);
    if (items)
        items->Release();
    desktop->Release();
}

// Notes from the 9x stand-ins, each name once
static void CopyShimLog()
{
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%s\\shim.log", g_folder);
    FILE* notes = nullptr;
    if (_wfopen_s(&notes, path, L"r") || !notes)
        return;
    char names[64][64] = {};
    int counts[64] = {}, used = 0;
    char line[64];
    while (fgets(line, sizeof(line), notes))
    {
        line[strcspn(line, "\r\n")] = 0;
        int i = 0;
        while (i < used && strcmp(names[i], line))
            ++i;
        if (i == used && used < 64)
            strcpy_s(names[used++], line);
        if (i < 64)
            ++counts[i];
    }
    fclose(notes);
    Log("---- stand-in functions used ----");
    for (int i = 0; i < used; ++i)
        Log("  %s x%d", names[i], counts[i]);
}

// Runs the test in a second process, so that however it ends is recorded
static int Supervise(const wchar_t* log)
{
    wchar_t command[2 * MAX_PATH];
    swprintf_s(command, L"%s --child", GetCommandLineW());
    STARTUPINFOW start = { sizeof(start) };
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(nullptr, command, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process))
    {
        Log("could not start the test process: error %lu", GetLastError());
        return 1;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(process.hProcess, &code);
    Log("the test process ended with code %lu (0x%08lX)", code, code);
    CopyShimLog();
    return 0;
}

// 98's shell32 opens its Explorer keys once, as it starts, asking to write.
// Without administrator rights the machine-wide one is refused and it carries on
// with no key at all, so open what is missing read-only. The places belong to
// this build, shell32.dll 4.72.3812.600.
static void RepairShellKeys(HMODULE shell)
{
    static const struct { DWORD at; HKEY root; const char* name; } keys[] =
    {
        { 0x871A4, HKEY_LOCAL_MACHINE, "HKLM" }, { 0x871A8, HKEY_CURRENT_USER, "HKCU" },
    };
    for (const auto& key : keys)
    {
        HKEY* slot = reinterpret_cast<HKEY*>(reinterpret_cast<BYTE*>(shell) + key.at);
        const HKEY had = *slot;
        LSTATUS status = 0;
        if (!had)
            status = RegOpenKeyExA(key.root, "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer", 0, KEY_READ, slot);
        Log("shell32 %s Explorer key: had %p, now %p (%ld)", key.name, had, *slot, status);
    }
}

// Windows' comctl32 and 98's use the same window class names, and whichever
// registers first wins. 98's code would then hand its own picture lists to
// Windows' toolbars and lists, which cannot read them. Clear Windows' classes
// out and let 98's comctl32 register its own.
static const wchar_t* const c_controls[] = { L"ToolbarWindow32", L"ReBarWindow32", L"SysListView32", L"SysTreeView32",
    L"SysHeader32", L"msctls_statusbar32", L"msctls_progress32", L"ComboBoxEx32", L"tooltips_class32", L"SysTabControl32",
    L"msctls_updown32", L"msctls_trackbar32", L"SysAnimate32", L"msctls_hotkey32", L"SysPager", L"NativeFontCtl" };

// 98's comctl32 skips a class that seems to exist, so while it sets up, say none does
static BOOL WINAPI NoSuchClass(HINSTANCE, LPCSTR, LPWNDCLASSA)
{
    SetLastError(ERROR_CLASS_DOES_NOT_EXIST);
    return FALSE;
}

static ATOM WINAPI RegisterOverWindows(const WNDCLASSA* type)
{
    ATOM atom = RegisterClassA(type);
    if (!atom && GetLastError() == ERROR_CLASS_ALREADY_EXISTS)
    {
        WNDCLASSEXA existing = { sizeof(existing) };
        if (GetClassInfoExA(nullptr, type->lpszClassName, &existing))
            UnregisterClassA(type->lpszClassName, existing.hInstance);
        atom = RegisterClassA(type);
    }
    if (!atom && Room())
        Log("  98 could not register %s: error %lu", IS_INTRESOURCE(type->lpszClassName) ? "(atom)" : type->lpszClassName, GetLastError());
    return atom;
}

static void ListControls(const char* when)
{
    for (const wchar_t* name : c_controls)
    {
        WNDCLASSEXW info = { sizeof(info) };
        char where[128] = "not registered";
        if (GetClassInfoExW(nullptr, name, &info))
            Describe(reinterpret_cast<void*>(info.lpfnWndProc), where);
        Log("  %s %ls: %s", when, name, where);
    }
}

static void TakeControls()
{
    ListControls("before");
    for (const wchar_t* name : c_controls)
    {
        WNDCLASSEXW info = { sizeof(info) };
        if (GetClassInfoExW(nullptr, name, &info) && !UnregisterClassW(name, info.hInstance))
            Log("  could not remove %ls: error %lu", name, GetLastError());
    }
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%s\\COMC98.DLL", g_folder);
    HMODULE controls = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!controls)
    {
        Log("COMC98.DLL did not load: error %lu", GetLastError());
        return;
    }
    void* lookup = Repoint(controls, "GetClassInfoA", NoSuchClass);
    void* registration = Repoint(controls, "RegisterClassA", RegisterOverWindows);
    if (auto basic = reinterpret_cast<void(WINAPI*)()>(GetProcAddress(controls, "InitCommonControls")))
        basic();
    if (auto extended = reinterpret_cast<BOOL(WINAPI*)(const void*)>(GetProcAddress(controls, "InitCommonControlsEx")))
    {
        const DWORD all[2] = { sizeof(all), 0x3FFF };
        extended(all);
    }
    Repoint(controls, "GetClassInfoA", lookup);
    Repoint(controls, "RegisterClassA", registration);
    ListControls("after");
}

// The registry entries by which 98's setup switched the web view on, taken from
// shdoc401.dll's own setup text. Classes and file types go under the current
// user; the menu entry is machine-wide and needs administrator rights.
// "--webview off" removes everything this adds.
#define WEB_VIEW L"{5984FFE0-28D4-11CF-AE66-08002B2E1262}"
static const wchar_t c_menuKey[] = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\ExtShellViews\\" WEB_VIEW;

static LSTATUS Put(HKEY root, const wchar_t* key, const wchar_t* name, const wchar_t* value)
{
    HKEY opened;
    LSTATUS status = RegCreateKeyExW(root, key, 0, nullptr, 0, KEY_SET_VALUE | KEY_WOW64_32KEY, nullptr, &opened, nullptr);
    if (status)
        return status;
    status = RegSetValueExW(opened, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value),
        static_cast<DWORD>((wcslen(value) + 1) * sizeof(wchar_t)));
    RegCloseKey(opened);
    return status;
}

static int WebView(bool on)
{
    static const struct { const wchar_t* key; const wchar_t* file; } views[] =
    {
        { L"Software\\Classes\\Directory", L"folder.htt" },
        { L"Software\\Classes\\CLSID\\{20D04FE0-3AEA-1069-A2D8-08002B30309D}", L"mycomp.htt" },
        { L"Software\\Classes\\CLSID\\{21EC2020-3AEA-1069-A2DD-08002B30309D}", L"controlp.htt" },
        { L"Software\\Classes\\CLSID\\{2227A280-3AEA-1069-A2DE-08002B30309D}", L"printers.htt" },
    };
    static const wchar_t* const classes[] =
    {
        L"{62112AA1-EBE4-11CF-A5FB-0020AFE7292D}", L"{9BA05971-F6A8-11CF-A442-00A0C90A8F39}",
        L"{1820FED0-473E-11D0-A96C-00C04FD705A2}", L"{733AC4CB-F1A4-11D0-B951-00A0C90312E1}",
    };
    static const wchar_t filter[] = L"Software\\Classes\\PROTOCOLS\\Filter\\text/webviewhtml";
    wchar_t key[512], value[2 * MAX_PATH];
    LSTATUS machine = 0, user = 0;
    if (on)
    {
        machine = Put(HKEY_LOCAL_MACHINE, c_menuKey, L"MenuName", L"as &Web Page");
        if (!machine)
        {
            Put(HKEY_LOCAL_MACHINE, c_menuKey, L"HelpText", L"Displays items in Web View");
            Put(HKEY_LOCAL_MACHINE, c_menuKey, L"TooltipText", L"Web");
        }
        for (const auto& view : views)
        {
            swprintf_s(key, L"%s\\shellex\\ExtShellFolderViews\\" WEB_VIEW, view.key);
            swprintf_s(value, L"file://%s\\Web\\%s", g_folder, view.file);
            user |= Put(HKEY_CURRENT_USER, key, L"PersistMoniker", value);
        }
        swprintf_s(value, L"%s\\SHDOC401.DLL", g_folder);
        for (const wchar_t* each : classes)
        {
            swprintf_s(key, L"Software\\Classes\\CLSID\\%s\\InProcServer32", each);
            user |= Put(HKEY_CURRENT_USER, key, nullptr, value);
            user |= Put(HKEY_CURRENT_USER, key, L"ThreadingModel", L"Apartment");
        }
        user |= Put(HKEY_CURRENT_USER, filter, L"CLSID", classes[3]);
    }
    else
    {
        machine = RegDeleteKeyExW(HKEY_LOCAL_MACHINE, c_menuKey, KEY_WOW64_32KEY, 0);
        for (const auto& view : views)
        {
            swprintf_s(key, L"%s\\shellex\\ExtShellFolderViews", view.key);
            HKEY parent;
            if (!RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_ALL_ACCESS | KEY_WOW64_32KEY, &parent))
            {
                RegDeleteTreeW(parent, WEB_VIEW);
                RegCloseKey(parent);
            }
        }
        HKEY parent;
        if (!RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\CLSID", 0, KEY_ALL_ACCESS | KEY_WOW64_32KEY, &parent))
        {
            for (const wchar_t* each : classes)
                RegDeleteTreeW(parent, each);
            RegCloseKey(parent);
        }
        RegDeleteTreeW(HKEY_CURRENT_USER, filter);
    }
    wchar_t message[300];
    swprintf_s(message, L"Web view %s.\n\nMenu entry (needs administrator): %s\nOther entries: %s", on ? L"on" : L"off",
        machine ? L"FAILED" : L"done", user ? L"FAILED" : L"done");
    MessageBoxW(nullptr, message, L"Host98", MB_OK);
    return machine || user ? 1 : 0;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR arguments, int)
{
    if (!strncmp(arguments, "--webview", 9))
    {
        GetModuleFileNameW(nullptr, g_folder, MAX_PATH);
        *wcsrchr(g_folder, L'\\') = 0;
        return WebView(!strstr(arguments, "off"));
    }
    char* child = strstr(arguments, "--child");
    if (child)
    {
        while (child > arguments && child[-1] == ' ')
            --child;
        *child = 0;
    }
    SetErrorMode(SEM_FAILCRITICALERRORS);
    // 98 builds small pieces of code in ordinary memory (window procedures in
    // its web view among them). The program is linked as unaware of Data
    // Execution Prevention, which lets that run; ask as well, and record it.
    SetProcessDEPPolicy(0);
    {
        DWORD policy = 0;
        BOOL permanent = FALSE;
        if (GetProcessDEPPolicy(GetCurrentProcess(), &policy, &permanent))
            Log("data execution prevention: %s%s", policy ? "ON" : "off", permanent ? " (fixed)" : "");
    }
    GetModuleFileNameW(nullptr, g_folder, MAX_PATH);
    *wcsrchr(g_folder, L'\\') = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%s\\host98.log", g_folder);
    g_log = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        wcsstr(GetCommandLineW(), L"--child") ? OPEN_ALWAYS : CREATE_ALWAYS, 0, nullptr);
    if (!wcsstr(GetCommandLineW(), L"--child"))
        return Supervise(path);
    swprintf_s(path, L"%s\\shim.log", g_folder);
    DeleteFileW(path);
    AddVectoredExceptionHandler(1, FirstChance);
    SetUnhandledExceptionFilter(Fatal);
    SetCurrentDirectoryW(g_folder);

    Log("OleInitialize: 0x%08lX", OleInitialize(nullptr));
    TakeControls();
    // shell32 first: the others use its classes
    const wchar_t* libraries[] = { L"SHEL98.DLL", L"SHDV98.DLL", L"BRUI98.DLL", L"SHDOC401.DLL" };
    HMODULE browser = nullptr;
    for (const wchar_t* library : libraries)
    {
        swprintf_s(path, L"%s\\%s", g_folder, library);
        HMODULE module = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!module)
        {
            Log("%ls did not load: error %lu", library, GetLastError());
            return 1;
        }
        if (!wcscmp(library, L"SHEL98.DLL"))
        {
            RepairShellKeys(module);
            SkipSharedDesktop(module);
            Repoint(module, "RegQueryValueExA", HookRegQueryValueExA);
            g_shellQuery = reinterpret_cast<QueryValue>(Repoint(module, "SHQueryValueExA", HookSHQueryValueExA));
            if (!g_shellQuery)
                g_shellQuery = reinterpret_cast<QueryValue>(GetProcAddress(GetModuleHandleW(L"SHLW98.DLL"), "SHQueryValueExA"));
            GuardIconIndex(module);
            Catch16Bit(module);
            BrowseFolders(module);
        }
        char name[32];
        sprintf_s(name, "%ls", library);
        RegisterClasses(module, name);
        if (!wcscmp(library, L"SHDV98.DLL"))
            browser = module;
    }

    const wchar_t* watched[] = { L"SHLW98.DLL", L"COMC98.DLL", L"SHEL98.DLL", L"SHDV98.DLL", L"BRUI98.DLL", L"SHDOC401.DLL" };
    for (const wchar_t* library : watched)
    {
        if (HMODULE module = GetModuleHandleW(library))
            Watch(module);
    }
    TestPictures(GetModuleHandleW(L"SHEL98.DLL"));
    TestShell();
    CloseHandle(CreateThread(nullptr, 0, Watchdog, nullptr, 0, nullptr));

    typedef int(WINAPI* WinMain98)(LPSTR, int);
    auto start = reinterpret_cast<WinMain98>(GetProcAddress(browser, MAKEINTRESOURCEA(101)));
    if (!start)
    {
        Log("ordinal 101 is missing");
        return 1;
    }
    static char target[MAX_PATH];
    strcpy_s(target, *arguments ? arguments : "C:\\");
    Log("calling 98's window starter with \"%s\"", target);
    const int result = start(target, SW_SHOWNORMAL);
    Log("it returned %d", result);
    return result;
}
