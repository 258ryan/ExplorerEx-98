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
#define VIEWSTATE_KEY   L"Software\\ExplorerEx\\Desktop"
#define WMP_HOOKICONS   (WM_APP + 1)
#define WMP_ENDARRANGE  (WM_APP + 2)

// The view and its icon list draw transparently, over whatever is behind them.
// Nothing behind them repaints when an icon moves, so each paints the wallpaper
// itself when its background is erased; otherwise moved icons leave their old
// pictures on the desktop.
static LRESULT CALLBACK WallpaperBehindProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    switch (uMsg)
    {
    case WM_ERASEBKGND:
        PaintDesktop(reinterpret_cast<HDC>(wParam));
        return 1;
    case WM_PRINTCLIENT:
        if (lParam & PRF_ERASEBKGND)
            PaintDesktop(reinterpret_cast<HDC>(wParam));
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, WallpaperBehindProc, id);
        break;
    }
    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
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
    void _HookIcons();
    void _ArrangeIfNew();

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
            FWF_DESKTOP | FWF_TRANSPARENT | FWF_NOCLIENTEDGE | FWF_NOSCROLL | FWF_ALIGNLEFT | FWF_SNAPTOGRID };
        RECT rc;
        GetClientRect(_hwnd, &rc);
        hr = _psv->CreateViewWindow(NULL, &fs, this, &rc, &_hwndView);
    }
    if (SUCCEEDED(hr))
    {
        _psv->UIActivate(SVUIA_ACTIVATE_NOFOCUS);
        _ArrangeIfNew();
        _HookIcons();
        PostMessage(_hwnd, WMP_HOOKICONS, 0, 0);    // and again once the view has settled
    }
    return hr;
}

// With no positions of ExplorerEx's own saved yet, the view places icons from
// whatever it finds, and they land on top of one another. The first time, it
// lays them out in a grid (auto arrange, briefly); after that the user's
// positions are kept.
void CDesktop::_ArrangeIfNew()
{
    DWORD cb = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, VIEWSTATE_KEY, L"ViewState", RRF_RT_REG_BINARY, NULL, NULL, &cb) == ERROR_SUCCESS && cb)
        return;
    IFolderView2* pfv;
    if (SUCCEEDED(_psv->QueryInterface(IID_PPV_ARGS(&pfv))))
    {
        pfv->SetCurrentFolderFlags(FWF_AUTOARRANGE, FWF_AUTOARRANGE);
        pfv->Release();
        SetTimer(_hwnd, WMP_ENDARRANGE, 3000, NULL);    // once the items are in
    }
}

void CDesktop::_HookIcons()
{
    if (!_hwndView)
        return;
    SetWindowSubclass(_hwndView, WallpaperBehindProc, 1, 0);
    for (HWND hwnd = FindWindowExW(_hwndView, NULL, NULL, NULL); hwnd; hwnd = FindWindowExW(_hwndView, hwnd, NULL, NULL))
        SetWindowSubclass(hwnd, WallpaperBehindProc, 1, 0);
    RedrawWindow(_hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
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
        _HookIcons();
        return 0;

    case WMP_HOOKICONS:
        _HookIcons();
        return 0;

    case WM_TIMER:
        if (wParam == WMP_ENDARRANGE)
        {
            KillTimer(_hwnd, WMP_ENDARRANGE);
            IFolderView2* pfv;
            if (_psv && SUCCEEDED(_psv->QueryInterface(IID_PPV_ARGS(&pfv))))
            {
                pfv->SetCurrentFolderFlags(FWF_AUTOARRANGE, 0);
                pfv->Release();
                _psv->SaveViewState();
            }
            return 0;
        }
        break;

    case DTM_STARTWAIT:
    case DTM_ENDWAIT:
    case DTM_UIACTIVATEIO:
    case DTM_ONFOCUSCHANGEIS:
        return 0;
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
    return QISearch(this, qit, riid, ppv);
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

HRESULT CDesktop::GetViewStateStream(DWORD grfMode, IStream** ppstm)
{
    *ppstm = SHOpenRegStream2W(HKEY_CURRENT_USER, VIEWSTATE_KEY, L"ViewState", grfMode);
    return *ppstm ? S_OK : E_FAIL;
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
    if (IsEqualGUID(guidService, SID_SShellBrowser) || IsEqualGUID(guidService, SID_STopLevelBrowser))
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
