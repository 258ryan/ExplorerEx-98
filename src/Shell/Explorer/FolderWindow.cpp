#include "pch.h"
#include "cabinet.h"
#include "FolderWindow.h"
#include "FolderOpen.h"
#include <shldisp.h>     // IAutoComplete2

// ExplorerEx's folder window. The frame is the shell browser (IShellBrowser)
// that the folder's own view lives in; menus are merged with the view's in the
// way Windows' shell defines (InsertMenusSB / SetMenuSB and the FCIDM_ ranges),
// so the view adds its own File, Edit and View commands.

#define FOLDER_CLASS        L"CabinetWClass"
#define FOLDER_KEY          L"Software\\ExplorerEx\\FolderWindow"
#define CX_SPLITTER         4
#define CX_TREE_DEFAULT     200
#define CX_TREE_MIN         60

// The frame's own commands, in the browser's range (the view's is below 0x8000)
#define IDC_REBAR           (FCIDM_BROWSERFIRST + 0x100)
#define IDC_TOOLBAR         (FCIDM_BROWSERFIRST + 0x101)
#define IDC_ADDRESS         (FCIDM_BROWSERFIRST + 0x102)
#define IDC_STATUS          (FCIDM_BROWSERFIRST + 0x103)

#define IDM_FW_CLOSE        (FCIDM_BROWSERFIRST + 0x110)
#define IDM_FW_BACK         (FCIDM_BROWSERFIRST + 0x111)
#define IDM_FW_FORWARD      (FCIDM_BROWSERFIRST + 0x112)
#define IDM_FW_UP           (FCIDM_BROWSERFIRST + 0x113)
#define IDM_FW_CUT          (FCIDM_BROWSERFIRST + 0x114)
#define IDM_FW_COPY         (FCIDM_BROWSERFIRST + 0x115)
#define IDM_FW_PASTE        (FCIDM_BROWSERFIRST + 0x116)
#define IDM_FW_DELETE       (FCIDM_BROWSERFIRST + 0x117)
#define IDM_FW_PROPERTIES   (FCIDM_BROWSERFIRST + 0x118)
#define IDM_FW_TOOLBAR      (FCIDM_BROWSERFIRST + 0x119)
#define IDM_FW_ADDRESSBAR   (FCIDM_BROWSERFIRST + 0x11A)
#define IDM_FW_STATUSBAR    (FCIDM_BROWSERFIRST + 0x11B)
#define IDM_FW_ABOUT        (FCIDM_BROWSERFIRST + 0x11C)
#define IDM_FW_BAR_SEARCH   (FCIDM_BROWSERFIRST + 0x120)
#define IDM_FW_BAR_FAVORITES (FCIDM_BROWSERFIRST + 0x121)
#define IDM_FW_BAR_HISTORY  (FCIDM_BROWSERFIRST + 0x122)
#define IDM_FW_BAR_FOLDERS  (FCIDM_BROWSERFIRST + 0x123)
#define IDM_FW_BAR_CLOSE    (FCIDM_BROWSERFIRST + 0x124)
#define IDM_FW_SEARCH_NOW   (FCIDM_BROWSERFIRST + 0x125)
#define IDC_SEARCHEDIT      (FCIDM_BROWSERFIRST + 0x126)

// The Explorer bars, in the order of View > Explorer Bar
enum EXPLORERBAR { BAR_NONE, BAR_SEARCH, BAR_FAVORITES, BAR_HISTORY, BAR_FOLDERS };

#define BAND_TOOLBAR        0
#define BAND_ADDRESS        1

enum NAVIGATE { NAV_NEW, NAV_BACK, NAV_FORWARD };

class CFolderWindow : public IShellBrowser, public IServiceProvider, public INameSpaceTreeControlEvents
{
public:
    CFolderWindow();

    BOOL Create(PCIDLIST_ABSOLUTE pidl, BOOL fExplore);
    BOOL PreTranslate(MSG* pmsg);

    // *** IUnknown ***
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);
    STDMETHODIMP_(ULONG) AddRef();
    STDMETHODIMP_(ULONG) Release();

    // *** IOleWindow ***
    STDMETHODIMP GetWindow(HWND* phwnd);
    STDMETHODIMP ContextSensitiveHelp(BOOL) { return E_NOTIMPL; }

    // *** IShellBrowser ***
    STDMETHODIMP InsertMenusSB(HMENU hmenuShared, LPOLEMENUGROUPWIDTHS lpMenuWidths);
    STDMETHODIMP SetMenuSB(HMENU hmenuShared, HOLEMENU, HWND);
    STDMETHODIMP RemoveMenusSB(HMENU hmenuShared);
    STDMETHODIMP SetStatusTextSB(LPCWSTR pszText);
    STDMETHODIMP EnableModelessSB(BOOL) { return S_OK; }
    STDMETHODIMP TranslateAcceleratorSB(MSG*, WORD) { return S_FALSE; }
    STDMETHODIMP BrowseObject(PCUIDLIST_RELATIVE pidl, UINT wFlags);
    STDMETHODIMP GetViewStateStream(DWORD, IStream** ppstm) { *ppstm = NULL; return E_NOTIMPL; }
    STDMETHODIMP GetControlWindow(UINT id, HWND* phwnd);
    STDMETHODIMP SendControlMsg(UINT id, UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT* pret);
    STDMETHODIMP QueryActiveShellView(IShellView** ppshv);
    STDMETHODIMP OnViewWindowActive(IShellView*) { return S_OK; }
    STDMETHODIMP SetToolbarItems(LPTBBUTTONSB, UINT, UINT) { return S_OK; }

    // *** IServiceProvider ***
    STDMETHODIMP QueryService(REFGUID guidService, REFIID riid, void** ppv);

    // *** INameSpaceTreeControlEvents: the Folders pane ***
    STDMETHODIMP OnItemClick(IShellItem* psi, NSTCEHITTEST hit, NSTCECLICKTYPE click);
    STDMETHODIMP OnPropertyItemCommit(IShellItem*) { return S_FALSE; }
    STDMETHODIMP OnItemStateChanging(IShellItem*, NSTCITEMSTATE, NSTCITEMSTATE) { return S_OK; }
    STDMETHODIMP OnItemStateChanged(IShellItem*, NSTCITEMSTATE, NSTCITEMSTATE) { return S_OK; }
    STDMETHODIMP OnSelectionChanged(IShellItemArray* psiaSelection);
    STDMETHODIMP OnKeyboardInput(UINT, WPARAM, LPARAM) { return S_FALSE; }
    STDMETHODIMP OnBeforeExpand(IShellItem*) { return S_OK; }
    STDMETHODIMP OnAfterExpand(IShellItem*) { return S_OK; }
    STDMETHODIMP OnBeginLabelEdit(IShellItem*) { return S_OK; }
    STDMETHODIMP OnEndLabelEdit(IShellItem*) { return S_OK; }
    STDMETHODIMP OnGetToolTip(IShellItem*, LPWSTR, int) { return E_NOTIMPL; }
    STDMETHODIMP OnBeforeItemDelete(IShellItem*) { return E_NOTIMPL; }
    STDMETHODIMP OnItemAdded(IShellItem*, BOOL) { return E_NOTIMPL; }
    STDMETHODIMP OnItemDeleted(IShellItem*, BOOL) { return E_NOTIMPL; }
    STDMETHODIMP OnBeforeContextMenu(IShellItem*, REFIID, void** ppv) { *ppv = NULL; return E_NOTIMPL; }
    STDMETHODIMP OnAfterContextMenu(IShellItem*, IContextMenu*, REFIID, void** ppv) { *ppv = NULL; return E_NOTIMPL; }
    STDMETHODIMP OnBeforeStateImageChange(IShellItem*) { return S_OK; }
    STDMETHODIMP OnGetDefaultIconIndex(IShellItem*, int*, int*) { return E_NOTIMPL; }

