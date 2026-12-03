#include "pch.h"
#include "cabinet.h"
#include "FolderWindow.h"
#include <shldisp.h>     // IAutoComplete2
#include <winnetwk.h>    // Map and Disconnect Network Drive
#include <mmsystem.h>    // the navigation sound
#include <propvarutil.h> // ID lists to ShellWindows
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "mpr.lib")

// ExplorerEx's folder window. The frame is the shell browser (IShellBrowser)
// that the folder's own view lives in; menus are merged with the view's in the
// way Windows' shell defines (InsertMenusSB / SetMenuSB and the FCIDM_ ranges),
// so the view adds its own File, Edit and View commands.

#define FOLDER_CLASS        L"CabinetWClass"
#define FOLDER_KEY          L"Software\\ExplorerEx\\FolderWindow"
#define CX_SPLITTER         4
#define CX_TREE_DEFAULT     200
#define CX_TREE_MIN         60

// The frame's commands, in the browser's range (the view's is below 0x8000).
// Those on the menus are the numbers Windows 98's own menu (BROWSELC.DLL,
// MENU 266) gives them, so that menu can be used as it is.
#define IDM_FW_CLOSE        0xA021
#define IDM_FW_UP           0xA022
#define IDM_FW_DELETE       0xA023
#define IDM_FW_PROPERTIES   0xA025
#define IDM_FW_CUT          0xA041
#define IDM_FW_COPY         0xA042
#define IDM_FW_PASTE        0xA043
#define IDM_FW_MAPDRIVE     0xA081
#define IDM_FW_DISCONNECT   0xA082
#define IDM_FW_ABOUT        0xA102
#define IDM_FW_BACK         0xA121
#define IDM_FW_FORWARD      0xA122
#define IDM_FW_FOLDEROPTIONS 0xA123
#define IDM_FW_MYCOMPUTER   0xA132
#define IDM_FW_INETOPTIONS  0xA171
#define IDM_FW_ORGANIZEFAV  0xA172
#define IDM_FW_ADDFAV       0xA173
#define IDM_FW_SYNCHRONIZE  0xA176
#define IDM_FW_FAVEMPTY     0xA17E
#define IDM_FW_TOOLBARS     0xA201      // the Toolbars submenu
#define IDM_FW_STATUSBAR    0xA202
#define IDM_FW_TOOLBAR      0xA204      // Standard Buttons
#define IDM_FW_ADDRESSBAR   0xA205
#define IDM_FW_TEXTLABELS   0xA207
#define IDM_FW_REFRESH      0xA220
#define IDM_FW_BAR_SEARCH   0xA231
#define IDM_FW_BAR_FAVORITES 0xA232
#define IDM_FW_BAR_HISTORY  0xA233
#define IDM_FW_BAR_FOLDERS  0xA235
#define IDM_FW_UNDO         0xA321

// Windows 98's menus: the folder window's, and the Toolbars submenu's items
#define WIN98_MENU_FRAME    266
#define WIN98_MENU_TOOLBARS 264

// the frame's own windows and commands, past all of Windows 98's numbers
#define IDC_REBAR           0xA500
#define IDC_TOOLBAR         0xA501
#define IDC_ADDRESS         0xA502
#define IDC_STATUS          0xA503
#define IDC_MENUBAR         0xA504
#define IDC_BRAND           0xA505
#define IDC_SEARCHEDIT      0xA506
#define IDM_FW_BAR_CLOSE    0xA507
#define IDM_FW_SEARCH_NOW   0xA508
#define IDM_FW_VIEWS        0xA509
#define IDM_FAV_FIRST       0xA600      // the Favorites menu's favorites
#define IDM_FAV_LAST        0xA6FF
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
    friend class CFolderAuto;
    void _RegisterWindow();
    void _RevokeWindow();
    void _ReportNavigate();
    IShellWindows* _psw;            // Windows' list of the shell's open windows
    long _lSWCookie;
    class CFolderAuto* _pauto;      // what that list hands to programs for this window
    ~CFolderWindow();

    static LRESULT CALLBACK s_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT _WndProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _CreateBars();
    void _AddMenus(HMENU hmenu);
    void _NavigateKnown(REFKNOWNFOLDERID kfid);
    void _AddFavorite();
    void _FillFavorites(HMENU hmenu);
    void _OpenFavorite(UINT index);
    void _LoadBrand(int cx);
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
    void _SizeMenuBand();
    BOOL _MenuBandEvent(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT* plres);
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

    // The menu bar: Windows' own menu band (CLSID_MenuBand), as in Windows' own
    // folder windows and Windows 98's, a band of the rebar.
    IShellMenu* _psmBar;
    IMenuBand* _pmbBar;
    IDeskBand* _pdbBar;
    IWinEventHandler* _pwehBar;     // its toolbar's notices, which a band's host hands it
    HWND _hwndMenuBar;              // its window
    HMENU _hmenuBar;                // the menu it shows: the frame's, or the one merged with the view's

    HIMAGELIST _himlCold;           // Standard Buttons pictures
    HIMAGELIST _himlHot;
    BOOL _fTextLabels;
    UINT _iViewsImage;

    std::vector<PIDLIST_ABSOLUTE> _favorites;   // what the Favorites menu lists, while it is open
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
    _psw(NULL), _lSWCookie(0), _pauto(NULL),
    _cxTree(CX_TREE_DEFAULT), _fSyncingTree(FALSE), _fDragSplitter(FALSE), _bar(BAR_NONE),
    _hwndBarTitle(NULL), _hwndBarClose(NULL), _hwndSearchLabel(NULL), _hwndSearchEdit(NULL), _hwndSearchGo(NULL),
    _hfontMarlett(NULL), _psmBar(NULL), _pmbBar(NULL), _pdbBar(NULL), _pwehBar(NULL), _hwndMenuBar(NULL), _hmenuBar(NULL),
    _himlCold(NULL), _himlHot(NULL), _fTextLabels(TRUE), _iViewsImage(0),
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
    for (PIDLIST_ABSOLUTE pidl : _favorites)
        ILFree(pidl);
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
    _RegisterWindow();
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

// Measured on Windows 98's own folder window (its browseui and comctl32,
// run as they are): the bands have no space around what is in them (the
// menu row is 22 pixels inside), and the logo is the 22-pixel one, centred
// in a band 38 pixels wide filled with the logo's own background.
#define CX_BRAND_BAND       38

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

// Windows 98's sunken edge round the folder view and the Folders pane,
// drawn the classic way.
static void ClientEdge(HWND hwnd)
{
    if (!hwnd)
        return;
    ClassicLook(hwnd);
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, GetWindowLongPtr(hwnd, GWL_EXSTYLE) | WS_EX_CLIENTEDGE);
    SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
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
        band.fStyle = RBBS_BREAK | RBBS_GRIPPERALWAYS;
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

// Lines for the debug output, which the trial run collects.
static void DbgTrace(PCWSTR pszFormat, ...)
{
    WCHAR sz[512];
    va_list args;
    va_start(args, pszFormat);
    StringCchVPrintfW(sz, ARRAYSIZE(sz), pszFormat, args);
    va_end(args);
    StringCchCatW(sz, ARRAYSIZE(sz), L"\n");
    OutputDebugStringW(sz);
}

// The menu band's site: its window is the rebar's; anything else it asks the
// frame.
class CMenuBandSite : public IOleWindow, public IInputObjectSite, public IServiceProvider
{
public:
    CMenuBandSite(HWND hwndParent, IUnknown* punkFrame) : _cRef(1), _hwndParent(hwndParent), _punkFrame(punkFrame)
    {
        _punkFrame->AddRef();
    }
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv)
    {
        static const QITAB qit[] =
        {
            QITABENT(CMenuBandSite, IOleWindow),
            QITABENT(CMenuBandSite, IInputObjectSite),
            QITABENT(CMenuBandSite, IServiceProvider),
            { 0 },
        };
        return QISearch(this, qit, riid, ppv);
    }
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&_cRef); }
    STDMETHODIMP_(ULONG) Release()
    {
        LONG cRef = InterlockedDecrement(&_cRef);
        if (!cRef)
        {
            _punkFrame->Release();
            delete this;
        }
        return cRef;
    }
    STDMETHODIMP GetWindow(HWND* phwnd) { *phwnd = _hwndParent; return S_OK; }
    STDMETHODIMP ContextSensitiveHelp(BOOL) { return E_NOTIMPL; }
    STDMETHODIMP OnFocusChangeIS(IUnknown*, BOOL) { return S_OK; }
    STDMETHODIMP QueryService(REFGUID guidService, REFIID riid, void** ppv)
    {
        return IUnknown_QueryService(_punkFrame, guidService, riid, ppv);
    }
