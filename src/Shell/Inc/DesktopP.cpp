#include "pch.h"
#include "desktopp.h"
#include "cabinet.h"
#include <shlwapi.h>
#include "Win98Folders.h"

HWND hwnd_desktop;
static WNDPROC g_prevTrayProc;
HANDLE hEvent_DesktopVisible;

static HANDLE(*fSHCreateDesktop)(IDeskTray* pdtray) ;
static BOOL(*fSHDesktopMessageLoop)(HANDLE hDesktop);

LRESULT CALLBACK NewTrayProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{

	if (uMsg == 0x56D) return 0;

	if (uMsg == WM_DISPLAYCHANGE || uMsg == WM_WINDOWPOSCHANGED)
	{
		RemoveProp(hwnd, L"TaskbarMonitor");
		SetProp(hwnd, L"TaskbarMonitor", (HANDLE)MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY));
		//send displaychanged to desktop
		if (uMsg == WM_DISPLAYCHANGE) PostMessage(hwnd_desktop, 0x44B, 0, 0);
	}
	if (uMsg == 0x574) //handledelayboot
	{
		if (lParam == 3)
			return CallWindowProc(g_prevTrayProc, hwnd, 0x5B5, wParam, lParam); //fire ShellDesktopSwitch event
		if (lParam == 1)
			SetEvent(hEvent_DesktopVisible);
		return 0;
	}

	return CallWindowProc(g_prevTrayProc, hwnd, uMsg, wParam, lParam);
}

void ShimDesktop(BOOL fWindowsDesktop)
{
	static int InitOnce = FALSE;
	if (InitOnce) return;

	hEvent_DesktopVisible = CreateEvent(NULL, TRUE, FALSE, L"ShellDesktopVisibleEvent");

	hwnd_desktop = FindWindow(L"Progman", L"Program Manager");
	HWND hwndTray = v_hwndTray;
	if (!hwnd_desktop || !hwndTray) return;
	InitOnce = TRUE;
	g_prevTrayProc = (WNDPROC)GetWindowLongPtr(hwndTray, GWLP_WNDPROC);
	SetWindowLongPtr(hwndTray, GWLP_WNDPROC, (LONG_PTR)NewTrayProc);
	//set monitor (doh!)
	SetProp(hwndTray, L"TaskbarMonitor", (HANDLE)MonitorFromWindow(hwndTray, MONITOR_DEFAULTTOPRIMARY));
	if (!fWindowsDesktop) return; // the rest are private messages of Windows' desktop
	//init desktop	
	PostMessage(hwnd_desktop, 0x45C, 1, 1); //wallpaper
	PostMessage(hwnd_desktop, 0x45E, 0, 2); //wallpaper host
	PostMessage(hwnd_desktop, 0x45C, 2, 3); //wallpaper & icons
	PostMessage(hwnd_desktop, 0x45B, 0, 0); //final init
	PostMessage(hwnd_desktop, 0x40B, 0, 0); //pins
}

// The Windows 98 desktop in ExplorerEx's ExplorerFrame.dll takes the place of
// Windows' own: it is created here, so Windows' desktop never exists.
static HANDLE(WINAPI* fCreate98Desktop)(IDeskTray* pdtray);
static BOOL(WINAPI* fDesktop98MessageLoop)(HANDLE hDesktop);
static BOOL g_f98Desktop; // the desktop there is, is ours

#define ADVANCED_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced"
// Set while our desktop starts. Should the shell stop in that time, the next one
// finds it and keeps Windows' desktop. Installing again removes it.
#define STARTING_VALUE L"Win98DesktopStarting"

static DWORD AdvancedSetting(PCWSTR name, DWORD fallback)
{
	DWORD value = fallback, size = sizeof(value);
	if (SHGetValueW(HKEY_CURRENT_USER, ADVANCED_KEY, name, NULL, &value, &size) != ERROR_SUCCESS)
		return fallback;
	return value;
}

static void Load98Desktop()
{
	if (!AdvancedSetting(L"Win98Desktop", 1) || AdvancedSetting(STARTING_VALUE, 0))
		return;
	HMODULE folders = LoadWin98Library();
	if (!folders)
		return;
	fCreate98Desktop = (decltype(fCreate98Desktop))GetProcAddress(folders, "Win98CreateDesktop");
	fDesktop98MessageLoop = (decltype(fDesktop98MessageLoop))GetProcAddress(folders, "Win98DesktopMessageLoop");
}

static void CALLBACK DesktopHasStarted(HWND, UINT, UINT_PTR id, DWORD)
{
	KillTimer(NULL, id);
	SHDeleteValueW(HKEY_CURRENT_USER, ADVANCED_KEY, STARTING_VALUE);
}

HANDLE SHCreateDesktop(IDeskTray* pdtray)
{
	HANDLE ret = NULL;
	// The loader's hook must be in place to run our desktop's message loop.
	Load98Desktop();
	if (fCreate98Desktop && fDesktop98MessageLoop)
	{
		DWORD starting = 1;
		SHSetValueW(HKEY_CURRENT_USER, ADVANCED_KEY, STARTING_VALUE, REG_DWORD, &starting, sizeof(starting));
		ret = fCreate98Desktop(pdtray);
		g_f98Desktop = ret != NULL;
		if (g_f98Desktop)
			SetTimer(NULL, 0, 30000, DesktopHasStarted);
		else
			SHDeleteValueW(HKEY_CURRENT_USER, ADVANCED_KEY, STARTING_VALUE);
	}
	if (!ret)
		ret = fSHCreateDesktop(pdtray);
	ShimDesktop(!g_f98Desktop);
	return ret;
}

BOOL CreateFromDesktop(PNEWFOLDERINFO pfi)
{
    return 0;
}

BOOL SHCreateFromDesktop(PNEWFOLDERINFO pfi)
{
    return 0;
}

BOOL SHDesktopMessageLoop(HANDLE hDesktop)
{
	
	return g_f98Desktop ? fDesktop98MessageLoop(hDesktop) : fSHDesktopMessageLoop(hDesktop);
}

BOOL SHExplorerParseCmdLine(PNEWFOLDERINFO pfi)
{
    return 0;
}

LRESULT DDEHandleMsgs(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    return LRESULT();
}

void DDEHandleTimeout(HWND hwnd)
{
}

void InitDesktopFuncs()
{
	fSHCreateDesktop = (decltype(fSHCreateDesktop))GetProcAddress(LoadLibrary(L"shell32.dll"), (LPSTR)200);
	fSHDesktopMessageLoop = (decltype(fSHDesktopMessageLoop))GetProcAddress(LoadLibrary(L"shell32.dll"), (LPSTR)201);
}
