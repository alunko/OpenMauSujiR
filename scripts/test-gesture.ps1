# OpenMauSujiR.exe の動作テスト。テスト用ウィンドウの上でマウス操作を合成し、届いたメッセージを調べる。
# 使い方: powershell -File scripts\test-gesture.ps1 [-Exe <OpenMauSujiR.exe>]
# 注意: 数秒間マウスカーソルが動く。OpenMauSujiR と元の MauSuji を終了した状態で実行すること。
param(
    [string]$Exe,
    [ValidateSet('all', 'basic', 'commands', 'replay', 'features')][string]$Part = 'all',  # commands: コマンドの待ち時間だけ、replay: クリックの送り直しだけ、features: 割合での配置、ジェスチャー診断、描いて入力だけ
    [string]$HostRole,  # 内部用: テスト用ウィンドウを出す側として動くときに指定する
    [switch]$CommandWait,  # 内部用: コマンドの待ち時間の確認
    [switch]$Features,  # 内部用: 割合での配置、ジェスチャー診断、描いて入力の確認
    [switch]$Replay,  # 内部用: クリックの送り直しの確認
    [switch]$IgnoreScroll  # 内部用: 「スクロールのフックを一切しない」設定での確認
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root 'x64\Release\OpenMauSujiR.exe' }