private:
    ~CFolderWindow();

    static LRESULT CALLBACK s_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT _WndProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _CreateBars();
    void _AddMenus(HMENU hmenu);
    void _Layout();
    RECT _ViewRect();
    HRESULT _Navigate(PCIDLIST_ABSOLUTE pidl, NAVIGATE how);
    void _GoBack(int delta);
    void _GoUp();
    void _GoToAddress(LPCWSTR pszTyped);
    void _UpdateFrame();
    void _InvokeOnView(LPCSTR pszVerb, BOOL fBackground);
    void _ShowBand(UINT band, BOOL fShow);
    BOOL _IsBandShown(UINT band);
    void _OnCommand(UINT id, WPARAM wParam, LPARAM lParam);
    void _OnInitMenuPopup(HMENU hmenu);
    BOOL _FocusInAddress();
    void _ShowBar(EXPLORERBAR bar);
    void _CloseBar();
    void _LayoutBar(const RECT& rcBar);
    void _CreateTree(EXPLORERBAR bar);
    void _DestroyTree();
    void _SyncTree();
    void _Search();
    BOOL _FocusInBar();
    void _LoadPlacement();
    void _SavePlacement();

    LONG _cRef;
    HWND _hwnd;
    HWND _hwndRebar;
    HWND _hwndToolbar;
    HWND _hwndAddress;
    HWND _hwndStatus;
    HWND _hwndView;
    IShellView* _psv;
    HMENU _hmenuFrame;          // the frame's own menu bar, while the view has none merged
    HICON _hiconSmall;
    HICON _hiconLarge;
    PIDLIST_ABSOLUTE _pidl;     // the folder shown
    std::vector<PIDLIST_ABSOLUTE> _history;
    size_t _iHistory;
    BOOL _fExplore;
    INameSpaceTreeControl* _pnstc;  // the Folders pane, in Explore mode
    HWND _hwndTree;
    DWORD _dwTreeCookie;
    int _cxTree;
    BOOL _fSyncingTree;             // the tree is being moved to the folder shown
    BOOL _fDragSplitter;
    EXPLORERBAR _bar;               // the Explorer bar shown on the left, if any
    HWND _hwndBarTitle;
    HWND _hwndBarClose;
    HWND _hwndSearchLabel;
    HWND _hwndSearchEdit;
    HWND _hwndSearchGo;
    HFONT _hfontMarlett;            // the close button's cross
};

CFolderWindow::CFolderWindow() :
    _cRef(1), _hwnd(NULL), _hwndRebar(NULL), _hwndToolbar(NULL), _hwndAddress(NULL), _hwndStatus(NULL),
    _hwndView(NULL), _psv(NULL), _hmenuFrame(NULL), _hiconSmall(NULL), _hiconLarge(NULL), _pidl(NULL),
    _iHistory(0), _fExplore(FALSE), _pnstc(NULL), _hwndTree(NULL), _dwTreeCookie(0),
    _cxTree(CX_TREE_DEFAULT), _fSyncingTree(FALSE), _fDragSplitter(FALSE), _bar(BAR_NONE),
    _hwndBarTitle(NULL), _hwndBarClose(NULL), _hwndSearchLabel(NULL), _hwndSearchEdit(NULL), _hwndSearchGo(NULL),
    _hfontMarlett(NULL)
{
}

CFolderWindow::~CFolderWindow()
{
    for (PIDLIST_ABSOLUTE pidl : _history)
        ILFree(pidl);
    ILFree(_pidl);
    if (_hiconSmall)
        DestroyIcon(_hiconSmall);
    if (_hiconLarge)
        DestroyIcon(_hiconLarge);
}

BOOL CFolderWindow::Create(PCIDLIST_ABSOLUTE pidl, BOOL fExplore)
{
    _fExplore = fExplore;

    WNDCLASSEXW wc = { sizeof(wc) };
    if (!GetClassInfoExW(hinstCabinet, FOLDER_CLASS, &wc))
    {
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = s_WndProc;
        wc.hInstance = hinstCabinet;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_3DFACE + 1);
        wc.lpszClassName = FOLDER_CLASS;
        if (!RegisterClassExW(&wc))
            return FALSE;
    }

    _hmenuFrame = CreateMenu();
    if (_hmenuFrame)
        _AddMenus(_hmenuFrame);

    if (!CreateWindowExW(WS_EX_WINDOWEDGE, FOLDER_CLASS, L"", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, NULL, _hmenuFrame, hinstCabinet, this))
    {
        if (_hmenuFrame)
            DestroyMenu(_hmenuFrame);
        _hmenuFrame = NULL;
        return FALSE;
    }

    _CreateBars();
    _LoadPlacement();
    if (_fExplore)
        _ShowBar(BAR_FOLDERS);
    if (FAILED(_Navigate(pidl, NAV_NEW)))
    {
        DestroyWindow(_hwnd);
        return FALSE;
    }
    ShowWindow(_hwnd, SW_SHOWNORMAL);
    UpdateWindow(_hwnd);
    return TRUE;
}

// *** the bars ***

void CFolderWindow::_CreateBars()
{
    _hwndRebar = CreateWindowExW(WS_EX_TOOLWINDOW, REBARCLASSNAMEW, NULL,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | RBS_VARHEIGHT | RBS_BANDBORDERS |
        RBS_DBLCLKTOGGLE | CCS_NODIVIDER,
        0, 0, 0, 0, _hwnd, (HMENU)(UINT_PTR)IDC_REBAR, hinstCabinet, NULL);

    // Standard Buttons, with comctl32's own pictures
    _hwndToolbar = CreateWindowExW(0, TOOLBARCLASSNAMEW, NULL,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TBSTYLE_FLAT | TBSTYLE_TOOLTIPS |
        CCS_NODIVIDER | CCS_NORESIZE | CCS_NOPARENTALIGN,
        0, 0, 0, 0, _hwndRebar, (HMENU)(UINT_PTR)IDC_TOOLBAR, hinstCabinet, NULL);
    if (_hwndToolbar)
    {
        SendMessage(_hwndToolbar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
        TBADDBITMAP bitmaps = { HINST_COMMCTRL, IDB_HIST_SMALL_COLOR };
        int iHist = (int)SendMessage(_hwndToolbar, TB_ADDBITMAP, 0, (LPARAM)&bitmaps);
        bitmaps.nID = IDB_STD_SMALL_COLOR;
        int iStd = (int)SendMessage(_hwndToolbar, TB_ADDBITMAP, 0, (LPARAM)&bitmaps);
        bitmaps.nID = IDB_VIEW_SMALL_COLOR;
        int iView = (int)SendMessage(_hwndToolbar, TB_ADDBITMAP, 0, (LPARAM)&bitmaps);

        // the labels are the buttons' tooltips (no text rows)
        const TBBUTTON buttons[] =
        {
            { iHist + HIST_BACK,         IDM_FW_BACK,       0,               BTNS_BUTTON, {0}, 0, (INT_PTR)L"Back" },
            { iHist + HIST_FORWARD,      IDM_FW_FORWARD,    0,               BTNS_BUTTON, {0}, 0, (INT_PTR)L"Forward" },
            { iView + VIEW_PARENTFOLDER, IDM_FW_UP,         0,               BTNS_BUTTON, {0}, 0, (INT_PTR)L"Up" },
            { 0,                         0,                 TBSTATE_ENABLED, BTNS_SEP,    {0}, 0, 0 },
            { iStd + STD_FIND,           IDM_FW_BAR_SEARCH, TBSTATE_ENABLED, BTNS_CHECK,  {0}, 0, (INT_PTR)L"Search" },
            { 0,                         0,                 TBSTATE_ENABLED, BTNS_SEP,    {0}, 0, 0 },
            { iStd + STD_CUT,            IDM_FW_CUT,        TBSTATE_ENABLED, BTNS_BUTTON, {0}, 0, (INT_PTR)L"Cut" },
            { iStd + STD_COPY,           IDM_FW_COPY,       TBSTATE_ENABLED, BTNS_BUTTON, {0}, 0, (INT_PTR)L"Copy" },
            { iStd + STD_PASTE,          IDM_FW_PASTE,      TBSTATE_ENABLED, BTNS_BUTTON, {0}, 0, (INT_PTR)L"Paste" },
            { 0,                         0,                 TBSTATE_ENABLED, BTNS_SEP,    {0}, 0, 0 },
            { iStd + STD_DELETE,         IDM_FW_DELETE,     TBSTATE_ENABLED, BTNS_BUTTON, {0}, 0, (INT_PTR)L"Delete" },
            { iStd + STD_PROPERTIES,     IDM_FW_PROPERTIES, TBSTATE_ENABLED, BTNS_BUTTON, {0}, 0, (INT_PTR)L"Properties" },
        };
        SendMessage(_hwndToolbar, TB_ADDBUTTONS, ARRAYSIZE(buttons), (LPARAM)buttons);
        SendMessage(_hwndToolbar, TB_SETMAXTEXTROWS, 0, 0);
        SendMessage(_hwndToolbar, TB_AUTOSIZE, 0, 0);

        SIZE size = {};
        SendMessage(_hwndToolbar, TB_GETMAXSIZE, 0, (LPARAM)&size);
        REBARBANDINFOW band = { sizeof(band) };
        band.fMask = RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE | RBBIM_SIZE | RBBIM_ID;
        band.fStyle = RBBS_CHILDEDGE | RBBS_GRIPPERALWAYS;
        band.hwndChild = _hwndToolbar;
        band.cxMinChild = 0;
        band.cyMinChild = size.cy;
        band.cx = size.cx;
        band.wID = BAND_TOOLBAR;
        SendMessage(_hwndRebar, RB_INSERTBANDW, (WPARAM)-1, (LPARAM)&band);
    }

    // Address bar, on a row of its own as in Windows 98
    _hwndAddress = CreateWindowExW(0, WC_COMBOBOXEXW, NULL,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL,
        0, 0, 200, 250, _hwndRebar, (HMENU)(UINT_PTR)IDC_ADDRESS, hinstCabinet, NULL);
    if (_hwndAddress)
    {
        SHFILEINFOW sfi = {};
        HIMAGELIST himl = (HIMAGELIST)SHGetFileInfoW(L"C:\\", 0, &sfi, sizeof(sfi),
            SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
        if (himl)
            SendMessage(_hwndAddress, CBEM_SETIMAGELIST, 0, (LPARAM)himl);

        // Windows' own completion of paths and folder names
        HWND hwndEdit = (HWND)SendMessage(_hwndAddress, CBEM_GETEDITCONTROL, 0, 0);
        IAutoComplete2* pac;
        if (hwndEdit && SUCCEEDED(CoCreateInstance(CLSID_AutoComplete, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pac))))
        {
            IUnknown* punkList;
            if (SUCCEEDED(CoCreateInstance(CLSID_ACListISF, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&punkList))))
            {
                if (SUCCEEDED(pac->Init(hwndEdit, punkList, NULL, NULL)))
                    pac->SetOptions(ACO_AUTOSUGGEST);
                punkList->Release();
            }
            pac->Release();
        }

        RECT rcCombo = {};
        HWND hwndCombo = (HWND)SendMessage(_hwndAddress, CBEM_GETCOMBOCONTROL, 0, 0);
        GetWindowRect(hwndCombo ? hwndCombo : _hwndAddress, &rcCombo);
        REBARBANDINFOW band = { sizeof(band) };
        band.fMask = RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE | RBBIM_TEXT | RBBIM_ID;
        band.fStyle = RBBS_BREAK | RBBS_CHILDEDGE | RBBS_GRIPPERALWAYS;
        band.lpText = const_cast<LPWSTR>(L"Address");
        band.hwndChild = _hwndAddress;
        band.cxMinChild = 100;
        band.cyMinChild = rcCombo.bottom - rcCombo.top;
        band.wID = BAND_ADDRESS;
        SendMessage(_hwndRebar, RB_INSERTBANDW, (WPARAM)-1, (LPARAM)&band);
    }

    _hwndStatus = CreateWindowExW(0, STATUSCLASSNAMEW, NULL,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | SBARS_SIZEGRIP,
        0, 0, 0, 0, _hwnd, (HMENU)(UINT_PTR)IDC_STATUS, hinstCabinet, NULL);
}

