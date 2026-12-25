#include "stdafx.h"
#include <dwmapi.h>
#include <windowsx.h>
#include <oleacc.h>
#include <roapi.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include <windows.ui.viewmanagement.h>
#include "DarkMode.h"

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "runtimeobject.lib")

using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;
using namespace ABI::Windows::UI::ViewManagement;

#define COLOR_BACK		RGB(0x20, 0x20, 0x20)	//画面の地
#define COLOR_FIELD		RGB(0x2D, 0x2D, 0x2D)	//入力欄、メニュー、一覧の見出し
#define COLOR_LIST		RGB(0x19, 0x19, 0x19)	//一覧。選択中の行と見分けられるように暗くする
#define COLOR_BUTTON	RGB(0x37, 0x37, 0x37)
#define COLOR_HOT		RGB(0x43, 0x43, 0x43)
#define COLOR_PRESSED	RGB(0x2A, 0x2A, 0x2A)
#define COLOR_LINE		RGB(0x5C, 0x5C, 0x5C)
#define COLOR_MARK		RGB(0x9E, 0x9E, 0x9E)	//チェックボックスの枠
#define COLOR_TEXT		RGB(0xF3, 0xF3, 0xF3)
#define COLOR_GRAY		RGB(0x8C, 0x8C, 0x8C)

#define ID_RECHECKTIMER	0x4D53	//ダイアログ側のタイマーと重ならない番号

static BOOL Dark = FALSE;
static COLORREF Accent = RGB(0x4C, 0xC2, 0xFF);
static HBRUSH hBrushBack, hBrushField;
static HHOOK hDialogHook = NULL;
static int ScopeCount = 0, ExcludeCount = 0;
static BOOL NextIsMessage = FALSE;	//次に開くのはメッセージボックス

