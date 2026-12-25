# 設定画面を1ページずつ画像にする。マウスは動かさない。利用者のOpenMauSujiRが起動中でも使える
# 使い方: pwsh -File scripts\capture-settings.ps1 [-Theme both|dark|light]   (dark は今のWindowsの配色。先に build.ps1 -NoDeploy)
# 出力: x64\Preview\<配色>\*.png
param([ValidateSet('both', 'dark', 'light')][string]$Theme = 'both')
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
# 場所を毎回変えると、フックを登録できるDLLの数の上限に近づく。必ず同じフォルダを使う
$base = Join-Path $repo 'x64\Preview'
$themes = if ($Theme -eq 'both') { 'dark', 'light' } else { @($Theme) }

function Copy-App([string]$From, [string]$To) {
    New-Item -ItemType Directory -Force $To | Out-Null
    # 二重起動の判定に使う名前だけを変えた写しにする。同じ長さで置き換える
    $latin = [Text.Encoding]::Latin1
    $old = $latin.GetString([Text.Encoding]::Unicode.GetBytes('OpenMauSujiR_SingleInstance'))
    $new = $latin.GetString([Text.Encoding]::Unicode.GetBytes('OpenMauSujiT_SingleInstance'))
    $exe = $latin.GetString([IO.File]::ReadAllBytes((Join-Path $From 'OpenMauSujiR.exe')))
    if (-not $exe.Contains($old)) { throw '二重起動の判定に使う名前が見つかりません' }
    [IO.File]::WriteAllBytes((Join-Path $To 'Preview.exe'), $latin.GetBytes($exe.Replace($old, $new)))
    Get-ChildItem $To -Filter 'MauHook.dll.old*' | Remove-Item -Force -ErrorAction Ignore
    $dll = Join-Path $To 'MauHook.dll'
    if (Test-Path $dll) { try { Remove-Item $dll -Force -ErrorAction Stop } catch { Rename-Item $dll ('MauHook.dll.old' + (Get-Date -Format 'yyyyMMddHHmmss')) } }
    Copy-Item (Join-Path $From 'MauHook.dll') $dll
}

if ('light' -in $themes) {
    $src = Join-Path $base 'src'
    New-Item -ItemType Directory -Force $src | Out-Null
    Copy-Item "$repo\MauSuji", "$repo\MauHook", "$repo\MauSuji.sln" $src -Recurse -Force
    # いつも明るい配色になる版を、写しの中だけで作る
    $dark = Join-Path $src 'MauSuji\DarkMode.cpp'
    $t = [IO.File]::ReadAllText($dark)
    if (-not $t.Contains('#ifdef DARKMODE_TEST_LIGHT')) { throw 'DARKMODE_TEST_LIGHT が見つかりません' }
    [IO.File]::WriteAllText($dark, $t.Replace('#ifdef DARKMODE_TEST_LIGHT', '#if 1'), (New-Object Text.UTF8Encoding $true))
    (Get-Item $dark).LastWriteTime = Get-Date
    $vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    & "$vs\MSBuild\Current\Bin\MSBuild.exe" "$src\MauSuji.sln" /p:Configuration=Release /p:Platform=x64 /nologo /v:quiet /nr:false | Out-Null
    if ($LASTEXITCODE -ne 0) { throw '明るい配色の版をビルドできませんでした' }
    Copy-App "$src\x64\Release" "$base\light"
}
if ('dark' -in $themes) { Copy-App "$repo\x64\Release" "$base\dark" }

