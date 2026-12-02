#include "pch.h"
#include "cabinet.h"
#include "DesktopP.h"
#include "startids.h"
#include "Desktop.h"
#include "FolderWindow.h"

// ExplorerEx's desktop. The window is "Progman" / "Program Manager", as
// Windows' has always been, so programs looking for the desktop find it. The
// icons are the desktop folder's own view (Windows' DefView); this window is
// the shell browser it lives in and paints the wallpaper behind it.

#define DESKTOP_CLASS   L"Progman"
#define DESKTOP_TITLE   L"Program Manager"


// What the view, and anything else, asks the desktop for, and what it was
// told: each different question once, to the debug output.
static void TraceQuestion(PCWSTR kind, REFGUID what, REFIID riid, HRESULT hr)
{
    static SRWLOCK lock = SRWLOCK_INIT;
    static GUID seen[128][2];
    static UINT cSeen;
    AcquireSRWLockExclusive(&lock);
    for (UINT i = 0; i < cSeen; i++)
    {
        if (IsEqualGUID(seen[i][0], what) && IsEqualGUID(seen[i][1], riid))
        {
            ReleaseSRWLockExclusive(&lock);
            return;
        }
    }
    if (cSeen < ARRAYSIZE(seen))
    {
        seen[cSeen][0] = what;
        seen[cSeen][1] = riid;
        cSeen++;
    }
    ReleaseSRWLockExclusive(&lock);

    WCHAR szWhat[40], szRiid[40], sz[160];
    StringFromGUID2(what, szWhat, ARRAYSIZE(szWhat));
    StringFromGUID2(riid, szRiid, ARRAYSIZE(szRiid));
    StringCchPrintfW(sz, ARRAYSIZE(sz), L"ExplorerEx desktop: %s %s %s -> 0x%08X\n", kind, szWhat, szRiid, hr);
    OutputDebugStringW(sz);
}

class CDesktop : public IShellBrowser, public IServiceProvider
{
public:
    static CDesktop* Create(IDeskTray* pdtray);

    // *** IUnknown ***
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);
    STDMETHODIMP_(ULONG) AddRef();
    STDMETHODIMP_(ULONG) Release();

    // *** IOleWindow ***
    STDMETHODIMP GetWindow(HWND* phwnd);
    STDMETHODIMP ContextSensitiveHelp(BOOL) { return E_NOTIMPL; }

    // *** IShellBrowser ***
    STDMETHODIMP InsertMenusSB(HMENU, LPOLEMENUGROUPWIDTHS) { return E_NOTIMPL; }
    STDMETHODIMP SetMenuSB(HMENU, HOLEMENU, HWND) { return S_OK; }
    STDMETHODIMP RemoveMenusSB(HMENU) { return S_OK; }
    STDMETHODIMP SetStatusTextSB(LPCWSTR) { return S_OK; }
    STDMETHODIMP EnableModelessSB(BOOL) { return S_OK; }
    STDMETHODIMP TranslateAcceleratorSB(MSG*, WORD) { return S_FALSE; }
    STDMETHODIMP BrowseObject(PCUIDLIST_RELATIVE pidl, UINT wFlags);
    STDMETHODIMP GetViewStateStream(DWORD grfMode, IStream** ppstm);
    STDMETHODIMP GetControlWindow(UINT, HWND* phwnd);
    STDMETHODIMP SendControlMsg(UINT, UINT, WPARAM, LPARAM, LRESULT* pret);
    STDMETHODIMP QueryActiveShellView(IShellView** ppshv);
    STDMETHODIMP OnViewWindowActive(IShellView*) { return S_OK; }
    STDMETHODIMP SetToolbarItems(LPTBBUTTONSB, UINT, UINT) { return S_OK; }

    // *** IServiceProvider ***
    STDMETHODIMP QueryService(REFGUID guidService, REFIID riid, void** ppv);
    HRESULT _QueryService(REFGUID guidService, REFIID riid, void** ppv);

    BOOL TranslateViewAccelerator(MSG* pmsg);
    void Destroy();

private:
    CDesktop() : _cRef(1), _hwnd(NULL), _hwndView(NULL), _hwndTray(NULL), _psf(NULL), _psv(NULL), _fRaised(FALSE) {}
    ~CDesktop() {}

    static LRESULT CALLBACK s_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT _WndProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    BOOL _CreateWindow();
    HRESULT _CreateView();
    void _PlaceWindow();
    void _Raise(HWND hwndTray, LPARAM lParam);

    LONG _cRef;
    HWND _hwnd;
    HWND _hwndView;
    HWND _hwndTray;
    IShellFolder* _psf;
    IShellView* _psv;
    BOOL _fRaised;
};

