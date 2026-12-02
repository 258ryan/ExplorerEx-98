// The Windows 98 shell's library: ExplorerEx's own ExplorerFrame.dll in System32,
// built from ReactOS, in the place of Windows' one (kept as ExplorerFrame_orig.dll).
// It has the folder windows, the desktop and the 98 dialogs. ExplorerEx and the
// loader reach it only through its exports; their data, the user's Windows 98
// files, stays in ExplorerEx's FolderWindows folder.
#pragma once

#define WIN98_FOLDERS_DLL L"ExplorerFrame.dll"

// Loads it from System32. Should Windows' own ExplorerFrame.dll be there again
// (Windows Update), it loads too, and none of the Win98 exports are found.
inline HMODULE LoadWin98Library()
{
    return LoadLibraryExW(WIN98_FOLDERS_DLL, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

// The export, looked up the first time the library is there and kept: the library
// stays loaded until the process ends. NULL while it is not loaded.
template <typename Function>
Function Win98Entry(Function &known, PCSTR name)
{
    if (!known)
    {
        if (HMODULE folders = GetModuleHandleW(WIN98_FOLDERS_DLL))
            known = reinterpret_cast<Function>(GetProcAddress(folders, name));
    }
    return known;
}