if (-not $HostRole) {
    if (Get-Process OpenMauSujiR, MauSuji -ErrorAction SilentlyContinue) { throw 'OpenMauSujiR か MauSuji が実行中です。終了してから実行してください' }
    # 利用者の設定に触れないよう、一時フォルダに置いたテスト専用の設定で動かす
    # exeとDLLはコピーしない。フックDLLを登録できる場所の数はWindows全体で限られ、毎回違う場所から動かすと、サインアウトまで新しいフックを登録できなくなる
    $Exe = (Resolve-Path $Exe).ProviderPath
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ('mausuji-test-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory $tmp | Out-Null
    # F7=118: 右ドラッグ左、F8=119: 右ボタン+ホイール上、F9=120: Alt+右ドラッグ左、F11=122: Win+右ドラッグ左、F6=117: X1ホールド
    $xml = @'
<?xml version="1.0" encoding="UTF-8"?>
<Config>
  <Main IniVersion="11" TaskTrayIcon="0" GestureDirection="4" DefaultHookType="1" ClickWait="50" CheckInterval="50" GestureSensitivity="50" GestureTimeOut="500" GestureStartSensitivity="30" CursorChange="1" IgnoreScroll="@IGNORE@" RunElevated="0"></Main>
  <Navi NaviType="0"></Navi>
  <MouseGestureTrail Enable="1" Width="3" Color="255" DrawMode="0"></MouseGestureTrail>
  <Targets>
    <Target Number="1" Succession="0" HookType="1" FreeScroll="0" FileName="powershell.exe">
      <Action Modifier="8" Gesture="3" Gesture_0="13" Comment="alt"><Command Case="10" CommandTarget="0" Wait="0" Key="120"></Command></Action>
      <Action Modifier="16" Gesture="3" Gesture_0="13" Comment="win"><Command Case="10" CommandTarget="0" Wait="0" Key="122"></Command></Action>
      <Action Gesture="4" Gesture_0="19" Comment="hold"><Command Case="10" CommandTarget="0" Wait="0" Key="117"></Command></Action>
      <Action Gesture="3" Gesture_0="13" Comment="left"><Command Case="10" CommandTarget="0" Wait="0" Key="118"></Command></Action>
      <Action Gesture="3" Gesture_0="21" Comment="wheel"><Command Case="10" CommandTarget="0" Wait="0" Key="119"></Command></Action>
    </Target>
    <Target ClassName="Default"></Target>
  </Targets>
</Config>
'@
    # 待ち時間のテスト用。F7=118(1.5秒待つ) F8=119 F5=116 F6=117 F9=120 F11=122 F13=124
    # Case 11: 押し続ける、12: 離す、65: その場でスクロール、95: ブレークポイント、96: アクション終了後に実行
    $commandXml = $xml -replace '(?s)(<Target Number="1"[^>]*>).*?</Target>', @'
$1
      <Action Gesture="3" Gesture_0="13" Comment="wait"><Command Case="10" CommandTarget="0" Wait="1500" Key="118"></Command></Action>
      <Action Gesture="3" Gesture_0="14" Comment="next"><Command Case="10" CommandTarget="0" Wait="0" Key="119"></Command></Action>
      <Action Gesture="3" Gesture_0="12" Comment="break"><Command Case="10" CommandTarget="0" Wait="0" Key="116"></Command><Command Case="95" CommandTarget="0"></Command><Command Case="10" CommandTarget="0" Wait="0" Key="117"></Command></Action>
      <Action Gesture="3" Gesture_0="11" Comment="hold key"><Command Case="11" CommandTarget="0" Wait="0" Key="124"></Command><Command Case="10" CommandTarget="0" Wait="8000" Key="119"></Command><Command Case="12" CommandTarget="0" Wait="0" Key="124"></Command></Action>
      <Action Gesture="3" Gesture_0="21" Comment="finish"><Command Case="10" CommandTarget="0" Wait="0" Key="120"></Command><Command Case="96" CommandTarget="0"></Command><Command Case="10" CommandTarget="0" Wait="0" Key="122"></Command></Action>
      <Action Gesture="4" Gesture_0="13" Comment="late scroll"><Command Case="65" CommandTarget="0" Wait="300" Key="656360"></Command></Action>
      <Action Gesture="5" Comment="scroll"><Command Case="65" CommandTarget="0" Wait="0" Key="656360"></Command></Action>
    </Target>
'@
    # クリックの送り直しのテスト用。X2のクリックでF12=123。動かした後のタイムアウトも使う
    $replayXml = $xml.Replace('TaskTrayIcon="0"', 'TaskTrayIcon="0" TimeOutType="1"') -replace '(<Target Number="1"[^>]*>)', @'
$1
      <Action Gesture="5" Comment="click"><Command Case="10" CommandTarget="0" Wait="0" Key="123"></Command></Action>
      <Action Gesture="5" Gesture_0="13" Comment="x2 left"><Command Case="10" CommandTarget="0" Wait="0" Key="118"></Command></Action>
'@
    # Case 43: 画面の割合で配置。Key = 左 + 上*256 + 幅*65536 + 高さ*16777216。上はわざと正しくない値にする
    $featureXml = $xml -replace '(?s)(<Target Number="1"[^>]*>).*?</Target>', @'
$1
      <Action Gesture="3" Gesture_0="13" Comment="left half"><Command Case="43" CommandTarget="0" Wait="0" Key="1680998400"></Command></Action>
      <Action Gesture="3" Gesture_0="14" Comment="center third"><Command Case="43" CommandTarget="0" Wait="0" Key="1679949857"></Command></Action>
      <Action Gesture="3" Gesture_0="11" Comment="bad ratio"><Command Case="43" CommandTarget="0" Wait="0" Key="-1"></Command></Action>
      <Action Modifier="2" Gesture="3" Gesture_0="12" Comment="ctrl only"><Command Case="10" CommandTarget="0" Wait="0" Key="118"></Command></Action>
    </Target>
'@
    $runs = @()
    if ($Part -in 'all', 'basic') { $runs += @{ Ignore = 0; Bits = 64, 32; Xml = $xml; Switch = $null }, @{ Ignore = 1; Bits = @(64); Xml = $xml; Switch = '-IgnoreScroll' } }
    if ($Part -in 'all', 'replay') { $runs += @{ Ignore = 0; Bits = @(64); Xml = $replayXml; Switch = '-Replay' } }
    if ($Part -in 'all', 'commands') { $runs += @{ Ignore = 0; Bits = @(64); Xml = $commandXml; Switch = '-CommandWait' } }
    if ($Part -in 'all', 'features') { $runs += @{ Ignore = 0; Bits = @(64); Xml = $featureXml; Switch = '-Features' } }
    $failed = 0
    try {
        foreach ($run in $runs) {
            [IO.File]::WriteAllText((Join-Path $tmp 'config.xml'), $run.Xml.Replace('@IGNORE@', "$($run.Ignore)"), (New-Object Text.UTF8Encoding $false))
            $p = Start-Process $Exe -ArgumentList ('/I:"' + (Join-Path $tmp 'config.xml') + '"') -WorkingDirectory $tmp -PassThru
            try {
                Start-Sleep 1
                if ($p.HasExited) { throw "起動直後に終了しました (exit $($p.ExitCode))" }
                foreach ($bits in $run.Bits) {
                    $dir = if ($bits -eq 64) { if ([Environment]::Is64BitProcess) { 'System32' } else { 'Sysnative' } } else { 'SysWOW64' }
                    $ps = "$env:windir\$dir\WindowsPowerShell\v1.0\powershell.exe"
                    & $ps -NoProfile -ExecutionPolicy Bypass -STA -File $PSCommandPath -HostRole $bits $($run.Switch)
                    if ($LASTEXITCODE -ne 0) { $failed++ }
                }
                if ($p.HasExited -and $run.Switch -notin '-CommandWait', '-Features') { 'NG  テスト中にOpenMauSujiRが終了した'; $failed++ }
                if ($run.Switch -eq '-Features') {
                    # ふつうに終了すると設定を保存する。新しいコマンドが、読み込みと保存で消えないこと
                    [void]$p.WaitForExit(5000)
                    if ($p.HasExited -and (Get-Content (Join-Path $tmp 'config.xml') -Raw) -match 'Case="43"[^>]*Key="1680998400"') { 'OK  「画面の割合で配置」が設定ファイルに保存される' } else { 'NG  「画面の割合で配置」が設定ファイルに保存されない'; $failed++ }
                }
            }
            finally { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; $p.WaitForExit() } }
        }
    }
    finally {
        Start-Sleep 1
        Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
    if ($failed) { 'FAILED'; exit 1 } else { 'ALL PASSED'; exit 0 }
}

# ---- ここからテスト用ウィンドウ側 ----
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -ReferencedAssemblies System.Windows.Forms, System.Drawing @'
using System; using System.Collections.Generic; using System.Runtime.InteropServices; using System.Windows.Forms;
public class TestForm : Form {
  public List<string> Log = new List<string>();
  public int DownX, UpX;  // 右ボタンの押下と解放が届いた位置
  protected override void WndProc(ref Message m) {
    switch (m.Msg) {
      case 0x201: Log.Add("LDOWN"); break; case 0x202: Log.Add("LUP"); break;
      case 0x204: Log.Add("RDOWN"); DownX = (short)(m.LParam.ToInt64() & 0xFFFF); break; case 0x205: Log.Add("RUP"); UpX = (short)(m.LParam.ToInt64() & 0xFFFF); break;
      case 0x207: Log.Add("MDOWN"); break; case 0x208: Log.Add("MUP"); break;
      case 0x20B: Log.Add("XDOWN"); break; case 0x20C: Log.Add("XUP"); break;
      case 0x206: Log.Add("RDBL"); break; case 0x20D: Log.Add("XDBL"); break;
      case 0x20A: Log.Add("WHEEL"); break;
      case 0xA5: Log.Add("NCRUP"); return;  // 題名の上のメニューが開くと、操作待ちで止まる
      case 0x115: if (!Log.Contains("VSCROLL")) Log.Add("VSCROLL"); break;
      // Winキー自体と、打ち消し用の空のキーは記録しない
      case 0x100: if ((int)m.WParam != 0x5B && (int)m.WParam != 0xE8) Log.Add("KEY" + m.WParam); break;
      case 0x104: if ((int)m.WParam != 0x12 && (int)m.WParam != 0xE8) Log.Add("SYSKEY" + m.WParam); break;
      // Altを離してメニューが開いた。そのまま渡すと操作待ちになる
      case 0x112: if (((int)m.WParam & 0xFFF0) == 0xF100) { Log.Add("MENU"); return; } break;
    }
    base.WndProc(ref m);
  }
}
public static class Native {
  [StructLayout(LayoutKind.Sequential)] public struct MI { public int dx, dy; public int data; public uint flags, time; public IntPtr extra; }
  [StructLayout(LayoutKind.Sequential)] public struct INPUT { public uint type; public MI mi; }
  [DllImport("user32")] public static extern uint SendInput(uint n, INPUT[] i, int size);
  [DllImport("user32")] public static extern short GetAsyncKeyState(int vk);
  [DllImport("user32")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32")] static extern void keybd_event(byte vk, byte scan, uint flags, IntPtr extra);
  public static void Key(int vk, bool down) { keybd_event((byte)vk, 0, down ? 0u : 2u, IntPtr.Zero); }
  [DllImport("user32")] public static extern bool SetProcessDPIAware();
  [DllImport("user32", CharSet=CharSet.Unicode)] static extern IntPtr FindWindow(string c, string t);
  [DllImport("user32")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32")] static extern bool PostMessage(IntPtr h, int m, IntPtr w, IntPtr l);
  public static bool AppRunning() { return FindWindow("OpenMauSujiR", null) != IntPtr.Zero; }
  public static void CloseApp() { PostMessage(FindWindow("OpenMauSujiR", null), 0x10, IntPtr.Zero, IntPtr.Zero); }
  // 軌跡用の全画面ウィンドウが表示されているか
  public static bool TrailVisible() { return IsWindowVisible(FindWindow("OpenMauSujiRLayeredWindow", null)); }
  public static void Mouse(uint flags, int data) { var i = new INPUT[1]; i[0].mi.flags = flags; i[0].mi.data = data; SendInput(1, i, Marshal.SizeOf(typeof(INPUT))); }
  public static void Move(int dx, int dy) { var i = new INPUT[1]; i[0].mi.flags = 1; i[0].mi.dx = dx; i[0].mi.dy = dy; SendInput(1, i, Marshal.SizeOf(typeof(INPUT))); }
}
'@
[void][Native]::SetProcessDPIAware()
function Pump([int]$ms) { $w = [Diagnostics.Stopwatch]::StartNew(); while ($w.ElapsedMilliseconds -lt $ms) { [Windows.Forms.Application]::DoEvents(); [Threading.Thread]::Sleep(5) } }

$old = [Windows.Forms.Cursor]::Position
$form = New-Object TestForm
$form.Text = "OpenMauSujiR test ($HostRole bit)"; $form.TopMost = $true; $form.StartPosition = 'CenterScreen'
$form.Size = New-Object Drawing.Size 900, 500
$form.Show(); $form.Activate(); Pump 500
$center = $form.PointToScreen((New-Object Drawing.Point 450, 230))
# 「アクティブウィンドウ」が対象のコマンドは、手前の窓に働く。別のアプリが手前だと、利用者の窓を動かしてしまうので、クリックで手前に出し、出せなければ止める
if ([Native]::GetForegroundWindow() -ne $form.Handle) { [Windows.Forms.Cursor]::Position = $center; Pump 200; [Native]::Mouse(2, 0); [Native]::Mouse(4, 0); Pump 500 }
if ([Native]::GetForegroundWindow() -ne $form.Handle) { $form.Close(); [Windows.Forms.Cursor]::Position = $old; "NG  [$HostRole bit] テスト用の窓を手前に出せないので、中止しました"; exit 1 }
$ng = 0
function Test([string]$Name, [string]$Expected, [scriptblock]$Action) {
    [Windows.Forms.Cursor]::Position = $center; Pump 700; $form.Log.Clear()
    & $Action; Pump 600
    $got = $form.Log -join ' '
    $held = [Native]::GetAsyncKeyState(2) -lt 0 -or [Native]::GetAsyncKeyState(1) -lt 0
    if ($got -eq $Expected -and -not $held) { "OK  [$HostRole bit] $Name" }
    else { "NG  [$HostRole bit] $Name : 期待='$Expected' 実際='$got' 押されたまま=$held カーソル=$([Windows.Forms.Cursor]::Position) 開始=$center 手前の窓=$([Native]::GetForegroundWindow()) テスト窓=$($form.Handle)"; $script:ng++ }
}
function TestScroll {
    # 低レベルフックの処理が終わるまで SendInput は戻らないので、かかった時間がスクロールの遅れになる
    $script:trail = 0; $script:times = @()
    Test '連続スクロールが1回も欠けず、余計な入力もなく届く' ((@('WHEEL') * 30) -join ' ') {
        for ($i = 0; $i -lt 30; $i++) {
            $w = [Diagnostics.Stopwatch]::StartNew(); [Native]::Mouse(0x800, -120); $script:times += $w.Elapsed.TotalMilliseconds
            if ([Native]::TrailVisible()) { $script:trail++ }
            Pump 15
        } }
    # ThinkPadのトラックポイント: 中央ボタンを押したまま、細かいホイールが高頻度で届く
    Test '中央ボタン+細かい連続スクロールがそのまま届く' ((@('MDOWN') + @('WHEEL') * 60 + @('MUP')) -join ' ') {
        [Native]::Mouse(0x20, 0); Pump 100
        for ($i = 0; $i -lt 60; $i++) { [Native]::Mouse(0x800, -12); if ([Native]::TrailVisible()) { $script:trail++ }; Pump 6 }
        [Native]::Mouse(0x40, 0) }
    $sorted = $script:times | Sort-Object
    '    [{0} bit] ホイール1回の処理時間: 中央値 {1:N2} ms、最大 {2:N2} ms' -f $HostRole, $sorted[15], $sorted[29]
    if ($script:trail) { "NG  [$HostRole bit] スクロール中に全画面の軌跡ウィンドウが $($script:trail) 回表示された"; $script:ng++ }
    else { "OK  [$HostRole bit] スクロール中に軌跡ウィンドウを表示しない" }
}
function Check([string]$Name, [bool]$Ok, [string]$Detail) { if ($Ok) { "OK  [$HostRole bit] $Name$Detail" } else { "NG  [$HostRole bit] $Name$Detail"; $script:ng++ } }
if ($Replay) {
    # 小さく動かし続け、SendInput が戻るまでの最大の時間(マウスの遅れ)を測る
    function Jiggle([int]$ms) {
        $t = [Diagnostics.Stopwatch]::StartNew(); $i = 0
        while ($t.ElapsedMilliseconds -lt $ms) {
            $w = [Diagnostics.Stopwatch]::StartNew(); [Native]::Move($(if ($i++ % 2) { 1 } else { -1 }), 0); $script:max = [Math]::Max($script:max, $w.Elapsed.TotalMilliseconds); Pump 5 } }
    function Click([int]$down, [int]$up, [int]$data) { [Native]::Mouse($down, $data); Pump 30; [Native]::Mouse($up, $data) }
    # 右ボタンを押して左へ100動かし、止めたまま、タイムアウトで押下が届くのを待つ
    function HoldAfterMove { [Native]::Mouse(8, 0); Pump 60; for ($i = 0; $i -lt 10; $i++) { [Native]::Move(-10, 0); Pump 10 }; $script:x = $form.PointToClient([Windows.Forms.Cursor]::Position).X
        $t = [Diagnostics.Stopwatch]::StartNew(); while ($form.Log -notcontains 'RDOWN' -and $t.ElapsedMilliseconds -lt 2000) { [Windows.Forms.Application]::DoEvents(); [Threading.Thread]::Sleep(1) } }
    try {
        '--- クリックの送り直し'
        $max = 0.0
        Test '右クリックの直後に動かしてもクリックは1回だけ届く' 'RDOWN RUP' { Click 8 16 0; Jiggle 400 }
        Check '右クリックの直後のマウスの遅れが30ms未満' ($max -lt 30) (' : 最大 {0:N1} ms' -f $max)
        $max = 0.0
        Test 'ボタンを押したまま待つと押下が届き、解放も届く' 'RDOWN RUP' { [Native]::Mouse(8, 0); Jiggle 900; [Native]::Mouse(16, 0) }
        Check 'タイムアウトのときのマウスの遅れが30ms未満' ($max -lt 30) (' : 最大 {0:N1} ms' -f $max)
        Test '右のダブルクリックはダブルクリックとして届く' 'RDOWN RUP RDBL RUP' { Click 8 16 0; Pump 200; Click 8 16 0 }
        $max = 0.0
        Test '1回目を使ったダブルクリックは、2回分をまとめて届ける' 'KEY123 XDOWN XUP XDBL XUP' { Click 0x80 0x100 2; Pump 200; Click 0x80 0x100 2; Jiggle 400 }
        Check 'ダブルクリックの直後のマウスの遅れが30ms未満' ($max -lt 30) (' : 最大 {0:N1} ms' -f $max)
        foreach ($gap in 40, 70, 100, 115, 125, 130, 135, 145) {
            Test "2回分を届ける途中(${gap}ms後)に次を押しても、順番と回数が変わらない" 'KEY123 XDOWN XUP XDBL XUP KEY123' { Click 0x80 0x100 2; Pump 200; Click 0x80 0x100 2; Pump $gap; Click 0x80 0x100 2 } }
        Test '動かした後のタイムアウトで押下が届く' 'RDOWN RUP' { HoldAfterMove; for ($i = 0; $i -lt 3; $i++) { [Native]::Move(-10, 0); Pump 10 }; Pump 200
            $script:x2 = $form.PointToClient([Windows.Forms.Cursor]::Position).X; [Native]::Mouse(16, 0) }
        Check '押下は始めた位置、解放は今の位置で、途中の動きも失わない' ([Math]::Abs($form.DownX - 450) -le 3 -and [Math]::Abs($form.UpX - $x2) -le 3 -and $x2 -lt $x - 5) (" : 押下 $($form.DownX) 解放 $($form.UpX) (止めた位置 $x)")
        Test '押下が届いた直後に離しても、1回だけ届く' 'RDOWN RUP' { HoldAfterMove; [Native]::Mouse(16, 0) }
        Check '直後に離したときも、解放は止めた位置で届く' ([Math]::Abs($form.DownX - 450) -le 3 -and [Math]::Abs($form.UpX - $x) -le 3) (" : 押下 $($form.DownX) 解放 $($form.UpX) (止めた位置 $x)")
        Test 'その後の左クリックは正常' 'LDOWN LUP' { Click 2 4 0 }
    }
    finally { $form.Close(); [Windows.Forms.Cursor]::Position = $old }
    exit $ng
}
if ($Features) {
    Add-Type -ReferencedAssemblies System.Windows.Forms, System.Drawing @'
using System; using System.Runtime.InteropServices; using System.Text; using System.Threading;
public static class Dlg {
  delegate bool EnumProc(IntPtr h, IntPtr l);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32")] static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32", CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h, int m, IntPtr w, StringBuilder l);
  [DllImport("user32", EntryPoint="SendMessageW")] static extern IntPtr SendMessage2(IntPtr h, int m, IntPtr w, IntPtr l);
  [DllImport("user32")] public static extern bool PostMessage(IntPtr h, int m, IntPtr w, IntPtr l);
  [DllImport("user32")] static extern bool EnumChildWindows(IntPtr h, EnumProc p, IntPtr l);
  [DllImport("user32")] static extern int GetDlgCtrlID(IntPtr h);
  // 入れ子のダイアログの中も探す
  public static IntPtr GetDlgItem(IntPtr d, int id) { IntPtr r = IntPtr.Zero; if (d != IntPtr.Zero) EnumChildWindows(d, (h, l) => { if (GetDlgCtrlID(h) == id) { r = h; return false; } return true; }, IntPtr.Zero); return r; }
  [DllImport("user32")] public static extern bool IsWindowEnabled(IntPtr h);
  [DllImport("user32")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int ht, uint f);
  [DllImport("user32", CharSet=CharSet.Unicode)] static extern IntPtr FindWindow(string c, string t);
  [DllImport("dwmapi")] static extern int DwmGetWindowAttribute(IntPtr h, int a, out RECT r, int n);
  static IntPtr Search(string title) { IntPtr f = IntPtr.Zero; EnumWindows((h, l) => { var t = new StringBuilder(200); var c = new StringBuilder(64); GetClassName(h, c, 64); GetWindowText(h, t, 200); if (c.ToString() == "#32770" && t.ToString() == title) { f = h; return false; } return true; }, IntPtr.Zero); return f; }
  // 指定した題名のダイアログが出るまで待つ。出なければ0
  public static IntPtr Find(string title) { for (int i = 0; i < 60; i++) { IntPtr h = Search(title); if (h != IntPtr.Zero) { Thread.Sleep(250); return h; } Thread.Sleep(50); } return IntPtr.Zero; }
  public static void Command(int id) { PostMessage(FindWindow("OpenMauSujiR", null), 0x111, new IntPtr(id), IntPtr.Zero); }
  public static void Click(IntPtr d, int id) { PostMessage(GetDlgItem(d, id), 0xF5, IntPtr.Zero, IntPtr.Zero); }
  public static string Text(IntPtr d, int id) { var s = new StringBuilder(20000); SendMessage(GetDlgItem(d, id), 0x0D, new IntPtr(20000), s); return s.ToString(); }
  public static int Checked(IntPtr d, int id) { return SendMessage2(GetDlgItem(d, id), 0xF0, IntPtr.Zero, IntPtr.Zero).ToInt32(); }
  [DllImport("user32")] static extern IntPtr WindowFromPoint(System.Drawing.Point p);
  [DllImport("user32")] static extern short GetAsyncKeyState(int k);
  // 失敗したときの手がかり: マウスの下の窓、押されたままのキー
  public static string State() { var c = new StringBuilder(64); var t = new StringBuilder(200); IntPtr h = WindowFromPoint(System.Windows.Forms.Cursor.Position); GetClassName(h, c, 64); GetWindowText(h, t, 200); string k = ""; foreach (int v in new[] { 1, 2, 4, 5, 6, 16, 17, 18, 91, 92, 124 }) if (GetAsyncKeyState(v) < 0) k += v + " "; return "マウスの下の窓=" + h + " " + c + " 「" + t + "」 押されたままのキー=" + k + "カーソル=" + System.Windows.Forms.Cursor.Position; }
  public static RECT Frame(IntPtr h) { RECT r; DwmGetWindowAttribute(h, 9, out r, 16); return r; }
}
'@
    $resource = Get-Content (Join-Path $root 'MauSuji\resource.h') -Raw
    function Id([string]$Name) { if ($resource -match "(?m)^#define $Name\s+(\d+)") { [int]$Matches[1] } else { throw "$Name がありません" } }
    function Drag([int]$dx, [int]$dy) { [Native]::Mouse(8, 0); Pump 60; for ($i = 0; $i -lt 20; $i++) { [Native]::Move($dx, $dy); Pump 10 }; [Native]::Mouse(16, 0) }
    # テスト用ウィンドウの上で描き、見える枠の位置を作業領域の割合と比べる
    function Place([int]$dx) { $script:center = $form.PointToScreen((New-Object Drawing.Point ([int]($form.ClientSize.Width / 2)), ([int]($form.ClientSize.Height / 2)))); [Windows.Forms.Cursor]::Position = $center; Pump 200; Drag $dx 0; Pump 900 }
    function CheckFrame([string]$Name, [int]$l, [int]$t, [int]$r, [int]$b) {
        $f = [Dlg]::Frame($form.Handle)
        Check $Name (([Math]::Abs($f.L - $l), [Math]::Abs($f.T - $t), [Math]::Abs($f.R - $r), [Math]::Abs($f.B - $b) | Measure-Object -Maximum).Maximum -le 1) " : 期待 $l,$t,$r,$b 実際 $($f.L),$($f.T),$($f.R),$($f.B) $([Dlg]::State()) 手前の窓=$([Native]::GetForegroundWindow()) テスト窓=$($form.Handle)" }
    try {
        '--- 画面の割合で配置'
        $a = [Windows.Forms.Screen]::FromControl($form).WorkingArea
        Place -10; CheckFrame '左半分に、見える枠がぴったり合う' $a.Left $a.Top ($a.Left + [int]($a.Width / 2)) $a.Bottom
        Place 10; CheckFrame '中央の3分の1' ($a.Left + [Math]::Floor($a.Width / 3)) $a.Top ($a.Left + [int]($a.Width * 2 / 3)) $a.Bottom
        $form.WindowState = 'Maximized'; Pump 500
        Place -10; CheckFrame '最大化したウィンドウも、元に戻してから配置する' $a.Left $a.Top ($a.Left + [int]($a.Width / 2)) $a.Bottom
        Check '最大化が解除されている' ($form.WindowState -eq 'Normal') ''
        $form.Size = New-Object Drawing.Size 900, 500; $form.Left = $a.Right - 900; $form.Top = $a.Top + 100; Pump 300
        $before = $form.Bounds; $center = $form.PointToScreen((New-Object Drawing.Point 450, 230))
        [Windows.Forms.Cursor]::Position = $center; Pump 200; Drag 0 -10; Pump 500
        Check '正しくない割合では動かさない' ($form.Bounds -eq $before) ''
        $form.FormBorderStyle = 'FixedSingle'; Pump 300; $size = $form.Size
        Place -10; $f = [Dlg]::Frame($form.Handle)
        Check '大きさを変えられないウィンドウは、大きさを変えずに中央へ移す' ($form.Size -eq $size -and [Math]::Abs(($f.L + $f.R) / 2 - ($a.Left + $a.Width / 4)) -le 2 -and [Math]::Abs(($f.T + $f.B) / 2 - ($a.Top + $a.Height / 2)) -le 2) " : 中心 $(($f.L + $f.R) / 2),$(($f.T + $f.B) / 2)"
        $form.FormBorderStyle = 'Sizable'; $form.Size = New-Object Drawing.Size 900, 500; $form.Left = $a.Right - 900; $form.Top = $a.Top + 100; Pump 300

        '--- ジェスチャー診断'
        [Dlg]::Command((Id 'IDM_DIAGNOSIS')); $diag = [Dlg]::Find('ジェスチャー診断')
        [void][Dlg]::SetWindowPos($diag, [IntPtr]::Zero, $a.Left, $a.Top, 0, 0, 5)
        $form.Activate(); $center = $form.PointToScreen((New-Object Drawing.Point 450, 230)); [Windows.Forms.Cursor]::Position = $center; Pump 900
        $t = [Dlg]::Text($diag, (Id 'IDC_EDIT_DIAGWINDOW'))
        Check 'マウスの下のアプリと、一致したターゲットを表示する' ($t -like '*ターゲット : 「powershell.exe」*' -and $t -like '*OpenMauSujiR test*' -and $t -match 'ホイール : R ?\r') " : $(($t -split "`r`n")[0])"
        $times = @(); for ($i = 0; $i -lt 60; $i++) { $w = [Diagnostics.Stopwatch]::StartNew(); [Native]::Move($(if ($i % 2) { 2 } else { -2 }), 0); $times += $w.Elapsed.TotalMilliseconds; Pump 8 }
        Check '診断中のマウスの遅れが50ms未満' (($times | Measure-Object -Maximum).Maximum -lt 50) (' : 最大 {0:N1} ms' -f ($times | Measure-Object -Maximum).Maximum)
        function LastLog([scriptblock]$Action) { [Windows.Forms.Cursor]::Position = $center; Pump 700; & $Action; Pump 400; ([Dlg]::Text($diag, (Id 'IDC_EDIT_DIAGLOG')) -split "`r`n")[0] }
        $l = LastLog { Drag 0 -10 }; Check '診断: 実行したアクション' ($l -like '*「powershell.exe」の「bad ratio」を実行しました') " : $l"
        $l = LastLog { Drag 0 10 }; Check '診断: 修飾キーの条件が違う' ($l -like '*修飾キーの条件が違います (登録は Ctrl)') " : $l"
        $l = LastLog { [Native]::Mouse(8, 0); Pump 60; foreach ($d in -10, 10) { for ($i = 0; $i -lt 15; $i++) { [Native]::Move($d, 0); Pump 10 } }; [Native]::Mouse(16, 0) }
        Check '診断: 登録がない' ($l -like '*この操作の登録がありません') " : $l"
        $l = LastLog { [Native]::Mouse(8, 0); Pump 60; [Native]::Mouse(16, 0) }; Check '診断: ふつうのクリック' ($l -like '*ふつうのクリックとして扱いました') " : $l"
        $l = LastLog { [Native]::Mouse(8, 0); Pump 900; [Native]::Mouse(16, 0) }; Check '診断: 時間切れ' ($l -like '*時間切れ*') " : $l"
        [void][Dlg]::PostMessage($diag, 0x111, [IntPtr]2, [IntPtr]::Zero); Pump 300

        '--- 描いて入力と、同じ操作の警告'
        [Dlg]::Command((Id 'IDM_SHOWDIALOG')); $option = [Dlg]::Find('OpenMauSujiR')
        function OpenDraw { [Dlg]::Click($option, (Id 'IDC_BUTTON_ACTIONADD')); $script:action = [Dlg]::Find('アクション設定'); [Dlg]::Click($action, (Id 'IDC_BUTTON_DRAWGESTURE')); $script:draw = [Dlg]::Find('描いて入力')
            $r = New-Object Dlg+RECT; [void][Dlg]::GetWindowRect([Dlg]::GetDlgItem($draw, (Id 'IDC_STATIC_DRAWPAD')), [ref]$r); $script:pad = New-Object Drawing.Point (($r.L + 60)), (($r.T + 60)) }
        function DrawTest([string]$Name, [string]$Expected, [scriptblock]$Action) { [Windows.Forms.Cursor]::Position = $pad; Pump 700; & $Action; Pump 200
            $got = [Dlg]::Text($draw, (Id 'IDC_EDIT_DRAWRESULT')) -replace ' ', ''; Check "描いて入力: $Name" ($got -eq $Expected -and [Dlg]::IsWindowEnabled([Dlg]::GetDlgItem($draw, 1))) " : 期待='$Expected' 実際='$got'" }
        function DownRight { [Native]::Mouse(8, 0); Pump 60; for ($i = 0; $i -lt 10; $i++) { [Native]::Move(0, 10); Pump 10 }; for ($i = 0; $i -lt 10; $i++) { [Native]::Move(10, 0); Pump 10 }; [Native]::Mouse(16, 0) }
        OpenDraw
        Check '設定、アクション設定、描いて入力の画面が開く' ($option -ne [IntPtr]::Zero -and $action -ne [IntPtr]::Zero -and $draw -ne [IntPtr]::Zero) " : $option $action $draw 枠の中 $pad"
        Check '描く前はOKを押せない' (-not [Dlg]::IsWindowEnabled([Dlg]::GetDlgItem($draw, 1))) ''
        DrawTest 'ホイールだけ' 'Wheel↓' { [Native]::Mouse(0x800, -120) }
        DrawTest 'ボタンとホイール' 'RWheel↑' { [Native]::Mouse(8, 0); Pump 60; [Native]::Mouse(0x800, 120); Pump 60; [Native]::Mouse(16, 0) }
        DrawTest 'ホールド' 'Rホールド' { [Native]::Mouse(8, 0); Pump 800; [Native]::Mouse(16, 0) }
        DrawTest '押したまま別のボタン' 'RL' { [Native]::Mouse(8, 0); Pump 60; [Native]::Mouse(2, 0); Pump 60; [Native]::Mouse(4, 0); Pump 60; [Native]::Mouse(16, 0) }
        DrawTest 'ダブルクリック' 'X1X1' { foreach ($i in 1, 2) { [Native]::Mouse(0x80, 1); Pump 40; [Native]::Mouse(0x100, 1); Pump 80 } }
        DrawTest 'Altを押しながら動かす' 'Alt+R↓→' { [Native]::Key(0x12, $true); Pump 60; DownRight; Pump 60; [Native]::Key(0x12, $false) }
        DrawTest '動かす' 'R↓→' { DownRight }
        DrawTest 'Ctrlを押しながら動かす' 'Ctrl+R↓→' { [Native]::Key(0x11, $true); Pump 60; DownRight; Pump 60; [Native]::Key(0x11, $false) }
        [Dlg]::Click($draw, 1); Pump 400
        $t = [Dlg]::Text($action, (Id 'IDC_EDIT_CODE')) -replace ' ', ''
        Check '描いた結果がアクション設定に入る' ($t -eq 'R↓→' -and [Dlg]::Checked($action, (Id 'IDC_CHECK_MODIFIERKEY')) -eq 1 -and [Dlg]::Checked($action, (Id 'IDC_CHECK_CONTROL')) -eq 1 -and [Dlg]::Checked($action, (Id 'IDC_CHECK_ALT')) -eq 0 -and [Dlg]::Checked($action, (Id 'IDC_RADIO_R')) -eq 1) " : $t"
        # コマンドのないアクションとして登録し、同じ操作をもう一度登録する
        [Dlg]::Click($action, 1); Pump 500
        OpenDraw; [Windows.Forms.Cursor]::Position = $pad; Pump 700
        [Native]::Key(0x11, $true); Pump 60; DownRight; Pump 60; [Native]::Key(0x11, $false); [Dlg]::Click($draw, 1); Pump 400
        [Dlg]::Click($action, 1); $warning = [Dlg]::Find('同じ操作の登録')
        Check '同じ操作を登録しようとすると知らせる' ($warning -ne [IntPtr]::Zero) ''
        [void][Dlg]::PostMessage($warning, 0x111, [IntPtr]7, [IntPtr]::Zero); Pump 500
        Check '「いいえ」でアクション設定に戻る' ([Dlg]::IsWindowEnabled($action)) ''
        [void][Dlg]::PostMessage($action, 0x111, [IntPtr]2, [IntPtr]::Zero); Pump 300
        [void][Dlg]::PostMessage($option, 0x111, [IntPtr]2, [IntPtr]::Zero); Pump 500
        [Native]::CloseApp(); Pump 500
    }
    finally { [Native]::Key(0x12, $false); [Native]::Key(0x11, $false); $form.Close(); [Windows.Forms.Cursor]::Position = $old }
    exit $ng
}
if ($CommandWait) {
    function Drag([int]$dx, [int]$dy) { [Native]::Mouse(8, 0); Pump 60; for ($i = 0; $i -lt 20; $i++) { [Native]::Move($dx, $dy); Pump 10 }; [Native]::Mouse(16, 0) }
    try {
        '--- コマンドの待ち時間'
        # 低レベルフックの処理が終わるまで SendInput は戻らないので、かかった時間がマウスの遅れになる
        Test '待ち時間中もクリックがすぐ届き、待った後にキーが届く' 'LDOWN LUP KEY118' {
            Drag -10 0; Pump 150; $script:max = 0.0; $script:early = $form.Log -contains 'KEY118'
            for ($i = 0; $i -lt 40; $i++) { $w = [Diagnostics.Stopwatch]::StartNew(); [Native]::Move($(if ($i % 2) { 3 } else { -3 }), 0); $script:max = [Math]::Max($script:max, $w.Elapsed.TotalMilliseconds); Pump 10 }
            $w = [Diagnostics.Stopwatch]::StartNew(); [Native]::Mouse(2, 0); [Native]::Mouse(4, 0); $script:max = [Math]::Max($script:max, $w.Elapsed.TotalMilliseconds)
            Pump 1000 }
        Check '待ち時間中のマウスの遅れが50ms未満' ($script:max -lt 50) (' : 最大 {0:N1} ms' -f $script:max)
        Check '指定した時間より前に実行しない' (-not $script:early) ''
        Test '待ち時間中に描いたジェスチャーは、順番どおりに実行する' 'KEY118 KEY119' { Drag -10 0; Pump 100; Drag 10 0; Pump 1300 }
        Test 'ブレークポイントの1回目' 'KEY116' { Drag 0 10 }
        Test 'ブレークポイントの2回目は続きから' 'KEY117' { Drag 0 10 }
        Test '「アクション終了後に実行」はボタンを離した後に1回だけ' 'KEY120 KEY120 KEY122' {
            [Native]::Mouse(8, 0); Pump 60; [Native]::Mouse(0x800, 120); Pump 250; [Native]::Mouse(0x800, 120); Pump 250; [Native]::Mouse(16, 0) }
        Test 'その場でスクロールは、ボタンを押している間だけ動く' 'VSCROLL' {
            [Native]::Mouse(0x80, 2); Pump 200; for ($i = 0; $i -lt 10; $i++) { [Native]::Move(0, 15); Pump 10 }; [Native]::Mouse(0x100, 2) }
        Test 'ボタンを離した後に始まるはずのスクロールは始めない' '' {
            [Native]::Mouse(0x80, 1); Pump 60; for ($i = 0; $i -lt 20; $i++) { [Native]::Move(-10, 0); Pump 10 }; [Native]::Mouse(0x100, 1); Pump 600 }
        $before = [Windows.Forms.Cursor]::Position; for ($i = 0; $i -lt 10; $i++) { [Native]::Move(10, 0); Pump 10 }
        Check 'その後もカーソルが動く' ([Windows.Forms.Cursor]::Position.X -ne $before.X) ''
        # 最後に終了させる
        [Windows.Forms.Cursor]::Position = $center; Pump 700; Drag 0 -10; Pump 300
        $down = [Native]::GetAsyncKeyState(124) -lt 0; [Native]::CloseApp()
        $w = [Diagnostics.Stopwatch]::StartNew(); while ([Native]::AppRunning() -and $w.ElapsedMilliseconds -lt 5000) { Pump 50 }
        Check '待ち時間の途中でも、押し続けたキーを離してすぐ終了する' ($down -and -not [Native]::AppRunning() -and [Native]::GetAsyncKeyState(124) -ge 0) (' : {0} ms' -f $w.ElapsedMilliseconds)
    }
    finally { if ([Native]::GetAsyncKeyState(124) -lt 0) { [Native]::Key(124, $false) }; $form.Close(); [Windows.Forms.Cursor]::Position = $old }
    exit $ng
}
if ($IgnoreScroll) {
    try {
        '--- スクロールのフックを一切しない設定'
        TestScroll
        Test '右ボタン+ホイールでもホイールがそのまま届く' 'WHEEL RDOWN RUP' {
            [Native]::Mouse(8, 0); Pump 60; [Native]::Mouse(0x800, 120); Pump 200; [Native]::Mouse(16, 0) }
        Test '右ドラッグ左のジェスチャーは使える' 'KEY118' {
            [Native]::Mouse(8, 0); Pump 60; for ($i = 0; $i -lt 20; $i++) { [Native]::Move(-10, 0); Pump 10 }; [Native]::Mouse(16, 0) }
    }
    finally { $form.Close(); [Windows.Forms.Cursor]::Position = $old }
    exit $ng
}
try {
    TestScroll
    Test '左クリックはそのまま届く' 'LDOWN LUP' { [Native]::Mouse(2, 0); Pump 60; [Native]::Mouse(4, 0) }
    Test '右クリックは再送されて1回だけ届く' 'RDOWN RUP' { [Native]::Mouse(8, 0); Pump 60; [Native]::Mouse(16, 0) }
    Test '右ドラッグ左でF7が届き、右ボタンは届かない' 'KEY118' {
        [Native]::Mouse(8, 0); Pump 60; for ($i = 0; $i -lt 20; $i++) { [Native]::Move(-10, 0); Pump 10 }; [Native]::Mouse(16, 0) }
    Test '右ボタン+ホイール上でF8が届き、ホイールは届かない' 'KEY119' {
        [Native]::Mouse(8, 0); Pump 60; [Native]::Mouse(0x800, 120); Pump 200; [Native]::Mouse(16, 0) }
    Test '長押しはタイムアウト後に押下が届き、解放も届く' 'RDOWN RUP' { [Native]::Mouse(8, 0); Pump 1000; [Native]::Mouse(16, 0) }
    if ($HostRole -eq '64') {
        function DragLeft { [Native]::Mouse(8, 0); Pump 60; for ($i = 0; $i -lt 20; $i++) { [Native]::Move(-10, 0); Pump 10 }; [Native]::Mouse(16, 0) }
        try {
            Test '(前提) Altだけを押して離すとメニューが開く' 'MENU' { [Native]::Key(0x12, $true); Pump 60; [Native]::Key(0x12, $false) }
            Test 'Alt+右ドラッグ左でF9だけが届き、メニューは開かない' 'KEY120' {
                [Native]::Key(0x12, $true); Pump 60; DragLeft; Pump 300; [Native]::Key(0x12, $false) }
            Test 'Altがキーリピートしていてもメニューは開かない' 'KEY120' {
                [Native]::Key(0x12, $true); Pump 60; DragLeft; for ($i = 0; $i -lt 10; $i++) { Pump 30; [Native]::Key(0x12, $true) }; Pump 30; [Native]::Key(0x12, $false) }
            Test 'Win+右ドラッグ左でF11だけが届く' 'KEY122' {
                [Native]::Key(0x5B, $true); Pump 60; DragLeft; for ($i = 0; $i -lt 5; $i++) { Pump 30; [Native]::Key(0x5B, $true) }; Pump 30; [Native]::Key(0x5B, $false) }
            if ([Native]::GetForegroundWindow() -eq $form.Handle) { "OK  [$HostRole bit] Winを離してもスタートが開かない" }
            else { "NG  [$HostRole bit] Winを離したら別の画面が前面に出た"; $ng++ }
        }
        finally { [Native]::Key(0x12, $false); [Native]::Key(0x5B, $false) }
        Test 'X1のホールドでF6が届き、X1の押下と解放は届かない' 'KEY117' { [Native]::Mouse(0x80, 1); Pump 1000; [Native]::Mouse(0x100, 1) }
        Test 'ホールドの直後のX1クリックは1回だけ届く' 'XDOWN XUP' { [Native]::Mouse(0x80, 1); Pump 60; [Native]::Mouse(0x100, 1) }
        Test 'X1を押して動かすとホールドにならない' '' {
            [Native]::Mouse(0x80, 1); Pump 60; for ($i = 0; $i -lt 20; $i++) { [Native]::Move(-10, 0); Pump 10 }; Pump 500; [Native]::Mouse(0x100, 1) }
    }
    Test 'ジェスチャー後も左クリックは正常' 'LDOWN LUP' { [Native]::Mouse(2, 0); Pump 60; [Native]::Mouse(4, 0) }
}
finally { $form.Close(); [Windows.Forms.Cursor]::Position = $old }
exit $ng
