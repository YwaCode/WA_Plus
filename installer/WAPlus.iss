; WA+ Windows 安装包脚本（Inno Setup 6/7）
; 由 scripts/release.py 调用 ISCC.exe 时自动注入 AppVersion / SourceDir / OutputDir / SetupIcon
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\out\package\win_stage"
#endif
#ifndef OutputDir
  #define OutputDir "..\发布安装包文件"
#endif
#ifndef SetupIcon
  #define SetupIcon "..\Windows_App\Resource\MyLogo\WA.ico"
#endif

#define MyAppName "WA+"
#define MyAppPublisher "YwaCode"
#define MyAppExeName "WA+.exe"

[Setup]
; 固定 AppId，保证后续版本原地覆盖升级与静默自动更新时安装路径一致
AppId={{8F3C9A2D-6E1B-4F5A-9C7D-2A4B6E8D0F12}
AppName={#MyAppName}
AppVersion={#AppVersion}
AppVerName={#MyAppName} v{#AppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL=https://github.com/YwaCode/WA_Plus
AppSupportURL=https://github.com/YwaCode/WA_Plus/issues
AppUpdatesURL=https://github.com/YwaCode/WA_Plus/releases
VersionInfoVersion={#AppVersion}
; 安装到当前用户 LocalAppData\Programs，无需管理员权限弹窗（用户点击自动更新后可直接完成覆盖安装）
DefaultDirName={localappdata}\Programs\WAPlus
DefaultGroupName={#MyAppName}
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir={#OutputDir}
OutputBaseFilename=WA_Plus_v{#AppVersion}_Windows_x64_Setup
SetupIconFile={#SetupIcon}
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName} v{#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
DisableProgramGroupPage=yes
CloseApplications=yes
RestartApplications=no
ChangesAssociations=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Languages]
Name: "chinesesimplified"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\卸载 {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
