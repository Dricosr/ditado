; instalador do ditado - app Windows e plugin OpenCode, por usuário e sem elevação
#ifndef MyAppVersion
#define MyAppVersion "0.5.2"
#endif

[Setup]
AppId={{7A9C4B8E-1B7F-4D3E-9C1A-2F5E8D6C0A4B}
AppName=ditado
AppVersion={#MyAppVersion}
AppPublisher=drico
DefaultDirName={localappdata}\Programs\ditado
DefaultGroupName=ditado
DisableProgramGroupPage=yes
DisableWelcomePage=yes
DisableReadyPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir=..\build\installer
OutputBaseFilename=ditado-setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=..\src\icon.ico
CloseApplications=yes
CloseApplicationsFilter=ditado.exe
RestartApplications=no
WizardStyle=modern dynamic

[Languages]
Name: "ptbr"; MessagesFile: "compiler:Languages\Portuguese.isl"

[Tasks]
Name: "autostart"; Description: "Iniciar o ditado com o Windows"

[Registry]
; O app confere esta entrada ao subir: ela e a fonte da verdade da opcao "Iniciar com o Windows".
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "ditado"; ValueData: """{app}\ditado.exe"" --autostart"; Tasks: autostart; Flags: uninsdeletevalue

[InstallDelete]
Type: filesandordirs; Name: "{%USERPROFILE}\.config\opencode\plugins\opencode-ditado"
Type: filesandordirs; Name: "{userappdata}\rune-opencode.stable\plugins\ditado"

[Files]
Source: "..\build\ditado.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\plugin-package\*"; DestDir: "{%USERPROFILE}\.config\opencode\plugins\opencode-ditado"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\plugin-package\gui\*"; DestDir: "{userappdata}\rune-opencode.stable\plugins\ditado"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\ditado"; Filename: "{app}\ditado.exe"; Comment: "Ditado por voz no gate"

[Run]
; Sem skipifsilent: a instalacao silenciosa encerra o app e precisa devolve-lo a bandeja.
Filename: "{app}\ditado.exe"; Parameters: "--autostart"; Description: "Abrir o ditado agora"; Flags: nowait postinstall

[UninstallDelete]
Type: filesandordirs; Name: "{localappdata}\Programs\ditado"
Type: filesandordirs; Name: "{%USERPROFILE}\.config\opencode\plugins\opencode-ditado"
Type: filesandordirs; Name: "{userappdata}\rune-opencode.stable\plugins\ditado"

[Code]
procedure ShutdownDitado;
var
  ResultCode: Integer;
begin
  { O tray nem sempre responde ao Restart Manager. Pede saida limpa e so
    forca o encerramento de processos remanescentes, incluindo bridges. }
  if FileExists(ExpandConstant('{app}\ditado.exe')) then
  begin
    Exec(ExpandConstant('{app}\ditado.exe'), '--quit', '', SW_HIDE,
      ewWaitUntilTerminated, ResultCode);
    Sleep(750);
    Exec('taskkill.exe', '/F /T /IM ditado.exe', '', SW_HIDE,
      ewWaitUntilTerminated, ResultCode);
    Sleep(250);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  ShutdownDitado;
  Result := '';
end;

function InitializeUninstall(): Boolean;
begin
  ShutdownDitado;
  Result := True;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  { A entrada de inicializacao tambem pode ter sido criada pelo proprio app. }
  if CurUninstallStep = usUninstall then
    RegDeleteValue(HKEY_CURRENT_USER,
      'Software\Microsoft\Windows\CurrentVersion\Run', 'ditado');
end;
