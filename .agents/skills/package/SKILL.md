---
name: package
description: ポータブルzipとインストーラーを作る。「配布物を作って」「インストーラーを作って」「リリース用にまとめて」と頼まれたときに使う。
---
# 配布物の作成

1. `verify` スキルで動作を確認しておく。
2. `pwsh -File scripts\package.ps1 -NoBuild` を実行する(確認済みの `x64\Release` をそのまま使う。ビルドから行うなら `-NoBuild` を外す)。`dist\release` に zip、setup.exe、SHA256 の一覧ができる。
3. zip の中身を確認する。`config.xml` は入れない(更新で利用者の設定を上書きしないため)。
4. zip の中の exe が、確認した exe と同じかハッシュで確かめる。

インストーラーは、開発に使うPCで実行しない。制約は `.agents/rules/installer.md`。

- 定義は `installer\OpenMauSujiR.iss`。`AppId` は変えない(変えると更新ではなく別のアプリになる)。
- `CloseApplications=no` を外さない。`MauHook.dll` を読み込んだ無関係なアプリを閉じるよう求めてしまう。
- 配布物は未署名。公開は利用者に頼まれたときだけ行う。

## Inno Setup がないとき

`tools\InnoSetup` に Inno Setup 7 を置く。取得は利用者に確認する。公式の配布元は GitHub の `jrsoftware/issrc`。
SHA256 を `winget show JRSoftware.InnoSetup.7` の値と照合し、署名が有効なことを確かめてから、次のように展開する(Windowsには登録されない)。

```powershell
.\innosetup-7.1.1-x64.exe /PORTABLE=1 /CURRENTUSER /VERYSILENT /DIR="<プロジェクト>\tools\InnoSetup"
```
