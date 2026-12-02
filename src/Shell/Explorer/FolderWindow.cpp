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
#define IDM_FW_TEXTLABELS   (FCIDM_BROWSERFIRST + 0x127)
#define IDM_FW_UNDO         (FCIDM_BROWSERFIRST + 0x128)
#define IDM_FW_VIEWS        (FCIDM_BROWSERFIRST + 0x129)
#define IDC_MENUBAR         (FCIDM_BROWSERFIRST + 0x12A)
#define IDC_BRAND           (FCIDM_BROWSERFIRST + 0x12B)
#define IDM_MENUBAR_FIRST   (FCIDM_BROWSERFIRST + 0x140)    // one per menu on the menu bar
#define IDM_MENUBAR_LAST    (FCIDM_BROWSERFIRST + 0x15F)
#define TIMER_BRAND         1

// The Explorer bars, in the order of View > Explorer Bar
enum EXPLORERBAR { BAR_NONE, BAR_SEARCH, BAR_FAVORITES, BAR_HISTORY, BAR_FOLDERS };

// The rebar's bands, as in a Windows 98 folder window: the menu bar with the
// Windows logo at its end, then Standard Buttons, then the Address bar.
#define BAND_TOOLBAR        0
#define BAND_ADDRESS        1
#define BAND_MENU           2
#define BAND_BRAND          3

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
    void _CreateMenuBar();
    void _CreateBrand();
    void _CreateStandardButtons();
    void _SetMenuBar(HMENU hmenu);
    void _TrackMenuBar(int iMenu, BOOL fByKey);
    void _EnterMenuMode();
    void _ExitMenuMode();
    BOOL _InMenuMode() { return _hwndFocusBeforeMenu != NULL; }
    static LRESULT CALLBACK s_MenuFilter(int code, WPARAM wParam, LPARAM lParam);
    BOOL _OnMenuFilter(MSG* pmsg);
    void _HistoryMenu(int delta, const RECT& rcButton);
    void _ViewsMenu(const RECT& rcButton);
    void _NextView();
    void _SetTextLabels(BOOL fLabels);
    void _SizeBand(UINT band, HWND hwndChild);
    void _AnimateBrand(BOOL fStart);
    static LRESULT CALLBACK s_BrandProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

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

    HWND _hwndMenuBar;              // the menus, as a toolbar band
    HMENU _hmenuBar;                // the menu it shows: the frame's, or the one merged with the view's
    int _iMenuHot;                  // the menu open, while one is
    int _iMenuNext;                 // the menu to open next, when the user moved to another
    BOOL _fMenuNextByKey;
    HMENU _hmenuSelected;           // the menu holding the item selected, while a menu is open
    BOOL _fSelectedOpens;           // that item opens a submenu
    HWND _hwndFocusBeforeMenu;      // in menu mode (Alt, F10): where the focus goes back to
    HHOOK _hhookMenu;

    HIMAGELIST _himlCold;           // Standard Buttons pictures
    HIMAGELIST _himlHot;
    BOOL _fTextLabels;
    UINT _iViewsImage;

    HWND _hwndBrand;                // the Windows logo at the end of the menu bar
    HBITMAP _hbmBrand;              // its frames, one above the other
    int _cxBrand;
    int _cBrandFrames;
    int _iBrandFrame;
    int _cBrandTicks;
};

CFolderWindow::CFolderWindow() :
    _cRef(1), _hwnd(NULL), _hwndRebar(NULL), _hwndToolbar(NULL), _hwndAddress(NULL), _hwndStatus(NULL),
    _hwndView(NULL), _psv(NULL), _hmenuFrame(NULL), _hiconSmall(NULL), _hiconLarge(NULL), _pidl(NULL),
    _iHistory(0), _fExplore(FALSE), _pnstc(NULL), _hwndTree(NULL), _dwTreeCookie(0),
    _cxTree(CX_TREE_DEFAULT), _fSyncingTree(FALSE), _fDragSplitter(FALSE), _bar(BAR_NONE),
    _hwndBarTitle(NULL), _hwndBarClose(NULL), _hwndSearchLabel(NULL), _hwndSearchEdit(NULL), _hwndSearchGo(NULL),
    _hfontMarlett(NULL), _hwndMenuBar(NULL), _hmenuBar(NULL), _iMenuHot(-1), _iMenuNext(-1),
    _fMenuNextByKey(FALSE), _hmenuSelected(NULL), _fSelectedOpens(FALSE), _hwndFocusBeforeMenu(NULL),
    _hhookMenu(NULL), _himlCold(NULL), _himlHot(NULL), _fTextLabels(TRUE), _iViewsImage(0),
    _hwndBrand(NULL), _hbmBrand(NULL), _cxBrand(0), _cBrandFrames(0), _iBrandFrame(0), _cBrandTicks(0)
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
    if (_himlCold)
        ImageList_Destroy(_himlCold);
    if (_himlHot)
        ImageList_Destroy(_himlHot);
    if (_hbmBrand)
        DeleteObject(_hbmBrand);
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

    // The menus are a band of the rebar, as in Windows 98, not the window's menu bar.
    if (!CreateWindowExW(WS_EX_WINDOWEDGE, FOLDER_CLASS, L"", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, NULL, NULL, hinstCabinet, this))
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

