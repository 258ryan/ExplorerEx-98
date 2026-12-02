; ExplorerEx NSIS Installer
; Requires NSIS 3.x Unicode
; Assembles from build\bin\ReleaseDLL\x64 output

; Must precede all code and data (including the Functions below).
Unicode true

!include "LogicLib.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"
!include "WinMessages.nsh"
!include "Sections.nsh"

;--------------------------------
; General

Name "ExplorerEx"
!ifdef OUTDIR
    OutFile "${OUTDIR}\ExplorerEx-Setup.exe"
!else
    OutFile "ExplorerEx-Setup.exe"
!endif
InstallDir "$PROGRAMFILES64\ExplorerEx"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
BrandingText "ExplorerEx"
LicenseData "${BUILDDIR}\THIRD-PARTY-NOTICES.txt"
ShowInstDetails show
ShowUnInstDetails show

; Saved Winlogon AutoRestartShell (a dedicated variable: $0-$9 are scratch).
Var AutoRestartShell

; This installer is a 32-bit NSIS program on 64-bit Windows. Without these two
; settings its HKLM writes land in WOW6432Node and `regedit`/`taskkill` resolve
; to 32-bit SysWOW64 copies, so Winlogon, the .reg import and the uninstall
; entry would all target the wrong registry view.
Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_OK|MB_ICONSTOP "ExplorerEx requires 64-bit Windows."
        Abort
    ${EndIf}
    SetRegView 64
    ${DisableX64FSRedirection}
FunctionEnd

Function un.onInit
    SetRegView 64
    ${DisableX64FSRedirection}
FunctionEnd


;--------------------------------
; Pages

Page license
Page components
Page instfiles

UninstPage uninstConfirm
UninstPage instfiles



;--------------------------------
; Macros

!macro StopExplorer
    ; Prevent Winlogon from auto-restarting explorer while we work
    DetailPrint "Disabling AutoRestartShell..."
    ClearErrors
    ReadRegDWORD $AutoRestartShell HKLM "SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" "AutoRestartShell"
    ${If} ${Errors}
        StrCpy $AutoRestartShell 1 ; value absent: Windows default is enabled
    ${EndIf}
    WriteRegDWORD HKLM "SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" "AutoRestartShell" 0
    DetailPrint "Stopping Explorer..."
    FindWindow $0 "Shell_TrayWnd"
    ${If} $0 != 0
        System::Call 'user32::GetWindowThreadProcessId(p $0, *i .r1) i'
        System::Call 'user32::PostThreadMessageW(i r1, i ${WM_QUIT}, p 0, p 0)'
        Sleep 2000
    ${EndIf}
    nsExec::ExecToLog 'taskkill /F /IM explorer.exe'
    Sleep 1000
!macroend

!macro Unblock id
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Shell Extensions\Blocked" "${id}"
!macroend

!macro StartExplorer
    ; Restore AutoRestartShell before launching
    DetailPrint "Restoring AutoRestartShell..."
    WriteRegDWORD HKLM "SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" "AutoRestartShell" $AutoRestartShell
    DetailPrint "Starting Explorer..."
    Exec '"$WINDIR\explorer.exe"'
!macroend

!macro TakeOwnership path
    ; Take ownership from TrustedInstaller and grant Administrators full control
    nsExec::ExecToLog 'takeown /F "${path}" /A'
    nsExec::ExecToLog 'icacls "${path}" /grant Administrators:F'
!macroend

; Leaves $R0 = 1 when the file is ExplorerEx's ExplorerFrame.dll (version 98.x),
; 0 when it is Windows' own (10.x) or missing.
!macro IsOurFrame path
    StrCpy $R0 0
    ${If} ${FileExists} "${path}"
        ClearErrors
        GetDLLVersion "${path}" $R1 $R2
        ${IfNot} ${Errors}
            IntOp $R1 $R1 >> 16
            ${If} $R1 == 98
                StrCpy $R0 1
            ${EndIf}
        ${EndIf}
    ${EndIf}
!macroend

