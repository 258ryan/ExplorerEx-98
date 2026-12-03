#pragma once

// ExplorerEx's own folder window: frame, menu bar, toolbar, address bar and
// status bar around the folder's view (Windows' DefView). Built only on
// Windows' shell interfaces and common controls. Each window runs on a thread
// of its own, as Explorer's do.

// Opens the folder (an absolute ID list) in a new folder window. fExplore asks
// for the Explorer form, with the folder tree.
HRESULT ExplorerExOpenFolder(PCIDLIST_ABSOLUTE pidl, BOOL fExplore);

// Registers the folder-window host on the calling (shell) thread, as Windows'
// explorer.exe does: every folder that opens, from any program, comes to it
// and opens in ExplorerEx's folder windows.
void ExplorerExStartFolderHost();
