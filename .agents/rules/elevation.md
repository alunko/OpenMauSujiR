---
paths:
  - "{MauSuji,MauHook}/**/*.{cpp,h,xml}"
---
# 権限 (UAC / UIPI)

前提: 通常権限のプロセスは、管理者権限のウィンドウの入力をフックできず、メッセージも送れない。
対応方法は「本体を管理者として動かす」こと。フックやメッセージの工夫では越えられない。

- マニフェストは `asInvoker` のままにする。昇格は、利用者がトレイメニューで選んだときと、設定「起動時に管理者へ切り替える」(初期値はオン)がオンのときだけ行う。
- `/restart` 付きの起動では自動で昇格しない(繰り返しを防ぐ)。標準ユーザーでは切り替えない(`CanElevateSelf`)。
- テストで使う設定には `RunElevated="0"` を書く。書かないとUACの確認が出て止まる。
- UACの確認なしの起動は、タスクスケジューラだけで行う。登録できる条件は `IsTaskLocation`。
- 昇格中にアプリを起動するときは `ShellExecuteUnelevated` を使う。`ShellExecute` や `CreateProcess` を直接使うと、起動先が管理者権限を引き継ぐ。失敗しても昇格したまま起動しない。
- 低い権限から受け取るメッセージは `AllowLowerIntegrityMessages` で個別に許可する。
  - 許可してよいのは、画面を開く程度の無害なものだけ。
  - `MAUHOOK_MSG` や `WM_COMMAND` は許可しない。他のアプリから管理者権限で操作を実行できてしまう。
- 昇格したプロセスの名前付きオブジェクトを通常権限で開くと `ERROR_ACCESS_DENIED` になる。`ERROR_ALREADY_EXISTS` だけで判定しない。
- 他プロセスの情報は `PROCESS_QUERY_LIMITED_INFORMATION` で取得する。
- UACの無効化、UACを回避する手法、`uiAccess=true` の未署名での利用は採用しない。
