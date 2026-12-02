#pragma once

// ExplorerEx's own folder window: frame, menu bar, toolbar, address bar and
// status bar around the folder's view (Windows' DefView). Built only on
// Windows' shell interfaces and common controls. Each window runs on a thread
// of its own, as Explorer's do.

// Opens the folder (an absolute ID list) in a new folder window. fExplore asks
// for the Explorer form, with the folder tree.
HRESULT ExplorerExOpenFolder(PCIDLIST_ABSOLUTE pidl, BOOL fExplore);

// Starts the folder host on the calling (shell) thread: folders other programs
// open come to it (FolderOpen.h) and open in ExplorerEx's folder windows.
void ExplorerExStartFolderHost();
