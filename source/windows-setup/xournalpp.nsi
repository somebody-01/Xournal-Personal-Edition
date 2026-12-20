; Xournal++ Personal for Windows, based on Xournal++ v1.3.8 windows-setup/xournalpp.nsi
; Copyright The Xournal++ Team and contributors. GPL-2.0-or-later.
; 2026-12-21: separate identity, settings, per-scope keys and manifest-based removal.
Unicode true
ManifestDPIAware true
ManifestSupportedOS all
CRCCheck force
SetCompressor /FINAL zlib
SetCompress force
SetOverwrite off
ShowInstDetails show
ShowUninstDetails show
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "Sections.nsh"
!define PRODUCT "Xournal++ Personal"
!define VER "v1.0.3"
!define RELEASE "2026-12-21"
!define KEY "Software\XournalPP-Personal"
!define ARP "Software\Microsoft\Windows\CurrentVersion\Uninstall\XournalPP-Personal"
!define APPID "XournalPP.Personal"
!define LAUNCHER "bin\XournalPP-Personal.exe"
!define APPMARK ".xopp-personal-install.ini"
!define PRESET "personal-defaults"
!define MULTIUSER_INSTALLMODE_INSTDIR "${PRODUCT}"
!define MULTIUSER_EXECUTIONLEVEL Highest
!define MULTIUSER_MUI
!define MULTIUSER_INSTALLMODE_COMMANDLINE
!define MULTIUSER_USE_PROGRAMFILES64
!define MULTIUSER_INSTALLMODE_DEFAULT_CURRENTUSER
!include "MultiUser.nsh"
!include "WinMessages.nsh"
Name "${PRODUCT} ${VER}"
OutFile "${OUTPUT_INSTALLER_FILE}"
BrandingText "Xournal++ Personal   /   ${VER}   /   ${RELEASE}"
VIProductVersion "1.0.3.0"
VIAddVersionKey "ProductName" "${PRODUCT}"
VIAddVersionKey "FileDescription" "${PRODUCT} ${VER} 安装程序 · ${RELEASE}"
VIAddVersionKey "ProductVersion" "${VER}"
VIAddVersionKey "FileVersion" "1.0.3.0"
VIAddVersionKey "LegalCopyright" "Xournal++ contributors · GPL"
Var StartMenuFolder
Var SettingsChosen
Var DeskChosen
Var MenuChosen
Var OwnRoot
Var Invalid
Var Staged
Var CheckPath
Var LocalBase
Var Problems
Var Busy
Var AssocCount
Var FolderCreated
Var MenuCreated
Var HaveTypes
!define MUI_ABORTWARNING
!define MUI_UNABORTWARNING
!define MUI_ICON "${APPICON}"
!define MUI_WELCOMEPAGE_TITLE "安装 Xournal++ Personal ${VER}"
!define MUI_WELCOMEPAGE_TEXT "这是独立的个人版，保留分屏拨盘修复、Goodnotes 导入与自定义笔宽等功能。$\r$\n$\r$\n你可以选择安装范围、可选配置、安装位置和开始菜单文件夹。安装程序不会卸载已有的 Xournal++，也不会替换当前的默认打开方式。$\r$\n$\r$\n请为个人版选择一个新的空文件夹。"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${SOURCE}\LICENSE"
!insertmacro MULTIUSER_PAGE_INSTALLMODE
!define MUI_COMPONENTSPAGE_TEXT_TOP "焦点移到选项上可查看说明。「打开方式」只增加选择，保留原来的默认应用。"
!insertmacro MUI_PAGE_COMPONENTS
!define MUI_DIRECTORYPAGE_TEXT_TOP "选择新的空文件夹。请勿选择普通版、旧个人版、插件或配置目录。"
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE CheckDirectoryPage
!insertmacro MUI_PAGE_DIRECTORY
!define MUI_STARTMENUPAGE_DEFAULTFOLDER "${PRODUCT}"
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE CheckMenuPage
!insertmacro MUI_PAGE_STARTMENU Application $StartMenuFolder
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TITLE "Xournal++ Personal 已安装"
!define MUI_FINISHPAGE_TEXT "启动器位于安装目录的 bin\XournalPP-Personal.exe。$\r$\n$\r$\n首次启动时，个人版会使用单独的配置目录。不会覆盖已有配置。需要更改默认打开方式时，可在 Windows 设置的「默认应用」中选择。"
!insertmacro MUI_PAGE_FINISH
!define MUI_UNCONFIRMPAGE_TEXT_TOP "仅卸载本目录中的 Xournal++ Personal 及其登记的快捷方式和打开选项。请先退出此版本。个人设置与笔记会保留。"
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!define MUI_FINISHPAGE_TEXT "已移除个人版程序。个人设置与笔记已保留。若手动设置过文件默认应用，可在 Windows 设置中重新选择。"
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "SimpChinese"

