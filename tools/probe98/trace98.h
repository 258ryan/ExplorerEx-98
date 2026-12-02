// A call recorder for one library. Puts a breakpoint at the start of every
// function listed in trace98.txt (one hexadecimal offset per line) and at each
// place those calls return to, and writes the calls and results to trace.log.
// Included once, by host98.cpp.
#pragma once

namespace Trace
{
const DWORD c_limit = 0x100000;
static BYTE* g_base;
static BYTE g_original[c_limit];
static BYTE g_entry[c_limit];       // a function starts here
// (all three tables are cleared by Stop)
static WORD g_returns[c_limit];     // calls still due to come back here
static BYTE g_armed[c_limit];
static DWORD g_thread;
static HANDLE g_file = INVALID_HANDLE_VALUE;
static volatile bool g_on;
static __declspec(thread) DWORD g_rearm; // offset + 1
static struct { DWORD back, function, stack; } g_calls[512];
static int g_depth;
static int g_lines;

static void Poke(DWORD at, BYTE value)
{
    g_base[at] = value;
    FlushInstructionCache(GetCurrentProcess(), g_base + at, 1);
}

static void Arm(DWORD at)
{
    if (!g_armed[at] && g_base[at] != 0xCC)
    {
        g_original[at] = g_base[at];
        g_armed[at] = 1;
        Poke(at, 0xCC);
    }
}

// Shows an argument, with its text if it points at some
static void Value(char* out, size_t size, DWORD value)
{
    BYTE data[96] = {};
    SIZE_T read = 0;
    char text[48] = {};
    if (value > 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(value), data, sizeof(data) - 2, &read) && read > 4)
    {
        const bool wide = data[1] == 0 && data[3] == 0;
        int n = 0;
        for (int i = 0; n < 46 && i < static_cast<int>(read); i += wide ? 2 : 1)
        {
            if (data[i] < 32 || data[i] > 126 || (wide && data[i + 1]))
                break;
            text[n++] = data[i];
        }
        text[n] = 0;
        if (n < 3)
            text[0] = 0;
    }
    if (text[0])
        sprintf_s(out, size, "%08lX \"%s\"", value, text);
    else
        sprintf_s(out, size, "%08lX", value);
}

static void Line(const char* text)
{
    if (g_lines++ < 40000)
    {
        DWORD written;
        WriteFile(g_file, text, static_cast<DWORD>(strlen(text)), &written, nullptr);
    }
}

static LONG CALLBACK Handler(EXCEPTION_POINTERS* fault)
{
    const DWORD code = fault->ExceptionRecord->ExceptionCode;
    CONTEXT* context = fault->ContextRecord;
    if (code == EXCEPTION_SINGLE_STEP && g_rearm)
    {
        const DWORD at = g_rearm - 1;
        g_rearm = 0;
        if (g_on && (g_entry[at] || g_returns[at]))
            Arm(at);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code != EXCEPTION_BREAKPOINT)
        return EXCEPTION_CONTINUE_SEARCH;
    BYTE* address = static_cast<BYTE*>(fault->ExceptionRecord->ExceptionAddress);
    if (address < g_base || address >= g_base + c_limit)
        return EXCEPTION_CONTINUE_SEARCH;
    const DWORD at = static_cast<DWORD>(address - g_base);
    if (!g_armed[at])
    {
        if (g_original[at] && *address != 0xCC) // another thread took it off first
        {
            context->Eip = reinterpret_cast<DWORD>(address);
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    context->Eip = reinterpret_cast<DWORD>(address);
    g_armed[at] = 0;
    Poke(at, g_original[at]);
    if (g_on && GetCurrentThreadId() == g_thread)
    {
        char line[600];
        // Back from a call: the result is in EAX
        while (g_depth && context->Esp > g_calls[g_depth - 1].stack)
        {
            const auto call = g_calls[--g_depth];
            if (g_returns[call.back])
                --g_returns[call.back];
            if (call.back == at)
            {
                sprintf_s(line, "%*s< %lX = %08lX\r\n", g_depth, "", call.function, context->Eax);
                Line(line);
                break;
            }
        }
        if (g_entry[at])
        {
            DWORD stack[5] = {};
            SIZE_T read = 0;
            ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(context->Esp), stack, sizeof(stack), &read);
            char args[4][64];
            for (int i = 0; i < 4; ++i)
                Value(args[i], sizeof(args[i]), stack[i + 1]);
            sprintf_s(line, "%*s> %lX (%s, %s, %s, %s)\r\n", g_depth, "", at, args[0], args[1], args[2], args[3]);
            Line(line);
            const DWORD back = stack[0] - reinterpret_cast<DWORD>(g_base);
            if (back < c_limit && g_depth < ARRAYSIZE(g_calls))
            {
                g_calls[g_depth++] = { back, at, context->Esp };
                ++g_returns[back];
                if (back != at)
                    Arm(back);
            }
        }
    }
    if (g_on && (g_entry[at] || g_returns[at]))
    {
        g_rearm = at + 1;
        context->EFlags |= 0x100; // stop again after this one instruction
    }
    return EXCEPTION_CONTINUE_EXECUTION;
}

static bool Start(HMODULE module, const wchar_t* folder, const wchar_t* record)
{
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%s\\trace98.txt", folder);
    FILE* list = nullptr;
    if (_wfopen_s(&list, path, L"r") || !list)
        return false;
    swprintf_s(path, L"%s\\%s", folder, record);
    g_file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    g_base = reinterpret_cast<BYTE*>(module);
    g_thread = GetCurrentThreadId();
    // The whole code section becomes writable for as long as the process lives
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(g_base + reinterpret_cast<IMAGE_DOS_HEADER*>(g_base)->e_lfanew);
    auto code = IMAGE_FIRST_SECTION(nt);
    DWORD old;
    VirtualProtect(g_base + code->VirtualAddress, code->Misc.VirtualSize, PAGE_EXECUTE_READWRITE, &old);
    static bool added;
    if (!added)
        AddVectoredExceptionHandler(1, Handler);
    added = true;
    g_on = true;
    g_depth = 0;
    g_lines = 0;
    unsigned at;
    while (fscanf_s(list, "%x", &at) == 1)
    {
        if (at >= code->VirtualAddress && at < code->VirtualAddress + code->Misc.VirtualSize)
        {
            g_entry[at] = 1;
            Arm(at);
        }
    }
    fclose(list);
    return true;
}

static void Stop()
{
    g_on = false;
    for (DWORD at = 0; at < c_limit; ++at)
    {
        if (g_armed[at])
        {
            g_armed[at] = 0;
            Poke(at, g_original[at]);
        }
    }
    CloseHandle(g_file);
    memset(g_entry, 0, sizeof(g_entry));
    memset(g_returns, 0, sizeof(g_returns));
}
}
