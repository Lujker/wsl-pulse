#define AppVersion GetStringFileInfo("..\build\WslPulse.exe", "ProductVersion")
[Setup]
AppId={{1DD5B30A-25F9-46D9-A4CC-43A94BFEB405}
AppName=WSL Pulse
AppVersion={#AppVersion}
AppPublisher=WSL Pulse contributors
AppPublisherURL=https://github.com/Lujker/wsl-pulse
AppSupportURL=https://github.com/Lujker/wsl-pulse/issues
AppUpdatesURL=https://github.com/Lujker/wsl-pulse/releases
DefaultDirName={localappdata}\WSL Pulse
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir=..\build\release
OutputBaseFilename=WSL-Pulse-Setup-x64
SetupIconFile=..\build\pulse.ico
UninstallDisplayIcon={app}\WslPulse.exe
WizardStyle=modern
UsePreviousLanguage=no
LanguageDetectionMethod=none
ShowLanguageDialog=yes
Compression=lzma2
SolidCompression=yes
AppMutex=Local\WslPulseDesktop
CloseApplications=no
RestartApplications=no
ChangesAssociations=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[CustomMessages]
english.Login=Start the monitor when I sign in
russian.Login=Запускать монитор при входе в Windows

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked
Name: "login"; Description: "{cm:Login}"; Flags: unchecked

[Files]
Source: "..\build\WslPulse.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{userprograms}\WSL Pulse"; Filename: "{app}\WslPulse.exe"; Parameters: "--widget"
Name: "{userdesktop}\WSL Pulse"; Filename: "{app}\WslPulse.exe"; Parameters: "--widget"; Tasks: desktopicon
Name: "{userstartup}\WSL Pulse"; Filename: "{app}\WslPulse.exe"; Parameters: "--login --widget"; Tasks: login

[InstallDelete]
Type: files; Name: "{userstartup}\WSL Pulse.lnk"; Tasks: not login

[Run]
Filename: "{app}\WslPulse.exe"; Parameters: "--widget"; Description: "{cm:LaunchProgram,WSL Pulse}"; Flags: nowait postinstall skipifsilent