; Both the directory UI and the execution path call the same checks.
; No stock registry key is read for removal, and no previous uninstaller is run.
Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_ICONSTOP|MB_OK "此版本需要 64 位 Windows。" /SD IDOK
        Abort
    ${EndIf}
    SetRegView 64
    SetShellVarContext current
    StrCpy $LocalBase "$LOCALAPPDATA"
    !insertmacro MULTIUSER_INIT
    StrCpy $StartMenuFolder "${PRODUCT}"
    StrCpy $Staged 0
    StrCpy $DeskChosen 0
    StrCpy $MenuChosen 0
    StrCpy $SettingsChosen 0
    StrCpy $MenuCreated 0
    StrCpy $AssocCount 0
    ReadRegStr $0 HKCU "${ARP}" "InstallLocation"
    ReadRegStr $1 HKLM "${ARP}" "InstallLocation"
    ReadRegStr $2 HKCU "${KEY}" "InstallDir"
    ReadRegStr $3 HKLM "${KEY}" "InstallDir"
    ${If} $0 != ""
    ${OrIf} $1 != ""
    ${OrIf} $2 != ""
    ${OrIf} $3 != ""
        MessageBox MB_ICONEXCLAMATION|MB_OK "已找到通过此向导安装的 Xournal++ Personal。若要更换版本或路径，请先在 Windows 设置中卸载个人版。设置和笔记会保留。" /SD IDOK
        Abort
    ${EndIf}
FunctionEnd

!macro MakePathCheck P
Function ${P}CheckAncestors
    ; $CheckPath must be an absolute local directory. Reject reparse points in its ancestry.
    StrCpy $Invalid ""
    StrCpy $0 $CheckPath
    StrCpy $1 $0 2 1
    ${If} $1 != ":\"
        StrCpy $Invalid "请选择本机磁盘上的文件夹。"
        Return
    ${EndIf}
    loop:
    StrLen $1 $0
    ${If} $1 <= 3
        Return
    ${EndIf}
    System::Call 'kernel32::GetFileAttributesW(w r0)i.r1'
    ${If} $1 != -1
        IntOp $2 $1 & 0x400
        IntOp $3 $1 & 0x10
        ${If} $2 != 0
        ${OrIf} $3 == 0
            StrCpy $Invalid "该路径包含链接、重定向或同名文件。请改用普通目录。"
            Return
        ${EndIf}
    ${EndIf}
    ${GetParent} "$0" $1
    StrCmp $1 $0 done
    StrCpy $0 $1
    Goto loop
    done:
FunctionEnd

Function ${P}ValidateMenu
    StrCpy $Invalid ""
    StrCpy $0 $StartMenuFolder 1
    ${If} $0 == ">"
        Return
    ${EndIf}
    StrLen $0 $StartMenuFolder
    ${If} $0 < 1
    ${OrIf} $0 > 86
        StrCpy $Invalid "请输入 1 至 86 个字符的开始菜单文件夹名称。"
        Return
    ${EndIf}
    ; Reject traversal, rooted names, shortcuts outside Programs and ambiguous folder names.
    StrCpy $0 $StartMenuFolder
    System::Call 'shlwapi::PathIsRelativeW(w r0)i.r1'
    System::Call 'shlwapi::StrStrW(w r0,w "..")p.r2'
    System::Call 'shlwapi::StrStrW(w r0,w ":")p.r3'
    StrCpy $4 $StartMenuFolder 1 -1
    ${If} $1 == 0
    ${OrIf} $2 != 0
    ${OrIf} $3 != 0
    ${OrIf} $4 == "."
    ${OrIf} $4 == " "
        StrCpy $Invalid "请为开始菜单选择有效的相对文件夹名称。"
        Return
    ${EndIf}
    StrCpy $CheckPath "$SMPROGRAMS\$StartMenuFolder"
    Call ${P}CheckAncestors
FunctionEnd
!macroend
!insertmacro MakePathCheck ""
!insertmacro MakePathCheck "un."

