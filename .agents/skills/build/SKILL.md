---
name: build
description: OpenMauSujiR をビルドして dist に配置する。ソースを変更した後や、「ビルドして」「配置して」と頼まれたときに使う。
---
# ビルドと配置

1. `pwsh -File scripts\build.ps1 -NoDeploy` を実行する。文字コード、改行、使わないと決めた関数の検査(`scripts\check-source.ps1`)もここで行われる。
2. エラーと警告を確認する。警告が増えていたら原因を直す。抑制はしない。
3. `verify` スキルの表に従って確認する。
4. 配置するときは `pwsh -File scripts\build.ps1` を実行する。確認したものと同じファイルを置きたいときは、作り直さずに `x64\Release` から写す(ビルドし直すと別のファイルになる)。
   「実行中のため配置できません」と出たら、トレイメニューから終了してもらう。プロセスを強制終了しない。

| 症状 | 対処 |
|---|---|
| LNK1104 で `MauHook.dll` を開けない | 他のアプリが旧DLLを使用中。`build.ps1` 経由なら自動で退避される |
| 日本語の行で C4819 や構文エラー | BOMが消えた。`.agents/rules/encoding.md` を参照 |
| Build Tools が見つからない | Visual Studio 2026 か 2022 (Build Tools でも可) の C++ ワークロードが必要。導入は利用者に確認する |
