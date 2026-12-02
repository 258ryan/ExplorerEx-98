#include "pch.h"
#include "cocreateinstancehook.h"
#include "cabinet.h"
#include "ShGuidP.h"
#include "bandsite.h"
#include "startmnu.h"
#include "tray.h"
#include "util.h"
#include "shundoc.h"

HMENU GetStaticStartMenu(BOOL fEdit);

// *** IUnknown methods ***
STDMETHODIMP CStartMenuHost::QueryInterface (REFIID riid, LPVOID * ppvObj)
{
    static const QITAB qit[] =
    {
        QITABENTMULTI(CStartMenuHost, IOleWindow, IMenuPopup),
        QITABENTMULTI(CStartMenuHost, IDeskBarClient, IMenuPopup),
        QITABENT(CStartMenuHost, IMenuPopup),
        QITABENT(CStartMenuHost, ITrayPriv),
        QITABENT(CStartMenuHost, IShellService),
        QITABENT(CStartMenuHost, IServiceProvider),
        QITABENT(CStartMenuHost, IOleCommandTarget),
        QITABENT(CStartMenuHost, IWinEventHandler),
        { 0 },
    };

    return QISearch(this, qit, riid, ppvObj);
}

STDMETHODIMP_(ULONG) CStartMenuHost::AddRef ()
{
    return ++_cRef;
}

STDMETHODIMP_(ULONG) CStartMenuHost::Release()
{
    ASSERT(_cRef > 0);
    _cRef--;

    if( _cRef > 0)
        return _cRef;

    delete this;
    return 0;
}

/*----------------------------------------------------------
Purpose: ITrayPriv::ExecItem method

*/
STDMETHODIMP CStartMenuHost::ExecItem (IShellFolder* psf, LPCITEMIDLIST pidl)
{
    // ShellExecute will display errors (if any). No need
    // to show errors here.
    return SHInvokeDefaultCommand(v_hwndTray, psf, pidl);
}


static void RemoveSearchSeparators(HMENU menu)
{
    for (int i = GetMenuItemCount(menu) - 1; i >= 0; --i)
    {
        MENUITEMINFO mii = { sizeof(mii) };
        mii.fMask = MIIM_FTYPE;
        if (GetMenuItemInfo(menu, i, TRUE, &mii) && (mii.fType & MFT_SEPARATOR))
            DeleteMenu(menu, i, MF_BYPOSITION);
    }
}

// The system Start menu populates Search lazily through IContextMenu2.
class CSearchContextMenu : public IContextMenu3
{
public:
    CSearchContextMenu(IContextMenu* menu) : _refs(1), _menu(menu), _menu2(NULL), _menu3(NULL)
    {
        _menu->QueryInterface(IID_PPV_ARGS(&_menu2));
        _menu->QueryInterface(IID_PPV_ARGS(&_menu3));
    }
    STDMETHODIMP QueryInterface(REFIID iid, void** result)
    {
        if (!result) return E_POINTER;
        *result = NULL;
        if (iid != IID_IUnknown && iid != IID_IContextMenu &&
            !(iid == IID_IContextMenu2 && _menu2) &&
            !(iid == IID_IContextMenu3 && _menu3))
            return E_NOINTERFACE;
        *result = static_cast<IContextMenu3*>(this);
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&_refs); }
    STDMETHODIMP_(ULONG) Release()
    {
        ULONG refs = InterlockedDecrement(&_refs);
        if (!refs) delete this;
        return refs;
    }
    STDMETHODIMP QueryContextMenu(HMENU menu, UINT index, UINT first, UINT last, UINT flags)
    {
        HRESULT hr = _menu->QueryContextMenu(menu, index, first, last, flags);
        RemoveSearchSeparators(menu);
        return hr;
    }
    STDMETHODIMP InvokeCommand(LPCMINVOKECOMMANDINFO info) { return _menu->InvokeCommand(info); }
    STDMETHODIMP GetCommandString(UINT_PTR id, UINT flags, UINT* reserved, LPSTR text, UINT count)
    {
        return _menu->GetCommandString(id, flags, reserved, text, count);
    }
    STDMETHODIMP HandleMenuMsg(UINT msg, WPARAM wp, LPARAM lp)
    {
        HRESULT hr = _menu2 ? _menu2->HandleMenuMsg(msg, wp, lp) : E_NOTIMPL;
        if (msg == WM_INITMENUPOPUP)
            RemoveSearchSeparators(reinterpret_cast<HMENU>(wp));
        return hr;
    }
    STDMETHODIMP HandleMenuMsg2(UINT msg, WPARAM wp, LPARAM lp, LRESULT* result)
    {
        HRESULT hr = _menu3 ? _menu3->HandleMenuMsg2(msg, wp, lp, result) : E_NOTIMPL;
        if (msg == WM_INITMENUPOPUP)
            RemoveSearchSeparators(reinterpret_cast<HMENU>(wp));
        return hr;
    }
private:
    ~CSearchContextMenu()
    {
        if (_menu3) _menu3->Release();
        if (_menu2) _menu2->Release();
        _menu->Release();
    }
    LONG _refs;
    IContextMenu* _menu;
    IContextMenu2* _menu2;
    IContextMenu3* _menu3;
};

