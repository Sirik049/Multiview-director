; Multiview Director 0.15.0-beta.1 installer, revision 2.
; SPDX-License-Identifier: GPL-2.0-or-later
; Build using Build-Installer.ps1 and the original release ZIP.
#define MyVersion "0.15.0-beta.1"
#define MyURL "https://github.com/Sirik049/Multiview-director"
#define PluginDir "{commonappdata}\obs-studio\plugins\multiview-director"

[Setup]
AppId=SirikStudios.MultiviewDirector
AppName=Multiview Director
AppVersion={#MyVersion}
AppPublisher=SirikStudios
AppPublisherURL={#MyURL}
AppSupportURL={#MyURL}/issues
AppUpdatesURL={#MyURL}/releases
DefaultDirName={commonpf}\SirikStudios\Multiview Director
DisableDirPage=yes
UsePreviousAppDir=no
DisableProgramGroupPage=yes
UninstallDisplayName=Multiview Director (OBS plugin)
PrivilegesRequired=admin
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0
LicenseFile=payload\LICENSE
InfoBeforeFile=payload\README.txt
OutputDir=output
OutputBaseFilename=Multiview_Director_0.15.0-beta.1_Windows-x64_Setup-r2
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
DisableWelcomePage=no
SetupIconFile=assets\multiview-director.ico
WizardImageFile=assets\wizard.png
WizardSmallImageFile=assets\wizard-small.png
UninstallDisplayIcon={app}\multiview-director.ico
CloseApplications=no
RestartApplications=no
SetupLogging=yes
VersionInfoVersion=0.15.0.2
VersionInfoCompany=SirikStudios
VersionInfoDescription=Multiview Director Setup
VersionInfoProductName=Multiview Director
VersionInfoProductVersion=0.15.0.2
VersionInfoProductTextVersion={#MyVersion}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "payload\OBS32\multiview-director\bin\64bit\multiview-director.dll"; DestDir: "{#PluginDir}\bin\64bit"; Flags: ignoreversion; Check: UseLegacyLayout
Source: "payload\OBS33\multiview-director\multiview-director.dll"; DestDir: "{#PluginDir}"; Flags: ignoreversion; Check: UseModernLayout
Source: "payload\OBS32\multiview-director\data\locale\en-US.ini"; DestDir: "{#PluginDir}\data\locale"; Flags: ignoreversion
Source: "payload\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "payload\NOTICE.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "payload\README.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "payload\INSTALL.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "payload\SECURITY.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "payload\CHANGELOG.md"; DestDir: "{app}"; Flags: ignoreversion

Source: "assets\multiview-director.ico"; DestDir: "{app}"; Flags: ignoreversion

[Run]
Filename: "{app}\README.txt"; Description: "Open the local readme"; Flags: postinstall shellexec skipifsilent unchecked runasoriginaluser
Filename: "{#MyURL}/blob/main/INSTALL.md"; Description: "Open the online installation guide"; Flags: postinstall shellexec skipifsilent unchecked runasoriginaluser
Filename: "{#MyURL}"; Description: "Visit the Multiview Director project on GitHub"; Flags: postinstall shellexec skipifsilent unchecked runasoriginaluser

[Registry]
Root: HKLM64; Subkey: "Software\SirikStudios\MultiviewDirector"; ValueType: string; ValueName: "Layout"; ValueData: "32"; Flags: uninsdeletevalue; Check: UseLegacyLayout
Root: HKLM64; Subkey: "Software\SirikStudios\MultiviewDirector"; ValueType: string; ValueName: "Layout"; ValueData: "33"; Flags: uninsdeletevalue; Check: UseModernLayout

[Code]
var
  OBSPage: TInputDirWizardPage;
  OBSMajor: Integer;

function UseLegacyLayout: Boolean;
begin
  Result := OBSMajor = 32;
end;

function UseModernLayout: Boolean;
begin
  Result := OBSMajor = 33;
end;

function OBSClosed(var ErrorText: String): Boolean;
var
  Locator, Service, Processes: Variant;
begin
  Result := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\cimv2');
    Processes := Service.ExecQuery('SELECT ProcessId FROM Win32_Process WHERE Name="obs64.exe" OR Name="obs32.exe"');
    if Processes.Count <> 0 then
      ErrorText := 'Please close every OBS Studio instance and try again.'
    else
      Result := True;
  except
    ErrorText := 'Setup could not verify that OBS is closed. No plugin files will be changed. Please use the manual ZIP instructions if this persists.';
  end;
end;

function GuessOBSRoot: String;
var
  Candidate: String;
begin
  Result := ExpandConstant('{commonpf}\obs-studio');
  if RegQueryStringValue(HKLM64, 'SOFTWARE\OBS Studio', '', Candidate) then
    if FileExists(AddBackslash(Candidate) + 'bin\64bit\obs64.exe') then begin
      Result := Candidate;
      exit;
    end;
  if RegQueryStringValue(HKLM32, 'SOFTWARE\OBS Studio', '', Candidate) then
    if FileExists(AddBackslash(Candidate) + 'bin\64bit\obs64.exe') then
      Result := Candidate;
end;

function ValidateOBS(var ErrorText: String): Boolean;
var
  Root, Exe, Dest, ExistingLayout, Conflict: String;
  MS, LS: Cardinal;
begin
  Result := False;
  OBSMajor := 0;
  Root := AddBackslash(OBSPage.Values[0]);
  Exe := Root + 'bin\64bit\obs64.exe';
  if not FileExists(Exe) then begin
    ErrorText := 'Select the installed OBS Studio root folder (the folder containing bin and data).';
    exit;
  end;
  if FileExists(Root + 'portable_mode.txt') or FileExists(Root + 'portable_mode') then begin
    ErrorText := 'Portable OBS is not supported by this installer. Use the manual ZIP and INSTALL.md.';
    exit;
  end;
  if not GetVersionNumbers(Exe, MS, LS) then begin
    ErrorText := 'Could not read the OBS executable version. Use the manual ZIP and INSTALL.md.';
    exit;
  end;
  OBSMajor := MS shr 16;
  if (OBSMajor <> 32) and (OBSMajor <> 33) then begin
    ErrorText := 'Detected OBS major version ' + IntToStr(OBSMajor) + '. This beta installer supports only OBS 32 and 33. Nothing has been installed.';
    exit;
  end;
  Dest := ExpandConstant('{#PluginDir}');
  { Do not silently overwrite an unmanaged manual installation. }
  if DirExists(Dest) then begin
    if not RegQueryStringValue(HKLM64, 'Software\SirikStudios\MultiviewDirector', 'Layout', ExistingLayout) then begin
      ErrorText := 'An existing unmanaged Multiview Director folder was found:' + #13#10 + Dest + #13#10#13#10 + 'Close OBS and move only that plugin folder outside OBS plugin search paths. Keep your configuration.';
      exit;
    end;
    if ExistingLayout <> IntToStr(OBSMajor) then begin
      ErrorText := 'A previous installer uses another OBS layout (' + ExistingLayout + '):' + #13#10 + Dest + #13#10#13#10 + 'Uninstall Multiview Director through Windows Installed apps first, then run Setup again. Your settings are retained.';
      exit;
    end;
    if ((OBSMajor = 32) and FileExists(Dest + '\multiview-director.dll')) or
       ((OBSMajor = 33) and FileExists(Dest + '\bin\64bit\multiview-director.dll')) then begin
      if OBSMajor = 32 then Conflict := Dest + '\multiview-director.dll'
      else Conflict := Dest + '\bin\64bit\multiview-director.dll';
      ErrorText := 'Two different plugin layouts were detected. Conflicting file:' + #13#10 + Conflict + #13#10#13#10 + 'Move the conflicting manual copy outside OBS search paths. No files have been changed.';
      exit;
    end;
  end;
  { Detect common duplicate copies; never remove them automatically. }
  Conflict := '';
  if (Conflict = '') and FileExists(Root + 'obs-plugins\64bit\multiview-director.dll') then
    Conflict := Root + 'obs-plugins\64bit\multiview-director.dll';
  if (Conflict = '') and FileExists(Root + 'plugins\multiview-director\multiview-director.dll') then
    Conflict := Root + 'plugins\multiview-director\multiview-director.dll';
  if (Conflict = '') and FileExists(Root + 'plugins\multiview-director\bin\64bit\multiview-director.dll') then
    Conflict := Root + 'plugins\multiview-director\bin\64bit\multiview-director.dll';
  if (Conflict = '') and FileExists(ExpandConstant('{userappdata}\obs-studio\plugins\multiview-director\multiview-director.dll')) then
    Conflict := ExpandConstant('{userappdata}\obs-studio\plugins\multiview-director\multiview-director.dll');
  if (Conflict = '') and FileExists(ExpandConstant('{userappdata}\obs-studio\plugins\multiview-director\bin\64bit\multiview-director.dll')) then
    Conflict := ExpandConstant('{userappdata}\obs-studio\plugins\multiview-director\bin\64bit\multiview-director.dll');
  if Conflict <> '' then begin
    ErrorText := 'A second Multiview Director installation was found:' + #13#10 + Conflict + #13#10#13#10 + 'Move the old plugin files outside OBS search paths first. Setup never deletes other plugins.';
    exit;
  end;
  if FileExists(Root + 'obs-plugins\64bit\plugintemplate-for-obs.dll') then begin
    ErrorText := 'A legacy template DLL was found:' + #13#10 + Root + 'obs-plugins\64bit\plugintemplate-for-obs.dll' + #13#10#13#10 + 'If this is the private Multiview Director build, move it outside OBS search paths. If unrelated, use the manual instructions after checking for conflicts.';
    exit;
  end;
  Result := True;
end;

function InitializeSetup: Boolean;
var
  ErrorText: String;
begin
  Result := OBSClosed(ErrorText);
  if not Result then MsgBox(ErrorText, mbError, MB_OK);
end;

procedure InitializeWizard;
begin
  OBSPage := CreateInputDirPage(wpInfoBefore,
    'Select installed OBS Studio',
    'The plugin layout is selected automatically from obs64.exe.',
    'Select the root folder of your regular installed OBS Studio. Portable OBS must use the manual ZIP. The plugin itself will be installed in ProgramData.',
    False, '');
  OBSPage.Add('OBS Studio folder:');
  OBSPage.Values[0] := GuessOBSRoot;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  ErrorText: String;
begin
  Result := True;
  if CurPageID = OBSPage.ID then begin
    Result := ValidateOBS(ErrorText);
    if not Result then MsgBox(ErrorText, mbError, MB_OK)
    else if not WizardSilent then
      MsgBox('OBS ' + IntToStr(OBSMajor) + ' detected. The matching plugin layout will be installed in:' + #13#10 + ExpandConstant('{#PluginDir}'), mbInformation, MB_OK);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ErrorText: String;
begin
  Result := '';
  if not OBSClosed(ErrorText) then Result := ErrorText
  else if not ValidateOBS(ErrorText) then Result := ErrorText;
end;

function InitializeUninstall: Boolean;
var
  ErrorText: String;
begin
  Result := OBSClosed(ErrorText);
  if not Result then MsgBox(ErrorText, mbError, MB_OK);
end;