; Moves a System32 file out of the way under a temporary name and deletes it,
; now or, if a program still has it loaded, at the next restart.
!macro SetAside path
    GetTempFileName $R3 "$SYSDIR"
    Delete "$R3"
    Rename "${path}" "$R3"
    Delete /REBOOTOK "$R3"
!macroend

;--------------------------------
; Installer

Section "ExplorerEx Core" SecCore
    SectionIn RO

    ; Stop Explorer before replacing files
    !insertmacro StopExplorer

    ; Install payload to Program Files\ExplorerEx
    SetOutPath "$INSTDIR"
    File "${BUILDDIR}\ExplorerEx.dll"
    File "${BUILDDIR}\ExplorerEx.Shell32.dll"
    File "${BUILDDIR}\ExplorerEx.Loader.exe"
    File "${BUILDDIR}\THIRD-PARTY-NOTICES.txt"
    File "${SRCDIR}\ExplorerEx.reg"

    ; English is always included
    SetOutPath "$INSTDIR\en-US"
    File "${BUILDDIR}\en-US\ExplorerEx.dll.mui"

    ; Prepare exact-image caches for native Explorer and optional menu hooks.
    DetailPrint "Resolving native shell and menu symbols..."
    nsExec::ExecToLog '"$INSTDIR\ExplorerEx.Loader.exe" prepare "$INSTDIR"'
    Pop $0
    ${If} $0 == 8
        ; Exit 8: ExplorerEx is ready; one or more optional menu hooks are unavailable.
        DetailPrint "Warning: some optional hooks (menus, folder windows) could not be prepared; continuing with available hooks."
    ${ElseIf} $0 != 0
        MessageBox MB_OK|MB_ICONSTOP "Symbol preparation failed (exit $0).$\n$\nThe installer cannot hook this Explorer build.$\nExplorerEx will NOT be active after installation."
    ${EndIf}

    DetailPrint "Importing registry settings..."
    nsExec::ExecToLog '"$WINDIR\regedit.exe" /s "$INSTDIR\ExplorerEx.reg"'
    Pop $0
    DetailPrint "regedit exit code: $0"
    ClearErrors
    ReadRegStr $1 HKLM "SOFTWARE\Classes\CLSID\{2559a1f4-21d7-11d4-bdaf-00c04f60b9f0}\InProcServer32" ""
    ${If} ${Errors}
        nsExec::ExecToLog '"$WINDIR\System32\reg.exe" import "$INSTDIR\ExplorerEx.reg" /reg:64'
        Pop $0
        DetailPrint "reg import exit code: $0"
        ClearErrors
        ReadRegStr $1 HKLM "SOFTWARE\Classes\CLSID\{2559a1f4-21d7-11d4-bdaf-00c04f60b9f0}\InProcServer32" ""
        ${If} ${Errors}
        ${EndIf}
    ${EndIf}

    ; Install DXGI proxy beside explorer.exe with TrustedInstaller handling.
    ; The genuine System32\dxgi.dll is never replaced.
    ; The proxy is embedded in the installer and extracted to a temp directory first.
    SetOutPath "$PLUGINSDIR"
    File "${BUILDDIR}\dxgi.dll"
    ${If} ${FileExists} "$WINDIR\dxgi.dll"
        !insertmacro TakeOwnership "$WINDIR\dxgi.dll"
        Delete "$WINDIR\dxgi.dll"
    ${EndIf}
    CopyFiles /SILENT "$PLUGINSDIR\dxgi.dll" "$WINDIR\dxgi.dll"
    nsExec::ExecToLog 'icacls "$WINDIR\dxgi.dll" /setowner Administrators'

    ; Write uninstaller
    WriteUninstaller "$INSTDIR\Uninstall.exe"

    ; Earlier installer builds wrote this key to the 32-bit view; migrate it.
    SetRegView 32
    DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\ExplorerEx"
    SetRegView 64
    ; Add/Remove Programs entry
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\ExplorerEx" "DisplayName" "ExplorerEx"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\ExplorerEx" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\ExplorerEx" "InstallLocation" "$INSTDIR"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\ExplorerEx" "Publisher" "ExplorerEx Contributors"
    WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\ExplorerEx" "NoModify" 1
    WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\ExplorerEx" "NoRepair" 1
    ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $3
    IntFmt $0 "0x%08X" $0
    WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\ExplorerEx" "EstimatedSize" $0

