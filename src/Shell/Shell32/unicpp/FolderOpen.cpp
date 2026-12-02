// The open, explore and "open in new window" verbs of folders (DelegateExecute):
// hands the folders to ExplorerEx's folder windows in the shell process, or to
// Windows' explorer.exe when ExplorerEx is not the shell. See FolderOpen.h.

#include <windows.h>
#include <shlobj.h>
#include <shlguid.h>
#include <shlwapi.h>
#include <strsafe.h>
#include <new>
#include "FolderOpen.h"

#pragma comment(lib, "shlwapi.lib")   // QISearch

EXTERN_C const CLSID CLSID_ExplorerExFolderOpen =
    { 0xD938119F, 0xB8E1, 0x44DE, { 0xBE, 0x7A, 0xFC, 0xE7, 0x13, 0x78, 0xFC, 0x3C } };

class CFolderOpen : public IExecuteCommand, public IObjectWithSelection, public IInitializeCommand,
    public IObjectWithSite
{
public:
    CFolderOpen() : _cRef(1), _psia(NULL), _punkSite(NULL), _fExplore(FALSE), _fNewWindow(FALSE) {}

    // *** IUnknown ***
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv)
    {
        static const QITAB qit[] =
        {
            QITABENT(CFolderOpen, IExecuteCommand),
            QITABENT(CFolderOpen, IObjectWithSelection),
            QITABENT(CFolderOpen, IInitializeCommand),
            QITABENT(CFolderOpen, IObjectWithSite),
            { 0 },
        };
        return QISearch(this, qit, riid, ppv);
    }
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&_cRef); }
    STDMETHODIMP_(ULONG) Release()
    {
        ULONG cRef = InterlockedDecrement(&_cRef);
        if (!cRef)
            delete this;
        return cRef;
    }

    // *** IInitializeCommand: which verb ***
    STDMETHODIMP Initialize(LPCWSTR pszCommandName, IPropertyBag*)
    {
        _fExplore = pszCommandName && lstrcmpiW(pszCommandName, L"explore") == 0;
        _fNewWindow = pszCommandName && lstrcmpiW(pszCommandName, L"opennewwindow") == 0;
        return S_OK;
    }

    // *** IObjectWithSite: the window the folder was opened from, if any ***
    STDMETHODIMP SetSite(IUnknown* punkSite)
    {
        if (punkSite)
            punkSite->AddRef();
        if (_punkSite)
            _punkSite->Release();
        _punkSite = punkSite;
        return S_OK;
    }
    STDMETHODIMP GetSite(REFIID riid, void** ppv)
    {
        *ppv = NULL;
        return _punkSite ? _punkSite->QueryInterface(riid, ppv) : E_FAIL;
    }

    // *** IObjectWithSelection: the folders ***
    STDMETHODIMP SetSelection(IShellItemArray* psia)
    {
        if (psia)
            psia->AddRef();
        if (_psia)
            _psia->Release();
        _psia = psia;
        return S_OK;
    }
    STDMETHODIMP GetSelection(REFIID riid, void** ppv)
    {
        *ppv = NULL;
        return _psia ? _psia->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }

    // *** IExecuteCommand ***
    STDMETHODIMP SetKeyState(DWORD) { return S_OK; }
    STDMETHODIMP SetParameters(LPCWSTR) { return S_OK; }
    STDMETHODIMP SetPosition(POINT) { return S_OK; }
    STDMETHODIMP SetShowWindow(int) { return S_OK; }
    STDMETHODIMP SetNoShowUI(BOOL) { return S_OK; }
    STDMETHODIMP SetDirectory(LPCWSTR) { return S_OK; }
    STDMETHODIMP Execute();

private:
    ~CFolderOpen()
    {
        if (_psia)
            _psia->Release();
        if (_punkSite)
            _punkSite->Release();
    }
    HRESULT _Open(IShellItem* psi);
    BOOL _BrowseInSite(PCIDLIST_ABSOLUTE pidl);

    LONG _cRef;
    IShellItemArray* _psia;
    IUnknown* _punkSite;
    BOOL _fExplore;
    BOOL _fNewWindow;
};