static CDesktop* g_pDesktop;

CDesktop* CDesktop::Create(IDeskTray* pdtray)
{
    CDesktop* pdesk = new (std::nothrow) CDesktop();
    if (!pdesk)
        return NULL;

    if (pdtray)
        pdtray->GetTrayWindow(&pdesk->_hwndTray);

    if (!pdesk->_CreateWindow() || FAILED(pdesk->_CreateView()))
    {
        pdesk->Destroy();
        return NULL;
    }

    // the shell window: User keeps it below everything else
    SetShellWindow(pdesk->_hwnd);
    if (pdtray)
        pdtray->SetDesktopWindow(pdesk->_hwnd);
    ShowWindow(pdesk->_hwnd, SW_SHOW);
    UpdateWindow(pdesk->_hwnd);
    return pdesk;
}

BOOL CDesktop::_CreateWindow()
{
    WNDCLASSEXW wc = { sizeof(wc) };
    if (!GetClassInfoExW(hinstCabinet, DESKTOP_CLASS, &wc))
    {
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = s_WndProc;
        wc.hInstance = hinstCabinet;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_DESKTOP + 1);
        wc.lpszClassName = DESKTOP_CLASS;
        if (!RegisterClassExW(&wc))
            return FALSE;
    }

    _hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, DESKTOP_CLASS, DESKTOP_TITLE,
        WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
        GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN),
        NULL, NULL, hinstCabinet, this);
    return _hwnd != NULL;
}

HRESULT CDesktop::_CreateView()
{
    HRESULT hr = SHGetDesktopFolder(&_psf);
    if (SUCCEEDED(hr))
        hr = _psf->CreateViewObject(_hwnd, IID_PPV_ARGS(&_psv));
    if (SUCCEEDED(hr))
    {
        FOLDERSETTINGS fs = { FVM_ICON,
            FWF_DESKTOP | FWF_TRANSPARENT | FWF_NOCLIENTEDGE | FWF_NOSCROLL | FWF_ALIGNLEFT };
        RECT rc;
        GetClientRect(_hwnd, &rc);
        hr = _psv->CreateViewWindow(NULL, &fs, this, &rc, &_hwndView);
    }
    if (SUCCEEDED(hr))
    {
        IShellView3* psv3;
        BOOL fView3 = SUCCEEDED(_psv->QueryInterface(IID_PPV_ARGS(&psv3)));
        if (fView3)
            psv3->Release();
        WCHAR szInside[64] = L"(nothing)", sz[160];
        HWND hwndInside = FindWindowExW(_hwndView, NULL, NULL, NULL);
        if (hwndInside)
            GetClassNameW(hwndInside, szInside, ARRAYSIZE(szInside));
        StringCchPrintfW(sz, ARRAYSIZE(sz), L"ExplorerEx desktop: view %s IShellView3, holds %s\n",
            fView3 ? L"has" : L"lacks", szInside);
        OutputDebugStringW(sz);
        _psv->UIActivate(SVUIA_ACTIVATE_NOFOCUS);
    }
    return hr;
}


void CDesktop::_PlaceWindow()
{
    SetWindowPos(_hwnd, NULL,
        GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
        GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN),
        SWP_NOZORDER | SWP_NOACTIVATE);
}

// The taskbar's Show Desktop: raised, the desktop goes over the windows; lowered,
// back under them. The taskbar is told which, as it asked.
void CDesktop::_Raise(HWND hwndTray, LPARAM lParam)
{
    if (lParam != DTRF_QUERY)
    {
        _fRaised = !(lParam & DTRF_LOWER);
        SetWindowPos(_hwnd, _fRaised ? HWND_TOP : HWND_BOTTOM, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (_fRaised)
            SetForegroundWindow(_hwnd);
    }
    if (hwndTray)
        PostMessage(hwndTray, TM_DESKTOPSTATE, 0, _fRaised ? DTRF_RAISE : DTRF_LOWER);
}

LRESULT CALLBACK CDesktop::s_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CDesktop* pdesk;
    if (uMsg == WM_NCCREATE)
    {
        pdesk = static_cast<CDesktop*>(reinterpret_cast<CREATESTRUCT*>(lParam)->lpCreateParams);
        pdesk->_hwnd = hwnd;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pdesk));
    }
    else
    {
        pdesk = reinterpret_cast<CDesktop*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }
    return pdesk ? pdesk->_WndProc(uMsg, wParam, lParam) : DefWindowProc(hwnd, uMsg, wParam, lParam);
}