private:
    LONG _cRef;
    HWND _hwndParent;
    IUnknown* _punkFrame;
};

void CFolderWindow::_CreateMenuBar()
{
    if (FAILED(CoCreateInstance(CLSID_MenuBand, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&_psmBar))))
        return;
    HRESULT hr = _psmBar->Initialize(NULL, (UINT)-1, ANCESTORDEFAULT, SMINIT_HORIZONTAL | SMINIT_TOPLEVEL);
    if (SUCCEEDED(hr))
        hr = _psmBar->SetMenu(_hmenuFrame, _hwnd, SMSET_DONTOWN);
    if (SUCCEEDED(hr))
    {
        CMenuBandSite* psite = new CMenuBandSite(_hwndRebar, static_cast<IShellBrowser*>(this));
        hr = IUnknown_SetSite(_psmBar, static_cast<IOleWindow*>(psite));
        psite->Release();
    }
    if (SUCCEEDED(hr))
        hr = _psmBar->QueryInterface(IID_PPV_ARGS(&_pdbBar));
    if (SUCCEEDED(hr))
        hr = _pdbBar->GetWindow(&_hwndMenuBar);
    DbgTrace(L"menu band: created %08X window %p parent %p rebar %p", hr, _hwndMenuBar,
        _hwndMenuBar ? GetParent(_hwndMenuBar) : NULL, _hwndRebar);
    if (FAILED(hr) || !_hwndMenuBar)
    {
        if (_pdbBar)
            _pdbBar->Release();
        _pdbBar = NULL;
        IUnknown_SetSite(_psmBar, NULL);
        _psmBar->Release();
        _psmBar = NULL;
        _hwndMenuBar = NULL;
        return;
    }
    _psmBar->QueryInterface(IID_PPV_ARGS(&_pmbBar));
    _psmBar->QueryInterface(IID_PPV_ARGS(&_pwehBar));
    ClassicLook(_hwndMenuBar);
    _hmenuBar = _hmenuFrame;

    REBARBANDINFOW band = { sizeof(band) };
    band.fMask = RBBIM_CHILD | RBBIM_STYLE | RBBIM_ID;
    band.fStyle = RBBS_GRIPPERALWAYS;
    band.hwndChild = _hwndMenuBar;
    band.wID = BAND_MENU;
    SendMessage(_hwndRebar, RB_INSERTBANDW, (WPARAM)-1, (LPARAM)&band);
    // A menu bar in a band site, not a menu within a menu: Windows' own frame says
    // so as it adds its menu band, and only then does a click open the menus.
    hr = IUnknown_Exec(_psmBar, &CLSID_MenuBand, MBANDCID_NOTAREALSITE, TRUE, NULL, NULL);
    DbgTrace(L"menu band: not a real site %08X, IMenuBand %p, events %p", hr, _pmbBar, _pwehBar);
    _pdbBar->ShowDW(TRUE);
    _SizeMenuBand();
}

// The menu band's sizes, as it gives them.
void CFolderWindow::_SizeMenuBand()
{
    int index = (_pdbBar && _hwndRebar) ? (int)SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_MENU, 0) : -1;
    if (index < 0)
        return;
    DESKBANDINFO dbi = {};
    dbi.dwMask = DBIM_MINSIZE | DBIM_ACTUAL;
    if (FAILED(_pdbBar->GetBandInfo(BAND_MENU, DBIF_VIEWMODE_NORMAL, &dbi)))
        return;
    REBARBANDINFOW rbbi = { sizeof(rbbi) };
    rbbi.fMask = RBBIM_CHILDSIZE | RBBIM_IDEALSIZE;
    rbbi.cxMinChild = dbi.ptMinSize.x;
    rbbi.cyMinChild = dbi.ptMinSize.y > 0 ? dbi.ptMinSize.y : dbi.ptActual.y;
    rbbi.cxIdeal = dbi.ptActual.x;
    SendMessage(_hwndRebar, RB_SETBANDINFOW, index, (LPARAM)&rbbi);
}

// The menu band's toolbar tells its parent, the rebar, of clicks and drawing; the
// rebar passes that on to the frame, which hands it to the band, as Windows' own
// band hosts do. Without it the menu band cannot open its menus.
BOOL CFolderWindow::_MenuBandEvent(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT* plres)
{
    *plres = 0;
    if (!_pwehBar || !hwnd)
        return FALSE;
    HRESULT hrOwner = _pwehBar->IsWindowOwner(hwnd);
    UINT code = uMsg == WM_NOTIFY ? reinterpret_cast<NMHDR*>(lParam)->code : LOWORD(wParam);
    BOOL fTrace = hwnd == _hwndMenuBar && (uMsg == WM_COMMAND ||
        (int)code == NM_LDOWN || (int)code == NM_CLICK || (int)code == TBN_DROPDOWN || (int)code == TBN_HOTITEMCHANGE);
    if (hrOwner != S_OK)
    {
        if (fTrace)
            DbgTrace(L"menu band: not its window %p (%08X)", hwnd, hrOwner);
        return FALSE;
    }
    HRESULT hr = _pwehBar->OnWinEvent(hwnd, uMsg, wParam, lParam, plres);
    if (fTrace)
        DbgTrace(L"menu band: msg %04X code %d -> %08X lres %Id", uMsg, (int)code, hr, *plres);
    return hr == S_OK;
}

void CFolderWindow::_SetMenuBar(HMENU hmenu)
{
    _hmenuBar = hmenu;
    if (!_psmBar)
        return;
    _psmBar->SetMenu(hmenu, _hwnd, SMSET_DONTOWN);
    _SizeMenuBand();
}

// The Windows logo at the right end of the menu bar's row, from Windows 98's
// own pictures; it turns while a folder opens. Without those, no logo.
void CFolderWindow::_CreateBrand()
{
    _LoadBrand(22);
    if (!_hbmBrand)
        return;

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
        0, 0, CX_BRAND_BAND, _cxBrand, _hwndRebar, (HMENU)(UINT_PTR)IDC_BRAND, hinstCabinet, NULL);
    if (!_hwndBrand)
        return;
    SetWindowLongPtr(_hwndBrand, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    REBARBANDINFOW band = { sizeof(band) };
    band.fMask = RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE | RBBIM_ID | RBBIM_SIZE;
    band.fStyle = RBBS_FIXEDSIZE | RBBS_NOGRIPPER;
    band.hwndChild = _hwndBrand;
    band.cxMinChild = band.cx = CX_BRAND_BAND;
    band.cyMinChild = _cxBrand;
    band.wID = BAND_BRAND;
    SendMessage(_hwndRebar, RB_INSERTBANDW, (WPARAM)-1, (LPARAM)&band);
}

