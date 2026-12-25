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

取得は利用者に確認する。次のスクリプトが、公式の配布元(GitHub の `jrsoftware/issrc`)から取得し、SHA256 と署名を確かめて `tools\InnoSetup` に展開する(Windowsには登録されない)。

```powershell
pwsh -File scripts\get-innosetup.ps1
```

## GitHubでのリリース

1. 版を上げた変更を `main` に取り込んでもらう。
2. `main` の最新のコミットにタグ `v<版>` を付けて送ってもらう。タグを付けられるのは、リポジトリの持ち主だけにする。GitHubが配布物を作り、ビルドの証明を付けて、リリースの下書きを作る。
3. 公開の前に、下書きの3つのファイルが差し替えられていないか、証明で確かめる(GitHub CLI が必要)。
   `gh attestation verify <ファイル> --repo alunko/OpenMauSujiR --signer-workflow alunko/OpenMauSujiR/.github/workflows/build.yml --source-ref refs/tags/v<版>`
4. 説明の文面を利用者に見せる。公開は利用者が行う。
5. 公開する配布物は、GitHubで作られたものを使う。手元で作ったものに差し替えると、証明が合わなくなる。