// Windows 98's Find submenu. There the entries came from FindExtensions: shell32's
// own two (its menu 229, with its icons 134 and 135, and "Computer" only with a
// network), then the ones browseui and the Address Book registered. Their words and
// pictures are read from those files in Win98Res; an entry whose file is missing is
// left out, as in a 98 without that part.
class CWin98FindMenu : public IContextMenu
{
public:
    enum { FILES, COMPUTER, INTERNET, PEOPLE };

    CWin98FindMenu() : _refs(1) {}

    STDMETHODIMP QueryInterface(REFIID iid, void** result)
    {
        if (!result) return E_POINTER;
        *result = NULL;
        if (iid != IID_IUnknown && iid != IID_IContextMenu)
            return E_NOINTERFACE;
        *result = static_cast<IContextMenu*>(this);
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&_refs); }
    STDMETHODIMP_(ULONG) Release()
    {
        ULONG refs = InterlockedDecrement(&_refs);
        if (!refs) delete this;
        return refs;
    }
    STDMETHODIMP QueryContextMenu(HMENU, UINT, UINT, UINT, UINT) { return E_NOTIMPL; }
    STDMETHODIMP GetCommandString(UINT_PTR, UINT, UINT*, LPSTR, UINT) { return E_NOTIMPL; }
    STDMETHODIMP InvokeCommand(LPCMINVOKECOMMANDINFO info)
    {
        switch (LOWORD(info->lpVerb))
        {
        case FILES:    SHFindFiles(NULL, NULL); break;
        case COMPUTER: SHFindComputer(NULL, NULL); break;
        case INTERNET: SHCreateThread(_SearchWeb, NULL, CTF_COINIT, NULL); break;
        case PEOPLE:   SHCreateThread(_FindPeople, NULL, CTF_COINIT, NULL); break;
        default:       return E_INVALIDARG;
        }
        return S_OK;
    }

    // Fills the empty menu; FALSE without 98's shell32.
    static BOOL Fill(HMENU menu, UINT first)
    {
        WCHAR shell[MAX_PATH], path[MAX_PATH], text[80];
        if (!Win98File(L"SHELL32.DLL", shell))
            return FALSE;
        HMODULE files = LoadLibraryExW(shell, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        if (!files)
            return FALSE;
        HMENU bar = LoadMenuW(files, MAKEINTRESOURCEW(229));
        HMENU own = bar ? GetSubMenu(bar, 0) : NULL;
        BOOL filled = FALSE;
        if (own && GetMenuStringW(own, 4, text, ARRAYSIZE(text), MF_BYCOMMAND))
        {
            _Add(menu, first + FILES, text, shell, -134);
            filled = TRUE;
            if ((GetSystemMetrics(SM_NETWORK) & 1) &&
                GetMenuStringW(own, 5, text, ARRAYSIZE(text), MF_BYCOMMAND))
            {
                _Add(menu, first + COMPUTER, text, shell, -135);
            }
        }
        if (bar)
            DestroyMenu(bar);
        FreeLibrary(files);
        if (!filled)
            return FALSE;

        if (Win98File(L"BROWSEUI.DLL", path) &&
            _RegistrationString(path, "WEB_SEARCH_EXT_MENU", text, ARRAYSIZE(text)))
        {
            const BOOL pictured = Win98File(L"SHDOCVW.DLL", path);
            _Add(menu, first + INTERNET, text, pictured ? path : NULL, -111);
        }
        if (Win98File(L"WAB32RES.DLL", path))
        {
            HMODULE words = LoadLibraryExW(path, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
            if (words)
            {
                if (LoadStringW(words, 1645, text, ARRAYSIZE(text)))
                {
                    const BOOL pictured = Win98File(L"WABFIND.DLL", path);
                    _Add(menu, first + PEOPLE, text, pictured ? path : NULL, 0);
                }
                FreeLibrary(words);
            }
        }
        return TRUE;
    }

private:
    // The Start menu takes a Find entry's picture from its item data.
    static void _Add(HMENU menu, UINT id, LPWSTR text, LPCWSTR icons, int icon)
    {
        const int image = icons ? Shell_GetCachedImageIndex(icons, icon, 0) : -1;
        MENUITEMINFOW item = { sizeof(item) };
        item.fMask = MIIM_ID | MIIM_STRING | MIIM_DATA;
        item.wID = id;
        item.dwTypeData = text;
        item.dwItemData = image > 0 ? image : 0;
        InsertMenuItemW(menu, GetMenuItemCount(menu), TRUE, &item);
    }

    // name = "value" from the setup script a 98 library carries for registering itself
    static BOOL _RegistrationString(LPCWSTR file, LPCSTR name, LPWSTR text, int count)
    {
        HMODULE module = LoadLibraryExW(file, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        if (!module)
            return FALSE;
        BOOL found = FALSE;
        HRSRC resource = FindResourceW(module, L"REGINST", L"REGINST");
        HGLOBAL loaded = resource ? LoadResource(module, resource) : NULL;
        const char* script = loaded ? static_cast<const char*>(LockResource(loaded)) : NULL;
        const size_t length = script ? SizeofResource(module, resource) : 0;
        const size_t wanted = strlen(name);
        for (size_t at = 1; !found && at + wanted < length; ++at)
        {
            if (script[at - 1] != '\n' || memcmp(script + at, name, wanted))
                continue;
            size_t next = at + wanted;
            while (next < length && (script[next] == ' ' || script[next] == '\t'))
                ++next;
            if (next >= length || script[next] != '=')
                continue;
            while (next < length && script[next] != '"' && script[next] != '\n')
                ++next;
            size_t end = ++next;
            while (end < length && script[end] != '"' && script[end] != '\n')
                ++end;
            if (end < length && script[end] == '"')
            {
                const int written = MultiByteToWideChar(1252, 0, script + next,
                    static_cast<int>(end - next), text, count - 1);
                text[written] = 0;
                found = written > 0;
            }
        }
        FreeLibrary(module);
        return found;
    }

    // 98 opens a new Internet Explorer window showing its web Search bar. Today's
    // Internet Explorer no longer has that bar, so this asks it for its search page.
    static DWORD WINAPI _SearchWeb(void*)
    {
        bool shown = false;
        IWebBrowser2* browser = NULL;
        if (SUCCEEDED(CoCreateInstance(CLSID_InternetExplorer, NULL, CLSCTX_LOCAL_SERVER,
                                       IID_PPV_ARGS(&browser))))
        {
            if (SUCCEEDED(browser->GoSearch()))
                shown = SUCCEEDED(browser->put_Visible(VARIANT_TRUE));
            if (!shown)
                browser->Quit();
            browser->Release();
        }
        if (!shown)
        {
            WCHAR page[1024];
            DWORD size = sizeof(page);
            const WCHAR* key = L"Software\\Microsoft\\Internet Explorer\\Main";
            if (RegGetValueW(HKEY_CURRENT_USER, key, L"Search Page", RRF_RT_REG_SZ, NULL, page, &size) != ERROR_SUCCESS)
            {
                size = sizeof(page);
                if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"Search Page", RRF_RT_REG_SZ, NULL, page, &size) != ERROR_SUCCESS)
                    return 0;
            }
            if (UrlIsW(page, URLIS_URL))
                ShellExecuteW(NULL, NULL, page, NULL, NULL, SW_SHOWNORMAL);
        }
        return 0;
    }

    // 98's Find People: open the Address Book and call its own Find.
    static DWORD WINAPI _FindPeople(void*)
    {
        struct IWabObject : IUnknown    // the Address Book's object, up to Find
        {
            virtual HRESULT STDMETHODCALLTYPE GetLastError_() = 0;
            virtual HRESULT STDMETHODCALLTYPE AllocateBuffer() = 0;
            virtual HRESULT STDMETHODCALLTYPE AllocateMore() = 0;
            virtual HRESULT STDMETHODCALLTYPE FreeBuffer() = 0;
            virtual HRESULT STDMETHODCALLTYPE Backup() = 0;
            virtual HRESULT STDMETHODCALLTYPE Import() = 0;
            virtual HRESULT STDMETHODCALLTYPE Find(IUnknown* book, HWND owner) = 0;
        };
        struct Parameters
        {
            ULONG size;
            HWND owner;
            LPSTR file;
            ULONG flags;
            GUID pages;
        };
        typedef HRESULT (WINAPI *Open)(IUnknown**, IWabObject**, Parameters*, DWORD);

        WCHAR library[MAX_PATH];
        DWORD size = sizeof(library);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\WAB\\DLLPath", NULL,
                         RRF_RT_REG_SZ, NULL, library, &size) != ERROR_SUCCESS)
        {
            ExpandEnvironmentStringsW(L"%CommonProgramFiles%\\System\\wab32.dll", library, ARRAYSIZE(library));
        }
        HMODULE wab = LoadLibraryExW(library, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        Open open = wab ? reinterpret_cast<Open>(GetProcAddress(wab, "WABOpen")) : NULL;
        if (open)
        {
            Parameters parameters = { sizeof(parameters) };
            parameters.flags = 0x00400000;  // as 98 passes
            IUnknown* book = NULL;
            IWabObject* object = NULL;
            if (SUCCEEDED(open(&book, &object, &parameters, 0)))
            {
                object->Find(book, NULL);
                book->Release();
                object->Release();
            }
        }
        // the library stays loaded: it may keep windows or threads of its own
        return 0;
    }

    LONG _refs;
};

