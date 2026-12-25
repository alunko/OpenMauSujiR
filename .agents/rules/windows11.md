---
paths:
  - "MauSuji/**"
---
# Windows 11 / DPI / マルチモニター

- 対象は Windows 10 1703 以降と Windows 11。`WINVER` は `0x0A00`。それより古いOS向けの分岐は足さない。
- DPIは Per-Monitor V2。座標はすべて物理ピクセル。
- 設定ファイルの距離とフォントの高さは 96dpi 基準。使うときに `ScaleForCursor` / `CreateNaviFont` で変換し、保存値は変えない。
- 仮想画面の原点は負になり得る。`SM_CXVIRTUALSCREEN` は `SM_XVIRTUALSCREEN` と組で使う。
- モニター構成は実行中に変わる。画面サイズを `static` に保存しない。
- ストアアプリの枠は `ApplicationFrameHost.exe` が持つ。実際のアプリは `ResolveFrameWindow` で求める。
- 公式文書で非推奨、旧機能、互換用とされているAPIを新しく使わない。文字列は `CopyText` `FormatText` などを使う。後継の一覧は `docs/architecture.md` の「古いAPIの置き換え」。主なものは `scripts/check-source.ps1` がビルドのたびに検査する。
- Windowsの標準機能と重なる機能は足さない。「非アクティブでもスクロール」は、この理由で削除した。
