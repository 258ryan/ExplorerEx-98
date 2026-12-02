#pragma once

// How a folder that any program opens reaches ExplorerEx's folder windows.
//
// The installer points the per-user Folder\shell\open, explore and
// opennewwindow verbs (DelegateExecute) at CLSID_ExplorerExFolderOpen, an
// IExecuteCommand in ExplorerEx.Shell32.dll. Running in whichever process
// opened the folder, it sends the folder to the shell process's folder host,
// a message-only window, with WM_COPYDATA:
//
//   dwData  EXPLOREREX_FOLDEROPEN_MAGIC
//   lpData  a DWORD of EXPLOREREX_FOLDEROPEN_ flags, then the folder's
//           absolute ID list
//
// The host answers 1 when it opened the folder.

#define EXPLOREREX_FOLDERHOST_CLASS     L"ExplorerEx.FolderHost"
#define EXPLOREREX_FOLDEROPEN_MAGIC     0x4F465845      // "EXFO"
#define EXPLOREREX_FOLDEROPEN_EXPLORE   0x00000001      // with the Folders bar

// {D938119F-B8E1-44DE-BE7A-FCE71378FC3C}
#define EXPLOREREX_FOLDEROPEN_CLSID_STRING L"{D938119F-B8E1-44DE-BE7A-FCE71378FC3C}"