/*----------------------------------------------------------
Purpose: ITrayPriv::GetFindCM method

*/
STDMETHODIMP CStartMenuHost::GetFindCM(HMENU hmenu, UINT idFirst, UINT idLast, IContextMenu** ppcmFind)
{
    *ppcmFind = NULL;
    if (c_tray.IsWin98Style() && CWin98FindMenu::Fill(hmenu, idFirst))
    {
        *ppcmFind = new CWin98FindMenu();
        return *ppcmFind ? S_OK : E_OUTOFMEMORY;
    }
    IContextMenu* menu = SHFind_InitMenuPopup(hmenu, v_hwndTray, TRAY_IDM_FINDFIRST, TRAY_IDM_FINDLAST);
    if (!menu)
        return E_FAIL;
    CSearchContextMenu* wrapper = new CSearchContextMenu(menu);
    if (!wrapper)
    {
        menu->Release();
        return E_OUTOFMEMORY;
    }
    RemoveSearchSeparators(hmenu);
    *ppcmFind = wrapper;
    return S_OK;
}


/*----------------------------------------------------------
Purpose: ITrayPriv::GetStaticStartMenu method

*/
STDMETHODIMP CStartMenuHost::GetStaticStartMenu(HMENU* phmenu)
{
    *phmenu = ::GetStaticStartMenu(TRUE);

    if(*phmenu)
        return NOERROR;
    else
        return E_FAIL;
}

