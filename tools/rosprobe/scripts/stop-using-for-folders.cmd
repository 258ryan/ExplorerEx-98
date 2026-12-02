@echo off
rem Gives folder opening back to Windows: removes what use-for-folders.cmd and the
rem host inside ExplorerEx write for the current user.
set "VIEW=shellex\ExtShellFolderViews\{5984FFE0-28D4-11CF-AE66-08002B2E1262}"
for %%K in (Folder Directory Drive) do (
  for %%V in (open explore opennewwindow) do reg delete "HKCU\Software\Classes\%%K\shell\%%V" /f >nul 2>&1
)
reg delete "HKCU\Software\Classes\CLSID\{8E1B2C5A-3D7F-4B0E-9C41-6A2F98E0D001}" /f >nul 2>&1
reg delete "HKCU\Software\Classes\CLSID\{8E1B2C5A-3D7F-4B0E-9C41-6A2F98E0D002}" /f >nul 2>&1
reg delete "HKCU\Software\Classes\Directory\%VIEW%" /f >nul 2>&1
for %%C in (20D04FE0-3AEA-1069-A2D8-08002B30309D 21EC2020-3AEA-1069-A2DD-08002B30309D 2227A280-3AEA-1069-A2DE-08002B30309D) do (
  reg delete "HKCU\Software\Classes\CLSID\{%%C}\%VIEW%" /f >nul 2>&1
)
rem the right-click items turned off for the 98 menus
for %%G in (E2BF9676-5F8F-435C-97EB-11607A5BEDF7 F81E9010-6EA4-11CE-A7FF-00AA003CA9F6 3DAD6C5D-2167-4CAE-9914-F99E41C12CFA 596AB062-B4D2-4215-9F74-E9109B0A8153 7AD84985-87B4-4A16-BE58-8B72A5B390F7 470C0EBD-5D73-4D58-9CED-E91E22E23282 90AA3A4E-1CBA-4233-B8BB-535773D48449 09A47860-11B0-4DA5-AFA5-26D86198A780 1D27F844-3A1F-4410-85AC-14651078412D) do (
  reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Shell Extensions\Blocked" /v {%%G} /f >nul 2>&1
)
reg delete "HKCU\Software\Classes\Folder\shell\pintohome" /f >nul 2>&1
reg delete "HKCU\Software\Classes\DesktopBackground\Shell\Display" /f >nul 2>&1
reg delete "HKCU\Software\Classes\DesktopBackground\Shell\Personalize" /f >nul 2>&1
reg delete "HKCU\Software\Classes\DesktopBackground\Shell\Win98Properties" /f >nul 2>&1
rem ExplorerEx's ExplorerFrame.dll then hands every folder to Windows' own window
reg add "HKCU\Software\ExplorerEx" /v FolderWindows /t REG_DWORD /d 0 /f >nul
echo Windows opens folders again. To have the Windows 98 windows back, set
echo HKCU\Software\ExplorerEx FolderWindows to 1 or delete it.
pause
