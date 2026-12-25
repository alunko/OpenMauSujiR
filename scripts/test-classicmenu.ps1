# 「エクスプローラーの右クリックで旧メニューを開く」の動作テスト。試験用のフォルダをエクスプローラーで開き、右クリックで出たメニューの種類を調べる
# 使い方: powershell -ExecutionPolicy Bypass -File scripts\test-classicmenu.ps1 [-Only <見出しの一部>]   (-Only: 見出しが合う組だけを動かす)
# 注意: 約1分半マウスカーソルが動く。OpenMauSujiR と元の MauSuji を終了した状態で実行すること。Windows 11 専用
param([string]$Only)
$ErrorActionPreference = 'Stop'
if (Get-Process OpenMauSujiR, MauSuji -ErrorAction SilentlyContinue) { throw 'OpenMauSujiR か MauSuji が実行中です。終了してから実行してください' }
$exe = Join-Path (Split-Path $PSScriptRoot -Parent) 'x64\Release\OpenMauSujiR.exe'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Windows.Forms
Add-Type @'
using System; using System.Collections.Generic; using System.Runtime.InteropServices; using System.Text;
public static class N {
 [StructLayout(LayoutKind.Sequential)] public struct MI{public int dx,dy,data;public uint flags,time;public IntPtr extra;}
 [StructLayout(LayoutKind.Sequential)] public struct KI{public ushort vk,scan;public uint flags,time;public IntPtr extra;}
 [StructLayout(LayoutKind.Explicit)] public struct U{[FieldOffset(0)]public MI mi;[FieldOffset(0)]public KI ki;}
 [StructLayout(LayoutKind.Sequential)] public struct INPUT{public uint type;public U u;}
 [DllImport("user32")] static extern uint SendInput(uint n,INPUT[] i,int s);
 [DllImport("user32")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
 [DllImport("user32")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32")] public static extern short GetAsyncKeyState(int k);
 [StructLayout(LayoutKind.Sequential)] public struct PT{public int x,y;}
 [DllImport("user32")] static extern IntPtr WindowFromPoint(PT p);
 [DllImport("user32")] public static extern bool SetWindowPos(IntPtr h,IntPtr a,int x,int y,int w,int c,uint f);
 [DllImport("user32")] static extern IntPtr GetAncestor(IntPtr h,uint f);
 [DllImport("user32")] public static extern IntPtr GetForegroundWindow();
 public static bool On(IntPtr h,int x,int y){return GetAncestor(WindowFromPoint(new PT{x=x,y=y}),2)==h;}
 [DllImport("user32")] static extern IntPtr GetParent(IntPtr h);
 [DllImport("user32",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32")] static extern bool IsWindowVisible(IntPtr h);
 delegate bool E(IntPtr h,IntPtr l); [DllImport("user32")] static extern bool EnumWindows(E e,IntPtr l);
 public static string Cls(IntPtr h){var s=new StringBuilder(128);GetClassName(h,s,128);return s.ToString();}
 public static string Chain(int x,int y){var r="";for(var h=WindowFromPoint(new PT{x=x,y=y});h!=IntPtr.Zero;h=GetParent(h))r+=Cls(h)+" < ";return r;}
 public static HashSet<string> Vis(){var r=new HashSet<string>();EnumWindows((h,l)=>{if(IsWindowVisible(h))r.Add(h+":"+Cls(h));return true;},IntPtr.Zero);return r;}
 [DllImport("user32")] static extern int GetSystemMetrics(int i);
 public static void MoveTo(int x,int y){int l=GetSystemMetrics(76),t=GetSystemMetrics(77),w=GetSystemMetrics(78),h=GetSystemMetrics(79);var i=new INPUT();i.u.mi.flags=0xC001;
  i.u.mi.dx=(int)(((long)(x-l)*65536+w-1)/w);i.u.mi.dy=(int)(((long)(y-t)*65536+h-1)/h);SendInput(1,new[]{i},Marshal.SizeOf(typeof(INPUT)));}
 // S+ S- = Shift, R+ R- = right, L+ L-, M = mask key, X = esc
 public static void Send(string q){var a=new List<INPUT>();foreach(var t in q.Split(' ')){var i=new INPUT();switch(t){
  case "R+":i.u.mi.flags=8;break;case "R-":i.u.mi.flags=16;break;case "W":i.u.mi.flags=0x800;i.u.mi.data=120;break;case "H":i.u.mi.flags=0x1000;i.u.mi.data=120;break;
  case "L+":i.u.mi.flags=2;break;case "L-":i.u.mi.flags=4;break;
  default:i.type=1;i.u.ki.vk=(ushort)(t[0]=='S'?0xA0:0x1B);i.u.ki.scan=(ushort)(t[0]=='S'?0x2A:1);if(t[1]=='-')i.u.ki.flags=2;break;}a.Add(i);}
  SendInput((uint)a.Count,a.ToArray(),Marshal.SizeOf(typeof(INPUT)));}
}
'@
[void][N]::SetProcessDpiAwarenessContext([IntPtr](-4))
$id = 'classicmenu-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
$tmp = Join-Path ([IO.Path]::GetTempPath()) $id
$dir = Join-Path $tmp 'files'
New-Item -ItemType Directory (Join-Path $dir 'z') -Force | Out-Null
foreach ($n in 'a', 'b', 'c') { [IO.File]::WriteAllText((Join-Path $dir "$n.txt"), 'x') }
$sh = New-Object -ComObject Shell.Application
$old = [Windows.Forms.Cursor]::Position
$h = [IntPtr]::Zero
$ng = 0
function Point([string]$Name) {
    $ae = [Windows.Automation.AutomationElement]::FromHandle($h)
    foreach ($e in $ae.FindAll('Descendants', (New-Object Windows.Automation.PropertyCondition([Windows.Automation.AutomationElement]::ControlTypeProperty, [Windows.Automation.ControlType]::ListItem)))) {
        if ($e.Current.Name -in $Name, "$Name.txt") { $r = $e.Current.BoundingRectangle; return [int]($r.X + 40), [int]($r.Y + $r.Height / 2) }
    }
    throw "項目が見つからない: $Name"
}
# 別の窓を操作しないよう、カーソルの下が試験用の窓でなければ止める
function MoveOn([string]$Name) { $p = Point $Name; [N]::MoveTo($p[0], $p[1]); Start-Sleep -Milliseconds 150; if (-not [N]::On($h, $p[0], $p[1])) { throw '試験用の窓が手前にない' } }
function Selected { @($w.Document.SelectedItems() | ForEach-Object { $_.Name -replace '\.txt$' }) -join ',' }
function Check([string]$Name, [string]$Expected, [scriptblock]$Action) {
    MoveOn 'a'; [N]::Send('L+'); [N]::Send('L-'); Start-Sleep -Milliseconds 700
    if ([N]::GetForegroundWindow() -ne $h) { throw '試験用の窓が使用中でない' }
    MoveOn 'c'
    $before = [N]::Vis()
    & $Action
    # 旧メニューは、初めて開くときに時間がかかることがある
    $limit = if ($Expected -like 'なし*') { 1200 } else { 5000 }
    $watch = [Diagnostics.Stopwatch]::StartNew()
    do {
        Start-Sleep -Milliseconds 200
        $new = @([N]::Vis() | Where-Object { -not $before.Contains($_) }) -join ' '
    } while ($new -notmatch '#32768|PopupWindowSiteBridge' -and $watch.ElapsedMilliseconds -lt $limit)
    $ms = $watch.ElapsedMilliseconds
    Start-Sleep -Milliseconds 300
    $kind = if ($new -match '#32768') { '旧' } elseif ($new -match 'PopupWindowSiteBridge') { '新' } else { 'なし' }
    $sel = Selected
    1..2 | ForEach-Object { [N]::Send('X+ X-'); Start-Sleep -Milliseconds 300 }
    $stuck = ([N]::GetAsyncKeyState(0x10) -lt 0) -or ([N]::GetAsyncKeyState(2) -lt 0)
    if ("$kind $sel" -eq $Expected -and -not $stuck) { "OK  $Name ($ms ms)" } else { "NG  $Name : メニュー=$kind 選択=$sel 期待=$Expected 押されたまま=$stuck"; $script:ng++ }
}
function RClick { [N]::Send('R+'); Start-Sleep -Milliseconds 60; [N]::Send('R-') }
function ShiftRClick { [N]::Send('S+'); Start-Sleep -Milliseconds 60; RClick; Start-Sleep -Milliseconds 500; [N]::Send('S-') }
function Drag([int]$dx, [int]$dy) { $p = Point 'c'; [N]::Send('R+'); Start-Sleep -Milliseconds 60; 1..12 | ForEach-Object { [N]::MoveTo($p[0] + [int]($dx * $_ / 12), $p[1] + [int]($dy * $_ / 12)); Start-Sleep -Milliseconds 25 }; Start-Sleep -Milliseconds 200; [N]::Send('R-') }
function Run([string]$Label, [int]$Classic, [string]$Actions, [scriptblock]$Tests, [int]$HookType = 1) {
    if ($Only -and -not $Label.Contains($Only)) { return }
    "-- $Label"
    # F13=124 を送るだけのアクション。RunElevated を書かないとUACの確認が出て止まる
    [IO.File]::WriteAllText("$tmp\config.xml", "<?xml version=`"1.0`" encoding=`"UTF-8`"?><Config><Main IniVersion=`"11`" TaskTrayIcon=`"0`" RunElevated=`"0`" GestureTimeOut=`"500`" DefaultHookType=`"$HookType`" ClassicMenu=`"$Classic`"></Main><Navi NaviType=`"0`"></Navi><Targets><Target ClassName=`"Default`">$Actions</Target></Targets></Config>")
    $p = Start-Process $exe -ArgumentList "/I:`"$tmp\config.xml`"" -WorkingDirectory $tmp -PassThru
    try { Start-Sleep 1; if ($p.HasExited) { throw '起動直後に終了した' }; & $Tests } finally { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; $p.WaitForExit() } }
}
try {
    $known = @($sh.Windows() | ForEach-Object { $_.HWND })
    Start-Process explorer.exe "`"$dir`""
    $w = $null
    for ($i = 0; $i -lt 50 -and -not $w; $i++) { Start-Sleep -Milliseconds 200; $w = $sh.Windows() | Where-Object { $_.HWND -notin $known -and $_.LocationURL -like "*$id*" } | Select-Object -First 1 }
    if (-not $w) { throw '試験用の窓が開かない' }
    $h = [IntPtr]$w.HWND
    Start-Sleep 1
    [void][N]::SetWindowPos($h, [IntPtr](-1), 0, 0, 0, 0, 0x43); [void][N]::SetForegroundWindow($h); Start-Sleep -Milliseconds 500

    $left = '<Action Gesture="3" Gesture_0="13"><Command Case="10" CommandTarget="0" Wait="0" Key="124"></Command></Action>'
    $basic = {
        Check '右クリックで旧メニュー' '旧 c' { RClick }
        Check 'Shift+右クリックで新しいメニュー' '新 c' { ShiftRClick }
        Check 'もう一度右クリックしても旧メニュー' '旧 c' { RClick }
    }
    Run 'オン、右ボタンのジェスチャーあり' 1 $left { & $basic; Check 'ジェスチャーではメニューが出ない' 'なし a' { Drag -200 0 } }
    Run 'オン、ジェスチャーの登録なし' 1 '' {
        & $basic
        Check '長押しは新しいメニュー' '新 c' { [N]::Send('R+'); Start-Sleep -Milliseconds 800; [N]::Send('R-') }
        # 押したまま別の操作をしても、右クリックを失わず、その後のボタンも使える
        foreach ($k in @('縦', 'W'), @('横', 'H')) { Check "右ボタン+$($k[0])ホイールの後もメニューが出る" '新 c' { [N]::Send('R+'); Start-Sleep -Milliseconds 60; [N]::Send($k[1]); Start-Sleep -Milliseconds 60; [N]::Send('R-') } }
        Check 'その後も右クリックで旧メニュー' '旧 c' { RClick }
        $z = Point 'z'; $c = Point 'c'
        Check '右ドラッグが使える(移動とコピーのメニュー)' '旧 c' { Drag ($z[0] - $c[0]) ($z[1] - $c[1]) }
    }
    Run 'オン、元のメッセージを送る設定' 1 $left { & $basic } 0
    $click = '<Action Gesture="3"><Command Case="10" CommandTarget="0" Wait="0" Key="124"></Command></Action>'
    Run 'オン、元のメッセージを送る設定、右クリックにもアクション' 1 ($left + $click) { Check 'メニューがなくならない' '新 c' { RClick } } 0
    Run 'オン、コマンドが空の右クリックの登録' 1 '<Action Gesture="3"></Action>' { Check '右クリックで旧メニュー' '旧 c' { RClick } }
    Run 'オン、右ボタンのジェスチャーあり、横ホイール' 1 $left {
        Check '登録のない横ホイールではメニューが出ない' 'なし a' { [N]::Send('R+'); Start-Sleep -Milliseconds 60; [N]::Send('H'); Start-Sleep -Milliseconds 60; [N]::Send('R-') }
        Check 'その後も右クリックが使える' '旧 c' { RClick }
    }
    Run 'オフ' 0 $left {
        Check '右クリックで新しいメニュー' '新 c' { RClick }
        Check 'Shift+右クリックで旧メニュー' '旧 c' { ShiftRClick }
    }
}
finally {
    [N]::Send('S- R-')
    if ($h -ne [IntPtr]::Zero) { [void][N]::PostMessage($h, 0x10, [IntPtr]::Zero, [IntPtr]::Zero) }
    [Windows.Forms.Cursor]::Position = $old
    Start-Sleep 1
    Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
if ($ng) { 'FAILED'; exit 1 } else { 'ALL PASSED' }