// *** IServiceProvider ***
STDMETHODIMP CStartMenuHost::QueryService (REFGUID guidService, REFIID riid, void ** ppvObject)
{
    if(IsEqualGUID(guidService,SID_SMenuPopup))
        return QueryInterface(riid,ppvObject);
    else
        return E_NOINTERFACE;
}


// *** IShellService ***

STDMETHODIMP CStartMenuHost::SetOwner (struct IUnknown* punkOwner)
{
    return E_NOTIMPL;
}


// *** IOleWindow methods ***
STDMETHODIMP CStartMenuHost::GetWindow(HWND * lphwnd)
{
    *lphwnd = v_hwndTray;
    return NOERROR;
}


/*----------------------------------------------------------
Purpose: IMenuPopup::Popup method

*/
STDMETHODIMP CStartMenuHost::Popup(POINTL *ppt, RECTL *prcExclude, MP_POPUPFLAGS dwFlags)
{
    return E_NOTIMPL;
}


/*----------------------------------------------------------
Purpose: IMenuPopup::OnSelect method

*/
STDMETHODIMP CStartMenuHost::OnSelect(DWORD dwSelectType)
{
    return NOERROR;
}


/*----------------------------------------------------------
Purpose: IMenuPopup::SetSubMenu method

*/

STDMETHODIMP CStartMenuHost::SetSubMenu(IMenuPopup* pmp, BOOL fSet)
{
    if (!fSet)
    {
        Tray_OnStartMenuDismissed();
    }
    return NOERROR;
}


// *** IOleCommandTarget ***
STDMETHODIMP  CStartMenuHost::QueryStatus (const GUID * pguidCmdGroup,
    ULONG cCmds, OLECMD rgCmds[], OLECMDTEXT *pcmdtext)
{
    return E_NOTIMPL;
}

STDMETHODIMP  CStartMenuHost::Exec (const GUID * pguidCmdGroup,
    DWORD nCmdID, DWORD nCmdexecopt, VARIANTARG *pvarargIn, VARIANTARG *pvarargOut)
{
    if (IsEqualGUID(CGID_MENUDESKBAR,*pguidCmdGroup))
    {
        switch (nCmdID)
        {
        case MBCID_GETSIDE:
            pvarargOut->vt = VT_I4;
            pvarargOut->lVal = MENUBAR_TOP;
            break;
        default:
            break;
        }
    }

    return NOERROR;
}

// *** IWinEventHandler ***
STDMETHODIMP CStartMenuHost::OnWinEvent(HWND h, UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT *plres)
{
    //Forward events to the tray winproc?
    return E_NOTIMPL;
}

STDMETHODIMP CStartMenuHost::IsWindowOwner(HWND hwnd)
{
    return E_NOTIMPL;
}

CStartMenuHost::CStartMenuHost() : _cRef(1)
{ 
}


HRESULT StartMenuHost_Create(IMenuPopup** ppmp, IMenuBand** ppmb)
{
    HRESULT hres = E_OUTOFMEMORY;
    IMenuPopup * pmp = NULL;
    IMenuBand * pmb = NULL;

    CStartMenuHost *psmh = new CStartMenuHost();
    if (psmh)
    {
        hres = CoCreateInstanceHook(CLSID_StartMenuBar, NULL, CLSCTX_INPROC_SERVER,
                                IID_IMenuPopup, (LPVOID*)&pmp);
        if (SUCCEEDED(hres))
        {
            IObjectWithSite* pows;

            hres = pmp->QueryInterface(IID_IObjectWithSite, (void**)&pows);
            if(SUCCEEDED(hres))
            {
                IInitializeObject* pio;

                pows->SetSite(SAFECAST(psmh, ITrayPriv*));

                hres = pmp->QueryInterface(IID_IInitializeObject, (void**)&pio);
                if(SUCCEEDED(hres))
                {
                    hres = pio->Initialize();
                    pio->Release();
                }

                if (SUCCEEDED(hres))
                {
                    IUnknown* punk;

                    hres = pmp->GetClient(&punk);
                    if (SUCCEEDED(hres))
                    {
                        IBandSite* pbs;

                        hres = punk->QueryInterface(IID_IBandSite, (void**)&pbs);
                        if(SUCCEEDED(hres))
                        {
                            DWORD dwBandID;

                            pbs->EnumBands(0, &dwBandID);
                            hres = pbs->GetBandObject(dwBandID, IID_IMenuBand, (void**)&pmb);
                            pbs->Release();
                            // Don't release pmb
                        }
                        punk->Release();
                    }
                }

                if (FAILED(hres))
                    pows->SetSite(NULL);

                pows->Release();
            }

            // Don't release pmp
        }
        psmh->Release();
    }

    if (FAILED(hres))
    {
        ATOMICRELEASE(pmp);
        ATOMICRELEASE(pmb);
    }

    *ppmp = pmp;
    *ppmb = pmb;

    return hres;
}



HRESULT IMenuPopup_SetIconSize(IMenuPopup* pmp,DWORD iIcon)
{
    IBanneredBar* pbb;
    if (pmp == NULL)
        return E_FAIL;

    HRESULT hres = pmp->QueryInterface(IID_IBanneredBar,(void**)&pbb);
    if (SUCCEEDED(hres))
    {
        pbb->SetIconSize(iIcon);
        pbb->Release();
    }
    return hres;
}

//void CreateInitialMFU(BOOL fReset);