void CFolderWindow::_LoadBrand(int cx)
{
    HMODULE hmod = Win98Browseui();
    if (!hmod || cx == _cxBrand)
        return;
    int id = cx >= 38 ? WIN98_LOGO_38 : cx >= 26 ? WIN98_LOGO_26 : WIN98_LOGO_22;
    HBITMAP hbm = (HBITMAP)LoadImageW(hmod, MAKEINTRESOURCEW(id), IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
    BITMAP bm;
    if (!hbm || !GetObject(hbm, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight < bm.bmWidth)
    {
        if (hbm)
            DeleteObject(hbm);
        return;
    }
    if (_hbmBrand)
        DeleteObject(_hbmBrand);
    _hbmBrand = hbm;
    _cxBrand = bm.bmWidth;
    _cBrandFrames = bm.bmHeight / _cxBrand;
    _iBrandFrame = 0;

    int index = _hwndRebar ? (int)SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_BRAND, 0) : -1;
    if (index >= 0)
    {
        REBARBANDINFOW band = { sizeof(band) };
        band.fMask = RBBIM_CHILDSIZE | RBBIM_SIZE;
        band.cxMinChild = band.cx = CX_BRAND_BAND;
        band.cyMinChild = _cxBrand;
        SendMessage(_hwndRebar, RB_SETBANDINFOW, index, (LPARAM)&band);
    }
    if (_hwndBrand)
        InvalidateRect(_hwndBrand, NULL, TRUE);
}

LRESULT CALLBACK CFolderWindow::s_BrandProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CFolderWindow* pfw = reinterpret_cast<CFolderWindow*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    // the logo the band's height takes, as in Windows 98: 38 pixels high or more
    // the large one, 26 the middle one, else the small one
    if (uMsg == WM_SIZE && pfw)
    {
        int cy = HIWORD(lParam);
        pfw->_LoadBrand(cy >= 38 ? 38 : cy >= 26 ? 26 : 22);
    }
    if (uMsg == WM_PAINT && pfw && pfw->_hbmBrand)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HDC hdcMem = CreateCompatibleDC(hdc);
        HGDIOBJ old = SelectObject(hdcMem, pfw->_hbmBrand);
        // the band around the logo in the logo's own background
        HBRUSH hbr = CreateSolidBrush(GetPixel(hdcMem, 0, 0));
        FillRect(hdc, &rc, hbr);
        DeleteObject(hbr);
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
    band.fStyle = RBBS_BREAK | RBBS_GRIPPERALWAYS;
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


// Windows 98's own menus, from the user's BROWSELC.DLL, read as data.
static HMODULE Win98Browselc()
{
    static HMODULE s_hmod;
    static BOOL s_fLooked;
    if (!s_fLooked)
    {
        s_fLooked = TRUE;
        WCHAR path[MAX_PATH];
        if (Win98File(L"BROWSELC.DLL", path))
            s_hmod = LoadLibraryExW(path, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    }
    return s_hmod;
}

// No separator first, last, or after another, in a menu and its submenus.
static void TidySeparators(HMENU hmenu)
{
    BOOL fLastSep = TRUE;
    for (int i = 0; i < GetMenuItemCount(hmenu); )
    {
        MENUITEMINFOW mii = { sizeof(mii) };
        mii.fMask = MIIM_FTYPE | MIIM_SUBMENU;
        GetMenuItemInfoW(hmenu, i, TRUE, &mii);
        if (mii.hSubMenu)
            TidySeparators(mii.hSubMenu);
        BOOL fSep = (mii.fType & MFT_SEPARATOR) != 0;
        if (fSep && fLastSep)
        {
            DeleteMenu(hmenu, i, MF_BYPOSITION);
            continue;
        }
        fLastSep = fSep;
        i++;
    }
    int count = GetMenuItemCount(hmenu);
    if (count > 0 && fLastSep)
        DeleteMenu(hmenu, count - 1, MF_BYPOSITION);
}

static void DeleteEvery(HMENU hmenu, UINT id)
{
    while (DeleteMenu(hmenu, id, MF_BYCOMMAND))
        ;
}

// Windows 98's folder-window menu: File, Edit, View, Go, Favorites, Tools,
// Help, with Windows 98's words and command numbers. Gone from it are what
// Windows no longer has (Work Offline, Java Console, the home page, Channel
// Guide, Outlook's and NetMeeting's items) and what this window has no part
// for; separators held for those go with them.
static BOOL AddWin98Menus(HMENU hmenu)
{
    HMODULE hmod = Win98Browselc();
    HMENU hmenu98 = hmod ? LoadMenuW(hmod, MAKEINTRESOURCEW(WIN98_MENU_FRAME)) : NULL;
    if (!hmenu98)
        return FALSE;

    static const UINT gone[] =
    {
        0xA026,                                     // Work Offline
        0xA21C,                                     // Java Console
        0xA125, 0xA128, 0xA126,                     // Home Page, Channel Guide, Search the Web
        0xA12A, 0xA12B,                             // Mail, News
        0xA341, 0xA342, 0xA343, 0xA344, 0xA345, 0xA346,   // Outlook's and NetMeeting's
        0xA23A,                                     // a third party's Explorer bar
    };
    for (UINT id : gone)
        DeleteEvery(hmenu98, id);

    // View > Toolbars: Windows 98's own items for the bars this window has
    HMENU hmenuToolbars98 = LoadMenuW(hmod, MAKEINTRESOURCEW(WIN98_MENU_TOOLBARS));
    HMENU hmenuToolbarItems = hmenuToolbars98 ? GetSubMenu(hmenuToolbars98, 0) : NULL;
    if (hmenuToolbarItems)
    {
        for (int i = GetMenuItemCount(hmenuToolbarItems) - 1; i >= 0; i--)
        {
            UINT id = GetMenuItemID(hmenuToolbarItems, i);
            if (id != IDM_FW_TOOLBAR && id != IDM_FW_ADDRESSBAR && id != IDM_FW_TEXTLABELS && id != 0xA208)
                DeleteMenu(hmenuToolbarItems, i, MF_BYPOSITION);
        }
        RemoveMenu(hmenuToolbars98, 0, MF_BYPOSITION);
        MENUITEMINFOW mii = { sizeof(mii) };
        mii.fMask = MIIM_SUBMENU;
        HMENU hmenuOld = NULL;
        if (GetMenuItemInfoW(hmenu98, IDM_FW_TOOLBARS, FALSE, &mii))
            hmenuOld = mii.hSubMenu;
        mii.hSubMenu = hmenuToolbarItems;
        if (SetMenuItemInfoW(hmenu98, IDM_FW_TOOLBARS, FALSE, &mii) && hmenuOld)
            DestroyMenu(hmenuOld);
    }
    if (hmenuToolbars98)
        DestroyMenu(hmenuToolbars98);

    // Tools > Find: Windows 98 lists its Find extensions there; here, the
    // Search bar's Files or Folders
    MENUITEMINFOW miiFind = { sizeof(miiFind) };
    miiFind.fMask = MIIM_SUBMENU;
    if (GetMenuItemInfoW(hmenu98, FCIDM_MENU_FIND, FALSE, &miiFind) && miiFind.hSubMenu)
    {
        while (GetMenuItemCount(miiFind.hSubMenu) > 0)
            DeleteMenu(miiFind.hSubMenu, 0, MF_BYPOSITION);
        AppendMenuW(miiFind.hSubMenu, MF_STRING, IDM_FW_BAR_SEARCH, L"&Files or Folders...");
    }

    // View > Go To carries Go's ID; only the Go menu itself should answer to it
    MENUITEMINFOW miiView = { sizeof(miiView) };
    miiView.fMask = MIIM_SUBMENU;
    if (GetMenuItemInfoW(hmenu98, 2, TRUE, &miiView) && miiView.hSubMenu)
    {
        for (int i = 0; i < GetMenuItemCount(miiView.hSubMenu); i++)
        {
            MENUITEMINFOW mii = { sizeof(mii) };
            mii.fMask = MIIM_ID | MIIM_SUBMENU;
            if (GetMenuItemInfoW(miiView.hSubMenu, i, TRUE, &mii) && mii.hSubMenu && mii.wID == FCIDM_MENU_EXPLORE)
            {
                mii.fMask = MIIM_ID;
                mii.wID = 0;
                SetMenuItemInfoW(miiView.hSubMenu, i, TRUE, &mii);
            }
        }
    }

    // Windows 98 puts the system's name in About; this is Windows
    ModifyMenuW(hmenu98, IDM_FW_ABOUT, MF_BYCOMMAND | MF_STRING, IDM_FW_ABOUT, L"&About Windows");

    // the menus themselves, moved across
    while (GetMenuItemCount(hmenu98) > 0)
    {
        WCHAR szText[64] = L"";
        MENUITEMINFOW mii = { sizeof(mii) };
        mii.fMask = MIIM_ID | MIIM_SUBMENU | MIIM_STRING;
        mii.dwTypeData = szText;
        mii.cch = ARRAYSIZE(szText);
        GetMenuItemInfoW(hmenu98, 0, TRUE, &mii);
        RemoveMenu(hmenu98, 0, MF_BYPOSITION);
        if (mii.hSubMenu)
            TidySeparators(mii.hSubMenu);
        mii.fMask = MIIM_ID | MIIM_SUBMENU | MIIM_STRING;
        mii.dwTypeData = szText;
        InsertMenuItemW(hmenu, GetMenuItemCount(hmenu), TRUE, &mii);
    }
    DestroyMenu(hmenu98);
    return TRUE;
}

// The frame's menus: Windows 98's own when its files are there, else the
// same menus written here. The view adds its commands by their FCIDM_MENU_ IDs.
void CFolderWindow::_AddMenus(HMENU hmenu)
{
    if (AddWin98Menus(hmenu))
        return;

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

// Windows' "Start Navigation" sound (Control Panel > Sound: Windows Explorer),
// from where Windows keeps it; nothing when the user has none set.
static void PlayNavigationSound()
{
    WCHAR szFile[MAX_PATH];
    DWORD cb = sizeof(szFile);
    if (RegGetValueW(HKEY_CURRENT_USER, L"AppEvents\\Schemes\\Apps\\Explorer\\Navigating\\.Current", NULL,
            RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, NULL, szFile, &cb) == ERROR_SUCCESS && szFile[0])
        PlaySoundW(szFile, NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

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

    // the new folder keeps the view the last one had; column headings only in
    // Details, as in Windows 98 (Windows' own flag for it)
    FOLDERSETTINGS fs = { FVM_ICON, FWF_NOHEADERINALLVIEWS };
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

    // the view may take its folder's saved flags over ours: the headings rule again
    IFolderView2* pfv2;
    if (SUCCEEDED(psv->QueryInterface(IID_PPV_ARGS(&pfv2))))
    {
        pfv2->SetCurrentFolderFlags(FWF_NOHEADERINALLVIEWS, FWF_NOHEADERINALLVIEWS);
        pfv2->Release();
    }

    ClientEdge(hwndView);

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
    PlayNavigationSound();
    _ReportNavigate();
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

void CFolderWindow::_NavigateKnown(REFKNOWNFOLDERID kfid)
{
    PIDLIST_ABSOLUTE pidl;
    if (SUCCEEDED(SHGetKnownFolderIDList(kfid, 0, NULL, &pidl)))
    {
        _Navigate(pidl, NAV_NEW);
        ILFree(pidl);
    }
}

// Favorites > Add to Favorites: a shortcut to this folder in the user's
// Favorites folder, named as the folder, as Windows 98 makes it.
void CFolderWindow::_AddFavorite()
{
    PWSTR pszFavorites = NULL, pszName = NULL;
    if (_pidl && SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Favorites, KF_FLAG_CREATE, NULL, &pszFavorites)) &&
        SUCCEEDED(SHGetNameFromIDList(_pidl, SIGDN_NORMALDISPLAY, &pszName)))
    {
        WCHAR szName[MAX_PATH];
        StringCchCopyW(szName, ARRAYSIZE(szName), pszName);
        PathCleanupSpec(pszFavorites, szName);
        WCHAR szLink[MAX_PATH];
        if (PathCombineW(szLink, pszFavorites, szName) && SUCCEEDED(StringCchCatW(szLink, ARRAYSIZE(szLink), L".lnk")))
        {
            IShellLinkW* psl;
            if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&psl))))
            {
                IPersistFile* ppf;
                if (SUCCEEDED(psl->SetIDList(_pidl)) && SUCCEEDED(psl->QueryInterface(IID_PPV_ARGS(&ppf))))
                {
                    if (SUCCEEDED(ppf->Save(szLink, TRUE)))
                        SHChangeNotify(SHCNE_CREATE, SHCNF_PATHW, szLink, NULL);
                    ppf->Release();
                }
                psl->Release();
            }
        }
    }
    CoTaskMemFree(pszName);
    CoTaskMemFree(pszFavorites);
}

