; FrameWork PC for Windows: FrameWork-PC-Setup.exe (Inno Setup 6). Built by tools/build_windows.py,
; which stages the files and passes these defines:
;   AppVersion      1.1.1-beta.7       (release.json's pc_version)
;   NumericVersion  1.1.1.7            (Windows' four-number file version)
;   RuntimeId       cpython-3.14.10-...-pyside6-6.12.0
;   MaxRoot         the longest install folder (characters) every installed path fits under MAX_PATH with
;   StageDir        the staged files: runtime\, app\, framework.ico
;   OutputDir       where FrameWork-PC-Setup.exe is written
;
; Installed per user, without administrator rights, under %LOCALAPPDATA%\Programs\FrameWork PC:
;   runtimes\<RuntimeId>\   Python with PySide6, installed once and shared by later versions
;   versions\<AppVersion>\app\   the app, a folder per version
;   current.json            the version the shortcut and sign-in entries start (pc/windows_setup.py)
; An update installs beside the running version, so nothing it replaces is in use; the running
; version keeps going until FrameWork PC restarts, and a failed update leaves it as it was.
; Settings and pairing live in %LOCALAPPDATA%\framework-pc and are kept unless the uninstaller is
; asked to remove them. Only two optional steps ask for administrator approval: the firewall rule
; and virtual monitor support (Virtual Display Driver, tools/windows/install-vdd.ps1).

#define AppName "FrameWork PC"
#define AppId "FrameWork.PCCompanion"
#define AppGuid "5C0F4E7B-9A1D-4E2B-8C6F-3D2A7B1E9F40"
; The sign-in entries (HKCU Run), as pc/hostos.py names them.
#define RunTray "FrameWork PC"
#define RunCompanion "FrameWork PC companion"
#define FirewallRule "FrameWork PC companion"
#define CompanionPort "47621"
#define Runtime "{app}\runtimes\" + RuntimeId
#define AppDir "{app}\versions\" + AppVersion + "\app"
#define VddScripts "{app}\virtual-monitors"
#define VddRecord "SOFTWARE\FrameWork PC\VirtualMonitors"
#define PowerShell "{sys}\WindowsPowerShell\v1.0\powershell.exe"

[Setup]
AppId={{{#AppGuid}}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=FrameWork
AppPublisherURL=https://github.com/ZoliSoft/FrameWork
AppSupportURL=https://github.com/ZoliSoft/FrameWork/issues
VersionInfoVersion={#NumericVersion}
DefaultDirName={autopf}\{#AppName}
DisableProgramGroupPage=yes
DisableDirPage=auto
DisableReadyPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#OutputDir}
OutputBaseFilename=FrameWork-PC-Setup
SetupIconFile={#StageDir}\framework.ico
UninstallDisplayIcon={app}\framework.ico
UninstallDisplayName={#AppName}
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
CloseApplications=no
RestartApplications=no
SetupLogging=yes

[Messages]
WelcomeLabel2=This installs [name/ver] for the Steam Frame on this PC.%n%nIt runs as you: no administrator rights are needed, except for the optional firewall rule and virtual monitor support.

[Tasks]
Name: login; Description: "Start FrameWork PC in the tray when I sign in"; Check: not IsUpgrade
Name: firewall; Description: "Let the Frame reach FrameWork PC on private networks (TCP {#CompanionPort}; asks for administrator approval)"; Check: ShowFirewallTask
Name: virtualmonitors; Description: "Install virtual monitor support: Virtual Display Driver, so Monitors can add monitors that exist only in VR (asks for administrator approval; Windows trusts the driver's publisher, SignPath Foundation, only while it installs)"; Flags: unchecked; Check: ShowVddTask

[Files]
; The runtime is the largest part and rarely changes: skipped when this runtime is already installed.
; runtime-id is written last, so a runtime interrupted mid-copy is installed again.
Source: "{#StageDir}\runtime\*"; Excludes: "runtime-id"; DestDir: "{#Runtime}"; Flags: ignoreversion recursesubdirs createallsubdirs; Check: NeedRuntime
Source: "{#StageDir}\runtime\runtime-id"; DestDir: "{#Runtime}"; Flags: ignoreversion; Check: NeedRuntime
Source: "{#StageDir}\app\*"; DestDir: "{#AppDir}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\framework.ico"; DestDir: "{app}"; Flags: ignoreversion
; Outside the version folders: the uninstaller removes the driver with remove-vdd.ps1.
Source: "{#StageDir}\virtual-monitors\*"; DestDir: "{#VddScripts}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\vdd-setup\*"; DestDir: "{tmp}\vdd"; Tasks: virtualmonitors; Flags: ignoreversion deleteafterinstall

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{#Runtime}\pythonw.exe"; Parameters: "-I ""{#AppDir}\framework_gui.py"""; WorkingDir: "{#AppDir}"; IconFilename: "{app}\framework.ico"; Comment: "FrameWork's controls for the Steam Frame"; AppUserModelID: "{#AppId}"

[Registry]
; Where the uninstaller finds the Python and helper of the version installed last.
Root: HKCU; Subkey: "Software\{#AppName}"; ValueType: string; ValueName: "Python"; ValueData: "{#Runtime}\python.exe"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\{#AppName}"; ValueType: string; ValueName: "Setup"; ValueData: "{#AppDir}\windows_setup.py"

[Run]
Filename: "{#Runtime}\python.exe"; Parameters: "-I ""{#AppDir}\windows_setup.py"" register --login {code:LoginMode}"; StatusMsg: "Setting up FrameWork PC..."; Flags: runhidden waituntilterminated
Filename: "{#Runtime}\pythonw.exe"; Parameters: "-I ""{#AppDir}\framework_gui.py"" --replace"; WorkingDir: "{#AppDir}"; Description: "Start FrameWork PC"; Flags: postinstall nowait skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}\versions"
Type: filesandordirs; Name: "{app}\runtimes"
Type: files; Name: "{app}\current.json"
Type: filesandordirs; Name: "{#VddScripts}"
Type: files; Name: "{app}\framework_screens.vrmanifest"
Type: dirifempty; Name: "{app}"

[Code]
const
  NetshRule = 'name="{#FirewallRule}"';

function IsUpgrade: Boolean;
begin
  Result := RegKeyExists(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{{#AppGuid}}_is1');
end;

{ /UPDATE=1: the app's own updater, which restarts FrameWork PC itself when asked. }
function IsAppUpdate: Boolean;
begin
  Result := ExpandConstant('{param:UPDATE|0}') = '1';
end;

function NeedRuntime: Boolean;
begin
  Result := not FileExists(ExpandConstant('{#Runtime}\runtime-id'));
end;

function Netsh(const Params: String): Integer;
begin
  if not Exec(ExpandConstant('{sys}\netsh.exe'), Params, '', SW_HIDE, ewWaitUntilTerminated, Result) then
    Result := -1;
end;

function FirewallRuleExists: Boolean;
begin
  Result := Netsh('advfirewall firewall show rule ' + NetshRule) = 0;
end;

{ netsh as administrator: Windows asks for approval. False when declined or when it failed. }
function NetshElevated(const Params: String): Boolean;
var
  Code: Integer;
begin
  Result := ShellExec('runas', ExpandConstant('{sys}\netsh.exe'), Params, '', SW_HIDE, ewWaitUntilTerminated, Code) and (Code = 0);
end;

{ Never during the app's silent update: it would stop to ask for administrator approval. }
function ShowFirewallTask: Boolean;
begin
  Result := not IsAppUpdate and not FirewallRuleExists;
end;

function LoginMode(Param: String): String;
begin
  if IsUpgrade then
    Result := 'keep'
  else if WizardIsTaskSelected('login') then
    Result := 'on'
  else
    Result := 'off';
end;

{ Windows' 260-character path limit: the build checked every file fits under a folder this long. }
function RootTooLong: String;
begin
  Result := '';
  if Length(WizardDirValue) > {#MaxRoot} then
    Result := 'Choose a shorter folder (at most {#MaxRoot} characters): some of FrameWork PC''s files would pass ' +
      'Windows'' 260-character path limit under ' + WizardDirValue;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID = wpSelectDir) and (RootTooLong <> '') then
  begin
    MsgBox(RootTooLong, mbError, MB_OK);
    Result := False;
  end;
end;

{ The same check for silent installs given /DIR. }
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := RootTooLong;
end;

procedure AddFirewallRule;
begin
  if NetshElevated('advfirewall firewall add rule ' + NetshRule + ' dir=in action=allow protocol=TCP localport={#CompanionPort} profile=private') then
    Exit;
  SuppressibleMsgBox('The firewall rule was not added, so the Frame may not reach FrameWork PC. FrameWork PC works without it; ' +
    'you can add it later by running this setup again, or by allowing Python on private networks when Windows asks.',
    mbInformation, MB_OK, IDOK);
end;

var
  VddChecked, VddFound: Boolean;

{ Virtual Display Driver already on this PC (FrameWork's or another app's): the task is not offered. }
function VddInstalled: Boolean;
var
  Code: Integer;
begin
  if not VddChecked then
  begin
    VddChecked := True;
    VddFound := Exec(ExpandConstant('{#PowerShell}'), '-NoProfile -NonInteractive -Command "if (Get-PnpDevice -Class Display ' +
      '-ErrorAction SilentlyContinue | Where-Object { $_.HardwareID -contains ''Root\MttVDD'' }) { exit 0 } else { exit 1 }"',
      '', SW_HIDE, ewWaitUntilTerminated, Code) and (Code = 0);
  end;
  Result := VddFound;
end;

function ShowVddTask: Boolean;
begin
  Result := not IsAppUpdate and not VddInstalled;
end;

function RunPowerShellElevated(const Script, Params: String): Boolean;
var
  Code: Integer;
begin
  Result := ShellExec('runas', ExpandConstant('{#PowerShell}'),
    '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "' + ExpandConstant('{#VddScripts}\') + Script + '" ' + Params,
    '', SW_HIDE, ewWaitUntilTerminated, Code) and (Code = 0);
end;

procedure InstallVirtualMonitors;
var
  Code: Integer;
begin
  WizardForm.StatusLabel.Caption := 'Installing virtual monitor support...';
  if RunPowerShellElevated('install-vdd.ps1', '-Driver "' + ExpandConstant('{tmp}\vdd\VirtualDisplayDriver.zip') +
                           '" -NefCon "' + ExpandConstant('{tmp}\vdd\nefconw.exe') + '"') then
  begin
    { Windows adds the driver's monitor to the desktop; Monitors adds it only while it shows it. }
    Exec(ExpandConstant('{#AppDir}\native\framework_screens.exe'), '--detach-virtual-all', '', SW_HIDE, ewWaitUntilTerminated, Code);
    Exit;
  end;
  SuppressibleMsgBox('Virtual monitor support was not installed. Monitors still shows this PC''s own displays; ' +
    'run this setup again to add it.', mbInformation, MB_OK, IDOK);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('firewall') then
    AddFirewallRule;
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('virtualmonitors') then
    InstallVirtualMonitors;
end;

procedure RunHelper(const Step: String);
var
  Python, Helper: String;
  Code: Integer;
begin
  if RegQueryStringValue(HKCU, 'Software\{#AppName}', 'Python', Python) and
     RegQueryStringValue(HKCU, 'Software\{#AppName}', 'Setup', Helper) and
     FileExists(Python) and FileExists(Helper) then
    Exec(Python, '-I "' + Helper + '" ' + Step, '', SW_HIDE, ewWaitUntilTerminated, Code);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    { Stop FrameWork PC (its files cannot be removed while it runs) and remove its sign-in entries. }
    RunHelper('uninstall');
    RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', '{#RunTray}');
    RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', '{#RunCompanion}');
    { Only a driver this setup installed (install-vdd.ps1 records it); the script is removed with the app folder. }
    if not UninstallSilent and RegKeyExists(HKLM, '{#VddRecord}') and
       (MsgBox('Also remove virtual monitor support (Virtual Display Driver), which FrameWork PC installed?' + #13#10#13#10 +
               'Windows asks for administrator approval to remove the driver.', mbConfirmation, MB_YESNO) = IDYES) and
       not RunPowerShellElevated('remove-vdd.ps1', '') then
      MsgBox('Virtual Display Driver is still installed. Remove it in Device Manager, Display adapters, ' +
             'Virtual Display Driver (Uninstall device, and delete its driver).', mbInformation, MB_OK);
  end
  else if (CurUninstallStep = usPostUninstall) and not UninstallSilent then
  begin
    if FirewallRuleExists and not NetshElevated('advfirewall firewall delete rule ' + NetshRule) then
      MsgBox('The "{#FirewallRule}" firewall rule is still there. Remove it in Windows Defender Firewall, Inbound Rules.',
        mbInformation, MB_OK);
    if MsgBox('Also remove FrameWork PC''s settings and its pairing with the Frame from this PC?' + #13#10#13#10 +
              'Files in Documents\FrameWork are kept either way.', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
      DelTree(ExpandConstant('{localappdata}\framework-pc'), True, True, True);
  end;
end;
