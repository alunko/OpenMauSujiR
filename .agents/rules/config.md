---
paths:
  - "MauSuji/main.cpp"
  - "MauSuji/config.xml"
---
# 設定ファイルと互換性

v1.33 の `config.xml` を、項目を失わずに読み込めることを保つ。

- 既存の属性名と値の意味を変えない。画面の名前を変えても、属性名はそのままにする。
- 知らない属性は無視される。属性がないときの初期値は、`ConfigReadXml` の先頭で決まる。初期値を変えると、v1.33 から移った人にも影響する。
- 同じ属性名が別の意味で使われている。`Main` の `WheelRedirect` は「スクロールを監視する」。`Target` の `WheelRedirect` は、廃止した「非アクティブでもスクロール」。

項目を足す、消すときに直す場所:

1. `CONFIG`、`TARGETWINDOW`、`TARGETITEM` とグローバル変数
2. `ConfigReadXml`(初期値と読み込み)と `ConfigWriteXml`
3. グローバル変数と `CONFIG` の間の写し(両方向。`TARGETITEM` への写しもある)
4. `IniRead` と `IniWrite`
5. 画面: `.rc`、`resource.h`、初期化、`WM_COMMAND`、有効と無効の切り替え、ターゲット一覧のツールチップ
6. フックDLLに渡すものは `ApplyConfig`、トレイメニューにあるものは `MakeTrayMenu`
7. `OpenMauSuji.txt` の更新履歴、`docs/architecture.md`

コマンドの種類を足すときは、`ConfigReadXml` の2か所(知っている番号の一覧と、値の読み込み)と `ConfigWriteXml` を直す。一覧にない番号は、読み込みで捨てられて設定から消える。

最後に、v1.33 の設定と、消した属性が残る設定を読み込んで保存し、他の項目が変わらないことを確かめる。
