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
english.PendingStartup=Some startup entries are managed by Pulse. To restore them, cancel and use Startup apps and Automations > Pulse startup queue before removing Pulse. Remove anyway?
russian.PendingStartup=Часть записей автозапуска передана Pulse. Для возврата отмените удаление и откройте «Автозагрузка» и «Автоматизации > Очередь запуска Pulse». Всё равно удалить приложение?
russian.Login=Запускать монитор при входе в Windows

english.ServiceRemoval=Removing Pulse also removes the privileged service registered to this account. Confirm the Windows administrator prompt to continue. Proceed?
russian.ServiceRemoval=При удалении Pulse также удалится привилегированная служба этой учётной записи. Потребуется подтверждение Windows. Продолжить?
english.ServiceFailed=The privileged service could not be removed. Uninstallation has been cancelled. Check Settings → Permissions.
russian.ServiceFailed=Не удалось удалить привилегированную службу. Удаление приложения отменено. Проверьте раздел «Настройки → Разрешения».

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked
Name: "login"; Description: "{cm:Login}"; Flags: unchecked

[Files]
Source: "..\build\WslPulse.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{userprograms}\WSL Pulse"; Filename: "{app}\WslPulse.exe"; Parameters: "--widget"; AppUserModelID: "WSLPulse.Desktop.Monitor"; AppUserModelToastActivatorCLSID: "CC512A59-0496-4FBC-B198-5ED1F445F91A"
Name: "{userdesktop}\WSL Pulse"; Filename: "{app}\WslPulse.exe"; Parameters: "--widget"; Tasks: desktopicon
Name: "{userstartup}\WSL Pulse"; Filename: "{app}\WslPulse.exe"; Parameters: "--login --widget"; Tasks: login

[Run]
Filename: "{app}\WslPulse.exe"; Parameters: "--widget"; Description: "{cm:LaunchProgram,WSL Pulse}"; Flags: nowait postinstall skipifsilent

[Code]
function InitializeUninstall(): Boolean;
var
  Entries, Steps: String;
  Code: Integer;
begin
  Result := True;
  RegQueryStringValue(HKCU, 'Software\WSL Pulse', 'NativeStartup.v1', Entries);
  RegQueryStringValue(HKCU, 'Software\WSL Pulse', 'Sequence.v1', Steps);
  if ((Entries <> '') and (Entries <> '[]')) or (Pos('systemd/', Steps) > 0) then
    Result := SuppressibleMsgBox(CustomMessage('PendingStartup'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES;
  if Result and RegKeyExists(HKLM, 'SYSTEM\CurrentControlSet\Services\WslPulsePrivileged') then
  begin
    Result := SuppressibleMsgBox(CustomMessage('ServiceRemoval'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES;
    if Result then
    begin
      Result := Exec(ExpandConstant('{app}\WslPulse.exe'), '--pulse-uninstall-service', '', SW_SHOWNORMAL, ewWaitUntilTerminated, Code) and (Code = 0);
      if not Result then
        SuppressibleMsgBox(CustomMessage('ServiceFailed'), mbError, MB_OK, IDOK);
    end;
  end;
end;