// File, Edit, View, Go and Help, with the frame's own commands; the view adds
// its commands to them by their FCIDM_MENU_ IDs.
void CFolderWindow::_AddMenus(HMENU hmenu)
{
    struct POPUP { UINT id; LPCWSTR name; };
    static const POPUP popups[] =
    {
        { FCIDM_MENU_FILE,    L"&File" },
        { FCIDM_MENU_EDIT,    L"&Edit" },
        { FCIDM_MENU_VIEW,    L"&View" },
        { FCIDM_MENU_EXPLORE, L"&Go" },
        { FCIDM_MENU_HELP,    L"&Help" },
    };
    for (const POPUP& popup : popups)
    {
        HMENU hmenuPopup = CreatePopupMenu();
        if (!hmenuPopup)
            continue;
        switch (popup.id)
        {
        case FCIDM_MENU_FILE:
            AppendMenuW(hmenuPopup, MF_STRING, IDM_FW_CLOSE, L"&Close");
            break;
        case FCIDM_MENU_VIEW:
            if (HMENU hmenuBars = CreatePopupMenu())
            {
                AppendMenuW(hmenuBars, MF_STRING, IDM_FW_BAR_SEARCH, L"&Search\tCtrl+E");
                AppendMenuW(hmenuBars, MF_STRING, IDM_FW_BAR_FAVORITES, L"&Favorites");
                AppendMenuW(hmenuBars, MF_STRING, IDM_FW_BAR_HISTORY, L"&History");
                AppendMenuW(hmenuBars, MF_STRING, IDM_FW_BAR_FOLDERS, L"F&olders");
                AppendMenuW(hmenuPopup, MF_POPUP, (UINT_PTR)hmenuBars, L"&Explorer Bar");
            }
            AppendMenuW(hmenuPopup, MF_STRING, IDM_FW_TOOLBAR, L"&Toolbar");
            AppendMenuW(hmenuPopup, MF_STRING, IDM_FW_ADDRESSBAR, L"&Address Bar");
            AppendMenuW(hmenuPopup, MF_STRING, IDM_FW_STATUSBAR, L"Status &Bar");
            AppendMenuW(hmenuPopup, MF_SEPARATOR, FCIDM_MENU_VIEW_SEP_OPTIONS, NULL);
            break;
        case FCIDM_MENU_EXPLORE:
            AppendMenuW(hmenuPopup, MF_STRING, IDM_FW_BACK, L"&Back\tAlt+Left Arrow");
            AppendMenuW(hmenuPopup, MF_STRING, IDM_FW_FORWARD, L"&Forward\tAlt+Right Arrow");
            AppendMenuW(hmenuPopup, MF_STRING, IDM_FW_UP, L"&Up One Level\tBackspace");
            break;
        case FCIDM_MENU_HELP:
            AppendMenuW(hmenuPopup, MF_STRING, IDM_FW_ABOUT, L"&About Windows");
            break;
        }
        MENUITEMINFOW mii = { sizeof(mii) };
        mii.fMask = MIIM_ID | MIIM_SUBMENU | MIIM_STRING;
        mii.wID = popup.id;
        mii.hSubMenu = hmenuPopup;
        mii.dwTypeData = const_cast<LPWSTR>(popup.name);
        InsertMenuItemW(hmenu, GetMenuItemCount(hmenu), TRUE, &mii);
    }
}

void CFolderWindow::_Layout()
{
    if (!_hwnd)
        return;
    RECT rc = _ViewRect();
    if (_bar != BAR_NONE)
    {
        RECT rcBar = { 0, rc.top, rc.left - CX_SPLITTER, rc.bottom };
        _LayoutBar(rcBar);
    }
    if (_hwndView)
        SetWindowPos(_hwndView, NULL, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
            SWP_NOZORDER | SWP_NOACTIVATE);
}

RECT CFolderWindow::_ViewRect()
{
    RECT rc;
    GetClientRect(_hwnd, &rc);
    if (_hwndRebar && IsWindowVisible(_hwndRebar))
    {
        SendMessage(_hwndRebar, WM_SIZE, 0, 0);
        RECT rcBar;
        GetWindowRect(_hwndRebar, &rcBar);
        rc.top += rcBar.bottom - rcBar.top;
    }
    if (_hwndStatus && IsWindowVisible(_hwndStatus))
    {
        SendMessage(_hwndStatus, WM_SIZE, 0, 0);
        RECT rcBar;
        GetWindowRect(_hwndStatus, &rcBar);
        rc.bottom -= rcBar.bottom - rcBar.top;
    }
    if (rc.bottom < rc.top)
        rc.bottom = rc.top;
    if (_bar != BAR_NONE)
    {
        int cxMax = rc.right - CX_TREE_MIN - CX_SPLITTER;
        int cx = max(CX_TREE_MIN, min(_cxTree, cxMax));
        rc.left = max(0, cx) + CX_SPLITTER;
        if (rc.right < rc.left)
            rc.right = rc.left;
    }
    return rc;
}

BOOL CFolderWindow::_IsBandShown(UINT band)
{
    REBARBANDINFOW rbbi = { sizeof(rbbi) };
    rbbi.fMask = RBBIM_STYLE;
    int index = (int)SendMessage(_hwndRebar, RB_IDTOINDEX, band, 0);
    return index >= 0 && SendMessage(_hwndRebar, RB_GETBANDINFOW, index, (LPARAM)&rbbi) &&
        !(rbbi.fStyle & RBBS_HIDDEN);
}

void CFolderWindow::_ShowBand(UINT band, BOOL fShow)
{
    int index = (int)SendMessage(_hwndRebar, RB_IDTOINDEX, band, 0);
    if (index >= 0)
        SendMessage(_hwndRebar, RB_SHOWBAND, index, fShow);
    ShowWindow(_hwndRebar, (_IsBandShown(BAND_TOOLBAR) || _IsBandShown(BAND_ADDRESS)) ? SW_SHOW : SW_HIDE);
    _Layout();
}