Add-Type -AssemblyName System.Drawing.Common
Add-Type -ReferencedAssemblies System.Drawing.Common, System.Drawing.Primitives, System.Threading.Thread, System.Runtime.InteropServices, Microsoft.Win32.Primitives, System.Private.Windows.GdiPlus, System.Private.Windows.Core -IgnoreWarnings @'
using System; using System.Drawing; using System.Runtime.InteropServices; using System.Text; using System.Threading;
public static class Ui {
  delegate bool EnumProc(IntPtr h, IntPtr l);
  [StructLayout(LayoutKind.Sequential)] struct RECT { public int L, T, R, B; }
  [DllImport("user32")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr v);
  [DllImport("user32")] static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32")] static extern bool EnumChildWindows(IntPtr h, EnumProc p, IntPtr l);
  [DllImport("user32")] static extern int GetWindowThreadProcessId(IntPtr h, out int pid);
  [DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32")] static extern int GetDlgCtrlID(IntPtr h);
  [DllImport("user32")] static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  public static IntPtr Find(int pid, string cls, bool visible, params IntPtr[] except) {
    for (int i = 0; i < 250; i++) {
      IntPtr found = IntPtr.Zero;
      EnumWindows((h, l) => { int p; GetWindowThreadProcessId(h, out p); var c = new StringBuilder(64); GetClassName(h, c, 64);
        if (p == pid && Array.IndexOf(except, h) < 0 && (!visible || IsWindowVisible(h)) && c.ToString() == cls) { found = h; return false; } return true; }, IntPtr.Zero);
      if (found != IntPtr.Zero) { Thread.Sleep(350); return found; }
      Thread.Sleep(20);
    }
    throw new Exception("window not found: " + cls);
  }
  public static IntPtr Child(IntPtr d, int id) { IntPtr r = IntPtr.Zero; EnumChildWindows(d, (h, l) => { if (GetDlgCtrlID(h) == id) { r = h; return false; } return true; }, IntPtr.Zero); return r; }
  public static void Shot(IntPtr h, string file) { RECT r; GetWindowRect(h, out r); using (var b = new Bitmap(r.R - r.L, r.B - r.T)) { using (var g = Graphics.FromImage(b)) { IntPtr dc = g.GetHdc(); PrintWindow(h, dc, 2); g.ReleaseHdc(dc); } b.Save(file); } }
}
'@
[void][Ui]::SetThreadDpiAwarenessContext([IntPtr]::new(-4))
$zero = [IntPtr]::Zero
$resource = Get-Content (Join-Path $repo 'MauSuji\resource.h') -Raw
function Id([string]$Name) { if ($resource -match "(?m)^#define $Name\s+(\d+)") { [IntPtr]::new([int]$Matches[1]) } else { throw "$Name がありません" } }

function Press([IntPtr]$Dialog, [string]$Name) { [void][Ui]::PostMessage([Ui]::Child($Dialog, (Id $Name)), 0xF5, $zero, $zero) }
function Close-Dialog([IntPtr]$Dialog) { [void][Ui]::PostMessage($Dialog, 0x111, [IntPtr]::new(2), $zero); Start-Sleep -Milliseconds 300 }

foreach ($t in $themes) {
    $dir = Join-Path $base $t
    Get-ChildItem $dir -Filter *.png | Remove-Item
    # 利用者の設定は使わない。RunElevated を書かないとUACの確認が出て止まる
    [IO.File]::WriteAllText("$dir\preview.xml", '<?xml version="1.0" encoding="UTF-8"?><Config><Main IniVersion="11" TaskTrayIcon="0" RunElevated="0" WheelRedirect="1"></Main><Targets><Target ClassName="Default"></Target></Targets></Config>')
    $p = Start-Process "$dir\Preview.exe" -ArgumentList "/restart /I:`"$dir\preview.xml`"" -WorkingDirectory $dir -PassThru
    $main = $zero
    try {
        $main = [Ui]::Find($p.Id, 'OpenMauSujiR', $false, $zero)
        [void][Ui]::PostMessage($main, 0x111, (Id 'IDM_SHOWDIALOG'), $zero)
        $dialog = [Ui]::Find($p.Id, '#32770', $true, $zero)
        [void][Ui]::PostMessage([Ui]::Child($dialog, (Id 'IDC_BUTTON_TARGETADD')), 0xF5, $zero, $zero)
        $target = [Ui]::Find($p.Id, '#32770', $true, $dialog)
        [Ui]::Shot($target, "$dir\target.png")
        Close-Dialog $target
        # アクション設定、そこから開く「描いて入力」と「コマンド設定」
        Press $dialog 'IDC_BUTTON_ACTIONADD'
        $action = [Ui]::Find($p.Id, '#32770', $true, $dialog)
        [Ui]::Shot($action, "$dir\action.png")
        Press $action 'IDC_BUTTON_DRAWGESTURE'
        $draw = [Ui]::Find($p.Id, '#32770', $true, $dialog, $action)
        [Ui]::Shot($draw, "$dir\draw.png")
        Close-Dialog $draw
        Press $action 'IDC_BUTTON_COMMANDADD'
        $command = [Ui]::Find($p.Id, '#32770', $true, $dialog, $action)
        # CB_SETCURSEL と CBN_SELCHANGE で「画面の割合で配置」を選ぶ
        $combo = [Ui]::Child($command, (Id 'IDC_COMBO_COMMAND'))
        [void][Ui]::SendMessage($combo, 0x14E, [IntPtr]::new(10), $zero)
        [void][Ui]::SendMessage($command, 0x111, [IntPtr]::new(0x10000 + [int](Id 'IDC_COMBO_COMMAND')), $combo)
        Start-Sleep -Milliseconds 300
        [Ui]::Shot($command, "$dir\command.png")
        Close-Dialog $command
        Close-Dialog $action
        Press $dialog 'IDC_BUTTON_DIAGNOSIS'
        $diagnosis = [Ui]::Find($p.Id, '#32770', $true, $dialog)
        Start-Sleep -Milliseconds 700
        [Ui]::Shot($diagnosis, "$dir\diagnosis.png")
        Close-Dialog $diagnosis
        [void][Ui]::PostMessage($dialog, 0x111, (Id 'IDC_BUTTON_VERSION'), $zero)
        $version = [Ui]::Find($p.Id, '#32770', $true, $dialog)
        [Ui]::Shot($version, "$dir\version.png")
        Close-Dialog $version
        # 左の一覧 (TVM_GETNEXTITEM、TVM_SELECTITEM) でページを切り替える
        $tree = [Ui]::Child($dialog, 1175)
        $item = [Ui]::SendMessage($tree, 0x110A, $zero, $zero)
        foreach ($page in '1-gesture', '2-general', '3-navi', '4-sensitivity', '5-trail') {
            if ($item -eq $zero) { throw "ページがありません: $page" }
            [void][Ui]::SendMessage($tree, 0x110B, [IntPtr]::new(9), $item)
            Start-Sleep -Milliseconds 300
            [Ui]::Shot($dialog, "$dir\$page.png")
            $item = [Ui]::SendMessage($tree, 0x110A, [IntPtr]::new(1), $item)
        }
        [void][Ui]::PostMessage($dialog, 0x111, [IntPtr]::new(2), $zero)
        Start-Sleep -Milliseconds 300
    }
    finally {
        if ($main -ne $zero) { [void][Ui]::PostMessage($main, 0x10, $zero, $zero) }
        if (-not $p.WaitForExit(5000)) { Stop-Process -Id $p.Id -Force }
    }
    (Get-ChildItem $dir -Filter *.png).FullName
}