SectionEnd

;--------------------------------
; Windows 98 folder windows, desktop and dialogs: one library, built by the
; rosprobe workflow from ReactOS, which takes the place of Windows'
; ExplorerFrame.dll in System32. FolderWindows keeps its data and scripts.

Section "Windows 98 folder windows" SecFolders
    ; An earlier Folder98 registration would take folder opening away from these.
    ${If} ${FileExists} "$INSTDIR\Folder98.exe"
        DeleteRegKey HKCU "Software\Classes\Folder\shell\open"
        DeleteRegKey HKCU "Software\Classes\Directory\shell\open"
        DeleteRegKey HKCU "Software\Classes\Drive\shell\open"
        nsExec::ExecToLog 'taskkill /F /IM Folder98.exe'
        Delete "$INSTDIR\Folder98.exe"
    ${EndIf}
    nsExec::ExecToLog 'taskkill /F /IM filebrowser.exe'

    ; No Internet Explorer "restricted this file" bar over the web view: Windows 98
    ; has none. What Explorer blocks in local pages stays blocked.
    WriteRegDWORD HKLM "SOFTWARE\Microsoft\Internet Explorer\Main\FeatureControl\FEATURE_SECURITYBAND" "explorer.exe" 0

    ; A desktop that failed to start last time gets another try.
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced" "Win98DesktopStarting"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced" "ExplorerExDesktopStarting"

    ; The desktop icons of Windows 98, under its names. Uninstalling removes these.
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\HideDesktopIcons\NewStartPanel" "{20D04FE0-3AEA-1069-A2D8-08002B30309D}" 0
    WriteRegStr HKCU "Software\Classes\CLSID\{20D04FE0-3AEA-1069-A2D8-08002B30309D}" "" "My Computer"
    WriteRegStr HKCU "Software\Classes\CLSID\{20D04FE0-3AEA-1069-A2D8-08002B30309D}" "LocalizedString" "My Computer"
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\HideDesktopIcons\NewStartPanel" "{59031a47-3f72-44a7-89c5-5595fe6b30ee}" 0
    WriteRegStr HKCU "Software\Classes\CLSID\{59031a47-3f72-44a7-89c5-5595fe6b30ee}" "" "My Documents"
    WriteRegStr HKCU "Software\Classes\CLSID\{59031a47-3f72-44a7-89c5-5595fe6b30ee}" "LocalizedString" "My Documents"
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\HideDesktopIcons\NewStartPanel" "{F02C1A0D-BE21-4350-88B0-7367FC96EF3C}" 0
    WriteRegStr HKCU "Software\Classes\CLSID\{F02C1A0D-BE21-4350-88B0-7367FC96EF3C}" "" "Network Neighborhood"
    WriteRegStr HKCU "Software\Classes\CLSID\{F02C1A0D-BE21-4350-88B0-7367FC96EF3C}" "LocalizedString" "Network Neighborhood"
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\HideDesktopIcons\NewStartPanel" "{645FF040-5081-101B-9F08-00AA002F954E}" 0
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\HideDesktopIcons\NewStartPanel" "{5399E694-6CE5-4D6C-8FCE-1D8870FDCBA0}" 1

    ; The library's names in earlier versions
    Delete "$INSTDIR\FolderWindows\ros98ui.dll"
    Delete "$INSTDIR\FolderWindows\ros98ui.sxs.manifest"
    Delete "$INSTDIR\FolderWindows\ros98host.manifest"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced" "ROS98DesktopStarting"

    ; Before the library was ExplorerFrame.dll
    Delete "$INSTDIR\FolderWindows\win98ui.dll"
    Delete "$INSTDIR\FolderWindows\win98ui.sxs.manifest"
    Delete "$INSTDIR\FolderWindows\win98host.manifest"

    SetOutPath "$INSTDIR\FolderWindows"
    File "${FOLDERDIR}\stop-using-for-folders.cmd"
    File "${FOLDERDIR}\diagnose.cmd"
    File "${FOLDERDIR}\diagnose.ps1"
    File "${FOLDERDIR}\debuglog.exe"
    File "${FOLDERDIR}\SOURCE.txt"
    File "${FOLDERDIR}\COPYING*"
    SetOutPath "$INSTDIR\FolderWindows\changes"
    File "${FOLDERDIR}\changes\*.patch"

    ; The Windows 98 files are the user's own. The public build never contains
    ; them; tools/make-installer.sh embeds them (WIN98RES) on the user's computer.