// *** going places ***

HRESULT CFolderWindow::_Navigate(PCIDLIST_ABSOLUTE pidl, NAVIGATE how)
{
    IShellFolder* psfDesktop;
    HRESULT hr = SHGetDesktopFolder(&psfDesktop);
    if (FAILED(hr))
        return hr;
    IShellFolder* psf = NULL;
    if (ILIsEmpty(pidl))
    {
        psf = psfDesktop;
        psf->AddRef();
    }
    else
    {
        hr = psfDesktop->BindToObject(pidl, NULL, IID_PPV_ARGS(&psf));
    }
    psfDesktop->Release();
    if (FAILED(hr))
        return hr;

    IShellView* psv;
    hr = psf->CreateViewObject(_hwnd, IID_PPV_ARGS(&psv));
    psf->Release();
    if (FAILED(hr))
        return hr;

    // the new folder keeps the view the last one had
    FOLDERSETTINGS fs = { FVM_ICON, 0 };
    if (_psv)
    {
        IFolderView* pfv;
        if (SUCCEEDED(_psv->QueryInterface(IID_PPV_ARGS(&pfv))))
        {
            UINT mode;
            if (SUCCEEDED(pfv->GetCurrentViewMode(&mode)))
                fs.ViewMode = mode;
            pfv->Release();
        }
    }

    RECT rc = _ViewRect();
    HWND hwndView = NULL;
    hr = psv->CreateViewWindow(_psv, &fs, this, &rc, &hwndView);
    if (FAILED(hr))
    {
        psv->Release();
        return hr;
    }

    IShellView* psvOld = _psv;
    _psv = psv;
    _hwndView = hwndView;
    if (psvOld)
    {
        psvOld->UIActivate(SVUIA_DEACTIVATE);
        psvOld->DestroyViewWindow();
        psvOld->Release();
    }
    _psv->UIActivate(SVUIA_ACTIVATE_FOCUS);

    PIDLIST_ABSOLUTE pidlNew = ILCloneFull(pidl);
    ILFree(_pidl);
    _pidl = pidlNew;

    switch (how)
    {
    case NAV_NEW:
        while (_history.size() > (_history.empty() ? 0 : _iHistory + 1))
        {
            ILFree(_history.back());
            _history.pop_back();
        }
        if (PIDLIST_ABSOLUTE pidlKept = ILCloneFull(pidl))
        {
            _history.push_back(pidlKept);
            _iHistory = _history.size() - 1;
        }
        break;
    case NAV_BACK:
        _iHistory--;
        break;
    case NAV_FORWARD:
        _iHistory++;
        break;
    }

    _UpdateFrame();
    _SyncTree();
    return S_OK;
}

void CFolderWindow::_GoBack(int delta)
{
    if (delta < 0 && _iHistory > 0 && _iHistory < _history.size())
        _Navigate(_history[_iHistory - 1], NAV_BACK);
    else if (delta > 0 && _iHistory + 1 < _history.size())
        _Navigate(_history[_iHistory + 1], NAV_FORWARD);
}

void CFolderWindow::_GoUp()
{
    if (!_pidl || ILIsEmpty(_pidl))
        return;
    PIDLIST_ABSOLUTE pidlParent = ILCloneFull(_pidl);
    if (pidlParent && ILRemoveLastID(pidlParent))
        _Navigate(pidlParent, NAV_NEW);
    ILFree(pidlParent);
}

// What was typed in the address bar: a folder opens here, anything else is
// run as from Start's Run.
void CFolderWindow::_GoToAddress(LPCWSTR pszTyped)
{
    WCHAR szPath[MAX_PATH * 2];
    if (!ExpandEnvironmentStringsW(pszTyped, szPath, ARRAYSIZE(szPath)))
        StringCchCopyW(szPath, ARRAYSIZE(szPath), pszTyped);
    StrTrimW(szPath, L" \t");
    if (!szPath[0])
        return;

    PIDLIST_ABSOLUTE pidl = NULL;
    SFGAOF attributes = 0;
    if (SUCCEEDED(SHParseDisplayName(szPath, NULL, &pidl, SFGAO_FOLDER, &attributes)) && pidl)
    {
        if (attributes & SFGAO_FOLDER)
        {
            _Navigate(pidl, NAV_NEW);
        }
        else
        {
            SHELLEXECUTEINFOW sei = { sizeof(sei) };
            sei.fMask = SEE_MASK_IDLIST;
            sei.hwnd = _hwnd;
            sei.lpIDList = pidl;
            sei.nShow = SW_SHOWNORMAL;
            ShellExecuteExW(&sei);
            _UpdateFrame();
        }
        ILFree(pidl);
        return;
    }

    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    sei.hwnd = _hwnd;
    sei.lpFile = szPath;
    sei.nShow = SW_SHOWNORMAL;
    ShellExecuteExW(&sei);   // says itself what went wrong
    _UpdateFrame();
}

// Title, icons, address and the Back/Forward/Up buttons, for the folder shown.
void CFolderWindow::_UpdateFrame()
{
    if (!_pidl)
        return;

    PWSTR pszName = NULL;
    if (SUCCEEDED(SHGetNameFromIDList(_pidl, SIGDN_NORMALDISPLAY, &pszName)))
    {
        SetWindowTextW(_hwnd, pszName);
        CoTaskMemFree(pszName);
    }

    SHFILEINFOW sfi = {};
    if (SHGetFileInfoW(reinterpret_cast<LPCWSTR>(_pidl), 0, &sfi, sizeof(sfi), SHGFI_PIDL | SHGFI_ICON | SHGFI_SMALLICON))
    {
        SendMessage(_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)sfi.hIcon);
        if (_hiconSmall)
            DestroyIcon(_hiconSmall);
        _hiconSmall = sfi.hIcon;
    }
    if (SHGetFileInfoW(reinterpret_cast<LPCWSTR>(_pidl), 0, &sfi, sizeof(sfi), SHGFI_PIDL | SHGFI_ICON | SHGFI_LARGEICON))
    {
        SendMessage(_hwnd, WM_SETICON, ICON_BIG, (LPARAM)sfi.hIcon);
        if (_hiconLarge)
            DestroyIcon(_hiconLarge);
        _hiconLarge = sfi.hIcon;
    }

    if (_hwndAddress)
    {
        PWSTR pszAddress = NULL;
        if (FAILED(SHGetNameFromIDList(_pidl, SIGDN_DESKTOPABSOLUTEEDITING, &pszAddress)))
            SHGetNameFromIDList(_pidl, SIGDN_NORMALDISPLAY, &pszAddress);
        int iImage = 0;
        if (SHGetFileInfoW(reinterpret_cast<LPCWSTR>(_pidl), 0, &sfi, sizeof(sfi), SHGFI_PIDL | SHGFI_SYSICONINDEX | SHGFI_SMALLICON))
            iImage = sfi.iIcon;
        COMBOBOXEXITEMW item = {};
        item.mask = CBEIF_TEXT | CBEIF_IMAGE | CBEIF_SELECTEDIMAGE;
        item.iItem = -1;
        item.pszText = pszAddress ? pszAddress : const_cast<LPWSTR>(L"");
        item.iImage = item.iSelectedImage = iImage;
        SendMessage(_hwndAddress, CBEM_SETITEMW, 0, (LPARAM)&item);
        CoTaskMemFree(pszAddress);
    }

    if (_hwndToolbar)
    {
        SendMessage(_hwndToolbar, TB_ENABLEBUTTON, IDM_FW_BACK, MAKELONG(_iHistory > 0, 0));
        SendMessage(_hwndToolbar, TB_ENABLEBUTTON, IDM_FW_FORWARD, MAKELONG(_iHistory + 1 < _history.size(), 0));
        SendMessage(_hwndToolbar, TB_ENABLEBUTTON, IDM_FW_UP, MAKELONG(!ILIsEmpty(_pidl), 0));
    }
}

// Cut, Copy, Delete and Properties act on the selection; Paste on the folder.
void CFolderWindow::_InvokeOnView(LPCSTR pszVerb, BOOL fBackground)
{
    if (!_psv)
        return;
    IContextMenu* pcm;
    if (FAILED(_psv->GetItemObject(fBackground ? SVGIO_BACKGROUND : SVGIO_SELECTION, IID_PPV_ARGS(&pcm))))
        return;
    HMENU hmenu = CreatePopupMenu();
    if (hmenu && SUCCEEDED(pcm->QueryContextMenu(hmenu, 0, 1, 0x7FFF, CMF_NORMAL)))
    {
        CMINVOKECOMMANDINFO ici = { sizeof(ici) };
        ici.hwnd = _hwnd;
        ici.lpVerb = pszVerb;
        ici.nShow = SW_SHOWNORMAL;
        pcm->InvokeCommand(&ici);
    }
    if (hmenu)
        DestroyMenu(hmenu);
    pcm->Release();
}

