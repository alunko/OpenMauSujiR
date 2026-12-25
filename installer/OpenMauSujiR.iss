; OpenMauSujiR のインストーラー (Inno Setup 7)
; scripts\package.ps1 から呼び出す。StageDir、OutputDir、AppVer、BaseName、RepoDir を渡すこと
[Setup]
; AppId は更新と削除の目印。変えると別のアプリとして扱われる
AppId={{AA644E8D-5740-4D05-8C54-10CA4CA7B10A}
AppName=OpenMauSujiR
AppVersion={#AppVer}
AppVerName=OpenMauSujiR {#AppVer}
VersionInfoVersion={#AppVer}
AppCopyright=マウ筋: ピロ / OpenMauSuji: 435
; 管理者として動かしても、exeやDLLを差し替えられないように、Program Files に入れる。設定は本体が %APPDATA% に保存する
PrivilegesRequired=admin
; {userappdata} と {userstartup} は、アンインストールした本人の設定とショートカットを消すためだけに使う
UsedUserAreasWarning=no
DefaultDirName={autopf}\OpenMauSujiR
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; 起動中なら、利用者に終了を頼む
AppMutex=OpenMauSujiR_SingleInstance
; MauHook.dll は多くのアプリに読み込まれている。既定の yes では、それらを閉じるよう求めてしまう
CloseApplications=no
LicenseFile={#StageDir}\LICENSE.txt
SetupIconFile={#RepoDir}\MauSuji\MauSuji.ico
UninstallDisplayIcon={app}\OpenMauSujiR.exe
WizardStyle=modern
Compression=lzma2
SolidCompression=yes
OutputDir={#OutputDir}
OutputBaseFilename={#BaseName}

[Languages]
Name: "ja"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
ja.DeleteConfig=設定ファイル(config.xml)も削除しますか？%n%n「いいえ」を選ぶと残り、もう一度インストールしたときに引き継がれます。
en.DeleteConfig=Do you also want to delete your settings (config.xml)?%n%nChoose No to keep them for the next installation.
ja.DllLocked=MauHook.dll を置き換えられません。Windowsを再起動してから、もう一度実行してください。
en.DllLocked=MauHook.dll could not be replaced. Restart Windows and run Setup again.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#StageDir}\OpenMauSujiR.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\MauHook.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\OpenMauSuji.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\help.html"; DestDir: "{app}"; Flags: ignoreversion
; config.xml は入れない。初回は exe に内蔵の初期設定で動き、終了時に本体が作る

[Dirs]
Name: "{app}\plugins"

[Icons]
Name: "{autoprograms}\OpenMauSujiR"; Filename: "{app}\OpenMauSujiR.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\OpenMauSujiR"; Filename: "{app}\OpenMauSujiR.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\OpenMauSujiR.exe"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,OpenMauSujiR}"; Flags: nowait postinstall skipifsilent runasoriginaluser

[UninstallRun]
; 「管理者として開始」のタスクを消す
Filename: "{app}\OpenMauSujiR.exe"; Parameters: "/task:uninstall"; RunOnceId: "DeleteTasks"

[UninstallDelete]
Type: files; Name: "{app}\MauHook.dll.old*"
; 利用者が追加したプラグインも、中のフォルダごと消す
Type: filesandordirs; Name: "{app}\plugins"

[Code]
// MauHook.dll は本体の終了後も、他のアプリに読み込まれたまま残る。
// 使用中でも名前の変更と同じドライブ内の移動はできるので、消せなければ退避する。
function MoveAwayDll(const FileName, Dest: String): Boolean;
begin
  Result := not FileExists(FileName);
  if not Result then
    Result := DeleteFile(FileName);
  if not Result then
    Result := RenameFile(FileName, Dest + '.old' + GetDateTimeString('yyyymmddhhnnss', #0, #0));
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Dll: String;
begin
  Result := '';
  DelTree(ExpandConstant('{app}\MauHook.dll.old*'), False, True, False);
  Dll := ExpandConstant('{app}\MauHook.dll');
  if not MoveAwayDll(Dll, Dll) then
    Result := CustomMessage('DllLocked');
end;

// 本体の「サインイン時に自動で開始」が作ったショートカット。別の場所のものを指すものは消さない
procedure DeleteStartupLink;
var
  Link: String;
  Shell: Variant;
begin
  Link := ExpandConstant('{userstartup}\OpenMauSujiR.lnk');
  if not FileExists(Link) then
    Exit;
  try
    Shell := CreateOleObject('WScript.Shell');
    if CompareText(Shell.CreateShortcut(Link).TargetPath, ExpandConstant('{app}\OpenMauSujiR.exe')) = 0 then
      DeleteFile(Link);
  except
    Log('Startup link: ' + GetExceptionMessage);
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Config: String;
begin
  if CurUninstallStep = usUninstall then
  begin
    MoveAwayDll(ExpandConstant('{app}\MauHook.dll'), GetTempDir + 'MauHook.dll');
    DeleteStartupLink;
  end
  else if CurUninstallStep = usPostUninstall then
  begin
    // 画面を出さない削除では、設定を残す
    Config := ExpandConstant('{userappdata}\OpenMauSujiR\config.xml');
    if FileExists(Config) and (SuppressibleMsgBox(CustomMessage('DeleteConfig'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES) then
    begin
      DeleteFile(Config);
      RemoveDir(ExtractFileDir(Config));
    end;
  end;
end;