LRESULT CDesktop::_WndProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_ERASEBKGND:
        PaintDesktop(reinterpret_cast<HDC>(wParam));
        return 1;

    // The icons are drawn transparently: the view asks for the wallpaper behind
    // them, or icons that move leave their old pictures behind.
    case WM_PRINTCLIENT:
        PaintDesktop(reinterpret_cast<HDC>(wParam));
        return 0;

    case WM_SIZE:
        if (_hwndView)
            SetWindowPos(_hwndView, NULL, 0, 0, LOWORD(lParam), HIWORD(lParam), SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;

    case WM_DISPLAYCHANGE:
        _PlaceWindow();
        break;

    case WM_SETTINGCHANGE:
        if (wParam == SPI_SETWORKAREA || wParam == SPI_SETDESKWALLPAPER)
        {
            _PlaceWindow();
            InvalidateRect(_hwnd, NULL, TRUE);
            if (_hwndView)
                RedrawWindow(_hwndView, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        }
        // fall through: the view wants these too
    case WM_SYSCOLORCHANGE:
        if (_hwndView)
            SendMessage(_hwndView, uMsg, wParam, lParam);
        break;

    case WM_CLOSE:
        // Alt+F4 on the desktop: the taskbar's Shut Down
        if (_hwndTray)
            PostMessage(_hwndTray, WM_COMMAND, IDM_EXITWIN, 0);
        return 0;

    case WM_DESTROY:
        if (_psv)
        {
            _psv->UIActivate(SVUIA_DEACTIVATE);
            _psv->DestroyViewWindow();
        }
        _hwndView = NULL;
        break;

    case WM_NCDESTROY:
        SetWindowLongPtr(_hwnd, GWLP_USERDATA, 0);
        _hwnd = NULL;
        break;

    case DTM_RAISE:
        _Raise(reinterpret_cast<HWND>(wParam), lParam);
        return 0;

    case DTM_SAVESTATE:
        if (_psv)
            _psv->SaveViewState();
        return 0;

    case DTM_UPDATENOW:
        if (_psv)
            _psv->Refresh();
        return 0;

    case DTM_STARTWAIT:
    case DTM_ENDWAIT:
    case DTM_UIACTIVATEIO:
    case DTM_ONFOCUSCHANGEIS:
        return 0;
    }
    if (uMsg >= WM_USER)
    {
        static UINT seen[64], cSeen;
        UINT i = 0;
        while (i < cSeen && seen[i] != uMsg)
            i++;
        if (i == cSeen && cSeen < ARRAYSIZE(seen))
        {
            seen[cSeen++] = uMsg;
            WCHAR szName[64] = L"", sz[128];
            if (uMsg >= 0xC000)
                GetClipboardFormatNameW(uMsg, szName, ARRAYSIZE(szName));
            StringCchPrintfW(sz, ARRAYSIZE(sz), L"ExplorerEx desktop: unhandled message 0x%04X %s\n", uMsg, szName);
            OutputDebugStringW(sz);
        }
    }
    return DefWindowProc(_hwnd, uMsg, wParam, lParam);
}

void CDesktop::Destroy()
{
    if (_hwnd)
        DestroyWindow(_hwnd);
    if (_psv)
    {
        _psv->Release();
        _psv = NULL;
    }
    if (_psf)
    {
        _psf->Release();
        _psf = NULL;
    }
    Release();
}

BOOL CDesktop::TranslateViewAccelerator(MSG* pmsg)
{
    return _psv && _hwndView && (pmsg->hwnd == _hwndView || IsChild(_hwndView, pmsg->hwnd)) &&
        _psv->TranslateAccelerator(pmsg) == S_OK;
}

// *** IUnknown ***

HRESULT CDesktop::QueryInterface(REFIID riid, void** ppv)
{
    static const QITAB qit[] =
    {
        QITABENT(CDesktop, IShellBrowser),
        QITABENTMULTI(CDesktop, IOleWindow, IShellBrowser),
        QITABENT(CDesktop, IServiceProvider),
        { 0 },
    };
    HRESULT hr = QISearch(this, qit, riid, ppv);
    TraceQuestion(L"QueryInterface", GUID_NULL, riid, hr);
    return hr;
}