//
//  "Delayed per-user install".
//
//  StartMenuInit is the value that tells us what version of the shell
//  this user has seen most recently.
//
//  missing = has never run explorer before, or pre-IE4
//  1 = IE4 or later
//  2 = XP or later
//
void HandleFirstTime()
{
    DWORD dwStartMenuInit = 0;
    DWORD cb = sizeof(dwStartMenuInit);
    SHGetValue(HKEY_CURRENT_USER, REGSTR_PATH_ADVANCED, TEXT("StartMenuInit"), NULL, &dwStartMenuInit, &cb);

    if (dwStartMenuInit < 2)
    {
        DWORD dwValue;
        switch (dwStartMenuInit)
        {
        case 0: // Upgrade from 0 to latest
            {
                // If this is the first boot of the shell for this user, then we need to see if it's an upgrade.
                // If it is, then we need set the Logoff option.    PM Decision to have a different
                // look for upgraded machines...
                TCHAR szPath[MAX_PATH];
                TCHAR szPathExplorer[MAX_PATH];
                DWORD cbSize = ARRAYSIZE(szPath);
                DWORD dwType;

                // Is this an upgrade (Does WindowsUpdate\UpdateURL Exist?)
                PathCombine(szPathExplorer, REGSTR_PATH_EXPLORER, TEXT("WindowsUpdate"));
                if (ERROR_SUCCESS == SHGetValue(HKEY_LOCAL_MACHINE, szPathExplorer, TEXT("UpdateURL"),
                        &dwType, szPath, &cbSize) &&
                        szPath[0] != TEXT('\0'))
                {
                    // Yes; Then write the option out to the registry.
                    dwValue = 1;
                    SHSetValue(HKEY_CURRENT_USER, REGSTR_PATH_ADVANCED, TEXT("StartMenuLogoff"), REG_DWORD, &dwValue, sizeof(DWORD));
                }
            }

            // FALL THROUGH

        case 1: // Upgrade from 1 to latest
            // User has never seen XP before.
            // PMs in certain groups insist on getting free advertising
            // even on upgrades, so we do it.
            //CreateInitialMFU(dwStartMenuInit == 0);

            // FALL THROUGH

        default:
            break;
        }

        // If AuditInProgress is set; that means that we are in the
        // OEM sysprep stage and not running as an end user, in which
        // case don't set the flag saying "don't do this again" because
        // we do want to do this again when the retail end user logs
        // on for the first time.
        //
        // (We need to do all this work even in Audit mode so the OEM
        // gets a warm fuzzy feeling.)

        if (!SHRegGetBoolUSValue(TEXT("System\\Setup"), TEXT("AuditinProgress"), TRUE, FALSE))
        {
            // Mark this so that we know we've been launched once.
            dwValue = 2;
            SHSetValue(HKEY_CURRENT_USER, REGSTR_PATH_ADVANCED, TEXT("StartMenuInit"), REG_DWORD, &dwValue, sizeof(DWORD));
        }
    }
}

BOOL GetLogonUserName(LPTSTR pszUsername, DWORD* pcchUsername)
{
    BOOL fSuccess = FALSE;

    HKEY hkeyExplorer = NULL;
    if (ERROR_SUCCESS == RegOpenKeyEx(HKEY_CURRENT_USER, REGSTR_PATH_EXPLORER, 0, KEY_QUERY_VALUE, &hkeyExplorer))
    {
        DWORD dwType;
        DWORD dwSize = (*pcchUsername) * sizeof(TCHAR);

        if (ERROR_SUCCESS == RegQueryValueEx(hkeyExplorer, TEXT("Logon User Name"), 0, &dwType,
            (LPBYTE) pszUsername, &dwSize))
        {
            if ((REG_SZ == dwType) && (*pszUsername))
            {
                fSuccess = TRUE;
            }
        }

        RegCloseKey(hkeyExplorer);
    }

    // Fall back on GetUserName if the Logon User Name isn't set.
    if (!fSuccess)
    {
        fSuccess = GetUserName(pszUsername, pcchUsername);

        if (fSuccess)
        {
            CharUpperBuff(pszUsername, 1);
        }
    }

    return fSuccess;
}

BOOL _ShowStartMenuLogoff()
{
    // We want the Logoff menu on the start menu if:
    //  These MUST both be true
    // 1) It's not restricted
    // 2) We have Logged On.
    //  Any of these three.
    // 3) We've Upgraded from IE4 
    // 4) The user has specified that it should be present
    // 5) It's been "Restricted" On.

    // Behavior also depends on whether we are a remote session or not (dsheldon):
    // Remote session: Logoff brings up shutdown dialog
    // Console session: Logoff directly does logoff

    DWORD dwRest = SHRestricted(REST_STARTMENULOGOFF);
    SHELLSTATE ss = {0};

    SHGetSetSettings(&ss, SSF_STARTPANELON, FALSE); // if the new start menu is on, always show logoff

    // -1 means the user never chose, Windows 98 style then shows it
    int iLogoff = GetExplorerUserSetting(HKEY_CURRENT_USER, TEXT("Advanced"), TEXT("StartMenuLogoff"));
    BOOL fUserWantsLogoff = ss.fStartPanelOn || iLogoff > 0 || (iLogoff == -1 && c_tray.IsWin98Style());
    BOOL fAdminWantsLogoff = (BOOL)(dwRest == 2) || SHRestricted(REST_FORCESTARTMENULOGOFF);
    BOOL fIsFriendlyUIActive = !SHRegGetBoolUSValue(REGSTR_EXPLORER_ADVANCED, TEXT("GinaUI"), FALSE, FALSE);
    BOOL fIsTS = GetSystemMetrics(SM_REMOTESESSION);

    if ((dwRest != 1 && (GetSystemMetrics(SM_NETWORK) & RNC_LOGON) != 0) &&
        ( fUserWantsLogoff || fAdminWantsLogoff || fIsFriendlyUIActive || fIsTS))
    {
        return TRUE;
    }
    else
    {
        return FALSE;
    }
}

