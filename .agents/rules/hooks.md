---
paths:
  - "MauHook/**"
  - "MauSuji/main.cpp"
---
# マウスフック

- ボタンとホイールは `WH_MOUSE_LL` だけで検出する。`WH_MOUSE` に戻さない(ビット数が違うアプリやストアアプリに届かない)。
- 低レベルフックは本体のメインスレッドで動く。応答が遅いとマウス全体が固まり、Windowsがフックを外す。
  - 他のウィンドウへの `SendMessage` は避け、`SendMessageTimeout` + `SMTO_ABORTIFHUNG` を使う。
  - `AttachThreadInput` や `SetFocus` はフックの中で呼ばず、`SETFOCUS_MSG` で後回しにする(`RequestFocus` を使う)。
- コマンドは `RunCommandJob` が専用のスレッドで実行する。
  - 新しいコマンドもここに足し、`Job` と `Step` に写したものだけを使う。本体の変数やフックDLLの状態は、メインスレッドにメッセージで頼む。
  - 待つときは `WaitCommand` を使う。`Sleep` では終了時に打ち切れない。
- メインスレッドで `Sleep` しない。クリックを送り直すときは `StartReplay` を使い、`BeginReplay` と `CloseReplay` で囲む。
- 低レベルフックの中から入力を送らない。元の入力を握りつぶせなくなる。
- 押下を握りつぶしたボタンは解放も握りつぶし、通した押下の解放は必ず通す。これを `Swallowed` で管理している。崩すとボタンが押されたままになる。
- 握りつぶしたボタンは `GetKeyState` に反映されない。`IsMouseButtonDown` を使う。
- 自分で送る `SendInput` の入力には必ず `MAUSUJI_EXTRAINFO` を付ける。付け忘れると自分の入力をジェスチャーとして拾う。
- `WM_xBUTTONDBLCLK` は低レベルフックには来ない。ダブルクリックは `DoubleClickFlag` で判定する。
- ホイールは高頻度で届く(トラックポイントや高精度ホイールでは1秒に100回以上)。使わないときは、ウィンドウ操作やプロセスの照会をせずにすぐ返す。
- 「スクロールのフックを一切しない」(`IgnoreScrollFlag`)がオンのとき、ホイールには何もしない。新しいスクロール機能を足すときも守る。
- `.mshared` の値で、本体が送るメッセージや動作を決めない。
- `MauHook.dll` を一時フォルダなど毎回違う場所から動かさない。登録できるDLLの数はWindows全体で限られる。画面の確認は `scripts/capture-settings.ps1` の決まったフォルダで行う。
- 前面を移す処理は、使用中のアプリが出した一覧やメニューを対象にしない(`ActivateWheelTarget`)。閉じてしまう。
- `.mshared` に置くのは、注入先のDLLが参照する変数だけ。低い権限のプロセスからも書き換えられる。
- DLLは他のアプリに読み込まれたまま残る。上書きできないときは名前を変えて退避する(`build.ps1` が行う)。
- キーボードのフックは常駐させない。AltかWinを押したジェスチャーの間だけ使い、それ以外のキーを調べたり記録したりしない。
- フックと同じスレッドから、`SendInput` でマウスのボタンを送らない。他の入力と互いに待ち合って止まる。`SendInputAsync` を使う。
- マウスの操作中に位置を移すときは `SetCursorPos` を使わない。処理中の移動で上書きされる。`SendInputAsync` で絶対座標の移動を送る。
