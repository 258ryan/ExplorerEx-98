#pragma once

// ExplorerEx's own desktop: the window behind every other, showing the desktop
// folder's icons over the wallpaper. Built only on Windows' shell interfaces
// (IShellFolder, IShellView, IShellBrowser); ExplorerEx starts it, and the tray
// talks to it with the DTM_ messages of DesktopP.h.

#ifdef EXEX_DLL
#define DESKTOP_EXPORT __declspec(dllexport)   // the loader takes these from ExplorerEx.dll
#else
#define DESKTOP_EXPORT
#endif

// Creates the desktop on the calling thread, which must then run
// ExplorerExDesktopMessageLoop. NULL when it cannot be made.
HANDLE ExplorerExCreateDesktop(IDeskTray* pdtray);

// TRUE when the handle is one ExplorerExCreateDesktop returned. The loader
// asks this of the handle Windows' explorer.exe is about to run.
EXTERN_C DESKTOP_EXPORT BOOL WINAPI ExplorerExIsDesktop(HANDLE hDesktop);

// The desktop thread's message loop; returns when the thread gets WM_QUIT.
EXTERN_C DESKTOP_EXPORT BOOL WINAPI ExplorerExDesktopMessageLoop(HANDLE hDesktop);