ULONG CDesktop::AddRef()
{
    return InterlockedIncrement(&_cRef);
}

ULONG CDesktop::Release()
{
    ULONG cRef = InterlockedDecrement(&_cRef);
    if (!cRef)
        delete this;
    return cRef;
}

// *** IOleWindow / IShellBrowser ***

HRESULT CDesktop::GetWindow(HWND* phwnd)
{
    *phwnd = _hwnd;
    return _hwnd ? S_OK : E_FAIL;
}

// The desktop never browses away from itself: what the view opens, opens in a
// window of its own.
HRESULT CDesktop::BrowseObject(PCUIDLIST_RELATIVE pidl, UINT wFlags)
{
    if (!pidl || (wFlags & (SBSP_PARENT | SBSP_NAVIGATEBACK | SBSP_NAVIGATEFORWARD)))
        return E_FAIL;

    // the desktop is the root: its relative and absolute IDs are the same
    if (SUCCEEDED(ExplorerExOpenFolder(reinterpret_cast<PCIDLIST_ABSOLUTE>(pidl), (wFlags & SBSP_EXPLOREMODE) != 0)))
        return S_OK;

    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    sei.fMask = SEE_MASK_IDLIST;
    sei.hwnd = _hwnd;
    sei.lpVerb = (wFlags & SBSP_EXPLOREMODE) ? L"explore" : NULL;
    sei.lpIDList = const_cast<void*>(static_cast<const void*>(pidl));
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

// The desktop view keeps its icon layout where Windows' own desktop does: with
// no stream from the browser, DefView uses its standard per-user view state
// for the desktop, so icons stay where they were under Windows' shell.
HRESULT CDesktop::GetViewStateStream(DWORD, IStream** ppstm)
{
    *ppstm = NULL;
    return E_NOTIMPL;
}

HRESULT CDesktop::GetControlWindow(UINT, HWND* phwnd)
{
    *phwnd = NULL;
    return E_NOTIMPL;   // no toolbar, status bar or tree
}

HRESULT CDesktop::SendControlMsg(UINT, UINT, WPARAM, LPARAM, LRESULT* pret)
{
    if (pret)
        *pret = 0;
    return S_OK;
}

HRESULT CDesktop::QueryActiveShellView(IShellView** ppshv)
{
    *ppshv = _psv;
    if (!_psv)
        return E_FAIL;
    _psv->AddRef();
    return S_OK;
}

// *** IServiceProvider ***

HRESULT CDesktop::QueryService(REFGUID guidService, REFIID riid, void** ppv)
{
    HRESULT hr = _QueryService(guidService, riid, ppv);
    TraceQuestion(L"QueryService", guidService, riid, hr);
    return hr;
}

HRESULT CDesktop::_QueryService(REFGUID guidService, REFIID riid, void** ppv)
{
    // SID_SShellDesktop (shlguid.h) names the desktop's browser. Answering it
    // alone does not make Windows' view draw as the desktop (tested on a real
    // machine); what else it asks is in the debug output (TraceQuestion).
    if (IsEqualGUID(guidService, SID_SShellBrowser) || IsEqualGUID(guidService, SID_STopLevelBrowser) ||
        IsEqualGUID(guidService, SID_SShellDesktop))
        return QueryInterface(riid, ppv);
    *ppv = NULL;
    return E_NOINTERFACE;
}

// *** What ExplorerEx and its loader call ***

HANDLE ExplorerExCreateDesktop(IDeskTray* pdtray)
{
    if (!g_pDesktop)
        g_pDesktop = CDesktop::Create(pdtray);
    return reinterpret_cast<HANDLE>(g_pDesktop);
}

EXTERN_C DESKTOP_EXPORT BOOL WINAPI ExplorerExIsDesktop(HANDLE hDesktop)
{
    return hDesktop && hDesktop == reinterpret_cast<HANDLE>(g_pDesktop);
}

EXTERN_C DESKTOP_EXPORT BOOL WINAPI ExplorerExDesktopMessageLoop(HANDLE hDesktop)
{
    if (!ExplorerExIsDesktop(hDesktop))
        return FALSE;

    CDesktop* pdesk = reinterpret_cast<CDesktop*>(hDesktop);
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) > 0)
    {
        if (pdesk->TranslateViewAccelerator(&msg))
            continue;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    g_pDesktop = NULL;
    pdesk->Destroy();
    return TRUE;
}