Function ValidateDestination
    StrCpy $Invalid ""
    StrLen $0 $INSTDIR
    ${If} $0 < 4
    ${OrIf} $0 > 135
        StrCpy $Invalid "安装路径需为本机子目录且不超过 135 个字符，以便完整写入运行库。"
        Return
    ${EndIf}
    ; Resolve a local path even when the last directory does not exist yet.
    ; NSIS GetFullPathName also requests the long name, which needs an existing path.
    StrCpy $0 "$INSTDIR"
    StrCpy $1 $0 2 1
    StrCmp $1 ":\" +3
    StrCpy $Invalid "请选择本机磁盘上的绝对路径。"
    Return
    System::Call 'kernel32::GetFullPathNameW(w r0, i ${NSIS_MAX_STRLEN}, w .r1, p 0)i.r2'
    ${If} $2 < 4
    ${OrIf} $2 >= ${NSIS_MAX_STRLEN}
        StrCpy $Invalid "无法解析安装路径。"
        Return
    ${EndIf}
    StrCpy $0 $1
    StrLen $1 $0
    ${If} $1 < 4
    ${OrIf} $1 > 135
        StrCpy $Invalid "无法解析安装路径。"
        Return
    ${EndIf}
    StrCpy $INSTDIR $0
    StrCpy $CheckPath $INSTDIR
    Call CheckAncestors
    StrCmp $Invalid "" +2
    Return
    StrCpy $0 "$INSTDIR"
    StrCpy $1 "$0" 3
    System::Call 'kernel32::GetDriveTypeW(w r1)i.r1'
    ${If} $1 != 3
        StrCpy $Invalid "请选择本机固定磁盘上的独立目录。"
        Return
    ${EndIf}
    System::Call 'kernel32::GetFileAttributesW(w r0)i.r1'
    StrCpy $FolderCreated 1
    ${If} $1 != -1
        StrCpy $FolderCreated 0
        System::Call 'shlwapi::PathIsDirectoryEmptyW(w r0)i.r1'
        ${If} $1 == 0
            StrCpy $Invalid "目标文件夹不为空。为保护已有程序和文件，请另选空目录。"
            Return
        ${EndIf}
    ${EndIf}
    ; Block nested installs in either edition, even if a new child directory was chosen.
    StrCpy $0 $INSTDIR
    ancestor:
    StrLen $1 $0
    ${If} $1 <= 3
        Return
    ${EndIf}
    ${If} $0 == "$LocalBase\xournalpp"
    ${OrIf} $0 == "$LocalBase\xournalpp-personal"
    ${OrIf} $0 == "$LocalBase\Programs\Xournal++-Personal"
    ${OrIf} $0 == "$LocalBase\Programs\Xournal++"
    ${OrIf} $0 == "$PROGRAMFILES64\Xournal++"
    ${OrIf} $0 == "$PROGRAMFILES32\Xournal++"
    ${OrIf} $0 == "$WINDIR"
    ${OrIf} ${FileExists} "$0\bin\xournalpp.exe"
    ${OrIf} ${FileExists} "$0\${APPMARK}"
        StrCpy $Invalid "此位置属于系统、已有的 Xournal++ 或其配置。请另选独立目录。"
        Return
    ${EndIf}
    ${GetParent} "$0" $1
    StrCmp $0 $1 end
    StrCpy $0 $1
    Goto ancestor
    end:
FunctionEnd
Function CheckDirectoryPage
    Call ValidateDestination
    ${If} $Invalid != ""
        MessageBox MB_ICONEXCLAMATION|MB_OK "$Invalid" /SD IDOK
        Abort
    ${EndIf}
FunctionEnd
Function CheckMenuPage
    Call ValidateMenu
    ${If} $Invalid != ""
        MessageBox MB_ICONEXCLAMATION|MB_OK "$Invalid" /SD IDOK
        Abort
    ${EndIf}
FunctionEnd