static LRESULT CALLBACK DialogSubclass(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

static void UpdateColors()
{
	HIGHCONTRAST hc = {sizeof(hc)};

	Dark = FALSE;
	if(!hBrushBack)
	{
		hBrushBack = CreateSolidBrush(COLOR_BACK);
		hBrushField = CreateSolidBrush(COLOR_FIELD);
	}
#ifdef DARKMODE_TEST_LIGHT
	return;
#endif
	if(SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && hc.dwFlags & HCF_HIGHCONTRASTON)
		return;

	HRESULT hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	{
		ComPtr<IInspectable> pSettings;
		ComPtr<IUISettings3> pColors;
		ABI::Windows::UI::Color Color;

		if(SUCCEEDED(RoActivateInstance(HStringReference(RuntimeClass_Windows_UI_ViewManagement_UISettings).Get(), &pSettings)) &&
			SUCCEEDED(pSettings.As(&pColors)) && SUCCEEDED(pColors->GetColorValue(UIColorType_Foreground, &Color)))
		{
			//文字の色が明るければダークモード
			Dark = 5 * Color.G + 2 * Color.R + Color.B > 8 * 128;
			if(SUCCEEDED(pColors->GetColorValue(UIColorType_AccentLight2, &Color)))
				Accent = RGB(Color.R, Color.G, Color.B);
		}
	}
	if(SUCCEEDED(hrInit))
		CoUninitialize();
}

COLORREF DarkGrayText()
{
	return Dark ? COLOR_GRAY : GetSysColor(COLOR_GRAYTEXT);
}

//--------------------------------------------------------------------------- 描画

static Gdiplus::Color ToColor(COLORREF c)
{
	return Gdiplus::Color(GetRValue(c), GetGValue(c), GetBValue(c));
}

static int Scale(HWND hWnd, int Value)
{
	return MulDiv(Value, GetDpiForWindow(hWnd), 96);
}

static void FillColor(HDC hdc, const RECT* rc, COLORREF Color)
{
	COLORREF Old = SetDCBrushColor(hdc, Color);
	FillRect(hdc, rc, (HBRUSH)GetStockObject(DC_BRUSH));
	SetDCBrushColor(hdc, Old);
}

static void FrameColor(HDC hdc, const RECT* rc, COLORREF Color)
{
	COLORREF Old = SetDCBrushColor(hdc, Color);
	FrameRect(hdc, rc, (HBRUSH)GetStockObject(DC_BRUSH));
	SetDCBrushColor(hdc, Old);
}

static void RoundBox(HDC hdc, const RECT& rc, int Radius, COLORREF Fill, COLORREF Line)
{
	Gdiplus::Graphics g(hdc);
	Gdiplus::GraphicsPath Path;
	Gdiplus::SolidBrush Brush(ToColor(Fill));
	Gdiplus::Pen Pen(ToColor(Line));
	int d = Radius * 2, x = rc.left, y = rc.top, w = rc.right - rc.left - 1, h = rc.bottom - rc.top - 1;

	if(d > min(w, h))
		d = min(w, h);
	if(d < 1)
		return;
	g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	Path.AddArc(x, y, d, d, 180, 90);
	Path.AddArc(x + w - d, y, d, d, 270, 90);
	Path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
	Path.AddArc(x, y + h - d, d, d, 90, 90);
	Path.CloseFigure();
	g.FillPath(&Brush, &Path);
	g.DrawPath(&Pen, &Path);
}

//折れ線。チェックマークと矢印に使う。座標は rc を 16x16 とみなした位置
static void DrawMark(HDC hdc, const RECT& rc, const Gdiplus::PointF* Points, COLORREF Color, float Width)
{
	Gdiplus::Graphics g(hdc);
	float Unit = (rc.right - rc.left) / 16.0f;
	Gdiplus::Pen Pen(ToColor(Color), Width * Unit);
	Gdiplus::PointF p[3];

	for(int i = 0; i < 3; i++)
		p[i] = Gdiplus::PointF(rc.left + Points[i].X * Unit, rc.top + Points[i].Y * Unit);
	g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	g.DrawLines(&Pen, p, 3);
}

static const Gdiplus::PointF CheckPoints[] = {{3.8f, 8.2f}, {6.8f, 11.2f}, {12.2f, 5.2f}};
static const Gdiplus::PointF DownPoints[] = {{4.0f, 6.0f}, {8.0f, 10.0f}, {12.0f, 6.0f}};
static const Gdiplus::PointF RightPoints[] = {{6.0f, 4.0f}, {10.0f, 8.0f}, {6.0f, 12.0f}};

static HFONT SelectControlFont(HDC hdc, HWND hWnd)
{
	HFONT hFont = (HFONT)SendMessage(hWnd, WM_GETFONT, 0, 0);
	return (HFONT)SelectObject(hdc, hFont ? hFont : GetStockObject(DEFAULT_GUI_FONT));
}

static void DrawControlText(HDC hdc, HWND hWnd, RECT rc, COLORREF Color, UINT Format)
{
	TCHAR szText[512];
	HFONT hOld = SelectControlFont(hdc, hWnd);

	GetWindowText(hWnd, szText, ARRAYSIZE(szText));
	SetBkMode(hdc, TRANSPARENT);
	SetTextColor(hdc, Color);
	if(Format & DT_WORDBREAK)	//DT_VCENTER は1行のときしか効かない
	{
		RECT rcText = rc;

		DrawText(hdc, szText, -1, &rcText, Format | DT_CALCRECT);
		rc.top += max(0, ((rc.bottom - rc.top) - (rcText.bottom - rcText.top)) / 2);
	}
	DrawText(hdc, szText, -1, &rc, Format);
	SelectObject(hdc, hOld);
}

//ボタン、チェックボックス、ラジオボタン
static LRESULT DrawButton(const NMCUSTOMDRAW* cd)
{
	HWND hWnd = cd->hdr.hwndFrom;
	HDC hdc = cd->hdc;
	RECT rc = cd->rc;
	DWORD Style = (DWORD)GetWindowLongPtr(hWnd, GWL_STYLE), Type = Style & BS_TYPEMASK;
	LRESULT UiState = SendMessage(hWnd, WM_QUERYUISTATE, 0, 0);
	BOOL Disabled = !IsWindowEnabled(hWnd), Hot = cd->uItemState & CDIS_HOT, Pressed = cd->uItemState & CDIS_SELECTED;
	BOOL Radio = Type == BS_RADIOBUTTON || Type == BS_AUTORADIOBUTTON;
	BOOL Check = Radio || Type == BS_CHECKBOX || Type == BS_AUTOCHECKBOX;
	BOOL Checked = Check && SendMessage(hWnd, BM_GETCHECK, 0, 0) == BST_CHECKED;
	UINT Format = DT_VCENTER | DT_SINGLELINE | ((UiState & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0);
	COLORREF Text = Disabled ? COLOR_GRAY : COLOR_TEXT;

	if(cd->dwDrawStage != CDDS_PREPAINT)
		return CDRF_DODEFAULT;
	if(!Check && Type != BS_PUSHBUTTON && Type != BS_DEFPUSHBUTTON)
		return CDRF_DODEFAULT;

	FillColor(hdc, &rc, COLOR_BACK);
	if(Check && !(Style & BS_PUSHLIKE))
	{
		int Size = Scale(hWnd, 14);
		RECT Box = {rc.left, rc.top + (rc.bottom - rc.top - Size) / 2, rc.left + Size, 0};
		COLORREF Fill = Checked ? (Disabled ? COLOR_LINE : Accent) : Pressed ? COLOR_PRESSED : Hot ? COLOR_HOT : COLOR_FIELD;
		COLORREF Line = Checked ? Fill : Disabled ? COLOR_LINE : COLOR_MARK;

		Box.bottom = Box.top + Size;
		RoundBox(hdc, Box, Radio ? Size : Scale(hWnd, 3), Fill, Line);
		if(Checked && Radio)
		{
			RECT Dot = Box;
			InflateRect(&Dot, -Scale(hWnd, 4), -Scale(hWnd, 4));
			RoundBox(hdc, Dot, Size, COLOR_BACK, COLOR_BACK);
		}
		else if(Checked)
			DrawMark(hdc, Box, CheckPoints, COLOR_BACK, 1.8f);
		rc.left = Box.right + Scale(hWnd, 4);
		if(Style & BS_MULTILINE)
			Format = (Format & ~(DT_SINGLELINE | DT_VCENTER)) | DT_WORDBREAK;
		DrawControlText(hdc, hWnd, rc, Text, Format | DT_LEFT);
		if(cd->uItemState & CDIS_FOCUS && !(UiState & UISF_HIDEFOCUS))
			FrameColor(hdc, &rc, COLOR_MARK);
		return CDRF_SKIPDEFAULT;
	}

	BOOL Focus = cd->uItemState & CDIS_FOCUS && !(UiState & UISF_HIDEFOCUS);
	COLORREF Fill = Disabled ? COLOR_PRESSED : Checked ? Accent : Pressed ? COLOR_PRESSED : Hot ? COLOR_HOT : COLOR_BUTTON;
	RoundBox(hdc, rc, Scale(hWnd, 4), Fill, Focus ? COLOR_TEXT : Type == BS_DEFPUSHBUTTON ? Accent : Disabled ? COLOR_BUTTON : COLOR_LINE);
	DrawControlText(hdc, hWnd, rc, Checked && !Disabled ? COLOR_BACK : Text, Format | DT_CENTER);
	return CDRF_SKIPDEFAULT;
}

static LRESULT DrawTrackBar(const NMCUSTOMDRAW* cd)
{
	RECT rc = cd->rc;
	BOOL Disabled = !IsWindowEnabled(cd->hdr.hwndFrom);

	switch(cd->dwDrawStage)
	{
	case CDDS_PREPAINT:
		return CDRF_NOTIFYITEMDRAW;
	case CDDS_ITEMPREPAINT:
		if(cd->dwItemSpec == TBCD_CHANNEL)
		{
			FillColor(cd->hdc, &rc, COLOR_LINE);
			return CDRF_SKIPDEFAULT;
		}
		if(cd->dwItemSpec == TBCD_THUMB)
		{
			RoundBox(cd->hdc, rc, Scale(cd->hdr.hwndFrom, 3), Disabled ? COLOR_LINE : cd->uItemState & CDIS_SELECTED ? COLOR_TEXT : Accent, COLOR_BACK);
			return CDRF_SKIPDEFAULT;
		}
		break;
	}
	return CDRF_DODEFAULT;
}

//--------------------------------------------------------------------------- 部品

static void PaintGroupBox(HWND hWnd)
{
	PAINTSTRUCT ps;
	HDC hdc = BeginPaint(hWnd, &ps);
	RECT rc, rcText = {0};
	TCHAR szText[256];
	HFONT hOld = SelectControlFont(hdc, hWnd);

	GetClientRect(hWnd, &rc);
	GetWindowText(hWnd, szText, ARRAYSIZE(szText));
	DrawText(hdc, szText, -1, &rcText, DT_CALCRECT | DT_SINGLELINE);
	SelectObject(hdc, hOld);
	OffsetRect(&rcText, Scale(hWnd, 9), 0);
	rc.top += rcText.bottom / 2;
	//中の部品を消さないように、枠と文字だけを描く
	FrameColor(hdc, &rc, COLOR_LINE);
	if(szText[0])
	{
		RECT rcGap = rcText;
		InflateRect(&rcGap, Scale(hWnd, 3), 0);
		FillColor(hdc, &rcGap, COLOR_BACK);
		DrawControlText(hdc, hWnd, rcText, IsWindowEnabled(hWnd) ? COLOR_TEXT : COLOR_GRAY, DT_SINGLELINE);
	}
	EndPaint(hWnd, &ps);
}

static void PaintDisabledStatic(HWND hWnd)
{
	PAINTSTRUCT ps;
	HDC hdc = BeginPaint(hWnd, &ps);
	RECT rc;
	DWORD Style = (DWORD)GetWindowLongPtr(hWnd, GWL_STYLE);
	UINT Format = (Style & SS_TYPEMASK) == SS_CENTER ? DT_CENTER : (Style & SS_TYPEMASK) == SS_RIGHT ? DT_RIGHT : DT_LEFT;

	GetClientRect(hWnd, &rc);
	FillColor(hdc, &rc, COLOR_BACK);
	DrawControlText(hdc, hWnd, rc, COLOR_GRAY, Format | (Style & SS_CENTERIMAGE ? DT_VCENTER | DT_SINGLELINE : DT_WORDBREAK));
	EndPaint(hWnd, &ps);
}

static void PaintComboBox(HWND hWnd)
{
	PAINTSTRUCT ps;
	COMBOBOXINFO ci = {sizeof(ci)};
	HDC hdc = BeginPaint(hWnd, &ps);
	RECT rc, Arrow;
	BOOL Disabled = !IsWindowEnabled(hWnd), Focus = GetFocus() == hWnd;
	int Size = Scale(hWnd, 12);

	GetComboBoxInfo(hWnd, &ci);
	GetClientRect(hWnd, &rc);
	if(ci.hwndItem && ci.hwndItem != hWnd)
	{
		//文字は中の入力欄が描く
		RECT rcItem;
		GetWindowRect(ci.hwndItem, &rcItem);
		MapWindowPoints(NULL, hWnd, (LPPOINT)&rcItem, 2);
		ExcludeClipRect(hdc, rcItem.left, rcItem.top, rcItem.right, rcItem.bottom);
		Focus = GetFocus() == ci.hwndItem;
	}
	FillColor(hdc, &rc, Disabled ? COLOR_BACK : COLOR_FIELD);
	FrameColor(hdc, &rc, Focus ? Accent : COLOR_LINE);
	Arrow.left = (ci.rcButton.left + ci.rcButton.right - Size) / 2;
	Arrow.top = (rc.bottom - Size) / 2;
	Arrow.right = Arrow.left + Size;
	Arrow.bottom = Arrow.top + Size;
	DrawMark(hdc, Arrow, DownPoints, Disabled ? COLOR_GRAY : COLOR_TEXT, 1.6f);
	if(!ci.hwndItem || ci.hwndItem == hWnd)
	{
		int Index = ComboBox_GetCurSel(hWnd), Length = Index < 0 ? 0 : ComboBox_GetLBTextLen(hWnd, Index);
		if(Length > 0)
		{
			std::vector<TCHAR> Text(Length + 1);
			HFONT hOld = SelectControlFont(hdc, hWnd);
			RECT rcText = ci.rcItem;
			ComboBox_GetLBText(hWnd, Index, &Text[0]);
			SetBkMode(hdc, TRANSPARENT);
			SetTextColor(hdc, Disabled ? COLOR_GRAY : COLOR_TEXT);
			rcText.left += Scale(hWnd, 2);
			DrawText(hdc, &Text[0], -1, &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			SelectObject(hdc, hOld);
		}
	}
	EndPaint(hWnd, &ps);
}

//入力欄や一覧の枠
static void PaintBorder(HWND hWnd, COLORREF Outer, COLORREF Inner)
{
	HDC hdc = GetWindowDC(hWnd);
	RECT rcWindow, rcClient, rc;
	int Edge;

	GetWindowRect(hWnd, &rcWindow);
	GetClientRect(hWnd, &rcClient);
	MapWindowPoints(hWnd, NULL, (LPPOINT)&rcClient, 2);
	Edge = rcClient.left - rcWindow.left;
	rc = rcWindow;
	OffsetRect(&rc, -rcWindow.left, -rcWindow.top);
	if(Edge > 0)
	{
		for(int i = 0; i < Edge; i++, InflateRect(&rc, -1, -1))
			FrameColor(hdc, &rc, i ? Inner : Outer);
	}
	ReleaseDC(hWnd, hdc);
}

//一覧の見出し
static LRESULT DrawHeader(const NMCUSTOMDRAW* cd)
{
	HWND hHeader = cd->hdr.hwndFrom;
	RECT rc = cd->rc;

	if(cd->dwDrawStage == CDDS_PREPAINT)
		return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;
	if(cd->dwDrawStage == CDDS_POSTPAINT)
	{
		//最後の項目より右側
		RECT rcLast = {0};
		int Count = Header_GetItemCount(hHeader);
		GetClientRect(hHeader, &rc);
		if(Count > 0)
			Header_GetItemRect(hHeader, Count - 1, &rcLast);
		rc.left = rcLast.right;
		FillColor(cd->hdc, &rc, COLOR_FIELD);
		return CDRF_DODEFAULT;
	}
	if(cd->dwDrawStage != CDDS_ITEMPREPAINT)
		return CDRF_DODEFAULT;

	TCHAR szText[256] = TEXT("");
	HDITEM Item = {0};
	Item.mask = HDI_TEXT;
	Item.pszText = szText;
	Item.cchTextMax = ARRAYSIZE(szText);
	Header_GetItem(hHeader, (int)cd->dwItemSpec, &Item);
	FillColor(cd->hdc, &rc, cd->uItemState & CDIS_SELECTED ? COLOR_PRESSED : COLOR_FIELD);
	RECT rcLine = {rc.right - 1, rc.top, rc.right, rc.bottom};
	FillColor(cd->hdc, &rcLine, COLOR_LINE);
	rc.left += Scale(hHeader, 6);
	HFONT hOld = SelectControlFont(cd->hdc, hHeader);
	SetBkMode(cd->hdc, TRANSPARENT);
	SetTextColor(cd->hdc, COLOR_TEXT);
	DrawText(cd->hdc, szText, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
	SelectObject(cd->hdc, hOld);
	return CDRF_SKIPDEFAULT;
}

enum {KIND_OTHER, KIND_GROUPBOX, KIND_STATIC, KIND_COMBO, KIND_EDIT, KIND_LIST, KIND_TREE};

static int GetKind(HWND hWnd)
{
	TCHAR szClass[64] = TEXT("");
	DWORD Type = GetWindowLongPtr(hWnd, GWL_STYLE) & BS_TYPEMASK;

	GetClassName(hWnd, szClass, ARRAYSIZE(szClass));
	if(!lstrcmpi(szClass, WC_BUTTON))
		return Type == BS_GROUPBOX ? KIND_GROUPBOX : KIND_OTHER;
	if(!lstrcmpi(szClass, WC_STATIC))
		return KIND_STATIC;
	if(!lstrcmpi(szClass, WC_COMBOBOX))
		return KIND_COMBO;
	if(!lstrcmpi(szClass, WC_EDIT))
		return KIND_EDIT;
	if(!lstrcmpi(szClass, WC_LISTVIEW))
		return KIND_LIST;
	if(!lstrcmpi(szClass, WC_TREEVIEW))
		return KIND_TREE;
	return KIND_OTHER;
}

static LRESULT CALLBACK ControlSubclass(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uId, DWORD_PTR Kind)
{
	LRESULT Result;

	if(msg == WM_NCDESTROY)
		RemoveWindowSubclass(hWnd, ControlSubclass, uId);
	if(!Dark)
		return DefSubclassProc(hWnd, msg, wParam, lParam);

	switch(msg)
	{
	case WM_PAINT:
		if(Kind == KIND_GROUPBOX)
			return PaintGroupBox(hWnd), 0;
		if(Kind == KIND_COMBO && (GetWindowLongPtr(hWnd, GWL_STYLE) & 3) != CBS_SIMPLE)
			return PaintComboBox(hWnd), 0;
		if(Kind == KIND_COMBO)
		{
			//入力欄の周りの白い枠を消す
			COMBOBOXINFO ci = {sizeof(ci)};
			RECT rc;
			Result = DefSubclassProc(hWnd, msg, wParam, lParam);
			if(GetComboBoxInfo(hWnd, &ci) && ci.hwndItem && ci.hwndItem != hWnd)
			{
				HDC hdc = GetDC(hWnd);
				GetWindowRect(ci.hwndItem, &rc);
				MapWindowPoints(NULL, hWnd, (LPPOINT)&rc, 2);
				ExcludeClipRect(hdc, rc.left, rc.top, rc.right, rc.bottom);
				GetClientRect(hWnd, &rc);
				if(ci.hwndList)
				{
					RECT rcList;
					GetWindowRect(ci.hwndList, &rcList);
					MapWindowPoints(NULL, hWnd, (LPPOINT)&rcList, 2);
					rc.bottom = rcList.top;
				}
				FillColor(hdc, &rc, COLOR_FIELD);
				FrameColor(hdc, &rc, GetFocus() == ci.hwndItem ? Accent : COLOR_LINE);
				ReleaseDC(hWnd, hdc);
			}
			return Result;
		}
		if(Kind == KIND_STATIC && !IsWindowEnabled(hWnd) && (GetWindowLongPtr(hWnd, GWL_STYLE) & SS_TYPEMASK) <= SS_RIGHT)
			return PaintDisabledStatic(hWnd), 0;
		break;
	case WM_NOTIFY:
		if(Kind == KIND_LIST && ((NMHDR*)lParam)->code == NM_CUSTOMDRAW && ((NMHDR*)lParam)->hwndFrom == ListView_GetHeader(hWnd))
			return DrawHeader((NMCUSTOMDRAW*)lParam);
		break;
	case WM_ERASEBKGND:
		if(Kind == KIND_GROUPBOX || Kind == KIND_COMBO)
			return TRUE;
		break;
	case WM_NCPAINT:
		if(Kind == KIND_EDIT || Kind == KIND_LIST || Kind == KIND_TREE || Kind == KIND_STATIC)
		{
			Result = DefSubclassProc(hWnd, msg, wParam, lParam);
			PaintBorder(hWnd, Kind == KIND_EDIT && GetFocus() == hWnd ? Accent : COLOR_LINE,
				Kind == KIND_STATIC ? COLOR_BACK : Kind == KIND_EDIT ? COLOR_FIELD : COLOR_LIST);
			return Result;
		}
		break;
	case WM_SETFOCUS:
	case WM_KILLFOCUS:
	case WM_ENABLE:
	case WM_SETTEXT:
	case CB_SETCURSEL:
		Result = DefSubclassProc(hWnd, msg, wParam, lParam);
		if(Kind == KIND_COMBO || Kind == KIND_GROUPBOX)
			InvalidateRect(hWnd, NULL, FALSE);
		else if(Kind == KIND_EDIT && msg != WM_SETTEXT)
			RedrawWindow(hWnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
		return Result;
	}
	return DefSubclassProc(hWnd, msg, wParam, lParam);
}

static void ApplyToControl(HWND hWnd)
{
	int Kind = GetKind(hWnd);
	LPCWSTR Theme = Dark ? L"DarkMode_Explorer" : L"Explorer";	//スクロールバーと選択中の行。暗いものがない環境では標準の見た目になる
	HWND hTip = NULL;

	if(Kind == KIND_OTHER)
		return;
	SetWindowSubclass(hWnd, ControlSubclass, 1, Kind);
	switch(Kind)
	{
	case KIND_LIST:
		SetWindowTheme(hWnd, Theme, NULL);
		ListView_SetBkColor(hWnd, Dark ? COLOR_LIST : GetSysColor(COLOR_WINDOW));
		ListView_SetTextBkColor(hWnd, Dark ? COLOR_LIST : GetSysColor(COLOR_WINDOW));
		ListView_SetTextColor(hWnd, Dark ? COLOR_TEXT : GetSysColor(COLOR_WINDOWTEXT));
		hTip = ListView_GetToolTips(hWnd);
		break;
	case KIND_TREE:
		SetWindowTheme(hWnd, Theme, NULL);
		TreeView_SetBkColor(hWnd, Dark ? COLOR_LIST : (COLORREF)-1);
		TreeView_SetTextColor(hWnd, Dark ? COLOR_TEXT : (COLORREF)-1);
		hTip = TreeView_GetToolTips(hWnd);
		break;
	case KIND_EDIT:
		if(Dark && (GetWindowLongPtr(hWnd, GWL_STYLE) & WS_VSCROLL))
			SetWindowTheme(hWnd, Theme, NULL);
		break;
	case KIND_COMBO:
		{
			COMBOBOXINFO ci = {sizeof(ci)};
			if(GetComboBoxInfo(hWnd, &ci) && ci.hwndList)
			{
				SetWindowTheme(ci.hwndList, Dark ? Theme : NULL, NULL);
				if((GetWindowLongPtr(hWnd, GWL_STYLE) & 3) == CBS_SIMPLE)	//一覧がいつも見えている
					SetWindowSubclass(ci.hwndList, ControlSubclass, 1, KIND_EDIT);
			}
		}
		break;
	}
	if(hTip)
		SetWindowTheme(hTip, Dark ? Theme : NULL, NULL);
}

//--------------------------------------------------------------------------- ダイアログ

static void ApplyToDialog(HWND hDlg)
{
	BOOL Value = Dark;

	if(!(GetWindowLongPtr(hDlg, GWL_STYLE) & WS_CHILD))
		DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &Value, sizeof(Value));
	for(HWND hChild = GetWindow(hDlg, GW_CHILD); hChild; hChild = GetWindow(hChild, GW_HWNDNEXT))
	{
		if(GetWindowSubclass(hChild, DialogSubclass, 1, NULL))
			ApplyToDialog(hChild);
		else
			ApplyToControl(hChild);
	}
}

static LRESULT CALLBACK DialogSubclass(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uId, DWORD_PTR IsMessage)
{
	LRESULT Result;
	RECT rc;

	switch(msg)
	{
	case WM_NCDESTROY:
		KillTimer(hDlg, ID_RECHECKTIMER);
		RemoveWindowSubclass(hDlg, DialogSubclass, uId);
		break;
	case WM_SETTINGCHANGE:
	case WM_SYSCOLORCHANGE:
		//新しい色は少し遅れて反映される
		if(!(GetWindowLongPtr(hDlg, GWL_STYLE) & WS_CHILD))
			SetTimer(hDlg, ID_RECHECKTIMER, 300, NULL);
		break;
	case WM_TIMER:
		if(wParam == ID_RECHECKTIMER)
		{
			BOOL OldDark = Dark;
			COLORREF OldAccent = Accent;
			KillTimer(hDlg, ID_RECHECKTIMER);
			UpdateColors();
			//開いている画面が複数あれば、それぞれが自分の分を直す
			ApplyToDialog(hDlg);
			if(OldDark != Dark || OldAccent != Accent)
				EnumThreadWindows(GetCurrentThreadId(), [](HWND hWnd, LPARAM) -> BOOL
				{
					if(GetWindowSubclass(hWnd, DialogSubclass, 1, NULL))
					{
						ApplyToDialog(hWnd);
						RedrawWindow(hWnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
					}
					return TRUE;
				}, 0);
			return 0;
		}
		break;
	}
	if(!Dark)
		return DefSubclassProc(hDlg, msg, wParam, lParam);

	switch(msg)
	{
	case WM_CTLCOLORDLG:
	case WM_CTLCOLORBTN:
		return (LRESULT)hBrushBack;
	case WM_CTLCOLORSTATIC:
		//色の見本は、ダイアログ側が専用のブラシを返す
		Result = DefSubclassProc(hDlg, msg, wParam, lParam);
		if(Result && Result != (LRESULT)GetSysColorBrush(COLOR_3DFACE) && Result != (LRESULT)GetSysColorBrush(COLOR_WINDOW))
			return Result;
		SetTextColor((HDC)wParam, COLOR_TEXT);
		SetBkColor((HDC)wParam, COLOR_BACK);
		return (LRESULT)hBrushBack;
	case WM_CTLCOLOREDIT:
	case WM_CTLCOLORLISTBOX:
		SetTextColor((HDC)wParam, COLOR_TEXT);
		SetBkColor((HDC)wParam, COLOR_FIELD);
		return (LRESULT)hBrushField;
	case WM_ERASEBKGND:
		GetClientRect(hDlg, &rc);
		FillRect((HDC)wParam, &rc, hBrushBack);
		return TRUE;
	case WM_PAINT:
		if(IsMessage)	//ボタンの後ろの明るい帯を描かせない
		{
			PAINTSTRUCT ps;
			HDC hdc = BeginPaint(hDlg, &ps);
			FillRect(hdc, &ps.rcPaint, hBrushBack);
			EndPaint(hDlg, &ps);
			return 0;
		}
		break;
	case WM_DRAWITEM:
		//フォントを選ぶ画面の一覧は、いつも白地に黒で描かれる。選択していない行の明暗を入れ替える
		if(((DRAWITEMSTRUCT*)lParam)->CtlType == ODT_COMBOBOX && !(((DRAWITEMSTRUCT*)lParam)->itemState & ODS_SELECTED) &&
			(HMODULE)GetWindowLongPtr(hDlg, GWLP_HINSTANCE) == GetModuleHandle(TEXT("comdlg32.dll")))
		{
			const DRAWITEMSTRUCT* di = (const DRAWITEMSTRUCT*)lParam;
			Result = DefSubclassProc(hDlg, msg, wParam, lParam);
			rc = di->rcItem;
			HGDIOBJ hOld = SelectObject(di->hDC, hBrushField);
			PatBlt(di->hDC, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, DSTINVERT);
			PatBlt(di->hDC, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, 0x00FA0089);	//DPo。黒を入力欄の色にする
			SelectObject(di->hDC, hOld);
			return Result;
		}
		break;
	case WM_NOTIFY:
		if(((NMHDR*)lParam)->code == NM_CUSTOMDRAW)
		{
			TCHAR szClass[64] = TEXT("");
			GetClassName(((NMHDR*)lParam)->hwndFrom, szClass, ARRAYSIZE(szClass));
			if(!lstrcmpi(szClass, WC_BUTTON))
				return DrawButton((NMCUSTOMDRAW*)lParam);
			if(!lstrcmpi(szClass, TRACKBAR_CLASS))
				return DrawTrackBar((NMCUSTOMDRAW*)lParam);
			if(!lstrcmpi(szClass, WC_LISTVIEW))
			{
				NMLVCUSTOMDRAW* cd = (NMLVCUSTOMDRAW*)lParam;
				Result = DefSubclassProc(hDlg, msg, wParam, lParam);
				if(cd->nmcd.dwDrawStage == CDDS_PREPAINT)
					return Result | CDRF_NOTIFYITEMDRAW;
				//標準の配色では、フォーカスがない一覧の選択中の行が見分けられない
				if(cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT &&
					ListView_GetItemState(cd->nmcd.hdr.hwndFrom, (int)cd->nmcd.dwItemSpec, LVIS_SELECTED))
				{
					cd->nmcd.uItemState &= ~CDIS_SELECTED;
					cd->clrTextBk = COLOR_HOT;
					return CDRF_NEWFONT;
				}
				return Result;
			}
		}
		break;
	}
	return DefSubclassProc(hDlg, msg, wParam, lParam);
}

//WM_INITDIALOGの処理が終わったダイアログに、配色を付ける
static LRESULT CALLBACK DialogHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
	if(nCode == HC_ACTION && !ExcludeCount)
	{
		const CWPRETSTRUCT* p = (const CWPRETSTRUCT*)lParam;
		if(p->message == WM_INITDIALOG && IsWindow(p->hwnd))
		{
			SetWindowSubclass(p->hwnd, DialogSubclass, 1, NextIsMessage);
			NextIsMessage = FALSE;
			ApplyToDialog(p->hwnd);
		}
	}
	return CallNextHookEx(NULL, nCode, wParam, lParam);
}

DarkDialogScope::DarkDialogScope()
{
	if(ScopeCount++ == 0)
	{
		UpdateColors();
		hDialogHook = SetWindowsHookEx(WH_CALLWNDPROCRET, DialogHookProc, NULL, GetCurrentThreadId());
	}
}

DarkDialogScope::~DarkDialogScope()
{
	if(--ScopeCount == 0 && hDialogHook)
	{
		UnhookWindowsHookEx(hDialogHook);
		hDialogHook = NULL;
	}
}

DarkDialogExclude::DarkDialogExclude()
{
	ExcludeCount++;
}

DarkDialogExclude::~DarkDialogExclude()
{
	ExcludeCount--;
}

int ShowMessage(HWND hWnd, LPCTSTR lpText, LPCTSTR lpCaption, UINT uType)
{
	DarkDialogScope Scope;
	int Result;

	NextIsMessage = TRUE;
	Result = MessageBox(hWnd, lpText, lpCaption, uType);
	NextIsMessage = FALSE;
	return Result;
}

//--------------------------------------------------------------------------- メニュー

struct DARKMENUITEM
{
	MSAAMENUINFO Msaa;	//先頭に置く。読み上げソフトが項目の名前を取り出せる
	std::wstring Text;
	UINT Type;
	BOOL SubMenu;
};
typedef std::deque<DARKMENUITEM> DARKMENU;	//要素の場所が変わらないこと

static void MakeOwnerDraw(HMENU hMenu, DARKMENU& Items)
{
	for(int i = 0; i < GetMenuItemCount(hMenu); i++)
	{
		WCHAR szText[256] = L"";
		MENUITEMINFO mii = {sizeof(mii)};
		mii.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_SUBMENU;
		mii.dwTypeData = szText;
		mii.cch = ARRAYSIZE(szText);
		if(!GetMenuItemInfo(hMenu, i, TRUE, &mii))
			continue;
		Items.push_back(DARKMENUITEM());
		DARKMENUITEM& Item = Items.back();
		Item.Text = szText;
		Item.Type = mii.fType;
		Item.SubMenu = mii.hSubMenu != NULL;
		Item.Msaa.dwMSAASignature = MSAA_MENU_SIG;
		Item.Msaa.cchWText = (DWORD)Item.Text.size();
		Item.Msaa.pszWText = &Item.Text[0];
		if(mii.hSubMenu)
			MakeOwnerDraw(mii.hSubMenu, Items);
		mii.fMask = MIIM_FTYPE | MIIM_DATA;
		mii.fType |= MFT_OWNERDRAW;
		mii.dwItemData = (ULONG_PTR)&Item;
		SetMenuItemInfo(hMenu, i, TRUE, &mii);
	}
}

static HFONT CreateMenuFont(HWND hWnd)
{
	NONCLIENTMETRICS ncm = {sizeof(ncm)};
	SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, GetDpiForWindow(hWnd));
	return CreateFontIndirect(&ncm.lfMenuFont);
}

static void MeasureMenuItem(HWND hWnd, MEASUREITEMSTRUCT* mi)
{
	const DARKMENUITEM* Item = (const DARKMENUITEM*)mi->itemData;
	RECT rc = {0};

	if(Item->Type & MFT_SEPARATOR)
	{
		mi->itemHeight = Scale(hWnd, 7);
		return;
	}
	HDC hdc = GetDC(hWnd);
	HFONT hFont = CreateMenuFont(hWnd), hOld = (HFONT)SelectObject(hdc, hFont);
	DrawText(hdc, Item->Text.c_str(), -1, &rc, DT_CALCRECT | DT_SINGLELINE);
	SelectObject(hdc, hOld);
	DeleteObject(hFont);
	ReleaseDC(hWnd, hdc);
	mi->itemWidth = rc.right + Scale(hWnd, 48);
	mi->itemHeight = rc.bottom + Scale(hWnd, 8);
}

static void DrawMenuItem(HWND hWnd, const DRAWITEMSTRUCT* di)
{
	const DARKMENUITEM* Item = (const DARKMENUITEM*)di->itemData;
	RECT rc = di->rcItem, rcMark;
	BOOL Disabled = di->itemState & (ODS_GRAYED | ODS_DISABLED), Selected = di->itemState & ODS_SELECTED;
	COLORREF Color = Disabled ? COLOR_GRAY : COLOR_TEXT;
	int Size = Scale(hWnd, 14);

	FillColor(di->hDC, &rc, COLOR_FIELD);
	if(Item->Type & MFT_SEPARATOR)
	{
		rc.top = (rc.top + rc.bottom) / 2;
		rc.bottom = rc.top + 1;
		FillColor(di->hDC, &rc, COLOR_LINE);
		return;
	}
	if(Selected)
	{
		InflateRect(&rc, -Scale(hWnd, 3), 0);
		RoundBox(di->hDC, rc, Scale(hWnd, 4), COLOR_HOT, COLOR_HOT);
		rc = di->rcItem;
	}
	rcMark.top = (rc.top + rc.bottom - Size) / 2;
	rcMark.bottom = rcMark.top + Size;
	if(di->itemState & ODS_CHECKED)
	{
		rcMark.left = rc.left + Scale(hWnd, 8);
		rcMark.right = rcMark.left + Size;
		if(Item->Type & MFT_RADIOCHECK)
		{
			RECT Dot = rcMark;
			InflateRect(&Dot, -Scale(hWnd, 4), -Scale(hWnd, 4));
			RoundBox(di->hDC, Dot, Size, Color, Color);
		}
		else
			DrawMark(di->hDC, rcMark, CheckPoints, Color, 1.5f);
	}
	if(Item->SubMenu)
	{
		rcMark.right = rc.right - Scale(hWnd, 6);
		rcMark.left = rcMark.right - Size;
		DrawMark(di->hDC, rcMark, RightPoints, Color, 1.5f);
	}
	HFONT hFont = CreateMenuFont(hWnd), hOld = (HFONT)SelectObject(di->hDC, hFont);
	rc.left += Scale(hWnd, 28);
	SetBkMode(di->hDC, TRANSPARENT);
	SetTextColor(di->hDC, Color);
	DrawText(di->hDC, Item->Text.c_str(), -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | (di->itemState & ODS_NOACCEL ? DT_HIDEPREFIX : 0));
	SelectObject(di->hDC, hOld);
	DeleteObject(hFont);
	//この後にWindowsが黒い矢印を重ねるのを防ぐ
	if(Item->SubMenu)
		ExcludeClipRect(di->hDC, di->rcItem.left, di->rcItem.top, di->rcItem.right, di->rcItem.bottom);
}

//自分で描く項目では、下線付きの文字を押して選ぶ処理も自分で行う
static LRESULT FindMenuKey(HMENU hMenu, WCHAR Key)
{
	int Count = GetMenuItemCount(hMenu), Current = -1, Found = -1, Matches = 0;

	for(int i = 0; i < Count; i++)
	{
		if(GetMenuState(hMenu, i, MF_BYPOSITION) & MF_HILITE)
			Current = i;
	}
	for(int n = 1; n <= Count; n++)
	{
		int i = (Current + n) % Count;
		MENUITEMINFO mii = {sizeof(mii)};
		mii.fMask = MIIM_DATA;
		if(!GetMenuItemInfo(hMenu, i, TRUE, &mii) || !mii.dwItemData)
			continue;
		const std::wstring& Text = ((const DARKMENUITEM*)mii.dwItemData)->Text;
		size_t Pos = Text.find(L'&');
		if(Pos != std::wstring::npos && Pos + 1 < Text.size() &&
			CharUpper((LPWSTR)(ULONG_PTR)Text[Pos + 1]) == CharUpper((LPWSTR)(ULONG_PTR)Key))
		{
			if(Found < 0)
				Found = i;
			Matches++;
		}
	}
	return Matches ? MAKELRESULT(Found, Matches == 1 ? MNC_EXECUTE : MNC_SELECT) : 0;
}

static LRESULT CALLBACK MenuSubclass(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR)
{
	switch(msg)
	{
	case WM_MEASUREITEM:
		if(((MEASUREITEMSTRUCT*)lParam)->CtlType == ODT_MENU)
			return MeasureMenuItem(hWnd, (MEASUREITEMSTRUCT*)lParam), TRUE;
		break;
	case WM_DRAWITEM:
		if(((DRAWITEMSTRUCT*)lParam)->CtlType == ODT_MENU)
			return DrawMenuItem(hWnd, (DRAWITEMSTRUCT*)lParam), TRUE;
		break;
	case WM_MENUCHAR:
		return FindMenuKey((HMENU)lParam, LOWORD(wParam));
	}
	return DefSubclassProc(hWnd, msg, wParam, lParam);
}

//メニューを表示する。暗いときは項目を自分で描くので、呼び出した後のメニューは使い回さず破棄すること
BOOL ShowPopupMenu(HMENU hMenu, UINT uFlags, int x, int y, HWND hWnd)
{
	DARKMENU Items;
	MENUINFO mi = {sizeof(mi)};
	BOOL Result;

	if(ScopeCount == 0)
		UpdateColors();
	if(!Dark)
		return TrackPopupMenuEx(hMenu, uFlags, x, y, hWnd, NULL);

	MakeOwnerDraw(hMenu, Items);
	mi.fMask = MIM_BACKGROUND | MIM_APPLYTOSUBMENUS;
	mi.hbrBack = hBrushField;
	SetMenuInfo(hMenu, &mi);
	SetWindowSubclass(hWnd, MenuSubclass, 2, 0);
	Result = TrackPopupMenuEx(hMenu, uFlags, x, y, hWnd, NULL);
	RemoveWindowSubclass(hWnd, MenuSubclass, 2);
	return Result;
}