!ifdef WIN98RES
    SetOutPath "$INSTDIR\FolderWindows\Win98Res"
    File /r "${WIN98RES}\*.*"
!else
    ; Without them inside, copy them from a Win98Res folder placed beside Setup.
    ${If} ${FileExists} "$EXEDIR\Win98Res\BROWSEUI.DLL"
        DetailPrint "Copying your Windows 98 files..."
        CopyFiles /SILENT "$EXEDIR\Win98Res" "$INSTDIR\FolderWindows"
    ${EndIf}
    ${IfNot} ${FileExists} "$INSTDIR\FolderWindows\Win98Res\BROWSEUI.DLL"
        MessageBox MB_OK|MB_ICONINFORMATION "The folder windows need your Windows 98 files.$\n$\nPut the Win98Res folder beside this installer and run it again, or copy it into $INSTDIR\FolderWindows and log on again. Until then Windows opens folders as before." /SD IDOK
    ${EndIf}
!endif

    ; ExplorerEx's ExplorerFrame.dll takes the place of Windows' own, which is kept
    ; beside it as ExplorerFrame_orig.dll: every folder window Windows opens comes
    ; to the Windows 98 windows, the classes the library has are its own, and the
    ; rest (breadcrumb bar, navigation tree, search box...) stay Windows'.
    ; Renamed, never written into: System32's file is a hard link to Windows'
    ; component store. Only the 64-bit copy; SysWOW64 is left alone.
    DetailPrint "Putting ExplorerEx's ExplorerFrame.dll in place..."
    SetOutPath "$PLUGINSDIR"
    File "${FOLDERDIR}\ExplorerFrame.dll"
    !insertmacro IsOurFrame "$SYSDIR\ExplorerFrame.dll"
    ${If} $R0 == 1
        ; From an earlier install
        !insertmacro SetAside "$SYSDIR\ExplorerFrame.dll"
    ${ElseIf} ${FileExists} "$SYSDIR\ExplorerFrame.dll"
        ; Windows' own: first install, or Windows Update put it back
        ${If} ${FileExists} "$SYSDIR\ExplorerFrame_orig.dll"
            !insertmacro TakeOwnership "$SYSDIR\ExplorerFrame_orig.dll"
            !insertmacro SetAside "$SYSDIR\ExplorerFrame_orig.dll"
        ${EndIf}
        nsExec::ExecToLog 'icacls "$SYSDIR\ExplorerFrame.dll" /save "$INSTDIR\ExplorerFrame.acl"'
        !insertmacro TakeOwnership "$SYSDIR\ExplorerFrame.dll"
        ClearErrors
        Rename "$SYSDIR\ExplorerFrame.dll" "$SYSDIR\ExplorerFrame_orig.dll"
        ${If} ${Errors}
            DetailPrint "Could not rename Windows' ExplorerFrame.dll; Windows keeps its own folder windows."
        ${EndIf}
    ${EndIf}
    ${If} ${FileExists} "$SYSDIR\ExplorerFrame_orig.dll"
    ${AndIfNot} ${FileExists} "$SYSDIR\ExplorerFrame.dll"
        ClearErrors
        CopyFiles /SILENT "$PLUGINSDIR\ExplorerFrame.dll" "$SYSDIR\ExplorerFrame.dll"
        ${If} ${Errors}
            ; Nothing would serve ExplorerFrame at all: put Windows' back.
            Rename "$SYSDIR\ExplorerFrame_orig.dll" "$SYSDIR\ExplorerFrame.dll"
            MessageBox MB_OK|MB_ICONEXCLAMATION "ExplorerFrame.dll could not be replaced. Windows keeps its own folder windows." /SD IDOK
        ${EndIf}
    ${EndIf}

    ; Folder Options' advanced settings as Windows 98 registers them, from the
    ; script inside the user's shdoc401.dll. Windows' own list is kept for uninstall.
    !insertmacro IsOurFrame "$SYSDIR\ExplorerFrame.dll"
    ${If} $R0 == 1
    ${AndIf} ${FileExists} "$INSTDIR\FolderWindows\Win98Res\SHDOC401.DLL"
        nsExec::ExecToLog '"$SYSDIR\rundll32.exe" "$SYSDIR\ExplorerFrame.dll",Win98RegisterSettings'
        Pop $0
    ${EndIf}
