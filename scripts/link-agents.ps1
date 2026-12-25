# Claude Code が読む .claude に、.agents のルールとスキルへのシンボリックリンクを作る。中身は .agents にだけ置く
# 使い方: pwsh -File scripts\link-agents.ps1 [-Check]   -Check は確かめるだけで、足りないリンクと書式の誤りを1行ずつ出す
# Windowsの「開発者モード」か管理者権限が必要。gitは core.symlinks をオンにする (git config core.symlinks true)
param([switch]$Check)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$skills = @(Get-ChildItem (Join-Path $root '.agents\skills') -Directory)

# スキルの書式 (agentskills.io): 名前はフォルダと同じで64文字まで、説明は1024文字まで
foreach ($d in $skills) {
    $f = Join-Path $d.FullName 'SKILL.md'
    $t = if (Test-Path $f) { [IO.File]::ReadAllText($f) } else { '' }
    $head = if ($t -match '(?s)\A---\r?\n(.*?)\r?\n---\r?\n') { $Matches[1] } else { '' }
    $name = if ($head -match '(?m)^name: *(\S+)') { $Matches[1] }
    $desc = if ($head -match '(?m)^description: *(.+)$') { $Matches[1].Trim() }
    $ok = $name -ceq $d.Name -and $name -cmatch '^[a-z0-9]+(-[a-z0-9]+)*$' -and $name.Length -le 64 -and $desc -and $desc.Length -le 1024
    if (-not $ok) { ".agents\skills\$($d.Name) : SKILL.md の名前か説明が書式に合わない" }
}

# リンクの場所 = 実体。相対パスなので、フォルダごと移動しても切れない
$links = [ordered]@{ '.claude\rules\shared' = '..\..\.agents\rules' }
foreach ($d in $skills) { $links[".claude\skills\$($d.Name)"] = "..\..\.agents\skills\$($d.Name)" }
foreach ($l in $links.Keys) {
    $path = Join-Path $root $l
    $item = Get-Item $path -Force -ErrorAction Ignore
    if ($item.LinkType -eq 'SymbolicLink' -and $item.Target.Replace('/', '\') -eq $links[$l]) { continue }
    # 直接作られたものかもしれないので、勝手に消さない
    if ($item) { "$l : .agents へのリンクではない。中身を確かめてから消し、link-agents.ps1 を実行する"; continue }
    if ($Check) { "$l : リンクがない。link-agents.ps1 で作る"; continue }
    New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
    New-Item -ItemType SymbolicLink $path -Target $links[$l] | Out-Null
    "作りました: $l"
}
foreach ($part in 'rules', 'skills') {
    Get-ChildItem (Join-Path $root ".claude\$part") -Force -ErrorAction Ignore |
        Where-Object { -not $links.Contains(".claude\$part\$($_.Name)") } |
        ForEach-Object { ".claude\$part\$($_.Name) : .agents に対応するものがない。原本を作るか、消す" }
}