// The Favorites menu below Add and Organize: what is in the Favorites folder.
void CFolderWindow::_FillFavorites(HMENU hmenu)
{
    for (PIDLIST_ABSOLUTE pidl : _favorites)
        ILFree(pidl);
    _favorites.clear();
    while (GetMenuItemCount(hmenu) > 2)
        DeleteMenu(hmenu, 2, MF_BYPOSITION);
    AppendMenuW(hmenu, MF_SEPARATOR, 0, NULL);

    PIDLIST_ABSOLUTE pidlFavorites;
    if (SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_Favorites, 0, NULL, &pidlFavorites)))
    {
        IShellFolder* psf;
        if (SUCCEEDED(SHBindToObject(NULL, pidlFavorites, NULL, IID_PPV_ARGS(&psf))))
        {
            IEnumIDList* penum;
            if (psf->EnumObjects(_hwnd, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS, &penum) == S_OK)
            {
                PITEMID_CHILD pidlChild;
                while (penum->Next(1, &pidlChild, NULL) == S_OK && _favorites.size() <= IDM_FAV_LAST - IDM_FAV_FIRST)
                {
                    STRRET str;
                    WCHAR szName[MAX_PATH];
                    if (SUCCEEDED(psf->GetDisplayNameOf(pidlChild, SHGDN_NORMAL, &str)) &&
                        SUCCEEDED(StrRetToBufW(&str, pidlChild, szName, ARRAYSIZE(szName))))
                    {
                        PIDLIST_ABSOLUTE pidlItem = ILCombine(pidlFavorites, pidlChild);
                        if (pidlItem)
                        {
                            AppendMenuW(hmenu, MF_STRING, IDM_FAV_FIRST + _favorites.size(), szName);
                            _favorites.push_back(pidlItem);
                        }
                    }
                    ILFree(pidlChild);
                }
                penum->Release();
            }
            psf->Release();
        }
        ILFree(pidlFavorites);
    }
    if (_favorites.empty())
        AppendMenuW(hmenu, MF_STRING | MF_GRAYED, IDM_FW_FAVEMPTY, L"(Empty)");
}