; Register a private ProgID and an Open With choice, never an extension default.
!macro OfferType EXT ID LABEL
    ClearErrors
    WriteRegStr SHCTX "Software\Classes\${APPID}.${ID}" "" "${PRODUCT} · ${LABEL}"
    WriteRegStr SHCTX "Software\Classes\${APPID}.${ID}\DefaultIcon" "" '"$INSTDIR\${LAUNCHER}",0'
    WriteRegStr SHCTX "Software\Classes\${APPID}.${ID}\Application" "ApplicationName" "${PRODUCT}"
    WriteRegStr SHCTX "Software\Classes\${APPID}.${ID}\shell\open\command" "" '"$INSTDIR\${LAUNCHER}" "%1"'
    WriteRegStr SHCTX "Software\Classes\${EXT}\OpenWithProgids" "${APPID}.${ID}" ""
    WriteRegStr SHCTX "${KEY}\Capabilities\FileAssociations" "${EXT}" "${APPID}.${ID}"
    IfErrors 0 +2
    Abort "登记个人版打开选项失败。"
    IntOp $AssocCount $AssocCount + 1
!macroend
!macro DropType EXT ID
    ReadRegStr $0 SHCTX "Software\Classes\${APPID}.${ID}\shell\open\command" ""
    ${If} $0 == '"$INSTDIR\${LAUNCHER}" "%1"'
        DeleteRegValue SHCTX "Software\Classes\${EXT}\OpenWithProgids" "${APPID}.${ID}"
        DeleteRegKey /ifempty SHCTX "Software\Classes\${EXT}\OpenWithProgids"
        DeleteRegKey SHCTX "Software\Classes\${APPID}.${ID}"
    ${EndIf}
!macroend
!macro NotifyShell
    System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
!macroend
!macro RememberLink LINK ID
    GetFileTime "${LINK}" $R8 $R9
    WriteRegStr SHCTX "${KEY}" "Link.${ID}" "$R8/$R9"
!macroend
!macro RemoveLink LINK ID
    ; Keep any link the user subsequently edited or replaced.
    ClearErrors
    ReadRegStr $R7 SHCTX "${KEY}" "Link.${ID}"
    GetFileTime "${LINK}" $R8 $R9
    ${IfNot} ${Errors}
    ${AndIf} "$R8/$R9" == "$R7"
        Delete "${LINK}"
    ${EndIf}
    ClearErrors
!macroend

Section -Validate
    Call CheckDirectoryPage
    Call CheckMenuPage
    StrCpy $0 $StartMenuFolder 1
    ${If} $0 != ">"
        ${If} ${FileExists} "$SMPROGRAMS\$StartMenuFolder\${PRODUCT}.lnk"
        ${OrIf} ${FileExists} "$SMPROGRAMS\$StartMenuFolder\卸载 ${PRODUCT}.lnk"
            Abort "同名个人版开始菜单快捷方式已存在。请另选文件夹。"
        ${EndIf}
    ${EndIf}
    ClearErrors
    CreateDirectory "$INSTDIR"
    IfErrors 0 +2
    Abort "创建目录失败。请检查路径与写入权限。"
    ; Check again after directory creation so junctions and existing files cannot be merged.
    StrCpy $OwnRoot $FolderCreated
    Call CheckDirectoryPage
    ClearErrors
    WriteINIStr "$INSTDIR\${APPMARK}" "Personal" "Identity" "XournalPP.Personal.1"
    WriteINIStr "$INSTDIR\${APPMARK}" "Personal" "Scope" "$MultiUser.InstallMode"
    WriteINIStr "$INSTDIR\${APPMARK}" "Personal" "CreatedRoot" "$OwnRoot"
    IfErrors 0 +2
    Abort "不能写入安装目录。请选用可写的空文件夹。"
    StrCpy $Staged 1
SectionEnd

Section "Xournal++ Personal 主程序" Core
    SectionIn RO
    SetOutPath "$INSTDIR"
    ClearErrors
    File /r "${PAYLOAD}\*"
    IfErrors 0 +2
    Abort "无法完整写入程序文件。"
    SetOutPath "$INSTDIR"
    ClearErrors
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    IfErrors 0 +2
    Abort "创建卸载程序失败。"
SectionEnd
Section "个人预设（首次启动时应用）" Presets
    StrCpy $SettingsChosen 1
    ClearErrors
    SetOutPath "$INSTDIR\${PRESET}"
    File /r "${DEFAULTS}\*"
    IfErrors 0 +2
    Abort "写入个人预设失败。"
SectionEnd
Section "桌面快捷方式" Desktop
    ${IfNot} ${FileExists} "$DESKTOP\${PRODUCT}.lnk"
        SetOutPath "$INSTDIR\bin"
        ClearErrors
        CreateShortcut "$DESKTOP\${PRODUCT}.lnk" "$INSTDIR\${LAUNCHER}"
        !insertmacro RememberLink "$DESKTOP\${PRODUCT}.lnk" "Desktop"
        IfErrors 0 +2
        Abort "创建个人版桌面快捷方式失败。"
        StrCpy $DeskChosen 1
    ${Else}
        DetailPrint "已保留同名桌面快捷方式。"
    ${EndIf}
