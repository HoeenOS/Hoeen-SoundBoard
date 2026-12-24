; The installer, for the user alone (no administrator needed). /S: silent; /UPDATE: from the window's own update,
; which it opens again afterwards; /CABLE: silent, but with the virtual microphone.
Unicode true
!include MUI2.nsh
!include FileFunc.nsh
!include LogicLib.nsh
!include Sections.nsh

Name "Hoeen Sound Board"
OutFile "${OUT}"
InstallDir "$LOCALAPPDATA\Programs\Hoeen Sound Board"
InstallDirRegKey HKCU "Software\Hoeen\SoundBoard" "Folder"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ManifestDPIAware true
VIProductVersion "${VERSION}.0"
VIAddVersionKey ProductName "Hoeen Sound Board"
VIAddVersionKey FileDescription "Installs Hoeen Sound Board"
VIAddVersionKey LegalCopyright "GPL-3.0"
VIAddVersionKey FileVersion "${VERSION}"

!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\HoeenSoundBoard"
!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
!define MUI_FINISHPAGE_RUN "$INSTDIR\Sound Board.exe"

!define MUI_COMPONENTSPAGE_SMALLDESC
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "German"
!insertmacro MUI_LANGUAGE "Spanish"
!insertmacro MUI_LANGUAGE "French"
!insertmacro MUI_LANGUAGE "Italian"
!insertmacro MUI_LANGUAGE "Dutch"
!insertmacro MUI_LANGUAGE "Polish"
!insertmacro MUI_LANGUAGE "PortugueseBR"
!insertmacro MUI_LANGUAGE "Russian"
!insertmacro MUI_LANGUAGE "Turkish"
!insertmacro MUI_LANGUAGE "Arabic"
!insertmacro MUI_LANGUAGE "Hindi"
!insertmacro MUI_LANGUAGE "Japanese"
!insertmacro MUI_LANGUAGE "Korean"
!insertmacro MUI_LANGUAGE "SimpChinese"
!include "${TEXTS}"

; Ends the service (the window goes with it) and waits until its files are free
!macro EndIt
    ${If} ${FileExists} "$INSTDIR\bin\hoeen-soundboard-service.exe"
        nsExec::Exec '"$INSTDIR\bin\hoeen-soundboard-service.exe" --quit'
        Pop $0
        StrCpy $1 0
        ${DoWhile} $1 < 40
            ClearErrors
            Delete "$INSTDIR\bin\hoeen-soundboard-service.exe"
            Delete "$INSTDIR\Sound Board.exe"
            ${IfNot} ${Errors}
                ${ExitDo}
            ${EndIf}
            Sleep 250
            IntOp $1 $1 + 1
        ${Loop}
    ${EndIf}
    ; only what it installed, by name: the folder may be one the user chose
    RMDir /r "$INSTDIR\bin"
    RMDir /r "$INSTDIR\lib"
    RMDir /r "$INSTDIR\share"
!macroend

Section "$(SOUNDBOARD)" Board
    SectionIn RO
    !insertmacro EndIt
    SetOutPath "$INSTDIR"
    File /r "${FILES}\*"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    CreateShortcut "$SMPROGRAMS\Sound Board.lnk" "$INSTDIR\Sound Board.exe"
    WriteRegStr HKCU "Software\Hoeen\SoundBoard" "Folder" "$INSTDIR"
    WriteRegStr HKCU "${KEY}" "DisplayName" "Hoeen Sound Board"
    WriteRegStr HKCU "${KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\Sound Board.exe"
    WriteRegStr HKCU "${KEY}" "Publisher" "Hoeen"
    WriteRegStr HKCU "${KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKCU "${KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegDWORD HKCU "${KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${KEY}" "NoRepair" 1
    ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
    IntFmt $0 "0x%08X" $0
    WriteRegDWORD HKCU "${KEY}" "EstimatedSize" "$0"

SectionEnd

; VB-CABLE: a driver, so Windows asks for an administrator's permission. Without it the window offers it again
Section "$(CABLE)" Cable
    DetailPrint "$(CABLE_INSTALLS)"
    WriteRegDWORD HKCU "Software\Hoeen\SoundBoard" "Cable" 1
    ExecShellWait "" "$INSTDIR\bin\virtual-microphone.exe"
SectionEnd

Section -after
    ${GetParameters} $0
    ClearErrors
    ${GetOptions} $0 "/UPDATE" $1
    ${IfNot} ${Errors}
        Exec '"$INSTDIR\Sound Board.exe"'
    ${EndIf}
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
    !insertmacro MUI_DESCRIPTION_TEXT ${Cable} "$(CABLE_ABOUT)"
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Function .onInit
    ; not where it is already, and no question of Windows' in a silent installation
    ClearErrors
    ReadRegStr $0 HKLM "SYSTEM\CurrentControlSet\Services\VBAudioVACMME" "ImagePath"
    ${IfNot} ${Errors}
        !insertmacro UnselectSection ${Cable}
    ${EndIf}
    ${If} ${Silent}
        ${GetParameters} $0
        ClearErrors
        ${GetOptions} $0 "/CABLE" $1
        ${If} ${Errors}
            !insertmacro UnselectSection ${Cable}
        ${EndIf}
    ${EndIf}
FunctionEnd

Section Uninstall
    ReadRegDWORD $0 HKCU "Software\Hoeen\SoundBoard" "Cable"
    ${If} $0 == 1
        MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "$(CABLE_REMOVE)" /SD IDNO IDNO +2
        ExecShellWait "" "$INSTDIR\bin\virtual-microphone.exe" "/remove"
    ${EndIf}
    !insertmacro EndIt
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
    Delete "$SMPROGRAMS\Sound Board.lnk"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "HoeenSoundBoard"
    DeleteRegKey HKCU "Software\Hoeen\SoundBoard"
    DeleteRegKey /ifempty HKCU "Software\Hoeen"
    DeleteRegKey HKCU "${KEY}"
SectionEnd