// A favorite chosen: a folder, or a shortcut to one, opens here; anything
// else opens as Windows opens it.
void CFolderWindow::_OpenFavorite(UINT index)
{
    if (index >= _favorites.size())
        return;
    PCIDLIST_ABSOLUTE pidl = _favorites[index];
    PIDLIST_ABSOLUTE pidlTarget = NULL;
    IShellLinkW* psl;
    if (SUCCEEDED(SHGetUIObjectFromFullPIDL(pidl, _hwnd, IID_PPV_ARGS(&psl))))
    {
        psl->GetIDList(&pidlTarget);
        psl->Release();
    }
    PCIDLIST_ABSOLUTE pidlOpen = pidlTarget ? pidlTarget : pidl;
    SFGAOF attributes = SFGAO_FOLDER;
    IShellItem* psi;
    BOOL fFolder = FALSE;
    if (SUCCEEDED(SHCreateItemFromIDList(pidlOpen, IID_PPV_ARGS(&psi))))
    {
        fFolder = psi->GetAttributes(SFGAO_FOLDER, &attributes) == S_OK && (attributes & SFGAO_FOLDER);
        psi->Release();
    }
    if (fFolder)
    {
        _Navigate(pidlOpen, NAV_NEW);
    }
    else
    {
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.fMask = SEE_MASK_IDLIST;
        sei.hwnd = _hwnd;
        sei.lpIDList = const_cast<LPITEMIDLIST>(static_cast<LPCITEMIDLIST>(pidl));
        sei.nShow = SW_SHOWNORMAL;
        ShellExecuteExW(&sei);
    }
    ILFree(pidlTarget);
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
    // while a menu of the menu band is open, it has the keyboard
    if (_pmbBar && _pmbBar->IsMenuMessage(pmsg) == S_OK)
    {
        LRESULT lres;
        HRESULT hrTranslate = _pmbBar->TranslateMenuMessage(pmsg, &lres);
        if (pmsg->message != WM_MOUSEMOVE && pmsg->message != WM_TIMER && pmsg->message != WM_PAINT &&
            pmsg->message != WM_NCMOUSEMOVE)
            DbgTrace(L"menu band: menu message %04X to %p -> %08X", pmsg->message, pmsg->hwnd, hrTranslate);
        if (hrTranslate == S_OK)
            return TRUE;
    }
    // Alt+letter, Alt and F10: the menu band's, as in Windows' own folder windows
    if (_pdbBar && (pmsg->message == WM_SYSCHAR || (pmsg->message == WM_SYSKEYUP && pmsg->wParam == VK_MENU) ||
        (pmsg->message == WM_SYSKEYDOWN && pmsg->wParam == VK_F10)))
    {
        IInputObject* pio;
        if (SUCCEEDED(_pdbBar->QueryInterface(IID_PPV_ARGS(&pio))))
        {
            HRESULT hr = pio->TranslateAcceleratorIO(pmsg);
            if (hr != S_OK && pmsg->message != WM_SYSCHAR)
                hr = pio->UIActivateIO(TRUE, pmsg);
            pio->Release();
            if (hr == S_OK)
                return TRUE;
        }
    }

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
        ClientEdge(_hwndTree);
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
    case IDM_FW_REFRESH:    if (_psv) _psv->Refresh(); return;
    case IDM_FW_MYCOMPUTER: _NavigateKnown(FOLDERID_ComputerFolder); return;
    case IDM_FW_ADDFAV:     _AddFavorite(); return;
    case IDM_FW_ORGANIZEFAV: _NavigateKnown(FOLDERID_Favorites); return;
    case IDM_FW_FAVEMPTY:   return;
    case IDM_FW_MAPDRIVE:   WNetConnectionDialog(_hwnd, RESOURCETYPE_DISK); return;
    case IDM_FW_DISCONNECT: WNetDisconnectDialog(_hwnd, RESOURCETYPE_DISK); return;
    // Windows' own Folder Options, Internet Options and Sync Center
    case IDM_FW_FOLDEROPTIONS:
        ShellExecuteW(_hwnd, NULL, L"rundll32.exe", L"shell32.dll,Options_RunDLL 0", NULL, SW_SHOWNORMAL);
        return;
    case IDM_FW_INETOPTIONS:
        ShellExecuteW(_hwnd, NULL, L"rundll32.exe", L"shell32.dll,Control_RunDLL inetcpl.cpl", NULL, SW_SHOWNORMAL);
        return;
    case IDM_FW_SYNCHRONIZE:
        ShellExecuteW(_hwnd, NULL, L"mobsync.exe", NULL, NULL, SW_SHOWNORMAL);
        return;
    case IDM_FW_BAR_SEARCH:    _ShowBar(BAR_SEARCH); return;
    case IDM_FW_BAR_FAVORITES: _ShowBar(BAR_FAVORITES); return;
    case IDM_FW_BAR_HISTORY:   _ShowBar(BAR_HISTORY); return;
    case IDM_FW_BAR_FOLDERS:   _ShowBar(BAR_FOLDERS); return;
    case IDM_FW_BAR_CLOSE:     _ShowBar(BAR_NONE); _Layout(); return;
    case IDM_FW_SEARCH_NOW:    _Search(); return;
    case IDC_SEARCHEDIT:       return;   // its own notices
    }

    if (id >= IDM_FAV_FIRST && id <= IDM_FAV_LAST)
    {
        _OpenFavorite(id - IDM_FAV_FIRST);
        return;
    }

    // the view's own commands, from its merged menus
    if (id <= FCIDM_SHVIEWLAST && _hwndView)
        SendMessage(_hwndView, WM_COMMAND, wParam, lParam);
}