SectionEnd
Section "打开方式：.xopp 笔记" Xopp
    !insertmacro OfferType ".xopp" "Document" "笔记"
SectionEnd
Section "打开方式：.xopt 模板" Xopt
    !insertmacro OfferType ".xopt" "Template" "模板"
SectionEnd
Section "打开方式：.xoj 旧版笔记" Xoj
    !insertmacro OfferType ".xoj" "Legacy" "旧版笔记"
SectionEnd
Section /o "打开方式：.pdf 文档" Pdf
    !insertmacro OfferType ".pdf" "PDF" "PDF 批注"
SectionEnd

Section -Finalize
    SetOutPath "$INSTDIR\bin"
    !insertmacro MUI_STARTMENU_WRITE_BEGIN Application
        ${IfNot} ${FileExists} "$SMPROGRAMS\$StartMenuFolder\*.*"
            StrCpy $MenuCreated 1
        ${EndIf}
        ClearErrors
        CreateDirectory "$SMPROGRAMS\$StartMenuFolder"
        StrCpy $MenuChosen 1
        CreateShortcut "$SMPROGRAMS\$StartMenuFolder\${PRODUCT}.lnk" "$INSTDIR\${LAUNCHER}"
        CreateShortcut "$SMPROGRAMS\$StartMenuFolder\卸载 ${PRODUCT}.lnk" "$INSTDIR\Uninstall.exe"
        !insertmacro RememberLink "$SMPROGRAMS\$StartMenuFolder\${PRODUCT}.lnk" "Menu"
        !insertmacro RememberLink "$SMPROGRAMS\$StartMenuFolder\卸载 ${PRODUCT}.lnk" "Remove"
        IfErrors 0 +2
        Abort "创建个人版开始菜单快捷方式失败。"
    !insertmacro MUI_STARTMENU_WRITE_END
    ClearErrors
    ${If} $AssocCount > 0
        WriteRegStr SHCTX "${KEY}\Capabilities" "ApplicationName" "${PRODUCT}"
        WriteRegStr SHCTX "${KEY}\Capabilities" "ApplicationDescription" "独立配置的 Xournal++ 个人版"
        WriteRegStr SHCTX "${KEY}\Capabilities" "ApplicationIcon" '"$INSTDIR\${LAUNCHER}",0'
        WriteRegStr SHCTX "Software\RegisteredApplications" "${PRODUCT}" "${KEY}\Capabilities"
    ${EndIf}
    WriteRegStr SHCTX "${KEY}" "InstallDir" "$INSTDIR"
    WriteRegStr SHCTX "${KEY}" "Menu" "$StartMenuFolder"
    WriteRegStr SHCTX "${KEY}" "HasMenu" "$MenuChosen"
    WriteRegStr SHCTX "${KEY}" "MenuCreated" "$MenuCreated"
    WriteRegStr SHCTX "${KEY}" "HasDesktop" "$DeskChosen"
    WriteRegStr SHCTX "${KEY}" "HasSettings" "$SettingsChosen"
    WriteRegStr SHCTX "${ARP}" "DisplayName" "${PRODUCT}"
    WriteRegStr SHCTX "${ARP}" "DisplayVersion" "${VER}"
    WriteRegStr SHCTX "${ARP}" "DisplayIcon" '"$INSTDIR\${LAUNCHER}",0'
    WriteRegStr SHCTX "${ARP}" "Publisher" "Xournal++ Personal（本地构建）"
    WriteRegStr SHCTX "${ARP}" "InstallLocation" "$INSTDIR"
    WriteRegStr SHCTX "${ARP}" "UninstallString" '"$INSTDIR\Uninstall.exe" /$MultiUser.InstallMode'
    WriteRegDWORD SHCTX "${ARP}" "NoModify" 1
    WriteRegDWORD SHCTX "${ARP}" "NoRepair" 1
    WriteRegDWORD SHCTX "${ARP}" "EstimatedSize" ${SIZE_KIB}
    IfErrors 0 +2
    Abort "无法登记个人版卸载信息。"
    !insertmacro NotifyShell
    StrCpy $Staged 0
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
    !insertmacro MUI_DESCRIPTION_TEXT ${Core} "主程序、启动器、语言、图标和依赖库。与普通版使用不同的目录和卸载记录。"
    !insertmacro MUI_DESCRIPTION_TEXT ${Presets} "简体中文界面、右侧工具栏、六项快捷动作和自定义笔宽。只在首次使用时应用，保留已有个人配置。"
    !insertmacro MUI_DESCRIPTION_TEXT ${Desktop} "创建 Xournal++ Personal 快捷方式。保留桌面已有的 Xournal++ 快捷方式。"
    !insertmacro MUI_DESCRIPTION_TEXT ${Xopp} "为 Xournal++ 笔记提供个人版打开选项，不替换已选的默认应用。"
    !insertmacro MUI_DESCRIPTION_TEXT ${Xopt} "为模板增加个人版打开选项。"
    !insertmacro MUI_DESCRIPTION_TEXT ${Xoj} "为旧格式笔记增加个人版打开选项。"
    !insertmacro MUI_DESCRIPTION_TEXT ${Pdf} "在打开方式中增加个人版 PDF 批注选项，不接管 PDF 默认应用。"