SectionEnd

;--------------------------------
; ExplorerEx's own folder windows: folders that any program opens, explores or
; opens in a new window go to them, through ExplorerEx.Shell32.dll's verb handler
; (see src\Shell\Inc\FolderOpen.h). Written after the section above, which may
; clear older folder verbs.

!define FOLDEROPEN_CLSID "{D938119F-B8E1-44DE-BE7A-FCE71378FC3C}"

!macro FolderVerbToExplorerEx verb
    WriteRegStr HKCU "Software\Classes\Folder\shell\${verb}\command" "DelegateExecute" "${FOLDEROPEN_CLSID}"
!macroend

!macro FolderVerbToWindows verb
    DeleteRegValue HKCU "Software\Classes\Folder\shell\${verb}\command" "DelegateExecute"
    DeleteRegKey /ifempty HKCU "Software\Classes\Folder\shell\${verb}\command"
    DeleteRegKey /ifempty HKCU "Software\Classes\Folder\shell\${verb}"
!macroend

Section "-ExplorerEx folder windows"
    WriteRegStr HKCU "Software\Classes\CLSID\${FOLDEROPEN_CLSID}" "" "ExplorerEx folder window"
    WriteRegStr HKCU "Software\Classes\CLSID\${FOLDEROPEN_CLSID}\InprocServer32" "" "$INSTDIR\ExplorerEx.Shell32.dll"
    WriteRegStr HKCU "Software\Classes\CLSID\${FOLDEROPEN_CLSID}\InprocServer32" "ThreadingModel" "Apartment"
    !insertmacro FolderVerbToExplorerEx "open"
    !insertmacro FolderVerbToExplorerEx "explore"
    !insertmacro FolderVerbToExplorerEx "opennewwindow"
SectionEnd

;--------------------------------
; Translation sections

SectionGroup "Language Packs" SecLangs

Section "Español (es-ES)" SecES
    SetOutPath "$INSTDIR\es-ES"
    File "${BUILDDIR}\es-ES\ExplorerEx.dll.mui"
SectionEnd

Section "日本語 (ja-JP)" SecJA
    SetOutPath "$INSTDIR\ja-JP"
    File "${BUILDDIR}\ja-JP\ExplorerEx.dll.mui"
SectionEnd

Section "한국어 (ko-KR)" SecKO
    SetOutPath "$INSTDIR\ko-KR"
    File "${BUILDDIR}\ko-KR\ExplorerEx.dll.mui"
SectionEnd

Section "Polski (pl-PL)" SecPL
    SetOutPath "$INSTDIR\pl-PL"
    File "${BUILDDIR}\pl-PL\ExplorerEx.dll.mui"
SectionEnd

Section "Русский (ru-RU)" SecRU
    SetOutPath "$INSTDIR\ru-RU"
    File "${BUILDDIR}\ru-RU\ExplorerEx.dll.mui"
SectionEnd

SectionGroupEnd

; Explorer restarts only now, with every file in place.
Section "-Restart Explorer"
    !insertmacro StartExplorer
SectionEnd


;--------------------------------
; Uninstaller

