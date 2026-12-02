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
//
// Folders also arrive this way from a further explorer.exe started with a
// folder on its command line ("explorer shell:::{...}", "explorer /e,C:\\"):
// the DXGI loader hands them over and that process ends.

#define EXPLOREREX_FOLDERHOST_CLASS     L"ExplorerEx.FolderHost"
#define EXPLOREREX_FOLDEROPEN_MAGIC     0x4F465845      // "EXFO"
#define EXPLOREREX_FOLDEROPEN_EXPLORE   0x00000001      // with the Folders bar

// {D938119F-B8E1-44DE-BE7A-FCE71378FC3C}
#define EXPLOREREX_FOLDEROPEN_CLSID_STRING L"{D938119F-B8E1-44DE-BE7A-FCE71378FC3C}"

// Sends a folder to the shell's folder host; TRUE when the host opened it.
inline BOOL ExplorerExSendFolder(PCIDLIST_ABSOLUTE pidl, DWORD flags)
{
    HWND hwndHost = FindWindowExW(HWND_MESSAGE, NULL, EXPLOREREX_FOLDERHOST_CLASS, NULL);
    if (!hwndHost)
        return FALSE;
    const UINT cbList = ILGetSize(pidl);
    const DWORD cbData = sizeof(DWORD) + cbList;
    BYTE* pbData = static_cast<BYTE*>(LocalAlloc(LPTR, cbData));
    if (!pbData)
        return FALSE;
    CopyMemory(pbData, &flags, sizeof(flags));
    CopyMemory(pbData + sizeof(flags), pidl, cbList);
    COPYDATASTRUCT cds = { EXPLOREREX_FOLDEROPEN_MAGIC, cbData, pbData };

    // the new window may come to the front
    DWORD dwProcess = 0;
    GetWindowThreadProcessId(hwndHost, &dwProcess);
    AllowSetForegroundWindow(dwProcess);

    DWORD_PTR result = 0;
    BOOL fOpened = SendMessageTimeoutW(hwndHost, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cds),
        SMTO_ABORTIFHUNG, 10000, &result) && result == 1;
    LocalFree(pbData);
    return fOpened;
}