BOOL CFolderWindow::_FocusInAddress()
{
    HWND hwndFocus = GetFocus();
    return _hwndAddress && hwndFocus && (hwndFocus == _hwndAddress || IsChild(_hwndAddress, hwndFocus));
}

// Keys the frame takes before the view: Alt+Left/Right and Backspace, as in
// Windows 98; then the view's own keys, unless typing in the address bar.
BOOL CFolderWindow::PreTranslate(MSG* pmsg)
{
    if (pmsg->message == WM_KEYDOWN && pmsg->wParam == 'E' && GetKeyState(VK_CONTROL) < 0)
    {
        _ShowBar(BAR_SEARCH);
        return TRUE;
    }
    if (pmsg->message == WM_KEYDOWN && pmsg->wParam == VK_RETURN && _hwndSearchEdit &&
        GetFocus() == _hwndSearchEdit)
    {
        _Search();
        return TRUE;
    }
    if (pmsg->message == WM_SYSKEYDOWN && (pmsg->wParam == VK_LEFT || pmsg->wParam == VK_RIGHT))
    {
        _GoBack(pmsg->wParam == VK_LEFT ? -1 : 1);
        return TRUE;
    }
    if (_FocusInAddress() || _FocusInBar())
        return FALSE;   // typing there, or the bar's own keys
    if (pmsg->message == WM_KEYDOWN && pmsg->wParam == VK_BACK)
    {
        WCHAR szClass[32] = L"";
        GetClassNameW(GetFocus(), szClass, ARRAYSIZE(szClass));
        if (lstrcmpiW(szClass, L"Edit") != 0)   // not while renaming
        {
            _GoUp();
            return TRUE;
        }
    }
    return _psv && _psv->TranslateAccelerator(pmsg) == S_OK;
}

// *** the Explorer bars ***

BOOL CFolderWindow::_FocusInBar()
{
    HWND hwndFocus = GetFocus();
    if (!hwndFocus)
        return FALSE;
    HWND windows[] = { _hwndTree, _hwndSearchEdit, _hwndSearchGo, _hwndBarClose };
    for (HWND hwnd : windows)
        if (hwnd && (hwndFocus == hwnd || IsChild(hwnd, hwndFocus)))
            return TRUE;
    return FALSE;
}

// Shows the bar, or closes it when it is the one shown, as 98's buttons did.
void CFolderWindow::_ShowBar(EXPLORERBAR bar)
{
    EXPLORERBAR barOld = _bar;
    _CloseBar();
    if (bar == barOld || bar == BAR_NONE)
    {
        _Layout();
        return;
    }

    static const LPCWSTR titles[] = { L"", L"Search", L"Favorites", L"History", L"Folders" };
    HFONT hfont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    _bar = bar;

    _hwndBarTitle = CreateWindowExW(0, WC_STATICW, titles[bar], WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE |
        SS_ENDELLIPSIS, 0, 0, 0, 0, _hwnd, NULL, hinstCabinet, NULL);
    if (!_hfontMarlett)
    {
        LOGFONTW lf = {};
        lf.lfHeight = -GetSystemMetrics(SM_CYSMSIZE) + 6;
        lf.lfCharSet = SYMBOL_CHARSET;
        StringCchCopyW(lf.lfFaceName, ARRAYSIZE(lf.lfFaceName), L"Marlett");
        _hfontMarlett = CreateFontIndirectW(&lf);
    }
    _hwndBarClose = CreateWindowExW(0, WC_BUTTONW, L"r", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | BS_CENTER,
        0, 0, 0, 0, _hwnd, (HMENU)(UINT_PTR)IDM_FW_BAR_CLOSE, hinstCabinet, NULL);
    SendMessage(_hwndBarTitle, WM_SETFONT, (WPARAM)hfont, FALSE);
    SendMessage(_hwndBarClose, WM_SETFONT, (WPARAM)(_hfontMarlett ? _hfontMarlett : hfont), FALSE);

    if (bar == BAR_SEARCH)
    {
        _hwndSearchLabel = CreateWindowExW(0, WC_STATICW, L"Search for files or folders named:",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 0, 0, _hwnd, NULL, hinstCabinet, NULL);
        _hwndSearchEdit = CreateWindowExW(WS_EX_CLIENTEDGE, WC_EDITW, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 0, 0, _hwnd,
            (HMENU)(UINT_PTR)IDC_SEARCHEDIT, hinstCabinet, NULL);
        _hwndSearchGo = CreateWindowExW(0, WC_BUTTONW, L"Search &Now",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 0, 0, _hwnd,
            (HMENU)(UINT_PTR)IDM_FW_SEARCH_NOW, hinstCabinet, NULL);
        SendMessage(_hwndSearchLabel, WM_SETFONT, (WPARAM)hfont, FALSE);
        SendMessage(_hwndSearchEdit, WM_SETFONT, (WPARAM)hfont, FALSE);
        SendMessage(_hwndSearchGo, WM_SETFONT, (WPARAM)hfont, FALSE);
    }
    else
    {
        _CreateTree(bar);
    }

    if (_hwndToolbar)
        SendMessage(_hwndToolbar, TB_CHECKBUTTON, IDM_FW_BAR_SEARCH, MAKELONG(bar == BAR_SEARCH, 0));
    _Layout();
    if (bar == BAR_FOLDERS)
        _SyncTree();
    if (_hwndSearchEdit)
        SetFocus(_hwndSearchEdit);
}

void CFolderWindow::_CloseBar()
{
    _DestroyTree();
    HWND* windows[] = { &_hwndBarTitle, &_hwndBarClose, &_hwndSearchLabel, &_hwndSearchEdit, &_hwndSearchGo };
    for (HWND* phwnd : windows)
    {
        if (*phwnd)
            DestroyWindow(*phwnd);
        *phwnd = NULL;
    }
    _bar = BAR_NONE;
    if (_hwndToolbar)
        SendMessage(_hwndToolbar, TB_CHECKBUTTON, IDM_FW_BAR_SEARCH, MAKELONG(FALSE, 0));
}

// The bar's caption (title and close button) over what it holds.
void CFolderWindow::_LayoutBar(const RECT& rcBar)
{
    const int cyCaption = GetSystemMetrics(SM_CYSMCAPTION) + 2;
    const int cxBar = max(0, (int)(rcBar.right - rcBar.left));
    const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
    if (_hwndBarTitle)
        SetWindowPos(_hwndBarTitle, NULL, rcBar.left + 4, rcBar.top, max(0, cxBar - cyCaption - 6), cyCaption, flags);
    if (_hwndBarClose)
        SetWindowPos(_hwndBarClose, NULL, rcBar.right - cyCaption + 1, rcBar.top + 2, cyCaption - 4, cyCaption - 4, flags);

    int y = rcBar.top + cyCaption;
    int cyContent = max(0, (int)(rcBar.bottom - y));
    if (_hwndTree)
        SetWindowPos(_hwndTree, NULL, rcBar.left, y, cxBar, cyContent, flags);
    if (_hwndSearchLabel)
    {
        const int cxInner = max(0, cxBar - 12);
        SetWindowPos(_hwndSearchLabel, NULL, rcBar.left + 6, y + 6, cxInner, 30, flags);
        SetWindowPos(_hwndSearchEdit, NULL, rcBar.left + 6, y + 38, cxInner, 22, flags);
        SetWindowPos(_hwndSearchGo, NULL, rcBar.left + 6, y + 68, min(cxInner, 90), 24, flags);
    }
}

// Percent-encodes a value for a search-ms: query, as UTF-8.
static void AppendEscaped(std::wstring& out, LPCWSTR psz)
{
    char utf8[1024];
    int cb = WideCharToMultiByte(CP_UTF8, 0, psz, -1, utf8, sizeof(utf8), NULL, NULL);
    for (int i = 0; i < cb - 1; i++)
    {
        unsigned char c = (unsigned char)utf8[i];
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == '.' || c == '~')
        {
            out += (wchar_t)c;
        }
        else
        {
            WCHAR sz[4];
            StringCchPrintfW(sz, ARRAYSIZE(sz), L"%%%02X", c);
            out += sz;
        }
    }
}