void CFolderWindow::_OnInitMenuPopup(HMENU hmenu)
{
    MENUITEMINFOW mii = { sizeof(mii) };
    mii.fMask = MIIM_SUBMENU;
    if (_hmenuBar && GetMenuItemInfoW(_hmenuBar, FCIDM_MENU_FAVORITES, FALSE, &mii) && mii.hSubMenu == hmenu)
        _FillFavorites(hmenu);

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
    // what Windows' menus do while the menu band opens one
    switch (uMsg)
    {
    case WM_ENTERMENULOOP:
    case WM_EXITMENULOOP:
    case WM_INITMENUPOPUP:
    case WM_UNINITMENUPOPUP:
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        DbgTrace(L"menu band: frame got %04X %Ix %Ix (focus %p, foreground %p, capture %p)", uMsg, wParam, lParam,
            GetFocus(), GetForegroundWindow(), GetCapture());
        break;
    case WM_MENUSELECT:
        if (HIWORD(wParam) == 0xFFFF && !lParam)
            DbgTrace(L"menu band: frame got menu closed");
        break;
    }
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
    {
        LRESULT lres;
        if (lParam && _MenuBandEvent((HWND)lParam, uMsg, wParam, lParam, &lres))
            return lres;
    }
        if (lParam && (HWND)lParam == _hwndAddress)
            return 0;   // the address bar's own notices
        _OnCommand(LOWORD(wParam), wParam, lParam);
        return 0;

    case WM_NOTIFY:
    {
        NMHDR* pnm = reinterpret_cast<NMHDR*>(lParam);
        LRESULT lres;
        if (_MenuBandEvent(pnm->hwndFrom, uMsg, wParam, lParam, &lres))
            return lres;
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

    case WM_TIMER:
        if (wParam == TIMER_BRAND)
        {
            _AnimateBrand(FALSE);
            return 0;
        }
        break;

    case WM_MENUSELECT:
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

    case WM_ACTIVATE:
        if (_psw)
            _psw->OnActivate(_lSWCookie, LOWORD(wParam) != WA_INACTIVE ? VARIANT_TRUE : VARIANT_FALSE);
        break;

    case WM_DESTROY:
        _RevokeWindow();
        _SavePlacement();
        _CloseBar();
        if (_hfontMarlett)
            DeleteObject(_hfontMarlett);
        _hfontMarlett = NULL;
        if (_pdbBar)
        {
            _pdbBar->CloseDW(0);
            _pdbBar->Release();
            _pdbBar = NULL;
        }
        if (_pmbBar)
            _pmbBar->Release();
        _pmbBar = NULL;
        if (_pwehBar)
            _pwehBar->Release();
        _pwehBar = NULL;
        if (_psmBar)
        {
            IUnknown_SetSite(_psmBar, NULL);
            _psmBar->Release();
            _psmBar = NULL;
        }
        _hwndMenuBar = NULL;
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
    int before = GetMenuItemCount(hmenuShared);
    _AddMenus(hmenuShared);
    if (lpMenuWidths)
    {
        int added = GetMenuItemCount(hmenuShared) - before;
        lpMenuWidths->width[0] = 2;             // File, Edit
        lpMenuWidths->width[2] = added - 3;     // View, Go, and Favorites and Tools when there
        lpMenuWidths->width[4] = 1;             // Help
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
    static const UINT ids[] = { FCIDM_MENU_FILE, FCIDM_MENU_EDIT, FCIDM_MENU_VIEW, FCIDM_MENU_EXPLORE,
        FCIDM_MENU_FAVORITES, FCIDM_MENU_TOOLS, FCIDM_MENU_HELP };
    // the menus on the bar itself, not submenus sharing an ID (View > Go To)
    for (int i = GetMenuItemCount(hmenuShared) - 1; i >= 0; i--)
    {
        UINT id = GetMenuItemID(hmenuShared, i);
        MENUITEMINFOW mii = { sizeof(mii) };
        mii.fMask = MIIM_ID;
        if (GetMenuItemInfoW(hmenuShared, i, TRUE, &mii))
            id = mii.wID;
        for (UINT idOurs : ids)
            if (id == idOurs)
                DeleteMenu(hmenuShared, i, MF_BYPOSITION);
    }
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

// *** the shell's list of open windows (ShellWindows) ***
//
// Windows' shell keeps a list of its folder windows: the launcher looks there
// before opening a folder (an open one comes to the front instead), and
// programs find windows through it (Shell.Application's Windows(), "Show in
// folder"). Each window is in the list with an object programs can drive, the
// browser's automation object (IWebBrowser2), and tells the list where it is.

class CFolderAuto : public IWebBrowser2, public IServiceProvider
{
public:
    CFolderAuto(CFolderWindow* pfw) : _cRef(1), _pfw(pfw) {}

    // The window is closing: nothing is left to drive.
    void Detach() { _pfw = NULL; }

    // *** IUnknown ***
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv)
    {
        static const QITAB qit[] =
        {
            QITABENTMULTI(CFolderAuto, IDispatch, IWebBrowser2),
            QITABENTMULTI(CFolderAuto, IWebBrowser, IWebBrowser2),
            QITABENTMULTI(CFolderAuto, IWebBrowserApp, IWebBrowser2),
            QITABENT(CFolderAuto, IWebBrowser2),
            QITABENT(CFolderAuto, IServiceProvider),
            { 0 },
        };
        return QISearch(this, qit, riid, ppv);
    }
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&_cRef); }
    STDMETHODIMP_(ULONG) Release()
    {
        LONG cRef = InterlockedDecrement(&_cRef);
        if (!cRef)
            delete this;
        return cRef;
    }

    // *** IServiceProvider: the frame's services (its IShellBrowser and view) ***
    STDMETHODIMP QueryService(REFGUID guidService, REFIID riid, void** ppv)
    {
        *ppv = NULL;
        return _pfw ? _pfw->QueryService(guidService, riid, ppv) : E_FAIL;
    }

    // *** IDispatch, from Windows' own type library for IWebBrowser2 ***
    STDMETHODIMP GetTypeInfoCount(UINT* pctinfo) { *pctinfo = 1; return S_OK; }
    STDMETHODIMP GetTypeInfo(UINT itinfo, LCID, ITypeInfo** ppti)
    {
        *ppti = NULL;
        if (itinfo)
            return DISP_E_BADINDEX;
        HRESULT hr = _TypeInfo(ppti);
        return hr;
    }
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR* rgszNames, UINT cNames, LCID, DISPID* rgdispid)
    {
        ITypeInfo* pti;
        HRESULT hr = _TypeInfo(&pti);
        if (SUCCEEDED(hr))
        {
            hr = pti->GetIDsOfNames(rgszNames, cNames, rgdispid);
            pti->Release();
        }
        return hr;
    }
    STDMETHODIMP Invoke(DISPID dispid, REFIID, LCID, WORD wFlags, DISPPARAMS* pdp, VARIANT* pvarResult,
        EXCEPINFO* pei, UINT* puArgErr)
    {
        ITypeInfo* pti;
        HRESULT hr = _TypeInfo(&pti);
        if (SUCCEEDED(hr))
        {
            hr = pti->Invoke(static_cast<IWebBrowser2*>(this), dispid, wFlags, pdp, pvarResult, pei, puArgErr);
            pti->Release();
        }
        return hr;
    }

    // *** IWebBrowser ***
    STDMETHODIMP GoBack() { return _Command(IDM_FW_BACK); }
    STDMETHODIMP GoForward() { return _Command(IDM_FW_FORWARD); }
    STDMETHODIMP GoHome() { return E_NOTIMPL; }
    STDMETHODIMP GoSearch() { return _Command(IDM_FW_BAR_SEARCH); }
    STDMETHODIMP Navigate(BSTR URL, VARIANT*, VARIANT*, VARIANT*, VARIANT*)
    {
        VARIANT var;
        var.vt = VT_BSTR;
        var.bstrVal = URL;
        return Navigate2(&var, NULL, NULL, NULL, NULL);
    }
    STDMETHODIMP Refresh() { return _Command(IDM_FW_REFRESH); }
    STDMETHODIMP Refresh2(VARIANT*) { return _Command(IDM_FW_REFRESH); }
    STDMETHODIMP Stop() { return S_OK; }
    STDMETHODIMP get_Application(IDispatch** ppDisp) { return QueryInterface(IID_PPV_ARGS(ppDisp)); }
    STDMETHODIMP get_Parent(IDispatch** ppDisp) { return QueryInterface(IID_PPV_ARGS(ppDisp)); }
    STDMETHODIMP get_Container(IDispatch** ppDisp) { *ppDisp = NULL; return S_OK; }
    // the folder's own object (Shell.FolderView): its items, its selection
    STDMETHODIMP get_Document(IDispatch** ppDisp)
    {
        *ppDisp = NULL;
        if (!_pfw || !_pfw->_psv)
            return E_FAIL;
        return _pfw->_psv->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(ppDisp));
    }
    STDMETHODIMP get_TopLevelContainer(VARIANT_BOOL* pBool) { *pBool = VARIANT_TRUE; return S_OK; }
    STDMETHODIMP get_Type(BSTR* Type) { return _String(L"File Folder", Type); }
    STDMETHODIMP get_Left(long* pl) { return _Rect(pl, 0); }
    STDMETHODIMP put_Left(long Left) { return _Move(0, Left); }
    STDMETHODIMP get_Top(long* pl) { return _Rect(pl, 1); }
    STDMETHODIMP put_Top(long Top) { return _Move(1, Top); }
    STDMETHODIMP get_Width(long* pl) { return _Rect(pl, 2); }
    STDMETHODIMP put_Width(long Width) { return _Move(2, Width); }
    STDMETHODIMP get_Height(long* pl) { return _Rect(pl, 3); }
    STDMETHODIMP put_Height(long Height) { return _Move(3, Height); }
    STDMETHODIMP get_LocationName(BSTR* LocationName) { return _Name(SIGDN_NORMALDISPLAY, LocationName); }
    STDMETHODIMP get_LocationURL(BSTR* LocationURL)
    {
        // Windows gives a file: URL for a folder on disk, and nothing for the others
        HRESULT hr = _Name(SIGDN_URL, LocationURL);
        if (FAILED(hr))
            hr = _String(L"", LocationURL);
        return hr;
    }
    STDMETHODIMP get_Busy(VARIANT_BOOL* pBool) { *pBool = VARIANT_FALSE; return S_OK; }

    // *** IWebBrowserApp ***
    STDMETHODIMP Quit()
    {
        if (_pfw && _pfw->_hwnd)
            PostMessage(_pfw->_hwnd, WM_CLOSE, 0, 0);
        return S_OK;
    }
    STDMETHODIMP ClientToWindow(int*, int*) { return E_NOTIMPL; }
    STDMETHODIMP PutProperty(BSTR, VARIANT) { return E_NOTIMPL; }
    STDMETHODIMP GetProperty(BSTR, VARIANT* pvtValue) { VariantInit(pvtValue); return S_OK; }
    STDMETHODIMP get_Name(BSTR* Name) { return _String(L"Windows Explorer", Name); }
    STDMETHODIMP get_HWND(SHANDLE_PTR* pHWND)
    {
        *pHWND = _pfw ? reinterpret_cast<SHANDLE_PTR>(_pfw->_hwnd) : 0;
        return _pfw ? S_OK : E_FAIL;
    }
    STDMETHODIMP get_FullName(BSTR* FullName)
    {
        WCHAR sz[MAX_PATH];
        GetModuleFileNameW(NULL, sz, ARRAYSIZE(sz));
        return _String(sz, FullName);
    }
    STDMETHODIMP get_Path(BSTR* Path)
    {
        WCHAR sz[MAX_PATH];
        GetModuleFileNameW(NULL, sz, ARRAYSIZE(sz));
        PathRemoveFileSpecW(sz);
        PathAddBackslashW(sz);
        return _String(sz, Path);
    }
    STDMETHODIMP get_Visible(VARIANT_BOOL* pBool)
    {
        *pBool = (_pfw && IsWindowVisible(_pfw->_hwnd)) ? VARIANT_TRUE : VARIANT_FALSE;
        return S_OK;
    }
    STDMETHODIMP put_Visible(VARIANT_BOOL Value)
    {
        if (!_pfw)
            return E_FAIL;
        ShowWindow(_pfw->_hwnd, Value ? SW_SHOW : SW_HIDE);
        if (Value)
            SetForegroundWindow(_pfw->_hwnd);
        return S_OK;
    }
    STDMETHODIMP get_StatusBar(VARIANT_BOOL* pBool)
    {
        *pBool = (_pfw && IsWindowVisible(_pfw->_hwndStatus)) ? VARIANT_TRUE : VARIANT_FALSE;
        return S_OK;
    }
    STDMETHODIMP put_StatusBar(VARIANT_BOOL) { return E_NOTIMPL; }
    STDMETHODIMP get_StatusText(BSTR* StatusText) { return _String(L"", StatusText); }
    STDMETHODIMP put_StatusText(BSTR StatusText)
    {
        return _pfw ? _pfw->SetStatusTextSB(StatusText) : E_FAIL;
    }
    STDMETHODIMP get_ToolBar(int* Value) { *Value = 1; return S_OK; }
    STDMETHODIMP put_ToolBar(int) { return E_NOTIMPL; }
    STDMETHODIMP get_MenuBar(VARIANT_BOOL* Value) { *Value = VARIANT_TRUE; return S_OK; }
    STDMETHODIMP put_MenuBar(VARIANT_BOOL) { return E_NOTIMPL; }
    STDMETHODIMP get_FullScreen(VARIANT_BOOL* pbFullScreen) { *pbFullScreen = VARIANT_FALSE; return S_OK; }
    STDMETHODIMP put_FullScreen(VARIANT_BOOL) { return E_NOTIMPL; }

    // *** IWebBrowser2 ***
    STDMETHODIMP Navigate2(VARIANT* URL, VARIANT*, VARIANT*, VARIANT*, VARIANT*)
    {
        if (!_pfw || !URL)
            return E_INVALIDARG;
        PIDLIST_ABSOLUTE pidl = NULL;
        HRESULT hr = E_INVALIDARG;
        VARIANT* pvar = (URL->vt == (VT_BYREF | VT_VARIANT)) ? URL->pvarVal : URL;
        if (pvar->vt == VT_BSTR && pvar->bstrVal)
        {
            hr = SHParseDisplayName(pvar->bstrVal, NULL, &pidl, 0, NULL);
        }
        else if (pvar->vt == (VT_ARRAY | VT_UI1) && pvar->parray)
        {
            // an ID list, as the shell passes one
            void* pv;
            if (SUCCEEDED(SafeArrayAccessData(pvar->parray, &pv)))
            {
                ULONG cb = pvar->parray->rgsabound[0].cElements;
                if (cb >= sizeof(USHORT))
                {
                    pidl = static_cast<PIDLIST_ABSOLUTE>(CoTaskMemAlloc(cb));
                    if (pidl)
                    {
                        CopyMemory(pidl, pv, cb);
                        hr = S_OK;
                    }
                }
                SafeArrayUnaccessData(pvar->parray);
            }
        }
        if (SUCCEEDED(hr))
        {
            hr = _pfw->BrowseObject(pidl, SBSP_ABSOLUTE | SBSP_SAMEBROWSER);
            CoTaskMemFree(pidl);
        }
        return hr;
    }
    STDMETHODIMP QueryStatusWB(OLECMDID, OLECMDF* pcmdf) { *pcmdf = (OLECMDF)0; return S_OK; }
    STDMETHODIMP ExecWB(OLECMDID, OLECMDEXECOPT, VARIANT*, VARIANT*) { return E_NOTIMPL; }
    STDMETHODIMP ShowBrowserBar(VARIANT*, VARIANT*, VARIANT*) { return E_NOTIMPL; }
    STDMETHODIMP get_ReadyState(READYSTATE* plReadyState) { *plReadyState = READYSTATE_COMPLETE; return S_OK; }
    STDMETHODIMP get_Offline(VARIANT_BOOL* pbOffline) { *pbOffline = VARIANT_FALSE; return S_OK; }
    STDMETHODIMP put_Offline(VARIANT_BOOL) { return S_OK; }
    STDMETHODIMP get_Silent(VARIANT_BOOL* pbSilent) { *pbSilent = VARIANT_FALSE; return S_OK; }
    STDMETHODIMP put_Silent(VARIANT_BOOL) { return S_OK; }
    STDMETHODIMP get_RegisterAsBrowser(VARIANT_BOOL* pbRegister) { *pbRegister = VARIANT_TRUE; return S_OK; }
    STDMETHODIMP put_RegisterAsBrowser(VARIANT_BOOL) { return S_OK; }
    STDMETHODIMP get_RegisterAsDropTarget(VARIANT_BOOL* pbRegister) { *pbRegister = VARIANT_TRUE; return S_OK; }
    STDMETHODIMP put_RegisterAsDropTarget(VARIANT_BOOL) { return S_OK; }
    STDMETHODIMP get_TheaterMode(VARIANT_BOOL* pbRegister) { *pbRegister = VARIANT_FALSE; return S_OK; }
    STDMETHODIMP put_TheaterMode(VARIANT_BOOL) { return S_OK; }
    STDMETHODIMP get_AddressBar(VARIANT_BOOL* Value) { *Value = VARIANT_TRUE; return S_OK; }
    STDMETHODIMP put_AddressBar(VARIANT_BOOL) { return E_NOTIMPL; }
    STDMETHODIMP get_Resizable(VARIANT_BOOL* Value) { *Value = VARIANT_TRUE; return S_OK; }
    STDMETHODIMP put_Resizable(VARIANT_BOOL) { return S_OK; }

