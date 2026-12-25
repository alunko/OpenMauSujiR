# 配布物を作る: ポータブルzip、インストーラー、SHA256の一覧を dist\release に置く
# 使い方: pwsh -File scripts\package.ps1 [-NoBuild]
param([switch]$NoBuild)  # NoBuild: ビルド済みの x64\Release をそのまま使う
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$repo = $root
$bin = Join-Path $repo 'x64\Release'
$release = Join-Path $root 'dist\release'

$iscc = Join-Path $root 'tools\InnoSetup\ISCC.exe'
if (-not (Test-Path $iscc)) { throw 'tools\InnoSetup に Inno Setup 7 がありません。.agents\skills\package\SKILL.md を参照してください' }
if (-not $NoBuild) { & (Join-Path $PSScriptRoot 'build.ps1') -NoDeploy }

$version = (Get-Item (Join-Path $bin 'OpenMauSujiR.exe')).VersionInfo.ProductVersion
$name = "OpenMauSujiR-$version-x64"

# zipとインストーラーの中身をそろえるため、同じ一時フォルダから作る。
# config.xml は入れない(exe に内蔵の初期設定で動く)。更新のときに利用者の設定を上書きしないため
$work = Join-Path ([IO.Path]::GetTempPath()) ('mausuji-package-' + [Guid]::NewGuid().ToString('N'))
$stage = Join-Path $work 'OpenMauSujiR'
try {
    New-Item -ItemType Directory (Join-Path $stage 'plugins') | Out-Null
    Copy-Item "$bin\OpenMauSujiR.exe", "$bin\MauHook.dll", "$repo\LICENSE.txt", "$repo\OpenMauSuji.txt", "$repo\help.html" $stage
    New-Item -ItemType Directory -Force $release | Out-Null

    $zip = Join-Path $release "$name-portable.zip"
    if (Test-Path $zip) { Remove-Item $zip }
    [IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, 'SmallestSize', $true)

    & $iscc /Qp "/DStageDir=$stage" "/DOutputDir=$release" "/DRepoDir=$repo" "/DAppVer=$version" "/DBaseName=$name-setup" (Join-Path $root 'installer\OpenMauSujiR.iss')
    if ($LASTEXITCODE -ne 0) { throw "インストーラーの作成に失敗しました (exit $LASTEXITCODE)" }
}
finally { Remove-Item $work -Recurse -Force -ErrorAction Ignore }

$files = $zip, (Join-Path $release "$name-setup.exe")
$sums = $files | ForEach-Object { "{0}  {1}`n" -f (Get-FileHash $_).Hash.ToLower(), (Split-Path $_ -Leaf) }
[IO.File]::WriteAllText((Join-Path $release "$name-SHA256.txt"), -join $sums)  # sha256sum でも読めるように改行はLF
$files | Get-Item | Select-Object Name, Length | Format-Table -AutoSize
"作成しました: $release"
