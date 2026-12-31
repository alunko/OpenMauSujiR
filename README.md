# [OpenMauSujiR](https://github.com/alunko/OpenMauSujiR)

Windows 11 用のマウスジェスチャーソフトです。
右ボタンを押しながらマウスを左に動かすと「戻る」、のように、マウスの動きに操作を割り当てられます。

[OpenMauSuji](https://github.com/ukbox/OpenMauSuji) v1.33(435氏)を改修した派生版です。OpenMauSuji は、ピロ氏の「 マウ筋 」の派生版です。
元の作者とは関係がないので、このソフトの不具合を元の作者に問い合わせないでください。

## ダウンロード

**[最新版をダウンロード](https://github.com/alunko/OpenMauSujiR/releases/latest)**

開いたページの「Assets」から、どちらかを選びます。

| 種類 | ファイル | 導入の方法 |
|---|---|---|
| インストーラー版 | `OpenMauSujiR-<版>-x64-setup.exe` | 実行して、画面の案内に従う |
| ポータブル版 | `OpenMauSujiR-<版>-x64-portable.zip` | 書き込みのできるフォルダに展開し、`OpenMauSujiR.exe` を起動する |

署名をしていないため、実行するときにWindowsの警告が出る場合があります。

## 対応環境

Windows 11(64bit)で動きます。

管理者権限で動いているアプリ(タスクマネージャーなど)にも対応しました。
そのため、最初の設定では、起動するたびにWindowsの確認画面(UAC)が出ます。出さない設定もあります(ヘルプの[「管理者として使う」](https://alunko.github.io/OpenMauSujiR/help.html#admin))。

## 使い方

- 操作と設定の説明: [ヘルプ](https://alunko.github.io/OpenMauSujiR/help.html)(付属の `help.html` と同じ内容)
- 更新、アンインストール、更新履歴: [OpenMauSuji.txt](OpenMauSuji.txt)

元の OpenMauSuji と同時には起動できません。

## OpenMauSuji v1.33 との違い

### 追加した機能

| 分野 | 機能 |
|---|---|
| ジェスチャー | Alt キーや Windows キーを押しながらのジェスチャー。ボタンを押したまま動かさずに待つと実行する「ホールド」 |
| ジェスチャーの登録 | マウスを実際に動かして登録する「描いて入力」 |
| コマンド | ウィンドウを画面の左半分や3分の1などの大きさに合わせる「画面の割合で配置」 |
| エクスプローラー | 右クリックしたときに、Windows 11 の新しいメニューではなく、以前の形のメニューを開く設定 |
| スクロール | スクロールの操作を監視せず、そのままアプリに任せる設定。ホイールを使うジェスチャーは使えなくなる |
| 起動 | Windowsにサインインしたときに自動で起動する設定。確認画面を出さずに、管理者権限で起動することもできる |
| 画面 | Windowsのダークモードに合わせた配色 |
| 困ったとき | ジェスチャーが動かない理由を調べる「ジェスチャー診断」。ブラウザーで読めるヘルプ |

### 変更した点

- Windows 11 と、表示を拡大している画面に対応しました。
- Microsoft Store から入れたアプリを、アプリごとに区別して設定できるようにしました。
- 最初から登録されているブラウザーを、Edge、Chrome、Firefox、Brave、Vivaldi に変えました。
- 同じ操作を2つ登録しようとすると、確認の画面を出すようにしました。
- 設定「マウスメッセージを横取り」の名前を、「ジェスチャー成立時に元マウスメッセージをアプリへ送信しない」に変えました。動作は同じです。
- 設定「非アクティブでもスクロール」をなくしました。Windowsの「設定」の「マウス」に、同じ働きの設定があります。
- インストーラー版を用意し、アイコンを描き直しました。

### 修正した不具合

- 一部のアプリで、スクロールがガタつく。
- コマンドの待ち時間などで、マウスの動きが遅れる。応答しないウィンドウの上で、マウスが止まる場合がある。
- 絵文字などを含む設定を保存すると、登録したジェスチャーが消える場合がある。
- 主モニターの左や上に置いたモニターで、画面の隅を使う「コーナーマウス」が動かない。

### 脆弱性の修正

元の OpenMauSuji v1.33 のコードにあった、次の問題を修正しました。

| 元のコードの問題 | 起こり得ること | 対応 |
|---|---|---|
| 設定ファイル(`config.xml`、ini)の値の長さ、個数、番号を確かめずに使う | 細工された設定ファイルを読み込むと、メモリが壊れて異常終了する。不正な処理に悪用されるおそれもある | 読み込むときと使うときに、範囲と長さを確かめる |
| 設定をXMLの文字列にする処理で、同じメモリを2回解放する | メモリの管理情報が壊れ、異常終了などにつながる | 1回だけ解放する |
| コマンド「SendMessage」で、相手のアプリが結果を書き込む種類のメッセージも送れる | 相手が長い文字列を返すと、メモリが壊れる | その種類のメッセージは送らない |
| フックの制御用の値を、ほかのアプリも書き換えられる共有メモリに置いている | ほかのアプリが、フックを止めたり、送るメッセージを変えたりできる | 制御用の値を共有メモリから外し、共有する値を必要なものだけに減らす |
| カーソルの画像と音に、ネットワーク上のファイルを指定できる | 細工された設定ファイルで、外部のPCへ接続させられ、認証の情報を送るおそれがある | ネットワーク上のファイルは読み込まない |
| `dwmapi.dll` などのWindowsの部品を、exeと同じフォルダからも探す | 同じフォルダに置かれた偽の部品を読み込むおそれがある | Windowsのフォルダからだけ読み込む |

このほか、管理者権限で動くことに合わせた対策を加えています。たとえば、ジェスチャーから起動したアプリは、管理者権限では動きません。

### 古いAPIの置き換え

Microsoft の文書で非推奨、旧機能、互換用とされているAPIを、新しいものに置き換えました。

| 用途 | 以前 | 現在 |
|---|---|---|
| 文字列 | `lstrcpy`、`lstrcat`、`wsprintf` など | 書き込み先の大きさを確かめる `StringCch` 系 |
| ファイルのパス | `PathRemoveFileSpec`、`PathAppend` など | `PathCch` 系 |
| キーとマウスの入力 | `keybd_event`、`mouse_event` | `SendInput` |
| ファイルの選択 | `GetOpenFileName`、`GetSaveFileName` | `IFileOpenDialog`、`IFileSaveDialog` |
| 音の再生 | `PlaySound` | Media Foundation |
| iniの読み書き | `GetPrivateProfileString` など | 専用の処理 |
| アイコン、メニューなど | `LoadIcon`、`InsertMenu`、`IsHungAppWindow` など | `LoadImage`、`InsertMenuItem`、`SendMessageTimeout` など |

細かい変更は、[OpenMauSuji.txt](OpenMauSuji.txt) の更新履歴にあります。

## ソースコード

ソースコードは、GitHubで公開しています。

- OpenMauSujiR: [https://github.com/alunko/OpenMauSujiR](https://github.com/alunko/OpenMauSujiR)
- 元の OpenMauSuji: [https://github.com/ukbox/OpenMauSuji](https://github.com/ukbox/OpenMauSuji)

## ビルド

Visual Studio 2026 または 2022 で `MauSuji.sln` を開き、構成を Release、プラットフォームを x64 にしてビルドします。Build Tools だけでもビルドできます。
どちらの場合も、「C++ によるデスクトップ開発」と Windows 11 SDK が必要です。

## ライセンス

MIT License([LICENSE.txt](LICENSE.txt))。元のソフト「マウ筋」の著作権はピロ氏に、OpenMauSuji の改変部分の著作権は435氏にあります。