private:
    ~CFolderAuto() {}

    static HRESULT _TypeInfo(ITypeInfo** ppti)
    {
        *ppti = NULL;
        ITypeLib* ptl;
        // Windows' "Microsoft Internet Controls" type library, which describes IWebBrowser2
        static const GUID c_libidSHDocVw =
            { 0xEAB22AC0, 0x30C1, 0x11CF, { 0xA7, 0xEB, 0x00, 0x00, 0xC0, 0x5B, 0xAE, 0x0B } };
        HRESULT hr = LoadRegTypeLib(c_libidSHDocVw, 1, 1, LOCALE_USER_DEFAULT, &ptl);
        if (SUCCEEDED(hr))
        {
            hr = ptl->GetTypeInfoOfGuid(IID_IWebBrowser2, ppti);
            ptl->Release();
        }
        return hr;
    }
    HRESULT _Command(UINT id)
    {
        if (!_pfw || !_pfw->_hwnd)
            return E_FAIL;
        SendMessage(_pfw->_hwnd, WM_COMMAND, id, 0);
        return S_OK;
    }
    static HRESULT _String(PCWSTR psz, BSTR* pbstr)
    {
        *pbstr = SysAllocString(psz);
        return *pbstr ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT _Name(SIGDN sigdn, BSTR* pbstr)
    {
        *pbstr = NULL;
        if (!_pfw || !_pfw->_pidl)
            return E_FAIL;
        PWSTR psz;
        HRESULT hr = SHGetNameFromIDList(_pfw->_pidl, sigdn, &psz);
        if (SUCCEEDED(hr))
        {
            hr = _String(psz, pbstr);
            CoTaskMemFree(psz);
        }
        return hr;
    }
    HRESULT _Rect(long* pl, int which)
    {
        RECT rc = {};
        if (!_pfw || !GetWindowRect(_pfw->_hwnd, &rc))
            return E_FAIL;
        *pl = which == 0 ? rc.left : which == 1 ? rc.top : which == 2 ? rc.right - rc.left : rc.bottom - rc.top;
        return S_OK;
    }
    HRESULT _Move(int which, long value)
    {
        RECT rc;
        if (!_pfw || !GetWindowRect(_pfw->_hwnd, &rc))
            return E_FAIL;
        int x = rc.left, y = rc.top, cx = rc.right - rc.left, cy = rc.bottom - rc.top;
        (which == 0 ? x : which == 1 ? y : which == 2 ? cx : cy) = value;
        SetWindowPos(_pfw->_hwnd, NULL, x, y, cx, cy, SWP_NOZORDER | SWP_NOACTIVATE);
        return S_OK;
    }

    LONG _cRef;
    CFolderWindow* _pfw;
};