Section "Uninstall"
    ; Stop Explorer before removing files
    !insertmacro StopExplorer

    ; Folders open in Windows' own windows again
    !insertmacro FolderVerbToWindows "open"
    !insertmacro FolderVerbToWindows "explore"
    !insertmacro FolderVerbToWindows "opennewwindow"
    DeleteRegKey HKCU "Software\Classes\CLSID\${FOLDEROPEN_CLSID}"

    ; Remove DXGI proxy with TrustedInstaller handling
    ${If} ${FileExists} "$WINDIR\dxgi.dll"
        !insertmacro TakeOwnership "$WINDIR\dxgi.dll"
        Delete "$WINDIR\dxgi.dll"
    ${EndIf}

    ; Hand folder opening back to Windows if Folder98 was installed
    ${If} ${FileExists} "$INSTDIR\Folder98.exe"
    DeleteRegKey HKCU "Software\Classes\Folder\shell\open"
    DeleteRegKey HKCU "Software\Classes\Directory\shell\open"
    DeleteRegKey HKCU "Software\Classes\Drive\shell\open"
        System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
        nsExec::ExecToLog 'taskkill /F /IM Folder98.exe'
        Delete "$INSTDIR\Folder98.exe"
    ${EndIf}

    ; Undo what the folder windows write for this user, and remove them
    ${If} ${FileExists} "$INSTDIR\FolderWindows"
        !insertmacro IsOurFrame "$SYSDIR\ExplorerFrame.dll"
        ${If} $R0 == 1
            nsExec::ExecToLog '"$SYSDIR\rundll32.exe" "$SYSDIR\ExplorerFrame.dll",Win98UnregisterSettings'
            Pop $0
        ${EndIf}
        DeleteRegKey HKCU "Software\Classes\Folder\shell\open"
        DeleteRegKey HKCU "Software\Classes\Folder\shell\explore"
        DeleteRegKey HKCU "Software\Classes\Folder\shell\opennewwindow"
        DeleteRegKey HKCU "Software\Classes\Folder\shell\pintohome"
        DeleteRegKey HKCU "Software\Classes\DesktopBackground\Shell\Display"
        DeleteRegKey HKCU "Software\Classes\DesktopBackground\Shell\Personalize"
        DeleteRegKey HKCU "Software\Classes\DesktopBackground\Shell\Win98Properties"
        DeleteRegKey HKCU "Software\Classes\CLSID\{8E1B2C5A-3D7F-4B0E-9C41-6A2F98E0D001}"
        DeleteRegKey HKCU "Software\Classes\CLSID\{8E1B2C5A-3D7F-4B0E-9C41-6A2F98E0D002}"
        DeleteRegKey HKCU "Software\Classes\Directory\shellex\ExtShellFolderViews\{5984FFE0-28D4-11CF-AE66-08002B2E1262}"
        DeleteRegKey HKCU "Software\Classes\CLSID\{20D04FE0-3AEA-1069-A2D8-08002B30309D}\shellex\ExtShellFolderViews\{5984FFE0-28D4-11CF-AE66-08002B2E1262}"
        DeleteRegKey HKCU "Software\Classes\CLSID\{21EC2020-3AEA-1069-A2DD-08002B30309D}\shellex\ExtShellFolderViews\{5984FFE0-28D4-11CF-AE66-08002B2E1262}"
        DeleteRegKey HKCU "Software\Classes\CLSID\{2227A280-3AEA-1069-A2DE-08002B30309D}\shellex\ExtShellFolderViews\{5984FFE0-28D4-11CF-AE66-08002B2E1262}"
        !insertmacro Unblock "{E2BF9676-5F8F-435C-97EB-11607A5BEDF7}"
        !insertmacro Unblock "{F81E9010-6EA4-11CE-A7FF-00AA003CA9F6}"
        !insertmacro Unblock "{3DAD6C5D-2167-4CAE-9914-F99E41C12CFA}"
        !insertmacro Unblock "{596AB062-B4D2-4215-9F74-E9109B0A8153}"
        !insertmacro Unblock "{7AD84985-87B4-4A16-BE58-8B72A5B390F7}"
        !insertmacro Unblock "{470C0EBD-5D73-4D58-9CED-E91E22E23282}"
        !insertmacro Unblock "{90AA3A4E-1CBA-4233-B8BB-535773D48449}"
        !insertmacro Unblock "{09A47860-11B0-4DA5-AFA5-26D86198A780}"
        !insertmacro Unblock "{1D27F844-3A1F-4410-85AC-14651078412D}"
        System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
    ${EndIf}
    RMDir /r "$INSTDIR\FolderWindows"

    ; Windows' ExplorerFrame.dll back in its place, with its owner and permissions
    ${If} ${FileExists} "$SYSDIR\ExplorerFrame_orig.dll"
        !insertmacro IsOurFrame "$SYSDIR\ExplorerFrame.dll"
        ${If} $R0 == 1
            !insertmacro SetAside "$SYSDIR\ExplorerFrame.dll"
        ${EndIf}
        ${If} ${FileExists} "$SYSDIR\ExplorerFrame.dll"
            ; Windows Update already put its own back: the saved copy is older.
            !insertmacro SetAside "$SYSDIR\ExplorerFrame_orig.dll"
        ${Else}
            Rename "$SYSDIR\ExplorerFrame_orig.dll" "$SYSDIR\ExplorerFrame.dll"
            ${If} ${FileExists} "$INSTDIR\ExplorerFrame.acl"
                nsExec::ExecToLog 'icacls "$SYSDIR" /restore "$INSTDIR\ExplorerFrame.acl"'
            ${EndIf}
            nsExec::ExecToLog 'icacls "$SYSDIR\ExplorerFrame.dll" /setowner "NT SERVICE\TrustedInstaller"'
        ${EndIf}
    ${EndIf}
    Delete "$INSTDIR\ExplorerFrame.acl"

    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\HideDesktopIcons\NewStartPanel" "{20D04FE0-3AEA-1069-A2D8-08002B30309D}"
    DeleteRegKey HKCU "Software\Classes\CLSID\{20D04FE0-3AEA-1069-A2D8-08002B30309D}"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\HideDesktopIcons\NewStartPanel" "{59031a47-3f72-44a7-89c5-5595fe6b30ee}"
    DeleteRegKey HKCU "Software\Classes\CLSID\{59031a47-3f72-44a7-89c5-5595fe6b30ee}"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\HideDesktopIcons\NewStartPanel" "{F02C1A0D-BE21-4350-88B0-7367FC96EF3C}"
    DeleteRegKey HKCU "Software\Classes\CLSID\{F02C1A0D-BE21-4350-88B0-7367FC96EF3C}"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\HideDesktopIcons\NewStartPanel" "{645FF040-5081-101B-9F08-00AA002F954E}"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\HideDesktopIcons\NewStartPanel" "{5399E694-6CE5-4D6C-8FCE-1D8870FDCBA0}"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced" "Win98DesktopStarting"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced" "ExplorerExDesktopStarting"
    DeleteRegValue HKLM "SOFTWARE\Microsoft\Internet Explorer\Main\FeatureControl\FEATURE_SECURITYBAND" "explorer.exe"

    ; Remove payload directory
    RMDir /r "$INSTDIR\en-US"
    RMDir /r "$INSTDIR\es-ES"
    RMDir /r "$INSTDIR\ja-JP"
    RMDir /r "$INSTDIR\ko-KR"
    RMDir /r "$INSTDIR\pl-PL"
    RMDir /r "$INSTDIR\ru-RU"
    RMDir /r "$INSTDIR\symbols"
    Delete "$INSTDIR\ExplorerEx.dll"
    Delete "$INSTDIR\ExplorerEx.Shell32.dll"
    Delete "$INSTDIR\ExplorerEx.Loader.exe"
    Delete "$INSTDIR\ExplorerEx.reg"
    Delete "$INSTDIR\explorer-hook.bin"
    Delete "$INSTDIR\shell32-hook.bin"
    Delete "$INSTDIR\folder-frame-hook.bin"
    Delete "$INSTDIR\immersive-menu-hook.bin"
    Delete "$INSTDIR\THIRD-PARTY-NOTICES.txt"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"

    ; Remove Add/Remove Programs entry
    DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\ExplorerEx"

    ; Restart Explorer
    !insertmacro StartExplorer
SectionEnd

