!include "MUI2.nsh"

Name "GameVault"
OutFile "dist\GameVault-Setup-0.5.0.exe"
Unicode True
InstallDir "$LOCALAPPDATA\GameVault"
InstallDirRegKey HKCU "Software\GameVault" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!define MUI_ICON "..\build\icon.ico"
!define MUI_UNICON "..\build\icon.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\GameVault.exe"
!define MUI_FINISHPAGE_RUN_TEXT "GameVault'u şimdi başlat"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Turkish"
!insertmacro MUI_LANGUAGE "English"

Section "GameVault (Zorunlu)" SecMain
  SectionIn RO
  ; Close running instances (new and legacy)
  nsExec::ExecToStack 'taskkill /F /IM GameVault.exe'
  Pop $0
  Pop $1
  nsExec::ExecToStack 'taskkill /F /IM mylol.exe'
  Pop $0
  Pop $1

  ; Clean legacy Tauri/Node.js files if upgrading in-place
  Delete "$INSTDIR\mylol.exe"
  Delete "$INSTDIR\node.exe"
  RMDir /r "$INSTDIR\standalone"

  SetOutPath "$INSTDIR"
  File "build\GameVault.exe"

  ; Write uninstaller
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; Start Menu & Desktop shortcuts
  CreateDirectory "$SMPROGRAMS\GameVault"
  CreateShortcut "$SMPROGRAMS\GameVault\GameVault.lnk" "$INSTDIR\GameVault.exe" "" "$INSTDIR\GameVault.exe" 0
  CreateShortcut "$SMPROGRAMS\GameVault\GameVault Kaldır.lnk" "$INSTDIR\Uninstall.exe"
  CreateShortcut "$DESKTOP\GameVault.lnk" "$INSTDIR\GameVault.exe" "" "$INSTDIR\GameVault.exe" 0

  ; Add/Remove Programs registry (HKCU - no admin needed)
  WriteRegStr HKCU "Software\GameVault" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\GameVault" "DisplayName" "GameVault"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\GameVault" "DisplayVersion" "0.5.0"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\GameVault" "Publisher" "GameVault"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\GameVault" "DisplayIcon" "$INSTDIR\GameVault.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\GameVault" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\GameVault" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\GameVault" "NoRepair" 1
SectionEnd

Section "Uninstall"
  nsExec::ExecToStack 'taskkill /F /IM GameVault.exe'
  Pop $0
  Pop $1

  Delete "$INSTDIR\GameVault.exe"
  Delete "$INSTDIR\Uninstall.exe"
  Delete "$DESKTOP\GameVault.lnk"
  Delete "$SMPROGRAMS\GameVault\GameVault.lnk"
  Delete "$SMPROGRAMS\GameVault\GameVault Kaldır.lnk"
  RMDir "$SMPROGRAMS\GameVault"
  RMDir "$INSTDIR"

  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\GameVault"
  DeleteRegKey HKCU "Software\GameVault"
SectionEnd
