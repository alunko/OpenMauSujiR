#pragma once

//ダークモード。Windowsの「アプリモードを選ぶ」に合わせて、ダイアログとメニューの配色を切り替える
//公開されているAPIだけを使う。ハイコントラストのときは何もしない

//この変数がある間、このスレッドで開くダイアログを配色の対象にする
class DarkDialogScope
{
public:
	DarkDialogScope();
	~DarkDialogScope();
};

//この変数がある間に開くダイアログは対象にしない(ファイルを選ぶ画面など、中身を描き替えられないもの)
class DarkDialogExclude
{
public:
	DarkDialogExclude();
	~DarkDialogExclude();
};

COLORREF DarkGrayText();	//使えない項目の文字の色
int ShowMessage(HWND hWnd, LPCTSTR lpText, LPCTSTR lpCaption, UINT uType);
BOOL ShowPopupMenu(HMENU hMenu, UINT uFlags, int x, int y, HWND hWnd);