// Search Now: Windows Search for the name, in the folder shown (and below it),
// with the results shown in this window.
void CFolderWindow::_Search()
{
    WCHAR szName[260] = L"";
    if (!_hwndSearchEdit)
        return;
    GetWindowTextW(_hwndSearchEdit, szName, ARRAYSIZE(szName));
    StrTrimW(szName, L" \t");
    if (!szName[0])
        return;

    std::wstring uri = L"search-ms:displayname=";
    AppendEscaped(uri, L"Search Results");
    uri += L"&query=";
    AppendEscaped(uri, szName);
    WCHAR szFolder[MAX_PATH];
    if (_pidl && SHGetPathFromIDListW(_pidl, szFolder))
    {
        uri += L"&crumb=location:";
        AppendEscaped(uri, szFolder);
    }

    PIDLIST_ABSOLUTE pidlResults = NULL;
    if (SUCCEEDED(SHParseDisplayName(uri.c_str(), NULL, &pidlResults, 0, NULL)) && pidlResults)
    {
        _Navigate(pidlResults, NAV_NEW);
        ILFree(pidlResults);
    }
    else
    {
        MessageBeep(MB_ICONEXCLAMATION);
    }
}

// Folders: the whole namespace, its folders only. Favorites and History: what
// is in those folders, files and links too, opened with a click.
void CFolderWindow::_CreateTree(EXPLORERBAR bar)
{
    if (FAILED(CoCreateInstance(CLSID_NamespaceTreeControl, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&_pnstc))))
        return;
    const BOOL fFolders = bar == BAR_FOLDERS;
    REFKNOWNFOLDERID root = fFolders ? FOLDERID_Desktop : (bar == BAR_FAVORITES ? FOLDERID_Favorites : FOLDERID_History);
    NSTCSTYLE style = NSTCS_HASEXPANDOS | NSTCS_SHOWSELECTIONALWAYS | NSTCS_HORIZONTALSCROLL |
        (fFolders ? NSTCS_HASLINES : NSTCS_SINGLECLICKEXPAND);
    RECT rc = { 0, 0, _cxTree, 100 };
    IShellItem* psiRoot = NULL;
    IOleWindow* pow = NULL;
    if (SUCCEEDED(_pnstc->Initialize(_hwnd, &rc, style)) &&
        SUCCEEDED(SHGetKnownFolderItem(root, KF_FLAG_DEFAULT, NULL, IID_PPV_ARGS(&psiRoot))) &&
        SUCCEEDED(_pnstc->AppendRoot(psiRoot, fFolders ? SHCONTF_FOLDERS : (SHCONTF_FOLDERS | SHCONTF_NONFOLDERS),
            fFolders ? NSTCRS_EXPANDED : (NSTCRS_EXPANDED | NSTCRS_HIDDEN), NULL)) &&
        SUCCEEDED(_pnstc->TreeAdvise(static_cast<INameSpaceTreeControlEvents*>(this), &_dwTreeCookie)) &&
        SUCCEEDED(_pnstc->QueryInterface(IID_PPV_ARGS(&pow))) &&
        SUCCEEDED(pow->GetWindow(&_hwndTree)))
    {
        ShowWindow(_hwndTree, SW_SHOW);
    }
    else
    {
        _DestroyTree();
    }
    if (pow)
        pow->Release();
    if (psiRoot)
        psiRoot->Release();
}

void CFolderWindow::_DestroyTree()
{
    if (_pnstc)
    {
        if (_dwTreeCookie)
            _pnstc->TreeUnadvise(_dwTreeCookie);
        _pnstc->Release();
    }
    _pnstc = NULL;
    _dwTreeCookie = 0;
    _hwndTree = NULL;
}

// The pane shows the folder the window shows.
void CFolderWindow::_SyncTree()
{
    if (_bar != BAR_FOLDERS || !_pnstc || !_pidl)
        return;
    IShellItem* psi;
    if (SUCCEEDED(SHCreateItemFromIDList(_pidl, IID_PPV_ARGS(&psi))))
    {
        _fSyncingTree = TRUE;
        _pnstc->SetItemState(psi, NSTCIS_SELECTED, NSTCIS_SELECTED);
        _pnstc->EnsureItemVisible(psi);
        _fSyncingTree = FALSE;
        psi->Release();
    }
}

// Favorites and History: a click on a link or file opens it; folders expand.
HRESULT CFolderWindow::OnItemClick(IShellItem* psi, NSTCEHITTEST hit, NSTCECLICKTYPE click)
{
    if ((_bar != BAR_FAVORITES && _bar != BAR_HISTORY) || !psi || !(hit & NSTCEHT_ONITEM) ||
        (click & NSTCECT_BUTTON) != NSTCECT_LBUTTON || (click & NSTCECT_DBLCLICK))
        return S_FALSE;
    SFGAOF attributes = 0;
    psi->GetAttributes(SFGAO_FOLDER | SFGAO_STREAM, &attributes);
    if ((attributes & SFGAO_FOLDER) && !(attributes & SFGAO_STREAM))
        return S_FALSE;
    PIDLIST_ABSOLUTE pidl;
    if (SUCCEEDED(SHGetIDListFromObject(psi, &pidl)))
    {
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.fMask = SEE_MASK_IDLIST | SEE_MASK_INVOKEIDLIST;
        sei.hwnd = _hwnd;
        sei.lpIDList = pidl;
        sei.nShow = SW_SHOWNORMAL;
        ShellExecuteExW(&sei);
        ILFree(pidl);
    }
    return S_FALSE;
}

// A folder picked in the Folders bar opens on the right.
HRESULT CFolderWindow::OnSelectionChanged(IShellItemArray* psiaSelection)
{
    if (_bar != BAR_FOLDERS || _fSyncingTree || !psiaSelection)
        return S_OK;
    IShellItem* psi;
    if (SUCCEEDED(psiaSelection->GetItemAt(0, &psi)))
    {
        PIDLIST_ABSOLUTE pidl;
        if (SUCCEEDED(SHGetIDListFromObject(psi, &pidl)))
        {
            if (!_pidl || !ILIsEqual(pidl, _pidl))
                _Navigate(pidl, NAV_NEW);
            ILFree(pidl);
        }
        psi->Release();
    }
    return S_OK;
}

// *** where the window was ***

void CFolderWindow::_LoadPlacement()
{
    WINDOWPLACEMENT wp = { sizeof(wp) };
    DWORD cb = sizeof(wp), dwType = 0;
    if (SHGetValueW(HKEY_CURRENT_USER, FOLDER_KEY, L"Placement", &dwType, &wp, &cb) == ERROR_SUCCESS &&
        dwType == REG_BINARY && cb == sizeof(wp) && wp.length == sizeof(wp))
    {
        // a little down and right of the last one, as windows cascade
        int cy = GetSystemMetrics(SM_CYCAPTION);
        OffsetRect(&wp.rcNormalPosition, cy, cy);
        wp.showCmd = SW_HIDE;
        wp.flags = 0;
        SetWindowPlacement(_hwnd, &wp);
    }
    DWORD cx = 0;
    cb = sizeof(cx);
    if (SHGetValueW(HKEY_CURRENT_USER, FOLDER_KEY, L"TreeWidth", NULL, &cx, &cb) == ERROR_SUCCESS && cx >= CX_TREE_MIN)
        _cxTree = (int)cx;
}

void CFolderWindow::_SavePlacement()
{
    WINDOWPLACEMENT wp = { sizeof(wp) };
    if (GetWindowPlacement(_hwnd, &wp))
        SHSetValueW(HKEY_CURRENT_USER, FOLDER_KEY, L"Placement", REG_BINARY, &wp, sizeof(wp));
    if (_bar != BAR_NONE)
    {
        DWORD cx = (DWORD)_cxTree;
        SHSetValueW(HKEY_CURRENT_USER, FOLDER_KEY, L"TreeWidth", REG_DWORD, &cx, sizeof(cx));
    }
}

// *** the window ***

LRESULT CALLBACK CFolderWindow::s_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CFolderWindow* pfw;
    if (uMsg == WM_NCCREATE)
    {
        pfw = static_cast<CFolderWindow*>(reinterpret_cast<CREATESTRUCT*>(lParam)->lpCreateParams);
        pfw->_hwnd = hwnd;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pfw));
    }
    else
    {
        pfw = reinterpret_cast<CFolderWindow*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }
    return pfw ? pfw->_WndProc(uMsg, wParam, lParam) : DefWindowProc(hwnd, uMsg, wParam, lParam);
}

