#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
static void show(const char* what, IShellFolder* f) {
    void** v = *(void***)f;
    printf("%-10s object %p  Parse %p  Enum %p  Bind %p\n", what, f, v[3], v[4], v[5]);
}
static HMODULE g_shell;
static bool ours(const char* n) { return n && (strstr(n, "shell32") || strstr(n, "SHELL32") || strstr(n, "storage")); }
static HMODULE WINAPI LL(LPCSTR n) { return ours(n) ? LoadLibraryA("SHEL98.DLL") : LoadLibraryA(n); }
static HMODULE WINAPI LLX(LPCSTR n, HANDLE f, DWORD fl) { return ours(n) ? LoadLibraryA("SHEL98.DLL") : LoadLibraryExA(n, f, fl); }
static void watch(HMODULE m) {
    BYTE* b = (BYTE*)m; auto nt = (IMAGE_NT_HEADERS32*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    for (auto e = (IMAGE_IMPORT_DESCRIPTOR*)(b + nt->OptionalHeader.DataDirectory[1].VirtualAddress); e->Name; ++e) {
        auto n = (IMAGE_THUNK_DATA32*)(b + e->OriginalFirstThunk); auto t = (IMAGE_THUNK_DATA32*)(b + e->FirstThunk);
        for (; n->u1.AddressOfData; ++n, ++t) {
            if (n->u1.Ordinal >> 31) continue;
            const char* name = (const char*)(b + n->u1.AddressOfData + 2); DWORD old; void* r = 0;
            if (!strcmp(name, "LoadLibraryA")) r = (void*)LL; if (!strcmp(name, "LoadLibraryExA")) r = (void*)LLX;
            if (r) { VirtualProtect(t, 4, PAGE_EXECUTE_READWRITE, &old); t->u1.Function = (DWORD)r; }
        }
    }
}
int main() {
    setvbuf(stdout, 0, _IONBF, 0); OleInitialize(0);
    HMODULE m = LoadLibraryExW(L"SHEL98.DLL", 0, LOAD_WITH_ALTERED_SEARCH_PATH);
    g_shell = m; watch(m);
    BYTE* j = (BYTE*)m + 0xCD8C; DWORD old; VirtualProtect(j, 1, PAGE_EXECUTE_READWRITE, &old); *j = 0xEB;
    IShellFolder* desk = 0;
    ((HRESULT(WINAPI*)(IShellFolder**))GetProcAddress(m, "SHGetDesktopFolder"))(&desk);
    show("desktop", desk);
    wchar_t path[] = L"C:\\"; LPITEMIDLIST id = 0;
    HRESULT p = desk->ParseDisplayName(0, 0, path, 0, &id, 0); printf("parse %08lx %p\n", p, id); if (!id) return 1;
    USHORT first = *(USHORT*)id;
    printf("pidl: item sizes %u, %u\n", first, *(USHORT*)((BYTE*)id + first));
    BYTE one[512] = {0}; memcpy(one, id, first);
    IShellFolder *mine = 0, *drive = 0;
    for (int i = 0; i < first + 8; ++i) printf("%02x ", ((BYTE*)id)[i]); puts("");
    HRESULT h = desk->BindToObject((LPCITEMIDLIST)one, 0, IID_IShellFolder, (void**)&mine); printf("bind computer %08lx\n", h);
    if (!mine) return 1;
    show("computer", mine);
    HRESULT r = mine->BindToObject((LPCITEMIDLIST)((BYTE*)id + first), 0, IID_IShellFolder, (void**)&drive);
    printf("bind drive %08lx\n", r);
    if (drive) show("drive", drive);
    // the folder object the registry wrapper passes My Computer's parsing to
    void* inner = ((void**)mine)[2];
    printf("computer words:"); for (int i = 0; i < 6; ++i) printf(" %p", ((void**)mine)[i]); puts("");
    for (int i = 1; i < 6; ++i) { void* q = ((void**)mine)[i]; if (!IsBadReadPtr(q, 4)) { void** v = *(void***)q; if (!IsBadReadPtr(v, 24)) printf(" [%d]=%p vt %p parse %p bind %p\n", i, q, v, v[3], v[5]); } }
}