// *** Windows 98's own pictures ***

// The user's Windows 98 files (Win98Res, see Tray.cpp), read as data only.
BOOL Win98File(LPCWSTR name, LPWSTR path /* MAX_PATH */);

static HMODULE Win98Browseui()
{
    static HMODULE s_hmod;
    static BOOL s_fLooked;
    if (!s_fLooked)
    {
        s_fLooked = TRUE;
        WCHAR path[MAX_PATH];
        if (Win98File(L"BROWSEUI.DLL", path))
            s_hmod = LoadLibraryExW(path, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    }
    return s_hmod;
}

// Windows 98's browseui bitmaps: the Standard Buttons strips (20 by 20 pictures,
// magenta behind them), and the Windows logo in three sizes, its frames one
// above the other.
#define WIN98_STRIP_COLD    276
#define WIN98_STRIP_HOT     277
#define WIN98_LOGO_38       304
#define WIN98_LOGO_26       305
#define WIN98_LOGO_22       306

// pictures in those strips
#define W98_BACK        0
#define W98_FORWARD     1
#define W98_CUT         5
#define W98_COPY        6
#define W98_PASTE       7
#define W98_UNDO        8
#define W98_DELETE      10
#define W98_PROPERTIES  15
#define W98_UP          28
#define W98_VIEWS       37

static HIMAGELIST LoadWin98Strip(int id)
{
    HMODULE hmod = Win98Browseui();
    if (!hmod)
        return NULL;
    HBITMAP hbm = (HBITMAP)LoadImageW(hmod, MAKEINTRESOURCEW(id), IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
    if (!hbm)
        return NULL;
    HIMAGELIST himl = ImageList_Create(20, 20, ILC_COLOR24 | ILC_MASK, 46, 0);
    if (himl)
        ImageList_AddMasked(himl, hbm, RGB(255, 0, 255));
    DeleteObject(hbm);
    return himl;
}

// The bars are drawn the classic way, as in Windows 98, not with the visual style.
static void ClassicLook(HWND hwnd)
{
    typedef HRESULT (WINAPI *SETWINDOWTHEME)(HWND, LPCWSTR, LPCWSTR);
    static SETWINDOWTHEME s_pfn = (SETWINDOWTHEME)GetProcAddress(LoadLibraryW(L"uxtheme.dll"), "SetWindowTheme");
    if (hwnd && s_pfn)
        s_pfn(hwnd, L"", L"");
}

// *** the bars ***

void CFolderWindow::_CreateBars()
{
    _hwndRebar = CreateWindowExW(WS_EX_TOOLWINDOW, REBARCLASSNAMEW, NULL,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | RBS_VARHEIGHT | RBS_BANDBORDERS |
        RBS_DBLCLKTOGGLE | CCS_NODIVIDER,
        0, 0, 0, 0, _hwnd, (HMENU)(UINT_PTR)IDC_REBAR, hinstCabinet, NULL);
    ClassicLook(_hwndRebar);

    _CreateMenuBar();
    _CreateBrand();
    _CreateStandardButtons();

    // Address bar, on a row of its own; Windows 98 has no Go button
    _hwndAddress = CreateWindowExW(0, WC_COMBOBOXEXW, NULL,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL,
        0, 0, 200, 250, _hwndRebar, (HMENU)(UINT_PTR)IDC_ADDRESS, hinstCabinet, NULL);
    if (_hwndAddress)
    {
        ClassicLook(_hwndAddress);
        ClassicLook((HWND)SendMessage(_hwndAddress, CBEM_GETCOMBOCONTROL, 0, 0));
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

// A band's height and least width, from what is in it now.
void CFolderWindow::_SizeBand(UINT band, HWND hwndChild)
{
    SIZE size = {};
    SendMessage(hwndChild, TB_AUTOSIZE, 0, 0);
    SendMessage(hwndChild, TB_GETMAXSIZE, 0, (LPARAM)&size);
    int index = (int)SendMessage(_hwndRebar, RB_IDTOINDEX, band, 0);
    if (index < 0)
        return;
    REBARBANDINFOW rbbi = { sizeof(rbbi) };
    rbbi.fMask = RBBIM_CHILDSIZE | RBBIM_IDEALSIZE;
    rbbi.cxMinChild = 0;
    rbbi.cyMinChild = size.cy;
    rbbi.cxIdeal = size.cx;
    SendMessage(_hwndRebar, RB_SETBANDINFOW, index, (LPARAM)&rbbi);
}

// The menu bar: the menus' names as buttons of a toolbar. Pressing one drops its
// menu; while one is open, moving to another, or Left and Right, opens that one.
void CFolderWindow::_CreateMenuBar()
{
    _hwndMenuBar = CreateWindowExW(0, TOOLBARCLASSNAMEW, NULL,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TBSTYLE_FLAT | TBSTYLE_LIST | TBSTYLE_TRANSPARENT |
        CCS_NODIVIDER | CCS_NORESIZE | CCS_NOPARENTALIGN,
        0, 0, 0, 0, _hwndRebar, (HMENU)(UINT_PTR)IDC_MENUBAR, hinstCabinet, NULL);
    if (!_hwndMenuBar)
        return;
    ClassicLook(_hwndMenuBar);
    SendMessage(_hwndMenuBar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SendMessage(_hwndMenuBar, TB_SETIMAGELIST, 0, 0);
    SendMessage(_hwndMenuBar, TB_SETBITMAPSIZE, 0, MAKELONG(0, 0));
    SendMessage(_hwndMenuBar, TB_SETDRAWTEXTFLAGS, DT_HIDEPREFIX, 0);

    REBARBANDINFOW band = { sizeof(band) };
    band.fMask = RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE | RBBIM_ID;
    band.fStyle = RBBS_CHILDEDGE | RBBS_GRIPPERALWAYS;
    band.hwndChild = _hwndMenuBar;
    band.wID = BAND_MENU;
    SendMessage(_hwndRebar, RB_INSERTBANDW, (WPARAM)-1, (LPARAM)&band);
    _SetMenuBar(_hmenuFrame);
}

void CFolderWindow::_SetMenuBar(HMENU hmenu)
{
    _hmenuBar = hmenu;
    if (!_hwndMenuBar)
        return;
    SendMessage(_hwndMenuBar, WM_SETREDRAW, FALSE, 0);
    while (SendMessage(_hwndMenuBar, TB_DELETEBUTTON, 0, 0))
        ;
    int count = hmenu ? GetMenuItemCount(hmenu) : 0;
    for (int i = 0; i < count && IDM_MENUBAR_FIRST + i <= IDM_MENUBAR_LAST; i++)
    {
        WCHAR szText[64] = L"";
        MENUITEMINFOW mii = { sizeof(mii) };
        mii.fMask = MIIM_STRING;
        mii.dwTypeData = szText;
        mii.cch = ARRAYSIZE(szText);
        GetMenuItemInfoW(hmenu, i, TRUE, &mii);
        TBBUTTON button = { I_IMAGENONE, IDM_MENUBAR_FIRST + i, TBSTATE_ENABLED, BTNS_BUTTON | BTNS_AUTOSIZE,
            {0}, 0, (INT_PTR)szText };
        SendMessage(_hwndMenuBar, TB_ADDBUTTONSW, 1, (LPARAM)&button);
    }
    SendMessage(_hwndMenuBar, WM_SETREDRAW, TRUE, 0);
    _SizeBand(BAND_MENU, _hwndMenuBar);
    InvalidateRect(_hwndMenuBar, NULL, TRUE);
}

// The Windows logo at the right end of the menu bar's row, from Windows 98's
// own pictures; it turns while a folder opens. Without those, no logo.
void CFolderWindow::_CreateBrand()
{
    HMODULE hmod = Win98Browseui();
    if (!hmod)
        return;
    static const struct { int id; int cx; } logos[] = { { WIN98_LOGO_22, 22 }, { WIN98_LOGO_26, 26 }, { WIN98_LOGO_38, 38 } };
    _hbmBrand = (HBITMAP)LoadImageW(hmod, MAKEINTRESOURCEW(logos[0].id), IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
    _cxBrand = logos[0].cx;
    BITMAP bm;
    if (!_hbmBrand || !GetObject(_hbmBrand, sizeof(bm), &bm) || bm.bmHeight < _cxBrand)
        return;
    _cBrandFrames = bm.bmHeight / _cxBrand;

    WNDCLASSEXW wc = { sizeof(wc) };
    if (!GetClassInfoExW(hinstCabinet, L"ExplorerEx.Brand", &wc))
    {
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = s_BrandProc;
        wc.hInstance = hinstCabinet;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = L"ExplorerEx.Brand";
        RegisterClassExW(&wc);
    }
    _hwndBrand = CreateWindowExW(0, L"ExplorerEx.Brand", NULL, WS_CHILD | WS_VISIBLE,
        0, 0, _cxBrand, _cxBrand, _hwndRebar, (HMENU)(UINT_PTR)IDC_BRAND, hinstCabinet, NULL);
    if (!_hwndBrand)
        return;
    SetWindowLongPtr(_hwndBrand, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    REBARBANDINFOW band = { sizeof(band) };
    band.fMask = RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE | RBBIM_ID | RBBIM_SIZE;
    band.fStyle = RBBS_FIXEDSIZE | RBBS_NOGRIPPER;
    band.hwndChild = _hwndBrand;
    band.cxMinChild = band.cx = _cxBrand;
    band.cyMinChild = _cxBrand;
    band.wID = BAND_BRAND;
    SendMessage(_hwndRebar, RB_INSERTBANDW, (WPARAM)-1, (LPARAM)&band);
}

LRESULT CALLBACK CFolderWindow::s_BrandProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CFolderWindow* pfw = reinterpret_cast<CFolderWindow*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    if (uMsg == WM_PAINT && pfw && pfw->_hbmBrand)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HDC hdcMem = CreateCompatibleDC(hdc);
        HGDIOBJ old = SelectObject(hdcMem, pfw->_hbmBrand);
        int x = (rc.right - pfw->_cxBrand) / 2, y = (rc.bottom - pfw->_cxBrand) / 2;
        BitBlt(hdc, x, y, pfw->_cxBrand, pfw->_cxBrand, hdcMem, 0, pfw->_iBrandFrame * pfw->_cxBrand, SRCCOPY);
        SelectObject(hdcMem, old);
        DeleteDC(hdcMem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

void CFolderWindow::_AnimateBrand(BOOL fStart)
{
    if (!_hwndBrand || _cBrandFrames < 2)
        return;
    if (fStart)
    {
        _cBrandTicks = 2 * (_cBrandFrames - 1);     // twice round
        SetTimer(_hwnd, TIMER_BRAND, 50, NULL);
        return;
    }
    if (_cBrandTicks > 0)
    {
        _cBrandTicks--;
        _iBrandFrame = 1 + (_iBrandFrame % (_cBrandFrames - 1));   // frame 0 is the still logo
    }
    if (_cBrandTicks <= 0)
    {
        KillTimer(_hwnd, TIMER_BRAND);
        _iBrandFrame = 0;
    }
    InvalidateRect(_hwndBrand, NULL, FALSE);
}

// Standard Buttons: Windows 98's pictures and order, with their names under
// them (View > Toolbars > Text Labels). Without the 98 files, Windows' own pictures.
void CFolderWindow::_CreateStandardButtons()
{
    _hwndToolbar = CreateWindowExW(0, TOOLBARCLASSNAMEW, NULL,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TBSTYLE_FLAT | TBSTYLE_TOOLTIPS | TBSTYLE_TRANSPARENT |
        CCS_NODIVIDER | CCS_NORESIZE | CCS_NOPARENTALIGN,
        0, 0, 0, 0, _hwndRebar, (HMENU)(UINT_PTR)IDC_TOOLBAR, hinstCabinet, NULL);
    if (!_hwndToolbar)
        return;
    ClassicLook(_hwndToolbar);
    SendMessage(_hwndToolbar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SendMessage(_hwndToolbar, TB_SETEXTENDEDSTYLE, 0, TBSTYLE_EX_DRAWDDARROWS);

    int iBack, iForward, iUp, iCut, iCopy, iPaste, iUndo, iDelete, iProperties, iViews;
    _himlCold = LoadWin98Strip(WIN98_STRIP_COLD);
    _himlHot = _himlCold ? LoadWin98Strip(WIN98_STRIP_HOT) : NULL;
    if (_himlCold)
    {
        SendMessage(_hwndToolbar, TB_SETIMAGELIST, 0, (LPARAM)_himlCold);
        if (_himlHot)
            SendMessage(_hwndToolbar, TB_SETHOTIMAGELIST, 0, (LPARAM)_himlHot);
        iBack = W98_BACK; iForward = W98_FORWARD; iUp = W98_UP; iCut = W98_CUT; iCopy = W98_COPY;
        iPaste = W98_PASTE; iUndo = W98_UNDO; iDelete = W98_DELETE; iProperties = W98_PROPERTIES; iViews = W98_VIEWS;
    }
    else
    {
        TBADDBITMAP bitmaps = { HINST_COMMCTRL, IDB_HIST_LARGE_COLOR };
        int iHist = (int)SendMessage(_hwndToolbar, TB_ADDBITMAP, 0, (LPARAM)&bitmaps);
        bitmaps.nID = IDB_STD_LARGE_COLOR;
        int iStd = (int)SendMessage(_hwndToolbar, TB_ADDBITMAP, 0, (LPARAM)&bitmaps);
        bitmaps.nID = IDB_VIEW_LARGE_COLOR;
        int iView = (int)SendMessage(_hwndToolbar, TB_ADDBITMAP, 0, (LPARAM)&bitmaps);
        iBack = iHist + HIST_BACK; iForward = iHist + HIST_FORWARD; iUp = iView + VIEW_PARENTFOLDER;
        iCut = iStd + STD_CUT; iCopy = iStd + STD_COPY; iPaste = iStd + STD_PASTE; iUndo = iStd + STD_UNDO;
        iDelete = iStd + STD_DELETE; iProperties = iStd + STD_PROPERTIES; iViews = iView + VIEW_LARGEICONS;
    }
    _iViewsImage = iViews;

    const TBBUTTON buttons[] =
    {
        { iBack,       IDM_FW_BACK,       0,               BTNS_DROPDOWN, {0}, 0, (INT_PTR)L"Back" },
        { iForward,    IDM_FW_FORWARD,    0,               BTNS_DROPDOWN, {0}, 0, (INT_PTR)L"Forward" },
        { iUp,         IDM_FW_UP,         0,               BTNS_BUTTON,   {0}, 0, (INT_PTR)L"Up" },
        { 0,           0,                 TBSTATE_ENABLED, BTNS_SEP,      {0}, 0, 0 },
        { iCut,        IDM_FW_CUT,        TBSTATE_ENABLED, BTNS_BUTTON,   {0}, 0, (INT_PTR)L"Cut" },
        { iCopy,       IDM_FW_COPY,       TBSTATE_ENABLED, BTNS_BUTTON,   {0}, 0, (INT_PTR)L"Copy" },
        { iPaste,      IDM_FW_PASTE,      TBSTATE_ENABLED, BTNS_BUTTON,   {0}, 0, (INT_PTR)L"Paste" },
        { 0,           0,                 TBSTATE_ENABLED, BTNS_SEP,      {0}, 0, 0 },
        { iUndo,       IDM_FW_UNDO,       TBSTATE_ENABLED, BTNS_BUTTON,   {0}, 0, (INT_PTR)L"Undo" },
        { 0,           0,                 TBSTATE_ENABLED, BTNS_SEP,      {0}, 0, 0 },
        { iDelete,     IDM_FW_DELETE,     TBSTATE_ENABLED, BTNS_BUTTON,   {0}, 0, (INT_PTR)L"Delete" },
        { iProperties, IDM_FW_PROPERTIES, TBSTATE_ENABLED, BTNS_BUTTON,   {0}, 0, (INT_PTR)L"Properties" },
        { 0,           0,                 TBSTATE_ENABLED, BTNS_SEP,      {0}, 0, 0 },
        { iViews,      IDM_FW_VIEWS,      TBSTATE_ENABLED, BTNS_DROPDOWN, {0}, 0, (INT_PTR)L"Views" },
    };
    SendMessage(_hwndToolbar, TB_ADDBUTTONSW, ARRAYSIZE(buttons), (LPARAM)buttons);

    REBARBANDINFOW band = { sizeof(band) };
    band.fMask = RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE | RBBIM_ID;
    band.fStyle = RBBS_BREAK | RBBS_CHILDEDGE | RBBS_GRIPPERALWAYS;
    band.hwndChild = _hwndToolbar;
    band.wID = BAND_TOOLBAR;
    SendMessage(_hwndRebar, RB_INSERTBANDW, (WPARAM)-1, (LPARAM)&band);
    _SetTextLabels(_fTextLabels);
}

// With labels, each button's name is under its picture; without, it is its tooltip.
void CFolderWindow::_SetTextLabels(BOOL fLabels)
{
    _fTextLabels = fLabels;
    if (!_hwndToolbar)
        return;
    SendMessage(_hwndToolbar, TB_SETMAXTEXTROWS, fLabels ? 1 : 0, 0);
    // the buttons all as wide as the widest, as in Windows 98, only with labels
    int count = (int)SendMessage(_hwndToolbar, TB_BUTTONCOUNT, 0, 0);
    for (int i = 0; i < count; i++)
    {
        TBBUTTONINFOW tbbi = { sizeof(tbbi) };
        tbbi.dwMask = TBIF_BYINDEX | TBIF_STYLE;
        if (SendMessage(_hwndToolbar, TB_GETBUTTONINFOW, i, (LPARAM)&tbbi) && !(tbbi.fsStyle & BTNS_SEP))
        {
            tbbi.fsStyle = (BYTE)(fLabels ? (tbbi.fsStyle & ~BTNS_AUTOSIZE) : (tbbi.fsStyle | BTNS_AUTOSIZE));
            SendMessage(_hwndToolbar, TB_SETBUTTONINFOW, i, (LPARAM)&tbbi);
        }
    }
    SendMessage(_hwndToolbar, TB_SETBUTTONSIZE, 0, 0);
    _SizeBand(BAND_TOOLBAR, _hwndToolbar);
    _Layout();
}

// Back's and Forward's lists: the folders that far back or forward.
void CFolderWindow::_HistoryMenu(int delta, const RECT& rcButton)
{
    HMENU hmenu = CreatePopupMenu();
    if (!hmenu)
        return;
    int cItems = 0;
    for (int step = 1; step <= 9; step++)
    {
        ptrdiff_t i = (ptrdiff_t)_iHistory + delta * step;
        if (i < 0 || i >= (ptrdiff_t)_history.size())
            break;
        PWSTR pszName = NULL;
        if (SUCCEEDED(SHGetNameFromIDList(_history[i], SIGDN_NORMALDISPLAY, &pszName)))
        {
            AppendMenuW(hmenu, MF_STRING, step, pszName);
            CoTaskMemFree(pszName);
            cItems++;
        }
    }
    if (cItems)
    {
        TPMPARAMS tpm = { sizeof(tpm), rcButton };
        int step = TrackPopupMenuEx(hmenu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_VERTICAL | TPM_RETURNCMD,
            rcButton.left, rcButton.bottom, _hwnd, &tpm);
        if (step > 0)
        {
            size_t i = (size_t)((ptrdiff_t)_iHistory + delta * step);
            // through the history to there, as Back or Forward pressed that many times
            _iHistory = i - delta;
            _Navigate(_history[i], delta < 0 ? NAV_BACK : NAV_FORWARD);
        }
    }
    DestroyMenu(hmenu);
}

static const struct { UINT mode; LPCWSTR name; } c_views[] =
{
    { FVM_ICON,      L"Lar&ge Icons" },
    { FVM_SMALLICON, L"S&mall Icons" },
    { FVM_LIST,      L"&List" },
    { FVM_DETAILS,   L"&Details" },
};

void CFolderWindow::_ViewsMenu(const RECT& rcButton)
{
    IFolderView* pfv;
    if (!_psv || FAILED(_psv->QueryInterface(IID_PPV_ARGS(&pfv))))
        return;
    UINT current = 0;
    pfv->GetCurrentViewMode(&current);
    HMENU hmenu = CreatePopupMenu();
    if (hmenu)
    {
        for (UINT i = 0; i < ARRAYSIZE(c_views); i++)
        {
            AppendMenuW(hmenu, MF_STRING, i + 1, c_views[i].name);
            if (c_views[i].mode == current)
                CheckMenuRadioItem(hmenu, 1, ARRAYSIZE(c_views), i + 1, MF_BYCOMMAND);
        }
        TPMPARAMS tpm = { sizeof(tpm), rcButton };
        UINT choice = TrackPopupMenuEx(hmenu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_VERTICAL | TPM_RETURNCMD,
            rcButton.left, rcButton.bottom, _hwnd, &tpm);
        if (choice)
            pfv->SetCurrentViewMode(c_views[choice - 1].mode);
        DestroyMenu(hmenu);
    }
    pfv->Release();
}

// The Views button itself: the next of the four views.
void CFolderWindow::_NextView()
{
    IFolderView* pfv;
    if (!_psv || FAILED(_psv->QueryInterface(IID_PPV_ARGS(&pfv))))
        return;
    UINT current = 0;
    pfv->GetCurrentViewMode(&current);
    UINT next = 0;
    for (UINT i = 0; i < ARRAYSIZE(c_views); i++)
        if (c_views[i].mode == current)
            next = (i + 1) % ARRAYSIZE(c_views);
    pfv->SetCurrentViewMode(c_views[next].mode);
    pfv->Release();
}

// *** the menu bar's menus ***

static thread_local CFolderWindow* t_pfwTracking;   // each folder window has a thread of its own

void CFolderWindow::_TrackMenuBar(int iMenu, BOOL fByKey)
{
    while (iMenu >= 0 && _hmenuBar)
    {
        HMENU hmenuPopup = GetSubMenu(_hmenuBar, iMenu);
        UINT idButton = IDM_MENUBAR_FIRST + iMenu;
        if (!hmenuPopup)
            break;
        RECT rc;
        if (!SendMessage(_hwndMenuBar, TB_GETRECT, idButton, (LPARAM)&rc))
            break;
        MapWindowPoints(_hwndMenuBar, NULL, reinterpret_cast<POINT*>(&rc), 2);

        _iMenuHot = iMenu;
        _iMenuNext = -1;
        _hmenuSelected = NULL;
        _fSelectedOpens = FALSE;
        SendMessage(_hwndMenuBar, TB_SETHOTITEM, (WPARAM)-1, 0);
        SendMessage(_hwndMenuBar, TB_PRESSBUTTON, idButton, TRUE);
        t_pfwTracking = this;
        _hhookMenu = SetWindowsHookExW(WH_MSGFILTER, s_MenuFilter, NULL, GetCurrentThreadId());
        if (fByKey)
            PostMessage(_hwnd, WM_KEYDOWN, VK_DOWN, 0);    // with the first item selected
        TPMPARAMS tpm = { sizeof(tpm), rc };
        TrackPopupMenuEx(hmenuPopup, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_VERTICAL, rc.left, rc.bottom, _hwnd, &tpm);
        if (_hhookMenu)
            UnhookWindowsHookEx(_hhookMenu);
        _hhookMenu = NULL;
        t_pfwTracking = NULL;
        if (_hwndMenuBar)
            SendMessage(_hwndMenuBar, TB_PRESSBUTTON, idButton, FALSE);
        _iMenuHot = -1;

        iMenu = _iMenuNext;
        fByKey = _fMenuNextByKey;
    }
    if (_InMenuMode())
        _ExitMenuMode();
}

LRESULT CALLBACK CFolderWindow::s_MenuFilter(int code, WPARAM wParam, LPARAM lParam)
{
    CFolderWindow* pfw = t_pfwTracking;
    if (code == MSGF_MENU && pfw && pfw->_OnMenuFilter(reinterpret_cast<MSG*>(lParam)))
        return TRUE;
    return CallNextHookEx(pfw ? pfw->_hhookMenu : NULL, code, wParam, lParam);
}

// While a menu is open: the mouse on another menu's name, or Left/Right past
// the menu's edge, closes it and opens that one.
BOOL CFolderWindow::_OnMenuFilter(MSG* pmsg)
{
    int count = _hmenuBar ? GetMenuItemCount(_hmenuBar) : 0;
    if (count <= 0)
        return FALSE;
    switch (pmsg->message)
    {
    case WM_MOUSEMOVE:
    {
        POINT pt = pmsg->pt;
        ScreenToClient(_hwndMenuBar, &pt);
        RECT rcBar;
        GetClientRect(_hwndMenuBar, &rcBar);
        if (!PtInRect(&rcBar, pt))
            break;
        int index = (int)SendMessage(_hwndMenuBar, TB_HITTEST, 0, (LPARAM)&pt);
        if (index >= 0 && index < count && index != _iMenuHot)
        {
            _iMenuNext = index;
            _fMenuNextByKey = FALSE;
            EndMenu();
            return TRUE;
        }
        break;
    }
    case WM_KEYDOWN:
        if (pmsg->wParam == VK_LEFT && (_hmenuSelected == NULL || _hmenuSelected == GetSubMenu(_hmenuBar, _iMenuHot)))
        {
            _iMenuNext = (_iMenuHot + count - 1) % count;
            _fMenuNextByKey = TRUE;
            EndMenu();
            return TRUE;
        }
        if (pmsg->wParam == VK_RIGHT && !_fSelectedOpens)
        {
            _iMenuNext = (_iMenuHot + 1) % count;
            _fMenuNextByKey = TRUE;
            EndMenu();
            return TRUE;
        }
        break;
    }
    return FALSE;
}

// Alt or F10: the menu bar takes the keyboard, its first menu lit.
void CFolderWindow::_EnterMenuMode()
{
    if (!_hwndMenuBar || _InMenuMode())
        return;
    _hwndFocusBeforeMenu = GetFocus();
    if (!_hwndFocusBeforeMenu)
        _hwndFocusBeforeMenu = _hwnd;
    SendMessage(_hwndMenuBar, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEACCEL), 0);
    SetFocus(_hwndMenuBar);
    SendMessage(_hwndMenuBar, TB_SETHOTITEM, 0, 0);
}

void CFolderWindow::_ExitMenuMode()
{
    HWND hwndFocus = _hwndFocusBeforeMenu;
    _hwndFocusBeforeMenu = NULL;
    if (_hwndMenuBar)
    {
        SendMessage(_hwndMenuBar, TB_SETHOTITEM, (WPARAM)-1, 0);
        SendMessage(_hwndMenuBar, WM_CHANGEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEACCEL), 0);
    }
    if (hwndFocus && IsWindow(hwndFocus))
        SetFocus(hwndFocus);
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
            if (HMENU hmenuToolbars = CreatePopupMenu())
            {
                AppendMenuW(hmenuToolbars, MF_STRING, IDM_FW_TOOLBAR, L"&Standard Buttons");
                AppendMenuW(hmenuToolbars, MF_STRING, IDM_FW_ADDRESSBAR, L"&Address Bar");
                AppendMenuW(hmenuToolbars, MF_SEPARATOR, 0, NULL);
                AppendMenuW(hmenuToolbars, MF_STRING, IDM_FW_TEXTLABELS, L"&Text Labels");
                InsertMenuW(hmenuPopup, 0, MF_BYPOSITION | MF_POPUP, (UINT_PTR)hmenuToolbars, L"&Toolbars");
            }
            // Windows 98's order: Toolbars, Status Bar, Explorer Bar
            InsertMenuW(hmenuPopup, 1, MF_BYPOSITION | MF_STRING, IDM_FW_STATUSBAR, L"Status &Bar");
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
    if (_hwndRebar)
    {
        int index = (int)SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_MENU, 0);
        if (index >= 0)
            SendMessage(_hwndRebar, RB_MAXIMIZEBAND, index, FALSE);
    }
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
    // the menu bar's band always stays, so the rebar does too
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
    _AnimateBrand(TRUE);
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
    // menu mode: the menu bar has the keyboard
    if (_InMenuMode() && pmsg->hwnd == _hwndMenuBar)
    {
        if (pmsg->message == WM_KEYDOWN)
        {
            int hot = (int)SendMessage(_hwndMenuBar, TB_GETHOTITEM, 0, 0);
            switch (pmsg->wParam)
            {
            case VK_ESCAPE:
                _ExitMenuMode();
                return TRUE;
            case VK_DOWN:
            case VK_UP:
            case VK_RETURN:
            case VK_SPACE:
                _TrackMenuBar(hot >= 0 ? hot : 0, TRUE);
                return TRUE;
            }
            return FALSE;   // Left and Right move along the menu bar
        }
        if (pmsg->message == WM_CHAR)
        {
            UINT id;
            if (SendMessage(_hwndMenuBar, TB_MAPACCELERATORW, pmsg->wParam, (LPARAM)&id))
                _TrackMenuBar(id - IDM_MENUBAR_FIRST, TRUE);
            else
                MessageBeep(0);
            return TRUE;
        }
    }
    if (_InMenuMode() && (pmsg->message == WM_LBUTTONDOWN || pmsg->message == WM_RBUTTONDOWN) &&
        pmsg->hwnd != _hwndMenuBar)
        _ExitMenuMode();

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
    case IDM_FW_UNDO:       _InvokeOnView("undo", TRUE); return;
    case IDM_FW_VIEWS:      _NextView(); return;
    case IDM_FW_TEXTLABELS: _SetTextLabels(!_fTextLabels); return;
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

    // a menu's name on the menu bar, chosen from the keyboard
    if (id >= IDM_MENUBAR_FIRST && id <= IDM_MENUBAR_LAST)
    {
        _TrackMenuBar(id - IDM_MENUBAR_FIRST, TRUE);
        return;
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
    CheckMenuItem(hmenu, IDM_FW_TEXTLABELS, MF_BYCOMMAND | (_fTextLabels ? MF_CHECKED : MF_UNCHECKED));
    EnableMenuItem(hmenu, IDM_FW_TEXTLABELS, MF_BYCOMMAND | (_IsBandShown(BAND_TOOLBAR) ? MF_ENABLED : MF_GRAYED));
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
        // a menu's name pressed: its menu drops at once, as from a menu bar
        if (pnm->hwndFrom == _hwndMenuBar && pnm->code == NM_LDOWN)
        {
            NMMOUSE* pmouse = reinterpret_cast<NMMOUSE*>(lParam);
            if (pmouse->dwItemSpec >= IDM_MENUBAR_FIRST && pmouse->dwItemSpec <= IDM_MENUBAR_LAST)
            {
                if (_InMenuMode())
                    _ExitMenuMode();
                _TrackMenuBar((int)(pmouse->dwItemSpec - IDM_MENUBAR_FIRST), FALSE);
                return TRUE;
            }
            break;
        }
        // Back's and Forward's lists, Views' list
        if (pnm->hwndFrom == _hwndToolbar && pnm->code == TBN_DROPDOWN)
        {
            NMTOOLBARW* ptb = reinterpret_cast<NMTOOLBARW*>(lParam);
            RECT rc = ptb->rcButton;
            MapWindowPoints(_hwndToolbar, NULL, reinterpret_cast<POINT*>(&rc), 2);
            if (ptb->iItem == IDM_FW_BACK)
                _HistoryMenu(-1, rc);
            else if (ptb->iItem == IDM_FW_FORWARD)
                _HistoryMenu(1, rc);
            else if (ptb->iItem == IDM_FW_VIEWS)
                _ViewsMenu(rc);
            return TBDDRET_DEFAULT;
        }
        break;
    }

    // Alt, F10 and Alt+letter: the menu bar, which is a band, not the window's menu
    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_KEYMENU && _hwndMenuBar)
        {
            if (lParam == 0)
            {
                _InMenuMode() ? _ExitMenuMode() : _EnterMenuMode();
                return 0;
            }
            if (lParam != ' ')
            {
                UINT id;
                if (SendMessage(_hwndMenuBar, TB_MAPACCELERATORW, (WPARAM)lParam, (LPARAM)&id))
                {
                    if (!_InMenuMode())
                        _EnterMenuMode();
                    _TrackMenuBar(id - IDM_MENUBAR_FIRST, TRUE);
                }
                else
                {
                    MessageBeep(0);
                }
                return 0;
            }
        }
        break;

    case WM_TIMER:
        if (wParam == TIMER_BRAND)
        {
            _AnimateBrand(FALSE);
            return 0;
        }
        break;

    case WM_MENUSELECT:
        // which menu's item is lit, for Left and Right on the menu bar
        _hmenuSelected = reinterpret_cast<HMENU>(lParam);
        _fSelectedOpens = (HIWORD(wParam) & MF_POPUP) != 0;
        if (_hwndView)
            return SendMessage(_hwndView, uMsg, wParam, lParam);
        break;

    case WM_INITMENUPOPUP:
        _OnInitMenuPopup(reinterpret_cast<HMENU>(wParam));
        // and the view's items in it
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
        KillTimer(_hwnd, TIMER_BRAND);
        // the frame's own menus; a merged one is the view's
        _hmenuBar = NULL;
        if (_hmenuFrame)
            DestroyMenu(_hmenuFrame);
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
    _SetMenuBar(hmenuShared ? hmenuShared : _hmenuFrame);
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
