// Prints what programs send to the Windows debug output (OutputDebugString),
// with the sending process, until stopped. No debugger is attached.
#include <windows.h>
#include <psapi.h>
#include <stdio.h>

struct Buffer
{
    DWORD process;
    char text[4096 - sizeof(DWORD)];
};

int wmain()
{
    HANDLE ready = CreateEventW(nullptr, FALSE, FALSE, L"DBWIN_BUFFER_READY");
    HANDLE data = CreateEventW(nullptr, FALSE, FALSE, L"DBWIN_DATA_READY");
    HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Buffer),
                                    L"DBWIN_BUFFER");
    Buffer *buffer = map ? static_cast<Buffer *>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0)) : nullptr;
    if (!ready || !data || !buffer)
        return 1;
    for (;;)
    {
        SetEvent(ready);
        if (WaitForSingleObject(data, INFINITE) != WAIT_OBJECT_0)
            return 1;
        wchar_t path[MAX_PATH] = L"?";
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, buffer->process);
        if (process)
        {
            DWORD size = MAX_PATH;
            QueryFullProcessImageNameW(process, 0, path, &size);
            CloseHandle(process);
        }
        const wchar_t *name = wcsrchr(path, L'\\');
        SYSTEMTIME now;
        GetLocalTime(&now);
        printf("%02u:%02u:%02u.%03u %ls(%lu): %.*s", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds,
               name ? name + 1 : path, buffer->process, static_cast<int>(strnlen(buffer->text, sizeof(buffer->text))),
               buffer->text);
        if (!strchr(buffer->text, '\n'))
            printf("\n");
        fflush(stdout);
    }
}