// Opened from inside a folder window: that window goes there, as Windows'
// own verb does (or opens a new one, if the user chose that in Folder Options).
BOOL CFolderOpen::_BrowseInSite(PCIDLIST_ABSOLUTE pidl)
{
    if (!_punkSite || _fNewWindow)
        return FALSE;
    IShellBrowser* psb;
    if (FAILED(IUnknown_QueryService(_punkSite, SID_STopLevelBrowser, IID_PPV_ARGS(&psb))))
        return FALSE;
    HRESULT hr = psb->BrowseObject(pidl, SBSP_DEFBROWSER | SBSP_ABSOLUTE | (_fExplore ? SBSP_EXPLOREMODE : SBSP_DEFMODE));
    psb->Release();
    return SUCCEEDED(hr);
}

HRESULT CFolderOpen::Execute()
{
    if (!_psia)
        return E_UNEXPECTED;
    DWORD count = 0;
    HRESULT hr = _psia->GetCount(&count);
    for (DWORD i = 0; SUCCEEDED(hr) && i < count; i++)
    {
        IShellItem* psi;
        hr = _psia->GetItemAt(i, &psi);
        if (SUCCEEDED(hr))
        {
            hr = _Open(psi);
            psi->Release();
        }
    }
    return hr;
}

// To the shell's folder host; failing that, Windows' explorer.exe.
HRESULT CFolderOpen::_Open(IShellItem* psi)
{
    PIDLIST_ABSOLUTE pidl;
    HRESULT hr = SHGetIDListFromObject(psi, &pidl);
    if (FAILED(hr))
        return hr;

    BOOL fOpened = _BrowseInSite(pidl);
    HWND hwndHost = fOpened ? NULL : FindWindowExW(HWND_MESSAGE, NULL, EXPLOREREX_FOLDERHOST_CLASS, NULL);
    if (hwndHost)
    {
        const UINT cbList = ILGetSize(pidl);
        const DWORD cbData = sizeof(DWORD) + cbList;
        BYTE* pbData = static_cast<BYTE*>(LocalAlloc(LPTR, cbData));
        if (pbData)
        {
            const DWORD flags = _fExplore ? EXPLOREREX_FOLDEROPEN_EXPLORE : 0;
            CopyMemory(pbData, &flags, sizeof(flags));
            CopyMemory(pbData + sizeof(flags), pidl, cbList);
            COPYDATASTRUCT cds = { EXPLOREREX_FOLDEROPEN_MAGIC, cbData, pbData };

            // the new window may come to the front
            DWORD dwProcess = 0;
            GetWindowThreadProcessId(hwndHost, &dwProcess);
            AllowSetForegroundWindow(dwProcess);

            DWORD_PTR result = 0;
            fOpened = SendMessageTimeoutW(hwndHost, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cds),
                SMTO_ABORTIFHUNG, 10000, &result) && result == 1;
            LocalFree(pbData);
        }
    }

    if (!fOpened)
    {
        PWSTR pszName = NULL;
        hr = SHGetNameFromIDList(pidl, SIGDN_DESKTOPABSOLUTEPARSING, &pszName);
        if (SUCCEEDED(hr))
        {
            WCHAR szArgs[MAX_PATH * 2 + 8];
            hr = StringCchPrintfW(szArgs, ARRAYSIZE(szArgs), _fExplore ? L"/e,\"%s\"" : L"\"%s\"", pszName);
            if (SUCCEEDED(hr) &&
                reinterpret_cast<INT_PTR>(ShellExecuteW(NULL, NULL, L"explorer.exe", szArgs, NULL, SW_SHOWNORMAL)) <= 32)
                hr = E_FAIL;
            CoTaskMemFree(pszName);
        }
    }
    else
    {
        hr = S_OK;
    }
    ILFree(pidl);
    return hr;
}

EXTERN_C HRESULT CFolderOpen_CreateInstance(IUnknown* outer, REFIID riid, void** ppv)
{
    *ppv = NULL;
    if (outer)
        return CLASS_E_NOAGGREGATION;
    CFolderOpen* pfo = new (std::nothrow) CFolderOpen();
    if (!pfo)
        return E_OUTOFMEMORY;
    HRESULT hr = pfo->QueryInterface(riid, ppv);
    pfo->Release();
    return hr;
}