// In the list once the window is up; Windows' shell then finds the folder open.
void CFolderWindow::_RegisterWindow()
{
    if (_psw)
        return;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, NULL, CLSCTX_ALL, IID_PPV_ARGS(&_psw))))
    {
        _psw = NULL;
        return;
    }
    _pauto = new (std::nothrow) CFolderAuto(this);
    HRESULT hr = _pauto ? _psw->Register(static_cast<IWebBrowser2*>(_pauto), HandleToLong(_hwnd), SWC_EXPLORER,
        &_lSWCookie) : E_OUTOFMEMORY;
    DbgTrace(L"shell windows: registered %p -> %08X cookie %ld", _hwnd, hr, _lSWCookie);
    if (FAILED(hr))
    {
        if (_pauto)
        {
            _pauto->Detach();
            _pauto->Release();
        }
        _pauto = NULL;
        _psw->Release();
        _psw = NULL;
        return;
    }
    _psw->OnCreated(_lSWCookie, static_cast<IWebBrowser2*>(_pauto));
    _ReportNavigate();
}

// Where the window is now, by ID list, as Windows' own windows tell it.
void CFolderWindow::_ReportNavigate()
{
    if (!_psw || !_pidl)
        return;
    VARIANT var;
    if (SUCCEEDED(InitVariantFromBuffer(_pidl, ILGetSize(_pidl), &var)))
    {
        _psw->OnNavigate(_lSWCookie, &var);
        VariantClear(&var);
    }
}

void CFolderWindow::_RevokeWindow()
{
    if (_psw)
    {
        _psw->Revoke(_lSWCookie);
        _psw->Release();
        _psw = NULL;
    }
    if (_pauto)
    {
        _pauto->Detach();
        _pauto->Release();
        _pauto = NULL;
    }
}

// *** the folder-window host: how every folder that opens reaches these windows ***
//
// Whatever opens a folder in Windows - a double-click, a program's "Show in
// folder", "explorer C:\", a zip, Control Panel - ends in ExplorerFrame.dll's
// launcher. It looks for the folder among the open windows (ShellWindows) and
// otherwise creates the folder-window host, by class, in the shell's process:
// IExplorerHost::ShowWindow. Windows' explorer.exe registers that class as it
// starts its desktop; ExplorerEx's shell starts the desktop in its place, so it
// registers the class itself and the folders open here. The interfaces are
// ExplorerFrame.dll's, read from its public symbols.

// What the launcher asks for (LAUNCHEXPLORERFLAGS)
#define LEF_EXPLORE         0x00000008      // with the Folders bar

// Waited on by a caller that wants the new window's browser object (the
// ShellBrowserWindow class); the host reports how the opening went.
struct IBrowserThreadHandshake : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetEventName(PWSTR* ppszName) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetStream(IStream** ppstm) = 0;
    virtual HRESULT STDMETHODCALLTYPE PutResult(HRESULT hr) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResult() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetInternalEvent() = 0;
};

MIDL_INTERFACE("ff9ce68e-060d-4120-81f9-f3061c703225")
IExplorerHost : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE ShowWindow(PCIDLIST_ABSOLUTE pidl, DWORD flags, POINT pt, int nShow,
        HWND hwnd, IUnknown* punk, IBrowserThreadHandshake* phs) = 0;
    virtual HRESULT STDMETHODCALLTYPE ShowWindowAtRect(PCIDLIST_ABSOLUTE pidl, DWORD flags, const RECT* prc,
        int nShow) = 0;
};

// The hosts Windows asks for: the shell's own, the one for "launch folder
// windows in a separate process", Control Panel's, and the one a program
// outside the shell asks for.
static const CLSID c_rgclsidExplorerHosts[] =
{
    { 0x682159d9, 0xc321, 0x47ca, { 0xb3, 0xf1, 0x30, 0xe3, 0x6b, 0x2e, 0xc8, 0xb9 } },    // DesktopExplorerHost
    { 0xceff45ee, 0xc862, 0x41de, { 0xae, 0xe2, 0xa0, 0x22, 0xc8, 0x1e, 0xda, 0x92 } },    // SeparateSingleProcessExplorerHost
    { 0x5bd95610, 0x9434, 0x43c2, { 0x88, 0x6c, 0x57, 0x85, 0x2c, 0xc8, 0xa1, 0x20 } },    // Control Panel's
    // the host a further explorer.exe and "Show in folder" ask for; Windows
    // serves it from a new explorer.exe each time (/factory)
    { 0x75dff2b7, 0x6936, 0x4c06, { 0xa8, 0xbb, 0x67, 0x6a, 0x7b, 0x00, 0xb2, 0x4b } },
};

// One object, for the life of the shell: the class object and the host both.
class CExplorerHost : public IClassFactory, public IExplorerHost
{
public:
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv)
    {
        static const QITAB qit[] =
        {
            QITABENT(CExplorerHost, IClassFactory),
            QITABENT(CExplorerHost, IExplorerHost),
            { 0 },
        };
        return QISearch(this, qit, riid, ppv);
    }
    STDMETHODIMP_(ULONG) AddRef() { return 2; }
    STDMETHODIMP_(ULONG) Release() { return 1; }

    // *** IClassFactory ***
    STDMETHODIMP CreateInstance(IUnknown* punkOuter, REFIID riid, void** ppv)
    {
        *ppv = NULL;
        return punkOuter ? CLASS_E_NOAGGREGATION : QueryInterface(riid, ppv);
    }
    STDMETHODIMP LockServer(BOOL) { return S_OK; }

    // *** IExplorerHost ***
    STDMETHODIMP ShowWindow(PCIDLIST_ABSOLUTE pidl, DWORD flags, POINT, int, HWND, IUnknown*,
        IBrowserThreadHandshake* phs)
    {
        HRESULT hr = _Open(pidl, flags);
        if (phs)
        {
            // The window opens, but there is no browser object to hand over yet:
            // the caller hears so rather than waiting.
            phs->PutResult(SUCCEEDED(hr) ? E_NOTIMPL : hr);
            phs->SetInternalEvent();
        }
        return hr;
    }
    STDMETHODIMP ShowWindowAtRect(PCIDLIST_ABSOLUTE pidl, DWORD flags, const RECT*, int)
    {
        return _Open(pidl, flags);
    }

private:
    static HRESULT _Open(PCIDLIST_ABSOLUTE pidl, DWORD flags)
    {
        // no folder named: My Computer, as Windows 98's Explorer opened
        PIDLIST_ABSOLUTE pidlComputer = NULL;
        if (!pidl && SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_ComputerFolder, 0, NULL, &pidlComputer)))
            pidl = pidlComputer;
        HRESULT hr = pidl ? ExplorerExOpenFolder(pidl, (flags & LEF_EXPLORE) != 0) : E_FAIL;
        ILFree(pidlComputer);
        WCHAR sz[128];
        StringCchPrintfW(sz, ARRAYSIZE(sz), L"folder host: open (flags %08X) %08X\n", flags, hr);
        OutputDebugStringW(sz);
        return hr;
    }
};

static CExplorerHost s_explorerHost;

// On the shell's thread, which runs a message loop for as long as the shell
// does: the launcher's calls arrive there.
void ExplorerExStartFolderHost()
{
    static BOOL s_fStarted;
    if (s_fStarted)
        return;
    s_fStarted = TRUE;
    for (const CLSID& clsid : c_rgclsidExplorerHosts)
    {
        DWORD dwCookie;
        HRESULT hr = CoRegisterClassObject(clsid, static_cast<IClassFactory*>(&s_explorerHost),
            CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE, &dwCookie);
        WCHAR sz[128];
        StringCchPrintfW(sz, ARRAYSIZE(sz), L"folder host: registered {%08lX-...} %08X\n", clsid.Data1, hr);
        OutputDebugStringW(sz);
    }
}