void CFolderWindow::_OnCommand(UINT id, WPARAM wParam, LPARAM lParam)
{
    switch (id)
    {
    case IDM_FW_CLOSE:      PostMessage(_hwnd, WM_CLOSE, 0, 0); return;
    case IDM_FW_BACK:       _GoBack(-1); return;
    case IDM_FW_FORWARD:    _GoBack(1); return;
    case IDM_FW_UP:         _GoUp(); return;
    case IDM_FW_CUT:        _InvokeOnView("cut", FALSE); return;
    case IDM_FW_COPY:       _InvokeOnView("copy", FALSE); return;
    case IDM_FW_PASTE:      _InvokeOnView("paste", TRUE); return;
    case IDM_FW_DELETE:     _InvokeOnView("delete", FALSE); return;
    case IDM_FW_PROPERTIES: _InvokeOnView("properties", FALSE); return;
    case IDM_FW_TOOLBAR:    _ShowBand(BAND_TOOLBAR, !_IsBandShown(BAND_TOOLBAR)); return;
    case IDM_FW_ADDRESSBAR: _ShowBand(BAND_ADDRESS, !_IsBandShown(BAND_ADDRESS)); return;
    case IDM_FW_STATUSBAR:
        ShowWindow(_hwndStatus, IsWindowVisible(_hwndStatus) ? SW_HIDE : SW_SHOW);
        _Layout();
        return;
    case IDM_FW_ABOUT:      ShellAboutW(_hwnd, L"Windows", NULL, NULL); return;
    case IDM_FW_BAR_SEARCH:    _ShowBar(BAR_SEARCH); return;
    case IDM_FW_BAR_FAVORITES: _ShowBar(BAR_FAVORITES); return;
    case IDM_FW_BAR_HISTORY:   _ShowBar(BAR_HISTORY); return;
    case IDM_FW_BAR_FOLDERS:   _ShowBar(BAR_FOLDERS); return;
    case IDM_FW_BAR_CLOSE:     _ShowBar(BAR_NONE); _Layout(); return;
    case IDM_FW_SEARCH_NOW:    _Search(); return;
    case IDC_SEARCHEDIT:       return;   // its own notices
    }

    // the view's own commands, from its merged menus
    if (id <= FCIDM_SHVIEWLAST && _hwndView)
        SendMessage(_hwndView, WM_COMMAND, wParam, lParam);
}

