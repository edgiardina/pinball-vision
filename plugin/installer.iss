; Installer, also used by the plugin's own update button. Needs no administrator rights.
#ifndef Version
  #define Version "0.0.0"
#endif
; Tests pass their own id, so they don't touch the real entry under Installed apps
#ifndef Id
  #define Id "6E0C3C55-5B0A-4B63-9A57-2C3E1B8F4D21"
#endif
[Setup]
AppId={{{#Id}}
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
; OBS may be open again before an update gets here, and then it's using the old files. So the files go into "new" first,
; and Swap puts them in place. Windows lets us rename a file that's in use, but not overwrite it.
[Files]
Source: "dist\pinball-vision\*"; DestDir: "{app}\new"; Flags: recursesubdirs ignoreversion
[UninstallDelete]
Type: files; Name: "{app}\pinball-vision.dll"
Type: files; Name: "{app}\*.old*"
Type: files; Name: "{app}\data\*.old*"
Type: files; Name: "{app}\data\*.onnx"
Type: files; Name: "{app}\data\onnxruntime.dll"
Type: files; Name: "{app}\data\DirectML.dll"
Type: files; Name: "{app}\data\overlay.html"
Type: files; Name: "{app}\data\heatmap.html"
Type: files; Name: "{app}\data\*-LICENSE.txt"
Type: files; Name: "{app}\data\onnxruntime-ThirdPartyNotices.txt"
Type: files; Name: "{app}\data\text-models-NOTICE.txt"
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
  { An update can go ahead while OBS runs, it loads the new files the next time it starts }
  Result := (Pid > 0) or ObsClosed(WizardSilent());
end;

function Move(Source, Target: String): Boolean;
var
  I: Integer;
begin
  { OBS may be reading the file right now, so try for a few seconds }
  for I := 1 to 25 do begin
    Result := RenameFile(Source, Target);
    if Result then Exit;
    Sleep(200);
  end;
  Log('Could not rename ' + Source);
end;

procedure DeleteOld(Dir: String);
var
  F: TFindRec;
begin
  if FindFirst(Dir + '\*.old*', F) then
    try
      repeat DeleteFile(Dir + '\' + F.Name); until not FindNext(F);
    finally
      FindClose(F);
    end;
end;

procedure ListNew(Sub: String; Names: TStringList);
var
  F: TFindRec;
begin
  if FindFirst(ExpandConstant('{app}\new\') + Sub + '*', F) then
    try
      repeat
        if F.Attributes and FILE_ATTRIBUTE_DIRECTORY = 0 then Names.Add(Sub + F.Name)
        else if (F.Name <> '.') and (F.Name <> '..') then ListNew(Sub + F.Name + '\', Names);
      until not FindNext(F);
    finally
      FindClose(F);
    end;
end;

{ Puts all the new files in place, or none of them }
function Swap(): Boolean;
var
  App, Old: String;
  Names, Olds: TStringList;
  I, K: Integer;
begin
  App := ExpandConstant('{app}\');
  DeleteOld(App + 'data');
  DeleteOld(ExpandConstant('{app}'));
  ForceDirectories(App + 'data');
  Names := TStringList.Create;
  Olds := TStringList.Create;
  try
    ListNew('', Names);
    Result := Names.Count > 0;
    for I := 0 to Names.Count - 1 do begin
      Old := '';
      if FileExists(App + Names[I]) then begin
        K := 1;
        while FileExists(App + Names[I] + '.old' + IntToStr(K)) do K := K + 1;
        Old := App + Names[I] + '.old' + IntToStr(K);
        Result := Move(App + Names[I], Old);
        if not Result then Break;
      end;
      Olds.Add(Old);
      Result := Move(App + 'new\' + Names[I], App + Names[I]);
      if not Result then Break;
    end;
    if not Result then
      for I := Olds.Count - 1 downto 0 do begin
        if FileExists(App + Names[I]) then DeleteFile(App + Names[I]);
        if Olds[I] <> '' then Move(Olds[I], App + Names[I]);
      end;
  finally
    Names.Free;
    Olds.Free;
  end;
  DeleteOld(App + 'data');
  DeleteOld(ExpandConstant('{app}'));
  DelTree(App + 'new', True, True, True);
end;

procedure CurStepChanged(Step: TSetupStep);
begin
  if Step = ssInstall then DelTree(ExpandConstant('{app}\new'), True, True, True);
  if Step = ssPostInstall then
    if Swap() then Log('New files are in place')
    else begin
      Log('Could not replace the files, the old version is still there');
      SuppressibleMsgBox('Pinball Vision could not replace its files. Close OBS and try again.', mbError, MB_OK, IDOK);
    end;
end;

function InitializeUninstall(): Boolean;
begin
  Result := ObsClosed(UninstallSilent());
end;
