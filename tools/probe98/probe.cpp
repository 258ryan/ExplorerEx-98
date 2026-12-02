// Probe98: can this Windows load Windows 98's shell libraries?
// For each library staged beside this program it lists the imports that cannot
// be satisfied, then really loads it in a separate process so a crash is seen.
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>

static FILE* g_report;
static wchar_t g_folder[MAX_PATH];

static void Say(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    if (g_report)
    {
        va_start(args, format);
        vfprintf(g_report, format, args);
        va_end(args);
        fflush(g_report);
    }
}

// Libraries staged beside the program stand in for imports of the same name
static HMODULE Provider(const char* name)
{
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%s\\%hs", g_folder, name);
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
        return LoadLibraryExW(path, nullptr, DONT_RESOLVE_DLL_REFERENCES);
    return LoadLibraryA(name);
}

static void CheckImports(const wchar_t* file)
{
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%s\\%s", g_folder, file);
    HMODULE module = LoadLibraryExW(path, nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!module)
    {
        Say("  cannot even map the file: error %lu\n", GetLastError());
        return;
    }
    BYTE* base = reinterpret_cast<BYTE*>(module);
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    const DWORD table = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    int total = 0, missing = 0;
    for (auto entry = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + table); table && entry->Name; ++entry)
    {
        const char* from = reinterpret_cast<const char*>(base + entry->Name);
        HMODULE provider = Provider(from);
        if (!provider)
        {
            Say("  library not found: %s (error %lu)\n", from, GetLastError());
            ++missing;
            continue;
        }
        const DWORD first = entry->OriginalFirstThunk ? entry->OriginalFirstThunk : entry->FirstThunk;
        for (auto thunk = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + first); thunk->u1.AddressOfData; ++thunk)
        {
            ++total;
            if (IMAGE_SNAP_BY_ORDINAL32(thunk->u1.Ordinal))
            {
                const WORD ordinal = static_cast<WORD>(IMAGE_ORDINAL32(thunk->u1.Ordinal));
                if (!GetProcAddress(provider, MAKEINTRESOURCEA(ordinal)))
                {
                    Say("  missing: %s #%u\n", from, ordinal);
                    ++missing;
                }
            }
            else
            {
                auto name = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + thunk->u1.AddressOfData);
                if (!GetProcAddress(provider, reinterpret_cast<const char*>(name->Name)))
                {
                    Say("  missing: %s %s\n", from, name->Name);
                    ++missing;
                }
            }
        }
    }
    Say("  %d imports, %d unresolved\n", total, missing);
}

static void TryLoad(const wchar_t* file)
{
    wchar_t self[MAX_PATH], command[3 * MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    swprintf_s(command, L"\"%s\" --load \"%s\\%s\"", self, g_folder, file);
    STARTUPINFOW start = { sizeof(start) };
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(nullptr, command, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process))
    {
        Say("  could not start the load test: error %lu\n", GetLastError());
        return;
    }
    DWORD result = 0;
    if (WaitForSingleObject(process.hProcess, 20000) == WAIT_TIMEOUT)
    {
        TerminateProcess(process.hProcess, 0);
        Say("  load: hung for 20 seconds\n");
    }
    else if (GetExitCodeProcess(process.hProcess, &result))
    {
        if (result == 0)
            Say("  load: SUCCEEDED\n");
        else if (result >= 0x80000000)
            Say("  load: crashed, exception 0x%08lX\n", result);
        else
            Say("  load: failed, error %lu\n", result);
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

int wmain(int argc, wchar_t** argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    if (argc == 3 && !wcscmp(argv[1], L"--load"))
        return LoadLibraryExW(argv[2], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH) ? 0 : static_cast<int>(GetLastError());

    GetModuleFileNameW(nullptr, g_folder, MAX_PATH);
    *wcsrchr(g_folder, L'\\') = 0;
    wchar_t report[MAX_PATH];
    swprintf_s(report, L"%s\\probe-report.txt", g_folder);
    _wfopen_s(&g_report, report, L"w");
    wchar_t old[MAX_PATH];
    swprintf_s(old, L"%s\\shim.log", g_folder);
    DeleteFileW(old);

    // Dependencies first. EXPLORER.EXE is only checked, not started.
    const wchar_t* files[] = { L"KRNL98.DLL", L"GDI98.DLL", L"SHLW98.DLL", L"COMC98.DLL", L"SHEL98.DLL", L"SHDV98.DLL", L"BRUI98.DLL", L"EXPL98.EXE" };
    for (const wchar_t* file : files)
    {
        Say("\n== %ls\n", file);
        CheckImports(file);
        if (!wcsstr(file, L".EXE"))
            TryLoad(file);
    }
    // What the 9x stand-ins were asked to do while loading
    wchar_t log[MAX_PATH];
    swprintf_s(log, L"%s\\shim.log", g_folder);
    FILE* notes = nullptr;
    if (!_wfopen_s(&notes, log, L"r") && notes)
    {
        Say("\n== stand-in functions used\n");
        char line[200];
        while (fgets(line, sizeof(line), notes))
            Say("  %s", line);
        fclose(notes);
    }
    Say("\nReport saved as probe-report.txt\n");
    if (g_report)
        fclose(g_report);
    return 0;
}