void CFolderWindow::_OnInitMenuPopup(HMENU hmenu)
{
    EnableMenuItem(hmenu, IDM_FW_BACK, MF_BYCOMMAND | (_iHistory > 0 ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(hmenu, IDM_FW_FORWARD, MF_BYCOMMAND | (_iHistory + 1 < _history.size() ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(hmenu, IDM_FW_UP, MF_BYCOMMAND | (_pidl && !ILIsEmpty(_pidl) ? MF_ENABLED : MF_GRAYED));
    CheckMenuItem(hmenu, IDM_FW_TOOLBAR, MF_BYCOMMAND | (_IsBandShown(BAND_TOOLBAR) ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hmenu, IDM_FW_ADDRESSBAR, MF_BYCOMMAND | (_IsBandShown(BAND_ADDRESS) ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hmenu, IDM_FW_BAR_SEARCH, MF_BYCOMMAND | (_bar == BAR_SEARCH ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hmenu, IDM_FW_BAR_FAVORITES, MF_BYCOMMAND | (_bar == BAR_FAVORITES ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hmenu, IDM_FW_BAR_HISTORY, MF_BYCOMMAND | (_bar == BAR_HISTORY ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hmenu, IDM_FW_BAR_FOLDERS, MF_BYCOMMAND | (_bar == BAR_FOLDERS ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hmenu, IDM_FW_STATUSBAR, MF_BYCOMMAND | (IsWindowVisible(_hwndStatus) ? MF_CHECKED : MF_UNCHECKED));
}

LRESULT CFolderWindow::_WndProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_SIZE:
        _Layout();
        return 0;

    case WM_SETFOCUS:
        if (_hwndView)
            SetFocus(_hwndView);
        return 0;

    // the bar between the Folders pane and the folder: drag to size the pane
    case WM_SETCURSOR:
        if (_bar != BAR_NONE && (HWND)wParam == _hwnd && LOWORD(lParam) == HTCLIENT)
        {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(_hwnd, &pt);
            RECT rc = _ViewRect();
            if (pt.x >= rc.left - CX_SPLITTER && pt.x < rc.left && pt.y >= rc.top && pt.y < rc.bottom)
            {
                SetCursor(LoadCursor(NULL, IDC_SIZEWE));
                return TRUE;
            }
        }
        break;

    case WM_LBUTTONDOWN:
        if (_bar != BAR_NONE)
        {
            RECT rc = _ViewRect();
            int x = GET_X_LPARAM(lParam);
            if (x >= rc.left - CX_SPLITTER && x < rc.left)
            {
                _fDragSplitter = TRUE;
                SetCapture(_hwnd);
                return 0;
            }
        }
        break;

    case WM_MOUSEMOVE:
        if (_fDragSplitter)
        {
            _cxTree = max(CX_TREE_MIN, (int)GET_X_LPARAM(lParam));
            _Layout();
            return 0;
        }
        break;

    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (_fDragSplitter)
        {
            _fDragSplitter = FALSE;
            if (uMsg == WM_LBUTTONUP)
                ReleaseCapture();
            return 0;
        }
        break;

    case WM_COMMAND:
        if (lParam && (HWND)lParam == _hwndAddress)
            return 0;   // the address bar's own notices
        _OnCommand(LOWORD(wParam), wParam, lParam);
        return 0;

    case WM_NOTIFY:
    {
        NMHDR* pnm = reinterpret_cast<NMHDR*>(lParam);
        if (pnm->hwndFrom == _hwndAddress && pnm->code == CBEN_ENDEDITW)
        {
            NMCBEENDEDITW* pend = reinterpret_cast<NMCBEENDEDITW*>(lParam);
            if (pend->iWhy == CBENF_RETURN)
                _GoToAddress(pend->szText);
            return FALSE;
        }
        if (pnm->hwndFrom == _hwndRebar && pnm->code == RBN_HEIGHTCHANGE)
        {
            _Layout();
            return 0;
        }
        break;
    }

    case WM_INITMENUPOPUP:
        _OnInitMenuPopup(reinterpret_cast<HMENU>(wParam));
        // and the view's items in it
    case WM_MENUSELECT:
    case WM_DRAWITEM:
    case WM_MEASUREITEM:
        if (_hwndView)
            return SendMessage(_hwndView, uMsg, wParam, lParam);
        break;

    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
        if (_hwndView)
            SendMessage(_hwndView, uMsg, wParam, lParam);
        if (_hwndRebar)
            SendMessage(_hwndRebar, uMsg, wParam, lParam);
        if (_hwndToolbar)
            SendMessage(_hwndToolbar, uMsg, wParam, lParam);
        _Layout();
        break;

    case WM_DESTROY:
        _SavePlacement();
        _CloseBar();
        if (_hfontMarlett)
            DeleteObject(_hfontMarlett);
        _hfontMarlett = NULL;
        if (_psv)
        {
            _psv->UIActivate(SVUIA_DEACTIVATE);
            _psv->DestroyViewWindow();
            _psv->Release();
            _psv = NULL;
        }
        _hwndView = NULL;
        // the frame's menu bar goes with the window, never one the view owns
        if (GetMenu(_hwnd) != _hmenuFrame)
            SetMenu(_hwnd, _hmenuFrame);
        _hmenuFrame = NULL;
        PostQuitMessage(0);
        break;

    case WM_NCDESTROY:
        SetWindowLongPtr(_hwnd, GWLP_USERDATA, 0);
        _hwnd = NULL;
        break;
    }
    return DefWindowProc(_hwnd, uMsg, wParam, lParam);
}

// *** IUnknown ***

HRESULT CFolderWindow::QueryInterface(REFIID riid, void** ppv)
{
    static const QITAB qit[] =
    {
        QITABENT(CFolderWindow, IShellBrowser),
        QITABENTMULTI(CFolderWindow, IOleWindow, IShellBrowser),
        QITABENT(CFolderWindow, IServiceProvider),
        QITABENT(CFolderWindow, INameSpaceTreeControlEvents),
        { 0 },
    };
    return QISearch(this, qit, riid, ppv);
}

ULONG CFolderWindow::AddRef()
{
    return InterlockedIncrement(&_cRef);
}

ULONG CFolderWindow::Release()
{
    ULONG cRef = InterlockedDecrement(&_cRef);
    if (!cRef)
        delete this;
    return cRef;
}

// *** IOleWindow / IShellBrowser ***

HRESULT CFolderWindow::GetWindow(HWND* phwnd)
{
    *phwnd = _hwnd;
    return _hwnd ? S_OK : E_FAIL;
}

HRESULT CFolderWindow::InsertMenusSB(HMENU hmenuShared, LPOLEMENUGROUPWIDTHS lpMenuWidths)
{
    _AddMenus(hmenuShared);
    if (lpMenuWidths)
    {
        lpMenuWidths->width[0] = 2;     // File, Edit
        lpMenuWidths->width[2] = 2;     // View, Go
        lpMenuWidths->width[4] = 1;     // Help
    }
    return S_OK;
}

HRESULT CFolderWindow::SetMenuSB(HMENU hmenuShared, HOLEMENU, HWND)
{
    SetMenu(_hwnd, hmenuShared ? hmenuShared : _hmenuFrame);
    return S_OK;
}

HRESULT CFolderWindow::RemoveMenusSB(HMENU hmenuShared)
{
    static const UINT ids[] = { FCIDM_MENU_FILE, FCIDM_MENU_EDIT, FCIDM_MENU_VIEW, FCIDM_MENU_EXPLORE, FCIDM_MENU_HELP };
    for (UINT id : ids)
        DeleteMenu(hmenuShared, id, MF_BYCOMMAND);
    return S_OK;
}

HRESULT CFolderWindow::SetStatusTextSB(LPCWSTR pszText)
{
    if (_hwndStatus)
        SendMessage(_hwndStatus, SB_SETTEXTW, 0, (LPARAM)(pszText ? pszText : L""));
    return S_OK;
}

// Folders opened from the view: here, or in a window of their own when the
// user chose that in Folder Options (or the view asks for one).
HRESULT CFolderWindow::BrowseObject(PCUIDLIST_RELATIVE pidl, UINT wFlags)
{
    if (wFlags & SBSP_NAVIGATEBACK)
    {
        _GoBack(-1);
        return S_OK;
    }
    if (wFlags & SBSP_NAVIGATEFORWARD)
    {
        _GoBack(1);
        return S_OK;
    }

    PIDLIST_ABSOLUTE pidlTarget = NULL;
    if (wFlags & SBSP_PARENT)
    {
        if (!_pidl || ILIsEmpty(_pidl))
            return E_FAIL;
        pidlTarget = ILCloneFull(_pidl);
        if (pidlTarget)
            ILRemoveLastID(pidlTarget);
    }
    else if (!pidl)
    {
        return E_INVALIDARG;
    }
    else if ((wFlags & SBSP_RELATIVE) && _pidl)
    {
        pidlTarget = ILCombine(_pidl, pidl);
    }
    else
    {
        pidlTarget = ILCloneFull(reinterpret_cast<PCIDLIST_ABSOLUTE>(pidl));
    }
    if (!pidlTarget)
        return E_OUTOFMEMORY;

    BOOL fNewWindow = (wFlags & SBSP_NEWBROWSER) != 0;
    if (!(wFlags & (SBSP_NEWBROWSER | SBSP_SAMEBROWSER)))
    {
        CABINETSTATE cs = { sizeof(cs) };
        ReadCabinetState(&cs, sizeof(cs));
        fNewWindow = cs.fNewWindowMode;
    }

    HRESULT hr = fNewWindow ? ExplorerExOpenFolder(pidlTarget, (wFlags & SBSP_EXPLOREMODE) != 0)
                            : _Navigate(pidlTarget, NAV_NEW);
    ILFree(pidlTarget);
    return hr;
}

HRESULT CFolderWindow::GetControlWindow(UINT id, HWND* phwnd)
{
    switch (id)
    {
    case FCW_STATUS:  *phwnd = _hwndStatus; break;
    case FCW_TOOLBAR: *phwnd = _hwndToolbar; break;
    default:          *phwnd = NULL; break;
    }
    return *phwnd ? S_OK : E_NOTIMPL;
}

HRESULT CFolderWindow::SendControlMsg(UINT id, UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT* pret)
{
    HWND hwnd = NULL;
    GetControlWindow(id, &hwnd);
    LRESULT lres = hwnd ? SendMessage(hwnd, uMsg, wParam, lParam) : 0;
    if (pret)
        *pret = lres;
    return hwnd ? S_OK : E_NOTIMPL;
}

HRESULT CFolderWindow::QueryActiveShellView(IShellView** ppshv)
{
    *ppshv = _psv;
    if (!_psv)
        return E_FAIL;
    _psv->AddRef();
    return S_OK;
}

// *** IServiceProvider ***

HRESULT CFolderWindow::QueryService(REFGUID guidService, REFIID riid, void** ppv)
{
    if (IsEqualGUID(guidService, SID_SShellBrowser) || IsEqualGUID(guidService, SID_STopLevelBrowser))
        return QueryInterface(riid, ppv);
    *ppv = NULL;
    return E_NOINTERFACE;
}

// *** opening one ***

struct FOLDERTHREADDATA
{
    PIDLIST_ABSOLUTE pidl;
    BOOL fExplore;
};

static DWORD CALLBACK FolderWindowThread(void* pv)
{
    FOLDERTHREADDATA* pdata = static_cast<FOLDERTHREADDATA*>(pv);
    // OLE, not only COM: the view registers for drag and drop
    HRESULT hrOle = OleInitialize(NULL);

    CFolderWindow* pfw = new (std::nothrow) CFolderWindow();
    if (pfw)
    {
        if (pfw->Create(pdata->pidl, pdata->fExplore))
        {
            MSG msg;
            while (GetMessage(&msg, NULL, 0, 0) > 0)
            {
                if (pfw->PreTranslate(&msg))
                    continue;
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
        }
        pfw->Release();
    }

    ILFree(pdata->pidl);
    delete pdata;
    if (SUCCEEDED(hrOle))
        OleUninitialize();
    return 0;
}

HRESULT ExplorerExOpenFolder(PCIDLIST_ABSOLUTE pidl, BOOL fExplore)
{
    if (!pidl)
        return E_INVALIDARG;
    FOLDERTHREADDATA* pdata = new (std::nothrow) FOLDERTHREADDATA;
    if (!pdata)
        return E_OUTOFMEMORY;
    pdata->pidl = ILCloneFull(pidl);
    pdata->fExplore = fExplore;
    if (!pdata->pidl)
    {
        delete pdata;
        return E_OUTOFMEMORY;
    }
    // CTF_PROCESS_REF: the shell process stays while the window is open
    if (!SHCreateThread(FolderWindowThread, pdata, CTF_PROCESS_REF, NULL))
    {
        ILFree(pdata->pidl);
        delete pdata;
        return E_FAIL;
    }
    return S_OK;
}

// *** the folder host: folders other programs open (FolderOpen.h) ***

// An ID list from another process: its items must end inside what was sent.
static BOOL IsWholeIDList(const BYTE* pb, DWORD cb)
{
    DWORD offset = 0;
    while (offset + sizeof(USHORT) <= cb)
    {
        USHORT cbItem;
        CopyMemory(&cbItem, pb + offset, sizeof(cbItem));
        if (cbItem == 0)
            return TRUE;
        if (cbItem < sizeof(USHORT) || cbItem > cb - offset)
            return FALSE;
        offset += cbItem;
    }
    return FALSE;
}

static LRESULT CALLBACK FolderHostWndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_COPYDATA)
    {
        const COPYDATASTRUCT* pcds = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
        if (!pcds || pcds->dwData != EXPLOREREX_FOLDEROPEN_MAGIC || !pcds->lpData ||
            pcds->cbData < sizeof(DWORD) + sizeof(USHORT))
            return 0;
        const BYTE* pb = static_cast<const BYTE*>(pcds->lpData);
        DWORD flags;
        CopyMemory(&flags, pb, sizeof(flags));
        const DWORD cbList = pcds->cbData - sizeof(DWORD);
        if (!IsWholeIDList(pb + sizeof(DWORD), cbList))
            return 0;
        PIDLIST_ABSOLUTE pidl = static_cast<PIDLIST_ABSOLUTE>(CoTaskMemAlloc(cbList));
        if (!pidl)
            return 0;
        CopyMemory(pidl, pb + sizeof(DWORD), cbList);
        HRESULT hr = ExplorerExOpenFolder(pidl, (flags & EXPLOREREX_FOLDEROPEN_EXPLORE) != 0);
        CoTaskMemFree(pidl);
        return SUCCEEDED(hr) ? 1 : 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

void ExplorerExStartFolderHost()
{
    static HWND s_hwndHost;
    if (s_hwndHost)
        return;
    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = FolderHostWndProc;
    wc.hInstance = hinstCabinet;
    wc.lpszClassName = EXPLOREREX_FOLDERHOST_CLASS;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;
    s_hwndHost = CreateWindowExW(0, EXPLOREREX_FOLDERHOST_CLASS, NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, hinstCabinet, NULL);
    // programs running without elevation may hand folders to an elevated shell
    if (s_hwndHost)
        ChangeWindowMessageFilterEx(s_hwndHost, WM_COPYDATA, MSGFLT_ALLOW, NULL);
}
