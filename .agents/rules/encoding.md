---
paths:
  - "{MauSuji,MauHook,scripts,installer}/**"
  - "*.{txt,md,html,sln}"
---
# 文字コードと改行

| ファイル | 文字コード |
|---|---|
| `main.cpp` `DarkMode.*` `main.h` `plugin.h` `MauHook.cpp` `MauSuji.rc` `OpenMauSuji.txt` | UTF-8 (BOM付き) |
| `resource.h` `stdafx.*` `MauHook.h` `MauHook.def` | ASCII。日本語を書かない |

- 改行はすべて CRLF。
- CP932 (Shift_JIS) のファイルは使わない。`MauSuji.rc` の `#pragma code_page(65001)` を消したり変えたりしない。日本語が壊れる。
- 元の v1.33 の `MauSuji.rc` と `OpenMauSuji.txt` は CP932。古い版と比べるときは、CP932 を指定して読む。
- BOMがないと MSVC が日本語を CP932 と解釈する。文字コード、BOM、改行は `scripts/check-source.ps1` が検査する(ビルドのたびに動く)。
