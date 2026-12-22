; Installer, also used by the plugin's own update button. Needs no administrator rights.
#ifndef Version
  #define Version "0.0.0"
#endif
[Setup]
AppId={{6E0C3C55-5B0A-4B63-9A57-2C3E1B8F4D21}
AppName=Pinball Vision for OBS
AppVersion={#Version}
AppPublisher=Ed Giardina
AppPublisherURL=https://github.com/edgiardina/pinball-vision
VersionInfoVersion={#Version}
DefaultDirName={commonappdata}\obs-studio\plugins\pinball-vision
UsePreviousAppDir=no
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
LicenseFile=..\LICENSE
CloseApplications=no
SetupLogging=yes
OutputDir=dist
OutputBaseFilename=pinball-vision-setup
Compression=lzma2/fast
SolidCompression=yes
WizardStyle=modern
[Files]
Source: "dist\pinball-vision\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
[UninstallDelete]
Type: dirifempty; Name: "{app}\data"
Type: dirifempty; Name: "{app}"
[Messages]
FinishedLabelNoIcons=Pinball Vision is installed.%n%nOpen OBS, right-click your playfield source, select Filters, and add Pinball Vision below Effect Filters.
[Code]
function OpenProcess(Access: DWORD; Inherit: BOOL; Pid: DWORD): THandle; external 'OpenProcess@kernel32.dll stdcall';
function WaitForSingleObject(H: THandle; Ms: DWORD): DWORD; external 'WaitForSingleObject@kernel32.dll stdcall';
function CloseHandle(H: THandle): BOOL; external 'CloseHandle@kernel32.dll stdcall';

function ObsClosed(Quiet: Boolean): Boolean;
begin
  Result := True;
  while CheckForMutexes('OBSStudioCore') do
    if Quiet or (MsgBox('Close OBS, then click Retry.', mbInformation, MB_RETRYCANCEL) <> IDRETRY) then begin
      Result := False;
      Exit;
    end;
end;

function InitializeSetup(): Boolean;
var
  Pid: Integer;
  H: THandle;
begin
  Pid := StrToIntDef(ExpandConstant('{param:WAITFOR|0}'), 0);
  if Pid > 0 then begin
    { The plugin started us while OBS was closing }
    H := OpenProcess($100000, False, Pid);
    if H <> 0 then begin
      WaitForSingleObject(H, 120000);
      CloseHandle(H);
    end;
  end;
  Result := ObsClosed(WizardSilent());
end;

function InitializeUninstall(): Boolean;
begin
  Result := ObsClosed(UninstallSilent());
end;
