# ソースの決まりを検査する: 文字コード、改行、使わないと決めた関数、.agents へのリンク。build.ps1 から毎回呼ばれる
# 使い方: pwsh -File scripts\check-source.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$repo = $root
$utf8 = New-Object Text.UTF8Encoding $true, $true
$ng = [Collections.Generic.List[string]]::new()

$bom = 'MauSuji\main.cpp', 'MauSuji\main.h', 'MauSuji\plugin.h', 'MauSuji\DarkMode.cpp', 'MauSuji\DarkMode.h', 'MauHook\MauHook.cpp', 'MauSuji\MauSuji.rc', 'OpenMauSuji.txt' | ForEach-Object { Join-Path $repo $_ }
$bom += @((Get-ChildItem $PSScriptRoot -Filter *.ps1).FullName) + @((Get-ChildItem (Join-Path $root 'installer') -Filter *.iss).FullName)
$ascii = 'MauSuji\resource.h', 'MauSuji\stdafx.h', 'MauSuji\stdafx.cpp', 'MauHook\MauHook.h', 'MauHook\MauHook.def' | ForEach-Object { Join-Path $repo $_ }

$text = @{}
foreach ($f in $bom + $ascii) {
    $name = [IO.Path]::GetRelativePath($root, $f)
    $b = [IO.File]::ReadAllBytes($f)
    $hasBom = $b.Length -ge 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF
    try {
        if ($f -in $bom) {
            if (-not $hasBom) { $ng.Add("$name : BOM付きUTF-8ではない") }
            $t = $utf8.GetString($b)
        }
        else {
            if ($b | Where-Object { $_ -ge 0x80 } | Select-Object -First 1) { $ng.Add("$name : ASCII以外の文字がある") }
            $t = [Text.Encoding]::ASCII.GetString($b)
        }
    }
    catch { $ng.Add("$name : 文字コードが壊れている"); continue }
    if ($t.Contains([char]0xFFFD)) { $ng.Add("$name : 文字化け(U+FFFD)がある") }
    if ($t -match '(?<!\r)\n') { $ng.Add("$name : 改行がCRLFではない行がある") }
    $text[$f] = $t
}
# rc.exe は、この指定の文字コードで日本語を読む
if ("$($text[(Join-Path $repo 'MauSuji\MauSuji.rc')])" -notmatch '(?m)^#pragma code_page\(65001\)') { $ng.Add('MauSuji\MauSuji.rc : #pragma code_page(65001) がない') }

# 使わないと決めた関数。後継は docs\architecture.md の「古いAPIの置き換え」。DarkMode.cpp は MessageBox と TrackPopupMenuEx を包む側なので除く
$banned = 'w[v]?sprintf|lstrcpyn?|lstrcat|strcpy|sprintf|keybd_event|mouse_event|MessageBox|TrackPopupMenu(?:Ex)?|PathRemoveFileSpec|PathAppend|PathCombine|LoadIcon|LoadCursor|LoadBitmap|InsertMenu|CheckMenuItem|IsWow64Process|IsHungAppWindow|GetOpenFileName|GetSaveFileName|PlaySound|(?:Get|Write)PrivateProfile\w+|GetVersionEx|WinExec|CreateProcess|[GS]etWindowLong|SetClassLong'
foreach ($f in $bom | Where-Object { $_ -like '*.cpp' }) {
    $n = 0
    foreach ($line in $text[$f] -split '\r?\n') {
        $n++
        $code = $line -replace '"(?:\\.|[^"\\])*"', '""' -replace '//.*$', ''
        if ($code -match "(?<![\w.>:])($banned)[AW]?\s*\(") {
            if ($f -like '*DarkMode.cpp' -and $Matches[1] -in 'MessageBox', 'TrackPopupMenuEx') { continue }
            $ng.Add(('{0}:{1} : {2} は使わない' -f [IO.Path]::GetRelativePath($root, $f), $n, $Matches[1]))
        }
    }
}
# 偽のDLLを読み込まないためのリンクの設定。4つの構成すべてに要る
$proj = [IO.File]::ReadAllText((Join-Path $repo 'MauSuji\MauSuji.vcxproj'))
foreach ($opt in '<AdditionalOptions>/DEPENDENTLOADFLAG:0x800 ', '<DelayLoadDLLs>MauHook.dll;') {
    if ([regex]::Matches($proj, [regex]::Escape($opt)).Count -ne 4) { $ng.Add("MauSuji\MauSuji.vcxproj : $opt が4つの構成にそろっていない") }
}
if ("$($text[(Join-Path $repo 'MauSuji\main.cpp')])" -notmatch '(?m)^\s*SetDefaultDllDirectories\(LOAD_LIBRARY_SEARCH_SYSTEM32\);') { $ng.Add('MauSuji\main.cpp : 起動の最初の SetDefaultDllDirectories がない') }
foreach ($m in & (Join-Path $PSScriptRoot 'link-agents.ps1') -Check) { $ng.Add($m) }
if ($ng.Count) { $ng; throw "ソースの検査で $($ng.Count) 件の問題が見つかりました" }
'ソースの検査: 問題なし'