BOOL _ShowStartMenuEject()
{
    if(SHRestricted(REST_NOSMEJECTPC))  //Is there a policy restriction?
        return FALSE;
        
    // CanShowEject Queries the user's permission to eject,
    // IsEjectAllowed queries the hardware.
    return SHTestTokenPrivilegeW(NULL, SE_UNDOCK_NAME) &&
           IsEjectAllowed(FALSE) &&
           !GetSystemMetrics(SM_REMOTESESSION);
}

BOOL _ShowStartMenuRun()
{
    return !IsRestrictedOrUserSetting(HKEY_CURRENT_USER, REST_NORUN, TEXT("Advanced"), TEXT("StartMenuRun"), ROUS_KEYALLOWS | ROUS_DEFAULTALLOW);
}

BOOL _ShowStartMenuHelp()
{
    return !IsRestrictedOrUserSetting(HKEY_CURRENT_USER, REST_NOSMHELP, TEXT("Advanced"), TEXT("NoStartMenuHelp"), ROUS_KEYRESTRICTS | ROUS_DEFAULTALLOW);
}

BOOL _ShowStartMenuShutdown()
{
    return  !SHRestricted(REST_NOCLOSE) &&
            (IsOS(OS_ANYSERVER) ||
                (!GetSystemMetrics(SM_REMOTESESSION) &&
                    (!IsOS(OS_FRIENDLYLOGONUI) || SHTestTokenPrivilegeW(NULL, SE_SHUTDOWN_NAME))));
    // if friendly logon is active, then don't show shutdown unless they have privileges, since shutdown "only" shuts you down.
    // if they're not using friendly logon ui, then shutdown also contains options to log you off/hibernate, so show it...
}

//  If remote and not disabled by administrator then show "Disconnect".
//  Don't show on Server SKUs because they already have Turn Off Computer.
BOOL _ShowStartMenuDisconnect()
{
    return GetSystemMetrics(SM_REMOTESESSION) &&
           !SHRestricted(REST_NODISCONNECT) &&
           !IsOS(OS_ANYSERVER);
}


BOOL _ShowStartMenuSearch()
{
    return !SHRestricted(REST_NOFIND);
}

// Windows 98 called Search "Find", and its Settings menu held Folder Options
// but no network or security entries
static void _ApplyWin98StartMenu(HMENU hStartMenu)
{
    MENUITEMINFO mii = { sizeof(mii) };

    if (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_ENGLISH)
    {
        TCHAR szFind[] = TEXT("&Find");
        mii.fMask = MIIM_STRING;
        mii.dwTypeData = szFind;
        SetMenuItemInfo(hStartMenu, IDM_MENU_FIND, FALSE, &mii);
    }

    HMENU hSettings = SHGetMenuFromID(hStartMenu, IDM_SETTINGS);
    if (!hSettings)
        return;

    DeleteMenu(hSettings, IDM_MU_SECURITY, MF_BYCOMMAND);
    DeleteMenu(hSettings, IDM_NETCONNECT, MF_BYCOMMAND);

    for (int i = GetMenuItemCount(hSettings) - 1; i >= 0; i--)
    {
        if (GetMenuState(hSettings, i, MF_BYPOSITION) & MF_SEPARATOR)
            DeleteMenu(hSettings, i, MF_BYPOSITION);
    }

    if (!SHRestricted(REST_NOSETFOLDERS) && !SHRestricted(REST_NOFOLDEROPTIONS))
    {
        AppendMenu(hSettings, MF_STRING, IDM_WIN98_FOLDEROPTIONS, TEXT("Folder &Options..."));
    }
}

