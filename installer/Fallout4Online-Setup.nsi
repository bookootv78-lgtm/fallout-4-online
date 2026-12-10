; Fallout 4 Online one-click installer (GPL-3.0, part of the Fallout 4 Online fork of F4Multiplayer).
; Built with NSIS (makensis Fallout4Online-Setup.nsi, on Windows or Linux). It installs the mod, a portable
; Mod Organizer 2 and the launcher, then starts the launcher's setup, which copies the player's OWN Steam Fallout 4.
; makensis -DSERVER_ADDRESS=name.duckdns.org:7779 builds the server address in (server.txt beside the launcher).
; No Bethesda game file, F4SE or Address Library file is in this installer.
Unicode true
SetCompressor /SOLID lzma
RequestExecutionLevel user
!include "MUI2.nsh"

!ifndef VERSION
  !define VERSION "0.4.7"
!endif
!ifndef PAYLOAD
  !define PAYLOAD "payload"
!endif
!define APP "Fallout 4 Online"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Fallout4Online"

Name "${APP} ${VERSION}"
OutFile "Fallout4Online-Setup-v${VERSION}.exe"
InstallDir "$PROFILE\Games\${APP}"
InstallDirRegKey HKCU "${UNINSTKEY}" "InstallLocation"
BrandingText "${APP} ${VERSION} - free software (GPL-3.0)"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${APP}"
VIAddVersionKey "FileDescription" "${APP} installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "GPL-3.0; Fallout 4 is a trademark of Bethesda Softworks (not affiliated)"

!define MUI_ICON "${PAYLOAD}\..\Fallout4Online.ico"
!define MUI_UNICON "${PAYLOAD}\..\Fallout4Online.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Fallout 4 Online ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "Co-op Fallout 4 on one always-on server: everyone plays together there, and the game connects to it by itself.$\r$\n$\r$\nYou need your own Fallout 4 on Steam (updated). Setup copies it into the folder you pick next (about 40 GB); your Steam copy and your normal saves are never changed.$\r$\n$\r$\nAfter installing, the launcher opens Nexus Mods pages for F4SE, Address Library, High FPS Physics Fix, the Unofficial Fallout 4 Patch, the Previsibines Repair Pack, Community Fixes Merged, Weapon Debris Crash Fix, Empty Vendor List Fix and FallSouls (free; their authors only allow Nexus to share them) and picks the downloads up by itself.$\r$\n$\r$\nFallout 4 Online is a fan mod, not made or endorsed by Bethesda."
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP}.exe"
!define MUI_FINISHPAGE_RUN_PARAMETERS "--setup"
!define MUI_FINISHPAGE_RUN_TEXT "Finish setup now (copies your Steam Fallout 4)"
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\HOW TO PLAY.txt"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Show How to play"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${PAYLOAD}\LICENSE.txt"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "Fallout 4 Online" SecMain
  SectionIn RO
  ; the player's own Fallout 4 copy, made by the launcher after install (shown in the space needed)
  AddSize 36000000
  SetOutPath "$INSTDIR"
  File /r "${PAYLOAD}\*.*"
!ifdef SERVER_ADDRESS
  ; the one Fallout 4 Online server: the launcher connects to it by itself
  FileOpen $0 "$INSTDIR\server.txt" w
  FileWrite $0 "# The Fallout 4 Online server (everyone plays on this one): $\"host$\" or $\"host:port$\" (UDP, port 7779 if none)$\r$\n${SERVER_ADDRESS}$\r$\n"
  FileClose $0
!else
  ; no address built in (a test build): the template from the payload; an existing server.txt is kept
  SetOverwrite off
  File "${PAYLOAD}\..\server.txt"
  SetOverwrite on
!endif
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$DESKTOP\${APP}.lnk" "$INSTDIR\${APP}.exe"
  CreateDirectory "$SMPROGRAMS\${APP}"
  CreateShortcut "$SMPROGRAMS\${APP}\${APP}.lnk" "$INSTDIR\${APP}.exe"
  CreateShortcut "$SMPROGRAMS\${APP}\${APP} Settings.lnk" "$INSTDIR\${APP}.exe" "--menu"
  CreateShortcut "$SMPROGRAMS\${APP}\How to play.lnk" "$INSTDIR\HOW TO PLAY.txt"
  CreateShortcut "$SMPROGRAMS\${APP}\Uninstall ${APP}.lnk" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayName" "${APP}"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTKEY}" "Publisher" "Fallout 4 Online (fan mod)"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayIcon" "$INSTDIR\${APP}.exe"
  WriteRegStr HKCU "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  MessageBox MB_YESNO|MB_ICONQUESTION "Remove Fallout 4 Online, its copy of Fallout 4 and its online saves?$\r$\n$\r$\nYour Steam Fallout 4 and your normal saves are not touched." IDYES +2
  Abort
  Delete "$DESKTOP\${APP}.lnk"
  RMDir /r "$SMPROGRAMS\${APP}"
  RMDir /r "$INSTDIR\Game"
  RMDir /r "$INSTDIR\MO2"
  RMDir /r "$INSTDIR\tools"
  RMDir /r "$INSTDIR\source"
  Delete "$INSTDIR\${APP}.exe"
  Delete "$INSTDIR\HOW TO PLAY.txt"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\NOTICE.md"
  Delete "$INSTDIR\SOURCE.txt"
  Delete "$INSTDIR\launcher-settings.ini"
  Delete "$INSTDIR\server.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "${UNINSTKEY}"
SectionEnd