!insertmacro MUI_FUNCTION_DESCRIPTION_END

!macro RemoveRegistration
    ${If} $MenuChosen == 1
        !insertmacro RemoveLink "$SMPROGRAMS\$StartMenuFolder\${PRODUCT}.lnk" "Menu"
        !insertmacro RemoveLink "$SMPROGRAMS\$StartMenuFolder\卸载 ${PRODUCT}.lnk" "Remove"
        ${If} $MenuCreated == 1
            RMDir "$SMPROGRAMS\$StartMenuFolder"
        ${EndIf}
    ${EndIf}
    ${If} $DeskChosen == 1
        !insertmacro RemoveLink "$DESKTOP\${PRODUCT}.lnk" "Desktop"
    ${EndIf}
    !insertmacro DropType ".xopp" "Document"
    !insertmacro DropType ".xopt" "Template"
    !insertmacro DropType ".xoj" "Legacy"
    !insertmacro DropType ".pdf" "PDF"
    ReadRegStr $HaveTypes SHCTX "Software\RegisteredApplications" "${PRODUCT}"
    ${If} $HaveTypes == "${KEY}\Capabilities"
        DeleteRegValue SHCTX "Software\RegisteredApplications" "${PRODUCT}"
    ${EndIf}
    DeleteRegKey SHCTX "${KEY}"
    DeleteRegKey SHCTX "${ARP}"
    !insertmacro NotifyShell
    ClearErrors
!macroend

; File names are generated at build time. No wildcard or recursive root deletion.
!macro GuardFolder REL
    StrCpy $0 "$INSTDIR\${REL}"
    System::Call 'kernel32::GetFileAttributesW(w r0)i.r1'
    ${If} $1 != -1
        IntOp $2 $1 & 0x400
        ${If} $2 != 0
            StrCpy $Invalid "安装目录中存在重定向，已停止自动清理。"
            Return
        ${EndIf}
    ${EndIf}
!macroend
!macro FolderGuard P
Function ${P}CheckTree
    StrCpy $CheckPath $INSTDIR
    Call ${P}CheckAncestors
    StrCmp $Invalid "" +2
    Return
    !include "${GENERATED}\guard.nsh"
FunctionEnd
!macroend
!insertmacro FolderGuard ""
!insertmacro FolderGuard "un."

!macro RemovePayload
    SetOutPath "$TEMP"
    ClearErrors
    SetDetailsPrint none
    !include "${GENERATED}\files.nsh"
    ${If} $SettingsChosen == 1
        !include "${GENERATED}\presets.nsh"
    ${EndIf}
    IfErrors 0 +2
    StrCpy $Problems 1
    !include "${GENERATED}\folders.nsh"
    SetDetailsPrint both
    ClearErrors
!macroend
!macro FinalFiles
    Delete "$INSTDIR\${APPMARK}"
    Delete "$INSTDIR\Uninstall.exe"
    ${If} $OwnRoot == 1
        RMDir "$INSTDIR"
    ${EndIf}
!macroend
Function .onInstFailed
    ${If} $Staged == 1
        Call CheckTree
        ${If} $Invalid == ""
            !insertmacro RemoveRegistration
            !insertmacro RemovePayload
            !insertmacro FinalFiles
        ${EndIf}
    ${EndIf}