HMENU GetStaticStartMenu(BOOL fEdit)
{
#define CITEMSMISSING 4

    // 204 is the Start menu of 98's own explorer; its commands have the numbers
    // used here
    HMENU hStartMenu = c_tray.IsWin98Style() ? Win98ExplorerMenu(204) : NULL;
    const BOOL f98 = hStartMenu != NULL;
    if (!hStartMenu)
        hStartMenu = LoadMenuPopup(MAKEINTRESOURCE(MENU_START));

    // If no editing requested, then we're done, lickity-split
    if (!fEdit)
        return hStartMenu;

    HMENU hmenu;
    UINT iSep2ItemsMissing = 0;

    //
    // Default to the Win95/NT4 version of the Settings menu.
    //

    // Restictions
    if (!_ShowStartMenuRun())
    {
        DeleteMenu(hStartMenu, IDM_FILERUN, MF_BYCOMMAND);
    }

    if (!_ShowStartMenuHelp())
    {
        DeleteMenu(hStartMenu, IDM_HELPSEARCH, MF_BYCOMMAND);
    }


    // in 98's menu Synchronize's number is Update Now's
    if (!f98 && IsRestrictedOrUserSetting(HKEY_LOCAL_MACHINE, REST_NOCSC, TEXT("Advanced"), TEXT("StartMenuSyncAll"), ROUS_KEYALLOWS | ROUS_DEFAULTRESTRICT))
    {
        DeleteMenu(hStartMenu, IDM_CSC, MF_BYCOMMAND);
        iSep2ItemsMissing++;     
    }

    BOOL fIsFriendlyUIActive = IsOS(OS_FRIENDLYLOGONUI);

    if (_ShowStartMenuLogoff())
    {
        UINT idMenuRenameToLogoff = IDM_LOGOFF;

        TCHAR szUserName[200];
        TCHAR szTemp[256];
        TCHAR szMenuText[256];
        DWORD dwSize = ARRAYSIZE(szUserName);
        MENUITEMINFO mii;

        mii.cbSize = sizeof(MENUITEMINFO);
        mii.dwTypeData = szTemp;
        mii.fMask = MIIM_TYPE | MIIM_ID | MIIM_SUBMENU | MIIM_STATE | MIIM_DATA;
        mii.cch = ARRAYSIZE(szTemp);
        mii.hSubMenu = NULL;
        mii.fType = MFT_SEPARATOR;                // to avoid ramdom result.
        mii.dwItemData = 0;

        GetMenuItemInfo(hStartMenu,idMenuRenameToLogoff,MF_BYCOMMAND,&mii);

        if (GetLogonUserName(szUserName, &dwSize))
        {
            if (fIsFriendlyUIActive)
            {
                dwSize = ARRAYSIZE(szUserName);

                if (FAILED(SHGetUserDisplayName(szUserName, &dwSize)))
                {
                    dwSize = ARRAYSIZE(szUserName);
                    GetLogonUserName(szUserName, &dwSize);
                }
            }
            StringCchPrintf(szMenuText,ARRAYSIZE(szMenuText), szTemp, szUserName);
        }
        else if (!LoadString(hinstCabinet, IDS_LOGOFFNOUSER, 
                                          szMenuText, ARRAYSIZE(szMenuText)))
        {
            // mem error, use the current string.
            szUserName[0] = 0;
            StringCchPrintf(szMenuText, ARRAYSIZE(szMenuText), szTemp, szUserName);
        }    

        mii.dwTypeData = szMenuText;
        mii.cch = ARRAYSIZE(szMenuText);
        SetMenuItemInfo(hStartMenu,idMenuRenameToLogoff,MF_BYCOMMAND,&mii);
    }
    else
    {
        DeleteMenu(hStartMenu, IDM_LOGOFF, MF_BYCOMMAND);
        iSep2ItemsMissing++;
    }

    //  If restricted, then user cannot shut down at all.
    //  If friendly UI is active change "Shut Down..." to "Turn Off Computer..."

    if (!_ShowStartMenuShutdown())
    {
        DeleteMenu(hStartMenu, IDM_EXITWIN, MF_BYCOMMAND);
        iSep2ItemsMissing++;     
    }
    else if (fIsFriendlyUIActive && !f98)
    {

        //  If the user has the SE_SHUTDOWN_NAME privilege
        //  then rename the menu item.

        if (SHTestTokenPrivilegeW(NULL, SE_SHUTDOWN_NAME) && !GetSystemMetrics(SM_REMOTESESSION))
        {
            MENUITEMINFO    mii;
            TCHAR           szMenuText[256];

            (int)LoadString(hinstCabinet, IDS_TURNOFFCOMPUTER, szMenuText, ARRAYSIZE(szMenuText));
            ZeroMemory(&mii, sizeof(mii));
            mii.cbSize = sizeof(mii);
            mii.fMask = MIIM_TYPE;
            mii.fType = MFT_STRING;
            mii.dwTypeData = szMenuText;
            mii.cch = ARRAYSIZE(szMenuText);
            TBOOL(SetMenuItemInfo(hStartMenu, IDM_EXITWIN, FALSE, &mii));
        }

        //  Otherwise delete the menu item.

        else
        {
            DeleteMenu(hStartMenu, IDM_EXITWIN, MF_BYCOMMAND);
            iSep2ItemsMissing++;
        }
    }

    if (!_ShowStartMenuDisconnect())
    {
        DeleteMenu(hStartMenu, IDM_MU_DISCONNECT, MF_BYCOMMAND);
        iSep2ItemsMissing++;     
    }

    if (iSep2ItemsMissing == CITEMSMISSING)
    {
        DeleteMenu(hStartMenu, IDM_SEP2, MF_BYCOMMAND);
    }

    if (!_ShowStartMenuEject())
    {
        DeleteMenu(hStartMenu, IDM_EJECTPC, MF_BYCOMMAND);
    }

    // Setting stuff.
    hmenu = SHGetMenuFromID(hStartMenu, IDM_SETTINGS);
    if (hmenu)
    {
        int iMissingSettings = 0;

#define CITEMS_SETTINGS     5   // Number of items in settings menu

        
        if (SHRestricted(REST_NOSETTASKBAR))
        {
            DeleteMenu(hStartMenu, IDM_TRAYPROPERTIES, MF_BYCOMMAND);
            iMissingSettings++;
        }

        if (SHRestricted(REST_NOSETFOLDERS) || SHRestricted(REST_NOCONTROLPANEL))
        {
            DeleteMenu(hStartMenu, IDM_CONTROLS, MF_BYCOMMAND);

            // For the separator that now on top
            if (!f98)
                DeleteMenu(hmenu, 0, MF_BYPOSITION);
            iMissingSettings++;
        }

        if (SHRestricted(REST_NOSETFOLDERS))
        {
            DeleteMenu(hStartMenu, IDM_PRINTERS, MF_BYCOMMAND);
            iMissingSettings++;
        }

        if (SHRestricted(REST_NOSETFOLDERS) || SHRestricted(REST_NONETWORKCONNECTIONS) )
        {
            DeleteMenu(hStartMenu, IDM_NETCONNECT, MF_BYCOMMAND);
            iMissingSettings++;
        }

        if (!SHGetMachineInfo(GMI_TSCLIENT) || SHRestricted(REST_NOSECURITY))
        {
            DeleteMenu(hStartMenu, IDM_MU_SECURITY, MF_BYCOMMAND);
            iMissingSettings++;     
        }

        // Are all the items missing?
        if (iMissingSettings == CITEMS_SETTINGS)
        {
            // Yes; don't bother showing the menu at all
            DeleteMenu(hStartMenu, IDM_SETTINGS, MF_BYCOMMAND);
        }
    }
    else
    {
    }

    // Find menu.
    if (!_ShowStartMenuSearch())
    {
        DeleteMenu(hStartMenu, IDM_MENU_FIND, MF_BYCOMMAND);
    }

    // Documents menu.
    if (SHRestricted(REST_NORECENTDOCSMENU))
    {
        DeleteMenu(hStartMenu, IDM_RECENT, MF_BYCOMMAND);
    }

    // Favorites menu.
    // Windows 98 shows Favorites unless the user turned it off
    UINT uFavoritesDefault = c_tray.IsWin98Style() ? ROUS_DEFAULTALLOW : ROUS_DEFAULTRESTRICT;
    if (IsRestrictedOrUserSetting(HKEY_CURRENT_USER, REST_NOFAVORITESMENU, TEXT("Advanced"), TEXT("StartMenuFavorites"), ROUS_KEYALLOWS | uFavoritesDefault))
    {
        DeleteMenu(hStartMenu, IDM_FAVORITES, MF_BYCOMMAND);
    }

    if (f98)
    {
        typedef BOOLEAN (WINAPI *Allowed)();
        HMODULE power = LoadLibraryW(L"powrprof.dll");
        Allowed suspend = power ? reinterpret_cast<Allowed>(GetProcAddress(power, "IsPwrSuspendAllowed")) : NULL;
        if (!suspend || !suspend())
        {
            DeleteMenu(hStartMenu, 409, MF_BYCOMMAND);  // Suspend
        }
        CheckMenuItem(hStartMenu, 554, MF_BYCOMMAND | (Win98StartChecked(554) ? MF_CHECKED : MF_UNCHECKED));
        if (SHRestricted(REST_NOSETFOLDERS) || SHRestricted(REST_NOFOLDEROPTIONS))
        {
            DeleteMenu(hStartMenu, 555, MF_BYCOMMAND);  // Folder Options
        }
    }
    else if (c_tray.IsWin98Style())
    {
        _ApplyWin98StartMenu(hStartMenu);
    }

    return hStartMenu;
}



