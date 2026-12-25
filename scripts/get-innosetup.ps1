# Inno Setup 7 を公式の配布元から取得し、tools\InnoSetup に置く。Windowsには登録しない。すでにあれば何もしない
# 使い方: pwsh -File scripts\get-innosetup.ps1
# 版を変えるときは、winget show JRSoftware.InnoSetup.7 の SHA256 と照合して、下の3行を直す
$ErrorActionPreference = 'Stop'
$version = '7.1.1'
$url = "https://github.com/jrsoftware/issrc/releases/download/is-$($version.Replace('.', '_'))/innosetup-$version-x64.exe"
$sha256 = '8a5a6711c3766a6e5fb74f280ba0e3551e719ce94538d901fdbd1f8f9920b3f0'

$dir = Join-Path (Split-Path $PSScriptRoot -Parent) 'tools\InnoSetup'
$iscc = Join-Path $dir 'ISCC.exe'
if (Test-Path $iscc) { "すでにあります: $dir"; return }

$work = Join-Path ([IO.Path]::GetTempPath()) ('innosetup-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $work | Out-Null
try {
    $setup = Join-Path $work 'innosetup.exe'
    Invoke-WebRequest $url -OutFile $setup
    # 中身が違うものは実行しない
    if ((Get-FileHash $setup).Hash -ne $sha256) { throw 'Inno Setup の SHA256 が一致しません' }
    if ((Get-AuthenticodeSignature $setup).Status -ne 'Valid') { throw 'Inno Setup の署名が正しくありません' }
    $p = Start-Process $setup -ArgumentList '/PORTABLE=1', '/CURRENTUSER', '/VERYSILENT', '/SUPPRESSMSGBOXES', "/DIR=`"$dir`"" -Wait -PassThru
    if ($p.ExitCode -ne 0 -or -not (Test-Path $iscc)) { throw "Inno Setup を展開できませんでした (exit $($p.ExitCode))" }
}
finally { Remove-Item $work -Recurse -Force -ErrorAction Ignore }
"用意しました: $dir"