FunctionEnd

Function un.onInit
    SetRegView 64
    !insertmacro MULTIUSER_UNINIT
    ReadINIStr $0 "$INSTDIR\${APPMARK}" "Personal" "Identity"
    StrCmp $0 "XournalPP.Personal.1" 0 bad
    ReadINIStr $0 "$INSTDIR\${APPMARK}" "Personal" "Scope"
    ${If} $0 == "AllUsers"
        ${If} $MultiUser.Privileges != "Admin"
        ${AndIf} $MultiUser.Privileges != "Power"
            MessageBox MB_OK|MB_ICONSTOP "请用管理员权限卸载所有用户版本。" /SD IDOK
            Abort
        ${EndIf}
        Call un.MultiUser.InstallMode.AllUsers
    ${ElseIf} $0 == "CurrentUser"
        Call un.MultiUser.InstallMode.CurrentUser
    ${Else}
        Goto bad
    ${EndIf}
    ReadRegStr $0 SHCTX "${KEY}" "InstallDir"
    ReadRegStr $1 SHCTX "${ARP}" "InstallLocation"
    StrCmp $0 "$INSTDIR" 0 bad
    StrCmp $1 "$INSTDIR" 0 bad
    ReadINIStr $OwnRoot "$INSTDIR\${APPMARK}" "Personal" "CreatedRoot"
    ReadRegStr $SettingsChosen SHCTX "${KEY}" "HasSettings"
    ReadRegStr $DeskChosen SHCTX "${KEY}" "HasDesktop"
    ReadRegStr $MenuChosen SHCTX "${KEY}" "HasMenu"
    ReadRegStr $MenuCreated SHCTX "${KEY}" "MenuCreated"
    ReadRegStr $StartMenuFolder SHCTX "${KEY}" "Menu"
    ${If} $MenuChosen == 1
        StrCpy $0 $StartMenuFolder 1
        StrCmp $0 ">" bad
        Call un.ValidateMenu
        StrCmp $Invalid "" 0 bad
    ${EndIf}
    Return
    bad:
    MessageBox MB_ICONSTOP|MB_OK "个人版标记、安装目录与卸载登记不匹配。为保护其他文件，已停止卸载。" /SD IDOK
    Abort
FunctionEnd

!macro CheckInUse FILE
    ${If} ${FileExists} "$INSTDIR\${FILE}"
        StrCpy $0 "$INSTDIR\${FILE}"
        System::Call 'kernel32::CreateFileW(w r0,i 0x40000000,i 0,p 0,i 3,i 0,p 0)p.r1'
        ${If} $1 == -1
            StrCpy $Busy 1
        ${Else}
            System::Call 'kernel32::CloseHandle(p r1)'
        ${EndIf}
    ${EndIf}
!macroend
Section "Uninstall"
    StrCpy $Problems 0
    StrCpy $Busy 0
    Call un.CheckTree
    ${If} $Invalid != ""
        MessageBox MB_OK|MB_ICONSTOP "$Invalid" /SD IDOK
        Abort
    ${EndIf}
    !insertmacro CheckInUse "bin\xournalpp.exe"
    !insertmacro CheckInUse "${LAUNCHER}"
    !insertmacro CheckInUse "${APPMARK}"
    ${If} $Busy == 1
        MessageBox MB_OK|MB_ICONEXCLAMATION "程序仍在运行或无法写入。请退出个人版、检查权限后再试。" /SD IDOK
        Abort
    ${EndIf}
    DetailPrint "仅移除本版登记的程序文件，保留个人设置和笔记。"
    !insertmacro RemovePayload
    ${If} $Problems != 0
        MessageBox MB_ICONEXCLAMATION|MB_OK "部分文件被占用或无法删除。卸载入口已保留，请关闭相关进程后重试。" /SD IDOK
        Abort
    ${EndIf}
    ClearErrors
    Delete "$INSTDIR\Uninstall.exe"
    ${If} ${Errors}
        MessageBox MB_ICONEXCLAMATION|MB_OK "卸载程序仍被占用。已保留卸载登记，请关闭占用后再试。" /SD IDOK
        Abort
    ${EndIf}
    !insertmacro RemoveRegistration
    Delete "$INSTDIR\${APPMARK}"
    ${If} $OwnRoot == 1
        RMDir "$INSTDIR"
    ${EndIf}
SectionEnd