//
//  CHotKey class
//


// constructor
CHotKey::CHotKey() : _cRef(1)
{
}


STDMETHODIMP CHotKey::QueryInterface(REFIID riid, LPVOID * ppvObj)
{
    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IShellHotKey))
    {
        *ppvObj = SAFECAST(this, IShellHotKey *);
    }
    else
    {
        *ppvObj = NULL;
        return E_NOINTERFACE;
    }

    AddRef();
    return NOERROR;
}


STDMETHODIMP_(ULONG) CHotKey::AddRef()
{
    return ++_cRef;
}

STDMETHODIMP_(ULONG) CHotKey::Release()
{
    ASSERT(_cRef > 0);
    _cRef--;

    if( _cRef > 0)
        return _cRef;

    delete this;
    return 0;
}

HRESULT Tray_RegisterHotKey(WORD wHotkey, LPCITEMIDLIST pidlParent, LPCITEMIDLIST pidl)
{
    if (wHotkey)
    {
        int i = c_tray.HotkeyAdd(wHotkey, (LPITEMIDLIST)pidlParent, (LPITEMIDLIST)pidl, TRUE);
        if (i != -1)
        {
            // Register in the context of the tray's thread.
            PostMessage(v_hwndTray, WMTRAY_REGISTERHOTKEY, i, 0);
        }
    }
    return S_OK;
}

/*----------------------------------------------------------
Purpose: IShellHotKey::RegisterHotKey method

*/
STDMETHODIMP CHotKey::RegisterHotKey(IShellFolder * psf, LPCITEMIDLIST pidlParent, LPCITEMIDLIST pidl)
{
    WORD wHotkey;
    HRESULT hr = S_OK;

    wHotkey = _GetHotkeyFromFolderItem(psf, pidl);
    if (wHotkey)
    {
        hr = ::Tray_RegisterHotKey(wHotkey, pidlParent, pidl);
    }
    return hr;
}

STDAPI CHotKey_Create(IShellHotKey ** ppshk)
{
    HRESULT hres = E_OUTOFMEMORY;
    CHotKey * photkey = new CHotKey;

    if (photkey)
    {
        hres = S_OK;
    }

    *ppshk = SAFECAST(photkey, IShellHotKey *);
    return hres;
}
