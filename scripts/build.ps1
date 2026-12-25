# OpenMauSujiR をビルドし、dist\<Platform> に配置する。
# 使い方: pwsh -File scripts\build.ps1 [-Configuration Release] [-Platform x64] [-NoDeploy]
param(
    [ValidateSet('Release', 'Debug')][string]$Configuration = 'Release',
    [ValidateSet('x64', 'Win32')][string]$Platform = 'x64',
    [switch]$NoDeploy
)
$ErrorActionPreference = 'Stop'

# MauHook.dll は他のアプリにも読み込まれ、本体の終了後もしばらく使用中のまま残る。
# 使用中でも名前の変更はできるので、退避して新しいファイルを置けるようにする。
function Move-LockedDll([string]$Dir) {
    Get-ChildItem $Dir -Filter 'MauHook.dll.old*' -ErrorAction Ignore | Remove-Item -Force -ErrorAction Ignore
    $dll = Join-Path $Dir 'MauHook.dll'
    if (Test-Path $dll) {
        try { Remove-Item $dll -Force -ErrorAction Stop }
        catch { Rename-Item $dll ('MauHook.dll.old' + (Get-Date -Format 'yyyyMMddHHmmss')) }
    }
}
$root = Split-Path $PSScriptRoot -Parent
$repo = $root

# 文字コード、改行、使わないと決めた関数の検査
& (Join-Path $PSScriptRoot 'check-source.ps1')

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -products * -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio Build Tools (C++) が見つかりません' }

$out = Join-Path $repo $(if ($Platform -eq 'x64') { "x64\$Configuration" } else { $Configuration })
Move-LockedDll $out
& "$vs\MSBuild\Current\Bin\MSBuild.exe" (Join-Path $repo 'MauSuji.sln') /t:Rebuild /p:Configuration=$Configuration /p:Platform=$Platform /nologo /v:minimal /nr:false
if ($LASTEXITCODE -ne 0) { throw "ビルドに失敗しました (exit $LASTEXITCODE)" }
Copy-Item (Join-Path $repo 'help.html') $out  # 「ヘルプ起動」は exe と同じフォルダのものを開く
if ($NoDeploy) { return }

$dist = Join-Path $root "dist\$Platform"
New-Item -ItemType Directory -Force $dist | Out-Null
# 実行中は上書きできない。勝手に終了させず、利用者に任せる
$running = Get-Process OpenMauSujiR -ErrorAction Ignore | Where-Object { -not $_.Path -or $_.Path -like "$dist\*" }
if ($running) { throw "OpenMauSujiR.exe が実行中のため配置できません。トレイメニューから終了してください (ビルド自体は成功: $out)" }
Move-LockedDll $dist
Copy-Item "$out\OpenMauSujiR.exe", "$out\MauHook.dll", (Join-Path $repo 'LICENSE.txt'), (Join-Path $repo 'OpenMauSuji.txt'), (Join-Path $repo 'help.html') $dist -Force
# config.xml は利用者の設定なので上書きしない
if (-not (Test-Path "$dist\config.xml")) { Copy-Item (Join-Path $repo 'MauSuji\config.xml') $dist }
"配置しました: $dist"
