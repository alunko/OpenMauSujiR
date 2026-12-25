
#include "stdafx.h"

#include "../MauHook/MauHook.h"
#include "main.h"
#include "plugin.h"
#include "resource.h"
#include "DarkMode.h"
#include <windowsx.h>
#include <dwmapi.h>
#include <delayimp.h>

//文字列の書き込み。書き込み先の大きさは配列から決まり、入りきらない分は切り捨てる
//ポインターに書き込むときは、大きさを指定して StringCchCopy などを使う
template<size_t N> static void CopyText(TCHAR (&Dest)[N], LPCTSTR Src)
{
	if(Src)
		StringCchCopy(Dest, N, Src);
}

//終端を含めてSize文字まで
template<size_t N> static void CopyTextN(TCHAR (&Dest)[N], LPCTSTR Src, size_t Size)
{
	if(Src)
		StringCchCopy(Dest, min(Size, N), Src);
}

template<size_t N> static void AppendText(TCHAR (&Dest)[N], LPCTSTR Src)
{
	if(Src)
		StringCchCat(Dest, N, Src);
}

template<size_t N, class... Args> static void FormatText(TCHAR (&Dest)[N], LPCTSTR Format, Args... args)
{
	StringCchPrintf(Dest, N, Format, args...);
}

//今の文字列の後ろに足す
template<size_t N, class... Args> static void AppendFormat(TCHAR (&Dest)[N], LPCTSTR Format, Args... args)
{
	size_t Length = 0;

	if(SUCCEEDED(StringCchLength(Dest, N, &Length)))
		StringCchPrintf(Dest + Length, N - Length, Format, args...);
}

typedef std::basic_string<TCHAR> tstring;

//二重起動したとき、起動済みのマウ筋Rに設定ダイアログを開かせるメッセージ
#define ORIGINAL_MUTEXNAME	TEXT("MPaIurSouCjhi")	//元の OpenMauSuji が二重起動の判定に使う名前
#define SHOWDIALOG_MSGNAME	TEXT("OpenMauSujiRShowDialog")

typedef struct tagTARGETWINDOW {
	int Number;
	int DefaultThru;
	BOOL HookType;
	BOOL FreeScroll;
	TCHAR FileName[_MAX_PATH + 1];
	TCHAR ClassName[MAX_CLASSNAME + 1];
	TCHAR ControlID[20];
	TCHAR Comment[MAX_COMMENT + 1];
	TCHAR WindowTitle[256];
}TARGETWINDOW;

typedef struct tagCOMMANDDATA {
	int Case;
	int Wait;
	LONG Key;
	int CommandTarget;
}COMMANDDATA;

typedef struct tagEXECUTECOMMAND {
	int TargetNumber;
	int Button;
	BYTE Modifier;
	int Move[MAX_GESTURE_LEVEL];
	int Repeat;
	COMMANDDATA command[MAX_ACTION_REPEAT];
	TCHAR Comment[MAX_COMMENT + 1];
	int BreakPoint;
}EXECUTECOMMAND;

typedef struct tagMOUSECAPTURE {
	int Level;
	int Button;
	BYTE Modifier;
	int Move[MAX_GESTURE_LEVEL];
	BOOL Start;
}MOUSECAPTURE;

typedef struct tagCOMMAND {
	int Locate;
	int Repeat;
	COMMANDDATA command[MAX_ACTION_REPEAT];
}COMMAND;

typedef struct tagCOMMANDEXTINFO {
	TCHAR path[MAX_PATH];	//プラグインのパス
	int Key[4];
	TCHAR Text[4][_MAX_PATH + 1];
}COMMANDEXTINFO;

typedef struct tagCASE {
	int Number;
	TCHAR Name[30];
}CASE;

typedef struct tagSEARCHCHILDINFO {
	int ClassFlag;
	HWND hwTarget;
	TCHAR ClassName[MAX_CLASSNAME + 1];
	int ControlID;
	TCHAR WindowTitle[256];
}SEARCHCHILDINFO;

typedef struct tagZORDER {
	int Number;
	TCHAR Name[30];
}ZORDER;

typedef struct tagSHADEWINDOW {
	HWND hwnd;
	BOOL bMaximize;
	RECT rect;
}SHADEWINDOW;

typedef struct tagCOMMANDITEM{
	int Case;
	int Wait;
	LONG Key;
	int CommandTarget;
	COMMANDEXTINFO CommandExt;
}COMMANDITEM;
typedef struct tagACTIONITEM{
	int Button;
	BYTE Modifier;
	int Move[MAX_GESTURE_LEVEL];
	TCHAR Comment[MAX_COMMENT + 1];
	std::vector<COMMANDITEM> command;
}ACTIONITEM;
typedef struct tagTARGETITEM{
	int Number;
	int DefaultThru;
	BOOL HookType;
	BOOL FreeScroll;
	TCHAR FileName[_MAX_PATH + 1];
	TCHAR ClassName[MAX_CLASSNAME + 1];
	TCHAR ControlID[20];
	TCHAR Comment[MAX_COMMENT + 1];
	TCHAR WindowTitle[256];
	std::vector<ACTIONITEM> action;
}TARGETITEM;
typedef struct tagCONFIG{
	//Main
	BOOL ShowTaskTray;
	int GestureDirection;
	BOOL TimeOutType;
	BOOL DefaultHookType;
	int Priority;
	int ClickWait;
	BOOL WheelRedirect;
	BOOL WheelActive;
	BOOL IgnoreScroll;
	BOOL ClassicMenu;
	BOOL RunElevated;
	BOOL KuruKuruFlag;
	BOOL DefaultFreeScroll;
	int ScrollSensitivity;
	int KuruKuruTimeOut;
	int CircleRate;
	int CheckInterval;
	int MoveQuantity;
	int GestureTimeOut;
	int GestureStartQuantity;
	int CornerTime;
	int CornerPosX;
	int CornerPosY;
	BOOL CursorChange;
	TCHAR GestureCursor[_MAX_PATH + 1];
	TCHAR WaitCursor[_MAX_PATH + 1];
	//Navi
	int NaviType;
	POINT MauSujiNavi;
	int NaviDeleteTime;
	int NaviWidth;
	POINT TipLocate;
	TCHAR NaviTitle[_MAX_PATH + 1];
	LOGFONT NaviFont;
	COLORREF MainColor;
	COLORREF SubColor;
	COLORREF BackColor;
	COLORREF FrameColor;
	//Character
	TCHAR Character[12][5];
	//MouseGestureTrail
	BOOL MouseGestureTrail;
	DWORD MouseGestureTrailWidth;
	COLORREF MouseGestureTrailColor;
	DWORD MouseGestureTrailDrawMode;
	//Target
	std::vector<TARGETITEM> target;
}CONFIG;

typedef struct tagPLUGINDATA{
	HMODULE hModule;
	TCHAR szPath[MAX_PATH];
	PLUGIN *plugin;
}PLUGINDATA;

enum NaviType { NaviTypeNone = 0, NaviTypeFixed, NaviTypeFloat };

HINSTANCE hInstance;
ULONG_PTR gdiplusToken;
HWND hwndNavi;
HFONT hFont = NULL;
HWND hDlgOption;	//設定ダイアログ
HWND hDlgDiagnosis = NULL;	//ジェスチャー診断
BOOL IsStartButtonUsed(int Button);
HWND hMainWindow = NULL;

TCHAR szConfigFilePath[MAX_PATH] = TEXT("");	//設定ファイルの絶対パス
BOOL LeftyMode = FALSE;

int NaviType;
BOOL ShowTaskTray;
int GestureDirection;
BOOL TimeOutType;
BOOL WheelRedirect;
BOOL WheelActive;
BOOL IgnoreScroll;	//スクロールのフックを一切しない
BOOL ClassicMenu;	//エクスプローラーの右クリックで旧メニューを開く
BOOL RunElevated;	//起動時に管理者へ切り替える
BOOL KuruKuruFlag;
int Priority;
int ClickWait;
int CheckInterval;
int MoveQuantity;
int GestureTimeOut;
int GestureStartQuantity;
int CornerTime;
int CornerPosX;
int CornerPosY;
BOOL CursorChange;
int NaviWidth;
int NaviDeleteTime;
int ScrollSensitivity;
int KuruKuruTimeOut;
int CircleRate;
LOGFONT lf;
COLORREF MainColor, SubColor, BackColor, FrameColor;
TCHAR NaviTitle[_MAX_PATH + 1];

TCHAR MoveUp[3];
TCHAR MoveDown[3];
TCHAR MoveLeft[3];
TCHAR MoveRight[3];
TCHAR MoveUpLeft[3];
TCHAR MoveUpRight[3];
TCHAR MoveDownLeft[3];
TCHAR MoveDownRight[3];
TCHAR CornerTopLeft[5];
TCHAR CornerTopRight[5];
TCHAR CornerBottomLeft[5];
TCHAR CornerBottomRight[5];

BOOL MouseHookFlag = TRUE;
BOOL IniChange = FALSE;
UINT GestureSerial = 0;	//ジェスチャーを始めるたびに増える
BOOL HookCheckFlag = TRUE;
BOOL KuruKuruTimeoutFlag = TRUE;

BOOL PopupFlag = FALSE, TimeOutFlag = FALSE, GestureTimeOutTimer = FALSE, NaviDrawFlag = FALSE, ClickOnlyFlag = FALSE;
int DoubleClickFlag = 0;
POINT StartPos, FinishPos, RealPos;
POINT DefPos, LastPos;
int FinishActionNumber = -1;

TCHAR GestureCursor[_MAX_PATH + 1];
TCHAR WaitCursor[_MAX_PATH + 1];

TCHAR GestureString[50];
TCHAR CommentString[MAX_COMMENT + 1];

POINT MauSujiNavi, TipLocate;

BOOL MouseGestureTrail;
DWORD MouseGestureTrailWidth;
COLORREF MouseGestureTrailColor;
DWORD MouseGestureTrailDrawMode;
HWND hwndLayeredWindow = NULL;
HDC hdcMouseGestureTrail = NULL;
HBITMAP hBitmapOldGestureTrail = NULL;

MOUSECAPTURE Gesture;

CASE CommandList[MAX_ACTION_CASE] = {
	{10,TEXT("キーを送る")}, 
	{11,TEXT("キーを押し続ける")}, 
	{12,TEXT("キーを離す")}, 
	{20,TEXT("ボタンを押す")},
	{25,TEXT("クリップボードにコピー")},
	{30,TEXT("プログラム実行")},
	{35,TEXT("waveファイル再生")},
	{40,TEXT("ウィンドウ表示方法変更")},
	{41,TEXT("ウィンドウサイズ変更")},
	{42,TEXT("ウィンドウ位置変更")},
	{43,TEXT("画面の割合で配置")},
	{55,TEXT("マウスカーソル位置変更")},
	{58,TEXT("開始位置からカーソル移動")},
	{59,TEXT("終了位置からカーソル移動")},
	{50,TEXT("ウィンドウ半透明化")},
	{60,TEXT("スクロール")},
	{65,TEXT("その場でスクロール")},
	{70,TEXT("SendMessage")},
	{71,TEXT("PostMessage")},
	{99,TEXT("設定")},
	{95,TEXT("ブレークポイント")},
	{96,TEXT("アクション終了後に実行")},
//	{100,TEXT("")},	//Reserved
//	{101,TEXT("")},	//Reserved
//	{102,TEXT("")},	//Reserved
//	{103,TEXT("")},	//Reserved
};

//「画面の割合で配置」の候補。左、上、幅、高さ (%)
static const struct { LPCTSTR Name; BYTE x, y, w, h; } RatioList[] = {
	{TEXT("左半分"), 0, 0, 50, 100},
	{TEXT("右半分"), 50, 0, 50, 100},
	{TEXT("上半分"), 0, 0, 100, 50},
	{TEXT("下半分"), 0, 50, 100, 50},
	{TEXT("左上"), 0, 0, 50, 50},
	{TEXT("右上"), 50, 0, 50, 50},
	{TEXT("左下"), 0, 50, 50, 50},
	{TEXT("右下"), 50, 50, 50, 50},
	{TEXT("左 3分の1"), 0, 0, 33, 100},
	{TEXT("中央 3分の1"), 33, 0, 34, 100},
	{TEXT("右 3分の1"), 67, 0, 33, 100},
	{TEXT("左 3分の2"), 0, 0, 67, 100},
	{TEXT("右 3分の2"), 33, 0, 67, 100},
	{TEXT("中央"), 20, 10, 60, 80},
	{TEXT("画面全体"), 0, 0, 100, 100},
};
#define MAKERATIO(x, y, w, h)	((LONG)((x) | (y) << 8 | (w) << 16 | (h) << 24))

//設定ファイルの値も通るので、範囲を確かめる
static BOOL SplitRatio(LONG Key, int (&Ratio)[4])
{
	for(int i=0; i<4; i++)
		Ratio[i] = ((DWORD)Key >> (i * 8)) & 0xFF;
	return Ratio[2] > 0 && Ratio[3] > 0 && Ratio[0] + Ratio[2] <= 100 && Ratio[1] + Ratio[3] <= 100;
}

//同じ割合の候補。なければ-1
static int FindRatio(LONG Key)
{
	for(int i=0; i<ARRAYSIZE(RatioList); i++)
	{
		if(MAKERATIO(RatioList[i].x, RatioList[i].y, RatioList[i].w, RatioList[i].h) == Key)
			return i;
	}
	return -1;
}

ZORDER ZorderList[MAX_ZORDER] = {
	{0,TEXT("手前に表示")},
	{1,TEXT("奥に表示")},
	{2,TEXT("常に手前に表示")},
	{3,TEXT("常に手前に表示を解除")},
	{4,TEXT("常に手前に表示（トグル）")},
	{5,TEXT("元のサイズに戻す")},
	{6,TEXT("最小化")},
	{7,TEXT("最大化")},
	{8,TEXT("閉じる")},
	{9,TEXT("最小化⇔元のサイズ")},
	{10,TEXT("最大化⇔元のサイズ")},
	{11,TEXT("最小化⇔最大化")},
	{12,TEXT("ウィンドウシェード")},
//	{13,TEXT("")},	//Reserved
//	{14,TEXT("")},	//Reserved
//	{15,TEXT("")},	//Reserved
//	{16,TEXT("")},	//Reserved
//	{17,TEXT("")},	//Reserved
//	{18,TEXT("")},	//Reserved
//	{19,TEXT("")},	//Reserved
//	{20,TEXT("")},	//Reserved
//	{21,TEXT("")},	//Reserved
//	{22,TEXT("")},	//Reserved
//	{23,TEXT("")},	//Reserved
//	{24,TEXT("")},	//Reserved
//	{25,TEXT("")},	//Reserved
//	{26,TEXT("")},	//Reserved
//	{27,TEXT("")},	//Reserved
//	{28,TEXT("")},	//Reserved
//	{29,TEXT("")},	//Reserved
};

TARGETWINDOW Default;
std::vector<TARGETWINDOW> Target;
std::vector<EXECUTECOMMAND> Action;
std::vector<COMMANDEXTINFO> CommandExt;
std::vector<POINT> GestureTrail;
std::vector<SHADEWINDOW> shadewindowlist;
std::vector<PLUGINDATA> plugins;

WNDPROC WndProcFinderOld;
HHOOK hHookKeyboard = NULL;

HHOOK hHookMouse = NULL;
TCHAR TargetPath[_MAX_PATH + 1] = TEXT("");
TCHAR TargetClass[MAX_CLASSNAME + 1] = TEXT("");
TCHAR TargetID[MAX_CLASSNAME + 1] = TEXT("");
TCHAR TargetTitle[256] = TEXT("");
int WindowHook = 0;
HWND CallDlg1 = NULL;
HWND CallDlg2 = NULL;

//
//他のプロセスのコントロールに問い合わせる。応答しないウィンドウを待ち続けない
//応答がなかったときFALSEを返す。相手が後から使うことがあるので、渡したメモリを解放してはいけない
static BOOL SendHitTest(HWND hwnd, UINT Message, LPVOID pRemote, DWORD_PTR *pResult)
{
	return SendMessageTimeout(hwnd, Message, 0, (LPARAM)pRemote, SMTO_ABORTIFHUNG, 100, pResult) != 0;
}

//コントロールの種類が違うと、同じ番号のメッセージが別の意味になる
static BOOL IsWindowClass(HWND hwnd, LPCTSTR ClassName)
{
	TCHAR szClassName[MAX_CLASSNAME];

	return GetClassName(hwnd, szClassName, MAX_CLASSNAME) && StrStrI(szClassName, ClassName) != NULL;
}

int _ListView_HitTest(HWND hwnd, LPLVHITTESTINFO pinfo)
{
	int ret = -1;
	DWORD_PTR Result;
	DWORD dwProcessId;
	HANDLE hProcess;
	LPLVHITTESTINFO _pinfo;
	SIZE_T write;

	if(!IsWindowClass(hwnd, WC_LISTVIEW))
		return ret;
	GetWindowThreadProcessId(hwnd, &dwProcessId);
	hProcess = OpenProcess(PROCESS_VM_OPERATION|PROCESS_VM_READ|PROCESS_VM_WRITE, FALSE, dwProcessId);
	if(hProcess)
	{
		_pinfo = (LPLVHITTESTINFO)VirtualAllocEx(hProcess, NULL, sizeof(LVHITTESTINFO), MEM_RESERVE|MEM_COMMIT, PAGE_READWRITE);
		if(_pinfo)
		{
			WriteProcessMemory(hProcess, _pinfo, pinfo, sizeof(LVHITTESTINFO), &write);
			if(SendHitTest(hwnd, LVM_HITTEST, _pinfo, &Result))
			{
				ret = (int)Result;
				ReadProcessMemory(hProcess, _pinfo, pinfo, sizeof(LVHITTESTINFO), &write);
				VirtualFreeEx(hProcess, _pinfo, 0, MEM_RELEASE);
			}
		}
		CloseHandle(hProcess);
	}
	return ret;
}
//
HTREEITEM _TreeView_HitTest(HWND hwndTV, LPTVHITTESTINFO lpht)
{
	HTREEITEM ret = NULL;
	DWORD_PTR Result;
	DWORD dwProcessId;
	HANDLE hProcess;
	LPTVHITTESTINFO _lpht;
	SIZE_T write;

	if(!IsWindowClass(hwndTV, WC_TREEVIEW))
		return ret;
	GetWindowThreadProcessId(hwndTV, &dwProcessId);
	hProcess = OpenProcess(PROCESS_VM_OPERATION|PROCESS_VM_READ|PROCESS_VM_WRITE, FALSE, dwProcessId);
	if(hProcess)
	{
		_lpht = (LPTVHITTESTINFO)VirtualAllocEx(hProcess, NULL, sizeof(TVHITTESTINFO), MEM_RESERVE|MEM_COMMIT, PAGE_READWRITE);
		if(_lpht)
		{
			WriteProcessMemory(hProcess, _lpht, lpht, sizeof(TVHITTESTINFO), &write);
			if(SendHitTest(hwndTV, TVM_HITTEST, _lpht, &Result))
			{
				ret = (HTREEITEM)Result;
				ReadProcessMemory(hProcess, _lpht, lpht, sizeof(TVHITTESTINFO), &write);
				VirtualFreeEx(hProcess, _lpht, 0, MEM_RELEASE);
			}
		}
		CloseHandle(hProcess);
	}
	return ret;
}

int GetTargetHitTestCode()
{
	POINT pt;
	HWND hwnd;

	GetCursorPos(&pt);
	hwnd = WindowFromPoint(pt);

	//低レベルフックの中から呼ばれるので、応答しないウィンドウを待ち続けない
	DWORD_PTR Result = HTNOWHERE;
	SendMessageTimeout(hwnd, WM_NCHITTEST, 0, MAKELPARAM(pt.x, pt.y), SMTO_ABORTIFHUNG, 100, &Result);
	return (int)Result;
}

//ストアアプリの枠(ApplicationFrameHost)のとき、中身のアプリのウィンドウを探す
BOOL CALLBACK FindCoreWindowProc(HWND hWnd, LPARAM lParam)
{
	TCHAR szClassName[MAX_CLASSNAME];

	if(GetClassName(hWnd, szClassName, MAX_CLASSNAME) && lstrcmp(szClassName, TEXT("Windows.UI.Core.CoreWindow"))==0)
	{
		*(HWND*)lParam = hWnd;
		return FALSE;
	}
	return TRUE;
}

HWND ResolveFrameWindow(HWND hWnd)
{
	TCHAR szClassName[MAX_CLASSNAME];
	HWND hRoot, hCore = NULL;

	hRoot = GetAncestor(hWnd, GA_ROOT);
	if(hRoot && GetClassName(hRoot, szClassName, MAX_CLASSNAME) && lstrcmp(szClassName, TEXT("ApplicationFrameWindow"))==0)
		EnumChildWindows(hRoot, FindCoreWindowProc, (LPARAM)&hCore);
	return hCore ? hCore : hWnd;
}

BOOL GetFileNameFromHwnd(HWND hWnd, LPTSTR lpszFileName, DWORD nSize)
{
	BOOL bResult = FALSE;
	DWORD dwProcessId = 0;
	HANDLE hProcess;

	lpszFileName[0] = '\0';	//失敗したとき、呼び出し元が初期化前の内容を使わないようにする
	GetWindowThreadProcessId(ResolveFrameWindow(hWnd), &dwProcessId);

	//管理者権限のプロセスでもフルパスを取得できる
	hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, dwProcessId);
	if(hProcess)
	{
		DWORD dwSize = nSize;

		bResult = QueryFullProcessImageName(hProcess, 0, lpszFileName, &dwSize);
		CloseHandle(hProcess);
	}

	if(bResult==FALSE)
	{
		HANDLE hProcessSnap;

		hProcessSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
		if(hProcessSnap!=INVALID_HANDLE_VALUE)
		{
			PROCESSENTRY32 pe32;

			pe32.dwSize = sizeof(PROCESSENTRY32);
			if(Process32First(hProcessSnap, &pe32))
			{
				do{
					if(dwProcessId==pe32.th32ProcessID)
					{
						StringCchCopy(lpszFileName, nSize, pe32.szExeFile);
						bResult = TRUE;
						break;
					}
				}while(Process32Next(hProcessSnap, &pe32));
			}
			CloseHandle(hProcessSnap);
		}
	}
	return bResult;
}

BOOL FindPlugin(LPTSTR lpszPath)
{
	int i;

	for(i=0;i<(int)plugins.size();i++)
	{
		if(!lstrcmpi(plugins[i].szPath, lpszPath))
			return i;
	}
	return -1;
}

BOOL ExecutePlugin(HWND hwnd, POINT ptStart, POINT ptEnd, COMMANDEXTINFO* CommandExt)
{
	int i;
	COMMANDPARAM param;

	i = FindPlugin(CommandExt->path);
	if(i==-1)
		return FALSE;

	param.hwnd = hwnd;
	GetFileNameFromHwnd(hwnd, param.szPath, MAX_PATH);
	param.ptStart = ptStart;
	param.ptEnd = ptEnd;
	param.argv.nValue[0] = CommandExt->Key[0];
	param.argv.nValue[1] = CommandExt->Key[1];
	param.argv.nValue[2] = CommandExt->Key[2];
	param.argv.nValue[3] = CommandExt->Key[3];
	CopyTextN(param.argv.szText[0], CommandExt->Text[0], MAX_PATH);
	CopyTextN(param.argv.szText[1], CommandExt->Text[1], MAX_PATH);
	CopyTextN(param.argv.szText[2], CommandExt->Text[2], MAX_PATH);
	CopyTextN(param.argv.szText[3], CommandExt->Text[3], MAX_PATH);
	SetIgnoreInjectedFlag(TRUE);
	plugins[i].plugin->Command(&param);	//command
	SetIgnoreInjectedFlag(FALSE);

	return TRUE;
}

void LoadPlugin(HWND hwnd, LPTSTR lpszPath)
{
	typedef PLUGIN* (WINAPI *GETPLUGIN)();
	HMODULE hModule;

	//プラグインが使うDLLは、プラグインと同じフォルダと System32 から探す
	hModule = LoadLibraryEx(lpszPath, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
	if(hModule)
	{
		BOOL bLoaded = FALSE;
		GETPLUGIN GetPlugin;

		GetPlugin = (GETPLUGIN)GetProcAddress(hModule, "GetPlugin");
		if(GetPlugin)
		{
			PLUGIN* plugin;

			plugin = GetPlugin();
			if(plugin)
			{
				if(plugin->version>=4)
				{
					plugin->hwndParent = hwnd;
					plugin->hDllInstance = hModule;
					if(plugin->Init())	//init
					{
						TCHAR szExePath[MAX_PATH];
						PLUGINDATA plugindata;

						GetModuleFileName(NULL, szExePath, MAX_PATH);
						plugindata.hModule = hModule;
						PathRelativePathTo(plugindata.szPath, szExePath, FILE_ATTRIBUTE_ARCHIVE, lpszPath, FILE_ATTRIBUTE_ARCHIVE);
						plugindata.plugin = plugin;
						plugins.push_back(plugindata);
						bLoaded = TRUE;
					}
				}
			}
		}
		if(!bLoaded)
			FreeLibrary(hModule);
	}
}

void LoadPlugins(HWND hwnd)
{
	TCHAR szExeDir[MAX_PATH];
	TCHAR szPluginDir[MAX_PATH];
	TCHAR szFileName[MAX_PATH];
	HANDLE hFindFile;
	WIN32_FIND_DATA FindFileData;

	GetModuleFileName(NULL, szExeDir, MAX_PATH);
	PathCchRemoveFileSpec(szExeDir, ARRAYSIZE(szExeDir));
	FormatText(szPluginDir, TEXT("%s\\plugins"), szExeDir);
	CreateDirectory(szPluginDir, NULL);	//プラグインディレクトリがなければ作成する
	FormatText(szFileName, TEXT("%s\\*.dll"), szPluginDir);

	hFindFile = FindFirstFile(szFileName, &FindFileData);
	if(hFindFile==INVALID_HANDLE_VALUE)
		return;
	do{
		if(!(FindFileData.dwFileAttributes&FILE_ATTRIBUTE_HIDDEN))
		{
			TCHAR szPath[MAX_PATH];

			if(SUCCEEDED(StringCchPrintf(szPath, MAX_PATH, TEXT("%s\\%s"), szPluginDir, FindFileData.cFileName)))
				LoadPlugin(hwnd, szPath);
		}
	}while(FindNextFile(hFindFile, &FindFileData));
	FindClose(hFindFile);
}

void UnloadPlugins()
{
	int i;

	for(i=0;i<(int)plugins.size();i++)
	{
		plugins[i].plugin->Quit();	//quit
		FreeLibrary(plugins[i].hModule);
	}
}
//文字列の置換
//srcのstr1をstr2に置換する
int StrReplace(LPCTSTR src, LPCTSTR str1, LPCTSTR str2, LPTSTR dest, int size)
{
	int length = 0;
	LPCTSTR psrc = src;
	LPTSTR pdest = dest;

	while(*psrc!=0)
	{
		if(!StrCmpN(psrc, str1, lstrlen(str1)))
		{
			if(dest)
			{
				if(pdest+lstrlen(str2)<dest+size)
					memcpy(pdest, str2, lstrlen(str2)*sizeof(TCHAR));
				else
					return 0;
			}
			psrc += lstrlen(str1);
			pdest += lstrlen(str2);
			length += lstrlen(str2);
		}
		else
		{
			if(dest)
			{
				if(pdest+1<dest+size)
					*pdest = *psrc;
				else
					return 0;
			}
			psrc++;
			pdest++;
			length++;
		}
	}
	return length;
}
//文字列を置換（戻り値はHeapFreeする必要がある）
LPTSTR StrReplace(HWND hwnd, LPCTSTR src)
{
	LPTSTR dest = NULL;
	TCHAR szPath[MAX_PATH];
	TCHAR szDir[MAX_PATH];
	int length;
	LPTSTR dest1, dest2, dest3;

	GetFileNameFromHwnd(hwnd, szPath, MAX_PATH);
	CopyText(szDir, szPath);
	PathCchRemoveFileSpec(szDir, ARRAYSIZE(szDir));

	//%1をフォルダのパスに置換
	length = StrReplace(src, TEXT("%1"), szDir, NULL, 0);
	dest1 = (LPTSTR)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (length+1)*sizeof(TCHAR));
	StrReplace(src, TEXT("%1"), szDir, dest1, length+1);

	//$pathをフルパスに置換
	length = StrReplace(dest1, TEXT("$path"), szPath, NULL, 0);
	dest2 = (LPTSTR)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (length+1)*sizeof(TCHAR));
	StrReplace(dest1, TEXT("$path"), szPath, dest2, length+1);

	//$dirをフォルダのパスに置換
	length = StrReplace(dest2, TEXT("$dir"), szDir, NULL, 0);
	dest3 = (LPTSTR)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (length+1)*sizeof(TCHAR));
	StrReplace(dest2, TEXT("$dir"), szDir, dest3, length+1);

	HeapFree(GetProcessHeap(), 0, dest1);
	HeapFree(GetProcessHeap(), 0, dest2);
	dest = dest3;

	return dest;
}

void _SetForegroundWindow(HWND hwnd)
{
	int nTargetID, nForegroundID;
	DWORD sp_time;
	nForegroundID = GetWindowThreadProcessId(GetForegroundWindow(), NULL);
	nTargetID = GetWindowThreadProcessId(hwnd, NULL);
	AttachThreadInput(nTargetID, nForegroundID, TRUE);
	SystemParametersInfo(SPI_GETFOREGROUNDLOCKTIMEOUT, 0, &sp_time, 0);
	SystemParametersInfo(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, (LPVOID)0, 0);
	SetForegroundWindow(hwnd);
	SystemParametersInfo(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, UlongToPtr(sp_time), 0);
	AttachThreadInput(nTargetID, nForegroundID, FALSE);
}

//管理者として実行されているか
BOOL IsElevated()
{
	static int Elevated = -1;

	if(Elevated < 0)
	{
		HANDLE hToken;
		TOKEN_ELEVATION te = {0};
		DWORD dwSize = 0;

		Elevated = 0;
		if(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken))
		{
			if(GetTokenInformation(hToken, TokenElevation, &te, sizeof(te), &dwSize) && te.TokenIsElevated)
				Elevated = 1;
			CloseHandle(hToken);
		}
	}
	return Elevated == 1;
}

//エクスプローラーに実行を依頼する。エクスプローラーと同じ(通常の)権限で起動する
static HRESULT ShellExecuteFromExplorer(LPCWSTR File, LPCWSTR Parameters, LPCWSTR Directory)
{
	IShellWindows *psw = NULL;
	IDispatch *pdisp = NULL, *pdispBackground = NULL, *pdispApp = NULL;
	IServiceProvider *psp = NULL;
	IShellBrowser *psb = NULL;
	IShellView *psv = NULL;
	IShellFolderViewDual *psfvd = NULL;
	IShellDispatch2 *psd = NULL;
	VARIANT vLocation, vEmpty, vParameters, vDirectory, vShow;
	BSTR bstrFile = NULL;
	long lhwnd;
	HRESULT hr;

	VariantInit(&vEmpty);
	VariantInit(&vParameters);
	VariantInit(&vDirectory);
	V_VT(&vLocation) = VT_I4;
	V_I4(&vLocation) = CSIDL_DESKTOP;
	V_VT(&vShow) = VT_I4;
	V_I4(&vShow) = SW_SHOWDEFAULT;

	hr = CoCreateInstance(CLSID_ShellWindows, NULL, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&psw));
	if(SUCCEEDED(hr))
		hr = psw->FindWindowSW(&vLocation, &vEmpty, SWC_DESKTOP, &lhwnd, SWFO_NEEDDISPATCH, &pdisp);
	if(hr == S_FALSE || (SUCCEEDED(hr) && pdisp == NULL))
		hr = E_FAIL;	//エクスプローラーが起動していない
	if(SUCCEEDED(hr))
		hr = pdisp->QueryInterface(IID_PPV_ARGS(&psp));
	if(SUCCEEDED(hr))
		hr = psp->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&psb));
	if(SUCCEEDED(hr))
		hr = psb->QueryActiveShellView(&psv);
	if(SUCCEEDED(hr))
		hr = psv->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&pdispBackground));
	if(SUCCEEDED(hr))
		hr = pdispBackground->QueryInterface(IID_PPV_ARGS(&psfvd));
	if(SUCCEEDED(hr))
		hr = psfvd->get_Application(&pdispApp);
	if(SUCCEEDED(hr))
		hr = pdispApp->QueryInterface(IID_PPV_ARGS(&psd));
	if(SUCCEEDED(hr))
	{
		bstrFile = SysAllocString(File);
		V_VT(&vParameters) = VT_BSTR;
		V_BSTR(&vParameters) = SysAllocString(Parameters ? Parameters : L"");
		V_VT(&vDirectory) = VT_BSTR;
		V_BSTR(&vDirectory) = SysAllocString(Directory ? Directory : L"");
		AllowSetForegroundWindow(ASFW_ANY);
		hr = psd->ShellExecute(bstrFile, vParameters, vDirectory, vEmpty, vShow);
		SysFreeString(bstrFile);
		VariantClear(&vParameters);
		VariantClear(&vDirectory);
	}

	if(psd) psd->Release();
	if(pdispApp) pdispApp->Release();
	if(psfvd) psfvd->Release();
	if(pdispBackground) pdispBackground->Release();
	if(psv) psv->Release();
	if(psb) psb->Release();
	if(psp) psp->Release();
	if(pdisp) pdisp->Release();
	if(psw) psw->Release();
	return hr;
}

//アプリを通常の権限で起動する
//管理者として実行中でも、起動したアプリに管理者権限を引き継がせない(失敗しても昇格したままでは起動しない)
BOOL ShellExecuteUnelevated(LPCTSTR File, LPCTSTR Parameters, LPCTSTR Directory)
{
	HRESULT hr, hrInit;

	if(!IsElevated())
		return (INT_PTR)ShellExecute(NULL, NULL, File, Parameters, Directory, SW_SHOWDEFAULT) > 32;

	hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
	hr = ShellExecuteFromExplorer(File, Parameters, Directory);
	if(SUCCEEDED(hrInit))
		CoUninitialize();
	return SUCCEEDED(hr);
}

//Program Files の中で動いているか。中のファイルは、通常の権限では書き換えられない
BOOL IsInstalled()
{
	static int Installed = -1;

	if(Installed < 0)
	{
		TCHAR szExe[MAX_PATH], szLong[MAX_PATH];
		PWSTR pszFolder = NULL;
		DWORD dwLength;

		Installed = 0;
		GetModuleFileName(NULL, szExe, MAX_PATH);
		dwLength = GetLongPathName(szExe, szLong, MAX_PATH);
		if(dwLength > 0 && dwLength < MAX_PATH && SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, NULL, &pszFolder)))
		{
			int nLength = lstrlen(pszFolder);
			if(StrCmpNI(szLong, pszFolder, nLength) == 0 && szLong[nLength] == '\\')
				Installed = 1;
		}
		CoTaskMemFree(pszFolder);
	}
	return Installed == 1;
}

//管理者として実行中でも、このスレッドのファイル操作を通常の権限で行う。成功したら RevertToSelf で戻すこと
//利用者のフォルダにリンクを仕込まれて、システムのファイルを読み書きさせられるのを防ぐ
static BOOL BeginUserFileAccess()
{
	HANDLE hToken = NULL, hRestricted = NULL, hUser = NULL;
	BYTE Sid[SECURITY_MAX_SID_SIZE];
	DWORD dwSize = sizeof(Sid);
	TOKEN_MANDATORY_LABEL Label = {0};
	BOOL Result;

	Label.Label.Attributes = SE_GROUP_INTEGRITY;
	Label.Label.Sid = Sid;
	Result = OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE|TOKEN_QUERY|TOKEN_ASSIGN_PRIMARY|TOKEN_ADJUST_DEFAULT, &hToken)
		&& CreateRestrictedToken(hToken, LUA_TOKEN, 0, NULL, 0, NULL, 0, NULL, &hRestricted)
		&& DuplicateTokenEx(hRestricted, TOKEN_QUERY|TOKEN_IMPERSONATE|TOKEN_ADJUST_DEFAULT, NULL, SecurityImpersonation, TokenImpersonation, &hUser)
		&& CreateWellKnownSid(WinMediumLabelSid, NULL, Sid, &dwSize)
		&& SetTokenInformation(hUser, TokenIntegrityLevel, &Label, sizeof(Label) + dwSize)
		&& SetThreadToken(NULL, hUser);
	if(hUser) CloseHandle(hUser);
	if(hRestricted) CloseHandle(hRestricted);
	if(hToken) CloseHandle(hToken);
	return Result;
}

//この変数がある間、ファイル操作を通常の権限で行う。Okがfalseなら権限を下げられていないので、ファイルに触れないこと
class UserFileAccess
{
	BOOL Active;
public:
	BOOL Ok;
	UserFileAccess()
	{
		Active = IsElevated() && BeginUserFileAccess();
		Ok = Active || !IsElevated();
	}
	~UserFileAccess()
	{
		if(Active)
			RevertToSelf();
	}
	UserFileAccess(const UserFileAccess&) = delete;
	UserFileAccess& operator=(const UserFileAccess&) = delete;
};

//管理者としての自動起動は、タスクスケジューラの「最上位の特権」で行う。UACの確認は、登録と解除のときだけ出る
//Program Files の外では、exeを書き換えられると、確認なしで管理者権限を奪われる。登録する前に、利用者に説明して同意を得ること
#define TASK_PREFIX	TEXT("OpenMauSujiR-")
_COM_SMARTPTR_TYPEDEF(ITaskService, __uuidof(ITaskService));
_COM_SMARTPTR_TYPEDEF(ITaskFolder, __uuidof(ITaskFolder));
_COM_SMARTPTR_TYPEDEF(IRegisteredTask, __uuidof(IRegisteredTask));
_COM_SMARTPTR_TYPEDEF(IRegisteredTaskCollection, __uuidof(IRegisteredTaskCollection));

static tstring GetUserSidString()
{
	HANDLE hToken;
	BYTE Buffer[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
	DWORD dwSize;
	LPTSTR pszSid = NULL;
	tstring Result;

	if(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken))
	{
		if(GetTokenInformation(hToken, TokenUser, Buffer, sizeof(Buffer), &dwSize)
			&& ConvertSidToStringSid(((TOKEN_USER*)Buffer)->User.Sid, &pszSid))
		{
			Result = pszSid;
			LocalFree(pszSid);
		}
		CloseHandle(hToken);
	}
	return Result;
}

static tstring EscapeXml(LPCTSTR Text)
{
	tstring Result;

	for(; *Text; Text++)
	{
		if(*Text == '&')
			Result += TEXT("&amp;");
		else
			Result += *Text;
	}
	return Result;
}

static tstring GetTaskXml(const tstring &Sid, BOOL Lefty)
{
	TCHAR szExe[MAX_PATH], szDir[MAX_PATH];

	GetModuleFileName(NULL, szExe, MAX_PATH);
	CopyText(szDir, szExe);
	PathCchRemoveFileSpec(szDir, ARRAYSIZE(szDir));
	//既定では、電池での動作中は起動せず、3日で終了させられ、優先度も低い
	//「/restart」は、実行中のものが終了するまで待たせる指定。通常の権限から切り替えるときにも、このタスクを使う
	return tstring(TEXT("<?xml version=\"1.0\" encoding=\"UTF-16\"?>")
		TEXT("<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">")
		TEXT("<Triggers><LogonTrigger><Enabled>true</Enabled><UserId>")) + Sid + TEXT("</UserId></LogonTrigger></Triggers>")
		TEXT("<Principals><Principal id=\"Author\"><UserId>") + Sid + TEXT("</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>")
		TEXT("<Settings><MultipleInstancesPolicy>Parallel</MultipleInstancesPolicy><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>")
		TEXT("<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries><ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>4</Priority></Settings>")
		TEXT("<Actions Context=\"Author\"><Exec><Command>") + EscapeXml(szExe) + TEXT("</Command><Arguments>/restart") + (Lefty ? TEXT(" /L") : TEXT(""))
		+ TEXT("</Arguments><WorkingDirectory>") + EscapeXml(szDir) + TEXT("</WorkingDirectory></Exec></Actions></Task>");
}

//このexeをタスクに登録できる場所か。外せるドライブやネットワークは、中身が別のものに入れ替わるので使わない
static BOOL IsTaskLocation()
{
	TCHAR szRoot[MAX_PATH];

	if(szConfigFilePath[0])
		return FALSE;
	if(IsInstalled())
		return TRUE;
	return GetModuleFileName(NULL, szRoot, MAX_PATH) < MAX_PATH && SUCCEEDED(PathCchStripToRoot(szRoot, MAX_PATH)) && GetDriveType(szRoot) == DRIVE_FIXED;
}

static HRESULT OpenTaskFolder(ITaskFolderPtr &pFolder)
{
	ITaskServicePtr pService;
	HRESULT hr;

	hr = pService.CreateInstance(CLSID_TaskScheduler, NULL, CLSCTX_INPROC_SERVER);
	if(SUCCEEDED(hr))
		hr = pService->Connect(_variant_t(), _variant_t(), _variant_t(), _variant_t());
	if(SUCCEEDED(hr))
		hr = pService->GetFolder(_bstr_t(TEXT("\\")), &pFolder);
	return hr;
}

//このタスクが、自分を最上位の特権で動かすものか。ほかの利用者も、同じ名前のタスクを先に作れる
//get_UserIdはドメインのない名前を返すことがあるので、XMLにあるSIDで確かめる
static BOOL IsOwnTask(IRegisteredTask* pTask, LPCTSTR Xml)
{
	_com_ptr_t<_com_IIID<ITaskDefinition, &__uuidof(ITaskDefinition)>> pDefinition;
	_com_ptr_t<_com_IIID<IPrincipal, &__uuidof(IPrincipal)>> pPrincipal;
	TASK_RUNLEVEL_TYPE Level = TASK_RUNLEVEL_LUA;
	LPCTSTR Begin = StrStr(Xml, TEXT("<Principals>")), End = Begin ? StrStr(Begin, TEXT("</Principals>")) : NULL, User;
	tstring Self = GetUserSidString();

	if(Self.empty() || !End ||
		FAILED(pTask->get_Definition(&pDefinition)) || FAILED(pDefinition->get_Principal(&pPrincipal)) ||
		FAILED(pPrincipal->get_RunLevel(&Level)) || Level != TASK_RUNLEVEL_HIGHEST)
		return FALSE;
	User = StrStrI(Begin, (TEXT("<UserId>") + Self + TEXT("</UserId>")).c_str());
	return User && User < End;
}

//このexeを管理者として開始するタスクを取得する
static HRESULT GetAdminTask(IRegisteredTaskPtr &pTask)
{
	ITaskFolderPtr pFolder;
	BSTR bstrXml = NULL;
	VARIANT_BOOL Enabled = VARIANT_FALSE;
	TCHAR szExe[MAX_PATH];
	HRESULT hr;

	hr = OpenTaskFolder(pFolder);
	if(SUCCEEDED(hr))
		hr = pFolder->GetTask(_bstr_t((TASK_PREFIX + GetUserSidString()).c_str()), &pTask);
	if(SUCCEEDED(hr))
		hr = pTask->get_Enabled(&Enabled);
	if(SUCCEEDED(hr))
		hr = pTask->get_Xml(&bstrXml);
	if(SUCCEEDED(hr))
	{
		GetModuleFileName(NULL, szExe, MAX_PATH);
		if(!Enabled || !StrStrI(bstrXml, (TEXT("<Command>") + EscapeXml(szExe) + TEXT("</Command>")).c_str()) || !IsOwnTask(pTask, bstrXml))
			hr = E_FAIL;
	}
	SysFreeString(bstrXml);
	return hr;
}

//このexeを管理者として開始するタスクが登録されているか。Runのときは実行もする
static BOOL UseAdminTask(BOOL Run)
{
	HRESULT hr, hrInit;

	if(!IsTaskLocation())
		return FALSE;
	hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
	{
		IRegisteredTaskPtr pTask;
		IRunningTask *pRunning = NULL;

		hr = GetAdminTask(pTask);
		if(SUCCEEDED(hr) && Run)
			hr = pTask->Run(_variant_t(), &pRunning);
		if(pRunning)
			pRunning->Release();
	}
	if(SUCCEEDED(hrInit))
		CoUninitialize();
	return SUCCEEDED(hr);
}

//管理者として実行しているプロセスから、タスクを登録または解除する
static HRESULT RegisterAdminTask(BOOL Enable, BOOL Lefty)
{
	tstring Sid = GetUserSidString();
	ITaskFolderPtr pFolder;
	IRegisteredTaskPtr pTask;
	HRESULT hr;

	if(Sid.empty() || (Enable && !IsTaskLocation()))
		return E_FAIL;
	hr = OpenTaskFolder(pFolder);
	if(FAILED(hr))
		return hr;
	//同じ名前で先に作られていると、そのアクセス権が残るので、必ず消してから作る
	hr = pFolder->DeleteTask(_bstr_t((TASK_PREFIX + Sid).c_str()), 0);
	if(FAILED(hr) && hr != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
		return hr;
	if(!Enable)
		return S_OK;
	//本人には、確認と実行だけを許可する。書き換えられると、好きなプログラムを管理者として動かせてしまう
	tstring Sddl = TEXT("D:P(A;;FA;;;BA)(A;;FA;;;SY)(A;;FRFX;;;") + Sid + TEXT(")");
	return pFolder->RegisterTask(_bstr_t((TASK_PREFIX + Sid).c_str()), _bstr_t(GetTaskXml(Sid, Lefty).c_str()), TASK_CREATE,
		_variant_t(Sid.c_str()), _variant_t(), TASK_LOGON_INTERACTIVE_TOKEN, _variant_t(Sddl.c_str()), &pTask);
}

//アンインストールのとき、全員分のタスクを消す
static HRESULT DeleteAllAdminTasks()
{
	ITaskFolderPtr pFolder;
	IRegisteredTaskCollectionPtr pTasks;
	LONG Count = 0;
	HRESULT hr;

	hr = OpenTaskFolder(pFolder);
	if(SUCCEEDED(hr))
		hr = pFolder->GetTasks(TASK_ENUM_HIDDEN, &pTasks);
	if(SUCCEEDED(hr))
		hr = pTasks->get_Count(&Count);
	for(LONG i=Count; SUCCEEDED(hr) && i>0; i--)
	{
		IRegisteredTaskPtr pTask;
		BSTR bstrName = NULL;

		if(SUCCEEDED(pTasks->get_Item(_variant_t(i), &pTask)) && SUCCEEDED(pTask->get_Name(&bstrName))
			&& StrCmpNI(bstrName, TASK_PREFIX, lstrlen(TASK_PREFIX)) == 0)
			hr = pFolder->DeleteTask(bstrName, 0);
		SysFreeString(bstrName);
	}
	return hr;
}

//「/task:」で起動されたときの処理。登録には管理者権限が要るので、設定画面から別のプロセスとして呼び出す
//「/task:on:利用者のSID」「/task:off:利用者のSID」「/task:uninstall」。戻り値はプロセスの終了コードで、0が成功
static int RunTaskCommand(LPCTSTR Arguments)
{
	HRESULT hr = E_INVALIDARG;
	BOOL Lefty = StrStrI(Arguments, TEXT(" /L")) != NULL;
	tstring Sid = GetUserSidString();

	if(!IsElevated() || FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE)))
		return 1;
	//UACで別の利用者のパスワードを入れると、その利用者のタスクになってしまう
	if(StrCmpNI(Arguments, TEXT("/task:on:"), 9) == 0 && StrCmpNI(Arguments + 9, Sid.c_str(), (int)Sid.length()) == 0)
		hr = RegisterAdminTask(TRUE, Lefty);
	else if(StrCmpNI(Arguments, TEXT("/task:off:"), 10) == 0 && StrCmpNI(Arguments + 10, Sid.c_str(), (int)Sid.length()) == 0)
		hr = RegisterAdminTask(FALSE, Lefty);
	else if(StrCmpNI(Arguments, TEXT("/task:uninstall"), 15) == 0)
		hr = DeleteAllAdminTasks();
	CoUninitialize();
	return SUCCEEDED(hr) ? 0 : 1;
}

//この利用者のまま管理者になれるか。標準ユーザーがUACで入力するのは、別の利用者のパスワードなので含めない
static BOOL CanElevateSelf()
{
	HANDLE hToken;
	TOKEN_ELEVATION_TYPE Type = TokenElevationTypeDefault;
	DWORD dwSize;

	if(IsElevated())
		return TRUE;
	if(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken))
	{
		GetTokenInformation(hToken, TokenElevationType, &Type, sizeof(Type), &dwSize);
		CloseHandle(hToken);
	}
	return Type == TokenElevationTypeLimited;
}

//管理者としての自動起動を選べるか
BOOL CanUseAdminTask()
{
	return IsTaskLocation() && CanElevateSelf();
}

BOOL SetAdminAutoStart(HWND hwnd, BOOL Enable)
{
	TCHAR szExe[MAX_PATH];
	tstring Parameters = (Enable ? TEXT("/task:on:") : TEXT("/task:off:")) + GetUserSidString() + (LeftyMode ? TEXT(" /L") : TEXT(""));
	SHELLEXECUTEINFO sei = {sizeof(sei)};
	DWORD dwExitCode = 1;

	if(IsElevated())
		return RunTaskCommand(Parameters.c_str()) == 0;

	GetModuleFileName(NULL, szExe, MAX_PATH);
	sei.fMask = SEE_MASK_NOASYNC|SEE_MASK_NOCLOSEPROCESS;
	sei.hwnd = hwnd;
	sei.lpVerb = TEXT("runas");
	sei.lpFile = szExe;
	sei.lpParameters = Parameters.c_str();
	sei.nShow = SW_SHOWDEFAULT;
	if(!ShellExecuteEx(&sei) || sei.hProcess == NULL)
		return FALSE;
	//フックと同じスレッドなので、メッセージを処理しながら待つ。止めるとマウスが動かなくなる
	EnableWindow(hwnd, FALSE);
	for(ULONGLONG Start = GetTickCount64(); GetTickCount64() - Start < 15000; )
	{
		MSG msg;

		if(MsgWaitForMultipleObjects(1, &sei.hProcess, FALSE, 1000, QS_ALLINPUT) == WAIT_OBJECT_0)
			break;
		while(PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
		{
			if(msg.message == WM_QUIT)
			{
				PostQuitMessage((int)msg.wParam);
				Start = 0;
				break;
			}
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}
	}
	EnableWindow(hwnd, TRUE);
	GetExitCodeProcess(sei.hProcess, &dwExitCode);	//終わっていなければ STILL_ACTIVE
	CloseHandle(sei.hProcess);
	return dwExitCode == 0;
}

//権限を切り替えて再起動する。新しいプロセスを起動できたときTRUE
BOOL RestartElevated(HWND hwnd, BOOL Elevate)
{
	TCHAR szExe[MAX_PATH];
	TCHAR szDir[MAX_PATH];
	TCHAR szParameters[MAX_PATH + 40];

	GetModuleFileName(NULL, szExe, MAX_PATH);
	CopyText(szDir, szExe);
	PathCchRemoveFileSpec(szDir, ARRAYSIZE(szDir));
	CopyText(szParameters, TEXT("/restart"));
	if(LeftyMode)
		AppendText(szParameters, TEXT(" /L"));
	if(szConfigFilePath[0])
	{
		AppendText(szParameters, TEXT(" /I:\""));
		AppendText(szParameters, szConfigFilePath);
		AppendText(szParameters, TEXT("\""));
	}

	if(!Elevate)
		return ShellExecuteUnelevated(szExe, szParameters, szDir);

	if(UseAdminTask(TRUE))	//登録してあれば、UACの確認なしで切り替えられる
		return TRUE;

	SHELLEXECUTEINFO sei = {sizeof(sei)};
	sei.fMask = SEE_MASK_NOASYNC;
	sei.hwnd = hwnd;
	sei.lpVerb = TEXT("runas");
	sei.lpFile = szExe;
	sei.lpParameters = szParameters;
	sei.lpDirectory = szDir;
	sei.nShow = SW_SHOWDEFAULT;
	return ShellExecuteEx(&sei);
}

//自動起動は、スタートアップフォルダのショートカットで行う
//利用者がエクスプローラーで確認や削除ができ、レジストリにも書き込まない
static BOOL GetStartupLinkPath(LPTSTR Path, int nSize)
{
	PWSTR pszFolder = NULL;
	BOOL Result = FALSE;

	if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Startup, KF_FLAG_CREATE, NULL, &pszFolder)))
	{
		if(lstrlen(pszFolder) + lstrlen(TEXT("\\OpenMauSujiR.lnk")) < nSize)
		{
			StringCchPrintf(Path, nSize, TEXT("%s\\OpenMauSujiR.lnk"), pszFolder);
			Result = TRUE;
		}
	}
	CoTaskMemFree(pszFolder);
	return Result;
}

//このexeを指すショートカットが登録されているか
BOOL IsAutoStartEnabled()
{
	TCHAR szLink[MAX_PATH], szTarget[MAX_PATH] = TEXT(""), szExe[MAX_PATH];
	IShellLink *psl = NULL;
	IPersistFile *ppf = NULL;
	HRESULT hr, hrInit;

	hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
	hr = CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&psl));
	if(SUCCEEDED(hr))
		hr = psl->QueryInterface(IID_PPV_ARGS(&ppf));
	if(SUCCEEDED(hr))
	{
		UserFileAccess Access;

		if(!Access.Ok || !GetStartupLinkPath(szLink, MAX_PATH) || !PathFileExists(szLink))
			hr = E_FAIL;
		else
			hr = ppf->Load(szLink, STGM_READ);
	}
	if(SUCCEEDED(hr))
		hr = psl->GetPath(szTarget, MAX_PATH, NULL, 0);
	if(ppf) ppf->Release();
	if(psl) psl->Release();
	if(SUCCEEDED(hrInit))
		CoUninitialize();

	GetModuleFileName(NULL, szExe, MAX_PATH);
	return SUCCEEDED(hr) && lstrcmpi(szTarget, szExe) == 0;
}

BOOL SetAutoStart(BOOL Enable)
{
	TCHAR szLink[MAX_PATH], szExe[MAX_PATH], szDir[MAX_PATH];
	TCHAR szParameters[MAX_PATH + 20] = TEXT("");
	IShellLink *psl = NULL;
	IPersistFile *ppf = NULL;
	HRESULT hr, hrInit;

	//スタートアップフォルダは通常の権限で書き換えられる。リンクで別のファイルへ向けられないように、権限を下げて操作する
	if(!Enable)
	{
		UserFileAccess Access;

		return Access.Ok && GetStartupLinkPath(szLink, MAX_PATH) && (DeleteFile(szLink) || GetLastError() == ERROR_FILE_NOT_FOUND);
	}

	GetModuleFileName(NULL, szExe, MAX_PATH);
	CopyText(szDir, szExe);
	PathCchRemoveFileSpec(szDir, ARRAYSIZE(szDir));
	if(LeftyMode)
		AppendText(szParameters, TEXT("/L "));
	if(szConfigFilePath[0])
	{
		AppendText(szParameters, TEXT("/I:\""));
		AppendText(szParameters, szConfigFilePath);
		AppendText(szParameters, TEXT("\""));
	}

	hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
	hr = CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&psl));
	if(SUCCEEDED(hr))
		hr = psl->SetPath(szExe);
	if(SUCCEEDED(hr))
		hr = psl->SetWorkingDirectory(szDir);
	if(SUCCEEDED(hr))
		hr = psl->SetArguments(szParameters);
	if(SUCCEEDED(hr))
		hr = psl->QueryInterface(IID_PPV_ARGS(&ppf));
	if(SUCCEEDED(hr))
	{
		UserFileAccess Access;

		hr = Access.Ok && GetStartupLinkPath(szLink, MAX_PATH) ? ppf->Save(szLink, TRUE) : E_FAIL;
	}
	if(ppf) ppf->Release();
	if(psl) psl->Release();
	if(SUCCEEDED(hrInit))
		CoUninitialize();
	return SUCCEEDED(hr);
}

//低い権限のプロセスから受け取る必要があるメッセージだけを許可する
//ジェスチャーに関するメッセージは自プロセス内で完結するので、許可してはいけない
void AllowLowerIntegrityMessages(HWND hwnd)
{
	ChangeWindowMessageFilterEx(hwnd, RegisterWindowMessage(TEXT("TaskbarCreated")), MSGFLT_ALLOW, NULL);
	ChangeWindowMessageFilterEx(hwnd, RegisterWindowMessage(SHOWDIALOG_MSGNAME), MSGFLT_ALLOW, NULL);
	ChangeWindowMessageFilterEx(hwnd, MYMSG_TRAY, MSGFLT_ALLOW, NULL);
}

static const COMDLG_FILTERSPEC AllFiles[] = {{L"all(*.*)", L"*.*"}};
static const COMDLG_FILTERSPEC CursorFiles[] = {{L"ポインタ (*.ani, *.cur)", L"*.ani;*.cur"}, {L"アニメーション ポインタ (*.ani)", L"*.ani"},
	{L"静的ポインタ (*.cur)", L"*.cur"}, {L"すべてのファイル", L"*.*"}};

//ファイルを選ぶ画面。選ばれたらPathを書き換えてTRUEを返す。Pathの大きさはMAX_PATH以上であること
//OptionsはFOS_で始まる値。最初に表示する場所と名前は、呼び出す前のPathから決める
static BOOL PickFile(HWND hOwner, BOOL Save, LPCWSTR Title, const COMDLG_FILTERSPEC* Filters, UINT FilterCount, DWORD Options, LPWSTR Path)
{
	HRESULT hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
	BOOL Result = FALSE;
	DarkDialogExclude Exclude;

	{
		_com_ptr_t<_com_IIID<IFileDialog, &__uuidof(IFileDialog)>> pDialog;
		_com_ptr_t<_com_IIID<IShellItem, &__uuidof(IShellItem)>> pItem;
		DWORD Default = 0;
		PWSTR pszPath = NULL;

		if(SUCCEEDED(CoCreateInstance(Save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, __uuidof(IFileDialog), (void**)&pDialog)))
		{
			pDialog->GetOptions(&Default);
			pDialog->SetOptions((Default & ~(FOS_FILEMUSTEXIST|FOS_OVERWRITEPROMPT)) | FOS_NOCHANGEDIR | FOS_FORCEFILESYSTEM | Options);
			pDialog->SetTitle(Title);
			pDialog->SetFileTypes(FilterCount, Filters);
			if(Path[0])
			{
				WCHAR szDir[MAX_PATH];

				if(PathFindFileName(Path) != Path && GetFullPathName(Path, MAX_PATH, szDir, NULL) < MAX_PATH &&
					SUCCEEDED(PathCchRemoveFileSpec(szDir, MAX_PATH)) &&
					SUCCEEDED(SHCreateItemFromParsingName(szDir, NULL, __uuidof(IShellItem), (void**)&pItem)))
				{
					pDialog->SetFolder(pItem);
				}
				pDialog->SetFileName(PathFindFileName(Path));
				pItem = NULL;
			}
			if(SUCCEEDED(pDialog->Show(hOwner)) && SUCCEEDED(pDialog->GetResult(&pItem)) && SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)))
			{
				if(lstrlenW(pszPath) < MAX_PATH)
					Result = SUCCEEDED(StringCchCopyW(Path, MAX_PATH, pszPath));
				CoTaskMemFree(pszPath);
			}
		}
	}
	if(SUCCEEDED(hrInit))
		CoUninitialize();
	return Result;
}

//音の再生。コマンドのスレッドだけで使う
//Media FoundationはWindowsのNエディションにないことがあるので、使うときに読み込む
class SoundPlayer
{
	class Notify : public IMFMediaEngineNotify
	{
		LONG Count = 1;
	public:
		STDMETHODIMP QueryInterface(REFIID riid, void** ppv)
		{
			if(riid != __uuidof(IUnknown) && riid != __uuidof(IMFMediaEngineNotify))
			{
				*ppv = NULL;
				return E_NOINTERFACE;
			}
			*ppv = static_cast<IMFMediaEngineNotify*>(this);
			AddRef();
			return S_OK;
		}
		STDMETHODIMP_(ULONG) AddRef(){ return InterlockedIncrement(&Count); }
		STDMETHODIMP_(ULONG) Release()
		{
			LONG n = InterlockedDecrement(&Count);
			if(n == 0)
				delete this;
			return n;
		}
		STDMETHODIMP EventNotify(DWORD Event, DWORD_PTR, DWORD)
		{
			if(Event == MF_MEDIA_ENGINE_EVENT_ERROR)
				MessageBeep(MB_OK);	//再生できない形式
			return S_OK;
		}
	};

	HMODULE hPlat = NULL;
	BOOL Started = FALSE;
	decltype(&MFShutdown) pMFShutdown = NULL;
	decltype(&MFCreateMFByteStreamOnStream) pMFCreateMFByteStreamOnStream = NULL;
	IMFMediaEngineEx* pEngine = NULL;

	BOOL Init()
	{
		decltype(&MFStartup) pMFStartup;
		decltype(&MFCreateAttributes) pMFCreateAttributes;
		IMFMediaEngineClassFactory* pFactory = NULL;
		IMFAttributes* pAttributes = NULL;
		IMFMediaEngine* pBase = NULL;
		Notify* pNotify;

		if(pEngine)
			return TRUE;
		if(!hPlat)
			hPlat = LoadLibraryEx(TEXT("mfplat.dll"), NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
		if(!hPlat)
			return FALSE;
		pMFStartup = (decltype(pMFStartup))GetProcAddress(hPlat, "MFStartup");
		pMFCreateAttributes = (decltype(pMFCreateAttributes))GetProcAddress(hPlat, "MFCreateAttributes");
		pMFShutdown = (decltype(pMFShutdown))GetProcAddress(hPlat, "MFShutdown");
		pMFCreateMFByteStreamOnStream = (decltype(pMFCreateMFByteStreamOnStream))GetProcAddress(hPlat, "MFCreateMFByteStreamOnStream");
		if(!pMFStartup || !pMFCreateAttributes || !pMFShutdown || !pMFCreateMFByteStreamOnStream)
			return FALSE;
		if(!Started)
			Started = SUCCEEDED(pMFStartup(MF_VERSION, MFSTARTUP_FULL));
		if(!Started)
			return FALSE;
		pNotify = new Notify;
		if(SUCCEEDED(CoCreateInstance(CLSID_MFMediaEngineClassFactory, NULL, CLSCTX_INPROC_SERVER, __uuidof(IMFMediaEngineClassFactory), (void**)&pFactory)) &&
			SUCCEEDED(pMFCreateAttributes(&pAttributes, 1)) &&
			SUCCEEDED(pAttributes->SetUnknown(MF_MEDIA_ENGINE_CALLBACK, pNotify)) &&
			SUCCEEDED(pFactory->CreateInstance(MF_MEDIA_ENGINE_AUDIOONLY, pAttributes, &pBase)))
		{
			pBase->QueryInterface(__uuidof(IMFMediaEngineEx), (void**)&pEngine);
		}
		if(pBase)
			pBase->Release();
		if(pAttributes)
			pAttributes->Release();
		if(pFactory)
			pFactory->Release();
		pNotify->Release();
		return pEngine != NULL;
	}

	//ファイルを全部読み込む。再生中もファイルを開いたままにしない
	static IStream* ReadAll(LPCWSTR Path)
	{
		HANDLE hFile = CreateFile(Path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		LARGE_INTEGER Size;
		IStream* pStream = NULL;
		DWORD Read = 0;

		if(hFile == INVALID_HANDLE_VALUE)
			return NULL;
		if(GetFileSizeEx(hFile, &Size) && Size.QuadPart > 0 && Size.QuadPart <= 256*1024*1024)
		{
			BYTE* Data = (BYTE*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)Size.QuadPart);
			if(Data)
			{
				if(ReadFile(hFile, Data, (DWORD)Size.QuadPart, &Read, NULL) && Read == Size.QuadPart)
					pStream = SHCreateMemStream(Data, Read);
				HeapFree(GetProcessHeap(), 0, Data);
			}
		}
		CloseHandle(hFile);
		return pStream;
	}

public:
	//名前から音のファイルを探す。サウンドの設定にある名前 (SystemAsteriskなど) も使える
	static BOOL Find(LPCWSTR Name, WCHAR (&Path)[MAX_PATH])
	{
		WCHAR szKey[MAX_PATH + 64];
		DWORD Size = sizeof(Path);
		PWSTR pszWindows = NULL;
		BOOL Result = FALSE;

		if(!wcschr(Name, '\\') && SUCCEEDED(StringCchPrintf(szKey, ARRAYSIZE(szKey), L"AppEvents\\Schemes\\Apps\\.Default\\%s\\.Current", Name)) &&
			RegGetValue(HKEY_CURRENT_USER, szKey, NULL, RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ, NULL, Path, &Size) == ERROR_SUCCESS && Path[0])
		{
			return TRUE;
		}
		if(SearchPath(NULL, Name, L".wav", MAX_PATH, Path, NULL) - 1 < MAX_PATH - 1 && !PathIsDirectory(Path))
			return TRUE;
		if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Windows, 0, NULL, &pszWindows)) &&
			SUCCEEDED(StringCchPrintf(szKey, ARRAYSIZE(szKey), L"%s\\Media", pszWindows)))
		{
			Result = SearchPath(szKey, Name, L".wav", MAX_PATH, Path, NULL) - 1 < MAX_PATH - 1 && !PathIsDirectory(Path);
		}
		CoTaskMemFree(pszWindows);
		return Result;
	}

	//再生を始めて、すぐに戻る。前の音は止まる。再生できないときは、Windowsの標準の音を鳴らす
	void Play(LPCWSTR Name)
	{
		WCHAR Path[MAX_PATH], Local[MAX_PATH];
		//ネットワーク上のファイルは、探すだけでも相手へ接続するので、探す前と後の両方で調べる
		IStream* pStream = Name[0] && (!wcspbrk(Name, L"\\/:") || GetLocalFilePath(Name, Local, MAX_PATH)) && Find(Name, Path) && GetLocalFilePath(Path, Local, MAX_PATH) ? ReadAll(Local) : NULL;
		IMFByteStream* pBytes = NULL;
		BOOL Result = FALSE;

		if(!Name[0])
			return;
		if(pStream && Init() && SUCCEEDED(pMFCreateMFByteStreamOnStream(pStream, &pBytes)))
		{
			BSTR Url = SysAllocString(Path);

			Result = SUCCEEDED(pEngine->SetSourceFromByteStream(pBytes, Url)) && SUCCEEDED(pEngine->Play());
			SysFreeString(Url);
			pBytes->Release();
		}
		if(pStream)
			pStream->Release();
		if(!Result)
			MessageBeep(MB_OK);
	}

	//スレッドが終わる前に呼ぶ
	void Close()
	{
		if(pEngine)
		{
			pEngine->Shutdown();
			pEngine->Release();
			pEngine = NULL;
		}
		if(Started)
			pMFShutdown();
		Started = FALSE;
	}
};
static SoundPlayer Sound;

//共有のアイコンとカーソル。破棄してはいけない
HICON LoadSharedIcon(HINSTANCE hInst, LPCTSTR Name)
{
	return (HICON)LoadImage(hInst, Name, IMAGE_ICON, 0, 0, LR_DEFAULTSIZE|LR_SHARED);
}

HCURSOR LoadSharedCursor(HINSTANCE hInst, LPCTSTR Name)
{
	return (HCURSOR)LoadImage(hInst, Name, IMAGE_CURSOR, 0, 0, LR_DEFAULTSIZE|LR_SHARED);
}

//メニューに項目を加える。TextがNULLのときは区切り線
BOOL InsertMenuText(HMENU hMenu, UINT Item, BOOL ByPosition, UINT ID, LPCTSTR Text, BOOL Grayed)
{
	MENUITEMINFO mii = {sizeof(MENUITEMINFO)};

	mii.fMask = MIIM_FTYPE|MIIM_STATE|MIIM_ID;
	mii.fType = Text ? MFT_STRING : MFT_SEPARATOR;
	mii.fState = Grayed ? MF_GRAYED : MF_ENABLED;
	mii.wID = ID;
	if(Text)
	{
		mii.fMask |= MIIM_STRING;
		mii.dwTypeData = (LPTSTR)Text;
	}
	return InsertMenuItem(hMenu, Item, ByPosition, &mii);
}

//メニューの項目にチェックを付ける。灰色などの状態は変えない
void SetMenuChecked(HMENU hMenu, UINT ID)
{
	MENUITEMINFO mii = {sizeof(MENUITEMINFO)};

	mii.fMask = MIIM_STATE;
	if(!GetMenuItemInfo(hMenu, ID, FALSE, &mii))
		return;
	mii.fState |= MFS_CHECKED;
	SetMenuItemInfo(hMenu, ID, FALSE, &mii);
}

//設定値は96dpiのピクセル数なので、カーソルがあるモニターの拡大率に合わせる
int ScaleForCursor(int Value)
{
	POINT pt;
	UINT dpiX = 96, dpiY = 96;

	GetCursorPos(&pt);
	GetDpiForMonitor(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), MDT_EFFECTIVE_DPI, &dpiX, &dpiY);
	return MulDiv(Value, dpiX, 96);
}

HFONT CreateNaviFont()
{
	LOGFONT lfScaled = lf;

	lfScaled.lfHeight = MulDiv(lf.lfHeight, GetDpiForSystem(), 96);
	return CreateFontIndirect(&lfScaled);
}

BOOL GetWindowPosition(HWND hwnd, LPPOINT lpPoint)
{
	RECT rc;

	if(GetWindowRect(hwnd, &rc))
	{
		lpPoint->x = rc.left;
		lpPoint->y = rc.top;
		return TRUE;
	}
	return FALSE;
}

//軌跡
void MouseGestureTrailStart();

void DrawTrail()
{
	if(hwndLayeredWindow)
	{
		int i;

		//全画面のウィンドウを出すのは重いので、実際に線を描くときまで遅らせる
		if(hBitmapOldGestureTrail==NULL)
			MouseGestureTrailStart();

		Gdiplus::Graphics graphics(hdcMouseGestureTrail);
		graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		graphics.Clear(Gdiplus::Color(0, 0, 0, 0));

		Gdiplus::Color color;
		color.SetFromCOLORREF(MouseGestureTrailColor);
		Gdiplus::Pen pen(color, (Gdiplus::REAL)MouseGestureTrailWidth);
		pen.SetStartCap(Gdiplus::LineCapRound);
		pen.SetEndCap(Gdiplus::LineCapRound);

		RECT rc;
		GetWindowRect(hwndLayeredWindow, &rc);

		for(i=1;i<(int)GestureTrail.size();i++)
		{
			graphics.DrawLine(&pen,
				(int)(GestureTrail[i-1].x - rc.left),
				(int)(GestureTrail[i-1].y - rc.top),
				(int)(GestureTrail[i].x - rc.left),
				(int)(GestureTrail[i].y - rc.top)
				);
		}

		HDC hdcDst = GetDC(NULL);
		BITMAP bm;
		GetObject(GetCurrentObject(hdcMouseGestureTrail, OBJ_BITMAP), sizeof(BITMAP), &bm);
		SIZE size = {bm.bmWidth, bm.bmHeight};
		POINT ptSrc = {0, 0};
		BLENDFUNCTION blend = {AC_SRC_OVER, 0, 0xff, AC_SRC_ALPHA};
		UpdateLayeredWindow(
			hwndLayeredWindow, hdcDst, NULL, &size, hdcMouseGestureTrail, &ptSrc, 0, &blend, ULW_ALPHA);
		ReleaseDC(NULL, hdcDst);
	}
	else
	{
		HDC hdc;
		HPEN hPen, hPenOld;
		int i;

		hdc = GetDC(NULL);
		hPen = CreatePen(PS_SOLID, MouseGestureTrailWidth, MouseGestureTrailColor);
		hPenOld = (HPEN)SelectObject(hdc, hPen);

		MoveToEx(hdc, GestureTrail[0].x, GestureTrail[0].y, NULL);
		for(i=1;i<(int)GestureTrail.size();i++)
		{
			LineTo(hdc, GestureTrail[i].x, GestureTrail[i].y);
			MoveToEx(hdc, GestureTrail[i].x, GestureTrail[i].y, NULL);
		}

		SelectObject(hdc, hPenOld);
		DeleteObject(hPen);
		ReleaseDC(NULL, hdc);
	}
}

void SetMouseGestureTrailMode(DWORD DrawMode)
{
	if(DrawMode==1)
	{
		//レイヤードウィンドウに描画
		if(hwndLayeredWindow==NULL)
		{
			HDC hdc;
			//dc作成
			hdc = GetDC(NULL);
			hdcMouseGestureTrail = CreateCompatibleDC(hdc);
			ReleaseDC(NULL, hdc);
			//window作成
			hwndLayeredWindow = CreateWindowEx(
				WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,
				TEXT("OpenMauSujiRLayeredWindow"),
				TEXT(""),
				WS_POPUP,
				0, 0, 0, 0,
				NULL, NULL, NULL, NULL);
		}
	}
	else
	{
		//画面に描画
		if(hwndLayeredWindow)
		{
			//window破棄
			DestroyWindow(hwndLayeredWindow);
			hwndLayeredWindow = NULL;
			//dc破棄
			DeleteDC(hdcMouseGestureTrail);
			hdcMouseGestureTrail = NULL;
		}
	}
}

void SetMouseGestureTrailModeAuto()
{
	SetMouseGestureTrailMode(1);	//Windows 8以降は、レイヤードウィンドウをいつでも使える
}

void MouseGestureTrailAddPos(POINT pt)
{
	GestureTrail.push_back(pt);
}

void MouseGestureTrailStart()
{
	if(hwndLayeredWindow)
	{
		//ビットマップ作成
		HMONITOR hMonitor;
		RECT rect;
		BITMAPINFO bmi;
		HBITMAP hBitmap;

		hMonitor = MonitorFromPoint(StartPos, MONITOR_DEFAULTTONULL);
		if(hMonitor)
		{
			MONITORINFO mi;
			mi.cbSize = sizeof(MONITORINFO);
			GetMonitorInfo(hMonitor, &mi);
			rect = mi.rcMonitor;
		}
		else
		{
			SetRect(&rect, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
		}

		ZeroMemory(&bmi, sizeof(BITMAPINFO));
		bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bmi.bmiHeader.biWidth = rect.right-rect.left;
		bmi.bmiHeader.biHeight = rect.bottom-rect.top;
		bmi.bmiHeader.biPlanes = 1;
		bmi.bmiHeader.biBitCount = 32;
		bmi.bmiHeader.biCompression = BI_RGB;

		if(hBitmapOldGestureTrail==NULL)
		{
			hBitmap = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, NULL, NULL, NULL);
			hBitmapOldGestureTrail = (HBITMAP)SelectObject(hdcMouseGestureTrail, hBitmap);
		}

		SetWindowPos(hwndLayeredWindow, HWND_TOPMOST, rect.left, rect.top, rect.right-rect.left, rect.bottom-rect.top, SWP_NOACTIVATE|SWP_SHOWWINDOW);
	}
}

void MouseGestureTrailEnd()
{
	if(hwndLayeredWindow)
	{
		HBITMAP hBitmap;

		if(hBitmapOldGestureTrail==NULL)	//軌跡を表示していない
		{
			GestureTrail.clear();
			return;
		}

		ShowWindow(hwndLayeredWindow, SW_HIDE);

		Gdiplus::Graphics graphics(hdcMouseGestureTrail);
		graphics.Clear(Gdiplus::Color(0, 0, 0, 0));

		HDC hdcDst = GetDC(NULL);
		BITMAP bm;
		GetObject(GetCurrentObject(hdcMouseGestureTrail, OBJ_BITMAP), sizeof(BITMAP), &bm);
		SIZE size = {bm.bmWidth, bm.bmHeight};
		POINT ptSrc = {0, 0};
		BLENDFUNCTION blend = {AC_SRC_OVER, 0, 0xff, AC_SRC_ALPHA};
		UpdateLayeredWindow(
			hwndLayeredWindow, hdcDst, NULL, &size, hdcMouseGestureTrail, &ptSrc, 0, &blend, ULW_ALPHA);
		ReleaseDC(NULL, hdcDst);

		//ビットマップ破棄
		hBitmap = (HBITMAP)SelectObject(hdcMouseGestureTrail, hBitmapOldGestureTrail);
		DeleteObject(hBitmap);
		hBitmapOldGestureTrail = NULL;
	}
	else
	{
		if(GestureTrail.size()>1)
			InvalidateRect(NULL, NULL, 0);
	}

	GestureTrail.clear();
}

void InitMouseGestureTrail(HINSTANCE hInstance)
{
	WNDCLASSEX wc;

	wc.cbSize        = sizeof(WNDCLASSEX);
	wc.style         = 0;
	wc.lpfnWndProc   = DefWindowProc;
	wc.cbClsExtra    = 0;
	wc.cbWndExtra    = 0;
	wc.hInstance     = hInstance;
	wc.hIcon         = NULL;
	wc.hCursor       = NULL;
	wc.hbrBackground = NULL;
	wc.lpszMenuName  = NULL;
	wc.lpszClassName = TEXT("OpenMauSujiRLayeredWindow");
	wc.hIconSm       = NULL;
	RegisterClassEx(&wc);
}

void TermMouseGestureTrail(HINSTANCE hInstance)
{
	UnregisterClass(TEXT("OpenMauSujiRLayeredWindow"), hInstance);
}

void SortAction()
{
	int i, j, k;
	DWORD valueL, valueR;

	for(i=0;i<(int)Action.size()-1;i++)
	{
		for(j=i+1;j<(int)Action.size();j++)
		{
			valueL = (Action[i].TargetNumber * 0x100 * (MAX_TARGET_DATA + 1)) + (Action[i].Button * 0x100) + Action[i].Modifier;
			valueR = (Action[j].TargetNumber * 0x100 * (MAX_TARGET_DATA + 1)) + (Action[j].Button * 0x100) + Action[j].Modifier;

			if(valueL > valueR)
			{
				std::swap(Action[i], Action[j]);
			}
			else if(valueL == valueR)
			{
				k = 0;
				while(k < MAX_GESTURE_LEVEL && Action[i].Move[k] == Action[j].Move[k])
					k ++;
				if(k < MAX_GESTURE_LEVEL)
				{
					if(Action[i].Move[k] > Action[j].Move[k])
					{
						std::swap(Action[i], Action[j]);
					}
				}
			}
		}
	}
}

//exeのフォルダを基準に、相対パスを絶対パスに変換する。長すぎるときはFALSEを返し、Pathを変えない
//Pathの大きさはMAX_PATH以上であること
static BOOL MakeAbsolutePath(LPTSTR Path)
{
	TCHAR szDir[MAX_PATH], szPath[MAX_PATH], szResult[MAX_PATH];

	GetModuleFileName(NULL, szDir, MAX_PATH);
	PathCchRemoveFileSpec(szDir, ARRAYSIZE(szDir));
	if(FAILED(StringCchPrintf(szPath, MAX_PATH, TEXT("%s\\%s"), szDir, Path)) || FAILED(PathCchCanonicalize(szResult, MAX_PATH, szPath)))
		return FALSE;
	StringCchCopy(Path, MAX_PATH, szResult);
	return TRUE;
}

int MinTargetNumber();

//設定ファイルのターゲットの番号が正しくないか、他と同じとき、空いている番号に変える
//同じ番号があると、保存するたびにアクションが増える
int ValidTargetNumber(int Number)
{
	if(Number < 1 || Number > MAX_TARGET_DATA)
		return MinTargetNumber();
	for(int i=0; i<(int)Target.size(); i++)
	{
		if(Target[i].Number == Number)
			return MinTargetNumber();
	}
	return Number;
}

int MinTargetNumber()
{
	int i;
	BOOL Number[MAX_TARGET_DATA] = {FALSE};
	int FoundNumber = MAX_TARGET_DATA;

	for(i=0; i<(int)Target.size(); i++)
	{
		//設定ファイルの値なので、範囲外のことがある
		if(Target[i].Number >= 0 && Target[i].Number < MAX_TARGET_DATA)
			Number[Target[i].Number] = TRUE;
	}

	for(i=MAX_TARGET_DATA-1; i>=1; i--)
		if(Number[i] == FALSE)
			FoundNumber = i;

	return FoundNumber;
}

void get_keyname(const LONG SendKey, LPTSTR lpszKeyName, int nSize)
{
	TCHAR szKeyName[1024] = TEXT("");
	UINT modifiers = ((HIBYTE(SendKey) & HOTKEYF_SHIFT) ? MOD_SHIFT : 0) |
		((HIBYTE(SendKey) & HOTKEYF_CONTROL) ? MOD_CONTROL : 0) |
		((HIBYTE(SendKey) & HOTKEYF_ALT) ? MOD_ALT : 0) |
		((HIBYTE(SendKey) & HOTKEYF_WIN) ? MOD_WIN : 0);
	UINT virtkey = LOBYTE(SendKey);
	UINT scan_code;
	int ext_flag = 0;

	if(modifiers & MOD_CONTROL)
		AppendText(szKeyName, TEXT("Ctrl + "));
	if(modifiers & MOD_SHIFT)
		AppendText(szKeyName, TEXT("Shift + "));
	if(modifiers & MOD_ALT)
		AppendText(szKeyName, TEXT("Alt + "));
	if(modifiers & MOD_WIN)
		AppendText(szKeyName, TEXT("Win + "));

	switch(virtkey)
	{
	case VK_LBUTTON:
		AppendText(szKeyName, TEXT("Left mouse button"));
		break;
	case VK_RBUTTON:
		AppendText(szKeyName, TEXT("Right mouse button"));
		break;
	case VK_MBUTTON:
		AppendText(szKeyName, TEXT("Middle mouse button"));
		break;
	case VK_XBUTTON1:
		AppendText(szKeyName, TEXT("X1 mouse button"));
		break;
	case VK_XBUTTON2:
		AppendText(szKeyName, TEXT("X2 mouse button"));
		break;
	case VK_PAUSE:
		AppendText(szKeyName, TEXT("Pause"));
		break;
	case VK_CAPITAL:
		AppendText(szKeyName, TEXT("Caps Lock"));
		break;
	case VK_KANJI:
		AppendText(szKeyName, TEXT("IME On/Off"));
		break;
	case VK_SNAPSHOT:
		AppendText(szKeyName, TEXT("Print Screen"));
		break;
	case VK_LWIN:
		AppendText(szKeyName, TEXT("Win"));
		break;
	case VK_SEPARATOR:
		AppendText(szKeyName, TEXT("Num Enter"));
		break;
	case 0x5F:
		AppendText(szKeyName, TEXT("Computer Sleep"));
		break;
	case VK_DECIMAL:
		AppendText(szKeyName, TEXT("Num ."));
		break;
	case 0xA6:
		AppendText(szKeyName, TEXT("Browser Back"));
		break;
	case 0xA7:
		AppendText(szKeyName, TEXT("Browser Forward"));
		break;
	case 0xA8:
		AppendText(szKeyName, TEXT("Browser Refresh"));
		break;
	case 0xA9:
		AppendText(szKeyName, TEXT("Browser Stop"));
		break;
	case 0xAA:
		AppendText(szKeyName, TEXT("Browser Search"));
		break;
	case 0xAB:
		AppendText(szKeyName, TEXT("Browser Favorites"));
		break;
	case 0xAC:
		AppendText(szKeyName, TEXT("Browser Start and Home"));
		break;
	case 0xAD:
		AppendText(szKeyName, TEXT("Volume Mute"));
		break;
	case 0xAE:
		AppendText(szKeyName, TEXT("Volume Down"));
		break;
	case 0xAF:
		AppendText(szKeyName, TEXT("Volume Up"));
		break;
	case 0xB0:
		AppendText(szKeyName, TEXT("Next Track"));
		break;
	case 0xB1:
		AppendText(szKeyName, TEXT("Previous Track"));
		break;
	case 0xB2:
		AppendText(szKeyName, TEXT("Stop Media"));
		break;
	case 0xB3:
		AppendText(szKeyName, TEXT("Play/Pause Media"));
		break;
	case 0xB4:
		AppendText(szKeyName, TEXT("Start Mail"));
		break;
	case 0xB5:
		AppendText(szKeyName, TEXT("Select Media"));
		break;
	case 0xB6:
		AppendText(szKeyName, TEXT("Start Application 1"));
		break;
	case 0xB7:
		AppendText(szKeyName, TEXT("Start Application 2"));
		break;
	default:
		scan_code = MapVirtualKey(virtkey, 0);
		if(virtkey == VK_CANCEL ||
			virtkey == VK_DIVIDE ||
			virtkey == VK_APPS ||
			virtkey == VK_PRIOR ||
			virtkey == VK_NEXT ||
			virtkey == VK_END ||
			virtkey == VK_HOME ||
			virtkey == VK_LEFT ||
			virtkey == VK_UP ||
			virtkey == VK_RIGHT ||
			virtkey == VK_DOWN ||
			virtkey == VK_INSERT ||
			virtkey == VK_DELETE ||
			virtkey == VK_NUMLOCK) ext_flag = 1 << 24;
		GetKeyNameText((scan_code << 16) | ext_flag, szKeyName + lstrlen(szKeyName), 1024-lstrlen(szKeyName));
		break;
	}
	StringCchCopy(lpszKeyName, nSize, szKeyName);
}

void get_modifiername(const BYTE Modifier, LPTSTR lpszModifierName, int nSize)
{
	TCHAR szModifierName[1024] = TEXT("");
	if(Modifier & MODIFIER_CONTROL)
		AppendText(szModifierName, TEXT("Ctrl + "));
	if(Modifier & MODIFIER_SHIFT)
		AppendText(szModifierName, TEXT("Shift + "));
	if(Modifier & MODIFIER_ALT)
		AppendText(szModifierName, TEXT("Alt + "));
	if(Modifier & MODIFIER_WIN)
		AppendText(szModifierName, TEXT("Win + "));
	StringCchCopy(lpszModifierName, nSize, szModifierName);
}

//ヘルプ(help.html)を、いつも使うブラウザーで開く
void OpenHelp()
{
	TCHAR HelpName[MAX_PATH];
	TCHAR ExePath[MAX_PATH];

	GetModuleFileName(NULL, ExePath, MAX_PATH);
	PathCchRemoveFileSpec(ExePath, ARRAYSIZE(ExePath));
	FormatText(HelpName, TEXT("%s\\help.html"), ExePath);
	if(!PathFileExists(HelpName))
		ShowMessage(hDlgOption, TEXT("ヘルプのファイル(help.html)が見つかりません。\nOpenMauSujiR.exe と同じフォルダに置いてください。"), TEXT("OpenMauSujiR"), MB_OK|MB_ICONWARNING);
	else if(!ShellExecuteUnelevated(HelpName, NULL, ExePath))
		ShowMessage(hDlgOption, TEXT("ヘルプを開けませんでした。"), TEXT("OpenMauSujiR"), MB_OK|MB_ICONWARNING);
}

INT_PTR CALLBACK DialogProcVersion(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch(msg)
	{
	case WM_INITDIALOG:
		SetDlgItemText(hDlg, IDC_EDIT_OPENMAUSUJI_VERSION, OPENMAUSUJI_VERSION);
		break;
	case WM_COMMAND:
		switch(LOWORD(wParam))
		{
		case IDOK:
			EndDialog(hDlg, TRUE);
		case IDCANCEL:
			EndDialog(hDlg, FALSE);
			break;
		}
		break;
	}
	return FALSE;
}

void ShowVersionInfo(HWND hwnd)
{
	static BOOL bOpenDialog = FALSE;

	if(!bOpenDialog)
	{
		bOpenDialog = TRUE;
		DarkDialogScope Scope;
		DialogBox(hInstance, MAKEINTRESOURCE(IDD_DIALOG_VERSION), hwnd, DialogProcVersion);
		bOpenDialog = FALSE;
	}
}

LPTSTR IntToStr(int value, LPTSTR buffer, int size)
{
	TCHAR szBuffer[1024];
	FormatText(szBuffer, TEXT("%d"), value);
	StringCchCopy(buffer, size, szBuffer);
	return buffer;
}

void WriteXmlTarget(IXmlWriter* pWriter, TARGETITEM* target)
{
	WCHAR szText[1024];
	int i, j;

	pWriter->WriteStartElement(NULL, L"Target", NULL);
	if(!lstrcmpi(target->ClassName, TEXT("Default")))
	{
		pWriter->WriteAttributeString(NULL, L"ClassName", NULL, L"Default");
	}
	else
	{
		pWriter->WriteAttributeString(NULL, L"Number", NULL, IntToStr(target->Number, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"Succession", NULL, IntToStr(target->DefaultThru, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"HookType", NULL, IntToStr(target->HookType, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"FreeScroll", NULL, IntToStr(target->FreeScroll, szText, 1024));
		if(target->FileName[0])
			pWriter->WriteAttributeString(NULL, L"FileName", NULL, target->FileName);
		if(target->WindowTitle[0])
			pWriter->WriteAttributeString(NULL, L"WindowTitle", NULL, target->WindowTitle);
		if(target->ClassName[0])
			pWriter->WriteAttributeString(NULL, L"ClassName", NULL, target->ClassName);
		if(target->ControlID[0])
			pWriter->WriteAttributeString(NULL, L"ControlID", NULL, target->ControlID);
		if(target->Comment[0])
			pWriter->WriteAttributeString(NULL, L"Comment", NULL, target->Comment);
	}
	for(i=0;i<(int)target->action.size();i++)
	{
		pWriter->WriteStartElement(NULL, L"Action", NULL);
		if(LeftyMode && (target->action[i].Button == BUTTON_L || target->action[i].Button == BUTTON_R))
			pWriter->WriteAttributeString(NULL, L"Gesture", NULL, IntToStr(BUTTON_L + BUTTON_R - target->action[i].Button, szText, 1024));
		else
			pWriter->WriteAttributeString(NULL, L"Gesture", NULL, IntToStr(target->action[i].Button, szText, 1024));
		if(!(target->action[i].Modifier & MODIFIER_DISABLE))
			pWriter->WriteAttributeString(NULL, L"Modifier", NULL, IntToStr(target->action[i].Modifier, szText, 1024));
		if(LeftyMode && target->action[i].Move[0] > 0 && (target->action[i].Move[0] == BUTTON_L || target->action[i].Move[0] == BUTTON_R))
			pWriter->WriteAttributeString(NULL, L"Gesture_0", NULL, IntToStr(BUTTON_L + BUTTON_R - target->action[i].Move[0], szText, 1024));
		else
			pWriter->WriteAttributeString(NULL, L"Gesture_0", NULL, IntToStr(target->action[i].Move[0], szText, 1024));
		j = 1;
		while(j < MAX_GESTURE_LEVEL && target->action[i].Move[j] > 0)
		{
			WCHAR szKey[1024];
			FormatText(szKey, L"Gesture_%d", j);
			pWriter->WriteAttributeString(NULL, szKey, NULL, IntToStr(target->action[i].Move[j], szText, 1024));
			j++;
		}
		if(target->action[i].Comment[0])
			pWriter->WriteAttributeString(NULL, L"Comment", NULL, target->action[i].Comment);
		for(j=0;j<(int)target->action[i].command.size();j++)
		{
			pWriter->WriteStartElement(NULL, L"Command", NULL);
			pWriter->WriteAttributeString(NULL, L"Case", NULL, IntToStr(target->action[i].command[j].Case, szText, 1024));
			pWriter->WriteAttributeString(NULL, L"CommandTarget", NULL, IntToStr(target->action[i].command[j].CommandTarget, szText, 1024));
			switch(target->action[i].command[j].Case)
			{ 
			case 1:
				pWriter->WriteAttributeString(NULL, L"Wait", NULL, IntToStr(target->action[i].command[j].Wait, szText, 1024));
				pWriter->WriteAttributeString(NULL, L"path", NULL, target->action[i].command[j].CommandExt.path);
				pWriter->WriteAttributeString(NULL, L"value1", NULL, IntToStr(target->action[i].command[j].CommandExt.Key[0], szText, 1024));
				pWriter->WriteAttributeString(NULL, L"value2", NULL, IntToStr(target->action[i].command[j].CommandExt.Key[1], szText, 1024));
				pWriter->WriteAttributeString(NULL, L"value3", NULL, IntToStr(target->action[i].command[j].CommandExt.Key[2], szText, 1024));
				pWriter->WriteAttributeString(NULL, L"value4", NULL, IntToStr(target->action[i].command[j].CommandExt.Key[3], szText, 1024));
				pWriter->WriteAttributeString(NULL, L"text1", NULL, target->action[i].command[j].CommandExt.Text[0]);
				pWriter->WriteAttributeString(NULL, L"text2", NULL, target->action[i].command[j].CommandExt.Text[1]);
				pWriter->WriteAttributeString(NULL, L"text3", NULL, target->action[i].command[j].CommandExt.Text[2]);
				pWriter->WriteAttributeString(NULL, L"text4", NULL, target->action[i].command[j].CommandExt.Text[3]);
				break;
			case 10:case 11:case 12:case 20:case 40:case 41:
			case 42:case 43:case 55:case 58:case 59:case 50:case 60:case 65:
				pWriter->WriteAttributeString(NULL, L"Wait", NULL, IntToStr(target->action[i].command[j].Wait, szText, 1024));
				pWriter->WriteAttributeString(NULL, L"Key", NULL, IntToStr(target->action[i].command[j].Key, szText, 1024));
				break;
			case 25:case 30:case 35:
				pWriter->WriteAttributeString(NULL, L"Wait", NULL, IntToStr(target->action[i].command[j].Wait, szText, 1024));
				if(target->action[i].command[j].CommandExt.Text[0][0])
					pWriter->WriteAttributeString(NULL, L"MainText", NULL, target->action[i].command[j].CommandExt.Text[0]);
				if(target->action[i].command[j].CommandExt.Text[1][0])
					pWriter->WriteAttributeString(NULL, L"SubText", NULL, target->action[i].command[j].CommandExt.Text[1]);
				break;
			case 70:case 71:
				pWriter->WriteAttributeString(NULL, L"Wait", NULL, IntToStr(target->action[i].command[j].Wait, szText, 1024));
				pWriter->WriteAttributeString(NULL, L"Message", NULL, target->action[i].command[j].CommandExt.Text[0]);
				pWriter->WriteAttributeString(NULL, L"MessageType", NULL, IntToStr(target->action[i].command[j].CommandExt.Key[0], szText, 1024));
				pWriter->WriteAttributeString(NULL, L"wParam", NULL, target->action[i].command[j].CommandExt.Text[1]);
				pWriter->WriteAttributeString(NULL, L"wParamType", NULL, IntToStr(target->action[i].command[j].CommandExt.Key[1], szText, 1024));
				pWriter->WriteAttributeString(NULL, L"lParam", NULL, target->action[i].command[j].CommandExt.Text[2]);
				pWriter->WriteAttributeString(NULL, L"lParamType", NULL, IntToStr(target->action[i].command[j].CommandExt.Key[2], szText, 1024));
				break;
			case 99:case 95:case 96:
				break;
			default:
				break;
			}
			pWriter->WriteFullEndElement();	//Commmand
		}
		pWriter->WriteFullEndElement();	//Action
	}
	pWriter->WriteFullEndElement();	//Target
}
//XMLに書けない文字を「?」に置き換える。書き込みの途中で失敗し、残りの設定が失われるのを防ぐ
static void CleanXmlText(LPWSTR p)
{
	for(; *p; p++)
	{
		if(IS_HIGH_SURROGATE(p[0]) && IS_LOW_SURROGATE(p[1]))
			p++;
		else if((*p < 0x20 && *p != '\t' && *p != '\r' && *p != '\n') || (*p >= 0xD800 && *p <= 0xDFFF) || *p >= 0xFFFE)
			*p = '?';
	}
}
static void CleanConfigText(CONFIG* config)
{
	size_t i, j, k;
	int n;

	CleanXmlText(config->GestureCursor);
	CleanXmlText(config->WaitCursor);
	CleanXmlText(config->NaviTitle);
	CleanXmlText(config->NaviFont.lfFaceName);
	for(n=0;n<ARRAYSIZE(config->Character);n++)
		CleanXmlText(config->Character[n]);
	for(i=0;i<config->target.size();i++)
	{
		TARGETITEM& t = config->target[i];

		CleanXmlText(t.FileName);
		CleanXmlText(t.ClassName);
		CleanXmlText(t.ControlID);
		CleanXmlText(t.Comment);
		CleanXmlText(t.WindowTitle);
		for(j=0;j<t.action.size();j++)
		{
			CleanXmlText(t.action[j].Comment);
			for(k=0;k<t.action[j].command.size();k++)
			{
				COMMANDEXTINFO& c = t.action[j].command[k].CommandExt;

				switch(t.action[j].command[k].Case)	//文字列を使わないコマンドでは、初期化されていない
				{
				case 1:
					CleanXmlText(c.path);
					CleanXmlText(c.Text[3]);
				case 70:case 71:
					CleanXmlText(c.Text[2]);
				case 25:case 30:case 35:
					CleanXmlText(c.Text[1]);
					CleanXmlText(c.Text[0]);
				}
			}
		}
	}
}
//CONFIGからXMLを作成
// flags      :0   :すべての設定を出力
//            :1   :すべてのターゲットを出力
//            :2   :指定したひとつのターゲットを出力
// Locate     :    :flagsが2のとき出力するターゲットインデックス
HRESULT ConfigWriteXml(CONFIG* config, IXmlWriter* pWriter, DWORD flags, int Locate)
{
	CleanConfigText(config);
	if(flags==1)
	{
		int i;
		pWriter->WriteStartElement(NULL, L"Config", NULL);
		pWriter->WriteStartElement(NULL, L"Targets", NULL);
		for(i=0;i<(int)config->target.size();i++)
			WriteXmlTarget(pWriter, &config->target[i]);
		pWriter->WriteFullEndElement();	//Targets
		pWriter->WriteFullEndElement();	//Config
	}
	else if(flags==2)
	{
		pWriter->WriteStartElement(NULL, L"Config", NULL);
		pWriter->WriteStartElement(NULL, L"Targets", NULL);
		if(Locate<(int)config->target.size())
			WriteXmlTarget(pWriter, &config->target[Locate]);
		pWriter->WriteFullEndElement();	//Targets
		pWriter->WriteFullEndElement();	//Config
	}
	else
	{
		TCHAR szText[1024];
		int i;
		pWriter->WriteStartElement(NULL, L"Config", NULL);
		pWriter->WriteStartElement(NULL, L"Main", NULL);
		pWriter->WriteAttributeString(NULL, L"IniVersion", NULL, IntToStr(INI_VERSION, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"TaskTrayIcon", NULL, IntToStr(config->ShowTaskTray, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"GestureDirection", NULL, IntToStr(config->GestureDirection, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"TimeOutType", NULL, IntToStr(config->TimeOutType, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"DefaultHookType", NULL, IntToStr(config->DefaultHookType, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"Priority", NULL, IntToStr(config->Priority, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"ClickWait", NULL, IntToStr(config->ClickWait, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"WheelRedirect", NULL, IntToStr(config->WheelRedirect, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"WheelActive", NULL, IntToStr(config->WheelActive, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"IgnoreScroll", NULL, IntToStr(config->IgnoreScroll, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"ClassicMenu", NULL, IntToStr(config->ClassicMenu, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"RunElevated", NULL, IntToStr(config->RunElevated, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"KuruKuru", NULL, IntToStr(config->KuruKuruFlag, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"FreeScroll", NULL, IntToStr(config->DefaultFreeScroll, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"ScrollSensitivity", NULL, IntToStr(config->ScrollSensitivity, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"KuruKuruTimeOut", NULL, IntToStr(config->KuruKuruTimeOut, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"CircleRate", NULL, IntToStr(config->CircleRate, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"CheckInterval", NULL, IntToStr(config->CheckInterval, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"GestureSensitivity", NULL, IntToStr(config->MoveQuantity, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"GestureTimeOut", NULL, IntToStr(config->GestureTimeOut, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"GestureStartSensitivity", NULL, IntToStr(config->GestureStartQuantity, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"CornerSensitivity", NULL, IntToStr(config->CornerTime, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"CornerAreaX", NULL, IntToStr(config->CornerPosX, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"CornerAreaY", NULL, IntToStr(config->CornerPosY, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"CursorChange", NULL, IntToStr(config->CursorChange, szText, 1024));
		if(config->GestureCursor[0])
			pWriter->WriteAttributeString(NULL, L"GestureCursor", NULL, config->GestureCursor);
		if(config->WaitCursor[0])
			pWriter->WriteAttributeString(NULL, L"WaitCursor", NULL, config->WaitCursor);
		pWriter->WriteFullEndElement();	//Main
		pWriter->WriteStartElement(NULL, L"Navi", NULL);
		pWriter->WriteAttributeString(NULL, L"NaviType", NULL, IntToStr(config->NaviType, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"NaviPositionX", NULL, IntToStr(config->MauSujiNavi.x, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"NaviPositionY", NULL, IntToStr(config->MauSujiNavi.y, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"NaviDeleteTime", NULL, IntToStr(config->NaviDeleteTime, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"NaviWidth", NULL, IntToStr(config->NaviWidth, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"TipLocateX", NULL, IntToStr(config->TipLocate.x, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"TipLocateY", NULL, IntToStr(config->TipLocate.y, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"NaviTitle", NULL, config->NaviTitle);
		pWriter->WriteAttributeString(NULL, L"FontHeight", NULL, IntToStr(config->NaviFont.lfHeight, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"FontWeight", NULL, IntToStr(config->NaviFont.lfWeight, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"FontItalic", NULL, IntToStr(config->NaviFont.lfItalic, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"FontCharSet", NULL, IntToStr(config->NaviFont.lfCharSet, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"MainTextColor", NULL, IntToStr(config->MainColor, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"SubTextColor", NULL, IntToStr(config->SubColor, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"BackgroundColor", NULL, IntToStr(config->BackColor, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"FrameColor", NULL, IntToStr(config->FrameColor, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"FontName", NULL, config->NaviFont.lfFaceName);
		pWriter->WriteFullEndElement();	//Navi
		pWriter->WriteStartElement(NULL, L"Character", NULL);
		pWriter->WriteAttributeString(NULL, L"Up", NULL, config->Character[0]);
		pWriter->WriteAttributeString(NULL, L"Down", NULL, config->Character[1]);
		pWriter->WriteAttributeString(NULL, L"Left", NULL, config->Character[2]);
		pWriter->WriteAttributeString(NULL, L"Right", NULL, config->Character[3]);
		pWriter->WriteAttributeString(NULL, L"UpLeft", NULL, config->Character[4]);
		pWriter->WriteAttributeString(NULL, L"UpRight", NULL, config->Character[5]);
		pWriter->WriteAttributeString(NULL, L"DownLeft", NULL, config->Character[6]);
		pWriter->WriteAttributeString(NULL, L"DownRight", NULL, config->Character[7]);
		pWriter->WriteAttributeString(NULL, L"CornerTopLeft", NULL, config->Character[8]);
		pWriter->WriteAttributeString(NULL, L"CornerTopRight", NULL, config->Character[9]);
		pWriter->WriteAttributeString(NULL, L"CornerBottomLeft", NULL, config->Character[10]);
		pWriter->WriteAttributeString(NULL, L"CornerBottomRight", NULL, config->Character[11]);
		pWriter->WriteFullEndElement();	//Character
		pWriter->WriteStartElement(NULL, L"MouseGestureTrail", NULL);
		pWriter->WriteAttributeString(NULL, L"Enable", NULL, IntToStr(config->MouseGestureTrail, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"Width", NULL, IntToStr(config->MouseGestureTrailWidth, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"Color", NULL, IntToStr(config->MouseGestureTrailColor, szText, 1024));
		pWriter->WriteAttributeString(NULL, L"DrawMode", NULL, IntToStr(config->MouseGestureTrailDrawMode, szText, 1024));
		pWriter->WriteFullEndElement();	//MouseGestureTrail
		pWriter->WriteStartElement(NULL, L"Targets", NULL);
		for(i=0;i<(int)config->target.size();i++)
			WriteXmlTarget(pWriter, &config->target[i]);
		pWriter->WriteFullEndElement();	//Targets
		pWriter->WriteFullEndElement();	//Config
	}

	return pWriter->Flush();	//途中で失敗していれば、ここでも失敗する
}
//CONFIGからXML文字列を作成、戻り値をHeapFreeする
// outputflags:0x01:BOMあり
//            :0x02:XML宣言あり
// flags      :0   :すべての設定を出力
//            :1   :すべてのターゲットを出力
//            :2   :指定したひとつのターゲットを出力
// Locate     :    :flagsが2のとき出力するターゲットインデックス
void ConfigWriteXmlString(CONFIG* config, LPWSTR *xml, DWORD outputflags, DWORD flags, int Locate)
{
	HGLOBAL hXml;
	_com_ptr_t<_com_IIID<IStream, &__uuidof(IStream)>> pStream;
	_com_ptr_t<_com_IIID<IXmlWriter, &__uuidof(IXmlWriter)>> pWriter;
	_com_ptr_t<_com_IIID<IXmlWriterOutput, &__uuidof(IXmlWriterOutput)>> pWriterOutput;
	LPWSTR p;

	hXml = GlobalAlloc(GMEM_MOVEABLE, 0);
	CreateStreamOnHGlobal(hXml, TRUE, &pStream);	//hXmlはpStreamが解放する

	CreateXmlWriter(__uuidof(IXmlWriter), (void**)&pWriter, NULL);
	CreateXmlWriterOutputWithEncodingName(pStream, NULL, L"utf-16", &pWriterOutput);	// エンコード指定
	pWriter->SetOutput(pWriterOutput);
	pWriter->SetProperty(XmlWriterProperty_Indent, TRUE);	// インデント有効化
	pWriter->SetProperty(XmlWriterProperty_ByteOrderMark, (outputflags&0x01)?TRUE:FALSE);	// BOM
	if(outputflags&0x02)
		pWriter->WriteStartDocument(XmlStandalone_Omit);	// <?xml version="1.0" encoding="UTF-16"?>

	ConfigWriteXml(config, pWriter, flags, Locate);
	pStream->Write(L"", sizeof(WCHAR), NULL);	//文字列の終端

	p = (LPWSTR)GlobalLock(hXml);
	*xml = (LPWSTR)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (lstrlenW(p)+1)*sizeof(WCHAR));
	StringCchCopyW(*xml, lstrlenW(p)+1, p);
	GlobalUnlock(hXml);

	p = *xml+lstrlenW(*xml);while(p>*xml){if(*p=='>'){*(p+1)='\0';break;}p--;}	//最後の改行を消す
}
//CONFIGからXMLファイルを作成
BOOL ConfigWriteXmlFile(CONFIG* config, LPTSTR path)
{
	_com_ptr_t<_com_IIID<IStream, &__uuidof(IStream)>> pStream;
	_com_ptr_t<_com_IIID<IXmlWriter, &__uuidof(IXmlWriter)>> pWriter;
	TCHAR TempPath[MAX_PATH + 4];
	HRESULT hr;

	//別のファイルに書き終えてから置き換える。途中で失敗しても、前の設定が残る
	FormatText(TempPath, TEXT("%s.tmp"), path);
	if(FAILED(SHCreateStreamOnFileEx(TempPath, STGM_CREATE|STGM_WRITE, FILE_ATTRIBUTE_NORMAL, TRUE, NULL, &pStream)))
		return FALSE;
	if(FAILED(CreateXmlWriter(__uuidof(IXmlWriter), (void**)&pWriter, NULL)))
		return FALSE;
	pWriter->SetOutput(pStream);
	pWriter->SetProperty(XmlWriterProperty_Indent, TRUE);	// インデント有効化
	pWriter->SetProperty(XmlWriterProperty_ByteOrderMark, TRUE);	// BOM
	pWriter->WriteStartDocument(XmlStandalone_Omit);	// <?xml version="1.0" encoding="UTF-8"?>

	hr = ConfigWriteXml(config, pWriter, 0, 0);
	pWriter = NULL;
	if(SUCCEEDED(hr))
		hr = pStream->Commit(STGC_DEFAULT);
	pStream = NULL;	//ファイルを閉じる
	if(FAILED(hr) || !MoveFileEx(TempPath, path, MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
	{
		DeleteFile(TempPath);
		return FALSE;
	}
	return TRUE;
}
//XMLからCONFIGを作成
void ConfigReadXml(IXmlReader* pReader, CONFIG* config, UINT* pIniVersion)
{
	XmlNodeType nodeType;
	LPCWSTR pwszLocalName;
	UINT nDepth;
	//ファイルの件数は信用せず、使う分だけを読む。読み飛ばした要素の中身は、前の要素に足さない
	int ActionCount = 0;
	BOOL SkipTarget = FALSE, SkipAction = FALSE;
	std::vector<std::wstring> LocalName;
	int i;
	std::wstring path;
	LPCWSTR pwszAttributeName;
	LPCWSTR pwszAttributeValue;

	config->ShowTaskTray = TRUE;
	config->GestureDirection = 4;
	config->TimeOutType = FALSE;
	config->DefaultHookType = 1;
	config->Priority = 0x0020;
	config->ClickWait = 50;
	config->WheelRedirect = FALSE;
	config->WheelActive = FALSE;
	config->IgnoreScroll = FALSE;
	config->ClassicMenu = FALSE;
	config->RunElevated = TRUE;
	config->KuruKuruFlag = FALSE;
	config->DefaultFreeScroll = FALSE;
	config->ScrollSensitivity = 30;
	config->KuruKuruTimeOut = 200;
	config->CircleRate = 60;
	config->CheckInterval = 50;
	config->MoveQuantity = 50;
	config->GestureTimeOut = 500;
	config->GestureStartQuantity = 30;
	config->CornerTime = 500;
	config->CornerPosX = 70;
	config->CornerPosY = 70;
	config->CursorChange = TRUE;
	CopyText(config->GestureCursor, TEXT(""));
	CopyText(config->WaitCursor, TEXT(""));

	config->NaviType = NaviTypeFloat;
	config->MauSujiNavi.x = 0;
	config->MauSujiNavi.y = 0;
	config->NaviDeleteTime = 1000;
	config->NaviWidth = 0;
	config->TipLocate.x = 0;
	config->TipLocate.y = 20;
	CopyText(config->NaviTitle, TEXT("マウ筋R"));
	ZeroMemory(&config->NaviFont, sizeof(LOGFONT));
	config->NaviFont.lfHeight = 12;
	config->NaviFont.lfWeight = 0;
	config->NaviFont.lfItalic = 0;
	config->NaviFont.lfCharSet = 128;
	config->MainColor = 0;
	config->SubColor = 8421504;
	config->BackColor = 12582911;
	config->FrameColor = 0;
	CopyText(config->NaviFont.lfFaceName, TEXT("MS UI Gothic"));

	CopyText(config->Character[0], TEXT("↑"));
	CopyText(config->Character[1], TEXT("↓"));
	CopyText(config->Character[2], TEXT("←"));
	CopyText(config->Character[3], TEXT("→"));
	CopyText(config->Character[4], TEXT("\x2196"));
	CopyText(config->Character[5], TEXT("\x2197"));
	CopyText(config->Character[6], TEXT("\x2199"));
	CopyText(config->Character[7], TEXT("\x2198"));
	CopyText(config->Character[8], TEXT("↑←"));
	CopyText(config->Character[9], TEXT("↑→"));
	CopyText(config->Character[10], TEXT("↓←"));
	CopyText(config->Character[11], TEXT("↓→"));

	config->MouseGestureTrail = TRUE;
	config->MouseGestureTrailWidth = 3;
	config->MouseGestureTrailColor = RGB(255, 0, 0);
	config->MouseGestureTrailDrawMode = 0;

	if(pReader==NULL)
		return;

	while(S_OK == pReader->Read(&nodeType))
	{
		switch(nodeType)
		{
		case XmlNodeType_Element:
			pReader->GetLocalName(&pwszLocalName, NULL);
			pReader->GetDepth(&nDepth);

			//XPath風のpath
			while(nDepth!=LocalName.size())
				LocalName.pop_back();
			LocalName.push_back(pwszLocalName);
			path = L"";
			for(i=0;i<(int)LocalName.size();i++)
			{
				path += L"/";
				path += LocalName[i].c_str();
			}

			//attribute
			if(!lstrcmpiW(path.c_str(), L"/Config"))
			{
			}
			if(!lstrcmpiW(path.c_str(), L"/Config/Main") &&
				S_OK == pReader->MoveToFirstAttribute())
			{
				do{
					if(S_OK == pReader->GetLocalName(&pwszAttributeName, NULL) &&
						S_OK == pReader->GetValue(&pwszAttributeValue, NULL))
					{
						if(!lstrcmpiW(pwszAttributeName, L"IniVersion") && pIniVersion)
							*pIniVersion = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"TaskTrayIcon"))
							config->ShowTaskTray = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"GestureDirection"))
							config->GestureDirection = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"TimeOutType"))
							config->TimeOutType = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"DefaultHookType"))
							config->DefaultHookType = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"Priority"))
							config->Priority = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"ClickWait"))
							config->ClickWait = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"WheelRedirect"))
							config->WheelRedirect = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"WheelActive"))
							config->WheelActive = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"IgnoreScroll"))
							config->IgnoreScroll = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"ClassicMenu"))
							config->ClassicMenu = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"RunElevated"))
							config->RunElevated = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"KuruKuru"))
							config->KuruKuruFlag = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"FreeScroll"))
							config->DefaultFreeScroll = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"ScrollSensitivity"))
							config->ScrollSensitivity = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"KuruKuruTimeOut"))
							config->KuruKuruTimeOut = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"CircleRate"))
							config->CircleRate = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"CheckInterval"))
							config->CheckInterval = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"GestureSensitivity"))
							config->MoveQuantity = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"GestureTimeOut"))
							config->GestureTimeOut = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"GestureStartSensitivity"))
							config->GestureStartQuantity = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"CornerSensitivity"))
							config->CornerTime = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"CornerAreaX"))
							config->CornerPosX = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"CornerAreaY"))
							config->CornerPosY = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"CursorChange"))
							config->CursorChange = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"GestureCursor"))
							CopyTextN(config->GestureCursor, pwszAttributeValue, _MAX_PATH);
						if(!lstrcmpiW(pwszAttributeName, L"WaitCursor"))
							CopyTextN(config->WaitCursor, pwszAttributeValue, _MAX_PATH);
					}
				}while(S_OK == pReader->MoveToNextAttribute());
			}
			if(!lstrcmpiW(path.c_str(), L"/Config/Navi") &&
				S_OK == pReader->MoveToFirstAttribute())
			{
				do{
					if(S_OK == pReader->GetLocalName(&pwszAttributeName, NULL) &&
						S_OK == pReader->GetValue(&pwszAttributeValue, NULL))
					{
						if(!lstrcmpiW(pwszAttributeName, L"NaviType"))
							config->NaviType = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"NaviPositionX"))
							config->MauSujiNavi.x = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"NaviPositionY"))
							config->MauSujiNavi.y = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"NaviDeleteTime"))
							config->NaviDeleteTime = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"NaviWidth"))
							config->NaviWidth = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"TipLocateX"))
							config->TipLocate.x = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"TipLocateY"))
							config->TipLocate.y = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"NaviTitle"))
							CopyTextN(config->NaviTitle, pwszAttributeValue, _MAX_PATH);
						if(!lstrcmpiW(pwszAttributeName, L"FontHeight"))
							config->NaviFont.lfHeight = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"FontWeight"))
							config->NaviFont.lfWeight = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"FontItalic"))
							config->NaviFont.lfItalic = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"FontCharSet"))
							config->NaviFont.lfCharSet = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"MainTextColor"))
							config->MainColor = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"SubTextColor"))
							config->SubColor = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"BackgroundColor"))
							config->BackColor = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"FrameColor"))
							config->FrameColor = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"FontName"))
							CopyTextN(config->NaviFont.lfFaceName, pwszAttributeValue, LF_FACESIZE);
					}
				}while(S_OK == pReader->MoveToNextAttribute());
			}
			if(!lstrcmpiW(path.c_str(), L"/Config/Character") &&
				S_OK == pReader->MoveToFirstAttribute())
			{
				do{
					if(S_OK == pReader->GetLocalName(&pwszAttributeName, NULL) &&
						S_OK == pReader->GetValue(&pwszAttributeValue, NULL))
					{
						if(!lstrcmpiW(pwszAttributeName, L"Up"))
							CopyTextN(config->Character[0], pwszAttributeValue, 3);
						if(!lstrcmpiW(pwszAttributeName, L"Down"))
							CopyTextN(config->Character[1], pwszAttributeValue, 3);
						if(!lstrcmpiW(pwszAttributeName, L"Left"))
							CopyTextN(config->Character[2], pwszAttributeValue, 3);
						if(!lstrcmpiW(pwszAttributeName, L"Right"))
							CopyTextN(config->Character[3], pwszAttributeValue, 3);
						if(!lstrcmpiW(pwszAttributeName, L"UpLeft"))
							CopyTextN(config->Character[4], pwszAttributeValue, 3);
						if(!lstrcmpiW(pwszAttributeName, L"UpRight"))
							CopyTextN(config->Character[5], pwszAttributeValue, 3);
						if(!lstrcmpiW(pwszAttributeName, L"DownLeft"))
							CopyTextN(config->Character[6], pwszAttributeValue, 3);
						if(!lstrcmpiW(pwszAttributeName, L"DownRight"))
							CopyTextN(config->Character[7], pwszAttributeValue, 3);
						if(!lstrcmpiW(pwszAttributeName, L"CornerTopLeft"))
							CopyTextN(config->Character[8], pwszAttributeValue, 5);
						if(!lstrcmpiW(pwszAttributeName, L"CornerTopRight"))
							CopyTextN(config->Character[9], pwszAttributeValue, 5);
						if(!lstrcmpiW(pwszAttributeName, L"CornerBottomLeft"))
							CopyTextN(config->Character[10], pwszAttributeValue, 5);
						if(!lstrcmpiW(pwszAttributeName, L"CornerBottomRight"))
							CopyTextN(config->Character[11], pwszAttributeValue, 5);
					}
				}while(S_OK == pReader->MoveToNextAttribute());
			}
			if(!lstrcmpiW(path.c_str(), L"/Config/MouseGestureTrail") &&
				S_OK == pReader->MoveToFirstAttribute())
			{
				do{
					if(S_OK == pReader->GetLocalName(&pwszAttributeName, NULL) &&
						S_OK == pReader->GetValue(&pwszAttributeValue, NULL))
					{
						if(!lstrcmpiW(pwszAttributeName, L"Enable"))
							config->MouseGestureTrail = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"Width"))
							config->MouseGestureTrailWidth = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"Color"))
							config->MouseGestureTrailColor = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"DrawMode"))
							config->MouseGestureTrailDrawMode = StrToIntW(pwszAttributeValue);
					}
				}while(S_OK == pReader->MoveToNextAttribute());
			}
			if(!lstrcmpiW(path.c_str(), L"/Config/Targets/Target") &&
				S_OK == pReader->MoveToFirstAttribute())
			{
				TARGETITEM t = {0};

				do{
					if(S_OK == pReader->GetLocalName(&pwszAttributeName, NULL) &&
						S_OK == pReader->GetValue(&pwszAttributeValue, NULL))
					{
						if(!lstrcmpiW(pwszAttributeName, L"Number"))
							t.Number = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"Succession"))
							t.DefaultThru = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"HookType"))
							t.HookType = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"FreeScroll"))
							t.FreeScroll = StrToIntW(pwszAttributeValue);
						if(!lstrcmpiW(pwszAttributeName, L"FileName"))
							CopyTextN(t.FileName, pwszAttributeValue, _MAX_PATH);
						if(!lstrcmpiW(pwszAttributeName, L"WindowTitle"))
							CopyTextN(t.WindowTitle, pwszAttributeValue, MAX_CLASSNAME);
						if(!lstrcmpiW(pwszAttributeName, L"ClassName"))
							CopyTextN(t.ClassName, pwszAttributeValue, MAX_CLASSNAME);
						if(!lstrcmpiW(pwszAttributeName, L"ControlID"))
							CopyTextN(t.ControlID, pwszAttributeValue, 20);
						if(!lstrcmpiW(pwszAttributeName, L"Comment"))
							CopyTextN(t.Comment, pwszAttributeValue, MAX_COMMENT);
					}
				}while(S_OK == pReader->MoveToNextAttribute());

				SkipTarget = config->target.size() >= MAX_TARGET_DATA + 1 && lstrcmpi(t.ClassName, TEXT("Default")) != 0
					|| config->target.size() >= MAX_TARGET_DATA * 2;
				if(!SkipTarget)
					config->target.push_back(t);
			}
			if(!lstrcmpiW(path.c_str(), L"/Config/Targets/Target/Action") &&
				S_OK == pReader->MoveToFirstAttribute())
			{
				ACTIONITEM a = {0};
				int i, j;

				i = (int)config->target.size();
				SkipAction = SkipTarget || ActionCount >= MAX_ACTION_DATA;
				if(i>0 && !SkipAction)
				{
					ActionCount++;
					a.Modifier = MODIFIER_DISABLE;
					do{
						if(S_OK == pReader->GetLocalName(&pwszAttributeName, NULL) &&
							S_OK == pReader->GetValue(&pwszAttributeValue, NULL))
						{
							if(!lstrcmpiW(pwszAttributeName, L"Gesture"))
								a.Button = StrToIntW(pwszAttributeValue);
							if(!lstrcmpiW(pwszAttributeName, L"Modifier"))
								a.Modifier = StrToIntW(pwszAttributeValue);
							for(j=0;j<MAX_GESTURE_LEVEL;j++)
							{
								std::wstring AttributeName = L"Gesture_";
								AttributeName += '0'+j;
								if(!lstrcmpiW(pwszAttributeName, AttributeName.c_str()))
									a.Move[j] = StrToIntW(pwszAttributeValue);
							}
							if(!lstrcmpiW(pwszAttributeName, L"Comment"))
								CopyTextN(a.Comment, pwszAttributeValue, MAX_COMMENT);
						}
					}while(S_OK == pReader->MoveToNextAttribute());

					if(LeftyMode)
					{
						if(a.Button == BUTTON_L || a.Button == BUTTON_R)
							a.Button = BUTTON_L + BUTTON_R - a.Button;
						if(a.Move[0] > 0 && (a.Move[0] == BUTTON_L || a.Move[0] == BUTTON_R))
							a.Move[0] = BUTTON_L + BUTTON_R - a.Move[0];
					}
					config->target[i-1].action.push_back(a);
				}
			}
			if(!lstrcmpiW(path.c_str(), L"/Config/Targets/Target/Action/Command") &&
				S_OK == pReader->MoveToFirstAttribute())
			{
				COMMANDITEM c = {0};
				int i, ii;

				i = (int)config->target.size();
				if(i>0)
				{
					ii = (int)config->target[i-1].action.size();
					if(ii>0)
					{
						//Caseを探す
						do{
							if(S_OK == pReader->GetLocalName(&pwszAttributeName, NULL) &&
								S_OK == pReader->GetValue(&pwszAttributeValue, NULL))
							{
								if(!lstrcmpiW(pwszAttributeName, L"Case"))
									c.Case = StrToIntW(pwszAttributeValue);
							}
						}while(S_OK == pReader->MoveToNextAttribute());

						if(c.Case==1||
							c.Case==10||c.Case==11||c.Case==12||
							c.Case==20||c.Case==25||
							c.Case==30||c.Case==35||
							c.Case==40||c.Case==41||c.Case==42||c.Case==43||
							c.Case==55||c.Case==58||c.Case==59||c.Case==50||
							c.Case==60||c.Case==65||
							c.Case==70||c.Case==71||
							c.Case==99||c.Case==95||c.Case==96)//||c.Case==100||c.Case==101||c.Case==102)
						{
							//CaseがあったらCase以外を探す

							pReader->MoveToFirstAttribute();	//firstに戻す

							do{
								if(S_OK == pReader->GetLocalName(&pwszAttributeName, NULL) &&
									S_OK == pReader->GetValue(&pwszAttributeValue, NULL))
								{
									if(!lstrcmpiW(pwszAttributeName, L"CommandTarget"))
										c.CommandTarget = StrToIntW(pwszAttributeValue);
									switch(c.Case)
									{
									case 1:
										if(!lstrcmpiW(pwszAttributeName, L"Wait"))
											c.Wait = StrToIntW(pwszAttributeValue);
										if(!lstrcmpiW(pwszAttributeName, L"path"))
											CopyTextN(c.CommandExt.path, pwszAttributeValue, MAX_PATH);
										if(!lstrcmpiW(pwszAttributeName, L"value1"))
											c.CommandExt.Key[0] = StrToIntW(pwszAttributeValue);
										if(!lstrcmpiW(pwszAttributeName, L"value2"))
											c.CommandExt.Key[1] = StrToIntW(pwszAttributeValue);
										if(!lstrcmpiW(pwszAttributeName, L"value3"))
											c.CommandExt.Key[2] = StrToIntW(pwszAttributeValue);
										if(!lstrcmpiW(pwszAttributeName, L"value4"))
											c.CommandExt.Key[3] = StrToIntW(pwszAttributeValue);
										if(!lstrcmpiW(pwszAttributeName, L"text1"))
											CopyTextN(c.CommandExt.Text[0], pwszAttributeValue, MAX_PATH);
										if(!lstrcmpiW(pwszAttributeName, L"text2"))
											CopyTextN(c.CommandExt.Text[1], pwszAttributeValue, MAX_PATH);
										if(!lstrcmpiW(pwszAttributeName, L"text3"))
											CopyTextN(c.CommandExt.Text[2], pwszAttributeValue, MAX_PATH);
										if(!lstrcmpiW(pwszAttributeName, L"text4"))
											CopyTextN(c.CommandExt.Text[3], pwszAttributeValue, MAX_PATH);
										break;
									case 10:case 11:case 12:case 20:case 40:case 41:
									case 42:case 43:case 55:case 58:case 59:case 50:case 60:case 65:
										if(!lstrcmpiW(pwszAttributeName, L"Wait"))
											c.Wait = StrToIntW(pwszAttributeValue);
										if(!lstrcmpiW(pwszAttributeName, L"Key"))
											c.Key = StrToIntW(pwszAttributeValue);
										break;
									case 25:case 30:case 35:
										if(!lstrcmpiW(pwszAttributeName, L"Wait"))
											c.Wait = StrToIntW(pwszAttributeValue);
										if(!lstrcmpiW(pwszAttributeName, L"MainText"))
											CopyTextN(c.CommandExt.Text[0], pwszAttributeValue, MAX_PATH);
										if(!lstrcmpiW(pwszAttributeName, L"SubText"))
											CopyTextN(c.CommandExt.Text[1], pwszAttributeValue, MAX_PATH);
										break;
									case 70:case 71:
										if(!lstrcmpiW(pwszAttributeName, L"Wait"))
											c.Wait = StrToIntW(pwszAttributeValue);
										if(!lstrcmpiW(pwszAttributeName, L"Message"))
											CopyTextN(c.CommandExt.Text[0], pwszAttributeValue, MAX_PATH);
										if(!lstrcmpiW(pwszAttributeName, L"MessageType"))
											c.CommandExt.Key[0] = StrToIntW(pwszAttributeValue);
										if(!lstrcmpiW(pwszAttributeName, L"wParam"))
											CopyTextN(c.CommandExt.Text[1], pwszAttributeValue, MAX_PATH);
										if(!lstrcmpiW(pwszAttributeName, L"wParamType"))
											c.CommandExt.Key[1] = StrToIntW(pwszAttributeValue);
										if(!lstrcmpiW(pwszAttributeName, L"lParam"))
											CopyTextN(c.CommandExt.Text[2], pwszAttributeValue, MAX_PATH);
										if(!lstrcmpiW(pwszAttributeName, L"lParamType"))
											c.CommandExt.Key[2] = StrToIntW(pwszAttributeValue);
										break;
									case 99:case 95:case 96:
										break;
									default:
										break;
									}
								}
							}while(S_OK == pReader->MoveToNextAttribute());

							if(!SkipAction && ii > 0 && config->target[i-1].action[ii-1].command.size() < MAX_ACTION_REPEAT)
								config->target[i-1].action[ii-1].command.push_back(c);
						}
					}
				}
			}
			break;
		}
	}
}
//XML文字列からCONFIGを作成
BOOL ConfigReadXmlString(LPCWSTR xml, CONFIG* config, UINT* pIniVersion)
{
	HGLOBAL hXml;
	LPWSTR p;
	_com_ptr_t<_com_IIID<IStream, &__uuidof(IStream)>> pStream;
	_com_ptr_t<_com_IIID<IXmlReader, &__uuidof(IXmlReader)>> pReader;

	hXml = GlobalAlloc(GMEM_MOVEABLE, (lstrlenW(xml)+1)*sizeof(WCHAR));
	p = (LPWSTR)GlobalLock(hXml);
	StringCchCopyW(p, lstrlenW(xml)+1, xml);
	GlobalUnlock(hXml);
	if(FAILED(CreateStreamOnHGlobal(hXml, TRUE, &pStream)))	//成功したら、hXmlはpStreamが解放する
	{
		GlobalFree(hXml);
		pStream = NULL;
		pReader = NULL;
	}
	else
	{
		if(FAILED(CreateXmlReader(__uuidof(IXmlReader), (void**)&pReader, NULL)))
		{
			pReader = NULL;
		}
		else
		{
			pReader->SetInput(pStream);
		}
	}

	ConfigReadXml(pReader, config, pIniVersion);

	if(pReader==NULL)
		return FALSE;

	return TRUE;
}
//XMLファイルからCONFIGを作成
BOOL ConfigReadXmlFile(LPCTSTR path, CONFIG* config, UINT* pIniVersion)
{
	_com_ptr_t<_com_IIID<IStream, &__uuidof(IStream)>> pStream;
	_com_ptr_t<_com_IIID<IXmlReader, &__uuidof(IXmlReader)>> pReader;

	if(FAILED(SHCreateStreamOnFileEx(path, STGM_READ, FILE_ATTRIBUTE_NORMAL, FALSE, NULL, &pStream)))
	{
		pStream = NULL;
		pReader = NULL;
	}
	else
	{
		if(FAILED(CreateXmlReader(__uuidof(IXmlReader), (void**)&pReader, NULL)))
		{
			pReader = NULL;
		}
		else
		{
			pReader->SetInput(pStream);
		}
	}

	ConfigReadXml(pReader, config, pIniVersion);

	if(pReader==NULL)
		return FALSE;

	return TRUE;
}
//グローバル変数からCONFIGを作成する
void _GetConfig(CONFIG* config)
{
	int i;
	//Main
	config->ShowTaskTray = ShowTaskTray;
	config->GestureDirection = GestureDirection;
	config->TimeOutType = TimeOutType;
	config->DefaultHookType = Default.HookType;
	config->Priority = Priority;
	config->ClickWait = ClickWait;
	config->WheelRedirect = WheelRedirect;
	config->WheelActive = WheelActive;
	config->IgnoreScroll = IgnoreScroll;
	config->ClassicMenu = ClassicMenu;
	config->RunElevated = RunElevated;
	config->KuruKuruFlag = KuruKuruFlag;
	config->DefaultFreeScroll = Default.FreeScroll;
	config->ScrollSensitivity = ScrollSensitivity;
	config->KuruKuruTimeOut = KuruKuruTimeOut;
	config->CircleRate = CircleRate;
	config->CheckInterval = CheckInterval;
	config->MoveQuantity = MoveQuantity;
	config->GestureTimeOut = GestureTimeOut;
	config->GestureStartQuantity = GestureStartQuantity;
	config->CornerTime = CornerTime;
	config->CornerPosX = CornerPosX;
	config->CornerPosY = CornerPosY;
	config->CursorChange = CursorChange;
	CopyText(config->GestureCursor, GestureCursor);
	CopyText(config->WaitCursor, WaitCursor);
	//Navi
	config->NaviType = NaviType;
	config->MauSujiNavi = MauSujiNavi;
	config->NaviDeleteTime = NaviDeleteTime;
	config->NaviWidth = NaviWidth;
	config->TipLocate = TipLocate;
	CopyText(config->NaviTitle, NaviTitle);
	config->NaviFont = lf;
	config->MainColor = MainColor;
	config->SubColor = SubColor;
	config->BackColor = BackColor;
	config->FrameColor = FrameColor;
	//Character
	CopyText(config->Character[0], MoveUp);
	CopyText(config->Character[1], MoveDown);
	CopyText(config->Character[2], MoveLeft);
	CopyText(config->Character[3], MoveRight);
	CopyText(config->Character[4], MoveUpLeft);
	CopyText(config->Character[5], MoveUpRight);
	CopyText(config->Character[6], MoveDownLeft);
	CopyText(config->Character[7], MoveDownRight);
	CopyText(config->Character[8], CornerTopLeft);
	CopyText(config->Character[9], CornerTopRight);
	CopyText(config->Character[10], CornerBottomLeft);
	CopyText(config->Character[11], CornerBottomRight);
	//MouseGestureTrail
	config->MouseGestureTrail = MouseGestureTrail;
	config->MouseGestureTrailWidth = MouseGestureTrailWidth;
	config->MouseGestureTrailColor = MouseGestureTrailColor;
	config->MouseGestureTrailDrawMode = MouseGestureTrailDrawMode;
	//Target
	for(i=0;i<=(int)Target.size();i++)
	{
		TARGETITEM t = {};
		int ii;
		if(i==Target.size())
		{
			CopyText(t.ClassName, TEXT("Default"));
		}
		else
		{
			t.Number = Target[i].Number;
			t.DefaultThru = Target[i].DefaultThru;
			t.HookType = Target[i].HookType;
			t.FreeScroll = Target[i].FreeScroll;
			CopyText(t.FileName, Target[i].FileName);
			CopyText(t.ClassName, Target[i].ClassName);
			CopyText(t.ControlID, Target[i].ControlID);
			CopyText(t.Comment, Target[i].Comment);
			CopyText(t.WindowTitle, Target[i].WindowTitle);
		}
		for(ii=0;ii<(int)Action.size();ii++)
		{
			if((i==Target.size() && Action[ii].TargetNumber==0) ||
				(i!=Target.size() && Action[ii].TargetNumber==Target[i].Number))
			{
				ACTIONITEM a = {};
				int iii;
				a.Button = Action[ii].Button;
				a.Modifier = Action[ii].Modifier;
				for(iii=0;iii<MAX_GESTURE_LEVEL;iii++)
					a.Move[iii] = Action[ii].Move[iii];
				CopyText(a.Comment, Action[ii].Comment);
				for(iii=0;iii<Action[ii].Repeat;iii++)
				{
					COMMANDITEM c = {};
					c.Case = Action[ii].command[iii].Case;
					c.CommandTarget = Action[ii].command[iii].CommandTarget;
					switch(c.Case)
					{
					case 1:
						c.Wait = Action[ii].command[iii].Wait;
						CopyText(c.CommandExt.path, CommandExt[Action[ii].command[iii].Key].path);
						c.CommandExt.Key[0] = CommandExt[Action[ii].command[iii].Key].Key[0];
						c.CommandExt.Key[1] = CommandExt[Action[ii].command[iii].Key].Key[1];
						c.CommandExt.Key[2] = CommandExt[Action[ii].command[iii].Key].Key[2];
						c.CommandExt.Key[3] = CommandExt[Action[ii].command[iii].Key].Key[3];
						CopyText(c.CommandExt.Text[0], CommandExt[Action[ii].command[iii].Key].Text[0]);
						CopyText(c.CommandExt.Text[1], CommandExt[Action[ii].command[iii].Key].Text[1]);
						CopyText(c.CommandExt.Text[2], CommandExt[Action[ii].command[iii].Key].Text[2]);
						CopyText(c.CommandExt.Text[3], CommandExt[Action[ii].command[iii].Key].Text[3]);
						break;
					case 10:case 11:case 12:case 20:case 40:case 41:
					case 42:case 43:case 55:case 58:case 59:case 50:case 60:case 65:
						c.Wait = Action[ii].command[iii].Wait;
						c.Key = Action[ii].command[iii].Key;
						break;
					case 25:case 30:case 35:
						c.Wait = Action[ii].command[iii].Wait;
						CopyText(c.CommandExt.Text[0], CommandExt[Action[ii].command[iii].Key].Text[0]);
						CopyText(c.CommandExt.Text[1], CommandExt[Action[ii].command[iii].Key].Text[1]);
						break;
					case 70:case 71:
						c.Wait = Action[ii].command[iii].Wait;
						CopyText(c.CommandExt.Text[0], CommandExt[Action[ii].command[iii].Key].Text[0]);
						c.CommandExt.Key[0] = CommandExt[Action[ii].command[iii].Key].Key[0];
						CopyText(c.CommandExt.Text[1], CommandExt[Action[ii].command[iii].Key].Text[1]);
						c.CommandExt.Key[1] = CommandExt[Action[ii].command[iii].Key].Key[1];
						CopyText(c.CommandExt.Text[2], CommandExt[Action[ii].command[iii].Key].Text[2]);
						c.CommandExt.Key[2] = CommandExt[Action[ii].command[iii].Key].Key[2];
						break;
					case 99:case 95:case 96:
						break;
					default:
						break;
					}
					a.command.push_back(c);
				}
				t.action.push_back(a);
			}
		}
		config->target.push_back(t);
	}
}
//ターゲット設定、アクション設定、コマンド設定を追加
//ターゲット設定が"default"のときは、アクション設定、コマンド設定を追加
void _AddTarget(TARGETITEM* target)
{
	TARGETWINDOW t = {};
	int i;
	if(!lstrcmpi(target->ClassName, TEXT("Default")))
	{
		t.Number = 0;
	}
	else
	{
		if((int)Target.size() >= MAX_TARGET_DATA)
			return;
		t.Number = ValidTargetNumber(target->Number);
		t.DefaultThru = target->DefaultThru;
		t.HookType = target->HookType;
		t.FreeScroll = target->FreeScroll;
		CopyText(t.FileName, target->FileName);
		CopyText(t.ClassName, target->ClassName);
		CopyText(t.ControlID, target->ControlID);
		CopyText(t.Comment, target->Comment);
		CopyText(t.WindowTitle, target->WindowTitle);
		Target.push_back(t);
	}
	for(i=0;i<(int)target->action.size();i++)
	{
		EXECUTECOMMAND a = {};
		int ii, Count;
		if((int)Action.size() >= MAX_ACTION_DATA)
			break;
		a.TargetNumber = t.Number;
		a.Button = target->action[i].Button;
		a.Modifier = target->action[i].Modifier;
		for(ii=0;ii<MAX_GESTURE_LEVEL;ii++)
			a.Move[ii] = target->action[i].Move[ii];
		//設定ファイルの値なので、上限を超えることがある
		Count = min((int)target->action[i].command.size(), MAX_ACTION_REPEAT);
		a.Repeat = Count;
		CopyText(a.Comment, target->action[i].Comment);
		a.BreakPoint = 0;
		for(ii=0;ii<Count;ii++)
		{
			COMMANDEXTINFO c = {};
			a.command[ii].Case = target->action[i].command[ii].Case;
			a.command[ii].CommandTarget = target->action[i].command[ii].CommandTarget;
			switch(a.command[ii].Case)
			{
			case 1:
				a.command[ii].Wait = target->action[i].command[ii].Wait;
				a.command[ii].Key = (int)CommandExt.size();
				CopyText(c.path, target->action[i].command[ii].CommandExt.path);
				c.Key[0] = target->action[i].command[ii].CommandExt.Key[0];
				c.Key[1] = target->action[i].command[ii].CommandExt.Key[1];
				c.Key[2] = target->action[i].command[ii].CommandExt.Key[2];
				c.Key[3] = target->action[i].command[ii].CommandExt.Key[3];
				CopyText(c.Text[0], target->action[i].command[ii].CommandExt.Text[0]);
				CopyText(c.Text[1], target->action[i].command[ii].CommandExt.Text[1]);
				CopyText(c.Text[2], target->action[i].command[ii].CommandExt.Text[2]);
				CopyText(c.Text[3], target->action[i].command[ii].CommandExt.Text[3]);
				CommandExt.push_back(c);
				break;
			case 10:case 11:case 12:case 20:case 40:case 41:
			case 42:case 43:case 55:case 58:case 59:case 50:case 60:case 65:
				a.command[ii].Wait = target->action[i].command[ii].Wait;
				a.command[ii].Key = target->action[i].command[ii].Key;
				break;
			case 25:case 30:case 35:
				a.command[ii].Wait = target->action[i].command[ii].Wait;
				a.command[ii].Key = (int)CommandExt.size();
				CopyText(c.Text[0], target->action[i].command[ii].CommandExt.Text[0]);
				CopyText(c.Text[1], target->action[i].command[ii].CommandExt.Text[1]);
				CommandExt.push_back(c);
				break;
			case 70:case 71:
				a.command[ii].Wait = target->action[i].command[ii].Wait;
				a.command[ii].Key = (int)CommandExt.size();
				CopyText(c.Text[0], target->action[i].command[ii].CommandExt.Text[0]);
				c.Key[0] = target->action[i].command[ii].CommandExt.Key[0];
				CopyText(c.Text[1], target->action[i].command[ii].CommandExt.Text[1]);
				c.Key[1] = target->action[i].command[ii].CommandExt.Key[1];
				CopyText(c.Text[2], target->action[i].command[ii].CommandExt.Text[2]);
				c.Key[2] = target->action[i].command[ii].CommandExt.Key[2];
				CommandExt.push_back(c);
				break;
			case 99:case 95:case 96:
				break;
			default:
				break;
			}
		}
		Action.push_back(a);
	}
}
//設定ファイルから読んだ値のうち、そのまま使うと異常終了や停止につながるものを直す
void LimitSettings()
{
	ClickWait = max(0, min(ClickWait, 1000));	//負の値は、永久に待つ指定になる
	ScrollSensitivity = max(1, ScrollSensitivity);	//割り算に使う
	if(Priority != NORMAL_PRIORITY_CLASS && Priority != HIGH_PRIORITY_CLASS)
		Priority = NORMAL_PRIORITY_CLASS;
	//画面を覆う大きさのナビや軌跡は、操作の妨げになる。描く間はマウスも止まる
	NaviWidth = max(0, min(NaviWidth, 16384));	//画面より広い分は、表示するときに抑える
	lf.lfHeight = max(-300, min(lf.lfHeight, 300));
	MouseGestureTrailWidth = max(1, min(MouseGestureTrailWidth, 100));
}

//CONFIGからグローバル変数を作成する
void _SetConfig(CONFIG* config)
{
	int i;

	CommandExt.clear();
	Target.clear();
	Action.clear();

	//Main
	ShowTaskTray = config->ShowTaskTray;
	GestureDirection = config->GestureDirection;
	TimeOutType = config->TimeOutType;
	Default.HookType = config->DefaultHookType;
	Priority = config->Priority;
	ClickWait = config->ClickWait;
	WheelRedirect = config->WheelRedirect;
	WheelActive = config->WheelActive;
	IgnoreScroll = config->IgnoreScroll;
	ClassicMenu = config->ClassicMenu;
	RunElevated = config->RunElevated;
	KuruKuruFlag = config->KuruKuruFlag;
	Default.FreeScroll = config->DefaultFreeScroll;
	ScrollSensitivity = config->ScrollSensitivity;
	KuruKuruTimeOut = config->KuruKuruTimeOut;
	CircleRate = config->CircleRate;
	CheckInterval = config->CheckInterval;
	MoveQuantity = config->MoveQuantity;
	GestureTimeOut = config->GestureTimeOut;
	GestureStartQuantity = config->GestureStartQuantity;
	LimitSettings();
	CornerTime = config->CornerTime;
	CornerPosX = config->CornerPosX;
	CornerPosY = config->CornerPosY;
	CursorChange = config->CursorChange;
	CopyText(GestureCursor, config->GestureCursor);
	CopyText(WaitCursor, config->WaitCursor);
	//Navi
	NaviType = config->NaviType;
	MauSujiNavi = config->MauSujiNavi;
	NaviDeleteTime = config->NaviDeleteTime;
	NaviWidth = config->NaviWidth;
	TipLocate = config->TipLocate;
	CopyText(NaviTitle, config->NaviTitle);
	lf = config->NaviFont;
	MainColor = config->MainColor;
	SubColor = config->SubColor;
	BackColor = config->BackColor;
	FrameColor = config->FrameColor;
	//Character
	CopyText(MoveUp, config->Character[0]);
	CopyText(MoveDown, config->Character[1]);
	CopyText(MoveLeft, config->Character[2]);
	CopyText(MoveRight, config->Character[3]);
	CopyText(MoveUpLeft, config->Character[4]);
	CopyText(MoveUpRight, config->Character[5]);
	CopyText(MoveDownLeft, config->Character[6]);
	CopyText(MoveDownRight, config->Character[7]);
	CopyText(CornerTopLeft, config->Character[8]);
	CopyText(CornerTopRight, config->Character[9]);
	CopyText(CornerBottomLeft, config->Character[10]);
	CopyText(CornerBottomRight, config->Character[11]);
	//MouseGestureTrail
	MouseGestureTrail = config->MouseGestureTrail;
	MouseGestureTrailWidth = config->MouseGestureTrailWidth;
	MouseGestureTrailColor = config->MouseGestureTrailColor;
	MouseGestureTrailDrawMode = config->MouseGestureTrailDrawMode;
	LimitSettings();
	//Target
	for(i=0;i<(int)config->target.size();i++)
		_AddTarget(&config->target[i]);
}
//ini形式のファイルの読み書き。Windowsの古い関数と同じ結果になるようにしている
//BOM付きUTF-16のファイルはそのまま、それ以外はシステムの文字コードとして扱う
class IniFile
{
	struct Section
	{
		std::wstring Name;	//大文字にそろえた名前。最初の[ ]より前はHead
		BOOL Head;
		std::vector<std::wstring> Lines;	//見出しも含む、改行付きの行
		std::unordered_map<std::wstring, size_t> Keys;	//大文字にそろえたキーと、行の番号
	};
	std::vector<Section> Sections;
	BOOL Unicode = FALSE;

	static std::wstring Trim(const std::wstring& s)
	{
		size_t b = 0, e = s.size();
		while(b < e && s[b] <= ' ')
			b++;
		while(e > b && s[e-1] <= ' ')
			e--;
		return s.substr(b, e - b);
	}
	static std::wstring Upper(std::wstring s)
	{
		if(!s.empty())
			CharUpperBuff(&s[0], (DWORD)s.size());
		return s;
	}
	std::wstring LastName;	//前に探した名前と結果
	size_t LastFound = 0, SectionCount = (size_t)-1;
	Section* Find(LPCWSTR Name)
	{
		std::wstring Key = Upper(Trim(Name));

		//値は同じセクションから続けて読む。前の結果を使い、セクションが大量にあるファイルでも止まらないようにする
		if(Key == LastName && SectionCount == Sections.size())
			return LastFound < Sections.size() ? &Sections[LastFound] : NULL;
		LastName = Key;
		SectionCount = Sections.size();
		for(LastFound=0; LastFound<Sections.size(); LastFound++)
			if(!Sections[LastFound].Head && Sections[LastFound].Name == Key)
				return &Sections[LastFound];
		return NULL;
	}
	//BOMだけのファイルに書き込むと、先頭に空行が入る
	void BeginEdit()
	{
		if(Unicode && Sections.empty())
			AddLine(L"\r\n");
	}
	//キーのある行なら、=の位置
	static size_t FindEqual(const std::wstring& Trimmed)
	{
		return Trimmed.empty() || Trimmed[0] == '[' || Trimmed[0] == ';' ? std::wstring::npos : Trimmed.find('=');
	}
	//最後のキーの次の位置。見出しだけなら見出しの次。Otherなら、=のない行もキーと同じに扱う
	size_t EndOfKeys(const Section& s, BOOL Other)
	{
		size_t Pos = s.Lines.size();
		if(&s == &Sections.back() && Pos > 1 && Trim(s.Lines[Pos-1]).empty())
			return Pos;	//ファイルの最後が空行なら、その後に続ける
		for(; Pos > 1; Pos--)
		{
			std::wstring t = Trim(s.Lines[Pos-1]);
			if(FindEqual(t) != std::wstring::npos || (Other && !t.empty() && t[0] != ';'))
				return Pos;
		}
		return Pos;
	}
	void AddLine(const std::wstring& Line)
	{
		std::wstring t = Trim(Line);
		size_t Pos;

		if(!t.empty() && t[0] == '[')
		{
			Pos = t.find(']');
			Sections.push_back({Upper(Trim(t.substr(1, Pos == std::wstring::npos ? Pos : Pos - 1))), FALSE});
		}
		else if(Sections.empty())
		{
			Sections.push_back({L"", TRUE});
		}
		Section& s = Sections.back();
		s.Lines.push_back(Line);
		Pos = FindEqual(t);
		if(Pos != std::wstring::npos)
			s.Keys.emplace(Upper(Trim(t.substr(0, Pos))), s.Lines.size() - 1);
	}
	//値の前後の空白と、対になった引用符を除いて返す。キーがなければFALSE
	BOOL Get(LPCWSTR SectionName, LPCWSTR Key, std::wstring& Value)
	{
		Section* s = Find(SectionName);
		if(!s)
			return FALSE;
		auto it = s->Keys.find(Upper(Trim(Key)));
		if(it == s->Keys.end())
			return FALSE;
		const std::wstring& Line = s->Lines[it->second];
		Value = Trim(Line.substr(Line.find('=') + 1));
		if(Value.size() >= 2 && (Value[0] == '"' || Value[0] == '\'') && Value.back() == Value[0])
			Value = Value.substr(1, Value.size() - 2);
		return TRUE;
	}

public:
	//読み込む。ファイルがなければ空のままFALSE
	BOOL Load(LPCWSTR Path)
	{
		HANDLE hFile = CreateFile(Path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		LARGE_INTEGER Size;
		std::string Data;
		std::wstring Text;
		DWORD Read = 0;
		BOOL Result = FALSE;

		if(hFile == INVALID_HANDLE_VALUE)
			return FALSE;
		if(GetFileSizeEx(hFile, &Size) && Size.QuadPart <= 64*1024*1024)
		{
			Data.resize((size_t)Size.QuadPart);
			Result = Data.empty() || (ReadFile(hFile, &Data[0], (DWORD)Data.size(), &Read, NULL) && Read == Data.size());
		}
		CloseHandle(hFile);
		if(!Result)
			return FALSE;
		if(Data.size() >= 2 && Data[0] == '\xFF' && Data[1] == '\xFE')
		{
			Unicode = TRUE;
			Text.assign((LPCWSTR)(Data.data() + 2), Data.size() / 2 - 1);
		}
		else if(!Data.empty())
		{
			Text.resize(Data.size());
			Text.resize(MultiByteToWideChar(CP_ACP, 0, Data.data(), (int)Data.size(), &Text[0], (int)Text.size()));
		}
		for(size_t b = 0; b < Text.size();)
		{
			size_t e = Text.find(L'\n', b);
			e = e == std::wstring::npos ? Text.size() : e + 1;
			AddLine(Text.substr(b, e - b));
			b = e;
		}
		//最後の行に改行がなければ付ける
		if(!Sections.empty() && Sections.back().Lines.back().back() != '\n')
		{
			std::wstring& Line = Sections.back().Lines.back();
			while(!Line.empty() && Line.back() <= ' ')
				Line.pop_back();
			Line += L"\r\n";
		}
		return TRUE;
	}
	//数字以外の文字の手前までを読む。キーがないか、空ならDefault
	int GetInt(LPCWSTR SectionName, LPCWSTR Key, int Default)
	{
		std::wstring Value;
		size_t i = 0;
		BOOL Minus;
		UINT Result = 0, Base = 10;

		if(!Get(SectionName, Key, Value) || Value.empty())
			return Default;
		Minus = Value[0] == '-';
		if(Minus || Value[0] == '+')
			i++;
		if(i + 1 < Value.size() && Value[i] == '0' && (Value[i+1] == 'x' || Value[i+1] == 'o' || Value[i+1] == 'b'))
		{
			Base = Value[i+1] == 'x' ? 16 : Value[i+1] == 'o' ? 8 : 2;
			i += 2;
		}
		for(; i < Value.size(); i++)
		{
			WCHAR c = Value[i];
			UINT Digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99;
			if(Digit >= Base)
				break;
			Result = Result * Base + Digit;
		}
		return (int)(Minus ? 0 - Result : Result);
	}
	template<size_t N> void GetText(LPCWSTR SectionName, LPCWSTR Key, LPCWSTR Default, WCHAR (&Dest)[N], size_t Size)
	{
		std::wstring Value;
		StringCchCopyNW(Dest, min(Size, N), Get(SectionName, Key, Value) ? Value.c_str() : Default, min(Size, N) - 1);
	}
	void SetText(LPCWSTR SectionName, LPCWSTR Key, LPCWSTR Value)
	{
		std::wstring Name = Upper(Trim(Key));
		Section* s;

		BeginEdit();
		s = Find(SectionName);

		if(!s)
		{
			Sections.push_back({Upper(Trim(SectionName)), FALSE});
			s = &Sections.back();
			s->Lines.push_back(std::wstring(L"[") + SectionName + L"]\r\n");
		}
		auto it = s->Keys.find(Name);
		if(it != s->Keys.end())
		{
			std::wstring& Line = s->Lines[it->second];	//キーの書き方、行末の空白と改行は変えない
			size_t Pos = Line.find('=') + 1, End = Line.size();
			while(End > Pos && Line[End-1] <= ' ')
				End--;
			Line = Line.substr(0, Pos) + Value + Line.substr(End);
			return;
		}
		size_t Pos = EndOfKeys(*s, FALSE);	//末尾のコメントや空行の前に入れる
		s->Lines.insert(s->Lines.begin() + Pos, std::wstring(Key) + L"=" + Value + L"\r\n");
		s->Keys.emplace(Name, Pos);
	}
	void SetInt(LPCWSTR SectionName, LPCWSTR Key, int Value)
	{
		SetText(SectionName, Key, std::to_wstring(Value).c_str());
	}
	void Delete(LPCWSTR SectionName)
	{
		BeginEdit();
		Section* s = Find(SectionName);
		if(!s)
			return;
		//最後のキーより後ろのコメントや空行は残し、前のセクションの続きにする
		size_t Index = s - &Sections[0];
		std::vector<std::wstring> Rest(s->Lines.begin() + EndOfKeys(*s, TRUE), s->Lines.end());
		Sections.erase(Sections.begin() + Index);
		SectionCount = (size_t)-1;	//番号がずれるので、前に探した結果を使わない
		if(Rest.empty())
			return;
		if(Index == 0)
			Sections.insert(Sections.begin(), {L"", TRUE});
		else
			Index--;
		Sections[Index].Lines.insert(Sections[Index].Lines.end(), Rest.begin(), Rest.end());
	}
	BOOL Save(LPCWSTR Path)
	{
		std::wstring Text;
		std::string Data;
		DWORD Written = 0;
		HANDLE hFile;
		BOOL Result;

		for(auto& s : Sections)
			for(auto& Line : s.Lines)
				Text += Line;
		if(Unicode)
		{
			Data = "\xFF\xFE";
			Data.append((const char*)Text.data(), Text.size() * sizeof(WCHAR));
		}
		else if(!Text.empty())
		{
			Data.resize(WideCharToMultiByte(CP_ACP, 0, Text.data(), (int)Text.size(), NULL, 0, NULL, NULL));
			WideCharToMultiByte(CP_ACP, 0, Text.data(), (int)Text.size(), &Data[0], (int)Data.size(), NULL, NULL);
		}
		hFile = CreateFile(Path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		if(hFile == INVALID_HANDLE_VALUE)
			return FALSE;
		Result = WriteFile(hFile, Data.data(), (DWORD)Data.size(), &Written, NULL) && Written == Data.size() && SetEndOfFile(hFile);
		CloseHandle(hFile);
		return Result;
	}
};

//iniファイル読み込み
void IniRead(LPTSTR IniName)
{
	TCHAR ProfileSection[100], ProfileKey[100];
	IniFile Ini;
	int i, j;

	Ini.Load(IniName);
	CommandExt.clear();
	Target.clear();
	Action.clear();

	CopyText(ProfileSection, TEXT("Main"));
	ShowTaskTray = Ini.GetInt(ProfileSection, TEXT("TaskTrayIcon"), TRUE);
	GestureDirection = Ini.GetInt(ProfileSection, TEXT("GestureDirection"), 4);
	TimeOutType = Ini.GetInt(ProfileSection, TEXT("TimeOutType"), FALSE);
	Default.HookType = Ini.GetInt(ProfileSection, TEXT("DefaultHookType"), 1);
	Priority = Ini.GetInt(ProfileSection, TEXT("Priority"), 0x0020);
	ClickWait = Ini.GetInt(ProfileSection, TEXT("ClickWait"), 50);
	WheelRedirect = Ini.GetInt(ProfileSection, TEXT("WheelRedirect"), FALSE);
	WheelActive = Ini.GetInt(ProfileSection, TEXT("WheelActive"), FALSE);
	IgnoreScroll = Ini.GetInt(ProfileSection, TEXT("IgnoreScroll"), FALSE);
	ClassicMenu = Ini.GetInt(ProfileSection, TEXT("ClassicMenu"), FALSE);
	RunElevated = Ini.GetInt(ProfileSection, TEXT("RunElevated"), TRUE);
	KuruKuruFlag = Ini.GetInt(ProfileSection, TEXT("KuruKuru"), FALSE);
	Default.FreeScroll = Ini.GetInt(ProfileSection, TEXT("FreeScroll"), 0);
	ScrollSensitivity = Ini.GetInt(ProfileSection, TEXT("ScrollSensitivity"), 30);
	KuruKuruTimeOut = Ini.GetInt(ProfileSection, TEXT("KuruKuruTimeOut"), 200);
	CircleRate = Ini.GetInt(ProfileSection, TEXT("CircleRate"), 60);
	CheckInterval = Ini.GetInt(ProfileSection, TEXT("CheckInterval"), 50);
	MoveQuantity = Ini.GetInt(ProfileSection, TEXT("GestureSensitivity"), 50);
	GestureTimeOut = Ini.GetInt(ProfileSection, TEXT("GestureTimeOut"), 500);
	GestureStartQuantity = Ini.GetInt(ProfileSection, TEXT("GestureStartSensitivity"), 30);
	CornerTime = Ini.GetInt(ProfileSection, TEXT("CornerSensitivity"), 500);
	CornerPosX = Ini.GetInt(ProfileSection, TEXT("CornerAreaX"), 70);
	CornerPosY = Ini.GetInt(ProfileSection, TEXT("CornerAreaY"), 70);
	CursorChange = Ini.GetInt(ProfileSection, TEXT("CursorChange"), TRUE);
	Ini.GetText(ProfileSection, TEXT("GestureCursor"), TEXT(""), GestureCursor, _MAX_PATH);
	Ini.GetText(ProfileSection, TEXT("WaitCursor"), TEXT(""), WaitCursor, _MAX_PATH);

	CopyText(ProfileSection, TEXT("Navi"));
	NaviType = Ini.GetInt(ProfileSection, TEXT("NaviType"), NaviTypeFloat);
	MauSujiNavi.x = Ini.GetInt(ProfileSection, TEXT("NaviPositionX"), 0);
	MauSujiNavi.y = Ini.GetInt(ProfileSection, TEXT("NaviPositionY"), 0);
	NaviDeleteTime = Ini.GetInt(ProfileSection, TEXT("NaviDeleteTime"), 1000);
	NaviWidth = Ini.GetInt(ProfileSection, TEXT("NaviWidth"), 0);
	TipLocate.x = Ini.GetInt(ProfileSection, TEXT("TipLocateX"), 0);
	TipLocate.y = Ini.GetInt(ProfileSection, TEXT("TipLocateY"), 20);
	Ini.GetText(ProfileSection, TEXT("NaviTitle"), TEXT("マウ筋R"), NaviTitle, _MAX_PATH);
	lf.lfHeight = Ini.GetInt(ProfileSection, TEXT("FontHeight"), 12);
	lf.lfWeight = Ini.GetInt(ProfileSection, TEXT("FontWeight"), 0);
	lf.lfItalic = Ini.GetInt(ProfileSection, TEXT("FontItalic"), 0);
	lf.lfCharSet = Ini.GetInt(ProfileSection, TEXT("FontCharSet"), 128);
	MainColor = Ini.GetInt(ProfileSection, TEXT("MainTextColor"), 0);
	SubColor = Ini.GetInt(ProfileSection, TEXT("SubTextColor"), 8421504);
	BackColor = Ini.GetInt(ProfileSection, TEXT("BackgroundColor"), 12582911);
	FrameColor = Ini.GetInt(ProfileSection, TEXT("FrameColor"), 0);
	Ini.GetText(ProfileSection, TEXT("FontName"), TEXT("MS UI Gothic"), lf.lfFaceName, LF_FACESIZE);

	CopyText(ProfileSection, TEXT("Character"));
	Ini.GetText(ProfileSection, TEXT("Up"), TEXT("↑"), MoveUp, 3);
	Ini.GetText(ProfileSection, TEXT("Down"), TEXT("↓"), MoveDown, 3);
	Ini.GetText(ProfileSection, TEXT("Left"), TEXT("←"), MoveLeft, 3);
	Ini.GetText(ProfileSection, TEXT("Right"), TEXT("→"), MoveRight, 3);
	Ini.GetText(ProfileSection, TEXT("UpLeft"), TEXT("\x2196"), MoveUpLeft, 3);
	Ini.GetText(ProfileSection, TEXT("UpRight"), TEXT("\x2197"), MoveUpRight, 3);
	Ini.GetText(ProfileSection, TEXT("DownLeft"), TEXT("\x2199"), MoveDownLeft, 3);
	Ini.GetText(ProfileSection, TEXT("DownRight"), TEXT("\x2198"), MoveDownRight, 3);
	Ini.GetText(ProfileSection, TEXT("CornerTopLeft"), TEXT("↑←"), CornerTopLeft, 5);
	Ini.GetText(ProfileSection, TEXT("CornerTopRight"), TEXT("↑→"), CornerTopRight, 5);
	Ini.GetText(ProfileSection, TEXT("CornerBottomLeft"), TEXT("↓←"), CornerBottomLeft, 5);
	Ini.GetText(ProfileSection, TEXT("CornerBottomRight"), TEXT("↓→"), CornerBottomRight, 5);

	LimitSettings();

	CopyText(ProfileSection, TEXT("MouseGestureTrail"));
	MouseGestureTrail = Ini.GetInt(ProfileSection, TEXT("Enable"), TRUE);
	MouseGestureTrailWidth = Ini.GetInt(ProfileSection, TEXT("Width"), 3);
	MouseGestureTrailColor = Ini.GetInt(ProfileSection, TEXT("Color"), RGB(255, 0, 0));
	MouseGestureTrailDrawMode = Ini.GetInt(ProfileSection, TEXT("DrawMode"), 0);
	LimitSettings();

	CopyText(ProfileSection, TEXT("Target"));
	i = 0;
	while(1)
	{
		TARGETWINDOW t = {0};

		FormatText(ProfileKey, TEXT("Number_%d"), i);
		t.Number = Ini.GetInt(ProfileSection, ProfileKey, -1);
		FormatText(ProfileKey, TEXT("Succession_%d"), i);
		t.DefaultThru = Ini.GetInt(ProfileSection, ProfileKey, 0);
		FormatText(ProfileKey, TEXT("HookType_%d"), i);
		t.HookType = Ini.GetInt(ProfileSection, ProfileKey, 0);
		FormatText(ProfileKey, TEXT("FreeScroll_%d"), i);
		t.FreeScroll = Ini.GetInt(ProfileSection, ProfileKey, 0);
		FormatText(ProfileKey, TEXT("FileName%d"), i);
		Ini.GetText(ProfileSection, ProfileKey, TEXT(""), t.FileName, _MAX_PATH);
		FormatText(ProfileKey, TEXT("WindowTitle%d"), i);
		Ini.GetText(ProfileSection, ProfileKey, TEXT(""), t.WindowTitle, 256);
		FormatText(ProfileKey, TEXT("ClassName%d"), i);
		Ini.GetText(ProfileSection, ProfileKey, TEXT(""), t.ClassName, MAX_CLASSNAME);
		FormatText(ProfileKey, TEXT("ControlID%d"), i);
		Ini.GetText(ProfileSection, ProfileKey, TEXT(""), t.ControlID, 19);
		FormatText(ProfileKey, TEXT("Comment%d"), i);
		Ini.GetText(ProfileSection, ProfileKey, TEXT(""), t.Comment, MAX_COMMENT);
		if(t.Number >= 0)
		{
			t.Number = ValidTargetNumber(t.Number);
			Target.push_back(t);
			i++;
			if(i >= MAX_TARGET_DATA)
				break;
		}
		else
		{
			break;
		}
	}

	CopyText(ProfileSection, TEXT("Action"));
	i = 0;
	while(1)
	{
		EXECUTECOMMAND a = {0};

		FormatText(ProfileKey, TEXT("TargetNumber%d"), i);
		a.TargetNumber = Ini.GetInt(ProfileSection, ProfileKey, -1);
		FormatText(ProfileKey, TEXT("Gesture%d"), i);
		a.Button = Ini.GetInt(ProfileSection, ProfileKey, 0);
		FormatText(ProfileKey, TEXT("Modifier%d"), i);
		a.Modifier = Ini.GetInt(ProfileSection, ProfileKey, MODIFIER_DISABLE);
		for(j = 0; j < MAX_GESTURE_LEVEL; j++)
		{
			FormatText(ProfileKey, TEXT("Gesture%d_%d"), i, j);
			a.Move[j] = Ini.GetInt(ProfileSection, ProfileKey, 0);
		}
		if(LeftyMode)
		{
			if(a.Button == BUTTON_L || a.Button == BUTTON_R)
				a.Button = BUTTON_L + BUTTON_R - a.Button;
			if(a.Move[0] > 0 && (a.Move[0] == BUTTON_L || a.Move[0] == BUTTON_R))
				a.Move[0] = BUTTON_L + BUTTON_R - a.Move[0];
		}
		FormatText(ProfileKey, TEXT("Comment%d"), i, j);
		Ini.GetText(ProfileSection, ProfileKey, TEXT(""), a.Comment, MAX_COMMENT);

		j = -1;
		do{
			COMMANDEXTINFO c = {0};

			j++;
			FormatText(ProfileKey, TEXT("Case%d_%d"), i, j);
			a.command[j].Case = Ini.GetInt(ProfileSection, ProfileKey, 0);
			FormatText(ProfileKey, TEXT("CommandTarget%d_%d"), i, j);
			a.command[j].CommandTarget = Ini.GetInt(ProfileSection, ProfileKey, 0);
			if(a.command[j].Case < 0)
			{
				a.command[j].CommandTarget = -1;
				a.command[j].Case = abs(a.command[j].Case);
			}
			switch( a.command[j].Case )
			{
			case 1:
				FormatText(ProfileKey, TEXT("Wait%d_%d"), i, j);
				a.command[j].Wait = Ini.GetInt(ProfileSection, ProfileKey, 0);
				a.command[j].Key = (LONG)CommandExt.size();
				FormatText(ProfileKey, TEXT("path%d_%d"), i, j);
				Ini.GetText(ProfileSection, ProfileKey, TEXT(""), c.path, _MAX_PATH);
				FormatText(ProfileKey, TEXT("value1%d_%d"), i, j);
				c.Key[0] = Ini.GetInt(ProfileSection, ProfileKey, 0);
				FormatText(ProfileKey, TEXT("value2%d_%d"), i, j);
				c.Key[1] = Ini.GetInt(ProfileSection, ProfileKey, 0);
				FormatText(ProfileKey, TEXT("value3%d_%d"), i, j);
				c.Key[2] = Ini.GetInt(ProfileSection, ProfileKey, 0);
				FormatText(ProfileKey, TEXT("value4%d_%d"), i, j);
				c.Key[3] = Ini.GetInt(ProfileSection, ProfileKey, 0);
				FormatText(ProfileKey, TEXT("text1%d_%d"), i, j);
				Ini.GetText(ProfileSection, ProfileKey, TEXT(""), c.Text[0], _MAX_PATH);
				FormatText(ProfileKey, TEXT("text2%d_%d"), i, j);
				Ini.GetText(ProfileSection, ProfileKey, TEXT(""), c.Text[1], _MAX_PATH);
				FormatText(ProfileKey, TEXT("text3%d_%d"), i, j);
				Ini.GetText(ProfileSection, ProfileKey, TEXT(""), c.Text[2], _MAX_PATH);
				FormatText(ProfileKey, TEXT("text4%d_%d"), i, j);
				Ini.GetText(ProfileSection, ProfileKey, TEXT(""), c.Text[3], _MAX_PATH);
				CommandExt.push_back(c);
				break;
			case 25:
			case 30:
			case 35:
				FormatText(ProfileKey, TEXT("Wait%d_%d"), i, j);
				a.command[j].Wait = Ini.GetInt(ProfileSection, ProfileKey, 0);
				a.command[j].Key = (LONG)CommandExt.size();
				FormatText(ProfileKey, TEXT("MainText%d_%d"), i, j);
				Ini.GetText(ProfileSection, ProfileKey, TEXT(""), c.Text[0], _MAX_PATH);
				FormatText(ProfileKey, TEXT("SubText%d_%d"), i, j);
				Ini.GetText(ProfileSection, ProfileKey, TEXT(""), c.Text[1], _MAX_PATH);
				CommandExt.push_back(c);
				break;
			case 65:
				FormatText(ProfileKey, TEXT("Wait%d_%d"), i, j);
				a.command[j].Wait = Ini.GetInt(ProfileSection, ProfileKey, 0);
				FormatText(ProfileKey, TEXT("Key%d_%d"), i, j);
				a.command[j].Key = Ini.GetInt(ProfileSection, ProfileKey, 65546);
				break;
			case 70:
			case 71:
				FormatText(ProfileKey, TEXT("Wait%d_%d"), i, j);
				a.command[j].Wait = Ini.GetInt(ProfileSection, ProfileKey, 0);
				a.command[j].Key = (LONG)CommandExt.size();
				FormatText(ProfileKey, TEXT("Message%d_%d"), i, j);
				Ini.GetText(ProfileSection, ProfileKey, TEXT(""), c.Text[0], _MAX_PATH);
				FormatText(ProfileKey, TEXT("MessageType%d_%d"), i, j);
				c.Key[0] = Ini.GetInt(ProfileSection, ProfileKey, 0);
				FormatText(ProfileKey, TEXT("wParam%d_%d"), i, j);
				Ini.GetText(ProfileSection, ProfileKey, TEXT(""), c.Text[1], _MAX_PATH);
				FormatText(ProfileKey, TEXT("wParamType%d_%d"), i, j);
				c.Key[1] = Ini.GetInt(ProfileSection, ProfileKey, 0);
				FormatText(ProfileKey, TEXT("lParam%d_%d"), i, j);
				Ini.GetText(ProfileSection, ProfileKey, TEXT(""), c.Text[2], _MAX_PATH);
				FormatText(ProfileKey, TEXT("lParamType%d_%d"), i, j);
				c.Key[2] = Ini.GetInt(ProfileSection, ProfileKey, 0);
				CommandExt.push_back(c);
				break;
			case 99:
			case 95:
			case 96:
				break;
			default:
				FormatText(ProfileKey, TEXT("Wait%d_%d"), i, j);
				a.command[j].Wait = Ini.GetInt(ProfileSection, ProfileKey, 0);
				FormatText(ProfileKey, TEXT("Key%d_%d"), i, j);
				a.command[j].Key = Ini.GetInt(ProfileSection, ProfileKey, 0);
				break;
			}
		}while(j < MAX_ACTION_REPEAT - 1 && a.command[j].Case != 0);

		a.Repeat = (a.command[j].Case != 0) ? j + 1 : j;
		a.BreakPoint = 0;
		if(a.TargetNumber >= 0)
		{
			Action.push_back(a);
			i++;
			if(i >= MAX_ACTION_DATA)
				break;
		}
		else
		{
			break;
		}
	}

	SortAction();
}
//iniファイル書き込み
BOOL IniWrite(LPTSTR IniName)
{
	TCHAR ProfileSection[100], ProfileKey[100];
	IniFile Ini;
	int i, j;
	UserFileAccess Access;	//読んでから書くまでの間に、別のファイルへのリンクに替えられることがある

	if(!Access.Ok)
		return FALSE;

	Ini.Load(IniName);	//ほかの設定が入っているファイルなら、残したまま書き換える
	CopyText(ProfileSection, TEXT("Main"));
	Ini.SetInt(ProfileSection, TEXT("IniVersion"), INI_VERSION);
	Ini.SetInt(ProfileSection, TEXT("TaskTrayIcon"), ShowTaskTray);
	Ini.SetInt(ProfileSection, TEXT("GestureDirection"), GestureDirection);
	Ini.SetInt(ProfileSection, TEXT("TimeOutType"), TimeOutType);
	Ini.SetInt(ProfileSection, TEXT("DefaultHookType"), Default.HookType);
	Ini.SetInt(ProfileSection, TEXT("Priority"), Priority);
	Ini.SetInt(ProfileSection, TEXT("ClickWait"), ClickWait);
	Ini.SetInt(ProfileSection, TEXT("WheelRedirect"), WheelRedirect);
	Ini.SetInt(ProfileSection, TEXT("WheelActive"), WheelActive);
	Ini.SetInt(ProfileSection, TEXT("IgnoreScroll"), IgnoreScroll);
	Ini.SetInt(ProfileSection, TEXT("ClassicMenu"), ClassicMenu);
	Ini.SetInt(ProfileSection, TEXT("RunElevated"), RunElevated);
	Ini.SetInt(ProfileSection, TEXT("KuruKuru"), KuruKuruFlag);
	Ini.SetInt(ProfileSection, TEXT("FreeScroll"), Default.FreeScroll);
	Ini.SetInt(ProfileSection, TEXT("ScrollSensitivity"), ScrollSensitivity);
	Ini.SetInt(ProfileSection, TEXT("KuruKuruTimeOut"), KuruKuruTimeOut);
	Ini.SetInt(ProfileSection, TEXT("CircleRate"), CircleRate);
	Ini.SetInt(ProfileSection, TEXT("CheckInterval"), CheckInterval);
	Ini.SetInt(ProfileSection, TEXT("GestureSensitivity"), MoveQuantity);
	Ini.SetInt(ProfileSection, TEXT("GestureTimeOut"), GestureTimeOut);
	Ini.SetInt(ProfileSection, TEXT("GestureStartSensitivity"), GestureStartQuantity);
	Ini.SetInt(ProfileSection, TEXT("CornerSensitivity"), CornerTime);
	Ini.SetInt(ProfileSection, TEXT("CornerAreaX"), CornerPosX);
	Ini.SetInt(ProfileSection, TEXT("CornerAreaY"), CornerPosY);
	Ini.SetInt(ProfileSection, TEXT("CursorChange"), CursorChange);
	if(GestureCursor[0])
		Ini.SetText(ProfileSection, TEXT("GestureCursor"), GestureCursor);
	if(WaitCursor[0])
		Ini.SetText(ProfileSection, TEXT("WaitCursor"), WaitCursor);

	CopyText(ProfileSection, TEXT("Navi"));
	Ini.SetInt(ProfileSection, TEXT("NaviType"), NaviType);
	Ini.SetInt(ProfileSection, TEXT("NaviPositionX"), MauSujiNavi.x);
	Ini.SetInt(ProfileSection, TEXT("NaviPositionY"), MauSujiNavi.y);
	Ini.SetInt(ProfileSection, TEXT("NaviDeleteTime"), NaviDeleteTime);
	Ini.SetInt(ProfileSection, TEXT("NaviWidth"), NaviWidth);
	Ini.SetInt(ProfileSection, TEXT("TipLocateX"), TipLocate.x);
	Ini.SetInt(ProfileSection, TEXT("TipLocateY"), TipLocate.y);
	Ini.SetText(ProfileSection, TEXT("NaviTitle"), NaviTitle);
	Ini.SetInt(ProfileSection, TEXT("FontHeight"), lf.lfHeight);
	Ini.SetInt(ProfileSection, TEXT("FontWeight"), lf.lfWeight);
	Ini.SetInt(ProfileSection, TEXT("FontItalic"), lf.lfItalic);
	Ini.SetInt(ProfileSection, TEXT("FontCharSet"), lf.lfCharSet);
	Ini.SetInt(ProfileSection, TEXT("MainTextColor"), MainColor);
	Ini.SetInt(ProfileSection, TEXT("SubTextColor"), SubColor);
	Ini.SetInt(ProfileSection, TEXT("BackgroundColor"), BackColor);
	Ini.SetInt(ProfileSection, TEXT("FrameColor"), FrameColor);
	Ini.SetText(ProfileSection, TEXT("FontName"), lf.lfFaceName);

	CopyText(ProfileSection, TEXT("Character"));
	Ini.SetText(ProfileSection, TEXT("Up"), MoveUp);
	Ini.SetText(ProfileSection, TEXT("Down"), MoveDown);
	Ini.SetText(ProfileSection, TEXT("Left"), MoveLeft);
	Ini.SetText(ProfileSection, TEXT("Right"), MoveRight);
	Ini.SetText(ProfileSection, TEXT("UpLeft"), MoveUpLeft);
	Ini.SetText(ProfileSection, TEXT("UpRight"), MoveUpRight);
	Ini.SetText(ProfileSection, TEXT("DownLeft"), MoveDownLeft);
	Ini.SetText(ProfileSection, TEXT("DownRight"), MoveDownRight);
	Ini.SetText(ProfileSection, TEXT("CornerTopLeft"), CornerTopLeft);
	Ini.SetText(ProfileSection, TEXT("CornerTopRight"), CornerTopRight);
	Ini.SetText(ProfileSection, TEXT("CornerBottomLeft"), CornerBottomLeft);
	Ini.SetText(ProfileSection, TEXT("CornerBottomRight"), CornerBottomRight);

	CopyText(ProfileSection, TEXT("MouseGestureTrail"));
	Ini.SetInt(ProfileSection, TEXT("Enable"), MouseGestureTrail);
	Ini.SetInt(ProfileSection, TEXT("Width"), MouseGestureTrailWidth);
	Ini.SetInt(ProfileSection, TEXT("Color"), MouseGestureTrailColor);
	Ini.SetInt(ProfileSection, TEXT("DrawMode"), MouseGestureTrailDrawMode);

	CopyText(ProfileSection, TEXT("Target"));
	Ini.Delete(ProfileSection);
	for(i = 0; i < (int)Target.size(); i++)
	{
		FormatText(ProfileKey, TEXT("Number_%d"), i);
		Ini.SetInt(ProfileSection, ProfileKey, Target[i].Number);
		FormatText(ProfileKey, TEXT("Succession_%d"), i);
		Ini.SetInt(ProfileSection, ProfileKey, Target[i].DefaultThru);
		FormatText(ProfileKey, TEXT("HookType_%d"), i);
		Ini.SetInt(ProfileSection, ProfileKey, Target[i].HookType);
		FormatText(ProfileKey, TEXT("FreeScroll_%d"), i);
		Ini.SetInt(ProfileSection, ProfileKey, Target[i].FreeScroll);
		if(Target[i].FileName[0])
		{
			FormatText(ProfileKey, TEXT("FileName%d"), i);
			Ini.SetText(ProfileSection, ProfileKey, Target[i].FileName);
		}
		if(Target[i].WindowTitle[0])
		{
			FormatText(ProfileKey, TEXT("WindowTitle%d"), i);
			Ini.SetText(ProfileSection, ProfileKey, Target[i].WindowTitle);
		}
		if(Target[i].ClassName[0])
		{
			FormatText(ProfileKey, TEXT("ClassName%d"), i);
			Ini.SetText(ProfileSection, ProfileKey, Target[i].ClassName);
		}
		if(Target[i].ControlID[0])
		{
			FormatText(ProfileKey, TEXT("ControlID%d"), i);
			Ini.SetText(ProfileSection, ProfileKey, Target[i].ControlID);
		}
		if(Target[i].Comment[0])
		{
			FormatText(ProfileKey, TEXT("Comment%d"), i);
			Ini.SetText(ProfileSection, ProfileKey, Target[i].Comment);
		}
	}

	CopyText(ProfileSection, TEXT("Action"));
	Ini.Delete(ProfileSection);
	for(i = 0; i < (int)Action.size(); i++)
	{
		FormatText(ProfileKey, TEXT("TargetNumber%d"), i);
		Ini.SetInt(ProfileSection, ProfileKey, Action[i].TargetNumber);
		FormatText(ProfileKey, TEXT("Gesture%d"), i);
		if(LeftyMode && (Action[i].Button == BUTTON_L || Action[i].Button == BUTTON_R))
			Ini.SetInt(ProfileSection, ProfileKey, BUTTON_L + BUTTON_R - Action[i].Button);
		else
			Ini.SetInt(ProfileSection, ProfileKey, Action[i].Button);
		if(!(Action[i].Modifier & MODIFIER_DISABLE))
		{
			FormatText(ProfileKey, TEXT("Modifier%d"), i);
			Ini.SetInt(ProfileSection, ProfileKey, Action[i].Modifier);
		}
		FormatText(ProfileKey, TEXT("Gesture%d_%d"), i, 0);
		if(LeftyMode && Action[i].Move[0] > 0 && (Action[i].Move[0] == BUTTON_L || Action[i].Move[0] == BUTTON_R))
			Ini.SetInt(ProfileSection, ProfileKey, BUTTON_L + BUTTON_R - Action[i].Move[0]);
		else
			Ini.SetInt(ProfileSection, ProfileKey, Action[i].Move[0]);
		j = 1;
		while(j < MAX_GESTURE_LEVEL && Action[i].Move[j] > 0)
		{
			FormatText(ProfileKey, TEXT("Gesture%d_%d"), i, j);
			Ini.SetInt(ProfileSection, ProfileKey, Action[i].Move[j]);
			j++;
		}
		if(Action[i].Comment[0])
		{
			FormatText(ProfileKey, TEXT("Comment%d"), i, j);
			Ini.SetText(ProfileSection, ProfileKey, Action[i].Comment);
		}
		for(j = 0; j < Action[i].Repeat; j++)
		{
			FormatText(ProfileKey, TEXT("Case%d_%d"), i, j);
			Ini.SetInt(ProfileSection, ProfileKey, Action[i].command[j].Case);
			FormatText(ProfileKey, TEXT("CommandTarget%d_%d"), i, j);
			Ini.SetInt(ProfileSection, ProfileKey, Action[i].command[j].CommandTarget);
			switch( Action[i].command[j].Case )
			{
			case 1:
				FormatText(ProfileKey, TEXT("Wait%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, Action[i].command[j].Wait);
				FormatText(ProfileKey, TEXT("path%d_%d"), i, j);
				Ini.SetText(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].path);
				FormatText(ProfileKey, TEXT("value1%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Key[0]);
				FormatText(ProfileKey, TEXT("value2%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Key[1]);
				FormatText(ProfileKey, TEXT("value3%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Key[2]);
				FormatText(ProfileKey, TEXT("value4%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Key[3]);
				FormatText(ProfileKey, TEXT("text1%d_%d"), i, j);
				Ini.SetText(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Text[0]);
				FormatText(ProfileKey, TEXT("text2%d_%d"), i, j);
				Ini.SetText(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Text[1]);
				FormatText(ProfileKey, TEXT("text3%d_%d"), i, j);
				Ini.SetText(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Text[2]);
				FormatText(ProfileKey, TEXT("text4%d_%d"), i, j);
				Ini.SetText(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Text[3]);
				break;
			case 25:
			case 30:
			case 35:
				FormatText(ProfileKey, TEXT("Wait%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, Action[i].command[j].Wait);
				if(CommandExt[Action[i].command[j].Key].Text[0][0])
				{
					FormatText(ProfileKey, TEXT("MainText%d_%d"), i, j);
					Ini.SetText(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Text[0]);
				}
				if(CommandExt[Action[i].command[j].Key].Text[1][0])
				{
					FormatText(ProfileKey, TEXT("SubText%d_%d"), i, j);
					Ini.SetText(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Text[1]);
				}
				break;
			case 70:
			case 71:
				FormatText(ProfileKey, TEXT("Wait%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, Action[i].command[j].Wait);
				FormatText(ProfileKey, TEXT("Message%d_%d"), i, j);
				Ini.SetText(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Text[0]);
				FormatText(ProfileKey, TEXT("MessageType%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Key[0]);
				FormatText(ProfileKey, TEXT("wParam%d_%d"), i, j);
				Ini.SetText(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Text[1]);
				FormatText(ProfileKey, TEXT("wParamType%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Key[1]);
				FormatText(ProfileKey, TEXT("lParam%d_%d"), i, j);
				Ini.SetText(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Text[2]);
				FormatText(ProfileKey, TEXT("lParamType%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, CommandExt[Action[i].command[j].Key].Key[2]);
				break;
			case 99:
			case 95:
			case 96:
				break;
			default:
				FormatText(ProfileKey, TEXT("Wait%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, Action[i].command[j].Wait);
				FormatText(ProfileKey, TEXT("Key%d_%d"), i, j);
				Ini.SetInt(ProfileSection, ProfileKey, Action[i].command[j].Key);
				break;
			}
		}
	}

	return Ini.Save(IniName);
}

//設定ファイルの場所。Program Files の中には保存できないので、利用者ごとのフォルダに分ける。分けたときTRUE
static BOOL GetConfigPath(LPTSTR Path, BOOL UserFolder)
{
	PWSTR pszFolder = NULL;
	BOOL Result = FALSE;

	if(szConfigFilePath[0])
	{
		StringCchCopy(Path, MAX_PATH, szConfigFilePath);
		return FALSE;
	}
	if(UserFolder && IsInstalled())
	{
		Result = SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, NULL, &pszFolder))
			&& SUCCEEDED(StringCchPrintf(Path, MAX_PATH, TEXT("%s\\OpenMauSujiR\\config.xml"), pszFolder));
		CoTaskMemFree(pszFolder);
	}
	if(!Result)
	{
		GetModuleFileName(NULL, Path, MAX_PATH);
		PathCchRemoveFileSpec(Path, MAX_PATH);
		PathCchAppend(Path, MAX_PATH, TEXT("config.xml"));
	}
	return Result;
}

void LoadConfig(CONFIG* config)
{
	TCHAR IniName[MAX_PATH];
	BOOL UserAccess = FALSE;

	if(GetConfigPath(IniName, TRUE))
	{
		UserAccess = BeginUserFileAccess();
		if(!UserAccess || !PathFileExists(IniName))
			GetConfigPath(IniName, FALSE);	//exeと同じ場所に設定があれば引き継ぐ
	}
	if(PathFileExists(IniName))
	{
		ConfigReadXmlFile(IniName, config, NULL);
		if(UserAccess)
			RevertToSelf();
	}
	else
	{
		if(UserAccess)
			RevertToSelf();
		//内蔵の設定は1バイト文字のXMLで、終端がない。大きさを指定して読む
		HRSRC hRes = FindResource(NULL, MAKEINTRESOURCE(IDR_CONFIGXML), TEXT("XMLFILE"));
		_com_ptr_t<_com_IIID<IStream, &__uuidof(IStream)>> pStream;
		_com_ptr_t<_com_IIID<IXmlReader, &__uuidof(IXmlReader)>> pReader;

		pStream.Attach(SHCreateMemStream((const BYTE*)LockResource(LoadResource(NULL, hRes)), SizeofResource(NULL, hRes)));
		if(pStream && SUCCEEDED(CreateXmlReader(__uuidof(IXmlReader), (void**)&pReader, NULL)))
			pReader->SetInput(pStream);
		ConfigReadXml(pReader, config, NULL);
	}
}

//「/I:」の場所は、ショートカットの引数で変えられる。どの場所でも権限を下げて書き、管理者だけが書けるファイルを上書きさせない
BOOL SaveConfig(CONFIG* config)
{
	TCHAR IniName[MAX_PATH];
	TCHAR szDir[MAX_PATH];
	UserFileAccess Access;

	if(!Access.Ok)
		return FALSE;
	if(GetConfigPath(IniName, TRUE))
	{
		CopyText(szDir, IniName);
		PathCchRemoveFileSpec(szDir, ARRAYSIZE(szDir));
		CreateDirectory(szDir, NULL);
	}
	return ConfigWriteXmlFile(config, IniName);
}

void GestureToString(int GestureCode, LPTSTR lpszText, int nSize)
{
	TCHAR szText[1024];

	switch(GestureCode)
	{
	case BUTTON_L:
		StringCchCopy(lpszText, nSize, TEXT("L "));
		break;
	case BUTTON_M:
		StringCchCopy(lpszText, nSize, TEXT("M "));
		break;
	case BUTTON_R:
		StringCchCopy(lpszText, nSize, TEXT("R "));
		break;
	case BUTTON_X1:
		StringCchCopy(lpszText, nSize, TEXT("X1 "));
		break;
	case BUTTON_X2:
		StringCchCopy(lpszText, nSize, TEXT("X2 "));
		break;
	case MOVE_UP:
		StringCchCopy(lpszText, nSize, MoveUp);
		break;
	case MOVE_DOWN:
		StringCchCopy(lpszText, nSize, MoveDown);
		break;
	case MOVE_LEFT:
		StringCchCopy(lpszText, nSize, MoveLeft);
		break;
	case MOVE_RIGHT:
		StringCchCopy(lpszText, nSize, MoveRight);
		break;
	case MOVE_UPLEFT:
		StringCchCopy(lpszText, nSize, MoveUpLeft);
		break;
	case MOVE_UPRIGHT:
		StringCchCopy(lpszText, nSize, MoveUpRight);
		break;
	case MOVE_DOWNLEFT:
		StringCchCopy(lpszText, nSize, MoveDownLeft);
		break;
	case MOVE_DOWNRIGHT:
		StringCchCopy(lpszText, nSize, MoveDownRight);
		break;
	case MOVE_HOLD:
		StringCchCopy(lpszText, nSize, TEXT("ホールド "));
		break;
	case WHEEL_UP:
		FormatText(szText, TEXT("Wheel %s"), MoveUp);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case WHEEL_DOWN:
		FormatText(szText, TEXT("Wheel %s"), MoveDown);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case WHEEL_LEFT:
		FormatText(szText, TEXT("Wheel %s"), MoveLeft);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case WHEEL_RIGHT:
		FormatText(szText, TEXT("Wheel %s"), MoveRight);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_TOP_A:
		FormatText(szText, TEXT("Corner %sA"), MoveUp);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_BOTTOM_A:
		FormatText(szText, TEXT("Corner %sA"), MoveDown);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_LEFT_A:
		FormatText(szText, TEXT("Corner %sA"), MoveLeft);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_RIGHT_A:
		FormatText(szText, TEXT("Corner %sA"), MoveRight);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_TOP_B:
		FormatText(szText, TEXT("Corner %sB"), MoveUp);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_BOTTOM_B:
		FormatText(szText, TEXT("Corner %sB"), MoveDown);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_LEFT_B:
		FormatText(szText, TEXT("Corner %sB"), MoveLeft);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_RIGHT_B:
		FormatText(szText, TEXT("Corner %sB"), MoveRight);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_TOP_C:
		FormatText(szText, TEXT("Corner %sC"), MoveUp);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_BOTTOM_C:
		FormatText(szText, TEXT("Corner %sC"), MoveDown);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_LEFT_C:
		FormatText(szText, TEXT("Corner %sC"), MoveLeft);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_RIGHT_C:
		FormatText(szText, TEXT("Corner %sC"), MoveRight);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_TOPLEFT:
		FormatText(szText, TEXT("Corner %s"), CornerTopLeft);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_TOPRIGHT:
		FormatText(szText, TEXT("Corner %s"), CornerTopRight);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_BOTTOMLEFT:
		FormatText(szText, TEXT("Corner %s"), CornerBottomLeft);
		StringCchCopy(lpszText, nSize, szText);
		break;
	case CORNER_BOTTOMRIGHT:
		FormatText(szText, TEXT("Corner %s"), CornerBottomRight);
		StringCchCopy(lpszText, nSize, szText);
		break;
	default:
		StringCchCopy(lpszText, nSize, TEXT(" "));
		break;
	}
}

LPTSTR GetGestureString(BYTE* Modifier, int* Button, int* Move, LPTSTR lpszText, int nSize)
{
	TCHAR szText[200] = TEXT("");	//修飾キー4つと、ジェスチャー11個分
	TCHAR szMove[12];
	int i;

	if(Modifier)
		get_modifiername(*Modifier, szText, 50);
	if(Button)
	{
		GestureToString(*Button, szMove, 12);
		AppendText( szText, szMove );
	}
	if(Move)
	{
		for(i=0;i<MAX_GESTURE_LEVEL;i++)
		{
			if(Move[i])
			{
				GestureToString(Move[i], szMove, 12);
				AppendText(szText, szMove);
			}
		}
	}
	StringCchCopy(lpszText, nSize, szText);
	return lpszText;
}

//今押している修飾キー
static BYTE GetPressedModifier()
{
	BYTE Modifier = 0;

	//このスレッドはキー入力を受け取らないことがあるので、GetKeyStateでは最新の状態にならない
	if(GetAsyncKeyState( VK_SHIFT ) & 0x8000)
		Modifier |= MODIFIER_SHIFT;
	if(GetAsyncKeyState( VK_CONTROL ) & 0x8000)
		Modifier |= MODIFIER_CONTROL;
	if(GetAsyncKeyState( VK_MENU ) & 0x8000)
		Modifier |= MODIFIER_ALT;
	if((GetAsyncKeyState( VK_LWIN ) | GetAsyncKeyState( VK_RWIN )) & 0x8000)
		Modifier |= MODIFIER_WIN;
	return Modifier;
}

HHOOK hHookModifier = NULL;
UINT HeldMenuModifier = 0;	//指で押しているAltとWin(MenuModifierKeysの添字のビット)
ULONGLONG MenuModifierTime = 0;
static const struct { BYTE Key; DWORD Flags; } MenuModifierKeys[] = {
	{VK_LMENU, 0}, {VK_RMENU, KEYEVENTF_EXTENDEDKEY},
	{VK_LWIN, KEYEVENTF_EXTENDEDKEY}, {VK_RWIN, KEYEVENTF_EXTENDEDKEY}};

BOOL IsMenuModifierDown()
{
	return ((GetAsyncKeyState(VK_MENU) | GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) != 0;
}

static INPUT MakeKeyInput(BYTE Key, WORD Scan, DWORD Flags)
{
	INPUT Input = {};

	Input.type = INPUT_KEYBOARD;
	Input.ki.wVk = Key;
	Input.ki.wScan = Scan;
	Input.ki.dwFlags = Flags;
	Input.ki.dwExtraInfo = MAUSUJI_EXTRAINFO;
	return Input;
}

static INPUT MakeKeyInput(BYTE Key, DWORD Flags)
{
	return MakeKeyInput(Key, (BYTE)MapVirtualKey(Key, 0), Flags);
}

//キーかマウスのボタンを、押す入力か離す入力にする
static INPUT MakeKeyOrButtonInput(BYTE Key, DWORD KeyFlags, BOOL Down)
{
	INPUT Input = {};

	switch(Key)
	{
	case VK_LBUTTON:
		Input.mi.dwFlags = Down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
		break;
	case VK_RBUTTON:
		Input.mi.dwFlags = Down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
		break;
	case VK_MBUTTON:
		Input.mi.dwFlags = Down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
		break;
	case VK_XBUTTON1:
	case VK_XBUTTON2:
		Input.mi.dwFlags = Down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
		Input.mi.mouseData = (Key == VK_XBUTTON1) ? XBUTTON1 : XBUTTON2;
		break;
	default:
		return MakeKeyInput(Key, KeyFlags | (Down ? 0 : KEYEVENTF_KEYUP));
	}
	Input.type = INPUT_MOUSE;
	Input.mi.dwExtraInfo = MAUSUJI_EXTRAINFO;
	return Input;
}

//何もしないキーを挟み、AltやWinだけを押して離したと解釈されるのを防ぐ
void SendMaskKey()
{
	INPUT Input[2] = {MakeKeyInput(VK_MASKKEY, 0, 0), MakeKeyInput(VK_MASKKEY, 0, KEYEVENTF_KEYUP)};

	SendInput(ARRAYSIZE(Input), Input, sizeof(INPUT));
}

//AltかWinの解放だけを見る。他のキーは調べず、記録もしない
LRESULT CALLBACK ModifierHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
	if(nCode == HC_ACTION)
	{
		KBDLLHOOKSTRUCT *kb = (KBDLLHOOKSTRUCT*)lParam;

		if(kb->dwExtraInfo != MAUSUJI_EXTRAINFO)
		{
			for(int i=0; i<ARRAYSIZE(MenuModifierKeys); i++)
			{
				if(kb->vkCode != MenuModifierKeys[i].Key)
					continue;
				MenuModifierTime = GetTickCount64();
				if(kb->flags & LLKHF_UP)
				{
					//キーリピートのたびに「単独で押した」状態へ戻るので、離す直前に挟む
					SendMaskKey();
					HeldMenuModifier &= ~(1 << i);
				}
				else
				{
					HeldMenuModifier |= 1 << i;
				}
			}
		}
	}
	return CallNextHookEx(hHookModifier, nCode, wParam, lParam);
}

//ジェスチャー中のマウス操作は握りつぶしていて、Windowsからは見えない
//そのままAltやWinを離すとメニューやスタートが開くので、離すまでの間だけキーを見張る
void MaskMenuModifier(HWND hwnd)
{
	if(!IsMenuModifierDown() || hHookModifier)
		return;
	HeldMenuModifier = 0;
	for(int i=0; i<ARRAYSIZE(MenuModifierKeys); i++)
	{
		if(GetAsyncKeyState(MenuModifierKeys[i].Key) & 0x8000)
			HeldMenuModifier |= 1 << i;
	}
	MenuModifierTime = GetTickCount64();
	hHookModifier = SetWindowsHookEx(WH_KEYBOARD_LL, ModifierHookProc, GetModuleHandle(NULL), 0);
	if(hHookModifier)
		SetTimer(hwnd, ID_MODIFIERTIMER, 100, NULL);
}

void ModifierUnHook(HWND hwnd)
{
	KillTimer(hwnd, ID_MODIFIERTIMER);
	if(hHookModifier)
		UnhookWindowsHookEx(hHookModifier);
	hHookModifier = NULL;
}

void ModifierTimerProc(HWND hwnd, UINT id)
{
	//画面のロックなどで解放を受け取れないことがあるので、10秒で打ち切る
	if(HeldMenuModifier == 0 || GetTickCount64() - MenuModifierTime > 10000)
		ModifierUnHook(hwnd);
}

//ジェスチャーの条件として押しているAltとWinを離す。送るキーと組み合わさって、別のショートカットになるのを防ぐ
void ReleaseMenuModifier()
{
	INPUT Input[ARRAYSIZE(MenuModifierKeys)];
	UINT Count = 0;

	if(!IsMenuModifierDown())
		return;
	SendMaskKey();
	for(int i=0; i<ARRAYSIZE(MenuModifierKeys); i++)
	{
		if(GetAsyncKeyState(MenuModifierKeys[i].Key) & 0x8000)
			Input[Count++] = MakeKeyInput(MenuModifierKeys[i].Key, MenuModifierKeys[i].Flags | KEYEVENTF_KEYUP);
	}
	if(Count > 0)
		SendInput(Count, Input, sizeof(INPUT));
}

void ExecuteSendKey(int Case, LONG SendKey, int ClickWait)
{
	UINT modifiers = ((HIBYTE(SendKey) & HOTKEYF_SHIFT) ? MOD_SHIFT : 0) |
		((HIBYTE(SendKey) & HOTKEYF_CONTROL) ? MOD_CONTROL : 0) |
		((HIBYTE(SendKey) & HOTKEYF_ALT) ? MOD_ALT : 0) |
		((HIBYTE(SendKey) & HOTKEYF_WIN) ? MOD_WIN : 0);
	UINT virtkey = LOBYTE(SendKey);
	UINT Extend = 0;
	INPUT Input[5];	//組み合わせキー4つと、本体のキー1つ
	UINT Count = 0;

	switch(virtkey)
	{
	case VK_INSERT:
	case VK_DELETE:
	case VK_HOME:
	case VK_END:
	case VK_PRIOR:
	case VK_NEXT:
	case VK_LEFT:
	case VK_UP:
	case VK_RIGHT:
	case VK_DOWN:
	case VK_NUMLOCK:
	case VK_CANCEL:
	case VK_SNAPSHOT:
	case VK_SEPARATOR:
	case VK_DIVIDE:
		Extend = KEYEVENTF_EXTENDEDKEY;
		break;
	}

	//押すものと離すものを、それぞれまとめて送る。別々に送ると、間に他の入力が入ることがある
	if(Case == 10 || Case == 11)
	{
		//組み合わせキー押下
		if(modifiers & MOD_SHIFT)
			Input[Count++] = MakeKeyInput(VK_SHIFT, 0);
		if(modifiers & MOD_CONTROL)
			Input[Count++] = MakeKeyInput(VK_CONTROL, 0);
		if(modifiers & MOD_ALT)
			Input[Count++] = MakeKeyInput(VK_MENU, 0);
		if(modifiers & MOD_WIN)
			Input[Count++] = MakeKeyInput(VK_LWIN, 0);
		Input[Count++] = MakeKeyOrButtonInput((BYTE)virtkey, Extend, TRUE);
		SendInput(Count, Input, sizeof(INPUT));
		Sleep(ClickWait);
	}

	if(Case == 10 || Case == 12)
	{
		Count = 0;
		Input[Count++] = MakeKeyOrButtonInput((BYTE)virtkey, Extend, FALSE);
		//組み合わせキー解除
		if(modifiers & MOD_WIN)
			Input[Count++] = MakeKeyInput(VK_LWIN, KEYEVENTF_KEYUP);
		if(modifiers & MOD_ALT)
			Input[Count++] = MakeKeyInput(VK_MENU, KEYEVENTF_KEYUP);
		if(modifiers & MOD_CONTROL)
			Input[Count++] = MakeKeyInput(VK_CONTROL, KEYEVENTF_KEYUP);
		if(modifiers & MOD_SHIFT)
			Input[Count++] = MakeKeyInput(VK_SHIFT, KEYEVENTF_KEYUP);
		SendInput(Count, Input, sizeof(INPUT));
		Sleep(ClickWait);
	}
}

HWND GetDefViewWindowHandle()
{
	HWND hwnd = NULL;
	HWND hwndProgman;

	hwndProgman = FindWindowEx(NULL, NULL, TEXT("Progman"), TEXT("Program Manager"));
	if(hwndProgman)
	{
		HWND hwndDefView;

		hwndDefView = FindWindowEx(hwndProgman, NULL, TEXT("SHELLDLL_DefView"), NULL);
		if(hwndDefView)
		{
			hwnd = hwndDefView;
		}
		else
		{
			HWND hWorkerW = NULL;

			hWorkerW = FindWindowEx(NULL, NULL, TEXT("WorkerW"), NULL);
			while(hWorkerW!=NULL)
			{
				TCHAR szFileName[MAX_PATH];

				GetFileNameFromHwnd(hWorkerW, szFileName, MAX_PATH);
				if( !lstrcmpi(PathFindFileName(szFileName), TEXT("explorer.exe")) )
				{
					hwndDefView = FindWindowEx(hWorkerW, NULL, TEXT("SHELLDLL_DefView"), NULL);
					if(hwndDefView)
					{
						hwnd = hwndDefView;
						break;
					}
				}
				hWorkerW = FindWindowEx(NULL, hWorkerW, TEXT("WorkerW"), NULL);
			}
		}
	}
	return hwnd;
}

HWND GetDesktopWindowHandle()
{
	HWND hwnd = NULL;
	HWND hwndDefView;

	hwndDefView = GetDefViewWindowHandle();
	if(hwndDefView)
	{
		hwnd = FindWindowEx(hwndDefView, NULL, TEXT("SysListView32"), NULL);
		if(hwnd)
		{
			if( !(GetWindowLongPtr(hwnd, GWL_STYLE) & WS_VISIBLE) )
			{
				hwnd = FindWindowEx(hwndDefView, NULL, TEXT("Internet Explorer_Server"), NULL);
				if(hwnd==NULL)
				{
					hwnd = hwndDefView;
				}
			}
		}
	}
	return hwnd;
}

//診断のために、ファイル名が一致したターゲットごとの結果を残す
typedef struct tagTARGETCHECK {
	int Index;
	BOOL ClassName, ControlID, WindowTitle;	//条件に合ったか
}TARGETCHECK;

//Checksを指定すると、見つかった後のターゲットも調べて結果を入れる
int SearchTarget(HWND hWnd, BOOL CornerMouse, std::vector<TARGETCHECK>* Checks = NULL)
{
	int FoundTargetNumber = -1;
	TCHAR ExePath[_MAX_PATH + 1];
	TCHAR FilePath[_MAX_PATH + 1];
	TCHAR drive[_MAX_DRIVE + 1];
	TCHAR dir[_MAX_DIR + 1];
	TCHAR fname[_MAX_FNAME + 1];
	TCHAR fext[_MAX_EXT + 1];
	TCHAR FileName[_MAX_PATH + 1];
	int i = 0;
	BOOL FileNameFlag, ClassNameFlag, TargetIDFlag, WindowTitleFlag;

	GetModuleFileName(NULL, ExePath, _MAX_PATH);

	if(!GetFileNameFromHwnd(hWnd, FilePath, _MAX_PATH))
		return -1;

	if(lstrcmp(FilePath, ExePath) == 0)
		return -1;

	_tsplitpath_s( FilePath, drive, _MAX_DRIVE, dir, _MAX_DIR, fname, _MAX_FNAME, fext, _MAX_EXT );
	CopyText(FileName, PathFindFileName(FilePath));

	while(i < (int)Target.size() && (FoundTargetNumber == -1 || Checks))
	{
		FileNameFlag = TRUE;
		ClassNameFlag = TRUE;
		TargetIDFlag = TRUE;
		WindowTitleFlag = TRUE;

		if(Target[i].FileName[0])
		{
			if(lstrcmpi(Target[i].FileName, TEXT("Desktop")) == 0)
			{
				if( hWnd == NULL || hWnd != GetDesktopWindowHandle() )
				{
					FileNameFlag = FALSE;
				}
			}
			else
			{
				TCHAR Tdrive[_MAX_DRIVE + 1];
				TCHAR Tdir[_MAX_DIR + 1];
				TCHAR Tfname[_MAX_FNAME + 1];
				TCHAR Tfext[_MAX_EXT + 1];

				_tsplitpath_s( Target[i].FileName, Tdrive, _MAX_DRIVE, Tdir, _MAX_DIR, Tfname, _MAX_FNAME, Tfext, _MAX_EXT );
				if(!((!Tdrive[0] || !lstrcmpi(Tdrive, drive)) &&
					(!Tdir[0] || !lstrcmpi(Tdir, dir)) &&
					(!lstrcmpi(Tfname, fname) && !lstrcmpi(Tfext, fext))))
				{
					FileNameFlag = FALSE;
				}
			}
		}

		if(Target[i].ClassName[0])
		{
			if(CornerMouse == FALSE)
			{
				if(lstrcmpi(Target[i].ClassName, TEXT("HitTestCaptionBar")) == 0)
				{
					switch(GetTargetHitTestCode())
					{
					case HTCAPTION:
						break;
					default:
						ClassNameFlag = FALSE;
						break;
					}
				}
				else if(lstrcmpi(Target[i].ClassName, TEXT("HitTestScrollBar")) == 0)
				{
					switch(GetTargetHitTestCode())
					{
					case HTHSCROLL:
					case HTVSCROLL:
						break;
					default:
						ClassNameFlag = FALSE;
						break;
					}
				}
				else if(lstrcmpi(Target[i].ClassName, TEXT("HitTestBorder")) == 0)
				{
					switch(GetTargetHitTestCode())
					{
					case HTBORDER:
					case HTBOTTOM:
					case HTBOTTOMLEFT:
					case HTBOTTOMRIGHT:
					case HTLEFT:
					case HTRIGHT:
					case HTTOP:
					case HTTOPLEFT:
					case HTTOPRIGHT:
						break;
					default:
						ClassNameFlag = FALSE;
						break;
					}
				}
				else if(lstrcmpi(Target[i].ClassName, TEXT("HitTestMenu")) == 0)
				{
					switch(GetTargetHitTestCode())
					{
					case HTMENU:
						break;
					default:
						ClassNameFlag = FALSE;
						break;
					}
				}
				else if(lstrcmpi(Target[i].ClassName, TEXT("HitTestListViewIcon")) == 0)
				{
					POINT pt;
					HWND hwnd;
					LVHITTESTINFO info = {0};

					GetCursorPos(&pt);
					hwnd = WindowFromPoint(pt);
					ScreenToClient(hwnd, &pt);
					info.pt = pt;
					_ListView_HitTest(hwnd, &info);

					switch(info.flags)
					{
					case LVHT_ONITEMICON:
					case LVHT_ONITEMLABEL:
					case LVHT_ONITEMSTATEICON:
						break;
					default:
						ClassNameFlag = FALSE;
						break;
					}
				}
				else if(lstrcmpi(Target[i].ClassName, TEXT("HitTestTreeViewIcon")) == 0)
				{
					POINT pt;
					HWND hwnd;
					TVHITTESTINFO ht = {0};

					GetCursorPos(&pt);
					hwnd = WindowFromPoint(pt);
					ScreenToClient(hwnd, &pt);
					ht.pt = pt;
					_TreeView_HitTest(hwnd, &ht);

					switch(ht.flags)
					{
					case TVHT_ONITEMICON:
					case TVHT_ONITEMLABEL:
					case TVHT_ONITEMSTATEICON:
						break;
					default:
						ClassNameFlag = FALSE;
						break;
					}
				}
				else if(lstrcmpi(Target[i].ClassName, TEXT("HitTestSystemMenuButton")) == 0)
				{
					switch(GetTargetHitTestCode())
					{
					case HTSYSMENU:
						break;
					default:
						ClassNameFlag = FALSE;
						break;
					}
				}
				else if(lstrcmpi(Target[i].ClassName, TEXT("HitTestMinButton")) == 0)
				{
					switch(GetTargetHitTestCode())
					{
					case HTMINBUTTON:
						break;
					default:
						ClassNameFlag = FALSE;
						break;
					}
				}
				else if(lstrcmpi(Target[i].ClassName, TEXT("HitTestMaxButton")) == 0)
				{
					switch(GetTargetHitTestCode())
					{
					case HTMAXBUTTON:
						break;
					default:
						ClassNameFlag = FALSE;
						break;
					}
				}
				else if(lstrcmpi(Target[i].ClassName, TEXT("HitTestCloseButton")) == 0)
				{
					switch(GetTargetHitTestCode())
					{
					case HTCLOSE:
						break;
					default:
						ClassNameFlag = FALSE;
						break;
					}
				}
				else
				{
					TCHAR TClassName[_MAX_PATH + 1] = TEXT("");
					GetClassName(hWnd, TClassName, MAX_CLASSNAME);
					if(lstrcmpi(TClassName, Target[i].ClassName) != 0)
						ClassNameFlag = FALSE;
				}
			}
			else
			{
				ClassNameFlag = FALSE;
			}
		}

		if(Target[i].ControlID[0])
		{
			if(CornerMouse == FALSE)
			{
				LONG_PTR TargetID = 0;
				SetLastError(0);
				TargetID = GetWindowLongPtr(hWnd, GWLP_ID);
				if(TargetID != StrToInt(Target[i].ControlID) || GetLastError())
					TargetIDFlag = FALSE;
			}
			else
			{
				TargetIDFlag = FALSE;
			}
		}

		if(Target[i].WindowTitle[0])
		{
			if(CornerMouse == FALSE)
			{
				TCHAR WindowTitle[256] = TEXT("");
				GetWindowText(GetAncestor(hWnd, GA_ROOT), WindowTitle, 256);
				if(StrStrI(WindowTitle, Target[i].WindowTitle) == NULL)	//部分一致
					WindowTitleFlag = FALSE;
			}
			else
			{
				WindowTitleFlag = FALSE;
			}
		}

		if(FoundTargetNumber == -1 && FileNameFlag == TRUE && ClassNameFlag == TRUE && TargetIDFlag == TRUE && WindowTitleFlag == TRUE)
			FoundTargetNumber = i;
		if(Checks && FileNameFlag)
		{
			TARGETCHECK Check = {i, ClassNameFlag, TargetIDFlag, WindowTitleFlag};
			Checks->push_back(Check);
		}
		i ++;
	}

	if(FoundTargetNumber == -1)
		FoundTargetNumber = (int)Target.size();

	return FoundTargetNumber;
}
//継承するターゲットの番号を取得する
void GetThruNumber(int TargetLocate, int *TargetNumber)
{
	int i, j;

	TargetNumber[0] = TargetLocate;

	for(i=1;i<=MAX_TARGET_THRU;i++)
	{
		if(TargetNumber[i-1] < (int)Target.size() && TargetNumber[i-1] >= 0)
		{
			switch(Target[TargetNumber[i-1]].DefaultThru)
			{
			case -1:
				TargetNumber[i] = -1;
				break;
			case 0:
				TargetNumber[i] = (int)Target.size();
				break;
			default:
				TargetNumber[i] = -1;	//継承先がない
				for(j=0;j<(int)Target.size();j++)
				{
					if(Target[TargetNumber[i-1]].DefaultThru == Target[j].Number)
						TargetNumber[i] = j;
				}
				for(j=0;j<i;j++)
				{
					if(TargetNumber[j] == TargetNumber[i])	//継承が循環している
						TargetNumber[i] = -1;
				}
				break;
			}
		}
		else
		{
			TargetNumber[i] = -1;
		}
	}
}

int SearchAction(int FoundTargetNumber, int SearchCode)
{
	int i, j, k, l;
	int FoundActionNumber = -1;
	int TargetNumber[MAX_TARGET_THRU + 1];

	if(FoundTargetNumber == -1)
		return -1;

	GetThruNumber(FoundTargetNumber, TargetNumber);

	switch(SearchCode)
	{
	case 0:
		for(i=0;i<=MAX_TARGET_THRU;i++)
		{
			if(TargetNumber[i] >= 0 && FoundActionNumber < 0)
			{
				j = 0;
				while(j <= (int)Action.size()-1 && FoundActionNumber < 0 && TargetNumber[i] >= 0)
				{
					if(((TargetNumber[i] < (int)Target.size() && Action[j].TargetNumber == Target[TargetNumber[i]].Number) ||
						(TargetNumber[i] == (int)Target.size() && Action[j].TargetNumber == 0)) &&
						Action[j].Button == Gesture.Button &&
						(Action[j].Modifier & MODIFIER_DISABLE || Action[j].Modifier == Gesture.Modifier))
					{
						if(Action[j].Repeat > 0)
						{
							FoundActionNumber = j;
							for(k=i-1;k>=0;k--)
							{
								if(TargetNumber[k] >= 0 && FoundActionNumber >= 0)
								{
									for(l=0;l<(int)Action.size();l++)
									{
										if(Action[l].TargetNumber == Target[TargetNumber[k]].Number &&
											Action[l].Button == Action[j].Button &&
											Action[l].Modifier == Action[j].Modifier &&
											Action[l].Move[0] == Action[j].Move[0] &&
											Action[l].Move[1] == Action[j].Move[1] &&
											Action[l].Move[2] == Action[j].Move[2] &&
											Action[l].Move[3] == Action[j].Move[3] &&
											Action[l].Move[4] == Action[j].Move[4] &&
											Action[l].Move[5] == Action[j].Move[5] &&
											Action[l].Move[6] == Action[j].Move[6] &&
											Action[l].Move[7] == Action[j].Move[7] &&
											Action[l].Move[8] == Action[j].Move[8] &&
											Action[l].Move[9] == Action[j].Move[9] &&
											Action[l].Repeat == 0)
										{
											FoundActionNumber = -1;
										}
									}
								}
							}
						}
					}
					j ++;
				}
			}
		}
		break;
	case 1:
		for(i=0;i<=MAX_TARGET_THRU;i++)
		{
			if(TargetNumber[i] >= 0 && FoundActionNumber < 0)
			{
				j = 0;
				while(j <= (int)Action.size()-1 && FoundActionNumber < 0 && TargetNumber[i] >= 0)
				{
					if(((TargetNumber[i] < (int)Target.size() && Action[j].TargetNumber == Target[TargetNumber[i]].Number) ||
						(TargetNumber[i] == (int)Target.size() && Action[j].TargetNumber == 0)) &&
						Action[j].Button == Gesture.Button &&
						(Action[j].Modifier & MODIFIER_DISABLE || Action[j].Modifier == Gesture.Modifier))
					{
						if(Action[j].Move[0] == Gesture.Move[0] &&
							Action[j].Move[1] == Gesture.Move[1] &&
							Action[j].Move[2] == Gesture.Move[2] &&
							Action[j].Move[3] == Gesture.Move[3] &&
							Action[j].Move[4] == Gesture.Move[4] &&
							Action[j].Move[5] == Gesture.Move[5] &&
							Action[j].Move[6] == Gesture.Move[6] &&
							Action[j].Move[7] == Gesture.Move[7] &&
							Action[j].Move[8] == Gesture.Move[8] &&
							Action[j].Move[9] == Gesture.Move[9])
						{
							FoundActionNumber = j;
						}
					}
					j ++;
				}
			}
		}
		break;
	case 2://ボタンクリックのみ以外のアクションがないか検索
		for(i=0;i<=MAX_TARGET_THRU;i++)
		{
			if(TargetNumber[i] >= 0 && FoundActionNumber < 0)
			{
				j = 0;
				while(j <= (int)Action.size()-1 && FoundActionNumber < 0 && TargetNumber[i] >= 0)
				{
					if(((TargetNumber[i] < (int)Target.size() && Action[j].TargetNumber == Target[TargetNumber[i]].Number) ||
						(TargetNumber[i] == (int)Target.size() && Action[j].TargetNumber == 0)) &&
						Action[j].Button == Gesture.Button &&
						(Action[j].Modifier & MODIFIER_DISABLE || Action[j].Modifier == Gesture.Modifier))
					{
						if(Action[j].Move[0] != 0 && Action[j].Repeat > 0)
						{
							FoundActionNumber = j;
							for(k=i-1;k>=0;k--)
							{
								if(TargetNumber[k] >= 0 && FoundActionNumber >= 0)
								{
									for(l=0;l<(int)Action.size();l++)
									{
										if(Action[l].TargetNumber == Target[TargetNumber[k]].Number &&
											Action[l].Button == Action[j].Button &&
											Action[l].Modifier == Action[j].Modifier &&
											Action[l].Move[0] == Action[j].Move[0] &&
											Action[l].Move[1] == Action[j].Move[1] &&
											Action[l].Move[2] == Action[j].Move[2] &&
											Action[l].Move[3] == Action[j].Move[3] &&
											Action[l].Move[4] == Action[j].Move[4] &&
											Action[l].Move[5] == Action[j].Move[5] &&
											Action[l].Move[6] == Action[j].Move[6] &&
											Action[l].Move[7] == Action[j].Move[7] &&
											Action[l].Move[8] == Action[j].Move[8] &&
											Action[l].Move[9] == Action[j].Move[9] &&
											Action[l].Repeat == 0)
										{
											FoundActionNumber = -1;
										}
									}
								}
							}
						}
					}
					j ++;
				}
			}
		}
		break;
	}
	return FoundActionNumber;
}

//Level: ここまでに決まった動きの数、FirstMove: 最初の動き
BYTE GetGestureMove(int PosDiffx, int PosDiffy, int Level, int FirstMove)
{
	int RealMove;

	if(GestureDirection == -4 && Level > 0)
	{
		switch(FirstMove)
		{
		case MOVE_UP:
		case MOVE_DOWN:
		case MOVE_LEFT:
		case MOVE_RIGHT:
			if(abs(PosDiffx) < abs(PosDiffy))
				RealMove = (PosDiffy<0) ? MOVE_UP : MOVE_DOWN;
			else
				RealMove = (PosDiffx<0) ? MOVE_LEFT : MOVE_RIGHT;
			break;
		case MOVE_UPLEFT:
		case MOVE_UPRIGHT:
		case MOVE_DOWNLEFT:
		case MOVE_DOWNRIGHT:
			if(PosDiffy < 0)
				RealMove = (PosDiffx<0) ? MOVE_UPLEFT : MOVE_UPRIGHT;
			else
				RealMove = (PosDiffx<0) ? MOVE_DOWNLEFT : MOVE_DOWNRIGHT;
			break;
		}
	}
	else
	{
		if(abs(PosDiffx) < abs(PosDiffy))
		{
			if((GestureDirection == 8 || GestureDirection == -4 || (GestureDirection == -8 && Level <= 1)) && abs(PosDiffx) > abs(PosDiffy) / 2)
			{
				if(PosDiffy < 0)
				{
					RealMove = (PosDiffx<0) ? MOVE_UPLEFT : MOVE_UPRIGHT;
					if(GestureDirection == -8 && Level == 1 && FirstMove != RealMove)
						RealMove = MOVE_UP;
				}
				else
				{
					RealMove = (PosDiffx<0) ? MOVE_DOWNLEFT : MOVE_DOWNRIGHT;
					if(GestureDirection == -8 && Level == 1 && FirstMove != RealMove)
						RealMove = MOVE_DOWN;
				}
			}
			else
			{
				RealMove = (PosDiffy<0) ? MOVE_UP : MOVE_DOWN;
			}
		}
		else
		{
			if((GestureDirection == 8 || GestureDirection == -4 || (GestureDirection == -8 && Level <= 1)) && abs(PosDiffx) / 2 < abs(PosDiffy))
			{
				if(PosDiffx < 0)
				{
					RealMove = (PosDiffy<0) ? MOVE_UPLEFT : MOVE_DOWNLEFT;
					if(GestureDirection == -8 && Level == 1 && FirstMove != RealMove)
						RealMove = MOVE_LEFT;
				}
				else
				{
					RealMove = (PosDiffy<0) ? MOVE_UPRIGHT : MOVE_DOWNRIGHT;
					if(GestureDirection == -8 && Level == 1 && FirstMove != RealMove)
						RealMove = MOVE_RIGHT;
				}
			}
			else
			{
				RealMove = (PosDiffx<0) ? MOVE_LEFT : MOVE_RIGHT;
			}
		}
	}
	return RealMove;
}

void MyTaskTray(HWND hWnd)
{
	static NOTIFYICONDATA ni = {0};
	static HICON hIcon = NULL;

	if(hWnd != NULL)
	{
		HICON hOldIcon = hIcon;
		UINT dpiX = 96, dpiY = 96;
		POINT Origin = {0, 0};

		//主モニターの拡大率に合う大きさを選ぶ。拡大率が変わるとTaskbarCreatedが届き、ここで読み直す
		GetDpiForMonitor(MonitorFromPoint(Origin, MONITOR_DEFAULTTOPRIMARY), MDT_EFFECTIVE_DPI, &dpiX, &dpiY);
		//共有(LR_SHARED)にすると、大きさが違っても最初に読んだものが返る
		hIcon = (HICON)LoadImage(hInstance, MAKEINTRESOURCE(IDI_ICON2), IMAGE_ICON,
			GetSystemMetricsForDpi(SM_CXSMICON, dpiX), GetSystemMetricsForDpi(SM_CYSMICON, dpiX), 0);
		ni.cbSize = sizeof(NOTIFYICONDATA);
		ni.hWnd = hWnd;
		ni.uID = ID_MYTRAY;
		ni.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
		ni.uCallbackMessage = MYMSG_TRAY;
		ni.hIcon = hIcon;
		CopyTextN(ni.szTip, IsElevated() ? OPENMAUSUJI_VERSION TEXT(" (管理者)") : OPENMAUSUJI_VERSION, 64);

		//http://support.microsoft.com/kb/418138/ja
		//ここで待つとマウスも止まるので、少し後にやり直す
		static int nRetry = 0;
		if(Shell_NotifyIcon(NIM_ADD, &ni))
		{
			nRetry = 0;
		}
		else
		{
			BOOL bTimeout = GetLastError() == ERROR_TIMEOUT;

			if(!Shell_NotifyIcon(NIM_MODIFY, &ni) && bTimeout && nRetry < 30)	//既に出ているときは、絵だけを差し替える
			{
				nRetry++;
				SetTimer(hWnd, ID_TRAYTIMER, 1000, NULL);
			}
			else
				nRetry = 0;
		}
		if(hOldIcon)
			DestroyIcon(hOldIcon);
	}
	else
	{
		Shell_NotifyIcon(NIM_DELETE, &ni);
		if(hIcon)
			DestroyIcon(hIcon);
		hIcon = NULL;
	}
}

void NaviRefresh(HWND hWnd)
{
	HDC hdc;
	HGDIOBJ obj;
	SIZE size = {0, 0};
	RECT rect;
	POINT apos;
	TCHAR NaviString[50 + MAX_COMMENT + 1];
	int x, y, width, height;

	if(NaviType == NaviTypeFixed || NaviType == NaviTypeFloat)
	{
		KillTimer(hWnd, ID_NAVITIMER);
		NaviDrawFlag = TRUE;

		//幅と高さ
		if(lstrlen(CommentString) > 0)
			StringCchPrintf(NaviString, ARRAYSIZE(NaviString), TEXT("%s %s"), GestureString, CommentString);
		else
			CopyTextN(NaviString, GestureString, ARRAYSIZE(NaviString));
		if(lstrlen(NaviString)>0)	//表示する文字列がある
		{
			hdc = GetDC(NULL);
			obj = SelectObject(hdc, hFont);
			GetTextExtentPoint32(hdc, NaviString, lstrlen(NaviString), &size);
			SelectObject(hdc, obj);
			ReleaseDC(NULL, hdc);
			if(NaviWidth == 0)	//幅は可変
				width = size.cx + 7;
			else
				width = NaviWidth;
			width = min(width, GetSystemMetrics(SM_CXSCREEN));
			height = min(size.cy+4, GetSystemMetrics(SM_CYSCREEN));
		}
		else
		{
			width = 0;
			height = 0;
		}
		//位置
		GetWindowRect(hwndNavi, &rect);
		x = rect.left;
		y = rect.top;
		if(NaviType == NaviTypeFloat)
		{
			GetCursorPos(&apos);
			if(apos.x + TipLocate.x + width > GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN))
				x = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) - width;
			else
				x = apos.x + TipLocate.x;
			if(apos.y + TipLocate.y + height > GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN))
				y = GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN) - height;
			else
				y = apos.y + TipLocate.y;
		}
		//移動と表示
		MoveWindow(hwndNavi, x, y, width, height, TRUE);
		ShowWindow(hwndNavi, SW_SHOWNA);
		InvalidateRect(hwndNavi, NULL, TRUE);
	}
}

void ShowMauSujiNavi(HWND hWnd, BOOL Param)
{
	if(Param)
	{
		NaviRefresh(hWnd);
	}
	else
	{
		if(NaviType == NaviTypeFixed)
			GetWindowPosition(hwndNavi, &MauSujiNavi);
		ShowWindow(hwndNavi, SW_HIDE);
	}
}

void NaviDeleteProc(HWND hwnd, UINT id)
{
	CopyTextN(GestureString, NaviTitle, ARRAYSIZE(GestureString));
	CopyText(CommentString, TEXT(""));
	if(PopupFlag == FALSE)
	{
		switch(NaviType)
		{
		case NaviTypeFixed:
			NaviRefresh(hwnd);
			break;
		case NaviTypeFloat:
			ShowMauSujiNavi(hwnd, FALSE);
			break;
		}
	}
	KillTimer(hwnd, ID_NAVITIMER);
	NaviDrawFlag = FALSE;
}

void NaviEditRefresh(HWND hWnd)
{
	switch(NaviType)
	{
	case NaviTypeFixed:
		CopyTextN(GestureString, NaviTitle, ARRAYSIZE(GestureString));
		CopyText(CommentString, TEXT(""));
		NaviRefresh(hWnd);
		break;
	case NaviTypeFloat:
		NaviRefresh(hWnd);
		SetTimer(hWnd, ID_NAVITIMER, NaviDeleteTime, NULL);
		break;
	}
}

void NaviPaint(HWND hWnd)
{
	HDC hdc;
	PAINTSTRUCT ps;
	RECT rc;
	HBRUSH hBrush;
	HGDIOBJ obj;
	SIZE size = {0, 0};
	TCHAR NaviString[50 + MAX_COMMENT + 1];

	hdc = BeginPaint(hWnd, &ps);

	//枠と背景を描画
	GetClientRect(hWnd, &rc);

	hBrush = CreateSolidBrush(FrameColor);
	FillRect(hdc, &rc, hBrush);
	DeleteObject(hBrush);

	InflateRect(&rc, -1, -1);

	hBrush = CreateSolidBrush(BackColor);
	FillRect(hdc, &rc, hBrush);
	DeleteObject(hBrush);

	SetBkMode(hdc, TRANSPARENT);
	obj = SelectObject(hdc, hFont);

	//ジェスチャー文字列を描画
	SetTextColor(hdc, MainColor);
	TextOut(hdc, 4, 2, GestureString, lstrlen(GestureString));

	//コメント文字列があったらコメント文字列を描画
	if(lstrlen(CommentString) > 0)
	{
		StringCchPrintf(NaviString, ARRAYSIZE(NaviString), TEXT(" %s"), CommentString);
		GetTextExtentPoint32(hdc, GestureString, lstrlen(GestureString), &size);
		if(Gesture.Level >= 0 && Gesture.Level <= MAX_GESTURE_LEVEL &&
			Gesture.Move[0] != BUTTON_L && Gesture.Move[0] != BUTTON_M && Gesture.Move[0] != BUTTON_R &&
			Gesture.Move[0] != BUTTON_X1 && Gesture.Move[0] != BUTTON_X2 && ClickOnlyFlag == FALSE &&
			Gesture.Move[0] != WHEEL_UP && Gesture.Move[0] != WHEEL_DOWN && Gesture.Move[0] != WHEEL_LEFT && Gesture.Move[0] != WHEEL_RIGHT)
		{
			SetTextColor(hdc, SubColor);
		}
		TextOut(hdc, 4 + size.cx, 2, NaviString, lstrlen(NaviString));
	}

	SelectObject(hdc, obj);

	EndPaint(hWnd, &ps);
}

LRESULT CALLBACK WndProcNavi(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static HWND hwndMain = NULL;

	switch(msg)
	{
	case WM_CREATE:
		hwndMain =(HWND)((LPCREATESTRUCT)lParam)->lpCreateParams;
		break;
	case WM_PAINT:
		NaviPaint(hwnd);
		break;
	case WM_NCHITTEST:
		wParam = DefWindowProc(hwnd, msg, wParam, lParam);
		if(wParam==HTCLIENT)
			return HTCAPTION;
		return wParam;
	case WM_NCRBUTTONUP:
	case WM_RBUTTONUP:
		SendMessage(hwndMain, msg, wParam, lParam);
		break;
	default:
		return DefWindowProc(hwnd, msg, wParam, lParam);
	}
	return 0;
}

void UnShadeWindowAll()
{
	std::vector<SHADEWINDOW>::iterator it;

	it = shadewindowlist.begin();
	while( it != shadewindowlist.end() )
	{
		//シェード終了。応答しないウィンドウを待たない。応答が戻ったときに、元の大きさになる
		SetWindowPos(it->hwnd, NULL, NULL, NULL, it->rect.right-it->rect.left, it->rect.bottom-it->rect.top, SWP_SHOWWINDOW|SWP_NOMOVE|SWP_NOZORDER|SWP_ASYNCWINDOWPOS);
		if(it->bMaximize)
			PostMessage(it->hwnd, WM_SYSCOMMAND, SC_MAXIMIZE, 0);	//最大化する
		it++;
	}
}

void SetShadeWindow(HWND hwnd)
{
	std::vector<SHADEWINDOW>::iterator it;
	SHADEWINDOW shadewindow;

	it = shadewindowlist.begin();
	while( it != shadewindowlist.end() )
	{
		if(hwnd == it->hwnd)
		{
			//シェード終了
			SetWindowPos(it->hwnd, NULL, NULL, NULL, it->rect.right-it->rect.left, it->rect.bottom-it->rect.top, SWP_SHOWWINDOW|SWP_NOMOVE|SWP_NOZORDER);
			if(it->bMaximize)
				SendMessage(it->hwnd, WM_SYSCOMMAND, SC_MAXIMIZE, 0);	//最大化する
			shadewindowlist.erase(it);	//削除
			return;
		}
		it++;
	}

	//シェードする
	shadewindow.hwnd = hwnd;
	shadewindow.bMaximize = GetWindowLongPtr(hwnd, GWL_STYLE) & WS_MAXIMIZE;
	if(shadewindow.bMaximize)
		SendMessage(hwnd, WM_SYSCOMMAND, SC_RESTORE, 0);	//最大化していたら元のサイズに戻す
	GetWindowRect(hwnd, &shadewindow.rect);
	SetWindowPos(hwnd, NULL, NULL, NULL, shadewindow.rect.right-shadewindow.rect.left, GetSystemMetrics(SM_CYCAPTION) + (GetSystemMetrics(SM_CYFRAME) * 2), SWP_SHOWWINDOW|SWP_NOMOVE|SWP_NOZORDER);
	shadewindowlist.push_back(shadewindow);	//追加
}

LRESULT CALLBACK LowLevelMouseHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
	PMSLLHOOKSTRUCT mousehooks = (PMSLLHOOKSTRUCT)lParam;

	if(nCode==HC_ACTION)
	{
		switch(WindowHook)
		{
		case 1:
			if(wParam==WM_LBUTTONDOWN || wParam==WM_NCLBUTTONDOWN)
			{
				LONG_PTR TempID;

				WindowHook = 0;
				GetFileNameFromHwnd(WindowFromPoint(mousehooks->pt), TargetPath,_MAX_PATH);
				GetClassName(WindowFromPoint(mousehooks->pt), TargetClass, MAX_CLASSNAME);
				SetLastError(0);
				TempID = GetWindowLongPtr(WindowFromPoint(mousehooks->pt), GWLP_ID);
				if(!GetLastError())
					FormatText(TargetID, TEXT("%d"), GetWindowLongPtr(WindowFromPoint(mousehooks->pt), GWLP_ID));
				else
					CopyText(TargetID, TEXT("\0"));
				GetWindowText(GetAncestor(WindowFromPoint(mousehooks->pt), GA_ROOT), TargetTitle, 256);
				PostMessage(CallDlg1, MAUHOOK_MSG, 0, 0);
			}
			break;
		case 2:
			if(wParam==WM_LBUTTONDOWN && GetTargetHitTestCode()==HTCAPTION)
			{
				RECT TargetRect;
				TCHAR buffer[20];

				WindowHook = 0;
				GetWindowRect(GetRootWindow(WindowFromPoint(mousehooks->pt)), &TargetRect);
				FormatText(buffer, TEXT("%d"), TargetRect.right - TargetRect.left);
				SendMessage(CallDlg1, WM_SETTEXT, 0, (LPARAM)buffer);
				FormatText(buffer, TEXT("%d"), TargetRect.bottom - TargetRect.top);
				SendMessage(CallDlg2, WM_SETTEXT, 0, (LPARAM)buffer);
			}
			break;
		case 3:
			if(wParam==WM_LBUTTONDOWN && GetTargetHitTestCode()==HTCAPTION)
			{
				RECT TargetRect;
				TCHAR buffer[20];

				WindowHook = 0;
				GetWindowRect(GetRootWindow(WindowFromPoint(mousehooks->pt)), &TargetRect);
				FormatText(buffer, TEXT("%d"), TargetRect.left);
				SendMessage(CallDlg1, WM_SETTEXT, 0, (LPARAM)buffer);
				FormatText(buffer, TEXT("%d"), TargetRect.top);
				SendMessage(CallDlg2, WM_SETTEXT, 0, (LPARAM)buffer);
			}
			break;
		case 4:
			if(wParam==WM_RBUTTONDOWN || wParam==WM_NCRBUTTONDOWN)
			{
				RECT TargetRect;
				TCHAR buffer[20];

				WindowHook = 0;
				GetWindowRect(GetRootWindow(WindowFromPoint(mousehooks->pt)), &TargetRect);
				FormatText(buffer, TEXT("%d"), mousehooks->pt.x - TargetRect.left);
				SendMessage(CallDlg1, WM_SETTEXT, 0, (LPARAM)buffer);
				FormatText(buffer, TEXT("%d"), mousehooks->pt.y - TargetRect.top);
				SendMessage(CallDlg2, WM_SETTEXT, 0, (LPARAM)buffer);
			}
			break;
		}
	}
	return CallNextHookEx(hHookMouse, nCode, wParam, lParam);
}

void SetWindowHook(HWND hDlg1, HWND hDlg2, int HookType)
{
	if(hHookMouse)	//取得のボタンを続けて押した
		UnhookWindowsHookEx(hHookMouse);
	hHookMouse = SetWindowsHookEx(WH_MOUSE_LL, LowLevelMouseHookProc, GetModuleHandle(NULL), 0);
	if(WindowHook == 0)
	{
		WindowHook = HookType;
		CallDlg1 = hDlg1;
		CallDlg2 = hDlg2;
	}
}

void WindowUnHook(void)
{
	if(hHookMouse)
		UnhookWindowsHookEx(hHookMouse);
	hHookMouse = NULL;
	WindowHook = 0;
}

void GetFileName(TCHAR (&FileName)[_MAX_PATH + 1], TCHAR (&ClassName)[MAX_CLASSNAME + 1], TCHAR (&ControlID)[MAX_CLASSNAME + 1], TCHAR (&Title)[256])
{
	CopyText(FileName, TargetPath);
	CopyText(ClassName, TargetClass);
	CopyText(ControlID, TargetID);
	CopyText(Title, TargetTitle);
}

BOOL CALLBACK SearchCommandTargetProc(HWND hWnd, LPARAM lParam)
{
	TCHAR ClassName[MAX_CLASSNAME + 1];
	SEARCHCHILDINFO *TargetInfo;
	TargetInfo = (SEARCHCHILDINFO *)lParam;
	int ClassFlag = 0x00000000;
	TCHAR WindowTitle[256];

	if(TargetInfo->ClassFlag & 0x00000001)
	{
		ClassName[0] = 0;
		GetClassName(hWnd, ClassName, MAX_CLASSNAME);
		if(lstrcmpi(TargetInfo->ClassName, ClassName) == 0)
			ClassFlag = ClassFlag | 0x00000001;
	}
	if(TargetInfo->ClassFlag & 0x00000002)
	{
		SetLastError(0);
		if(GetWindowLongPtr(hWnd, GWLP_ID) == TargetInfo->ControlID && !GetLastError())
			ClassFlag = ClassFlag | 0x00000002;
	}
	if(TargetInfo->ClassFlag & 0x00000004)
	{
		GetWindowText(hWnd, WindowTitle, 256);
		if(lstrcmpi(TargetInfo->WindowTitle, WindowTitle) == 0)
			ClassFlag = ClassFlag | 0x00000004;
	}
	if(TargetInfo->ClassFlag == ClassFlag)
	{
		TargetInfo->hwTarget = hWnd;
	}
	return !TargetInfo->hwTarget;
}

HWND SearchCommandTarget(const TARGETWINDOW* CommandTarget)
{
	TCHAR FilePath[_MAX_PATH + 1];
	TCHAR drive[_MAX_DRIVE + 1], Tdrive[_MAX_DRIVE + 1];
	TCHAR dir[_MAX_DIR + 1], Tdir[_MAX_DIR + 1];
	TCHAR fname[_MAX_FNAME + 1], Tfname[_MAX_FNAME + 1];
	TCHAR fext[_MAX_EXT + 1], Tfext[_MAX_EXT + 1];
	TCHAR TFileName[_MAX_PATH + 1];
	HWND hWnd;
	SEARCHCHILDINFO TargetInfo = {0, NULL, TEXT(""), 0, TEXT("")};

	CopyText(TFileName, CommandTarget->FileName);
	_tsplitpath_s( TFileName, Tdrive, _MAX_DRIVE, Tdir, _MAX_DIR, Tfname, _MAX_FNAME, Tfext, _MAX_EXT );
	if(CommandTarget->ClassName[0])
	{
		CopyText(TargetInfo.ClassName, CommandTarget->ClassName);
		TargetInfo.ClassFlag = TargetInfo.ClassFlag | 0x00000001;
	}
	if(CommandTarget->ControlID[0])
	{
		TargetInfo.ControlID = StrToInt(CommandTarget->ControlID);
		TargetInfo.ClassFlag = TargetInfo.ClassFlag | 0x00000002;
	}
	if(CommandTarget->WindowTitle[0])
	{
		CopyText(TargetInfo.WindowTitle, CommandTarget->WindowTitle);
		TargetInfo.ClassFlag = TargetInfo.ClassFlag | 0x00000004;
	}

	if(TFileName[0])
	{
		if(lstrcmpi(TFileName, TEXT("Desktop")) == 0)
		{
			TargetInfo.hwTarget = GetDesktopWindowHandle();
		}
		else
		{
			hWnd = GetTopWindow(NULL);
			while(TargetInfo.hwTarget == NULL && hWnd != NULL)
			{
				GetFileNameFromHwnd(hWnd, FilePath, _MAX_PATH);
				_tsplitpath_s( FilePath, drive, _MAX_DRIVE, dir, _MAX_DIR, fname, _MAX_FNAME, fext, _MAX_EXT );
				if((!Tdrive[0] || !lstrcmpi(Tdrive, drive)) &&
					(!Tdir[0] || !lstrcmpi(Tdir, dir)) &&
					(!lstrcmpi(Tfname, fname) && !lstrcmpi(Tfext, fext)) &&
					GetParent(hWnd) == NULL)
				{
					if(TargetInfo.ClassFlag != 0)
						EnumChildWindows(hWnd, SearchCommandTargetProc, (LPARAM)&TargetInfo);
					else
						TargetInfo.hwTarget = hWnd;
				}
				hWnd = GetNextWindow(hWnd, GW_HWNDNEXT);
			}
		}
	}
	return TargetInfo.hwTarget;
}

//アクションの実行に必要なものの写し。実行中に設定が変わっても影響を受けない
typedef struct tagCOMMANDSTEP {
	COMMANDDATA Command;
	COMMANDEXTINFO Ext;
	BOOL bTarget;
	TARGETWINDOW Target;	//CommandTargetで指定されたターゲット
}COMMANDSTEP;

typedef struct tagCOMMANDJOB {
	std::vector<COMMANDSTEP> Steps;
	HWND hWnd;
	HWND hwTarget;	//アクション開始ウィンドウ
	POINT StartPos;
	POINT FinishPos;
	BYTE Modifier;
	int ClickWait;
	UINT Serial;
}COMMANDJOB;

HANDLE hCommandThread = NULL;
HANDLE hCommandEvent = NULL;	//実行待ちが増えた
HANDLE hCommandStop = NULL;	//終了する
SRWLOCK CommandLock = SRWLOCK_INIT;	//CommandQueueだけを守る
std::deque<COMMANDJOB> CommandQueue;

static BOOL IsCommandStopping()
{
	return WaitForSingleObject(hCommandStop, 0) == WAIT_OBJECT_0;
}

//プラグインやCOMがこのスレッドに作ったウィンドウのメッセージを処理する
static void PumpCommandMessages()
{
	MSG msg;

	while(PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
	{
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}
}

//コマンドを実行する前のウェイト。終了するときは途中でFALSEを返す
static BOOL WaitCommand(int Wait)
{
	ULONGLONG Now = GetTickCount64();
	ULONGLONG End = Now + max(0, min(Wait, 60*60*1000));	//長くても1時間

	while(Now < End)
	{
		DWORD Result = MsgWaitForMultipleObjects(1, &hCommandStop, FALSE, (DWORD)(End - Now), QS_ALLINPUT);

		if(Result == WAIT_OBJECT_0 + 1)
			PumpCommandMessages();
		else if(Result != WAIT_TIMEOUT)
			break;
		Now = GetTickCount64();
	}
	return !IsCommandStopping();
}

//コマンド用のスレッドで動く。本体の変数を直接使わず、Jobに写したものを使うこと
//相手がこちらのメモリに結果を書き込むメッセージか
//結果を受け取る場所がないので送っても意味がなく、相手の文字列が長いとメモリを壊す
//構造体を渡すメッセージも、設定の文字列を構造体として読ませることになるので送らない
static BOOL IsOutputMessage(UINT Message)
{
	if(Message > 0xFFFF)	//番号として正しくない
		return TRUE;
	switch(Message)
	{
	case WM_CREATE:
	case WM_NCCREATE:
	case WM_NCCALCSIZE:
	case WM_GETMINMAXINFO:
	case WM_WINDOWPOSCHANGING:
	case WM_WINDOWPOSCHANGED:
	case WM_STYLECHANGING:
	case WM_STYLECHANGED:
	case WM_SIZING:
	case WM_MOVING:
	case WM_NOTIFY:
	case WM_HELP:
	case WM_DEVICECHANGE:
	case WM_DRAWITEM:
	case WM_MEASUREITEM:
	case WM_DELETEITEM:
	case WM_COMPAREITEM:
	case WM_MDICREATE:
	case WM_MDIGETACTIVE:
	case EM_GETSEL:
	case EM_GETRECT:
	case EM_SETRECT:
	case EM_SETRECTNP:
	case EM_SETTABSTOPS:
	case LB_GETITEMRECT:
	case LB_SETTABSTOPS:
	case CB_GETEDITSEL:
	case CB_GETDROPPEDCONTROLRECT:
	case CB_GETCOMBOBOXINFO:
	case SBM_GETRANGE:
	case SBM_SETSCROLLINFO:
	case SBM_GETSCROLLINFO:
	case SBM_GETSCROLLBARINFO:
	case WM_GETTEXT:
	case WM_COPYDATA:	//構造体を渡すもので、文字列では送れない
	case WM_ASKCBFORMATNAME:
	case EM_GETLINE:
	case LB_GETTEXT:
	case LB_GETSELITEMS:
	case CB_GETLBTEXT:
		return TRUE;
	}
	return FALSE;
}

//画面の端から割合の位置まで。33と66、67は3分の1と3分の2にして、並べたときに隙間や重なりを作らない
static int RatioToPixel(int Ratio, int Size)
{
	if(Ratio == 33)
		return Size / 3;
	if(Ratio == 66 || Ratio == 67)
		return MulDiv(Size, 2, 3);
	return MulDiv(Size, Ratio, 100);
}

//ウィンドウを、そのモニターの作業領域(タスクバーを除いた部分)の割合の位置に置く
static void ArrangeWindow(HWND hWnd, LONG Key)
{
	TCHAR szClass[MAX_CLASSNAME] = TEXT("");
	MONITORINFO mi = {sizeof(mi)};
	RECT rc, rcWindow, rcFrame;
	int Ratio[4];

	if(!SplitRatio(Key, Ratio) || hWnd == GetShellWindow())
		return;
	//デスクトップやタスクバーは動かさない
	GetClassName(hWnd, szClass, ARRAYSIZE(szClass));
	if(!lstrcmp(szClass, TEXT("Progman")) || !lstrcmp(szClass, TEXT("WorkerW")) ||
		!lstrcmp(szClass, TEXT("Shell_TrayWnd")) || !lstrcmp(szClass, TEXT("Shell_SecondaryTrayWnd")))
		return;
	if(!GetMonitorInfo(MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST), &mi))
		return;

	//最大化や最小化を元に戻す。最大化した状態から最小化していると、2回かかる
	for(int i=0; i<2 && (IsZoomed(hWnd) || IsIconic(hWnd)); i++)
	{
		BOOL Iconic = IsIconic(hWnd);
		ShowWindowAsync(hWnd, SW_RESTORE);	//応答しないアプリを待ち続けない
		for(int j=0; j<50 && (Iconic ? IsIconic(hWnd) : IsZoomed(hWnd)); j++)
		{
			if(!WaitCommand(20))
				return;
		}
		if(!WaitCommand(50))
			return;
	}
	if(IsZoomed(hWnd) || IsIconic(hWnd) || !GetWindowRect(hWnd, &rcWindow))
		return;

	int Width = mi.rcWork.right - mi.rcWork.left, Height = mi.rcWork.bottom - mi.rcWork.top;
	rc.left = mi.rcWork.left + RatioToPixel(Ratio[0], Width);
	rc.top = mi.rcWork.top + RatioToPixel(Ratio[1], Height);
	rc.right = mi.rcWork.left + RatioToPixel(Ratio[0] + Ratio[2], Width);
	rc.bottom = mi.rcWork.top + RatioToPixel(Ratio[1] + Ratio[3], Height);

	//Windowsのウィンドウには見えない枠があり、そのまま置くと隙間が空く。見える部分を合わせる
	if(FAILED(DwmGetWindowAttribute(hWnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rcFrame, sizeof(rcFrame))) ||
		rcFrame.left < rcWindow.left || rcFrame.top < rcWindow.top || rcFrame.right > rcWindow.right || rcFrame.bottom > rcWindow.bottom ||
		rcFrame.right <= rcFrame.left || rcFrame.bottom <= rcFrame.top)
		rcFrame = rcWindow;
	if(!(GetWindowLongPtr(hWnd, GWL_STYLE) & WS_THICKFRAME))
	{
		//大きさを変えられないウィンドウは、中央に移すだけにする
		int x = max(0, ((rc.right - rc.left) - (rcFrame.right - rcFrame.left)) / 2);
		int y = max(0, ((rc.bottom - rc.top) - (rcFrame.bottom - rcFrame.top)) / 2);
		SetWindowPos(hWnd, NULL, rc.left + x - (rcFrame.left - rcWindow.left), rc.top + y - (rcFrame.top - rcWindow.top), 0, 0,
			SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS);
		return;
	}
	rc.left -= rcFrame.left - rcWindow.left;
	rc.top -= rcFrame.top - rcWindow.top;
	rc.right += rcWindow.right - rcFrame.right;
	rc.bottom += rcWindow.bottom - rcFrame.bottom;
	SetWindowPos(hWnd, NULL, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS);
}

//マウ筋R自身のウィンドウに送ってよいメッセージか
//同じプロセスの中ではポインターが検査されずに使われるので、値だけで済むものに限る
static BOOL IsSafeForSelf(HWND hWnd, UINT Message, LPARAM lParam)
{
	DWORD ProcessId = 0;

	GetWindowThreadProcessId(hWnd, &ProcessId);
	if(ProcessId == 0)	//送り先がない。PostMessageでは自分のスレッドに届いてしまう
		return FALSE;
	return ProcessId != GetCurrentProcessId() || (lParam == 0 && (Message == WM_COMMAND || Message == WM_SYSCOMMAND || Message == WM_CLOSE));
}

static void RunCommandJob(const COMMANDJOB& Job)
{
	HWND hwTarget;
	RECT TargetRect;
	int TargetSizeX, TargetSizeY;
	HGLOBAL hMem;
	TCHAR *p;
	UINT Message = 0;
	TCHAR *HexEnd;
	WPARAM wParam = 0;
	LPARAM lParam = 0;
	int j;

	for(size_t i=0; i<Job.Steps.size(); i++)
	{
		COMMANDSTEP Step = Job.Steps[i];
		const COMMANDDATA& Command = Step.Command;

		//終了するときも「キーを離す」だけは実行し、キーが押されたまま残らないようにする
		if(IsCommandStopping() && Command.Case != 12)
			continue;

		switch(Command.CommandTarget)
		{
		case -1:
			hwTarget = GetRootWindow(Job.hwTarget);
			break;
		case 0:
			hwTarget = GetRootWindow(GetForegroundWindow());
			break;
		default:
			hwTarget = Step.bTarget ? SearchCommandTarget(&Step.Target) : NULL;
			break;
		}
		switch ( Command.Case )
		{
		case 1:
			if(!WaitCommand(Command.Wait))
				break;
			ExecutePlugin(hwTarget, Job.StartPos, Job.FinishPos, &Step.Ext);
			break;
		case 10:
		case 11:
		case 12:
			if(!WaitCommand(Command.Wait) && Command.Case != 12)
				break;
			if(!(Job.Modifier & MODIFIER_DISABLE))
				ReleaseMenuModifier();
			ExecuteSendKey( Command.Case, Command.Key, Job.ClickWait );
			break;
		case 20:
			if(hwTarget == NULL)
				break;
			if(!WaitCommand(Command.Wait))
				break;
			PostMessage( hwTarget, WM_COMMAND, Command.Key, 0 );
			break;
		case 25:
			hMem = GlobalAlloc(GHND, (lstrlen(Step.Ext.Text[0]) + 1)*sizeof(TCHAR));
			p = (TCHAR*)GlobalLock(hMem);
			StringCchCopy(p, lstrlen(Step.Ext.Text[0]) + 1, Step.Ext.Text[0]);
			GlobalUnlock(hMem);
			OpenClipboard(NULL);
			EmptyClipboard();
			SetClipboardData(CF_UNICODETEXT, hMem);
			CloseClipboard();
			break;
		case 30:
			if(!WaitCommand(Command.Wait))
				break;

			//関連付けを実行
			if(Step.Ext.Text[0][0])
			{
				TCHAR TargetFileName[_MAX_PATH + 1];
				TCHAR TargetDirectory[_MAX_PATH + 1];
				LPTSTR parameters;

				if(PathIsRelative(Step.Ext.Text[0]))
				{	//絶対パスではないとき、絶対パスに変換
					CopyTextN(TargetFileName, Step.Ext.Text[0], MAX_PATH);
					if(!MakeAbsolutePath(TargetFileName))
						break;	//長すぎる
				}
				else
				{
					CopyTextN(TargetFileName, Step.Ext.Text[0], ARRAYSIZE(TargetFileName));
				}
				CopyText(TargetDirectory, TargetFileName);
				PathCchRemoveFileSpec(TargetDirectory, ARRAYSIZE(TargetDirectory));
				parameters = StrReplace(hwTarget, Step.Ext.Text[1]);
				ShellExecuteUnelevated(TargetFileName, parameters, TargetDirectory);
				HeapFree(GetProcessHeap(), 0, parameters);
			}
			break;
		case 35:
			if(!WaitCommand(Command.Wait))
				break;
			Sound.Play(Step.Ext.Text[0]);
			break;
		case 40:
			if(hwTarget == NULL)
				break;
			if(!WaitCommand(Command.Wait))
				break;
			switch ( Command.Key )
			{
			case 0:
				SetWindowPos( hwTarget, HWND_TOP, NULL, NULL, NULL, NULL, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE );
				break;
			case 1:
				SetWindowPos( hwTarget, HWND_BOTTOM, NULL, NULL, NULL, NULL, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE );
				break;
			case 2:
				SetWindowPos( hwTarget, HWND_TOPMOST, NULL, NULL, NULL, NULL, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE );
				break;
			case 3:
				SetWindowPos( hwTarget, HWND_NOTOPMOST, NULL, NULL, NULL, NULL, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE );
				break;
			case 4:
				if(GetWindowLongPtr(hwTarget, GWL_EXSTYLE) & WS_EX_TOPMOST)
					SetWindowPos( hwTarget, HWND_NOTOPMOST, NULL, NULL, NULL, NULL, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE );
				else
					SetWindowPos( hwTarget, HWND_TOPMOST, NULL, NULL, NULL, NULL, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE );
				break;
			case 5:
				PostMessage( hwTarget, WM_SYSCOMMAND, SC_RESTORE, 0);
				break;
			case 6:
				PostMessage( hwTarget, WM_SYSCOMMAND, SC_MINIMIZE, 0);
				break;
			case 7:
				PostMessage( hwTarget, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
				break;
			case 8:
				PostMessage( hwTarget, WM_SYSCOMMAND, SC_CLOSE, 0);
				break;
			case 9:
				if(GetWindowLongPtr(hwTarget, GWL_STYLE) & WS_MINIMIZE)
					PostMessage( hwTarget, WM_SYSCOMMAND, SC_RESTORE, 0);
				else
					PostMessage( hwTarget, WM_SYSCOMMAND, SC_MINIMIZE, 0);
				break;
			case 10:
				if(GetWindowLongPtr(hwTarget, GWL_STYLE) & WS_MAXIMIZE)
					PostMessage( hwTarget, WM_SYSCOMMAND, SC_RESTORE, 0);
				else
					PostMessage( hwTarget, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
				break;
			case 11:
				if(GetWindowLongPtr(hwTarget, GWL_STYLE) & WS_MAXIMIZE)
					PostMessage( hwTarget, WM_SYSCOMMAND, SC_MINIMIZE, 0);
				else
					PostMessage( hwTarget, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
				break;
			case 12:
				SetShadeWindow(hwTarget);
				break;
			}
			break;
		case 41:
			if(hwTarget == NULL)
				break;
			if(!WaitCommand(Command.Wait))
				break;
			SetWindowLongPtr(hwTarget, GWL_STYLE, GetWindowLongPtr(hwTarget, GWL_STYLE) & ~WS_MAXIMIZE);
			GetWindowRect(hwTarget, &TargetRect);
			TargetSizeX = (SHORT)HIWORD(Command.Key);
			if(TargetSizeX < 0)
				TargetSizeX = TargetRect.right - TargetRect.left;
			TargetSizeY = (SHORT)LOWORD(Command.Key);
			if(TargetSizeY < 0)
				TargetSizeY = TargetRect.bottom - TargetRect.top;
			SetWindowPos( hwTarget, NULL, NULL, NULL, TargetSizeX, TargetSizeY, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOZORDER );
			break;
		case 42:
			if(hwTarget == NULL)
				break;
			if(!WaitCommand(Command.Wait))
				break;
			SetWindowLongPtr(hwTarget, GWL_STYLE, GetWindowLongPtr(hwTarget, GWL_STYLE) & ~WS_MAXIMIZE);
			SetWindowPos( hwTarget, NULL, (SHORT)HIWORD(Command.Key), (SHORT)LOWORD(Command.Key), NULL, NULL, SWP_SHOWWINDOW | SWP_NOSIZE | SWP_NOZORDER );
			break;
		case 43:
			if(hwTarget == NULL)
				break;
			if(!WaitCommand(Command.Wait))
				break;
			ArrangeWindow(hwTarget, Command.Key);
			break;
		case 50:
			if(hwTarget == NULL)
				break;
			if(!WaitCommand(Command.Wait))
				break;
			if((Command.Key == 0 || GetWindowLongPtr(hwTarget, GWL_EXSTYLE) & WS_EX_LAYERED) &&
				!(Command.Key < 0))
			{
				SetWindowLongPtr(hwTarget, GWL_EXSTYLE, GetWindowLongPtr(hwTarget, GWL_EXSTYLE) & ~WS_EX_LAYERED);
				SetLayeredWindowAttributes(hwTarget, 0, 255, LWA_ALPHA);
				RedrawWindow(hwTarget, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
			}
			else
			{
				SetWindowLongPtr(hwTarget, GWL_EXSTYLE, GetWindowLongPtr(hwTarget, GWL_EXSTYLE) | WS_EX_LAYERED);
				SetLayeredWindowAttributes(hwTarget, 0, 255 - (249 * (BYTE)Command.Key / 100), LWA_ALPHA);
			}
			break;
		case 55:
			if(hwTarget == NULL)
				break;
			if(!WaitCommand(Command.Wait))
				break;
			GetWindowRect(hwTarget, &TargetRect);
			SetCursorPos((SHORT)HIWORD(Command.Key) + TargetRect.left,
				(SHORT)LOWORD(Command.Key) + TargetRect.top);
			break;
		case 58:
			if(!WaitCommand(Command.Wait))
				break;
			SetCursorPos((SHORT)HIWORD(Command.Key) + Job.StartPos.x,
				(SHORT)LOWORD(Command.Key) + Job.StartPos.y);
			break;
		case 59:
			if(!WaitCommand(Command.Wait))
				break;
			SetCursorPos((SHORT)HIWORD(Command.Key) + Job.FinishPos.x,
				(SHORT)LOWORD(Command.Key) + Job.FinishPos.y);
			break;
		case 60:
			if(!WaitCommand(Command.Wait))
				break;
			switch(abs((SHORT)HIWORD(Command.Key)) - 1)
			{
			case SB_PAGELEFT:
			case SB_PAGERIGHT:
				if((SHORT)HIWORD(Command.Key) > 0)
					PostMessage(Job.hwTarget, WM_VSCROLL, abs((SHORT)HIWORD(Command.Key)) - 1, (LPARAM)SearchScrollBar(Job.hwTarget, SBS_VERT));
				else
					PostMessage(Job.hwTarget, WM_HSCROLL, abs((SHORT)HIWORD(Command.Key)) - 1, (LPARAM)SearchScrollBar(Job.hwTarget, SBS_HORZ));
				break;
			case SB_LINELEFT:
			case SB_LINERIGHT:
				for(j = 0; j < LOWORD(Command.Key) && !IsCommandStopping(); j++)
				{
					if((SHORT)HIWORD(Command.Key) > 0)
						PostMessage(Job.hwTarget, WM_VSCROLL, abs((SHORT)HIWORD(Command.Key)) - 1, (LPARAM)SearchScrollBar(Job.hwTarget, SBS_VERT));
					else
						PostMessage(Job.hwTarget, WM_HSCROLL, abs((SHORT)HIWORD(Command.Key)) - 1, (LPARAM)SearchScrollBar(Job.hwTarget, SBS_HORZ));
				}
				break;
			}
			break;
		case 65:
			if(!WaitCommand(Command.Wait))
				break;
			PostMessage(Job.hWnd, STARTSCROLL_MSG, Command.Key, Job.Serial);	//本体のスレッドで、まだ続いているか確かめてから始める
			break;
		case 70:
		case 71:
			if(!WaitCommand(Command.Wait))
				break;
			if(Step.Ext.Key[0] < 100)
			{
				switch(Command.CommandTarget)
				{
				case -1:
					hwTarget = Job.hwTarget;
					break;
				case 0:
					hwTarget = GetWindowFocus(GetForegroundWindow());
					break;
				default:
					hwTarget = Step.bTarget ? SearchCommandTarget(&Step.Target) : NULL;
					break;
				}
			}
			switch(Step.Ext.Key[0])
			{
			case 0:
			case 100:
				Message = StrToInt(Step.Ext.Text[0]);
				break;
			case 1:
			case 101:
				Message = _tcstoul(Step.Ext.Text[0], &HexEnd, 16);
				break;
			case 2:
			case 102:
				Message = RegisterWindowMessage(Step.Ext.Text[0]);
				break;
			}
			switch(Step.Ext.Key[1])
			{
			case 0:
				wParam = StrToInt(Step.Ext.Text[1]);
				break;
			case 1:
				wParam = _tcstoul(Step.Ext.Text[1], &HexEnd, 16);
				break;
			case 2:
				wParam = (WPARAM)Step.Ext.Text[1];
				break;
			}
			switch(Step.Ext.Key[2])
			{
			case 0:
				lParam = StrToInt(Step.Ext.Text[2]);
				break;
			case 1:
				lParam = _tcstoul(Step.Ext.Text[2], &HexEnd, 16);
				break;
			case 2:
				lParam = (LPARAM)Step.Ext.Text[2];
				break;
			}
			if(IsOutputMessage(Message) || !IsSafeForSelf(hwTarget, Message, lParam))
				break;
			if(Command.Case == 70)
				SendMessageTimeout(hwTarget, Message, wParam, lParam, SMTO_ABORTIFHUNG, 5000, NULL);	//応答しないアプリで、後のアクションまで止めない
			else
				PostMessage(hwTarget, Message, wParam, lParam);
			break;
		case 99:
			PostMessage(Job.hWnd, WM_COMMAND, IDM_SHOWDIALOG, 0);
			break;
		}
	}
}

static unsigned __stdcall CommandThreadProc(void*)
{
	HANDLE Handles[] = {hCommandStop, hCommandEvent};
	HRESULT hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);

	for(;;)
	{
		COMMANDJOB Job;
		BOOL bJob = FALSE;

		AcquireSRWLockExclusive(&CommandLock);
		if(!CommandQueue.empty())
		{
			Job = CommandQueue.front();
			CommandQueue.pop_front();
			bJob = TRUE;
		}
		ReleaseSRWLockExclusive(&CommandLock);

		if(bJob)
		{
			RunCommandJob(Job);
			continue;
		}
		if(IsCommandStopping())
			break;
		if(MsgWaitForMultipleObjects(ARRAYSIZE(Handles), Handles, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + ARRAYSIZE(Handles))
			PumpCommandMessages();
	}

	Sound.Close();
	if(SUCCEEDED(hrInit))
		CoUninitialize();
	return 0;
}

void StartCommandThread()
{
	hCommandStop = CreateEvent(NULL, TRUE, FALSE, NULL);
	hCommandEvent = CreateEvent(NULL, FALSE, FALSE, NULL);
	hCommandThread = (HANDLE)_beginthreadex(NULL, 0, CommandThreadProc, NULL, 0, NULL);
}

//スレッドが終わればTRUE。応答しないアプリやプラグインを待っているときは、3秒であきらめる
BOOL StopCommandThread()
{
	ULONGLONG End = GetTickCount64() + 3000;
	MSG msg;

	if(hCommandThread == NULL)
		return TRUE;
	SetEvent(hCommandStop);
	for(;;)
	{
		ULONGLONG Now = GetTickCount64();
		DWORD Result = MsgWaitForMultipleObjects(1, &hCommandThread, FALSE, Now < End ? (DWORD)(End - Now) : 0, QS_SENDMESSAGE);

		if(Result == WAIT_OBJECT_0)
			break;
		if(Result != WAIT_OBJECT_0 + 1)
			return FALSE;
		//コマンド側から本体へのSendMessageに応える
		PeekMessage(&msg, NULL, 0, 0, PM_NOREMOVE|PM_QS_SENDMESSAGE);
	}
	CloseHandle(hCommandThread);
	hCommandThread = NULL;
	return TRUE;
}

//実行するコマンドを選び、コマンド用のスレッドに渡す。終わるのを待たない
//ここは低レベルフックと同じスレッドなので、待つとマウス全体が止まる
void ImplementCommand(HWND hWnd, int FoundActionNumber, BOOL FinishAction)
{
	static int FinishCommandNumber = 0;
	if(FoundActionNumber < 0 || FoundActionNumber >= (int)Action.size())	//設定の変更でアクションが減った
	{
		FinishActionNumber = -1;
		return;
	}
	EXECUTECOMMAND& Found = Action[FoundActionNumber];
	COMMANDJOB Job;
	BOOL bRelease = FALSE;
	int i;

	Job.hWnd = hWnd;
	Job.hwTarget = GetTargetHandle();
	Job.StartPos = StartPos;
	Job.FinishPos = FinishPos;
	Job.Modifier = Found.Modifier;
	Job.ClickWait = ClickWait;
	Job.Serial = GestureSerial;

	if(FinishAction == FALSE)
		i = Found.BreakPoint;
	else
		i = FinishCommandNumber;
	Found.BreakPoint = 0;
	FinishActionNumber = -1;
	FinishCommandNumber = 0;

	for(; i < Found.Repeat && Found.BreakPoint == 0; i++)
	{
		COMMANDSTEP Step = {Found.command[i]};

		switch(Step.Command.Case)
		{
		case 95:
			Found.BreakPoint = i + 1;
			continue;
		case 96:
			if(FinishAction == FALSE)
			{
				FinishActionNumber = FoundActionNumber;
				FinishCommandNumber = i + 1;
			}
			continue;
		case 1:
		case 25:
		case 30:
		case 35:
		case 70:
		case 71:
			if(Step.Command.Key < 0 || Step.Command.Key >= (int)CommandExt.size())
				continue;
			Step.Ext = CommandExt[Step.Command.Key];
			break;
		case 12:
			bRelease = TRUE;
			break;
		}
		//「アクション終了後に実行」より後は、終了したときに実行する。クリップボードだけは以前からどちらでも実行している
		if(FinishCommandNumber > 0 && Step.Command.Case != 25)
			continue;
		for(int j=0; Step.Command.CommandTarget > 0 && j<(int)Target.size(); j++)
		{
			if(Target[j].Number == Step.Command.CommandTarget)
			{
				Step.Target = Target[j];
				Step.bTarget = TRUE;
			}
		}
		Job.Steps.push_back(Step);
	}
	if(Job.Steps.empty() || hCommandThread == NULL || IsCommandStopping())
		return;

	AcquireSRWLockExclusive(&CommandLock);
	//長い待ち時間の間にホイールなどで溜まりすぎないようにする。キーを離すものは必ず実行する
	if(CommandQueue.size() < MAX_COMMAND_JOB || bRelease)
		CommandQueue.push_back(Job);
	ReleaseSRWLockExclusive(&CommandLock);
	SetEvent(hCommandEvent);
}

void InsertTargetItem(HWND hLVT, int intIndex, int Insert)
{
	TCHAR FileName[_MAX_PATH + 1], ClassName[_MAX_PATH + 1];

	LV_ITEM item;

	item.mask = LVIF_TEXT;
	if(intIndex == (int)Target.size())
	{
		CopyText(FileName, TEXT("Default"));
	}
	else
	{
		CopyText(FileName, PathFindFileName(Target[intIndex].FileName));

		if(Target[intIndex].Comment[0])
		{
			CopyTextN(FileName, Target[intIndex].Comment, 100);
		}
		else
		{
			CopyTextN(ClassName, Target[intIndex].ClassName, 100);
			if(Target[intIndex].FileName[0] == 0 && Target[intIndex].ClassName[0])
			{
				CopyText(FileName, TEXT("--- "));
				AppendText(FileName, ClassName);
			}
			else
			{
				StringCchCat(FileName, ARRAYSIZE(FileName), TEXT(" "));
				StringCchCat(FileName, ARRAYSIZE(FileName), ClassName);
			}
		}
	}
	item.pszText = FileName;
	item.iItem = intIndex;
	item.iSubItem = 0;
	if(ListView_GetItemCount(hLVT) - 1 > intIndex && Insert == 0)
		ListView_SetItem(hLVT, &item);
	else
		ListView_InsertItem(hLVT, &item);
}

void InsertActionItem(HWND hLVA, int i, int intIndex)
{
	TCHAR szText[70+MAX_COMMENT+1];
	TCHAR Code[20+70+MAX_COMMENT*2+1];	//"No Modifier "、szText、空白、コメントが入る大きさ
	LV_ITEM item;

	GetGestureString(&Action[i].Modifier, &Action[i].Button, Action[i].Move, szText, 70+MAX_COMMENT+1);
	if(Action[i].Modifier == 0)
		StringCchPrintf(Code, ARRAYSIZE(Code), TEXT("No Modifier %s"), szText);
	else
		CopyTextN(Code, szText, ARRAYSIZE(Code));
	StringCchCat(Code, ARRAYSIZE(Code), TEXT("  "));
	StringCchCat(Code, ARRAYSIZE(Code), Action[i].Comment);

	item.mask = LVIF_TEXT;
	item.pszText = Code;
	item.iItem = intIndex;
	item.iSubItem = 0;
	if(ListView_GetItemCount(hLVA) > intIndex)
		ListView_SetItem(hLVA, &item);
	else
		ListView_InsertItem(hLVA, &item);
}

void InsertCommandItem(HWND hLVC, int Case, LONG Key, int intIndex, int Insert)
{
	int FoundCaseNumber = 0, i;
	TCHAR CaseText[MAX_PATH],LVCommandText[1024] = TEXT("");

	if(Case==1)
	{
		i = FindPlugin(CommandExt[Key].path);
		if(i==-1)
		{
			CopyTextN(CaseText, CommandExt[Key].path, MAX_PATH);
			CopyText(LVCommandText, TEXT(""));
		}
		else
		{
			COMMANDARGV argv;
			CopyTextN(CaseText, plugins[i].plugin->name, MAX_PATH);
			argv.nValue[0] = CommandExt[Key].Key[0];
			argv.nValue[1] = CommandExt[Key].Key[1];
			argv.nValue[2] = CommandExt[Key].Key[2];
			argv.nValue[3] = CommandExt[Key].Key[3];
			CopyTextN(argv.szText[0], CommandExt[Key].Text[0], MAX_PATH);
			CopyTextN(argv.szText[1], CommandExt[Key].Text[1], MAX_PATH);
			CopyTextN(argv.szText[2], CommandExt[Key].Text[2], MAX_PATH);
			CopyTextN(argv.szText[3], CommandExt[Key].Text[3], MAX_PATH);
			plugins[i].plugin->Description(&argv, LVCommandText, 1024);
		}
	}
	else
	{
		for(i=0; i<MAX_ACTION_CASE; i++)
			if(CommandList[i].Number == Case)
				FoundCaseNumber = i;
		CopyText(CaseText, CommandList[FoundCaseNumber].Name);

		switch(Case)
		{
		case 10:
		case 11:
		case 12:
			get_keyname(Key, LVCommandText, _MAX_PATH+1);
			break;
		case 20:
			FormatText(LVCommandText, TEXT("%d"), Key);
			break;
		case 25:
			CopyText(LVCommandText, CommandExt[Key].Text[0]);
			break;
		case 30:
		case 35:
			CopyText(LVCommandText, PathFindFileName(CommandExt[Key].Text[0]));
			break;
		case 40:
			for(i=0; i<MAX_ZORDER; i++)
				if(ZorderList[i].Number == Key)
					CopyText(LVCommandText, ZorderList[i].Name);
			break;
		case 41:
		case 42:
		case 55:
		case 58:
		case 59:
			FormatText(LVCommandText, TEXT("X : %d  Y : %d"), (SHORT)HIWORD(Key), (SHORT)LOWORD(Key));
			break;
		case 43:
			if(FindRatio(Key) >= 0)
				CopyText(LVCommandText, RatioList[FindRatio(Key)].Name);
			else
			{
				int Ratio[4];
				SplitRatio(Key, Ratio);
				FormatText(LVCommandText, TEXT("左%d 上%d 幅%d 高さ%d"), Ratio[0], Ratio[1], Ratio[2], Ratio[3]);
			}
			break;
		case 50:
			FormatText(LVCommandText, TEXT("%d"), abs(Key));
			break;
		case 60:
			if((SHORT)HIWORD(Key) > 0)
				CopyText(LVCommandText, TEXT("縦"));
			else
				CopyText(LVCommandText, TEXT("横"));
			switch(abs((SHORT)HIWORD(Key)) - 1)
			{
			case SB_PAGELEFT:
				AppendText(LVCommandText, TEXT("  -1 Page"));
				break;
			case SB_PAGERIGHT:
				AppendText(LVCommandText, TEXT("  1 Page"));
				break;
			case SB_LINELEFT:
				AppendFormat(LVCommandText, TEXT("  -%d Line"), LOWORD(Key));
				break;
			case SB_LINERIGHT:
				AppendFormat(LVCommandText, TEXT("  %d Line"), LOWORD(Key));
				break;
			}
			break;
		case 65:
			FormatText(LVCommandText, TEXT("Line : %d  Page : %d"), (SHORT)HIWORD(Key), (SHORT)LOWORD(Key));
			break;
		case 70:
		case 71:
			FormatText(LVCommandText, TEXT("%s,%s,%s"), CommandExt[Key].Text[0], CommandExt[Key].Text[1], CommandExt[Key].Text[2]);
			break;
		default:
			CopyText(LVCommandText, TEXT(""));
			break;
		}
	}

	LV_ITEM item;

	item.mask = LVIF_TEXT;
	item.pszText = CaseText;
	item.iItem = intIndex;
	item.iSubItem = 0;
	if(ListView_GetItemCount(hLVC) > intIndex && Insert == 0)
		ListView_SetItem(hLVC, &item);
	else
		ListView_InsertItem(hLVC, &item);

	item.pszText = LVCommandText;
	item.iItem = intIndex;
	item.iSubItem = 1;
	ListView_SetItem(hLVC, &item);
}

UINT SendKeyCheck(UINT KeyCode)
{
	UINT modifiers = 0;

	if(KeyCode == VK_RWIN)
		KeyCode = VK_LWIN;
	if(GetKeyState( VK_SHIFT ) & 0x8000 && KeyCode != VK_SHIFT)
		modifiers |= HOTKEYF_SHIFT;
	if(GetKeyState( VK_CONTROL ) & 0x8000 && KeyCode != VK_CONTROL)
		modifiers |= HOTKEYF_CONTROL;
	if(GetKeyState( VK_MENU ) & 0x8000 && KeyCode != VK_MENU)
		modifiers |= HOTKEYF_ALT;
	if((GetKeyState( VK_LWIN ) & 0x8000 || GetKeyState( VK_RWIN ) & 0x8000) && KeyCode != VK_LWIN)
		modifiers |= HOTKEYF_WIN;

	return MAKEWORD(KeyCode, modifiers);
}

//「画面の割合」の欄
static const int RatioItems[] = {
	IDC_STATIC_RATIO, IDC_COMBO_RATIO, IDC_STATIC_RATIOX, IDC_EDIT_RATIOX, IDC_STATIC_RATIOY,
	IDC_EDIT_RATIOY, IDC_STATIC_RATIOW, IDC_EDIT_RATIOW, IDC_STATIC_RATIOH, IDC_EDIT_RATIOH};
static const int RatioEdits[] = {IDC_EDIT_RATIOX, IDC_EDIT_RATIOY, IDC_EDIT_RATIOW, IDC_EDIT_RATIOH};

//正しい割合でないときはFALSEを返す
static BOOL GetRatioEdits(HWND hDlg, LONG* Key)
{
	int Ratio[4];

	*Key = 0;
	for(int i=0; i<4; i++)
	{
		BOOL Valid;
		UINT Value = GetDlgItemInt(hDlg, RatioEdits[i], &Valid, FALSE);
		if(!Valid || Value > 100)
			return FALSE;
		*Key |= (LONG)(Value << (i * 8));
	}
	return SplitRatio(*Key, Ratio);
}

static void SelectRatio(HWND hDlg)
{
	LONG Key;
	int Index = GetRatioEdits(hDlg, &Key) ? FindRatio(Key) : -1;

	SendDlgItemMessage(hDlg, IDC_COMBO_RATIO, CB_SETCURSEL, Index >= 0 ? Index : ARRAYSIZE(RatioList), 0);	//最後は「自分で指定」
}

static void SetRatioEdits(HWND hDlg, LONG Key)
{
	int Ratio[4];

	SplitRatio(Key, Ratio);
	for(int i=0; i<4; i++)
		SetDlgItemInt(hDlg, RatioEdits[i], Ratio[i], FALSE);	//EN_CHANGEで一覧の選択も変わる
}

void EnableCommandEdit(HWND hDlg, int Case)
{
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_SENDKEY),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_COMBO_SENDKEY),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_BUTTONCODE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_BUTTONCODE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_BUTTON_BUTTONCAPTURE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_COPY),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_COPY),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_FILEPATH),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_BUTTON_FULLPATH),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_FILEPATH),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_BUTTON_FILESEARCH),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_CMDLINE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_CMDLINE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_ZORDER),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_COMBO_ZORDER),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_POS),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_POSX),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_POSY),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_POSX),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_POSY),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_BUTTON_WINDOWCAPTURE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_ALPHA1),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_ALPHA2),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_ALPHA3),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_ALPHA),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_SLIDER_ALPHA),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_CHECK_ALPHA),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_COMBO_SCROLL),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_SCROLL),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_SLIDER_SCROLL),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_SCROLL),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_MESSAGE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_MESSAGE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_COMBO_MESSAGE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_WPARAM),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_WPARAM),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_COMBO_WPARAM),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_LPARAM),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_LPARAM),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_COMBO_LPARAM),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_CHECK_CONTROL),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_COMMANDTARGET),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_COMBO_COMMANDTARGET),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_S_SCROLL),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_S_SCROLLLINE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_S_SCROLLLINE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_STATIC_S_SCROLLPAGE),FALSE);
	EnableWindow(GetDlgItem(hDlg,IDC_EDIT_S_SCROLLPAGE),FALSE);
	for(int i=0; i<ARRAYSIZE(RatioItems); i++)
		EnableWindow(GetDlgItem(hDlg, RatioItems[i]), Case == 43);
	switch(Case)
	{
	case 1:
		break;
	case 10:
	case 11:
	case 12:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_SENDKEY),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_SENDKEY),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_COMBO_SENDKEY));
		break;
	case 20:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_BUTTONCODE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_BUTTONCODE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_BUTTON_BUTTONCAPTURE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_COMMANDTARGET),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_COMMANDTARGET),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_EDIT_BUTTONCODE));
		break;
	case 25:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_COPY),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_COPY),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_EDIT_COPY));
		break;
	case 30:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_FILEPATH),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_BUTTON_FULLPATH),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_FILEPATH),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_BUTTON_FILESEARCH),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_CMDLINE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_CMDLINE),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_EDIT_FILEPATH));
		break;
	case 35:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_FILEPATH),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_FILEPATH),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_BUTTON_FILESEARCH),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_EDIT_FILEPATH));
		break;
	case 40:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_ZORDER),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_ZORDER),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_COMMANDTARGET),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_COMMANDTARGET),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_COMBO_ZORDER));
		break;
	case 41:
	case 42:
	case 55:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_POS),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_POSX),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_POSY),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_POSX),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_POSY),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_BUTTON_WINDOWCAPTURE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_COMMANDTARGET),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_COMMANDTARGET),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_EDIT_POSX));
		break;
	case 43:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_COMMANDTARGET),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_COMMANDTARGET),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_COMBO_RATIO));
		break;
	case 58:
	case 59:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_POS),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_POSX),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_POSY),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_POSX),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_POSY),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_EDIT_POSX));
		break;
	case 50:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_ALPHA1),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_ALPHA2),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_ALPHA3),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_ALPHA),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_SLIDER_ALPHA),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_CHECK_ALPHA),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_COMMANDTARGET),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_COMMANDTARGET),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_SLIDER_ALPHA));
		break;
	case 60:
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_SCROLL),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_SCROLL),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_SLIDER_SCROLL),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_SCROLL),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_SLIDER_SCROLL));
		break;
	case 65:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_S_SCROLL),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_S_SCROLLLINE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_S_SCROLLLINE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_S_SCROLLPAGE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_S_SCROLLPAGE),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_STATIC_S_SCROLLLINE));
		break;
	case 70:
	case 71:
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_MESSAGE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_MESSAGE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_MESSAGE),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_WPARAM),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_WPARAM),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_WPARAM),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_LPARAM),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_EDIT_LPARAM),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_LPARAM),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_STATIC_COMMANDTARGET),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_COMBO_COMMANDTARGET),TRUE);
		EnableWindow(GetDlgItem(hDlg,IDC_CHECK_CONTROL),TRUE);
		SetFocus(GetDlgItem(hDlg,IDC_EDIT_MESSAGE));
		break;
	}
}

void ShowCommandDialogCtrl(HWND hDlg, BOOL bShow)
{
	int nCmdShow = bShow ? SW_SHOWNORMAL : SW_HIDE;
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_SENDKEY), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_COMBO_SENDKEY), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_BUTTONCODE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_BUTTONCODE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_BUTTON_BUTTONCAPTURE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_COPY), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_COPY), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_FILEPATH), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_BUTTON_FULLPATH), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_FILEPATH), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_BUTTON_FILESEARCH), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_CMDLINE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_CMDLINE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_ZORDER), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_COMBO_ZORDER), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_POS), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_POSX), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_POSY), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_POSX), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_POSY), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_BUTTON_WINDOWCAPTURE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_ALPHA1), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_ALPHA2), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_ALPHA3), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_ALPHA), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_SLIDER_ALPHA), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_CHECK_ALPHA), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_COMBO_SCROLL), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_SCROLL), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_SLIDER_SCROLL), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_SCROLL), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_MESSAGE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_MESSAGE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_COMBO_MESSAGE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_WPARAM), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_WPARAM), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_COMBO_WPARAM), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_LPARAM), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_LPARAM), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_COMBO_LPARAM), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_CHECK_CONTROL), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_S_SCROLL), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_S_SCROLLLINE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_S_SCROLLLINE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_STATIC_S_SCROLLPAGE), nCmdShow);
	ShowWindow(GetDlgItem(hDlg, IDC_EDIT_S_SCROLLPAGE), nCmdShow);
	for(int i=0; i<ARRAYSIZE(RatioItems); i++)
		ShowWindow(GetDlgItem(hDlg, RatioItems[i]), nCmdShow);
}
//コマンド設定ダイアログ
INT_PTR CALLBACK CommandDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static BOOL bNew;
	static COMMAND *CommandEdit;
	static UINT SendKeyCode;
	static int AlphaScrPos, AlphaScrMax = 100, AlphaScrMin = 0;
	static int ScrollScrPos, ScrollScrMax = 21, ScrollScrMin = -21;
	static CONFIGPARAM *configparam;
	static HWND hDlgPrefs;
	int ComboKeyTable[] = {
		0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x08, 0x09, 0x0d,
		0x10, 0x11, 0x12, 0x13, 0x14, 0x19, 0x1b, 0x1c, 0x1d,
		0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x2c, 0x2d, 0x2e,
		0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39,
		0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f,
		0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x5b, 0x5d, 0x5f,
		0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
		0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x7b,
		0x90, 0x91,
		0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf,
		0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf,
		0xc0,
		0xdb, 0xdc, 0xdd, -1};
	TCHAR FilePath[_MAX_PATH + 1];
	int i, FindCaseNumber = 0;
	TCHAR EditString[20], WaitString[10], KeyName[_MAX_PATH + 1];
	TCHAR TempMainText[_MAX_PATH + 1], TempSubText[_MAX_PATH + 1];
	COMMANDEXTINFO c = {0};

	switch (msg)
	{
	case WM_INITDIALOG:
		CommandEdit = (COMMAND *)lParam;
		bNew = (CommandEdit->Locate == CommandEdit->Repeat) ? TRUE : FALSE;
		SendKeyCode = 0;
		AlphaScrPos = 50;
		ScrollScrPos = 0;
		configparam = (CONFIGPARAM*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, plugins.size()*sizeof(CONFIGPARAM));
		if(!bNew)
		{
			if(CommandEdit->command[CommandEdit->Locate].Case==1)
			{
				i = FindPlugin(CommandExt[CommandEdit->command[CommandEdit->Locate].Key].path);
				if(i!=-1)
				{
					configparam[i].bInitialized = TRUE;
					configparam[i].argv.nValue[0] = CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Key[0];
					configparam[i].argv.nValue[1] = CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Key[1];
					configparam[i].argv.nValue[2] = CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Key[2];
					configparam[i].argv.nValue[3] = CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Key[3];
					CopyText(configparam[i].argv.szText[0], CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[0]);
					CopyText(configparam[i].argv.szText[1], CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[1]);
					CopyText(configparam[i].argv.szText[2], CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[2]);
					CopyText(configparam[i].argv.szText[3], CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[3]);
				}
			}
		}
		hDlgPrefs = NULL;

		//待ち時間
		SetDlgItemInt(hDlg, IDC_EDIT_WAIT, CommandEdit->command[CommandEdit->Locate].Wait, TRUE);
		//キーボードフック
		SetSendKeyComboHook(hDlg, GetWindow(GetDlgItem(hDlg, IDC_COMBO_SENDKEY), GW_CHILD));
		//コマンドのコンボボックス
		for ( i = 0; i < MAX_ACTION_CASE; i++ )
			SendDlgItemMessage(hDlg, IDC_COMBO_COMMAND, CB_INSERTSTRING, (WPARAM)i, (LPARAM)CommandList[i].Name);
		for(i=0;i<(int)plugins.size();i++)
			SendDlgItemMessage(hDlg, IDC_COMBO_COMMAND, CB_INSERTSTRING, (WPARAM)SendDlgItemMessage(hDlg, IDC_COMBO_COMMAND,  CB_GETCOUNT, 0, 0), (LPARAM)plugins[i].plugin->name);
		if(CommandEdit->command[CommandEdit->Locate].Case==1)
		{
			i = FindPlugin(CommandExt[CommandEdit->command[CommandEdit->Locate].Key].path);
			if(i==-1)
			{
				//インストールされていないプラグイン
			}
			else
			{
				FindCaseNumber = MAX_ACTION_CASE+i;
			}
		}
		else
		{
			for ( i = 0; i < MAX_ACTION_CASE; i++ )
			{
				if(CommandEdit->command[CommandEdit->Locate].Case == CommandList[i].Number)
					FindCaseNumber = i;
			}
		}
		SendDlgItemMessage(hDlg, IDC_COMBO_COMMAND, CB_SETCURSEL, (WPARAM)FindCaseNumber, 0L);
		//キーのコンボボックス
		i = 0;
		while(ComboKeyTable[i]!=-1)
		{
			get_keyname(ComboKeyTable[i], KeyName, _MAX_PATH+1);
			SendDlgItemMessage(hDlg, IDC_COMBO_SENDKEY, CB_INSERTSTRING, SendDlgItemMessage(hDlg, IDC_COMBO_SENDKEY,  CB_GETCOUNT, 0, 0), (LPARAM)KeyName);
			i++;
		}
		SendDlgItemMessage(hDlg, IDC_COMBO_SENDKEY, CB_SETCURSEL, 0L, 0L);
		//表示方法のコンボボックス
		for ( i = 0; i < MAX_ZORDER; i++ )
			SendDlgItemMessage(hDlg, IDC_COMBO_ZORDER, CB_INSERTSTRING, (WPARAM)i, (LPARAM)ZorderList[i].Name);
		SendDlgItemMessage(hDlg, IDC_COMBO_ZORDER, CB_SETCURSEL, 0L, 0L);
		//透明度
		SendDlgItemMessage(hDlg, IDC_SLIDER_ALPHA, TBM_SETRANGE, TRUE, MAKELPARAM(AlphaScrMin, AlphaScrMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_ALPHA, TBM_SETPAGESIZE, 0, 10);
		//スクロール
		SendDlgItemMessage(hDlg, IDC_COMBO_SCROLL, CB_INSERTSTRING, (WPARAM)0, (LPARAM)TEXT("縦"));
		SendDlgItemMessage(hDlg, IDC_COMBO_SCROLL, CB_INSERTSTRING, (WPARAM)1, (LPARAM)TEXT("横"));
		SendDlgItemMessage(hDlg, IDC_COMBO_SCROLL, CB_SETCURSEL, 0L, 0L);
		SendDlgItemMessage(hDlg, IDC_SLIDER_SCROLL, TBM_SETRANGE, TRUE, MAKELPARAM(ScrollScrMin, ScrollScrMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_SCROLL, TBM_SETPAGESIZE, 0, 5);
		//Message
		SendDlgItemMessage(hDlg, IDC_COMBO_MESSAGE, CB_INSERTSTRING, (WPARAM)0, (LPARAM)TEXT("10進"));
		SendDlgItemMessage(hDlg, IDC_COMBO_MESSAGE, CB_INSERTSTRING, (WPARAM)1, (LPARAM)TEXT("16進"));
		SendDlgItemMessage(hDlg, IDC_COMBO_MESSAGE, CB_INSERTSTRING, (WPARAM)2, (LPARAM)TEXT("TEXT"));
		SendDlgItemMessage(hDlg, IDC_COMBO_MESSAGE, CB_SETCURSEL, 1, 0L);
		//wParam
		SendDlgItemMessage(hDlg, IDC_COMBO_WPARAM, CB_INSERTSTRING, (WPARAM)0, (LPARAM)TEXT("10進"));
		SendDlgItemMessage(hDlg, IDC_COMBO_WPARAM, CB_INSERTSTRING, (WPARAM)1, (LPARAM)TEXT("16進"));
		SendDlgItemMessage(hDlg, IDC_COMBO_WPARAM, CB_INSERTSTRING, (WPARAM)2, (LPARAM)TEXT("TEXT"));
		SendDlgItemMessage(hDlg, IDC_COMBO_WPARAM, CB_SETCURSEL, 1, 0L);
		//lParam
		SendDlgItemMessage(hDlg, IDC_COMBO_LPARAM, CB_INSERTSTRING, (WPARAM)0, (LPARAM)TEXT("10進"));
		SendDlgItemMessage(hDlg, IDC_COMBO_LPARAM, CB_INSERTSTRING, (WPARAM)1, (LPARAM)TEXT("16進"));
		SendDlgItemMessage(hDlg, IDC_COMBO_LPARAM, CB_INSERTSTRING, (WPARAM)2, (LPARAM)TEXT("TEXT"));
		SendDlgItemMessage(hDlg, IDC_COMBO_LPARAM, CB_SETCURSEL, 1, 0L);
		//スクロールに必要な移動量
		SetDlgItemInt(hDlg, IDC_EDIT_S_SCROLLLINE, 5, TRUE);
		SetDlgItemInt(hDlg, IDC_EDIT_S_SCROLLPAGE, 10, TRUE);
		//画面の割合
		for(i = 0; i < ARRAYSIZE(RatioList); i++)
			SendDlgItemMessage(hDlg, IDC_COMBO_RATIO, CB_ADDSTRING, 0, (LPARAM)RatioList[i].Name);
		SendDlgItemMessage(hDlg, IDC_COMBO_RATIO, CB_ADDSTRING, 0, (LPARAM)TEXT("自分で指定"));
		for(i = 0; i < 4; i++)
			SendDlgItemMessage(hDlg, RatioEdits[i], EM_LIMITTEXT, 3, 0);
		SetRatioEdits(hDlg, CommandEdit->command[CommandEdit->Locate].Case == 43 ? CommandEdit->command[CommandEdit->Locate].Key : MAKERATIO(0, 0, 50, 100));
		//対象
		SendDlgItemMessage(hDlg, IDC_COMBO_COMMANDTARGET, CB_INSERTSTRING, (WPARAM)0, (LPARAM)TEXT("アクティブウィンドウ"));
		SendDlgItemMessage(hDlg, IDC_COMBO_COMMANDTARGET, CB_INSERTSTRING, (WPARAM)1, (LPARAM)TEXT("アクション開始ウィンドウ"));
		for ( i = 0; i < (int)Target.size(); i++ )
		{
			if(Target[i].Comment[0])
			{
				CopyTextN(TempMainText, Target[i].Comment, 31);
			}
			else
			{
				CopyTextN(TempMainText, Target[i].FileName, 31);
				if(TempMainText[0] == 0)
					CopyText(TempMainText, TEXT("---"));
				if(Target[i].ControlID[0])
				{
					if(Target[i].ClassName[0])
					{
						CopyTextN(TempSubText, Target[i].ClassName, 17);
						AppendFormat(TempSubText, TEXT(" ID:%s"), Target[i].ControlID);
					}
					else
					{
						FormatText(TempSubText, TEXT("ID:%s"), Target[i].ControlID);
					}
				}
				else
				{
					CopyTextN(TempSubText, Target[i].ClassName, 31);
				}
				AppendFormat(TempMainText, TEXT(" %s"), TempSubText);
			}
			SendDlgItemMessage(hDlg, IDC_COMBO_COMMANDTARGET, CB_INSERTSTRING, (WPARAM)i + 2, (LPARAM)TempMainText);
		}
		switch(CommandEdit->command[CommandEdit->Locate].CommandTarget)
		{
		case -1:
			SendDlgItemMessage(hDlg, IDC_COMBO_COMMANDTARGET, CB_SETCURSEL, 1, 0L);
			break;
		case 0:
			SendDlgItemMessage(hDlg, IDC_COMBO_COMMANDTARGET, CB_SETCURSEL, 0L, 0L);
			break;
		default:
			for(i = 0; i < (int)Target.size(); i++)
			{
				if(CommandEdit->command[CommandEdit->Locate].CommandTarget == Target[i].Number)
					SendDlgItemMessage(hDlg, IDC_COMBO_COMMANDTARGET, CB_SETCURSEL, (WPARAM)i + 2, 0L);
			}
			break;
		}

		switch(CommandEdit->command[CommandEdit->Locate].Case)
		{
		case 1:
			break;
		case 10:
		case 11:
		case 12:
			SendKeyCode = CommandEdit->command[CommandEdit->Locate].Key;
			get_keyname(SendKeyCode, KeyName, _MAX_PATH+1);
			SendMessage(GetWindow(GetDlgItem(hDlg, IDC_COMBO_SENDKEY), GW_CHILD), WM_SETTEXT, 0L, (LPARAM)KeyName);
			SendMessage(GetWindow(GetDlgItem(hDlg, IDC_COMBO_SENDKEY), GW_CHILD), EM_SETSEL, lstrlen(KeyName), lstrlen(KeyName));
			break;
		case 20:
			SetDlgItemInt(hDlg, IDC_EDIT_BUTTONCODE, CommandEdit->command[CommandEdit->Locate].Key, TRUE);
			break;
		case 30:
			SetDlgItemText(hDlg, IDC_EDIT_FILEPATH, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[0]);
			SetDlgItemText(hDlg, IDC_EDIT_CMDLINE, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[1]);
			break;
		case 25:
			SetDlgItemText(hDlg, IDC_EDIT_COPY, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[0]);
			break;
		case 35:
			SetDlgItemText(hDlg, IDC_EDIT_FILEPATH, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[0]);
			break;
		case 40:
			for ( i = 0; i < MAX_ZORDER; i++ )
				if(ZorderList[i].Number == CommandEdit->command[CommandEdit->Locate].Key)
					SendDlgItemMessage(hDlg, IDC_COMBO_ZORDER, CB_SETCURSEL, (WPARAM)i, 0L);
			break;
		case 41:
		case 42:
		case 55:
		case 58:
		case 59:
			SetDlgItemInt(hDlg, IDC_EDIT_POSX, (SHORT)HIWORD(CommandEdit->command[CommandEdit->Locate].Key), TRUE);
			SetDlgItemInt(hDlg, IDC_EDIT_POSY, (SHORT)LOWORD(CommandEdit->command[CommandEdit->Locate].Key), TRUE);
			break;
		case 50:
			AlphaScrPos = abs(CommandEdit->command[CommandEdit->Locate].Key);
			break;
		case 60:
			if((SHORT)HIWORD(CommandEdit->command[CommandEdit->Locate].Key) < 0)
				SendDlgItemMessage(hDlg, IDC_COMBO_SCROLL, CB_SETCURSEL, 1, 0L);
			switch(abs((SHORT)HIWORD(CommandEdit->command[CommandEdit->Locate].Key)) - 1)
			{
			case SB_PAGELEFT:
				ScrollScrPos = ScrollScrMin;
				break;
			case SB_PAGERIGHT:
				ScrollScrPos = ScrollScrMax;
				break;
			case SB_LINELEFT:
				ScrollScrPos = LOWORD(CommandEdit->command[CommandEdit->Locate].Key) * -1;
				break;
			case SB_LINERIGHT:
				ScrollScrPos = LOWORD(CommandEdit->command[CommandEdit->Locate].Key);
				break;
			}
			break;
		case 65:
			SetDlgItemInt(hDlg, IDC_EDIT_S_SCROLLLINE, (SHORT)HIWORD(CommandEdit->command[CommandEdit->Locate].Key), TRUE);
			SetDlgItemInt(hDlg, IDC_EDIT_S_SCROLLPAGE, (SHORT)LOWORD(CommandEdit->command[CommandEdit->Locate].Key), TRUE);
			break;
		case 70:
		case 71:
			if(CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Key[0] < 100)
			{
				SendDlgItemMessage(hDlg, IDC_CHECK_CONTROL, BM_SETCHECK, 1, 0);
				SendDlgItemMessage(hDlg, IDC_COMBO_MESSAGE, CB_SETCURSEL, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Key[0], 0L);
			}
			else
			{
				SendDlgItemMessage(hDlg, IDC_COMBO_MESSAGE, CB_SETCURSEL, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Key[0] - 100, 0L);
			}
			SetDlgItemText(hDlg, IDC_EDIT_MESSAGE, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[0]);
			SetDlgItemText(hDlg, IDC_EDIT_WPARAM, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[1]);
			SendDlgItemMessage(hDlg, IDC_COMBO_WPARAM, CB_SETCURSEL, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Key[1], 0L);
			SetDlgItemText(hDlg, IDC_EDIT_LPARAM, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Text[2]);
			SendDlgItemMessage(hDlg, IDC_COMBO_LPARAM, CB_SETCURSEL, CommandExt[CommandEdit->command[CommandEdit->Locate].Key].Key[2], 0L);
			break;
		}

		//透明度
		if(CommandEdit->command[CommandEdit->Locate].Case == 50 && CommandEdit->command[CommandEdit->Locate].Key < 0)
			SendDlgItemMessage(hDlg, IDC_CHECK_ALPHA, BM_SETCHECK, 0, 0);
		else
			SendDlgItemMessage(hDlg, IDC_CHECK_ALPHA, BM_SETCHECK, 1, 0);
		SendDlgItemMessage(hDlg, IDC_SLIDER_ALPHA, TBM_SETPOS, TRUE, AlphaScrPos);
		SetDlgItemInt(hDlg, IDC_EDIT_ALPHA, AlphaScrPos, TRUE);
		//スクロール
		SendDlgItemMessage(hDlg, IDC_SLIDER_SCROLL, TBM_SETPOS, TRUE, ScrollScrPos);
		if(ScrollScrPos == ScrollScrMin || ScrollScrPos == ScrollScrMax)
			FormatText(EditString, TEXT("%d Page"), ScrollScrPos / abs(ScrollScrPos));
		else
			FormatText(EditString, TEXT("%d Line"), ScrollScrPos);
		SetDlgItemText(hDlg, IDC_EDIT_SCROLL, EditString);
		//CBN_SELCHANGEを送る
		SendMessage(hDlg, WM_COMMAND, MAKEWPARAM(IDC_COMBO_COMMAND, CBN_SELCHANGE), (LPARAM)GetDlgItem(hDlg, IDC_COMBO_COMMAND));
		return FALSE;
	case WM_DESTROY:
		if(hDlgPrefs)
		{
			DestroyWindow(hDlgPrefs);
			hDlgPrefs = NULL;
		}
		HeapFree(GetProcessHeap(), 0, configparam);
		ButtonSearchUnHook();
		WindowUnHook();	//位置の取得中に閉じた
		SetSendKeyComboUnHook();
		break;
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDC_COMBO_COMMAND:
			if(HIWORD(wParam) == CBN_SELCHANGE)
			{
				//プラグインのダイアログがあったら破棄する
				if(hDlgPrefs)
				{
					PSHNOTIFY psn;
					psn.hdr.code = PSN_APPLY;
					SendMessage(hDlgPrefs, WM_NOTIFY, 0, (LPARAM)&psn);	//PSN_APPLYを送る
					DestroyWindow(hDlgPrefs);
					hDlgPrefs = NULL;
				}
				i = (int)SendDlgItemMessage(hDlg, IDC_COMBO_COMMAND, CB_GETCURSEL, 0L, 0L);
				if(i<MAX_ACTION_CASE)
				{
					//コントロールを表示
					ShowCommandDialogCtrl(hDlg, TRUE);
					EnableCommandEdit(hDlg, CommandList[i].Number);
				}
				else
				{
					//プラグインのとき
					PREFS prefs;
					RECT rc;
					POINT pt;
					//コントロールを非表示
					ShowCommandDialogCtrl(hDlg, FALSE);
					EnableCommandEdit(hDlg, 1);
					if(plugins[i-MAX_ACTION_CASE].plugin->flags&0x80000000)	//対象を有効にする
					{
						EnableWindow(GetDlgItem(hDlg, IDC_STATIC_COMMANDTARGET), TRUE);
						EnableWindow(GetDlgItem(hDlg, IDC_COMBO_COMMANDTARGET), TRUE);
					}
					//ダイアログを作成
					ZeroMemory(&prefs, sizeof(PREFS));
					plugins[i-MAX_ACTION_CASE].plugin->Config(&prefs, &configparam[i-MAX_ACTION_CASE]);
					hDlgPrefs = CreateDialogParam(prefs.hInstance, MAKEINTRESOURCE(prefs.id), hDlg, prefs.DlgProc, prefs.lParam);
					configparam[i-MAX_ACTION_CASE].bInitialized = TRUE;
					//ダイアログを移動
					GetWindowRect(GetDlgItem(hDlg, IDC_STATIC_BACKGROUND), &rc);
					pt.x = rc.left;
					pt.y = rc.top;
					ScreenToClient(hDlg, &pt);
					SetWindowPos(hDlgPrefs, NULL, pt.x, pt.y, 0, 0, SWP_NOSIZE|SWP_NOZORDER);
				}
			}
			break;
		case IDC_COMBO_SENDKEY:
			if(HIWORD(wParam) == CBN_SELCHANGE)
			{
				if(SendDlgItemMessage(hDlg, IDC_COMBO_SENDKEY, CB_GETCURSEL, 0L, 0L) > 0)
				{
					SendKeyCode = SendKeyCheck(ComboKeyTable[SendDlgItemMessage(hDlg, IDC_COMBO_SENDKEY, CB_GETCURSEL, 0L, 0L)]);
					PostMessage(hDlg, WM_COMBO_REFRESH, 0, 0);
				}
			}
			break;
		case IDC_COMBO_RATIO:
			i = (int)SendDlgItemMessage(hDlg, IDC_COMBO_RATIO, CB_GETCURSEL, 0, 0);
			if(HIWORD(wParam) == CBN_SELCHANGE && i >= 0 && i < ARRAYSIZE(RatioList))
				SetRatioEdits(hDlg, MAKERATIO(RatioList[i].x, RatioList[i].y, RatioList[i].w, RatioList[i].h));
			break;
		case IDC_EDIT_RATIOX:
		case IDC_EDIT_RATIOY:
		case IDC_EDIT_RATIOW:
		case IDC_EDIT_RATIOH:
			if(HIWORD(wParam) == EN_CHANGE)
				SelectRatio(hDlg);
			break;
		case IDC_BUTTON_BUTTONCAPTURE:
			SetDlgItemText(hDlg, IDC_EDIT_BUTTONCODE, TEXT("ツールバーボタンをクリック"));
			SetButtonSearchHook(GetDlgItem(hDlg,IDC_EDIT_BUTTONCODE));
			break;
		case IDC_BUTTON_WINDOWCAPTURE:
			switch(CommandList[SendDlgItemMessage(hDlg, IDC_COMBO_COMMAND, CB_GETCURSEL, 0L, 0L)].Number)
			{
			case 41:
				SetDlgItemText(hDlg, IDC_EDIT_POSX, TEXT("ﾀｲﾄﾙﾊﾞｰ"));
				SetDlgItemText(hDlg, IDC_EDIT_POSY, TEXT("ｸﾘｯｸ"));
				SetWindowHook(GetDlgItem(hDlg,IDC_EDIT_POSX),GetDlgItem(hDlg,IDC_EDIT_POSY),2);
				break;
			case 42:
				SetDlgItemText(hDlg, IDC_EDIT_POSX, TEXT("ﾀｲﾄﾙﾊﾞｰ"));
				SetDlgItemText(hDlg, IDC_EDIT_POSY, TEXT("ｸﾘｯｸ"));
				SetWindowHook(GetDlgItem(hDlg,IDC_EDIT_POSX),GetDlgItem(hDlg,IDC_EDIT_POSY),3);
				break;
			case 55:
				SetDlgItemText(hDlg, IDC_EDIT_POSX, TEXT("ｲﾁｦｱﾜｾ"));
				SetDlgItemText(hDlg, IDC_EDIT_POSY, TEXT("R ｸﾘｯｸ"));
				SetWindowHook(GetDlgItem(hDlg,IDC_EDIT_POSX),GetDlgItem(hDlg,IDC_EDIT_POSY),4);
				break;
			}
			break;
		case IDC_BUTTON_FULLPATH:
			GetDlgItemText(hDlg, IDC_EDIT_FILEPATH, FilePath, _MAX_PATH);
			if(!FilePath[0])
				break;
			if(PathIsRelative(FilePath))
			{	//絶対パスではないとき、絶対パスに変換
				MakeAbsolutePath(FilePath);
			}
			else
			{
				//絶対パスを相対パスに変換
				TCHAR szExePath[MAX_PATH];
				TCHAR szPath[MAX_PATH];
				GetModuleFileName(NULL, szExePath, MAX_PATH);
				CopyText(szPath, FilePath);
				PathRelativePathTo(FilePath, szExePath, FILE_ATTRIBUTE_ARCHIVE, szPath, FILE_ATTRIBUTE_ARCHIVE);
			}
			SetDlgItemText(hDlg, IDC_EDIT_FILEPATH, FilePath);
			break;
		case IDC_BUTTON_FILESEARCH:
			GetDlgItemText(hDlg, IDC_EDIT_FILEPATH, FilePath, _MAX_PATH);
			PickFile(hDlg, FALSE, TEXT("実行ファイル選択"), AllFiles, ARRAYSIZE(AllFiles), FOS_FILEMUSTEXIST, FilePath);
			SetDlgItemText(hDlg, IDC_EDIT_FILEPATH, FilePath);
			break;
		case IDOK:
			int index;
			if(hDlgPrefs)
			{
				PSHNOTIFY psn;
				psn.hdr.code = PSN_APPLY;
				SendMessage(hDlgPrefs, WM_NOTIFY, 0, (LPARAM)&psn);	//PSN_APPLYを送る
				DestroyWindow(hDlgPrefs);
				hDlgPrefs = NULL;
			}
			index = (int)SendDlgItemMessage(hDlg, IDC_COMBO_COMMAND, CB_GETCURSEL, 0L, 0L);
			if(index < 0)
				break;
			LONG RatioKey;
			if(!GetRatioEdits(hDlg, &RatioKey) && index < MAX_ACTION_CASE && CommandList[index].Number == 43)
			{
				ShowMessage(hDlg, TEXT("割合が正しくありません。\n\n・幅と高さは1以上\n・「左 + 幅」と「上 + 高さ」は100以下\nにしてください。"), TEXT("画面の割合で配置"), MB_OK|MB_ICONWARNING);
				break;
			}
			GetDlgItemText(hDlg, IDC_EDIT_WAIT, WaitString, 10);
			CommandEdit->command[CommandEdit->Locate].Wait = StrToInt(WaitString);
			if(index<MAX_ACTION_CASE)
				CommandEdit->command[CommandEdit->Locate].Case = CommandList[index].Number;
			else
				CommandEdit->command[CommandEdit->Locate].Case = 1;
			switch(CommandEdit->command[CommandEdit->Locate].Case)
			{
			case 1:
				CommandEdit->command[CommandEdit->Locate].Key = (LONG)CommandExt.size();
				CopyText(c.path, plugins[index-MAX_ACTION_CASE].szPath);
				c.Key[0] = configparam[index-MAX_ACTION_CASE].argv.nValue[0];
				c.Key[1] = configparam[index-MAX_ACTION_CASE].argv.nValue[1];
				c.Key[2] = configparam[index-MAX_ACTION_CASE].argv.nValue[2];
				c.Key[3] = configparam[index-MAX_ACTION_CASE].argv.nValue[3];
				CopyText(c.Text[0], configparam[index-MAX_ACTION_CASE].argv.szText[0]);
				CopyText(c.Text[1], configparam[index-MAX_ACTION_CASE].argv.szText[1]);
				CopyText(c.Text[2], configparam[index-MAX_ACTION_CASE].argv.szText[2]);
				CopyText(c.Text[3], configparam[index-MAX_ACTION_CASE].argv.szText[3]);
				CommandExt.push_back(c);
				break;
			case 10:
			case 11:
			case 12:
				CommandEdit->command[CommandEdit->Locate].Key = SendKeyCode;
				break;
			case 20:
				GetDlgItemText(hDlg, IDC_EDIT_BUTTONCODE, EditString, 11);
				CommandEdit->command[CommandEdit->Locate].Key = StrToInt(EditString);
				break;
			case 25:
				CommandEdit->command[CommandEdit->Locate].Key = (LONG)CommandExt.size();
				GetDlgItemText(hDlg, IDC_EDIT_COPY, c.Text[0], _MAX_PATH);
				CommandExt.push_back(c);
				break;
			case 30:
				CommandEdit->command[CommandEdit->Locate].Key = (LONG)CommandExt.size();
				GetDlgItemText(hDlg, IDC_EDIT_FILEPATH, c.Text[0], _MAX_PATH);
				GetDlgItemText(hDlg, IDC_EDIT_CMDLINE, c.Text[1], _MAX_PATH);
				CommandExt.push_back(c);
				break;
			case 35:
				CommandEdit->command[CommandEdit->Locate].Key = (LONG)CommandExt.size();
				GetDlgItemText(hDlg, IDC_EDIT_FILEPATH, c.Text[0], _MAX_PATH);
				CommandExt.push_back(c);
				break;
			case 40:
				CommandEdit->command[CommandEdit->Locate].Key = ZorderList[(LONG)SendDlgItemMessage(hDlg, IDC_COMBO_ZORDER, CB_GETCURSEL, 0L, 0L)].Number;
				break;
			case 41:
			case 42:
			case 55:
			case 58:
			case 59:
				GetDlgItemText(hDlg, IDC_EDIT_POSX, EditString, 6);
				GetDlgItemText(hDlg, IDC_EDIT_POSY, WaitString, 6);
				CommandEdit->command[CommandEdit->Locate].Key = MAKELONG(StrToInt(WaitString),StrToInt(EditString));
				break;
			case 43:
				CommandEdit->command[CommandEdit->Locate].Key = RatioKey;
				break;
			case 50:
				if(SendDlgItemMessage(hDlg, IDC_CHECK_ALPHA, BM_GETCHECK , 0L , 0L) == 0)
					CommandEdit->command[CommandEdit->Locate].Key = AlphaScrPos * -1;
				else
					CommandEdit->command[CommandEdit->Locate].Key = AlphaScrPos;
				break;
			case 60:
				if(ScrollScrPos == ScrollScrMin)
				{
					i = SB_PAGELEFT;
					ScrollScrPos = 0;
				}
				else if(ScrollScrPos == ScrollScrMax)
				{
					i = SB_PAGERIGHT;
					ScrollScrPos = 0;
				}
				else if(ScrollScrPos < 0)
				{
					i = SB_LINELEFT;
					ScrollScrPos = abs(ScrollScrPos);
				}
				else
				{
					i = SB_LINERIGHT;
					ScrollScrPos = abs(ScrollScrPos);
				}
				i++;
				if(SendDlgItemMessage(hDlg, IDC_COMBO_SCROLL, CB_GETCURSEL, 0L, 0L) > 0)
					i = i * -1;
				CommandEdit->command[CommandEdit->Locate].Key = MAKELONG(ScrollScrPos, i);
				break;
			case 65:
				GetDlgItemText(hDlg, IDC_EDIT_S_SCROLLLINE, EditString, 6);
				GetDlgItemText(hDlg, IDC_EDIT_S_SCROLLPAGE, WaitString, 6);
				CommandEdit->command[CommandEdit->Locate].Key = MAKELONG(StrToInt(WaitString),StrToInt(EditString));
				break;
			case 70:
			case 71:
				CommandEdit->command[CommandEdit->Locate].Key = (LONG)CommandExt.size();
				GetDlgItemText(hDlg, IDC_EDIT_MESSAGE, c.Text[0], _MAX_PATH);
				c.Key[0] = (int)SendDlgItemMessage(hDlg, IDC_COMBO_MESSAGE, CB_GETCURSEL, 0L, 0L);
				GetDlgItemText(hDlg, IDC_EDIT_WPARAM, c.Text[1], _MAX_PATH);
				c.Key[1] = (int)SendDlgItemMessage(hDlg, IDC_COMBO_WPARAM, CB_GETCURSEL, 0L, 0L);
				GetDlgItemText(hDlg, IDC_EDIT_LPARAM, c.Text[2], _MAX_PATH);
				c.Key[2] = (int)SendDlgItemMessage(hDlg, IDC_COMBO_LPARAM, CB_GETCURSEL, 0L, 0L);
				if(SendDlgItemMessage(hDlg, IDC_CHECK_CONTROL, BM_GETCHECK , 0L , 0L) == 0)
					c.Key[0] += 100;
				CommandExt.push_back(c);
				break;
			}
			switch(SendDlgItemMessage(hDlg, IDC_COMBO_COMMANDTARGET, CB_GETCURSEL, 0L, 0L))
			{
			case 0:
				CommandEdit->command[CommandEdit->Locate].CommandTarget = 0;
				break;
			case 1:
				CommandEdit->command[CommandEdit->Locate].CommandTarget = -1;
				break;
			default:
				i = (int)SendDlgItemMessage(hDlg, IDC_COMBO_COMMANDTARGET, CB_GETCURSEL, 0L, 0L) - 2;
				CommandEdit->command[CommandEdit->Locate].CommandTarget = (i >= 0 && i < (int)Target.size()) ? Target[i].Number : 0;	//設定ファイルの番号のターゲットがないと、何も選ばれていない
				break;
			}
			if(bNew)	//追加
				CommandEdit->Repeat ++;	//コマンドの数を増やす
			EndDialog(hDlg, TRUE);
			break;
		case IDCANCEL:
			EndDialog(hDlg, FALSE);
			break;
		}
		break;
	case WM_HSCROLL:
		switch(GetDlgCtrlID((HWND)lParam))
		{
		case IDC_SLIDER_ALPHA:
			AlphaScrPos = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_ALPHA, TBM_GETPOS, 0, 0);
			if (AlphaScrPos < AlphaScrMin)
				AlphaScrPos = AlphaScrMin;
			if (AlphaScrPos > AlphaScrMax)
				AlphaScrPos = AlphaScrMax;
			SetDlgItemInt(hDlg, IDC_EDIT_ALPHA, AlphaScrPos, TRUE);
			break;
		case IDC_SLIDER_SCROLL:
			ScrollScrPos = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_SCROLL, TBM_GETPOS, 0, 0);
			if (ScrollScrPos < ScrollScrMin)
				ScrollScrPos = ScrollScrMin;
			if (ScrollScrPos > ScrollScrMax)
				ScrollScrPos = ScrollScrMax;
			if(ScrollScrPos == ScrollScrMin || ScrollScrPos == ScrollScrMax)
				FormatText(EditString, TEXT("%d Page"), ScrollScrPos / abs(ScrollScrPos));
			else
				FormatText(EditString, TEXT("%d Line"), ScrollScrPos);
			SetDlgItemText(hDlg, IDC_EDIT_SCROLL, EditString);
			break;
		}
		break;
	case PSM_CHANGED:
		break;
	case WM_COMBO_REFRESH:
		get_keyname(SendKeyCode, KeyName, _MAX_PATH+1);
		SendMessage(GetWindow(GetDlgItem(hDlg, IDC_COMBO_SENDKEY), GW_CHILD), WM_SETTEXT, 0L, (LPARAM)KeyName);
		SendMessage(GetWindow(GetDlgItem(hDlg, IDC_COMBO_SENDKEY), GW_CHILD), EM_SETSEL, lstrlen(KeyName), lstrlen(KeyName));
		break;
	case WM_KEYBOARD_MSG:
		if(!(HIBYTE(SendKeyCode) & HOTKEYF_SHIFT && wParam == VK_SHIFT) &&
			!(HIBYTE(SendKeyCode) & HOTKEYF_CONTROL && wParam == VK_CONTROL) &&
			!(HIBYTE(SendKeyCode) & HOTKEYF_ALT && wParam == VK_MENU) &&
			!(HIBYTE(SendKeyCode) & HOTKEYF_WIN && (wParam == VK_LWIN || wParam == VK_RWIN)))
			SendKeyCode = SendKeyCheck((UINT)wParam);
		PostMessage(hDlg, WM_COMBO_REFRESH, 0, 0);
		break;
	default:
		return FALSE;
	}
	return TRUE;
}

void HighlightWindow(HWND hwnd)
{
	HDC hdc;
	RECT rc;
	HPEN hPen, hPenPre;
	HBRUSH hBrush, hBrushPre;

	hdc = GetWindowDC(hwnd);
	GetWindowRect(hwnd, &rc);
	OffsetRect(&rc, -rc.left, -rc.top);
	hPen = CreatePen(PS_SOLID, 5, RGB(0, 0, 0));
	hPenPre = (HPEN)SelectObject(hdc, hPen);
	hBrush = (HBRUSH)GetStockObject(NULL_BRUSH);
	hBrushPre = (HBRUSH)SelectObject(hdc, hBrush);
	SetROP2(hdc, R2_NOT);
	Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
	SelectObject(hdc, hPenPre);
	DeleteObject(hPen);
	SelectObject(hdc, hBrushPre);
	ReleaseDC(hwnd, hdc);
}
//スタティックコントロールのウィンドウハンドルを取得できるWindowFromPoint
HWND _WindowFromPoint(POINT pt)
{
	HWND hwnd;
	HWND hwndChild;

	hwnd = WindowFromPoint(pt);
	if(hwnd)
	{
		ScreenToClient(hwnd, &pt);
		hwndChild = ChildWindowFromPoint(hwnd, pt);
		if(hwndChild)
			hwnd = hwndChild;
	}
	return hwnd;
}

LRESULT CALLBACK LowLevelKeyboardProc(int code, WPARAM wParam, LPARAM lParam)
{
	if(code<0)
		return CallNextHookEx(hHookKeyboard, code, wParam, lParam);
	return -1;
}
//ファインダーツールアイコンのプロシージャ
LRESULT CALLBACK WndProcFinder(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static BOOL bFile, bClass, bID, bWindowTitle;
	static HICON hIcon1;
	static HICON hIcon2;
	static HCURSOR hCursor1;
	static HCURSOR hCursor2;
	static HWND hwndCurrent = NULL;

	switch(msg)
	{
	case WM_DESTROY:
		if(hHookKeyboard)
			UnhookWindowsHookEx(hHookKeyboard);
		hHookKeyboard = NULL;
		break;
	case WM_MOUSEMOVE:
		if(GetCapture()==hwnd)
		{
			POINT pt;
			HWND hwndPoint;
			GetCursorPos(&pt);
			hwndPoint = _WindowFromPoint(pt);
			if(hwndPoint != hwndCurrent)
			{
				if(hwndCurrent)
					HighlightWindow(hwndCurrent);

				hwndCurrent = hwndPoint;
				HighlightWindow(hwndCurrent);
				if(bFile)
				{
					TCHAR szFileName[MAX_PATH];
					TCHAR drive[_MAX_DRIVE], dir[_MAX_DIR], fname[_MAX_FNAME], fext[_MAX_EXT];
					GetFileNameFromHwnd(hwndCurrent, szFileName, MAX_PATH);
					_tsplitpath_s( szFileName, drive, _MAX_DRIVE, dir, _MAX_DIR, fname, _MAX_FNAME, fext, _MAX_EXT );
					switch(SendDlgItemMessage(GetParent(hwnd), IDC_COMBO_TARGETTYPE, CB_GETCURSEL, 0L, 0L))
					{
					case 0:
						_tmakepath_s( szFileName, _MAX_PATH, NULL, NULL, fname, fext );
						break;
					case 1:
						_tmakepath_s( szFileName, _MAX_PATH, drive, dir, fname, fext );
						break;
					case 2:
						_tmakepath_s( szFileName, _MAX_PATH, NULL, dir, fname, fext );
						break;
					case 3:
						_tmakepath_s( szFileName, _MAX_PATH, drive, NULL, fname, fext );
						break;
					}
					SetDlgItemText(GetParent(hwnd), IDC_EDIT_TARGETFILE, szFileName);
				}
				if(bClass)
				{
					TCHAR szClassName[256] = TEXT("");
					GetClassName(hwndCurrent, szClassName, 256);
					SetDlgItemText(GetParent(hwnd), IDC_EDIT_TARGETCLASS, szClassName);
				}
				if(bID)
				{
					TCHAR szID[256];
					FormatText(szID, TEXT("%d"), GetWindowLongPtr(hwndCurrent, GWLP_ID));
					SetDlgItemText(GetParent(hwnd), IDC_EDIT_TARGETID, szID);
				}
				if(bWindowTitle)
				{
					TCHAR szWindowText[256] = TEXT("");
					GetWindowText(GetAncestor(hwndCurrent, GA_ROOT), szWindowText, 256);
					SetDlgItemText(GetParent(hwnd), IDC_EDIT_TARGEWINDOWTTITLE, szWindowText);
				}
			}
		}
		return 0;
	case WM_LBUTTONDOWN:
		SetDlgItemText(GetParent(hwnd), IDC_EDIT_TARGETFILE, TEXT(""));
		SetDlgItemText(GetParent(hwnd), IDC_EDIT_TARGEWINDOWTTITLE, TEXT(""));
		SetDlgItemText(GetParent(hwnd), IDC_EDIT_TARGETCLASS, TEXT(""));
		SetDlgItemText(GetParent(hwnd), IDC_EDIT_TARGETID, TEXT(""));
		bFile = (SendDlgItemMessage(GetParent(hwnd), IDC_CHECK_GETFILE, BM_GETCHECK, 0, 0) == BST_CHECKED);
		bClass = (SendDlgItemMessage(GetParent(hwnd), IDC_CHECK_GETCLASS, BM_GETCHECK, 0, 0) == BST_CHECKED);
		bID = (SendDlgItemMessage(GetParent(hwnd), IDC_CHECK_GETID, BM_GETCHECK, 0, 0) == BST_CHECKED);
		bWindowTitle = (SendDlgItemMessage(GetParent(hwnd), IDC_CHECK_GETWINDOWTITLE, BM_GETCHECK, 0, 0) == BST_CHECKED);
		hIcon2 = LoadSharedIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_FINDER2));
		hIcon1 = (HICON)SendMessage(hwnd, STM_SETICON, (WPARAM)hIcon2, 0);
		hCursor1 = LoadSharedCursor(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_FINDER));
		hCursor2 = SetCursor(hCursor1);
		SetCapture(hwnd);
		hHookKeyboard = SetWindowsHookEx(WH_KEYBOARD_LL, LowLevelKeyboardProc, GetModuleHandle(NULL), 0);
		return 0;
	case WM_LBUTTONUP:
		ReleaseCapture();
		return 0;
	case WM_CAPTURECHANGED:
		UnhookWindowsHookEx(hHookKeyboard);
		hHookKeyboard = NULL;
		SetCursor(hCursor2);
		SendMessage(hwnd, STM_SETICON, (WPARAM)hIcon1, 0);
		HighlightWindow(hwndCurrent);
		hwndCurrent = NULL;
		return 0;
	}
	return CallWindowProc(WndProcFinderOld, hwnd, msg, wParam, lParam);
}
//ターゲット設定ダイアログ
INT_PTR CALLBACK TargetDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static int nActiveIndex;
	int i, j;
	TCHAR FilePath[_MAX_PATH + 1];
	TCHAR drive[_MAX_DRIVE + 1];
	TCHAR dir[_MAX_DIR + 1];
	TCHAR fname[_MAX_FNAME + 1];
	TCHAR fext[_MAX_EXT + 1];
	TCHAR ClassName[MAX_CLASSNAME + 1];
	TCHAR ControlID[MAX_CLASSNAME + 1];
	TCHAR Title[256];
	static TCHAR TargetType[4][20] = {TEXT("ファイル"), TEXT("フルパス"), TEXT("ルートからのパス"), TEXT("ドライブとファイル")};
	static struct HitTestValue {
		TCHAR Value[30];
		TCHAR Name[30];
	} EtcTarget[12] = {
		{TEXT(""),TEXT("その他の領域")},
		{TEXT(""),TEXT("デスクトップ")},
		{TEXT("HitTestCaptionBar"),TEXT("タイトルバー")},
		{TEXT("HitTestScrollBar"),TEXT("スクロールバー")},
		{TEXT("HitTestBorder"),TEXT("境界線")},
		{TEXT("HitTestMenu"),TEXT("メニュー")},
		{TEXT("HitTestListViewIcon"),TEXT("リストビューアイコン")},
		{TEXT("HitTestTreeViewIcon"),TEXT("ツリービューアイコン")},
		{TEXT("HitTestSystemMenuButton"),TEXT("システムメニューボタン")},
		{TEXT("HitTestMinButton"),TEXT("最小化ボタン")},
		{TEXT("HitTestMaxButton"),TEXT("最大化ボタン")},
		{TEXT("HitTestCloseButton"),TEXT("クローズボタン")},
	};
	TARGETWINDOW t = {0};

	switch (msg)
	{
	case WM_INITDIALOG:
		nActiveIndex = (int)lParam;
		SendDlgItemMessage(hDlg, IDC_COMBO_DEFAULTTHRU, CB_INSERTSTRING, (WPARAM)0, (LPARAM)TEXT("継承しない"));
		SendDlgItemMessage(hDlg, IDC_COMBO_DEFAULTTHRU, CB_INSERTSTRING, (WPARAM)1, (LPARAM)TEXT("Default"));
		for ( i = 0; i < (int)Target.size(); i++ )
		{
			if(Target[i].Comment[0])
			{
				CopyTextN(FilePath, Target[i].Comment, 15);
			}
			else
			{
				CopyTextN(FilePath, Target[i].FileName, 15);
				if(FilePath[0] == 0)
					CopyText(FilePath, TEXT("---"));
				if(Target[i].ControlID[0])
				{
					if(Target[i].ClassName[0])
					{
						CopyTextN(ClassName, Target[i].ClassName, 13);
						AppendFormat(ClassName, TEXT(" ID:%s"), Target[i].ControlID);
					}
					else
					{
						FormatText(ClassName, TEXT("ID:%s"), Target[i].ControlID);
					}
				}
				else
				{
					CopyTextN(ClassName, Target[i].ClassName, 21);
				}
				AppendFormat(FilePath, TEXT(" %s"), ClassName);
			}
			SendDlgItemMessage(hDlg, IDC_COMBO_DEFAULTTHRU, CB_INSERTSTRING, (WPARAM)i + 2, (LPARAM)FilePath);
		}
		if(nActiveIndex != -1)
		{
			SetDlgItemText(hDlg, IDC_EDIT_TARGETFILE, Target[nActiveIndex].FileName);
			switch(Target[nActiveIndex].DefaultThru)
			{
			case -1:
				SendDlgItemMessage(hDlg, IDC_COMBO_DEFAULTTHRU, CB_SETCURSEL, 0, 0L);
				break;
			case 0:
				SendDlgItemMessage(hDlg, IDC_COMBO_DEFAULTTHRU, CB_SETCURSEL, 1, 0L);
				break;
			default:
				for ( j = 0; j < (int)Target.size(); j++ )
				{
					if(Target[nActiveIndex].DefaultThru == Target[j].Number)
						SendDlgItemMessage(hDlg, IDC_COMBO_DEFAULTTHRU, CB_SETCURSEL, j + 2, 0L);
				}
				break;
			}
			if(Target[nActiveIndex].FileName[0])
				SendDlgItemMessage(hDlg, IDC_CHECK_GETFILE, BM_SETCHECK, 1, 0);
			if(Target[nActiveIndex].WindowTitle[0])
				SendDlgItemMessage(hDlg, IDC_CHECK_GETWINDOWTITLE, BM_SETCHECK, 1, 0);
			if(Target[nActiveIndex].ClassName[0])
				SendDlgItemMessage(hDlg, IDC_CHECK_GETCLASS, BM_SETCHECK, 1, 0);
			if(Target[nActiveIndex].ControlID[0])
				SendDlgItemMessage(hDlg, IDC_CHECK_GETID, BM_SETCHECK, 1, 0);
			SendDlgItemMessage(hDlg, IDC_CHECK_HOOKTYPE, BM_SETCHECK, Target[nActiveIndex].HookType, 0);
			SendDlgItemMessage(hDlg, IDC_CHECK_FREESCROLL, BM_SETCHECK, Target[nActiveIndex].FreeScroll, 0);
			SetDlgItemText(hDlg, IDC_EDIT_TARGEWINDOWTTITLE, Target[nActiveIndex].WindowTitle);
			SetDlgItemText(hDlg, IDC_EDIT_TARGETCLASS, Target[nActiveIndex].ClassName);
			SetDlgItemText(hDlg, IDC_EDIT_TARGETID, Target[nActiveIndex].ControlID);
			SetDlgItemText(hDlg, IDC_EDIT_TARGETCOMMENT, Target[nActiveIndex].Comment);
		}
		else
		{
			SendDlgItemMessage(hDlg, IDC_CHECK_GETFILE, BM_SETCHECK, 1, 0);
			SendDlgItemMessage(hDlg, IDC_COMBO_DEFAULTTHRU, CB_SETCURSEL, 1, 0L);
			SendDlgItemMessage(hDlg, IDC_CHECK_HOOKTYPE, BM_SETCHECK, Default.HookType, 0);
			SendDlgItemMessage(hDlg, IDC_CHECK_FREESCROLL, BM_SETCHECK, Default.FreeScroll, 0);
			nActiveIndex = (int)Target.size();
		}
		for ( i = 0; i <= 3; i++ )
			SendDlgItemMessage(hDlg, IDC_COMBO_TARGETTYPE, CB_INSERTSTRING, (WPARAM)i, (LPARAM)TargetType[i]);
		if(nActiveIndex == (int)Target.size())
			_tsplitpath_s( TEXT(""), drive, _MAX_DRIVE, dir, _MAX_DIR, NULL, 0, NULL, 0 );
		else
			_tsplitpath_s( Target[nActiveIndex].FileName, drive, _MAX_DRIVE, dir, _MAX_DIR, NULL, 0, NULL, 0 );
		if(drive[0] && dir[0])
			SendDlgItemMessage(hDlg, IDC_COMBO_TARGETTYPE, CB_SETCURSEL, 1, 0L);	//フルパス
		else if(!drive[0] && dir[0])
			SendDlgItemMessage(hDlg, IDC_COMBO_TARGETTYPE, CB_SETCURSEL, 2, 0L);	//ルートからのパス
		else if(drive[0] && !dir[0])
			SendDlgItemMessage(hDlg, IDC_COMBO_TARGETTYPE, CB_SETCURSEL, 3, 0L);	//ドライブとファイル
		else
			SendDlgItemMessage(hDlg, IDC_COMBO_TARGETTYPE, CB_SETCURSEL, 0, 0L);	//ファイル
		for ( i = 0; i < 12; i++ )
			SendDlgItemMessage(hDlg, IDC_COMBO_ETCTARGET, CB_INSERTSTRING, (WPARAM)i, (LPARAM)EtcTarget[i].Name);
		SendDlgItemMessage(hDlg, IDC_COMBO_ETCTARGET, CB_SETCURSEL, 0, 0L);
		WndProcFinderOld = (WNDPROC)SetWindowLongPtr(GetDlgItem(hDlg, IDC_STATIC_FINDER), GWLP_WNDPROC, (LONG_PTR)WndProcFinder);
		break;
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDC_COMBO_ETCTARGET:
			if(HIWORD(wParam)==CBN_SELCHANGE)
			{
				switch(SendDlgItemMessage(hDlg, IDC_COMBO_ETCTARGET, CB_GETCURSEL, 0L, 0L))
				{
				case 0:
					break;
				case 1:
					SetDlgItemText(hDlg, IDC_EDIT_TARGETFILE, TEXT("Desktop"));
					SetDlgItemText(hDlg, IDC_EDIT_TARGETCLASS, TEXT(""));
					break;
				default:
					GetDlgItemText(hDlg, IDC_EDIT_TARGETFILE, FilePath, _MAX_PATH);
					if(lstrcmpi(FilePath, TEXT("Desktop")) == 0)
						SetDlgItemText(hDlg, IDC_EDIT_TARGETFILE, TEXT(""));
					SetDlgItemText(hDlg, IDC_EDIT_TARGETCLASS, EtcTarget[SendDlgItemMessage(hDlg, IDC_COMBO_ETCTARGET, CB_GETCURSEL, 0L, 0L)].Value);
					break;
				}
				SendDlgItemMessage(hDlg, IDC_COMBO_ETCTARGET, CB_SETCURSEL, 0, 0L);
			}
			break;
		case IDC_BUTTON_SETFILENAME:
			SetWindowHook(hDlg,NULL,1);
			if(SendDlgItemMessage(hDlg, IDC_CHECK_GETFILE, BM_GETCHECK , 0L , 0L) == 1)
				SetDlgItemText(hDlg, IDC_EDIT_TARGETFILE, TEXT("ウィンドウをクリック"));
			if(SendDlgItemMessage(hDlg, IDC_CHECK_GETCLASS, BM_GETCHECK , 0L , 0L) == 1)
				SetDlgItemText(hDlg, IDC_EDIT_TARGETCLASS, TEXT("ウィンドウをクリック"));
			if(SendDlgItemMessage(hDlg, IDC_CHECK_GETID, BM_GETCHECK , 0L , 0L) == 1)
				SetDlgItemText(hDlg, IDC_EDIT_TARGETID, TEXT("クリック"));
			if(SendDlgItemMessage(hDlg, IDC_CHECK_GETWINDOWTITLE, BM_GETCHECK , 0L , 0L) == 1)
				SetDlgItemText(hDlg, IDC_EDIT_TARGEWINDOWTTITLE, TEXT("ウィンドウをクリック"));
			break;
		case IDC_BUTTON_TARGETSEARCH:
			GetDlgItemText(hDlg, IDC_EDIT_TARGETFILE, FilePath, _MAX_PATH);
			PickFile(hDlg, FALSE, TEXT("対象ファイル選択"), AllFiles, ARRAYSIZE(AllFiles), FOS_FILEMUSTEXIST, FilePath);
			_tsplitpath_s( FilePath, drive, _MAX_DRIVE, dir, _MAX_DIR, fname, _MAX_FNAME, fext, _MAX_EXT );
			switch(SendDlgItemMessage(hDlg, IDC_COMBO_TARGETTYPE, CB_GETCURSEL, 0L, 0L))
			{
			case 0:
				_tmakepath_s( FilePath, _MAX_PATH, NULL, NULL, fname, fext );
				break;
			case 1:
				_tmakepath_s( FilePath, _MAX_PATH, drive, dir, fname, fext );
				break;
			case 2:
				_tmakepath_s( FilePath, _MAX_PATH, NULL, dir, fname, fext );
				break;
			case 3:
				_tmakepath_s( FilePath, _MAX_PATH, drive, NULL, fname, fext );
				break;
			}
			SetDlgItemText(hDlg, IDC_EDIT_TARGETFILE, FilePath);
			break;
		case IDOK:
			GetDlgItemText(hDlg, IDC_EDIT_TARGETFILE, t.FileName, _MAX_PATH);
			GetDlgItemText(hDlg, IDC_EDIT_TARGEWINDOWTTITLE, t.WindowTitle, 256);
			GetDlgItemText(hDlg, IDC_EDIT_TARGETCLASS, t.ClassName, MAX_CLASSNAME);
			GetDlgItemText(hDlg, IDC_EDIT_TARGETID, t.ControlID, 19);
			GetDlgItemText(hDlg, IDC_EDIT_TARGETCOMMENT, t.Comment, MAX_COMMENT);
			switch(SendDlgItemMessage(hDlg, IDC_COMBO_DEFAULTTHRU, CB_GETCURSEL, 0L, 0L))
			{
			case 0:
				t.DefaultThru = -1;
				break;
			case 1:
				t.DefaultThru = 0;
				break;
			default:
				i = (int)SendDlgItemMessage(hDlg, IDC_COMBO_DEFAULTTHRU, CB_GETCURSEL, 0L, 0L) - 2;
				t.DefaultThru = (i >= 0 && i < (int)Target.size()) ? Target[i].Number : -1;	//継承先がない
				break;
			}
			t.HookType = (BOOL)SendDlgItemMessage(hDlg, IDC_CHECK_HOOKTYPE, BM_GETCHECK , 0L , 0L);
			t.FreeScroll = (BOOL)SendDlgItemMessage(hDlg, IDC_CHECK_FREESCROLL, BM_GETCHECK , 0L , 0L);
			if(nActiveIndex == (int)Target.size())
			{
				//追加
				t.Number = MinTargetNumber();
				Target.push_back(t);
			}
			else
			{
				//編集
				t.Number = Target[nActiveIndex].Number;
				Target[nActiveIndex] = t;
			}

			IniChange = TRUE;
			WindowUnHook();
			EndDialog(hDlg, TRUE);
			break;
		case IDCANCEL:
			WindowUnHook();
			EndDialog(hDlg, FALSE);
			break;
		}
		break;
	case MAUHOOK_MSG:
		GetFileName( FilePath, ClassName, ControlID, Title );
		_tsplitpath_s( FilePath, drive, _MAX_DRIVE, dir, _MAX_DIR, fname, _MAX_FNAME, fext, _MAX_EXT );
		switch(SendDlgItemMessage(hDlg, IDC_COMBO_TARGETTYPE, CB_GETCURSEL, 0L, 0L))
		{
		case 0:
			_tmakepath_s( FilePath, _MAX_PATH, NULL, NULL, fname, fext );
			break;
		case 1:
			_tmakepath_s( FilePath, _MAX_PATH, drive, dir, fname, fext );
			break;
		case 2:
			_tmakepath_s( FilePath, _MAX_PATH, NULL, dir, fname, fext );
			break;
		case 3:
			_tmakepath_s( FilePath, _MAX_PATH, drive, NULL, fname, fext );
			break;
		}
		if(SendDlgItemMessage(hDlg, IDC_CHECK_GETFILE, BM_GETCHECK , 0L , 0L) == 1)
			SetDlgItemText(hDlg, IDC_EDIT_TARGETFILE, FilePath);
		else
			SetDlgItemText(hDlg, IDC_EDIT_TARGETFILE, TEXT(""));
		if(SendDlgItemMessage(hDlg, IDC_CHECK_GETCLASS, BM_GETCHECK , 0L , 0L) == 1)
			SetDlgItemText(hDlg, IDC_EDIT_TARGETCLASS, ClassName);
		if(SendDlgItemMessage(hDlg, IDC_CHECK_GETID, BM_GETCHECK , 0L , 0L) == 1)
			SetDlgItemText(hDlg, IDC_EDIT_TARGETID, ControlID);
		if(SendDlgItemMessage(hDlg, IDC_CHECK_GETWINDOWTITLE, BM_GETCHECK , 0L , 0L) == 1)
			SetDlgItemText(hDlg, IDC_EDIT_TARGEWINDOWTTITLE, Title);
		break;
	default:
		return FALSE;
	}
	return TRUE;
}

void CommandDelete(COMMAND *CommandEdit)
{
	int i;
	for ( i = CommandEdit->Locate; i < (CommandEdit->Repeat - 1); i++ )
	{
		CommandEdit->command[i].Case = CommandEdit->command[i + 1].Case;
		CommandEdit->command[i].CommandTarget = CommandEdit->command[i + 1].CommandTarget;
		CommandEdit->command[i].Wait = CommandEdit->command[i + 1].Wait;
		CommandEdit->command[i].Key = CommandEdit->command[i + 1].Key;
	}
	CommandEdit->command[CommandEdit->Repeat - 1].Case = 0;
	CommandEdit->command[CommandEdit->Repeat - 1].CommandTarget = 0;
	CommandEdit->command[CommandEdit->Repeat - 1].Wait = 0;
	CommandEdit->command[CommandEdit->Repeat - 1].Key = 0;
	CommandEdit->Repeat --;
}

void EnableCommandItem(HWND hDlg, int nActiveIndexC, int MaxCommand)
{
	if(MaxCommand >= MAX_ACTION_REPEAT)
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDADD), FALSE);
	else
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDADD), TRUE);
	if(nActiveIndexC == -1)
	{
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDEDIT), FALSE);
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDDELETE), FALSE);
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDUP), FALSE);
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDDOWN), FALSE);
	}
	else
	{
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDEDIT), TRUE);
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDDELETE), TRUE);
		if(nActiveIndexC <= 0 || nActiveIndexC == MaxCommand)
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDUP), FALSE);
		else
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDUP), TRUE);
		if(nActiveIndexC == -1 || nActiveIndexC >= MaxCommand - 1)
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDDOWN), FALSE);
		else
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_COMMANDDOWN), TRUE);
	}
}
//アクション設定ダイアログ
void EnableModifierItems(HWND hDlg, BOOL Enable)
{
	EnableWindow(GetDlgItem(hDlg, IDC_CHECK_CONTROL), Enable);
	EnableWindow(GetDlgItem(hDlg, IDC_CHECK_SHIFT), Enable);
	EnableWindow(GetDlgItem(hDlg, IDC_CHECK_ALT), Enable);
	EnableWindow(GetDlgItem(hDlg, IDC_CHECK_WIN), Enable);
}

//「アクション設定」の、始めるボタンの一覧
static const struct { int Button; int ID; } StartButtons[] = {
	{BUTTON_L, IDC_RADIO_L},
	{BUTTON_M, IDC_RADIO_M},
	{BUTTON_R, IDC_RADIO_R},
	{BUTTON_X1, IDC_RADIO_X1},
	{BUTTON_X2, IDC_RADIO_X2},
	{WHEEL_UP, IDC_RADIO_WHEELUP},
	{WHEEL_DOWN, IDC_RADIO_WHEELDOWN},
	{WHEEL_LEFT, IDC_RADIO_WHEELLEFT},
	{WHEEL_RIGHT, IDC_RADIO_WHEELRIGHT},
	{CORNER_TOP_A, IDC_RADIO_TOP_A},
	{CORNER_BOTTOM_A, IDC_RADIO_BOTTOM_A},
	{CORNER_LEFT_A, IDC_RADIO_LEFT_A},
	{CORNER_RIGHT_A, IDC_RADIO_RIGHT_A},
	{CORNER_TOPLEFT, IDC_RADIO_TOPLEFT},
	{CORNER_TOPRIGHT, IDC_RADIO_TOPRIGHT},
	{CORNER_BOTTOMLEFT, IDC_RADIO_BOTTOMLEFT},
	{CORNER_BOTTOMRIGHT, IDC_RADIO_BOTTOMRIGHT},
	{CORNER_TOP_B, IDC_RADIO_TOP_B},
	{CORNER_BOTTOM_B, IDC_RADIO_BOTTOM_B},
	{CORNER_LEFT_B, IDC_RADIO_LEFT_B},
	{CORNER_RIGHT_B, IDC_RADIO_RIGHT_B},
	{CORNER_TOP_C, IDC_RADIO_TOP_C},
	{CORNER_BOTTOM_C, IDC_RADIO_BOTTOM_C},
	{CORNER_LEFT_C, IDC_RADIO_LEFT_C},
	{CORNER_RIGHT_C, IDC_RADIO_RIGHT_C},
};

static const struct { BYTE Modifier; int ID; } ModifierChecks[] = {
	{MODIFIER_CONTROL, IDC_CHECK_CONTROL}, {MODIFIER_SHIFT, IDC_CHECK_SHIFT}, {MODIFIER_ALT, IDC_CHECK_ALT}, {MODIFIER_WIN, IDC_CHECK_WIN}};

static void SelectStartButton(HWND hDlg, int Button)
{
	for(int i=0; i<ARRAYSIZE(StartButtons); i++)
		SendDlgItemMessage(hDlg, StartButtons[i].ID, BM_SETCHECK, StartButtons[i].Button == Button, 0);
}

//同じターゲットの同じ操作に、すでにアクションが登録されているか。なければ-1
static int FindSameAction(const EXECUTECOMMAND& a, int Except)
{
	for(int i=0; i<(int)Action.size(); i++)
	{
		if(i != Except && Action[i].TargetNumber == a.TargetNumber && Action[i].Button == a.Button &&
			Action[i].Modifier == a.Modifier && memcmp(Action[i].Move, a.Move, sizeof(a.Move)) == 0)
			return i;
	}
	return -1;
}

//--------------------------------------------------------------------------- 描いて入力

//枠の中で行った操作。判定の手順は、実際のジェスチャー(MouseGestureOnMouseMoveとMouseGesture)と同じ
typedef struct tagDRAWGESTURE {
	int Button;	//0: まだ何もしていない
	int Move[MAX_GESTURE_LEVEL];
	BYTE Modifier;
	int Level;
	BOOL Pressed;	//ボタンを押している
	BOOL Finished;	//この後の動きは使わない
	POINT DefPos, LastPos;
	std::vector<POINT> Trail;	//枠の中の座標
}DRAWGESTURE;
static DRAWGESTURE Draw;
#define MAX_DRAWTRAIL	5000
#define ID_DRAWHOLDTIMER	1

static void DrawAddTrail(HWND hWnd, POINT Pos)
{
	ScreenToClient(hWnd, &Pos);
	if(Draw.Trail.size() < MAX_DRAWTRAIL)
		Draw.Trail.push_back(Pos);
	InvalidateRect(hWnd, NULL, FALSE);
}

static void DrawStart(HWND hWnd, int Button)
{
	POINT Pos;

	GetCursorPos(&Pos);
	Draw = DRAWGESTURE();
	Draw.Button = Button;
	Draw.Modifier = GetPressedModifier();
	Draw.DefPos = Draw.LastPos = Pos;
	MaskMenuModifier(hMainWindow);	//キーを離したときに、メニューやスタートが開かないようにする
	InvalidateRect(hWnd, NULL, FALSE);
}

//ボタンを押したまま、別のボタンやホイールを使った
static void DrawCombine(int Move)
{
	if(Draw.Finished)
		return;
	ZeroMemory(Draw.Move, sizeof(Draw.Move));
	Draw.Move[0] = Move;
	Draw.Level = 0;
	Draw.Finished = TRUE;
}

static void DrawButtonDown(HWND hWnd, int Button, BOOL Double)
{
	if(Draw.Pressed)
	{
		if(Button != Draw.Button)
			DrawCombine(Button);
	}
	else
	{
		DrawStart(hWnd, Button);
		SetCapture(hWnd);
		Draw.Pressed = TRUE;
		if(Double)
			DrawCombine(Button);
		else
		{
			DrawAddTrail(hWnd, Draw.LastPos);
			SetTimer(hWnd, ID_DRAWHOLDTIMER, GestureTimeOut, NULL);
		}
	}
	SendMessage(GetParent(hWnd), DRAWGESTURE_MSG, 0, 0);
}

static void DrawMove(HWND hWnd)
{
	POINT Pos;
	int x, y, Threshold;

	if(!Draw.Pressed || Draw.Finished)
		return;
	GetCursorPos(&Pos);
	x = Pos.x - Draw.LastPos.x;
	y = Pos.y - Draw.LastPos.y;
	Threshold = ScaleForCursor(MoveQuantity < 5 ? MoveQuantity : 5);
	if(x * x + y * y >= Threshold * Threshold)
	{
		if(Draw.Level > 0 && Draw.Move[Draw.Level - 1] == GetGestureMove(x, y, Draw.Level, Draw.Move[0]))
			Draw.DefPos = Pos;
		Draw.LastPos = Pos;
		DrawAddTrail(hWnd, Pos);
	}
	if(Draw.Level >= MAX_GESTURE_LEVEL)
		return;
	x = Pos.x - Draw.DefPos.x;
	y = Pos.y - Draw.DefPos.y;
	Threshold = ScaleForCursor(MoveQuantity);
	if(x * x + y * y >= Threshold * Threshold)
	{
		int Move = GetGestureMove(x, y, Draw.Level, Draw.Move[0]);
		if(Draw.Level == 0 || Move != Draw.Move[Draw.Level - 1])
		{
			Draw.Move[Draw.Level++] = Move;
			SendMessage(GetParent(hWnd), DRAWGESTURE_MSG, 0, 0);
		}
	}
}

static void DrawEnd(HWND hWnd)
{
	KillTimer(hWnd, ID_DRAWHOLDTIMER);
	Draw.Pressed = FALSE;
	if(GetCapture() == hWnd)
		ReleaseCapture();
	SendMessage(GetParent(hWnd), DRAWGESTURE_MSG, 0, 0);
}

static void DrawPaint(HWND hWnd)
{
	PAINTSTRUCT ps;
	RECT rc;
	HDC hdc = BeginPaint(hWnd, &ps), hdcMem = CreateCompatibleDC(hdc);
	HBITMAP hBitmap;
	HGDIOBJ hOldBitmap;

	GetClientRect(hWnd, &rc);
	hBitmap = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
	hOldBitmap = SelectObject(hdcMem, hBitmap);
	//入力欄と同じ配色にする。ダークモードのときも親が決める
	FillRect(hdcMem, &rc, (HBRUSH)SendMessage(GetParent(hWnd), WM_CTLCOLOREDIT, (WPARAM)hdcMem, (LPARAM)hWnd));
	if(Draw.Trail.size() > 1)
	{
		HPEN hPen = CreatePen(PS_SOLID, MulDiv(3, GetDpiForWindow(hWnd), 96), GetTextColor(hdcMem));
		HGDIOBJ hOldPen = SelectObject(hdcMem, hPen);
		Polyline(hdcMem, &Draw.Trail[0], (int)Draw.Trail.size());
		SelectObject(hdcMem, hOldPen);
		DeleteObject(hPen);
	}
	BitBlt(hdc, 0, 0, rc.right, rc.bottom, hdcMem, 0, 0, SRCCOPY);
	SelectObject(hdcMem, hOldBitmap);
	DeleteObject(hBitmap);
	DeleteDC(hdcMem);
	EndPaint(hWnd, &ps);
}

static LRESULT CALLBACK DrawPadProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uId, DWORD_PTR)
{
	switch(msg)
	{
	case WM_LBUTTONDOWN:
	case WM_LBUTTONDBLCLK:
		DrawButtonDown(hWnd, BUTTON_L, msg == WM_LBUTTONDBLCLK);
		return 0;
	case WM_MBUTTONDOWN:
	case WM_MBUTTONDBLCLK:
		DrawButtonDown(hWnd, BUTTON_M, msg == WM_MBUTTONDBLCLK);
		return 0;
	case WM_RBUTTONDOWN:
	case WM_RBUTTONDBLCLK:
		DrawButtonDown(hWnd, BUTTON_R, msg == WM_RBUTTONDBLCLK);
		return 0;
	case WM_XBUTTONDOWN:
	case WM_XBUTTONDBLCLK:
		DrawButtonDown(hWnd, HIWORD(wParam) == XBUTTON1 ? BUTTON_X1 : BUTTON_X2, msg == WM_XBUTTONDBLCLK);
		return TRUE;
	case WM_LBUTTONUP:
	case WM_MBUTTONUP:
	case WM_RBUTTONUP:
	case WM_XBUTTONUP:
		//すべてのボタンを離すまでを1回の操作にする
		if(Draw.Pressed && !(wParam & (MK_LBUTTON|MK_MBUTTON|MK_RBUTTON|MK_XBUTTON1|MK_XBUTTON2)))
		{
			DrawMove(hWnd);
			DrawEnd(hWnd);
		}
		return msg == WM_XBUTTONUP;
	case WM_MOUSEMOVE:
		DrawMove(hWnd);
		return 0;
	case WM_MOUSEWHEEL:
	case WM_MOUSEHWHEEL:
	{
		int Wheel = (msg == WM_MOUSEWHEEL) ?
			(GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? WHEEL_UP : WHEEL_DOWN) : (GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? WHEEL_RIGHT : WHEEL_LEFT);
		if(!Draw.Pressed)
			DrawStart(hWnd, Wheel);
		else if(msg == WM_MOUSEWHEEL)	//ボタンと横のホイールの組み合わせは、ジェスチャーとして使えない
			DrawCombine(Wheel);
		SendMessage(GetParent(hWnd), DRAWGESTURE_MSG, 0, 0);
		return 0;
	}
	case WM_TIMER:
		if(wParam != ID_DRAWHOLDTIMER)
			break;
		KillTimer(hWnd, ID_DRAWHOLDTIMER);
		if(Draw.Pressed && Draw.Level == 0)
		{
			POINT Pos;
			int Threshold = ScaleForCursor(GestureStartQuantity);
			GetCursorPos(&Pos);
			Pos.x -= Draw.DefPos.x;
			Pos.y -= Draw.DefPos.y;
			if(Pos.x * Pos.x + Pos.y * Pos.y < Threshold * Threshold)
				DrawCombine(MOVE_HOLD);
			SendMessage(GetParent(hWnd), DRAWGESTURE_MSG, 0, 0);
		}
		return 0;
	case WM_CAPTURECHANGED:
		if(Draw.Pressed && (HWND)lParam != hWnd)	//途中で別の画面が出た。中途半端な操作は使わない
		{
			KillTimer(hWnd, ID_DRAWHOLDTIMER);
			Draw = DRAWGESTURE();
			InvalidateRect(hWnd, NULL, FALSE);
			SendMessage(GetParent(hWnd), DRAWGESTURE_MSG, 0, 0);
		}
		return 0;
	case WM_CONTEXTMENU:
		return 0;
	case WM_ERASEBKGND:
		return TRUE;
	case WM_PAINT:
		DrawPaint(hWnd);
		return 0;
	case WM_NCDESTROY:
		RemoveWindowSubclass(hWnd, DrawPadProc, uId);
		break;
	}
	return DefSubclassProc(hWnd, msg, wParam, lParam);
}

//OKで閉じるとTRUEを返す。結果はDrawに残る
static INT_PTR CALLBACK DrawGestureDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch(msg)
	{
	case WM_INITDIALOG:
		Draw = DRAWGESTURE();
		SetWindowSubclass(GetDlgItem(hDlg, IDC_STATIC_DRAWPAD), DrawPadProc, 2, 0);
		return TRUE;
	case DRAWGESTURE_MSG:
	{
		TCHAR szText[200] = TEXT("");
		if(Draw.Button)
			GetGestureString(&Draw.Modifier, &Draw.Button, Draw.Move, szText, ARRAYSIZE(szText));
		SetDlgItemText(hDlg, IDC_EDIT_DRAWRESULT, szText);
		EnableWindow(GetDlgItem(hDlg, IDOK), Draw.Button && !Draw.Pressed);
		return TRUE;
	}
	case WM_MOUSEWHEEL:
	case WM_MOUSEHWHEEL:
	{
		//Windowsの設定によっては、枠の上で回しても、選択中のボタンのほうに届く
		HWND hPad = GetDlgItem(hDlg, IDC_STATIC_DRAWPAD);
		POINT Pos = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		RECT rc;
		GetWindowRect(hPad, &rc);
		if(PtInRect(&rc, Pos))
			SendMessage(hPad, msg, wParam, lParam);
		return TRUE;
	}
	case WM_SYSCOMMAND:
		//Altを押しながら描いた後に、メニューの操作待ちにならないようにする
		if((wParam & 0xFFF0) == SC_KEYMENU && lParam == 0)
			return TRUE;
		return FALSE;
	case WM_COMMAND:
		if(LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
			EndDialog(hDlg, LOWORD(wParam) == IDOK && Draw.Button);
		return TRUE;
	}
	return FALSE;
}

INT_PTR CALLBACK ActionDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static int Locate;
	static BOOL bNew;
	static COMMAND CommandEdit;
	static HWND hLVC;
	static int GestureButton, EditGestureLevel, EditMove[MAX_GESTURE_LEVEL];
	NMHDR *lpnmhdr;
	int nActiveIndexC;
	TCHAR Code[30], MoveS[12];
	int i, Move;
	EXECUTECOMMAND a = {0};
	RECT rc;
	LV_COLUMN lvcol;

	switch (msg)
	{
	case WM_INITDIALOG:
		//static変数の初期化
		Locate = LOWORD(lParam);	//LV_ActionLocate
		bNew = (Locate < (int)Action.size()) ? FALSE : TRUE;
		CommandEdit.Locate = 0;
		CommandEdit.Repeat = 0;
		for ( i = 0; i < MAX_ACTION_REPEAT; i++ )
		{
			CommandEdit.command[i].Case = 0;
			CommandEdit.command[i].CommandTarget = 0;
			CommandEdit.command[i].Wait = 0;
			CommandEdit.command[i].Key = 0;
		}
		if(bNew)
		{
			GestureButton = 3;
			EditGestureLevel = 0;
			for(i=0; i<MAX_GESTURE_LEVEL; i++)
				EditMove[i] = 0;
		}
		else
		{
			CommandEdit.Repeat = Action[Locate].Repeat;
			for ( i = 0; i < Action[Locate].Repeat; i++ )
			{
				CommandEdit.command[i].Case = Action[Locate].command[i].Case;
				CommandEdit.command[i].CommandTarget = Action[Locate].command[i].CommandTarget;
				CommandEdit.command[i].Wait = Action[Locate].command[i].Wait;
				CommandEdit.command[i].Key = Action[Locate].command[i].Key;
			}
			GestureButton = Action[Locate].Button;
			for(i=0; i<MAX_GESTURE_LEVEL; i++)
			{
				if(Action[Locate].Move[i] != 0)
					EditGestureLevel = i + 1;
				EditMove[i] = Action[Locate].Move[i];
			}
		}
		hLVC = GetDlgItem(hDlg, IDC_LIST_COMMAND);
		SetWindowTheme(hLVC, L"Explorer", NULL);

		//コントロールの初期化
		SetDlgItemText(hDlg, IDC_BUTTON_UP, MoveUp);
		SetDlgItemText(hDlg, IDC_BUTTON_DOWN, MoveDown);
		SetDlgItemText(hDlg, IDC_BUTTON_LEFT, MoveLeft);
		SetDlgItemText(hDlg, IDC_BUTTON_RIGHT, MoveRight);
		SetDlgItemText(hDlg, IDC_BUTTON_UPLEFT, MoveUpLeft);
		SetDlgItemText(hDlg, IDC_BUTTON_UPRIGHT, MoveUpRight);
		SetDlgItemText(hDlg, IDC_BUTTON_DOWNLEFT, MoveDownLeft);
		SetDlgItemText(hDlg, IDC_BUTTON_DOWNRIGHT, MoveDownRight);
		CopyText(MoveS, TEXT("～ W"));
		AppendText(MoveS, MoveUp);
		SetDlgItemText(hDlg, IDC_BUTTON_TOWHEELUP, MoveS);
		CopyText(MoveS, TEXT("～ W"));
		AppendText(MoveS, MoveDown);
		SetDlgItemText(hDlg, IDC_BUTTON_TOWHEELDOWN, MoveS);
		CopyText(MoveS, TEXT("～ W"));
		AppendText(MoveS, MoveLeft);
		SetDlgItemText(hDlg, IDC_BUTTON_TOWHEELLEFT, MoveS);
		CopyText(MoveS, TEXT("～ W"));
		AppendText(MoveS, MoveRight);
		SetDlgItemText(hDlg, IDC_BUTTON_TOWHEELRIGHT, MoveS);
		CopyText(MoveS, MoveUp);
		SetDlgItemText(hDlg, IDC_RADIO_WHEELUP, MoveS);
		CopyText(MoveS, MoveDown);
		SetDlgItemText(hDlg, IDC_RADIO_WHEELDOWN, MoveS);
		CopyText(MoveS, MoveLeft);
		SetDlgItemText(hDlg, IDC_RADIO_WHEELLEFT, MoveS);
		CopyText(MoveS, MoveRight);
		SetDlgItemText(hDlg, IDC_RADIO_WHEELRIGHT, MoveS);
		for ( i = 0; i < (int)Target.size(); i++ )
		{
			TCHAR TempMainText[_MAX_PATH + 1], TempSubText[_MAX_PATH + 1];

			if(Target[i].Comment[0])
			{
				CopyTextN(TempMainText, Target[i].Comment, 15);
			}
			else
			{
				CopyTextN(TempMainText, Target[i].FileName, 15);
				if(TempMainText[0] == 0)
					CopyText(TempMainText, TEXT("---"));
				if(Target[i].ControlID[0])
				{
					if(Target[i].ClassName[0])
					{
						CopyTextN(TempSubText, Target[i].ClassName, 13);
						AppendFormat(TempSubText, TEXT(" ID:%s"), Target[i].ControlID);
					}
					else
					{
						FormatText(TempSubText, TEXT("ID:%s"), Target[i].ControlID);
					}
				}
				else
				{
					CopyTextN(TempSubText, Target[i].ClassName, 21);
				}
				AppendFormat(TempMainText, TEXT(" %s"), TempSubText);
			}
			SendDlgItemMessage(hDlg, IDC_COMBO_TARGET, CB_INSERTSTRING, (WPARAM)i, (LPARAM)TempMainText);
		}
		SendDlgItemMessage(hDlg, IDC_COMBO_TARGET, CB_INSERTSTRING, (WPARAM)(int)Target.size(), (LPARAM)TEXT("Default"));
		if(HIWORD(lParam) == 0)	//SelectedTargetNumber
		{
			SendDlgItemMessage(hDlg, IDC_COMBO_TARGET, CB_SETCURSEL, (WPARAM)(int)Target.size(), 0L);
		}
		else
		{
			for(i = 0; i < (int)Target.size(); i++)
			{
				if(HIWORD(lParam) == Target[i].Number)
					SendDlgItemMessage(hDlg, IDC_COMBO_TARGET, CB_SETCURSEL, (WPARAM)i, 0L);
			}
		}

		ListView_SetExtendedListViewStyle(hLVC, ListView_GetExtendedListViewStyle(hLVC)|LVS_EX_FULLROWSELECT);
		GetClientRect(hLVC, &rc);
		lvcol.mask = LVCF_FMT | LVCF_SUBITEM | LVCF_TEXT | LVCF_WIDTH;
		lvcol.fmt = LVCFMT_LEFT;
		lvcol.cx = (rc.right - GetSystemMetrics(SM_CXVSCROLL) - 2) / 2;
		lvcol.pszText = TEXT("Case");
		lvcol.iSubItem = 0;
		ListView_InsertColumn(hLVC, 0, &lvcol);
		lvcol.cx = (rc.right - GetSystemMetrics(SM_CXVSCROLL) - 2) / 2;
		lvcol.pszText = TEXT("Value");
		lvcol.iSubItem = 1;
		ListView_InsertColumn(hLVC, 1, &lvcol);

		if(!bNew)
		{
			if(Action[Locate].Modifier & MODIFIER_DISABLE)
			{
				EnableModifierItems(hDlg, FALSE);
			}
			else
			{
				SendDlgItemMessage(hDlg, IDC_CHECK_MODIFIERKEY, BM_SETCHECK, 1, 0);
				if(Action[Locate].Modifier & MODIFIER_CONTROL)
					SendDlgItemMessage(hDlg, IDC_CHECK_CONTROL, BM_SETCHECK, 1, 0);
				if(Action[Locate].Modifier & MODIFIER_SHIFT)
					SendDlgItemMessage(hDlg, IDC_CHECK_SHIFT, BM_SETCHECK, 1, 0);
				if(Action[Locate].Modifier & MODIFIER_ALT)
					SendDlgItemMessage(hDlg, IDC_CHECK_ALT, BM_SETCHECK, 1, 0);
				if(Action[Locate].Modifier & MODIFIER_WIN)
					SendDlgItemMessage(hDlg, IDC_CHECK_WIN, BM_SETCHECK, 1, 0);
			}
			for(i=0; i<CommandEdit.Repeat; i++)
				InsertCommandItem(hLVC, CommandEdit.command[i].Case, CommandEdit.command[i].Key, i, 0);
			SetDlgItemText(hDlg, IDC_EDIT_COMMENT, Action[Locate].Comment);
		}
		else
		{
			EnableModifierItems(hDlg, FALSE);
		}

		SelectStartButton(hDlg, GestureButton);

		GetGestureString(NULL, &GestureButton, EditMove, Code, 30);

		SetDlgItemText(hDlg, IDC_EDIT_CODE, Code);
		nActiveIndexC = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
		EnableCommandItem(hDlg, nActiveIndexC, CommandEdit.Repeat);
		ListView_SetImageList(hLVC, ImageList_Create(1, GetSystemMetrics(SM_CYSMICON), ILC_COLOR, 0, 0), LVSIL_SMALL);
		break;
	case WM_DESTROY:
		ImageList_Destroy(ListView_GetImageList(hLVC, LVSIL_SMALL));
		break;
	case WM_NOTIFY:
		lpnmhdr = (NMHDR *)lParam;
		switch (lpnmhdr->code)
		{
		case NM_DBLCLK:
			if (lpnmhdr->hwndFrom == hLVC)
			{
				if(ListView_GetNextItem(hLVC, -1, LVNI_SELECTED) == -1)
					PostMessage(hDlg, WM_COMMAND, IDC_BUTTON_COMMANDADD, 0);
				else
					PostMessage(hDlg, WM_COMMAND, IDC_BUTTON_COMMANDEDIT, 0);
			}
			break;
		case NM_RCLICK:
			if(lpnmhdr->hwndFrom == hLVC)
			{
				int iItem;
				HMENU hMenu;
				POINT pt;
				iItem = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
				hMenu = CreatePopupMenu();
				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_COMMANDADD, TEXT("コマンドを追加(&A)..."));
				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_COMMANDEDIT, TEXT("コマンドを編集(&E)..."));
				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_COMMANDDELETE, TEXT("コマンドを削除(D&)..."));
				if(CommandEdit.Repeat >= MAX_ACTION_REPEAT)
					EnableMenuItem(hMenu, IDC_BUTTON_COMMANDADD, MF_GRAYED|MF_BYCOMMAND);
				if(iItem==-1)	//選択なし
				{
					EnableMenuItem(hMenu, IDC_BUTTON_COMMANDEDIT, MF_GRAYED|MF_BYCOMMAND);
					EnableMenuItem(hMenu, IDC_BUTTON_COMMANDDELETE, MF_GRAYED|MF_BYCOMMAND);
				}
				GetCursorPos(&pt);
				ShowPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, hDlg);
				DestroyMenu(hMenu);
			}
			break;
		case LVN_ITEMCHANGED:
			if(lpnmhdr->hwndFrom == hLVC)
			{
				nActiveIndexC = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
				EnableCommandItem(hDlg, nActiveIndexC, CommandEdit.Repeat);
			}
			break;
		}
		break;
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDC_RADIO_WHEELUP:
		case IDC_RADIO_WHEELDOWN:
		case IDC_RADIO_WHEELLEFT:
		case IDC_RADIO_WHEELRIGHT:
		case IDC_RADIO_TOP_A:
		case IDC_RADIO_TOP_B:
		case IDC_RADIO_TOP_C:
		case IDC_RADIO_BOTTOM_A:
		case IDC_RADIO_BOTTOM_B:
		case IDC_RADIO_BOTTOM_C:
		case IDC_RADIO_LEFT_A:
		case IDC_RADIO_LEFT_B:
		case IDC_RADIO_LEFT_C:
		case IDC_RADIO_RIGHT_A:
		case IDC_RADIO_RIGHT_B:
		case IDC_RADIO_RIGHT_C:
		case IDC_RADIO_TOPLEFT:
		case IDC_RADIO_TOPRIGHT:
		case IDC_RADIO_BOTTOMLEFT:
		case IDC_RADIO_BOTTOMRIGHT:
			if(GestureButton == BUTTON_L || GestureButton == BUTTON_M || GestureButton == BUTTON_R ||
				GestureButton == BUTTON_X1 || GestureButton == BUTTON_X2)
			{
				for(i=0; i<MAX_GESTURE_LEVEL; i++)
					EditMove[i] = 0;
				EditGestureLevel = 0;
			}
		case IDC_RADIO_L:
		case IDC_RADIO_M:
		case IDC_RADIO_R:
		case IDC_RADIO_X1:
		case IDC_RADIO_X2:
			switch (LOWORD(wParam))
			{
			case IDC_RADIO_L:
				GestureButton = BUTTON_L;
				break;
			case IDC_RADIO_M:
				GestureButton = BUTTON_M;
				break;
			case IDC_RADIO_R:
				GestureButton = BUTTON_R;
				break;
			case IDC_RADIO_X1:
				GestureButton = BUTTON_X1;
				break;
			case IDC_RADIO_X2:
				GestureButton = BUTTON_X2;
				break;
			case IDC_RADIO_WHEELUP:
				GestureButton = WHEEL_UP;
				break;
			case IDC_RADIO_WHEELDOWN:
				GestureButton = WHEEL_DOWN;
				break;
			case IDC_RADIO_WHEELLEFT:
				GestureButton = WHEEL_LEFT;
				break;
			case IDC_RADIO_WHEELRIGHT:
				GestureButton = WHEEL_RIGHT;
				break;
			case IDC_RADIO_TOP_A:
				GestureButton = CORNER_TOP_A;
				break;
			case IDC_RADIO_TOP_B:
				GestureButton = CORNER_TOP_B;
				break;
			case IDC_RADIO_TOP_C:
				GestureButton = CORNER_TOP_C;
				break;
			case IDC_RADIO_BOTTOM_A:
				GestureButton = CORNER_BOTTOM_A;
				break;
			case IDC_RADIO_BOTTOM_B:
				GestureButton = CORNER_BOTTOM_B;
				break;
			case IDC_RADIO_BOTTOM_C:
				GestureButton = CORNER_BOTTOM_C;
				break;
			case IDC_RADIO_LEFT_A:
				GestureButton = CORNER_LEFT_A;
				break;
			case IDC_RADIO_LEFT_B:
				GestureButton = CORNER_LEFT_B;
				break;
			case IDC_RADIO_LEFT_C:
				GestureButton = CORNER_LEFT_C;
				break;
			case IDC_RADIO_RIGHT_A:
				GestureButton = CORNER_RIGHT_A;
				break;
			case IDC_RADIO_RIGHT_B:
				GestureButton = CORNER_RIGHT_B;
				break;
			case IDC_RADIO_RIGHT_C:
				GestureButton = CORNER_RIGHT_C;
				break;
			case IDC_RADIO_TOPLEFT:
				GestureButton = CORNER_TOPLEFT;
				break;
			case IDC_RADIO_TOPRIGHT:
				GestureButton = CORNER_TOPRIGHT;
				break;
			case IDC_RADIO_BOTTOMLEFT:
				GestureButton = CORNER_BOTTOMLEFT;
				break;
			case IDC_RADIO_BOTTOMRIGHT:
				GestureButton = CORNER_BOTTOMRIGHT;
				break;
			}
			GetGestureString(NULL, &GestureButton, EditMove, Code, 30);
			SetDlgItemText(hDlg, IDC_EDIT_CODE, Code);
			break;
		case IDC_BUTTON_DRAWGESTURE:
			if(DialogBoxParam(hInstance, MAKEINTRESOURCE(IDD_DIALOG_DRAWGESTURE), hDlg, DrawGestureDialogProc, 0) != TRUE)
				break;
			GestureButton = Draw.Button;
			CopyMemory(EditMove, Draw.Move, sizeof(EditMove));
			EditGestureLevel = Draw.Level;	//矢印のボタンで続きを足せる
			SelectStartButton(hDlg, GestureButton);
			for(i=0; i<ARRAYSIZE(ModifierChecks); i++)
			{
				if(Draw.Modifier == 0 && SendDlgItemMessage(hDlg, ModifierChecks[i].ID, BM_GETCHECK, 0, 0))
					SendDlgItemMessage(hDlg, IDC_CHECK_MODIFIERKEY, BM_SETCHECK, 0, 0);	//押さずに描いたので、前の条件をやめる
				SendDlgItemMessage(hDlg, ModifierChecks[i].ID, BM_SETCHECK, (Draw.Modifier & ModifierChecks[i].Modifier) != 0, 0);
			}
			if(Draw.Modifier)
				SendDlgItemMessage(hDlg, IDC_CHECK_MODIFIERKEY, BM_SETCHECK, 1, 0);
			EnableModifierItems(hDlg, SendDlgItemMessage(hDlg, IDC_CHECK_MODIFIERKEY, BM_GETCHECK, 0, 0) != 0);
			GetGestureString(NULL, &GestureButton, EditMove, Code, 30);
			SetDlgItemText(hDlg, IDC_EDIT_CODE, Code);
			break;
		case IDC_BUTTON_CLEAR:
			for(i=0; i<MAX_GESTURE_LEVEL; i++)
				EditMove[i] = 0;
			EditGestureLevel = 0;
			GetGestureString(NULL, &GestureButton, NULL, MoveS, 12);
			SetDlgItemText(hDlg, IDC_EDIT_CODE, MoveS);
			break;
		case IDC_BUTTON_UP:
		case IDC_BUTTON_DOWN:
		case IDC_BUTTON_LEFT:
		case IDC_BUTTON_RIGHT:
		case IDC_BUTTON_UPLEFT:
		case IDC_BUTTON_UPRIGHT:
		case IDC_BUTTON_DOWNLEFT:
		case IDC_BUTTON_DOWNRIGHT:
			if(GestureButton != BUTTON_L && GestureButton != BUTTON_M && GestureButton != BUTTON_R &&
				GestureButton != BUTTON_X1 && GestureButton != BUTTON_X2)
				break;
			if(EditMove[0] != MOVE_UP && EditMove[0] != MOVE_DOWN && EditMove[0] != MOVE_LEFT && EditMove[0] != MOVE_RIGHT &&
				EditMove[0] != MOVE_UPLEFT && EditMove[0] != MOVE_UPRIGHT && EditMove[0] != MOVE_DOWNLEFT && EditMove[0] != MOVE_DOWNRIGHT)
				EditGestureLevel = 0;
			switch (LOWORD(wParam))
			{
			case IDC_BUTTON_UP:
				Move = MOVE_UP;
				break;
			case IDC_BUTTON_DOWN:
				Move = MOVE_DOWN;
				break;
			case IDC_BUTTON_LEFT:
				Move = MOVE_LEFT;
				break;
			case IDC_BUTTON_RIGHT:
				Move = MOVE_RIGHT;
				break;
			case IDC_BUTTON_UPLEFT:
				Move = MOVE_UPLEFT;
				break;
			case IDC_BUTTON_UPRIGHT:
				Move = MOVE_UPRIGHT;
				break;
			case IDC_BUTTON_DOWNLEFT:
				Move = MOVE_DOWNLEFT;
				break;
			case IDC_BUTTON_DOWNRIGHT:
				Move = MOVE_DOWNRIGHT;
				break;
			}
			if(EditGestureLevel < MAX_GESTURE_LEVEL &&
				(EditGestureLevel == 0 ||
				EditMove[EditGestureLevel - 1] != Move))
			{
				EditMove[EditGestureLevel] = Move;
				EditGestureLevel ++;
				GetGestureString(NULL, &GestureButton, EditMove, Code, 30);
				SetDlgItemText(hDlg, IDC_EDIT_CODE, Code);
			}
			break;
		case IDC_BUTTON_TOL:
		case IDC_BUTTON_TOM:
		case IDC_BUTTON_TOR:
		case IDC_BUTTON_TOX1:
		case IDC_BUTTON_TOX2:
		case IDC_BUTTON_TOWHEELUP:
		case IDC_BUTTON_TOWHEELDOWN:
		case IDC_BUTTON_TOWHEELLEFT:
		case IDC_BUTTON_TOWHEELRIGHT:
		case IDC_BUTTON_HOLD:
			if(GestureButton != BUTTON_L && GestureButton != BUTTON_M && GestureButton != BUTTON_R &&
				GestureButton != BUTTON_X1 && GestureButton != BUTTON_X2)
				break;
			for(i=1; i<MAX_GESTURE_LEVEL; i++)
				EditMove[i] = 0;
			EditGestureLevel = 0;
			switch (LOWORD(wParam))
			{
			case IDC_BUTTON_TOL:
				EditMove[0] = BUTTON_L;
				break;
			case IDC_BUTTON_TOM:
				EditMove[0] = BUTTON_M;
				break;
			case IDC_BUTTON_TOR:
				EditMove[0] = BUTTON_R;
				break;
			case IDC_BUTTON_TOX1:
				EditMove[0] = BUTTON_X1;
				break;
			case IDC_BUTTON_TOX2:
				EditMove[0] = BUTTON_X2;
				break;
			case IDC_BUTTON_TOWHEELUP:
				EditMove[0] = WHEEL_UP;
				break;
			case IDC_BUTTON_TOWHEELDOWN:
				EditMove[0] = WHEEL_DOWN;
				break;
			case IDC_BUTTON_TOWHEELLEFT:
				EditMove[0] = WHEEL_LEFT;
				break;
			case IDC_BUTTON_TOWHEELRIGHT:
				EditMove[0] = WHEEL_RIGHT;
				break;
			case IDC_BUTTON_HOLD:
				EditMove[0] = MOVE_HOLD;
				break;
			}
			GetGestureString(NULL, &GestureButton, EditMove, Code, 30);
			SetDlgItemText(hDlg, IDC_EDIT_CODE, Code);
			break;
		case IDC_CHECK_MODIFIERKEY:
			if(SendDlgItemMessage(hDlg, IDC_CHECK_MODIFIERKEY, BM_GETCHECK , 0L , 0L))
			{
				EnableModifierItems(hDlg, TRUE);
			}
			else
			{
				EnableModifierItems(hDlg, FALSE);
			}
			break;
		case IDC_BUTTON_COMMANDADD:	//コマンド追加
		case IDC_BUTTON_COMMANDEDIT:	//コマンド編集
			if(LOWORD(wParam)==IDC_BUTTON_COMMANDADD)	//コマンド追加
			{
				if(CommandEdit.Repeat >= MAX_ACTION_REPEAT)
					break;	//追加できない
				CommandEdit.Locate = CommandEdit.Repeat;
			}
			if(LOWORD(wParam)==IDC_BUTTON_COMMANDEDIT)	//コマンド編集
			{
				CommandEdit.Locate = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
				if(CommandEdit.Locate == -1)
					break;	//編集できない
			}

			if(DialogBoxParam(hInstance, MAKEINTRESOURCE(IDD_DIALOG_COMMAND), hDlg, CommandDialogProc, (LPARAM)&CommandEdit))
			{
				if(CommandEdit.command[CommandEdit.Locate].Case != 0)
				{
					InsertCommandItem(hLVC, CommandEdit.command[CommandEdit.Locate].Case, CommandEdit.command[CommandEdit.Locate].Key, CommandEdit.Locate, 0);
					if(LOWORD(wParam)==IDC_BUTTON_COMMANDADD)
						ListView_SetItemState(hLVC, ListView_GetItemCount(hLVC)-1, LVIS_FOCUSED|LVIS_SELECTED, LVIS_FOCUSED|LVIS_SELECTED);	//追加したコマンドを選択
					nActiveIndexC = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
					EnableCommandItem(hDlg, nActiveIndexC, CommandEdit.Repeat);
				}
			}
			break;
		case IDC_BUTTON_COMMANDDELETE:
			if(ShowMessage(hDlg, TEXT("このコマンドを削除してもよろしいですか？"), TEXT("コマンドの削除"), MB_YESNO) != IDYES)
				break;
			CommandEdit.Locate = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
			if(CommandEdit.Locate == -1)
				break;
			CommandDelete(&CommandEdit);
			ListView_DeleteItem(hLVC, CommandEdit.Locate);
			if(ListView_GetItemCount(hLVC)>0)
			{
				int iItem = CommandEdit.Locate;
				if(iItem==ListView_GetItemCount(hLVC))
					iItem--;
				ListView_SetItemState(hLVC, iItem, LVIS_FOCUSED|LVIS_SELECTED, LVIS_FOCUSED|LVIS_SELECTED);
			}
			nActiveIndexC = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
			EnableCommandItem(hDlg, nActiveIndexC, CommandEdit.Repeat);
			break;
		case IDC_BUTTON_COMMANDUP:
			nActiveIndexC = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
			if(nActiveIndexC <= 0 || nActiveIndexC == CommandEdit.Repeat)
				break;
			std::swap(CommandEdit.command[nActiveIndexC - 1].Case, CommandEdit.command[nActiveIndexC].Case);
			std::swap(CommandEdit.command[nActiveIndexC - 1].CommandTarget, CommandEdit.command[nActiveIndexC].CommandTarget);
			std::swap(CommandEdit.command[nActiveIndexC - 1].Wait, CommandEdit.command[nActiveIndexC].Wait);
			std::swap(CommandEdit.command[nActiveIndexC - 1].Key, CommandEdit.command[nActiveIndexC].Key);
			ListView_DeleteItem(hLVC, nActiveIndexC - 1);
			InsertCommandItem(hLVC, CommandEdit.command[nActiveIndexC].Case, CommandEdit.command[nActiveIndexC].Key, nActiveIndexC, 1);
			IniChange = TRUE;
			nActiveIndexC = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
			EnableCommandItem(hDlg, nActiveIndexC, CommandEdit.Repeat);
			break;
		case IDC_BUTTON_COMMANDDOWN:
			nActiveIndexC = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
			if(nActiveIndexC == -1 || nActiveIndexC >= CommandEdit.Repeat - 1)
				break;
			std::swap(CommandEdit.command[nActiveIndexC].Case, CommandEdit.command[nActiveIndexC + 1].Case);
			std::swap(CommandEdit.command[nActiveIndexC].CommandTarget, CommandEdit.command[nActiveIndexC + 1].CommandTarget);
			std::swap(CommandEdit.command[nActiveIndexC].Wait, CommandEdit.command[nActiveIndexC + 1].Wait);
			std::swap(CommandEdit.command[nActiveIndexC].Key, CommandEdit.command[nActiveIndexC + 1].Key);
			ListView_DeleteItem(hLVC, nActiveIndexC + 1);
			InsertCommandItem(hLVC, CommandEdit.command[nActiveIndexC].Case, CommandEdit.command[nActiveIndexC].Key, nActiveIndexC, 1);
			IniChange = TRUE;
			nActiveIndexC = ListView_GetNextItem(hLVC, -1, LVNI_SELECTED);
			EnableCommandItem(hDlg, nActiveIndexC, CommandEdit.Repeat);
			break;
		case IDOK:
			i = (int)SendDlgItemMessage(hDlg, IDC_COMBO_TARGET, CB_GETCURSEL, 0L, 0L);
			if(i >= 0 && i < (int)Target.size())
				a.TargetNumber = Target[i].Number;
			else
				a.TargetNumber = 0;
			a.Button = GestureButton;
			for(i=0; i<MAX_GESTURE_LEVEL; i++)
				a.Move[i] = EditMove[i];
			if(SendDlgItemMessage(hDlg, IDC_CHECK_MODIFIERKEY, BM_GETCHECK, 0L, 0L))
			{
				a.Modifier = 0;
				if(SendDlgItemMessage(hDlg, IDC_CHECK_CONTROL, BM_GETCHECK, 0L, 0L))
					a.Modifier |= MODIFIER_CONTROL;
				if(SendDlgItemMessage(hDlg, IDC_CHECK_SHIFT, BM_GETCHECK, 0L, 0L))
					a.Modifier |= MODIFIER_SHIFT;
				if(SendDlgItemMessage(hDlg, IDC_CHECK_ALT, BM_GETCHECK, 0L, 0L))
					a.Modifier |= MODIFIER_ALT;
				if(SendDlgItemMessage(hDlg, IDC_CHECK_WIN, BM_GETCHECK, 0L, 0L))
					a.Modifier |= MODIFIER_WIN;
			}
			else
			{
				a.Modifier = MODIFIER_DISABLE;
			}
			a.Repeat = CommandEdit.Repeat;
			for(i=0; i<CommandEdit.Repeat; i++)
			{
				a.command[i].Case = CommandEdit.command[i].Case;
				a.command[i].CommandTarget = CommandEdit.command[i].CommandTarget;
				a.command[i].Wait = CommandEdit.command[i].Wait;
				a.command[i].Key = CommandEdit.command[i].Key;
			}
			a.BreakPoint = 0;
			GetDlgItemText(hDlg, IDC_EDIT_COMMENT, a.Comment, MAX_COMMENT);
			//同じ操作が2つあると片方しか動かない。元から重なっていて、操作を変えていないときは知らせない
			i = FindSameAction(a, bNew ? -1 : Locate);
			if(i >= 0 && (bNew || Action[Locate].TargetNumber != a.TargetNumber || Action[Locate].Button != a.Button ||
				Action[Locate].Modifier != a.Modifier || memcmp(Action[Locate].Move, a.Move, sizeof(a.Move)) != 0))
			{
				TCHAR szText[500], szGesture[200];
				GetGestureString(&a.Modifier, &a.Button, a.Move, szGesture, ARRAYSIZE(szGesture));
				FormatText(szText, TEXT("このターゲットには、同じ操作のアクションがすでにあります。\n\nアクション : %s\nコメント : %s\n\n同じ操作が2つあると、片方しか動きません。\nこのまま登録しますか？"),
					szGesture, Action[i].Comment[0] ? Action[i].Comment : TEXT("(なし)"));
				if(ShowMessage(hDlg, szText, TEXT("同じ操作の登録"), MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING) != IDYES)
					break;
			}
			if(bNew)
				Action.push_back(a);
			else
				Action[Locate] = a;

			IniChange = TRUE;
			EndDialog(hDlg, TRUE);
			break;
		case IDCANCEL:
			EndDialog(hDlg, FALSE);
			break;
		}
		break;
	default:
		return FALSE;
	}
	return TRUE;
}

void ActionDelete(int Locate)
{
	std::vector<EXECUTECOMMAND>::iterator it = Action.begin();
	it+=Locate;
	Action.erase(it);
}

void TargetDelete(int Locate)
{
	int i, j;

	for(i=0;i<(int)Target.size();i++)
	{
		if(Target[i].DefaultThru == Target[Locate].Number)
			Target[i].DefaultThru = -1;
	}

	for(i=(int)Action.size()-1;i>=0;i--)
	{
		if(Target[Locate].Number == Action[i].TargetNumber)
		{
			ActionDelete(i);
		}
		else
		{
			for(j=0;j<Action[i].Repeat;j++)
			{
				if(Action[i].command[j].CommandTarget == Target[Locate].Number)
					Action[i].command[j].CommandTarget = 0;
			}
		}
	}

	std::vector<TARGETWINDOW>::iterator it = Target.begin();
	it+=Locate;
	Target.erase(it);
}

void EnableActionItem(HWND hDlg, int nActiveIndexA)
{
	if((int)Action.size() >= MAX_ACTION_DATA)
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_ACTIONADD), FALSE);
	else
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_ACTIONADD), TRUE);
	if(nActiveIndexA == -1)
	{
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_ACTIONEDIT), FALSE);
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_ACTIONDELETE), FALSE);
	}
	else
	{
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_ACTIONEDIT), TRUE);
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_ACTIONDELETE), TRUE);
	}
}

void EnableTargetItem(HWND hDlg, int nActiveIndexT)
{
	if((int)Target.size() >= MAX_TARGET_DATA)
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETADD), FALSE);
	else
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETADD), TRUE);
	if(nActiveIndexT == -1)
	{
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETEDIT), FALSE);
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETDELETE), FALSE);
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETUP), FALSE);
		EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETDOWN), FALSE);
	}
	else
	{
		if(nActiveIndexT < (int)Target.size())
		{
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETEDIT), TRUE);
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETDELETE), TRUE);
		}
		else
		{
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETEDIT), FALSE);
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETDELETE), FALSE);
		}
		if(nActiveIndexT <= 0 || nActiveIndexT == (int)Target.size())
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETUP), FALSE);
		else
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETUP), TRUE);
		if(nActiveIndexT == -1 || nActiveIndexT >= (int)Target.size() - 1)
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETDOWN), FALSE);
		else
			EnableWindow(GetDlgItem(hDlg, IDC_BUTTON_TARGETDOWN), TRUE);
	}
}
//マウ筋ナビ設定ダイアログ
INT_PTR CALLBACK NaviEditDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static HWND hWnd;
	CHOOSEFONT cf;
	CHOOSECOLOR cc;
	static int NaviWidthMax = GetSystemMetrics(SM_CXSCREEN);
	#define NaviWidthMin 0
	#define NaviDeleteTimeMax 3000
	#define NaviDeleteTimeMin 0
	#define TipLocateXMax 100
	#define TipLocateXMin -100
	#define TipLocateYMax 100
	#define TipLocateYMin -100
	static COLORREF CustColors[16];
	BOOL bChooseFont;
	static HFONT hFont12px = NULL;	//プレビュー用12ピクセルのフォント
	static HBRUSH hBrushMain, hBrushSub, hBrushBack, hBrushFrame;
	HBRUSH hBrushOld;

	switch (msg)
	{
	case WM_INITDIALOG:
		hWnd = (HWND)lParam;
		SendDlgItemMessage(hDlg, IDC_SLIDER_NAVIDELETETIME, TBM_SETRANGE, TRUE, MAKELPARAM(NaviDeleteTimeMin, NaviDeleteTimeMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_NAVIDELETETIME, TBM_SETPAGESIZE, 0, 50);
		SendDlgItemMessage(hDlg, IDC_SLIDER_NAVIDELETETIME, TBM_SETPOS, TRUE, NaviDeleteTime);
		if(NaviDeleteTime == NaviDeleteTimeMin)
			SetDlgItemText(hDlg, IDC_EDIT_NAVIDELETETIME, TEXT("∞"));
		else
			SetDlgItemInt(hDlg, IDC_EDIT_NAVIDELETETIME, NaviDeleteTime, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_NAVIWIDTH, TBM_SETRANGE, TRUE, MAKELPARAM(NaviWidthMin, NaviWidthMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_NAVIWIDTH, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_NAVIWIDTH, TBM_SETPOS, TRUE, NaviWidth);
		if(NaviWidth == NaviWidthMin)
			SetDlgItemText(hDlg, IDC_EDIT_NAVIWIDTH, TEXT("∞"));
		else
			SetDlgItemInt(hDlg, IDC_EDIT_NAVIWIDTH, NaviWidth, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_TIPLOCATEX, TBM_SETRANGE, TRUE, MAKELPARAM(TipLocateXMin, TipLocateXMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_TIPLOCATEX, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_TIPLOCATEX, TBM_SETPOS, TRUE, TipLocate.x);
		SetDlgItemInt(hDlg, IDC_EDIT_TIPLOCATEX, TipLocate.x, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_TIPLOCATEY, TBM_SETRANGE, TRUE, MAKELPARAM(TipLocateYMin, TipLocateYMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_TIPLOCATEY, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_TIPLOCATEY, TBM_SETPOS, TRUE, TipLocate.y);
		SetDlgItemInt(hDlg, IDC_EDIT_TIPLOCATEY, TipLocate.y, TRUE);
		if(NaviType==NaviTypeNone)
			CheckRadioButton(hDlg, IDC_RADIO_NAVITYPE_NONE, IDC_RADIO_NAVITYPE_FLOAT, IDC_RADIO_NAVITYPE_NONE);
		else if(NaviType==NaviTypeFixed)
			CheckRadioButton(hDlg, IDC_RADIO_NAVITYPE_NONE, IDC_RADIO_NAVITYPE_FLOAT, IDC_RADIO_NAVITYPE_FIXED);
		else if(NaviType==NaviTypeFloat)
			CheckRadioButton(hDlg, IDC_RADIO_NAVITYPE_NONE, IDC_RADIO_NAVITYPE_FLOAT, IDC_RADIO_NAVITYPE_FLOAT);
		SetDlgItemText(hDlg, IDC_EDIT_NAVITITLE, NaviTitle);
		hFont12px = CreateFont(12, 0, 0, 0, lf.lfWeight, lf.lfItalic, 0, 0, lf.lfCharSet, 0, 0, 0, 0, lf.lfFaceName);
		SendMessage(GetDlgItem(hDlg, IDC_STATIC_FONT), WM_SETFONT, (WPARAM)hFont12px, MAKELPARAM(TRUE, 0));
		hBrushMain = CreateSolidBrush(MainColor);
		hBrushSub = CreateSolidBrush(SubColor);
		hBrushBack = CreateSolidBrush(BackColor);
		hBrushFrame = CreateSolidBrush(FrameColor);
		break;
	case WM_DESTROY:
		if(hFont12px)
			DeleteObject(hFont12px);
		DeleteObject(hBrushMain);
		DeleteObject(hBrushSub);
		DeleteObject(hBrushBack);
		DeleteObject(hBrushFrame);
		break;
	case WM_HSCROLL:
		switch(GetDlgCtrlID((HWND)lParam))
		{
		case IDC_SLIDER_NAVIDELETETIME:
			NaviDeleteTime = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_NAVIDELETETIME, TBM_GETPOS, 0, 0);
			if(NaviDeleteTime == NaviDeleteTimeMin)
				SetDlgItemText(hDlg, IDC_EDIT_NAVIDELETETIME, TEXT("∞"));
			else
				SetDlgItemInt(hDlg, IDC_EDIT_NAVIDELETETIME, NaviDeleteTime, TRUE);
			break;
		case IDC_SLIDER_NAVIWIDTH:
			NaviWidth = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_NAVIWIDTH, TBM_GETPOS, 0, 0);
			if(NaviWidth == NaviWidthMin)
				SetDlgItemText(hDlg, IDC_EDIT_NAVIWIDTH, TEXT("∞"));
			else
				SetDlgItemInt(hDlg, IDC_EDIT_NAVIWIDTH, NaviWidth, TRUE);
			NaviEditRefresh(hWnd);
			break;
		case IDC_SLIDER_TIPLOCATEX:
			TipLocate.x = (LONG)SendDlgItemMessage(hDlg, IDC_SLIDER_TIPLOCATEX, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_TIPLOCATEX, TipLocate.x, TRUE);
			break;
		case IDC_SLIDER_TIPLOCATEY:
			TipLocate.y = (LONG)SendDlgItemMessage(hDlg, IDC_SLIDER_TIPLOCATEY, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_TIPLOCATEY, TipLocate.y, TRUE);
			break;
		}
		break;
	case WM_NOTIFY:
		switch(((LPNMHDR)lParam)->code)
		{
		case PSN_APPLY:
			break;
		case PSN_RESET:
			break;
		}
		break;
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDC_COMBO_NAVITYPE:
			break;
		case IDC_EDIT_NAVITITLE:
			if (HIWORD(wParam) == EN_UPDATE)
			{
				GetDlgItemText(hDlg, IDC_EDIT_NAVITITLE, NaviTitle, _MAX_PATH);
				NaviEditRefresh(hWnd);
			}
			break;
		case IDC_BUTTON_CHOOSEFONT:
			memset(&cf, 0, sizeof(CHOOSEFONT));    
			cf.lStructSize = sizeof(CHOOSEFONT);
			cf.hwndOwner   = hDlg;
			cf.lpLogFont   = &lf;
			cf.Flags       = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_FORCEFONTEXIST | CF_NOVERTFONTS;
			lf.lfHeight = MulDiv(lf.lfHeight, GetDpiForSystem(), 96);
			bChooseFont = ChooseFont(&cf);
			lf.lfHeight = MulDiv(lf.lfHeight, 96, GetDpiForSystem());
			if(bChooseFont)
			{
				if(hFont)
					DeleteObject(hFont);
				hFont = CreateNaviFont();
				if(hFont12px)
					DeleteObject(hFont12px);
				hFont12px = CreateFont(12, 0, 0, 0, lf.lfWeight, lf.lfItalic, 0, 0, lf.lfCharSet, 0, 0, 0, 0, lf.lfFaceName);
				SendMessage(GetDlgItem(hDlg, IDC_STATIC_FONT), WM_SETFONT, (WPARAM)hFont12px, MAKELPARAM(TRUE, 0));
				NaviEditRefresh(hWnd);
			}
			break;
		case IDC_BUTTON_CHOOSEMAINCOLOR:
			memset(&cc, 0, sizeof(CHOOSECOLOR));    
			cc.lStructSize  = sizeof (CHOOSECOLOR);
			cc.hwndOwner    = hDlg;
			cc.rgbResult    = MainColor;
			cc.lpCustColors	= CustColors;
			cc.Flags        = CC_RGBINIT;
			if(ChooseColor(&cc))
			{
				MainColor = cc.rgbResult;
				DeleteObject(hBrushMain);
				hBrushMain = CreateSolidBrush(MainColor);
				InvalidateRect(hDlg, NULL, TRUE);
				NaviEditRefresh(hWnd);
			}
			break;
		case IDC_BUTTON_CHOOSESUBCOLOR:
			memset(&cc, 0, sizeof(CHOOSECOLOR));    
			cc.lStructSize  = sizeof (CHOOSECOLOR);
			cc.hwndOwner    = hDlg;
			cc.rgbResult    = SubColor;
			cc.lpCustColors	= CustColors;
			cc.Flags        = CC_RGBINIT;
			if(ChooseColor(&cc))
			{
				SubColor = cc.rgbResult;
				DeleteObject(hBrushSub);
				hBrushSub = CreateSolidBrush(SubColor);
				InvalidateRect(hDlg, NULL, TRUE);
				NaviEditRefresh(hWnd);
			}
			break;
		case IDC_BUTTON_CHOOSEBACKCOLOR:
			memset(&cc, 0, sizeof(CHOOSECOLOR));    
			cc.lStructSize  = sizeof (CHOOSECOLOR);
			cc.hwndOwner    = hDlg;
			cc.rgbResult    = BackColor;
			cc.lpCustColors	= CustColors;
			cc.Flags        = CC_RGBINIT;
			if(ChooseColor(&cc))
			{
				BackColor = cc.rgbResult;
				DeleteObject(hBrushBack);
				hBrushBack = CreateSolidBrush(BackColor);
				hBrushOld = (HBRUSH)SetClassLongPtr(hWnd, GCLP_HBRBACKGROUND, (LONG_PTR)CreateSolidBrush(BackColor));
				DeleteObject(hBrushOld);
				InvalidateRect(hDlg, NULL, TRUE);
				NaviEditRefresh(hWnd);
			}
			break;
		case IDC_RADIO_NAVITYPE_NONE:
		case IDC_RADIO_NAVITYPE_FIXED:
		case IDC_RADIO_NAVITYPE_FLOAT:
			if(LOWORD(wParam)==IDC_RADIO_NAVITYPE_NONE)
				NaviType = NaviTypeNone;
			if(LOWORD(wParam)==IDC_RADIO_NAVITYPE_FIXED)
				NaviType = NaviTypeFixed;
			if(LOWORD(wParam)==IDC_RADIO_NAVITYPE_FLOAT)
				NaviType = NaviTypeFloat;
			NaviEditRefresh(hWnd);
			if(NaviType < NaviTypeFloat)
				ShowMauSujiNavi(hWnd, NaviType);
			break;
		case IDC_BUTTON_CHOOSEFRAMECOLOR:
			memset(&cc, 0, sizeof(CHOOSECOLOR));    
			cc.lStructSize  = sizeof (CHOOSECOLOR);
			cc.hwndOwner    = hDlg;
			cc.rgbResult    = FrameColor;
			cc.lpCustColors	= CustColors;
			cc.Flags        = CC_RGBINIT;
			if(ChooseColor(&cc))
			{
				FrameColor = cc.rgbResult;
				DeleteObject(hBrushFrame);
				hBrushFrame = CreateSolidBrush(FrameColor);
				InvalidateRect(hDlg, NULL, TRUE);
				NaviEditRefresh(hWnd);
			}
			break;
		}
		break;
	case WM_CTLCOLORSTATIC:
		switch(GetDlgCtrlID((HWND)lParam))
		{
		case IDC_STATIC_MAINCOLOR:
			return (INT_PTR)hBrushMain;
		case IDC_STATIC_SUBCOLOR:
			return (INT_PTR)hBrushSub;
		case IDC_STATIC_BACKCOLOR:
			return (INT_PTR)hBrushBack;
		case IDC_STATIC_FRAMECOLOR:
			return (INT_PTR)hBrushFrame;
		default:
			return FALSE;
		}
		break;
	default:
		return FALSE;
	}
	return TRUE;
}
//アクションリストを取得
int GetActionList(int *TargetNumber, int *ActionLocate)
{
	int i, j, k, l, m, n;

	m = 0;
	for ( i = 0; i <= MAX_TARGET_THRU; i++ )
	{
		if(TargetNumber[i] >= 0)
		{
			for(j = 0; j < (int)Action.size(); j++)
			{
				if((TargetNumber[i] < (int)Target.size() && Action[j].TargetNumber == Target[TargetNumber[i]].Number) ||
					(TargetNumber[i] == (int)Target.size() && Action[j].TargetNumber == 0))
				{
					n = 0;
					for ( k = i - 1; k >= 0; k--)
					{
						if(TargetNumber[k] >= 0 && n == 0)
						{
							for ( l = 0; l < (int)Action.size(); l++ )
							{
								if(Action[l].TargetNumber == Target[TargetNumber[k]].Number &&
									Action[l].Button == Action[j].Button &&
									Action[l].Move[0] == Action[j].Move[0] &&
									Action[l].Move[1] == Action[j].Move[1] &&
									Action[l].Move[2] == Action[j].Move[2] &&
									Action[l].Move[3] == Action[j].Move[3] &&
									Action[l].Move[4] == Action[j].Move[4] &&
									Action[l].Move[5] == Action[j].Move[5] &&
									Action[l].Move[6] == Action[j].Move[6] &&
									Action[l].Move[7] == Action[j].Move[7] &&
									Action[l].Move[8] == Action[j].Move[8] &&
									Action[l].Move[9] == Action[j].Move[9])
									n = 1;
							}
						}
					}
					if(n == 0)
					{
						if(m >= MAX_ACTION_DATA)
							return m;
						ActionLocate[m] = j;
						m ++;
					}
				}
			}
		}
	}
	return m;
}

INT_PTR CALLBACK DialogProcTagetEditor(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static LPWSTR* xml;
	static SIZE sizeEdit;
	static SIZE sizeButtonOk;
	static SIZE sizeButtonCancel;
	static POINT ptMinTrackSize;
	RECT rc;
	RECT rc1;
	int cx;
	int cy;

	switch(msg)
	{
	case WM_INITDIALOG:
		xml = (LPWSTR*)lParam;
		GetClientRect(hDlg, &rc);

		GetWindowRect(GetDlgItem(hDlg, IDC_EDIT_TARGET), &rc1);
		sizeEdit.cx = (rc.right-rc.left)-(rc1.right-rc1.left);
		sizeEdit.cy = (rc.bottom-rc.top)-(rc1.bottom-rc1.top);

		GetWindowRect(GetDlgItem(hDlg, IDOK), &rc1);
		MapWindowPoints(NULL, hDlg, (LPPOINT)&rc1, 2);
		sizeButtonOk.cx = (rc.right-rc.left)-rc1.left;
		sizeButtonOk.cy = (rc.bottom-rc.top)-rc1.top;

		GetWindowRect(GetDlgItem(hDlg, IDCANCEL), &rc1);
		MapWindowPoints(NULL, hDlg, (LPPOINT)&rc1, 2);
		sizeButtonCancel.cx = (rc.right-rc.left)-rc1.left;
		sizeButtonCancel.cy = (rc.bottom-rc.top)-rc1.top;

		GetWindowRect(hDlg, &rc);
		ptMinTrackSize.x = rc.right-rc.left;
		ptMinTrackSize.y = rc.bottom-rc.top;
		if(*xml)
		{
			SetWindowText(hDlg, TEXT("ターゲット設定のエクスポート"));
			SetWindowText(GetDlgItem(hDlg, IDC_EDIT_TARGET), *xml);
		}
		else
		{
			SetWindowText(hDlg, TEXT("ターゲット設定のインポート"));
			SetWindowText(GetDlgItem(hDlg, IDC_EDIT_TARGET), TEXT(""));
		}
		break;
	case WM_SIZE:
		cx = LOWORD(lParam);
		cy = HIWORD(lParam);

		SetWindowPos(GetDlgItem(hDlg, IDOK), NULL, cx-sizeButtonOk.cx, cy-sizeButtonOk.cy, 0, 0, SWP_NOZORDER|SWP_NOSIZE);
		InvalidateRect(GetDlgItem(hDlg, IDOK), NULL, TRUE);
		SetWindowPos(GetDlgItem(hDlg, IDCANCEL), NULL, cx-sizeButtonCancel.cx, cy-sizeButtonCancel.cy, 0, 0, SWP_NOZORDER|SWP_NOSIZE);
		InvalidateRect(GetDlgItem(hDlg, IDCANCEL), NULL, TRUE);
		SetWindowPos(GetDlgItem(hDlg, IDC_EDIT_TARGET), NULL, 0, 0, cx-sizeEdit.cx, cy-sizeEdit.cy, SWP_NOZORDER|SWP_NOMOVE);
		InvalidateRect(GetDlgItem(hDlg, IDC_EDIT_TARGET), NULL, TRUE);
		break;
	case WM_GETMINMAXINFO:
		((LPMINMAXINFO)lParam)->ptMinTrackSize = ptMinTrackSize;
		break;
	case WM_COMMAND:
		switch(LOWORD(wParam))
		{
		case IDOK:
			if(*xml==NULL)
			{
				int length;
				length = GetWindowTextLength(GetDlgItem(hDlg, IDC_EDIT_TARGET));
				*xml = (LPWSTR)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (length+1)*sizeof(WCHAR));
				GetWindowText(GetDlgItem(hDlg, IDC_EDIT_TARGET), *xml, length+1);
			}
			EndDialog(hDlg, TRUE);
			break;
		case IDCANCEL:
			EndDialog(hDlg, FALSE);
			break;
		}
		break;
	default:
		return FALSE;
	}
	return TRUE;
}
//感度設定ダイアログ
INT_PTR CALLBACK QuantityDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	#define CheckIntervalMax 50
	#define CheckIntervalMin 1
	#define MoveQuantityMax 100
	#define MoveQuantityMin 1
	#define GestureTimeOutMax 1000
	#define GestureTimeOutMin 0
	static int GestureStartQuantityMax;
	#define GestureStartQuantityMin 1
	#define CornerTimeMax 1000
	#define CornerTimeMin 0
	#define CornerPosXMax 500
	#define CornerPosXMin 0
	#define CornerPosYMax 500
	#define CornerPosYMin 0
	#define ClickWaitMax 100
	#define ClickWaitMin 0
	#define ScrollSensitivityMax 200
	#define ScrollSensitivityMin 5
	#define CircleRateMax 100
	#define CircleRateMin 1
	#define KuruKuruTimeOutMax 3000
	#define KuruKuruTimeOutMin 20

	switch (msg)
	{
	case WM_INITDIALOG:
		SendDlgItemMessage(hDlg, IDC_SLIDER_CHECKINTERVAL, TBM_SETRANGE, TRUE, MAKELPARAM(CheckIntervalMin, CheckIntervalMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_CHECKINTERVAL, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CHECKINTERVAL, TBM_SETPOS, TRUE, CheckInterval);
		SetDlgItemInt(hDlg, IDC_EDIT_CHECKINTERVAL, CheckInterval, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_MOVEQUANTITY, TBM_SETRANGE, TRUE, MAKELPARAM(MoveQuantityMin, MoveQuantityMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_MOVEQUANTITY, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_MOVEQUANTITY, TBM_SETPOS, TRUE, MoveQuantity);
		SetDlgItemInt(hDlg, IDC_EDIT_MOVEQUANTITY, MoveQuantity, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_GESTURETIMEOUT, TBM_SETRANGE, TRUE, MAKELPARAM(GestureTimeOutMin, GestureTimeOutMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_GESTURETIMEOUT, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_GESTURETIMEOUT, TBM_SETPOS, TRUE, GestureTimeOut);
		SetDlgItemInt(hDlg, IDC_EDIT_GESTURETIMEOUT, GestureTimeOut, TRUE);
		GestureStartQuantityMax = MoveQuantity;
		SendDlgItemMessage(hDlg, IDC_SLIDER_STARTQUANTITY, TBM_SETRANGE, TRUE, MAKELPARAM(GestureStartQuantityMin, GestureStartQuantityMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_STARTQUANTITY, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_STARTQUANTITY, TBM_SETPOS, TRUE, GestureStartQuantity);
		SetDlgItemInt(hDlg, IDC_EDIT_STARTQUANTITY, GestureStartQuantity, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERTIME, TBM_SETRANGE, TRUE, MAKELPARAM(CornerTimeMin, CornerTimeMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERTIME, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERTIME, TBM_SETPOS, TRUE, CornerTime);
		SetDlgItemInt(hDlg, IDC_EDIT_CORNERTIME, CornerTime, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERPOSX, TBM_SETRANGE, TRUE, MAKELPARAM(CornerPosXMin, CornerPosXMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERPOSX, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERPOSX, TBM_SETPOS, TRUE, CornerPosX);
		SetDlgItemInt(hDlg, IDC_EDIT_CORNERPOSX, CornerPosX, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERPOSY, TBM_SETRANGE, TRUE, MAKELPARAM(CornerPosYMin, CornerPosYMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERPOSY, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERPOSY, TBM_SETPOS, TRUE, CornerPosY);
		SetDlgItemInt(hDlg, IDC_EDIT_CORNERPOSY, CornerPosY, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CLICKWAIT, TBM_SETRANGE, TRUE, MAKELPARAM(ClickWaitMin, ClickWaitMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_CLICKWAIT, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CLICKWAIT, TBM_SETPOS, TRUE, ClickWait);
		SetDlgItemInt(hDlg, IDC_EDIT_CLICKWAIT, ClickWait, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_SCROLLSENSITIVITY, TBM_SETRANGE, TRUE, MAKELPARAM(ScrollSensitivityMin, ScrollSensitivityMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_SCROLLSENSITIVITY, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_SCROLLSENSITIVITY, TBM_SETPOS, TRUE, ScrollSensitivity);
		SetDlgItemInt(hDlg, IDC_EDIT_SCROLLSENSITIVITY, ScrollSensitivity, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_KURUKURUTIMEOUT, TBM_SETRANGE, TRUE, MAKELPARAM(KuruKuruTimeOutMin, KuruKuruTimeOutMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_KURUKURUTIMEOUT, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_KURUKURUTIMEOUT, TBM_SETPOS, TRUE, KuruKuruTimeOut);
		SetDlgItemInt(hDlg, IDC_EDIT_KURUKURUTIMEOUT, KuruKuruTimeOut, TRUE);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CIRCLERATE, TBM_SETRANGE, TRUE, MAKELPARAM(CircleRateMin, CircleRateMax));
		SendDlgItemMessage(hDlg, IDC_SLIDER_CIRCLERATE, TBM_SETPAGESIZE, 0, 10);
		SendDlgItemMessage(hDlg, IDC_SLIDER_CIRCLERATE, TBM_SETPOS, TRUE, CircleRate);
		SetDlgItemInt(hDlg, IDC_EDIT_CIRCLERATE, CircleRate, TRUE);
		break;
	case WM_HSCROLL:
		switch(GetDlgCtrlID((HWND)lParam))
		{
		case IDC_SLIDER_CHECKINTERVAL:
			CheckInterval = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_CHECKINTERVAL, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_CHECKINTERVAL, CheckInterval, TRUE);
			break;
		case IDC_SLIDER_MOVEQUANTITY:
			MoveQuantity = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_MOVEQUANTITY, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_MOVEQUANTITY, MoveQuantity, TRUE);
			GestureStartQuantityMax = MoveQuantity;
			if(GestureStartQuantity > GestureStartQuantityMax)
				GestureStartQuantity = GestureStartQuantityMax;
			SendDlgItemMessage(hDlg, IDC_SLIDER_STARTQUANTITY, TBM_SETRANGE, TRUE, MAKELPARAM(GestureStartQuantityMin, GestureStartQuantityMax));
			SendDlgItemMessage(hDlg, IDC_SLIDER_STARTQUANTITY, TBM_SETPOS, TRUE, GestureStartQuantity);
			SetDlgItemInt(hDlg, IDC_EDIT_STARTQUANTITY, GestureStartQuantity, TRUE);
			break;
		case IDC_SLIDER_GESTURETIMEOUT:
			GestureTimeOut = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_GESTURETIMEOUT, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_GESTURETIMEOUT, GestureTimeOut, TRUE);
			break;
		case IDC_SLIDER_STARTQUANTITY:
			GestureStartQuantity = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_STARTQUANTITY, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_STARTQUANTITY, GestureStartQuantity, TRUE);
			break;
		case IDC_SLIDER_CORNERTIME:
			CornerTime = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERTIME, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_CORNERTIME, CornerTime, TRUE);
			break;
		case IDC_SLIDER_CORNERPOSX:
			CornerPosX = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERPOSX, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_CORNERPOSX, CornerPosX, TRUE);
			break;
		case IDC_SLIDER_CORNERPOSY:
			CornerPosY = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_CORNERPOSY, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_CORNERPOSY, CornerPosY, TRUE);
			break;
		case IDC_SLIDER_CLICKWAIT:
			ClickWait = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_CLICKWAIT, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_CLICKWAIT, ClickWait, TRUE);
			break;
		case IDC_SLIDER_SCROLLSENSITIVITY:
			ScrollSensitivity = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_SCROLLSENSITIVITY, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_SCROLLSENSITIVITY, ScrollSensitivity, TRUE);
			break;
		case IDC_SLIDER_CIRCLERATE:
			CircleRate = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_CIRCLERATE, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_CIRCLERATE, CircleRate, TRUE);
			break;
		case IDC_SLIDER_KURUKURUTIMEOUT:
			KuruKuruTimeOut = (int)SendDlgItemMessage(hDlg, IDC_SLIDER_KURUKURUTIMEOUT, TBM_GETPOS, 0, 0);
			SetDlgItemInt(hDlg, IDC_EDIT_KURUKURUTIMEOUT, KuruKuruTimeOut, TRUE);
			break;
		}
		break;
	case WM_NOTIFY:
		switch(((LPNMHDR)lParam)->code)
		{
		case PSN_APPLY:
			break;
		case PSN_RESET:
			break;
		}
		break;
	default:
		return FALSE;
	}

	return TRUE;
}
//マウ筋R設定ダイアログ
INT_PTR CALLBACK IniEditDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static HWND hLVT, hLVA;
	static int ActionLocate[MAX_ACTION_DATA], TargetNumber[MAX_TARGET_THRU + 1];
	NMHDR *lpnmhdr;
	int nActiveIndexT, nActiveIndexA, LV_TargetLocate, LV_ActionLocate;
	int i, j;
	int SelectedTargetNumber;
	int iItem;
	RECT rc;
	LV_COLUMN lvcol;

	switch(msg)
	{
	case WM_INITDIALOG:
		//ターゲットリストのリストビュー
		hLVT = GetDlgItem(hDlg, IDC_LIST_TARGET);
		SetWindowTheme(hLVT, L"Explorer", NULL);
		ListView_SetImageList(hLVT, ImageList_Create(1, GetSystemMetrics(SM_CYSMICON), ILC_COLOR, 0, 0), LVSIL_SMALL);
		ListView_SetExtendedListViewStyle(hLVT, ListView_GetExtendedListViewStyle(hLVT)|LVS_EX_FULLROWSELECT|LVS_EX_INFOTIP);
		SetWindowPos(ListView_GetToolTips(hLVT), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE|SWP_NOMOVE);
		GetClientRect(hLVT, &rc);
		lvcol.mask = LVCF_FMT | LVCF_SUBITEM | LVCF_TEXT | LVCF_WIDTH;
		lvcol.fmt = LVCFMT_LEFT;
		lvcol.cx = rc.right - GetSystemMetrics(SM_CXVSCROLL) - 2;
		lvcol.pszText = TEXT("Target");
		lvcol.iSubItem = 0;
		ListView_InsertColumn(hLVT, 0, &lvcol);
		//アクションリストのリストビュー
		hLVA = GetDlgItem(hDlg, IDC_LIST_ACTION);
		SetWindowTheme(hLVA, L"Explorer", NULL);
		GetClientRect(hLVA, &rc);
		ListView_SetImageList(hLVA, ImageList_Create(1, GetSystemMetrics(SM_CYSMICON), ILC_COLOR, 0, 0), LVSIL_SMALL);
		ListView_SetExtendedListViewStyle(hLVA, ListView_GetExtendedListViewStyle(hLVA)|LVS_EX_FULLROWSELECT|LVS_EX_INFOTIP);
		SetWindowPos(ListView_GetToolTips(hLVA), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE|SWP_NOMOVE);
		lvcol.mask = LVCF_FMT | LVCF_SUBITEM | LVCF_TEXT | LVCF_WIDTH;
		lvcol.fmt = LVCFMT_LEFT;
		lvcol.cx = rc.right - GetSystemMetrics(SM_CXVSCROLL) - 2;
		lvcol.pszText = TEXT("Action");
		lvcol.iSubItem = 0;
		ListView_InsertColumn(hLVA, 0, &lvcol);
		//ターゲットアイテムリストを更新
		for(i=0; i<=(int)Target.size(); i++)
			InsertTargetItem(hLVT, i, 0);
		//0番目を選択
		ListView_SetItemState(hLVT, 0, LVIS_SELECTED, LVIS_SELECTED);
		break;
	case WM_DESTROY:
		ImageList_Destroy(ListView_GetImageList(hLVT, LVSIL_SMALL));
		ImageList_Destroy(ListView_GetImageList(hLVA, LVSIL_SMALL));
		break;
	case WM_NOTIFY:
		lpnmhdr = (NMHDR *)lParam;
		switch(lpnmhdr->code)
		{
		case NM_DBLCLK:
			if(lpnmhdr->hwndFrom == hLVT)
			{
				if(ListView_GetNextItem(hLVT, -1, LVNI_SELECTED)==-1)
					PostMessage(hDlg, WM_COMMAND, IDC_BUTTON_TARGETADD, 0);
				else
					PostMessage(hDlg, WM_COMMAND, IDC_BUTTON_TARGETEDIT,0);
			}
			if(lpnmhdr->hwndFrom == hLVA)
			{
				if(ListView_GetNextItem(hLVA, -1, LVNI_SELECTED)==-1)
					PostMessage(hDlg, WM_COMMAND, IDC_BUTTON_ACTIONADD, 0);
				else
					PostMessage(hDlg, WM_COMMAND, IDC_BUTTON_ACTIONEDIT,0);
			}
			break;
		case NM_RCLICK:
			if(lpnmhdr->hwndFrom == hLVT)
			{
				int iItem;
				HMENU hMenu;
				POINT pt;
				iItem = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
				hMenu = CreatePopupMenu();
				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_TARGETADD, TEXT("ターゲットを追加(&A)..."));
				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_TARGETEDIT, TEXT("ターゲットを編集(&E)..."));
				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_TARGETDELETE, TEXT("ターゲットを削除(&D)..."));
				AppendMenu(hMenu, MF_SEPARATOR, 0, NULL);
				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_TARGETCOPY, TEXT("ターゲット設定のコピーを作成(&C)"));
//				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_TARGETIMPORT, TEXT("ターゲット設定をインポート(&I)..."));
//				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_TARGETEXPORT, TEXT("ターゲット設定をエクスポート(&X)..."));
				if((int)Target.size() >= MAX_TARGET_DATA)
					EnableMenuItem(hMenu, IDC_BUTTON_TARGETADD, MF_GRAYED|MF_BYCOMMAND);
				if(iItem==-1 || iItem==(int)Target.size())	//選択なしとDefault
				{
					EnableMenuItem(hMenu, IDC_BUTTON_TARGETEDIT, MF_GRAYED|MF_BYCOMMAND);
					EnableMenuItem(hMenu, IDC_BUTTON_TARGETDELETE, MF_GRAYED|MF_BYCOMMAND);
					EnableMenuItem(hMenu, IDC_BUTTON_TARGETCOPY, MF_GRAYED|MF_BYCOMMAND);
				}
				if(iItem==-1)
				{
					EnableMenuItem(hMenu, IDC_BUTTON_TARGETEXPORT, MF_GRAYED|MF_BYCOMMAND);
				}
				GetCursorPos(&pt);
				ShowPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, hDlg);
				DestroyMenu(hMenu);
			}
			if(lpnmhdr->hwndFrom == hLVA)
			{
				int iItem;
				HMENU hMenu;
				POINT pt;
				iItem = ListView_GetNextItem(hLVA, -1, LVNI_SELECTED);
				hMenu = CreatePopupMenu();
				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_ACTIONADD, TEXT("アクションを追加(&A)..."));
				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_ACTIONEDIT, TEXT("アクションを編集(&E)..."));
				AppendMenu(hMenu, MF_STRING, IDC_BUTTON_ACTIONDELETE, TEXT("アクションを削除(&D)..."));
				if((int)Action.size() >= MAX_ACTION_DATA)
					EnableMenuItem(hMenu, IDC_BUTTON_ACTIONADD, MF_GRAYED|MF_BYCOMMAND);
				if(iItem==-1)	//選択なし
				{
					EnableMenuItem(hMenu, IDC_BUTTON_ACTIONEDIT, MF_GRAYED|MF_BYCOMMAND);
					EnableMenuItem(hMenu, IDC_BUTTON_ACTIONDELETE, MF_GRAYED|MF_BYCOMMAND);
				}
				GetCursorPos(&pt);
				ShowPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, hDlg);
				DestroyMenu(hMenu);
			}
			break;
		case NM_SETFOCUS:
			if(lpnmhdr->hwndFrom == hLVA)
			{
				nActiveIndexA = ListView_GetNextItem(hLVA, -1, LVNI_SELECTED);
				EnableActionItem(hDlg, nActiveIndexA);
			}
			break;
		case NM_CUSTOMDRAW:
			if(lpnmhdr->hwndFrom == hLVA)
			{
				LPNMLVCUSTOMDRAW lplvcd;
				lplvcd = (NMLVCUSTOMDRAW *)lParam;
				switch(lplvcd->nmcd.dwDrawStage)
				{
				case CDDS_PREPAINT:
					SetWindowLongPtr(hDlg, DWLP_MSGRESULT, (LONG_PTR)CDRF_NOTIFYITEMDRAW);
					break;
				case CDDS_ITEMPREPAINT:
					nActiveIndexT = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
					if(nActiveIndexT < (int)Target.size() &&
						Action[ActionLocate[lplvcd->nmcd.dwItemSpec]].TargetNumber != Target[nActiveIndexT].Number)
					{
						lplvcd->clrText = DarkGrayText();
						SetWindowLongPtr(hDlg, DWLP_MSGRESULT, (LONG_PTR)CDRF_NEWFONT);
					}
					break;
				}
			}
			break;
		case LVN_ITEMCHANGED:
			if(lpnmhdr->hwndFrom == hLVT)
			{
				nActiveIndexT = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
				EnableTargetItem(hDlg, nActiveIndexT);
				//アクションアイテムリスト更新
				ListView_DeleteAllItems(hLVA);
				if(nActiveIndexT != -1)
				{
					SortAction();
					GetThruNumber(nActiveIndexT, TargetNumber);
					i = GetActionList(TargetNumber, ActionLocate);
					for(j = 0; j < i; j++)
						InsertActionItem(hLVA, ActionLocate[j], j);
				}
			}
			if(lpnmhdr->hwndFrom == hLVA)
			{
				nActiveIndexA = ListView_GetNextItem(hLVA, -1, LVNI_SELECTED);
				EnableActionItem(hDlg, nActiveIndexA);
			}
			break;
		case LVN_GETINFOTIP:
			if(lpnmhdr->hwndFrom == hLVT)
			{
				LPNMLVGETINFOTIP pGetInfoTip = (LPNMLVGETINFOTIP)lParam;
				tstring str;

				if(pGetInfoTip->iItem==(int)Target.size())
				{
					str = TEXT("ジェスチャー成立時に元マウスメッセージをアプリへ送信しない: ");
					str += Default.HookType ? TEXT("有効") : TEXT("無効");
					str += TEXT("\n");
					str += TEXT("フリースクロール: ");
					str += Default.FreeScroll ? TEXT("有効") : TEXT("無効");
				}
				else
				{
					TCHAR szBaseTargetName[1024] = TEXT("");

					if(Target[pGetInfoTip->iItem].DefaultThru<0)
					{
						CopyText(szBaseTargetName, TEXT("継承しない"));
					}
					else if(Target[pGetInfoTip->iItem].DefaultThru==0)
					{
						CopyText(szBaseTargetName, TEXT("Default"));
					}
					else
					{
						int i;

						for(i=0;i<(int)Target.size();i++)
						{
							if(Target[i].Number==Target[pGetInfoTip->iItem].DefaultThru)
							{
								if(Target[i].Comment[0])
									CopyText(szBaseTargetName, Target[i].Comment);
								else
									FormatText(szBaseTargetName, TEXT("%s %s"), Target[i].FileName[0] ? Target[i].FileName : TEXT("---"), Target[i].ClassName);
							}
						}
					}

					str = TEXT("ファイル名: ");
					str += Target[pGetInfoTip->iItem].FileName;
					str += TEXT("\n");
					str += TEXT("クラス名: ");
					str += Target[pGetInfoTip->iItem].ClassName;
					str += TEXT("\n");
					str += TEXT("タイトル:");
					str += Target[pGetInfoTip->iItem].WindowTitle;
					str += TEXT("\n");
					str += TEXT("ID: ");
					str += Target[pGetInfoTip->iItem].ControlID;
					str += TEXT("\n");
					str += TEXT("継承: ");
					str += szBaseTargetName;
					str += TEXT("\n");
					str += TEXT("ジェスチャー成立時に元マウスメッセージをアプリへ送信しない: ");
					str += Target[pGetInfoTip->iItem].HookType ? TEXT("有効") : TEXT("無効");
					str += TEXT("\n");
					str += TEXT("フリースクロール: ");
					str += Target[pGetInfoTip->iItem].FreeScroll ? TEXT("有効") : TEXT("無効");
					str += TEXT("\n");
					str += TEXT("コメント: ");
					str += Target[pGetInfoTip->iItem].Comment;
				}
				StringCchCopy(pGetInfoTip->pszText, pGetInfoTip->cchTextMax, str.c_str());
			}
			if(lpnmhdr->hwndFrom == hLVA)
			{
				//todo:ツールチップで何か表示したい
//				LPNMLVGETINFOTIP pGetInfoTip = (LPNMLVGETINFOTIP)lParam;
//				TCHAR szText[1024];
//				FormatText(szText, TEXT("%s"), Action[ActionLocate[pGetInfoTip->iItem]].Comment);
//				CopyTextN(pGetInfoTip->pszText, szText, pGetInfoTip->cchTextMax);
			}
			break;
		case PSN_APPLY:
			break;
		case PSN_RESET:
			break;
		}
		break;
	case WM_COMMAND:
		switch(LOWORD(wParam))
		{
		case IDC_BUTTON_TARGETADD:	//ターゲット追加
		case IDC_BUTTON_TARGETEDIT:	//ターゲット編集
			if(LOWORD(wParam)==IDC_BUTTON_TARGETADD)	//ターゲット追加
			{
				if((int)Target.size() >= MAX_TARGET_DATA)
					break;
				LV_TargetLocate = -1;
			}
			if(LOWORD(wParam)==IDC_BUTTON_TARGETEDIT)	//ターゲット編集
			{
				LV_TargetLocate = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
				if(LV_TargetLocate == -1 || LV_TargetLocate == (int)Target.size())//Target:Defaultは編集しないため
					break;
			}

			if(DialogBoxParam(hInstance, MAKEINTRESOURCE(IDD_DIALOG_TARGET), hDlg, TargetDialogProc, (LPARAM)LV_TargetLocate))
			{
				int iItem;
				if(LOWORD(wParam)==IDC_BUTTON_TARGETADD)
				{
					InsertTargetItem(hLVT, (int)Target.size()-1, 0);
					iItem = ListView_GetItemCount(hLVT)-2;
				}
				if(LOWORD(wParam)==IDC_BUTTON_TARGETEDIT)
				{
					InsertTargetItem(hLVT, LV_TargetLocate, 0);
					iItem = LV_TargetLocate;
				}
				ListView_SetItemState(hLVT, -1, 0, LVIS_SELECTED);	//LVN_ITEMCHANGEDが通知されるように選択を解除しておく
				ListView_SetItemState(hLVT, iItem, LVIS_SELECTED, LVIS_SELECTED);	//ターゲットを選択
				ListView_EnsureVisible(hLVT, ListView_GetNextItem(hLVT, -1, LVNI_SELECTED), TRUE);
			}
			break;
		case IDC_BUTTON_ACTIONADD:	//アクション追加
		case IDC_BUTTON_ACTIONEDIT:	//アクション編集
			if(LOWORD(wParam)==IDC_BUTTON_ACTIONADD)	//アクション追加
			{
				if((int)Action.size() >= MAX_ACTION_DATA)
					break;

				LV_TargetLocate = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
				if(LV_TargetLocate == -1)
				{
					ListView_SetItemState(hLVT, ListView_GetItemCount(hLVT)-1, LVIS_SELECTED, LVIS_SELECTED);
					LV_TargetLocate = (int)Target.size();
				}

				LV_ActionLocate = (int)Action.size();
				if(LV_TargetLocate < (int)Target.size())
					SelectedTargetNumber = Target[LV_TargetLocate].Number;
				else
					SelectedTargetNumber = 0;
			}
			if(LOWORD(wParam)==IDC_BUTTON_ACTIONEDIT)	//アクション編集
			{
				nActiveIndexA = ListView_GetNextItem(hLVA, -1, LVNI_SELECTED);
				if(nActiveIndexA == -1)
					break;

				LV_TargetLocate = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
				if(LV_TargetLocate == -1)
					LV_TargetLocate = (int)Target.size();

				if(LV_TargetLocate < (int)Target.size() &&
					nActiveIndexA >= 0 && Action[ActionLocate[nActiveIndexA]].TargetNumber != Target[TargetNumber[0]].Number)
				{
					if(ShowMessage(hDlg, TEXT("このアクションを編集すると、\n他の設定にも影響を与える可能性がありますがよろしいですか？"), TEXT("継承しているアクションを編集しようとしています"), MB_YESNO) != IDYES)
						break;
				}

				LV_ActionLocate = ActionLocate[nActiveIndexA];
				SelectedTargetNumber = Action[LV_ActionLocate].TargetNumber;
			}

			if(DialogBoxParam(hInstance, MAKEINTRESOURCE(IDD_DIALOG_ACTION), hDlg, ActionDialogProc, MAKELPARAM(LV_ActionLocate, SelectedTargetNumber)))
			{
				ListView_SetItemState(hLVT, -1, 0, LVIS_SELECTED);	//LVN_ITEMCHANGEDが通知されるように選択を解除しておく
				ListView_SetItemState(hLVT, LV_TargetLocate, LVIS_SELECTED, LVIS_SELECTED);	//ターゲットを選択
				//todo
				//アクションを追加/編集した後、それを選択した状態にしたい
				//とりあえず、選択がない状態にしておこう
			}
			break;
		case IDC_BUTTON_TARGETDELETE:
			if(ShowMessage(hDlg, TEXT("このターゲットの登録を抹消してもよろしいですか？\nこのターゲットに対するアクションは全て削除されます。"), TEXT("ターゲットの削除"), MB_YESNO) != IDYES)
				break;
			nActiveIndexT = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
			if(nActiveIndexT == -1)
				break;
			iItem = nActiveIndexT;	//削除するアイテムの位置
			TargetDelete(nActiveIndexT);
			ListView_DeleteItem(hLVT, nActiveIndexT);
			if(ListView_GetItemCount(hLVT)>0)
			{
				if(iItem==ListView_GetItemCount(hLVT))
					iItem--;
				ListView_SetItemState(hLVT, iItem, LVIS_SELECTED, LVIS_SELECTED);
			}
			IniChange = TRUE;
			break;
		case IDC_BUTTON_ACTIONDELETE:
			nActiveIndexA = ListView_GetNextItem(hLVA, -1, LVNI_SELECTED);
			if(nActiveIndexA == -1)
				break;
			nActiveIndexT = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
			if(nActiveIndexT == -1)
				break;
			if(nActiveIndexT < (int)Target.size() &&
				Action[ActionLocate[nActiveIndexA]].TargetNumber != Target[TargetNumber[0]].Number)
			{
				if(ShowMessage(hDlg, TEXT("このアクションを削除すると、\n他の設定にも影響を与える可能性がありますがよろしいですか？"), TEXT("継承しているアクションを削除しようとしています"), MB_YESNO) != IDYES)
					break;
			}
			else
			{
				if(ShowMessage(hDlg, TEXT("このアクションを削除してもよろしいですか？"), TEXT("アクションの削除"), MB_YESNO) != IDYES)
					break;
			}
			iItem = nActiveIndexA;	//削除するアイテムの位置
			ActionDelete(ActionLocate[nActiveIndexA]);
			ListView_SetItemState(hLVT, -1, 0, LVIS_SELECTED);	//LVN_ITEMCHANGEDが通知されるように選択を解除しておく
			ListView_SetItemState(hLVT, nActiveIndexT, LVIS_SELECTED, LVIS_SELECTED);	//ターゲットを選択
			//アクションを選択
			if(ListView_GetItemCount(hLVA)>0)
			{
				if(iItem==ListView_GetItemCount(hLVA))
					iItem--;
				ListView_SetItemState(hLVA, iItem, LVIS_SELECTED, LVIS_SELECTED);
			}
			IniChange = TRUE;
			break;
		case IDC_BUTTON_TARGETUP:
			nActiveIndexT = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
			if(nActiveIndexT > 0 && nActiveIndexT < (int)Target.size())
			{
				std::swap(Target[nActiveIndexT - 1], Target[nActiveIndexT]);
				ListView_DeleteItem(hLVT, nActiveIndexT - 1);
				InsertTargetItem(hLVT, nActiveIndexT, 1);
				ListView_SetItemState(hLVT, -1, 0, LVIS_SELECTED);	//LVN_ITEMCHANGEDが通知されるように選択を解除しておく
				ListView_SetItemState(hLVT, nActiveIndexT-1, LVIS_SELECTED, LVIS_SELECTED);	//ターゲットを選択
				ListView_EnsureVisible(hLVT, ListView_GetNextItem(hLVT, -1, LVNI_SELECTED), TRUE);
				IniChange = TRUE;
			}
			break;
		case IDC_BUTTON_TARGETDOWN:
			nActiveIndexT = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
			if(nActiveIndexT >= 0 && nActiveIndexT < (int)Target.size() - 1)
			{
				std::swap(Target[nActiveIndexT], Target[nActiveIndexT + 1]);
				ListView_DeleteItem(hLVT, nActiveIndexT + 1);
				InsertTargetItem(hLVT, nActiveIndexT, 1);
				ListView_SetItemState(hLVT, -1, 0, LVIS_SELECTED);	//LVN_ITEMCHANGEDが通知されるように選択を解除しておく
				ListView_SetItemState(hLVT, nActiveIndexT+1, LVIS_SELECTED, LVIS_SELECTED);	//ターゲットを選択
				ListView_EnsureVisible(hLVT, ListView_GetNextItem(hLVT, -1, LVNI_SELECTED), TRUE);
				IniChange = TRUE;
			}
			break;
		case IDC_BUTTON_TARGETCOPY:
			nActiveIndexT = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
			if(nActiveIndexT!=-1 && nActiveIndexT<(int)Target.size())
			{
				CONFIG config;
				_GetConfig(&config);
				config.target[nActiveIndexT].Number = MinTargetNumber();
				_AddTarget(&config.target[nActiveIndexT]);
				//ターゲットアイテムリストを更新
				ListView_DeleteAllItems(hLVT);
				for(i=0;i<=(int)Target.size();i++)
					InsertTargetItem(hLVT, i, 0);
				//作成したコピーを選択
				ListView_SetItemState(hLVT, ListView_GetItemCount(hLVT)-2, LVIS_SELECTED, LVIS_SELECTED);
				ListView_EnsureVisible(hLVT, ListView_GetNextItem(hLVT, -1, LVNI_SELECTED), TRUE);
			}
			break;
		case IDC_BUTTON_TARGETIMPORT:
		{
			LPWSTR xml = NULL;
			if(DialogBoxParam(hInstance, MAKEINTRESOURCE(IDD_DIALOG_TAGETEDITOR), hDlg, DialogProcTagetEditor, (LPARAM)&xml)==IDOK)
			{
				if(xml)
				{
					CONFIG config;
					int i, ii, iii;
					ConfigReadXmlString(xml, &config, NULL);
					HeapFree(GetProcessHeap(), 0, xml);
					for(i=0;i<(int)config.target.size();i++)
					{
						config.target[i].DefaultThru = 0;	//継承を"default"に変更
						for(ii=0;ii<(int)config.target[i].action.size();ii++)
						{
							for(iii=0;iii<(int)config.target[i].action[ii].command.size();iii++)
							{
								config.target[i].action[ii].command[iii].CommandTarget = 0;	//対象を"アクティブウィンドウ"に変更
							}
						}
						config.target[i].Number = MinTargetNumber();
						_AddTarget(&config.target[i]);
					}
					//ターゲットアイテムリストを更新
					ListView_DeleteAllItems(hLVT);
					for(i=0;i<=(int)Target.size();i++)
						InsertTargetItem(hLVT, i, 0);
					//インポートしたターゲットを選択
					ListView_SetItemState(hLVT, ListView_GetItemCount(hLVT)-2, LVIS_SELECTED, LVIS_SELECTED);
					ListView_EnsureVisible(hLVT, ListView_GetNextItem(hLVT, -1, LVNI_SELECTED), TRUE);
				}
			}
			break;
		}
		case IDC_BUTTON_TARGETEXPORT:
			nActiveIndexT = ListView_GetNextItem(hLVT, -1, LVNI_SELECTED);
			if(nActiveIndexT!=-1)
			{
				CONFIG config;
				LPWSTR xml;
				_GetConfig(&config);
				ConfigWriteXmlString(&config, &xml, 0, 2, nActiveIndexT);	//BOMなし、XML宣言なし、指定したひとつのターゲット
				DialogBoxParam(hInstance, MAKEINTRESOURCE(IDD_DIALOG_TAGETEDITOR), hDlg, DialogProcTagetEditor, (LPARAM)&xml);
				HeapFree(GetProcessHeap(), 0, xml);
			}
			break;
		}
		break;
	default:
		return FALSE;
	}
	return TRUE;
}

//マウスの監視とスクロールの設定に合わせて、項目の有効と無効を切り替える
//ホイール回転でアクティブとフリースクロールは、「スクロールを監視する」がオンのときだけ働く
void EnableScrollItems(HWND hDlg)
{
	BOOL Enable = MouseHookFlag && !IgnoreScroll;

	EnableWindow(GetDlgItem(hDlg, IDC_CHECKBOX_CLASSICMENU), MouseHookFlag);
	EnableWindow(GetDlgItem(hDlg, IDC_CHECKBOX_IGNORESCROLL), MouseHookFlag);
	EnableWindow(GetDlgItem(hDlg, IDC_CHECKBOX_KURUKURU), Enable);
	EnableWindow(GetDlgItem(hDlg, IDC_CHECKBOX_WHEELREDIRECT), Enable);
	EnableWindow(GetDlgItem(hDlg, IDC_CHECKBOX_WHEELACTIVE), Enable && WheelRedirect);
	EnableWindow(GetDlgItem(hDlg, IDC_CHECKBOX_FREESCROLLMODE), Enable && WheelRedirect);
}

//「管理者として開始」をオンにする。Program Files の外では、危険を説明して同意を得る
static void CheckAdminAutoStart(HWND hDlg)
{
	BOOL Accepted = IsInstalled() || ShowMessage(hDlg,
		TEXT("このフォルダは、ほかのプログラムからも書き換えられます。\n")
		TEXT("中のファイルがすり替えられると、UACの確認なしで管理者権限を悪用されるおそれがあります。\n\n")
		TEXT("フォルダを移動または削除するときは、先にこの設定をオフにしてください。\n\n")
		TEXT("それでも、管理者として自動で開始しますか？"),
		TEXT("管理者として開始"), MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2) == IDYES;

	CheckDlgButton(hDlg, IDC_CHECKBOX_ADMINAUTOSTART, Accepted ? BST_CHECKED : BST_UNCHECKED);
}

INT_PTR CALLBACK GeneralDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static HWND hwnd;
	static BOOL AutoStart, AdminAutoStart, AdminAvailable;
	BOOL IniChangeTemp;
	LPNMHDR pnmhdr;

	switch(msg)
	{
	case WM_INITDIALOG:
		hwnd = (HWND)lParam;
		if(MouseHookFlag)
			CheckDlgButton(hDlg, IDC_CHECKBOX_MOUSEHOOK, BST_CHECKED);
		EnableScrollItems(hDlg);
		if(WheelRedirect)
			CheckDlgButton(hDlg, IDC_CHECKBOX_WHEELREDIRECT, BST_CHECKED);
		if(CursorChange)
			CheckDlgButton(hDlg, IDC_CHECKBOX_CURSORCHANGE, BST_CHECKED);
		IniChangeTemp = IniChange;
		SetDlgItemText(hDlg, IDC_EDIT_GESTURECURSOR, GestureCursor);
		SetDlgItemText(hDlg, IDC_EDIT_WAITCURSOR, WaitCursor);
		IniChange = IniChangeTemp;
		if(ShowTaskTray)
			CheckDlgButton(hDlg, IDC_CHECKBOX_SHOWTASKTRAY, BST_CHECKED);
		if(Priority == 0x0080)
			CheckDlgButton(hDlg, IDC_CHECKBOX_HIGH_PRIORITY, BST_CHECKED);
		if(GestureDirection == 4)
			CheckRadioButton(hDlg, IDC_RADIO_GESTUREDIRECTION_4, IDC_RADIO_GESTUREDIRECTION_44, IDC_RADIO_GESTUREDIRECTION_4);
		else if(GestureDirection == 8)
			CheckRadioButton(hDlg, IDC_RADIO_GESTUREDIRECTION_4, IDC_RADIO_GESTUREDIRECTION_44, IDC_RADIO_GESTUREDIRECTION_8);
		else if(GestureDirection == -8)
			CheckRadioButton(hDlg, IDC_RADIO_GESTUREDIRECTION_4, IDC_RADIO_GESTUREDIRECTION_44, IDC_RADIO_GESTUREDIRECTION_84);
		else if(GestureDirection == -4)
			CheckRadioButton(hDlg, IDC_RADIO_GESTUREDIRECTION_4, IDC_RADIO_GESTUREDIRECTION_44, IDC_RADIO_GESTUREDIRECTION_44);
		if(TimeOutType)
			CheckDlgButton(hDlg, IDC_CHECKBOX_TIMEOUTTYPE, BST_CHECKED);
		if(WheelActive)
			CheckDlgButton(hDlg, IDC_CHECKBOX_WHEELACTIVE, BST_CHECKED);
		if(IgnoreScroll)
			CheckDlgButton(hDlg, IDC_CHECKBOX_IGNORESCROLL, BST_CHECKED);
		if(ClassicMenu)
			CheckDlgButton(hDlg, IDC_CHECKBOX_CLASSICMENU, BST_CHECKED);
		if(RunElevated)
			CheckDlgButton(hDlg, IDC_CHECKBOX_RUNELEVATED, BST_CHECKED);
		AutoStart = IsAutoStartEnabled();
		AdminAutoStart = UseAdminTask(FALSE);
		AdminAvailable = CanUseAdminTask();
		if(AutoStart || AdminAutoStart)
			CheckDlgButton(hDlg, IDC_CHECKBOX_AUTOSTART, BST_CHECKED);
		if(AdminAutoStart)
			CheckDlgButton(hDlg, IDC_CHECKBOX_ADMINAUTOSTART, BST_CHECKED);
		if(!IsTaskLocation())
			SetDlgItemText(hDlg, IDC_CHECKBOX_ADMINAUTOSTART, TEXT("管理者として開始(この場所では不可)"));
		EnableWindow(GetDlgItem(hDlg, IDC_CHECKBOX_ADMINAUTOSTART), AdminAvailable && (AutoStart || AdminAutoStart));
		if(KuruKuruFlag)
			CheckDlgButton(hDlg, IDC_CHECKBOX_KURUKURU, BST_CHECKED);
		if(Default.HookType)
			CheckDlgButton(hDlg, IDC_CHECKBOX_DEFAULTHOOKTYPE, BST_CHECKED);
		if(Default.FreeScroll)
			CheckDlgButton(hDlg, IDC_CHECKBOX_FREESCROLLMODE, BST_CHECKED);
		break;
	case WM_NOTIFY:
		pnmhdr = (LPNMHDR)lParam;
		switch(pnmhdr->code)
		{
		case PSN_APPLY:
			//自動起動はconfig.xmlの外に登録するので、OKが押されたときだけ反映する
			{
				BOOL Start = IsDlgButtonChecked(hDlg, IDC_CHECKBOX_AUTOSTART) == BST_CHECKED;
				BOOL Admin = Start && AdminAvailable && IsDlgButtonChecked(hDlg, IDC_CHECKBOX_ADMINAUTOSTART) == BST_CHECKED;
				BOOL Result = TRUE;

				if(Admin != AdminAutoStart)
				{
					Result = SetAdminAutoStart(GetParent(hDlg), Admin);
					if(Result)
						AdminAutoStart = Admin;
				}
				//両方を登録すると、通常の権限のほうが先に起動することがある
				if(Result && (Start && !Admin) != AutoStart)
				{
					Result = SetAutoStart(!AutoStart);
					if(Result)
						AutoStart = !AutoStart;
				}
				if(!Result)
					ShowMessage(hDlg, TEXT("自動起動の設定を変更できませんでした"), TEXT("OpenMauSujiR"), MB_OK|MB_ICONWARNING);
			}
			break;
		case PSN_RESET:
			break;
		}
		break;
	case WM_COMMAND:
		switch(LOWORD(wParam))
		{
		case IDC_CHECKBOX_MOUSEHOOK:
			MouseHookFlag = !MouseHookFlag;
			if(MouseHookFlag)
				SetMouseHook(hwnd);
			else
				MouseUnHook();
			CheckDlgButton(hDlg, IDC_CHECKBOX_MOUSEHOOK, MouseHookFlag ? BST_CHECKED : BST_UNCHECKED);
			EnableScrollItems(hDlg);
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_WHEELREDIRECT:
			WheelRedirect = !WheelRedirect;
			SetWheelRedirectFlag(WheelRedirect);
			CheckDlgButton(hDlg, IDC_CHECKBOX_WHEELREDIRECT, WheelRedirect ? BST_CHECKED : BST_UNCHECKED);
			EnableScrollItems(hDlg);
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_CURSORCHANGE:
			CursorChange = !CursorChange;
			SetCursorHandle(GestureCursor, WaitCursor, CursorChange);
			CheckDlgButton(hDlg, IDC_CHECKBOX_CURSORCHANGE, CursorChange ? BST_CHECKED : BST_UNCHECKED);
			IniChange = TRUE;
			break;
		case IDC_EDIT_GESTURECURSOR:
			if(HIWORD(wParam)==EN_UPDATE)
			{
				GetDlgItemText(hDlg, IDC_EDIT_GESTURECURSOR, GestureCursor, _MAX_PATH);
				SetCursorHandle(GestureCursor, WaitCursor, CursorChange);
				IniChange = TRUE;
			}
			break;
		case IDC_BUTTON_GESTURECURSOR:
			if(PickFile(hDlg, FALSE, TEXT("ジェスチャーカーソルの選択"), CursorFiles, ARRAYSIZE(CursorFiles), FOS_FILEMUSTEXIST, GestureCursor))
				SetDlgItemText(hDlg, IDC_EDIT_GESTURECURSOR, GestureCursor);
			break;
		case IDC_EDIT_WAITCURSOR:
			if(HIWORD(wParam)==EN_UPDATE)
			{
				GetDlgItemText(hDlg, IDC_EDIT_WAITCURSOR, WaitCursor, _MAX_PATH);
				SetCursorHandle(GestureCursor, WaitCursor, CursorChange);
				IniChange = TRUE;
			}
			break;
		case IDC_BUTTON_WAITCURSOR:
			if(PickFile(hDlg, FALSE, TEXT("ジェスチャー開始待ちカーソルの選択"), CursorFiles, ARRAYSIZE(CursorFiles), FOS_FILEMUSTEXIST, WaitCursor))
				SetDlgItemText(hDlg, IDC_EDIT_WAITCURSOR, WaitCursor);
			break;
		case IDC_CHECKBOX_SHOWTASKTRAY:
			ShowTaskTray = !ShowTaskTray;
			if(ShowTaskTray)
				MyTaskTray(hwnd);
			else
				MyTaskTray(NULL);
			CheckDlgButton(hDlg, IDC_CHECKBOX_SHOWTASKTRAY, ShowTaskTray ? BST_CHECKED : BST_UNCHECKED);
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_HIGH_PRIORITY:
			if(Priority!=0x0080)
				Priority = 0x0080;
			else
				Priority = 0x0020;
			SetPriorityClass(GetCurrentProcess(), Priority);
			CheckDlgButton(hDlg, IDC_CHECKBOX_HIGH_PRIORITY, (Priority==0x0080) ? BST_CHECKED : BST_UNCHECKED);
			IniChange = TRUE;
			break;
		case IDC_RADIO_GESTUREDIRECTION_4:
			GestureDirection = 4;
			IniChange = TRUE;
			break;
		case IDC_RADIO_GESTUREDIRECTION_8:
			GestureDirection = 8;
			IniChange = TRUE;
			break;
		case IDC_RADIO_GESTUREDIRECTION_84:
			GestureDirection = -8;
			IniChange = TRUE;
			break;
		case IDC_RADIO_GESTUREDIRECTION_44:
			GestureDirection = -4;
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_TIMEOUTTYPE:
			TimeOutType = !TimeOutType;
			CheckDlgButton(hDlg, IDC_CHECKBOX_TIMEOUTTYPE, TimeOutType ? BST_CHECKED : BST_UNCHECKED);
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_WHEELACTIVE:
			WheelActive = !WheelActive;
			SetWheelActiveFlag(WheelActive);
			CheckDlgButton(hDlg, IDC_CHECKBOX_WHEELACTIVE, WheelActive ? BST_CHECKED : BST_UNCHECKED);
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_AUTOSTART:
			EnableWindow(GetDlgItem(hDlg, IDC_CHECKBOX_ADMINAUTOSTART), AdminAvailable && IsDlgButtonChecked(hDlg, IDC_CHECKBOX_AUTOSTART) == BST_CHECKED);
			//管理者で使う設定なら、自動起動も管理者にする。通常の権限で始めると、毎回UACの確認が出る
			if(RunElevated && AdminAvailable && IsDlgButtonChecked(hDlg, IDC_CHECKBOX_AUTOSTART) == BST_CHECKED &&
				IsDlgButtonChecked(hDlg, IDC_CHECKBOX_ADMINAUTOSTART) != BST_CHECKED)
				CheckAdminAutoStart(hDlg);
			break;
		case IDC_CHECKBOX_ADMINAUTOSTART:
			if(IsDlgButtonChecked(hDlg, IDC_CHECKBOX_ADMINAUTOSTART) == BST_CHECKED)
				CheckAdminAutoStart(hDlg);
			break;
		case IDC_CHECKBOX_RUNELEVATED:
			RunElevated = !RunElevated;
			CheckDlgButton(hDlg, IDC_CHECKBOX_RUNELEVATED, RunElevated ? BST_CHECKED : BST_UNCHECKED);
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_CLASSICMENU:
			ClassicMenu = !ClassicMenu;
			CheckDlgButton(hDlg, IDC_CHECKBOX_CLASSICMENU, ClassicMenu ? BST_CHECKED : BST_UNCHECKED);
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_IGNORESCROLL:
			IgnoreScroll = !IgnoreScroll;
			SetIgnoreScrollFlag(IgnoreScroll);
			CheckDlgButton(hDlg, IDC_CHECKBOX_IGNORESCROLL, IgnoreScroll ? BST_CHECKED : BST_UNCHECKED);
			EnableScrollItems(hDlg);
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_KURUKURU:
			KuruKuruFlag = !KuruKuruFlag;
			CheckDlgButton(hDlg, IDC_CHECKBOX_KURUKURU, KuruKuruFlag ? BST_CHECKED : BST_UNCHECKED);
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_DEFAULTHOOKTYPE:
			Default.HookType = !Default.HookType;
			CheckDlgButton(hDlg, IDC_CHECKBOX_DEFAULTHOOKTYPE, Default.HookType ? BST_CHECKED : BST_UNCHECKED);
			IniChange = TRUE;
			break;
		case IDC_CHECKBOX_FREESCROLLMODE:
			Default.FreeScroll = !Default.FreeScroll;
			CheckDlgButton(hDlg, IDC_CHECKBOX_FREESCROLLMODE, Default.FreeScroll ? BST_CHECKED : BST_UNCHECKED);
			IniChange = TRUE;
			break;
		}
	default:
		return FALSE;
	}
	return TRUE;
}

INT_PTR CALLBACK GestureTrailDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	LPNMHDR pnmhdr;
	TCHAR szText[1024];
	CHOOSECOLOR cc;
	static COLORREF CustColors[16];
	static HBRUSH hBrush;

	switch(msg)
	{
	case WM_INITDIALOG:
		SendDlgItemMessage(hDlg, IDC_SLIDER_GESTURETRAILWIDTH, TBM_SETRANGE, TRUE, MAKELPARAM(1, 20));
		if(MouseGestureTrail)
			CheckDlgButton(hDlg, IDC_CHECKBOX_GESTURETRAIL, BST_CHECKED);
		SendDlgItemMessage(hDlg, IDC_SLIDER_GESTURETRAILWIDTH, TBM_SETPOS, TRUE, MouseGestureTrailWidth);
		FormatText(szText, TEXT("%d"), MouseGestureTrailWidth);
		SetDlgItemText(hDlg, IDC_EDIT_GESTURETRAILWIDTH, szText);
		if(MouseGestureTrailDrawMode==0)
			CheckRadioButton(hDlg, IDC_RADIO_GESTURETRAILMODE_AUTO, IDC_RADIO_GESTURETRAILMODE_LAYEREDWINDOW, IDC_RADIO_GESTURETRAILMODE_AUTO);
		else if(MouseGestureTrailDrawMode==1)
			CheckRadioButton(hDlg, IDC_RADIO_GESTURETRAILMODE_AUTO, IDC_RADIO_GESTURETRAILMODE_LAYEREDWINDOW, IDC_RADIO_GESTURETRAILMODE_DESKTOP);
		else if(MouseGestureTrailDrawMode==2)
			CheckRadioButton(hDlg, IDC_RADIO_GESTURETRAILMODE_AUTO, IDC_RADIO_GESTURETRAILMODE_LAYEREDWINDOW, IDC_RADIO_GESTURETRAILMODE_LAYEREDWINDOW);
		hBrush = CreateSolidBrush(MouseGestureTrailColor);
		break;
	case WM_DESTROY:
		DeleteObject(hBrush);
		break;
	case WM_NOTIFY:
		pnmhdr = (LPNMHDR)lParam;
		switch(pnmhdr->code)
		{
		case PSN_APPLY:
			break;
		case PSN_RESET:
			break;
		}
		break;
	case WM_COMMAND:
		switch(LOWORD(wParam))
		{
		case IDC_CHECKBOX_GESTURETRAIL:
			MouseGestureTrail = !MouseGestureTrail;
			break;
		case IDC_BUTTON_GESTURETRAILCOLOR:
			memset(&cc, 0, sizeof(CHOOSECOLOR));    
			cc.lStructSize  = sizeof (CHOOSECOLOR);
			cc.hwndOwner    = hDlg;
			cc.rgbResult    = MouseGestureTrailColor;
			cc.lpCustColors	= CustColors;
			cc.Flags        = CC_RGBINIT;
			if(ChooseColor(&cc))
			{
				MouseGestureTrailColor = cc.rgbResult;
				DeleteObject(hBrush);
				hBrush = CreateSolidBrush(MouseGestureTrailColor);
				InvalidateRect(hDlg, NULL, TRUE);
			}
			break;
		case IDC_RADIO_GESTURETRAILMODE_AUTO:
			MouseGestureTrailDrawMode = 0;
			SetMouseGestureTrailModeAuto();
			break;
		case IDC_RADIO_GESTURETRAILMODE_DESKTOP:
			MouseGestureTrailDrawMode = 1;
			SetMouseGestureTrailMode(0);
			break;
		case IDC_RADIO_GESTURETRAILMODE_LAYEREDWINDOW:
			MouseGestureTrailDrawMode = 2;
			SetMouseGestureTrailMode(1);
			break;
		}
		break;
	case WM_HSCROLL:
		if(GetDlgItem(hDlg, IDC_SLIDER_GESTURETRAILWIDTH)==(HWND)lParam)
		{
			MouseGestureTrailWidth = (DWORD)SendDlgItemMessage(hDlg, IDC_SLIDER_GESTURETRAILWIDTH, TBM_GETPOS, 0, 0);
			FormatText(szText, TEXT("%d"), MouseGestureTrailWidth);
			SetDlgItemText(hDlg, IDC_EDIT_GESTURETRAILWIDTH, szText);
		}
		break;
	case WM_CTLCOLORSTATIC:
		switch(GetDlgCtrlID((HWND)lParam))
		{
		case IDC_STATIC_GESTURETRAILCOLOR:
			return (INT_PTR)hBrush;
		default:
			return FALSE;
		}
		break;
	default:
		return FALSE;
	}
	return TRUE;
}

//--------------------------------------------------------------------------- ジェスチャー診断

#define MAX_DIAGNOSISLOG	100
#define ID_DIAGNOSISTIMER	1
static std::deque<tstring> DiagnosisLog;	//新しいものが先頭。ファイルには保存しない

static LPCTSTR GetTargetLabel(int Index)
{
	if(Index < 0 || Index >= (int)Target.size())
		return TEXT("Default");
	if(Target[Index].Comment[0])
		return Target[Index].Comment;
	if(Target[Index].FileName[0])
		return Target[Index].FileName;
	if(Target[Index].ClassName[0])
		return Target[Index].ClassName;
	return Target[Index].WindowTitle[0] ? Target[Index].WindowTitle : TEXT("---");
}

static BOOL IsActionOf(const EXECUTECOMMAND& a, int TargetIndex)
{
	if(TargetIndex < 0)
		return FALSE;
	return a.TargetNumber == (TargetIndex < (int)Target.size() ? Target[TargetIndex].Number : 0);
}

//今の操作の記録を足す。フックの中から呼ばれるので、画面には触れない
static void AddDiagnosis(LPCTSTR Result)
{
	TCHAR szText[1200], szGesture[200];
	SYSTEMTIME st;

	if(!hDlgDiagnosis)
		return;
	GetLocalTime(&st);
	GetGestureString(&Gesture.Modifier, &Gesture.Button, Gesture.Move, szGesture, ARRAYSIZE(szGesture));
	FormatText(szText, TEXT("%02d:%02d:%02d  [%s]  %s"), st.wHour, st.wMinute, st.wSecond, szGesture, Result);
	DiagnosisLog.push_front(szText);
	if(DiagnosisLog.size() > MAX_DIAGNOSISLOG)
		DiagnosisLog.pop_back();
	PostMessage(hDlgDiagnosis, DIAGNOSIS_MSG, 0, 0);
}

static void DiagnoseAction(int TargetIndex, int ActionIndex)
{
	TCHAR szText[800];

	if(!hDlgDiagnosis)
		return;
	const EXECUTECOMMAND& a = Action[ActionIndex];
	FormatText(szText, TEXT("「%s」の「%s」を実行しました"), GetTargetLabel(TargetIndex), a.Comment[0] ? a.Comment : TEXT("(コメントなし)"));
	for(int i=0; i<=(int)Target.size() && !IsActionOf(a, TargetIndex); i++)
	{
		if(IsActionOf(a, i))
		{
			AppendFormat(szText, TEXT(" (「%s」から継承)"), GetTargetLabel(i));
			break;
		}
	}
	if(a.Repeat == 0)
		AppendText(szText, TEXT("。ただし、コマンドが1つも登録されていません"));
	AddDiagnosis(szText);
}

//アクションが見つからなかった理由。StartOnly: ボタンを押した時点で、そのボタンから始まるものがなかった
static void DiagnoseMissing(int TargetIndex, BOOL StartOnly)
{
	TCHAR szText[800], szModifier[50];
	int Thru[MAX_TARGET_THRU + 1];
	int Modifier = -1, Other = -1;

	if(!hDlgDiagnosis || TargetIndex < 0)
		return;
	GetThruNumber(TargetIndex, Thru);
	for(int i=0; i<(int)Action.size(); i++)
	{
		BOOL Mine = FALSE;

		if(Action[i].Button != Gesture.Button || Action[i].Repeat == 0 ||
			(!StartOnly && memcmp(Action[i].Move, Gesture.Move, sizeof(Gesture.Move)) != 0))
			continue;
		for(int j=0; j<=MAX_TARGET_THRU; j++)
			Mine |= IsActionOf(Action[i], Thru[j]);
		if(Mine)
			Modifier = i;
		else if(Action[i].Modifier & MODIFIER_DISABLE || Action[i].Modifier == Gesture.Modifier)
			Other = i;
	}
	if(Modifier >= 0 && !(Action[Modifier].Modifier & MODIFIER_DISABLE) && Action[Modifier].Modifier != Gesture.Modifier)
	{
		if(Action[Modifier].Modifier)
		{
			get_modifiername(Action[Modifier].Modifier, szModifier, ARRAYSIZE(szModifier));
			StrTrim(szModifier, TEXT(" +"));
		}
		else
			CopyText(szModifier, TEXT("修飾キーなし"));
		FormatText(szText, TEXT("「%s」では、修飾キーの条件が違います (登録は %s)"), GetTargetLabel(TargetIndex), szModifier);
	}
	else if(!StartOnly && Gesture.Move[0] == 0)
		CopyText(szText, TEXT("動かさずに離したので、ふつうのクリックとして扱いました"));
	else if(Other >= 0)
	{
		int Index = 0;
		while(Index < (int)Target.size() && !IsActionOf(Action[Other], Index))
			Index++;
		FormatText(szText, TEXT("「%s」には%sがありません。「%s」にはあります"), GetTargetLabel(TargetIndex),
			StartOnly ? TEXT("、このボタンで始まる登録") : TEXT("、この操作の登録"), GetTargetLabel(Index));
	}
	else
		FormatText(szText, TEXT("「%s」には%sがありません"), GetTargetLabel(TargetIndex), StartOnly ? TEXT("、このボタンで始まる登録") : TEXT("、この操作の登録"));
	AddDiagnosis(szText);
}

//ボタンを押したが、ジェスチャーを始めなかった
static void DiagnoseStart(int TargetIndex, HWND hWnd)
{
	DWORD ProcessId = 0;

	if(!hDlgDiagnosis || !IsStartButtonUsed(Gesture.Button))
		return;
	GetWindowThreadProcessId(hWnd, &ProcessId);
	if(ProcessId == GetCurrentProcessId())
		return;
	if(TargetIndex < 0)
		AddDiagnosis(TEXT("アプリの情報を調べられないので、ジェスチャーを使えません"));
	else
		DiagnoseMissing(TargetIndex, TRUE);
}

//こちらより高い権限で動いていて、ジェスチャーが届かないアプリか
static BOOL IsHigherPrivilege(HWND hWnd)
{
	DWORD ProcessId = 0, dwSize = 0;
	TOKEN_ELEVATION te = {0};
	HANDLE hProcess, hToken;
	BOOL Result = FALSE;

	if(IsElevated())
		return FALSE;
	GetWindowThreadProcessId(ResolveFrameWindow(hWnd), &ProcessId);
	hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, ProcessId);
	if(!hProcess)
		return GetLastError() == ERROR_ACCESS_DENIED;
	if(OpenProcessToken(hProcess, TOKEN_QUERY, &hToken))
	{
		Result = GetTokenInformation(hToken, TokenElevation, &te, sizeof(te), &dwSize) && te.TokenIsElevated;
		CloseHandle(hToken);
	}
	else
		Result = GetLastError() == ERROR_ACCESS_DENIED;
	CloseHandle(hProcess);
	return Result;
}

static tstring DescribeWindow(HWND hWnd)
{
	TCHAR szText[_MAX_PATH + 100], szBuffer[_MAX_PATH + 1];
	std::vector<TARGETCHECK> Checks;
	int Thru[MAX_TARGET_THRU + 1];
	tstring Text, Buttons;
	int Found = SearchTarget(hWnd, FALSE, &Checks);

	if(!MouseHookFlag)
		Text += TEXT("※「マウスを監視する」がオフなので、ジェスチャーは動きません\r\n");
	if(IsHigherPrivilege(hWnd))
		Text += TEXT("※管理者権限のアプリです。OpenMauSujiR も管理者として起動しないと、ジェスチャーを使えません\r\n");
	if(Found < 0)
		Text += TEXT("※アプリの情報を調べられないので、ジェスチャーを使えません\r\n");
	else
	{
		Text += TEXT("ターゲット : 「");
		Text += GetTargetLabel(Found);
		Text += TEXT("」");
		if(Found == (int)Target.size())
			Text += TEXT(" (どのターゲットの条件にも合わない)");
		GetThruNumber(Found, Thru);
		for(int i=1; i<=MAX_TARGET_THRU && Thru[i] >= 0; i++)
		{
			Text += (i == 1) ? TEXT("  継承 : 「") : TEXT(" → 「");
			Text += GetTargetLabel(Thru[i]);
			Text += TEXT("」");
		}
		//始められる操作
		for(int Button=BUTTON_L; Button<=WHEEL_RIGHT; Button++)
		{
			BOOL Used = FALSE;
			for(int i=0; i<(int)Action.size() && !Used; i++)
			{
				for(int j=0; j<=MAX_TARGET_THRU && Action[i].Button == Button && Action[i].Repeat > 0; j++)
					Used |= IsActionOf(Action[i], Thru[j]);
			}
			if(Used)
			{
				Buttons += Buttons.empty() ? TEXT("") : TEXT("、");
				Buttons += GetGestureString(NULL, &Button, NULL, szBuffer, ARRAYSIZE(szBuffer));
			}
		}
		Text += TEXT("\r\n使えるボタンとホイール : ");
		Text += Buttons.empty() ? TEXT("なし(アクションが登録されていません)") : Buttons.c_str();
		Text += TEXT("\r\n");
		for(size_t i=0; i<Checks.size(); i++)
		{
			const TARGETCHECK& c = Checks[i];
			if(c.Index == Found)
				continue;
			Text += TEXT("・「");
			Text += GetTargetLabel(c.Index);
			Text += TEXT("」");
			if(c.ClassName && c.ControlID && c.WindowTitle)
				Text += TEXT("の条件にも合いますが、一覧で上にあるほうを使います\r\n");
			else if(!Target[c.Index].FileName[0])
				Text.erase(Text.rfind(TEXT("・")));	//アプリを限らない条件が合わないのは当たり前なので、書かない
			else
			{
				LPCTSTR Separator = TEXT("は、");
				if(!c.ClassName) { Text += Separator; Text += TEXT("クラス名"); Separator = TEXT("と"); }
				if(!c.ControlID) { Text += Separator; Text += TEXT("コントロールID"); Separator = TEXT("と"); }
				if(!c.WindowTitle) { Text += Separator; Text += TEXT("ウィンドウタイトル"); }
				Text += TEXT("が条件に合いません\r\n");
			}
		}
	}
	GetFileNameFromHwnd(hWnd, szBuffer, _MAX_PATH);
	FormatText(szText, TEXT("ファイル : %s\r\n"), szBuffer);
	Text += szText;
	szBuffer[0] = 0;
	GetClassName(hWnd, szBuffer, MAX_CLASSNAME);
	FormatText(szText, TEXT("クラス : %s  コントロールID : %d\r\n"), szBuffer, (int)GetWindowLongPtr(hWnd, GWLP_ID));
	Text += szText;
	szBuffer[0] = 0;
	GetWindowText(GetRootWindow(hWnd), szBuffer, 256);
	FormatText(szText, TEXT("タイトル : %s"), szBuffer);
	Text += szText;
	return Text;
}

static INT_PTR CALLBACK DiagnosisDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static HWND hLast;
	static POINT LastPos;
	static ULONGLONG LastTime;	//最後に調べた時刻
	static tstring LastText;

	switch(msg)
	{
	case WM_INITDIALOG:
		hLast = NULL;
		LastText.clear();
		SendMessage(hDlg, WM_SETICON, ICON_BIG, (LPARAM)LoadSharedIcon(hInstance, MAKEINTRESOURCE(IDI_ICON1)));
		SetDlgItemText(hDlg, IDC_EDIT_DIAGWINDOW, TEXT("調べたいアプリの上に、マウスを移してください。"));
		SetDlgItemText(hDlg, IDC_EDIT_DIAGLOG, TEXT("調べたいアプリの上で、ジェスチャーを行ってください。"));
		SetTimer(hDlg, ID_DIAGNOSISTIMER, 250, NULL);
		return TRUE;
	case WM_TIMER:
	{
		POINT Pos;
		HWND hWnd;
		DWORD ProcessId = 0;

		//ジェスチャーの途中は、判定の邪魔をしない
		if(Gesture.Button >= BUTTON_L && Gesture.Button <= BUTTON_X2)
			return TRUE;
		if(!GetCursorPos(&Pos) || (hWnd = WindowFromPoint(Pos)) == NULL)
			return TRUE;
		GetWindowThreadProcessId(hWnd, &ProcessId);
		if(ProcessId == GetCurrentProcessId())	//この画面で結果を読んでいる
			return TRUE;
		//動かしている間は調べない。相手の応答が遅いと、マウスの動きが引っかかる
		if(Pos.x != LastPos.x || Pos.y != LastPos.y)
		{
			LastPos = Pos;
			hLast = NULL;
			return TRUE;
		}
		if(hWnd == hLast && GetTickCount64() - LastTime < 2000)
			return TRUE;
		hLast = hWnd;
		LastTime = GetTickCount64();
		tstring Text = DescribeWindow(hWnd);
		if(Text != LastText)
		{
			LastText = Text;
			SetDlgItemText(hDlg, IDC_EDIT_DIAGWINDOW, Text.c_str());
		}
		return TRUE;
	}
	case DIAGNOSIS_MSG:
	{
		tstring Text;
		for(size_t i=0; i<DiagnosisLog.size(); i++)
		{
			Text += DiagnosisLog[i];
			Text += TEXT("\r\n");
		}
		SetDlgItemText(hDlg, IDC_EDIT_DIAGLOG, Text.c_str());
		return TRUE;
	}
	case WM_COMMAND:
		if(LOWORD(wParam) == IDC_BUTTON_DIAGCLEAR)
		{
			DiagnosisLog.clear();
			SetDlgItemText(hDlg, IDC_EDIT_DIAGLOG, TEXT(""));
		}
		else if(LOWORD(wParam) == IDCANCEL)
			DestroyWindow(hDlg);
		return TRUE;
	case WM_DESTROY:
		KillTimer(hDlg, ID_DIAGNOSISTIMER);
		hDlgDiagnosis = NULL;
		DiagnosisLog.clear();
		LastText.clear();
		return TRUE;
	}
	return FALSE;
}

static void ShowDiagnosis()
{
	if(!hDlgDiagnosis)
	{
		DarkDialogScope Scope;
		hDlgDiagnosis = CreateDialogParam(hInstance, MAKEINTRESOURCE(IDD_DIALOG_DIAGNOSIS), hMainWindow, DiagnosisDialogProc, 0);
	}
	if(hDlgDiagnosis)
		_SetForegroundWindow(hDlgDiagnosis);
}

INT_PTR CALLBACK DialogProcOption(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static HWND hwnd;
	#define MAX_PAGES 5
	static HWND hDlgPage[MAX_PAGES];
	static BOOL bChanged[MAX_PAGES];
	TV_INSERTSTRUCT is;
	RECT rc;
	POINT pt;
	LPNMHDR pnmhdr;
	int i;
	PSHNOTIFY psn;
	HMENU hMenu;

	switch(msg)
	{
	case WM_INITDIALOG:
		hwnd = (HWND)lParam;
		hDlgOption = hDlg;
		SendMessage(hDlg, WM_SETICON, ICON_BIG, (LPARAM)LoadSharedIcon(hInstance, MAKEINTRESOURCE(IDI_ICON1)));
		SetWindowTheme(GetDlgItem(hDlg, IDC_TREE_PAGE), L"Explorer", NULL);
		TreeView_SetItemHeight(GetDlgItem(hDlg, IDC_TREE_PAGE), MulDiv(36, GetDpiForWindow(hDlg), 96));
		//ツリー
		is.hParent = TVI_ROOT;
		is.hInsertAfter = TVI_LAST;
		is.item.mask = TVIF_TEXT|TVIF_PARAM;
		is.item.pszText = TEXT("マウスジェスチャー");
		is.item.lParam = 0;
		TreeView_InsertItem(GetDlgItem(hDlg, IDC_TREE_PAGE), &is);
		is.item.pszText = TEXT("全般");
		is.item.lParam = 1;
		TreeView_InsertItem(GetDlgItem(hDlg, IDC_TREE_PAGE), &is);
		is.item.pszText = TEXT("マウ筋ナビ");
		is.item.lParam = 2;
		TreeView_InsertItem(GetDlgItem(hDlg, IDC_TREE_PAGE), &is);
		is.item.pszText = TEXT("マウス感度");
		is.item.lParam = 3;
		TreeView_InsertItem(GetDlgItem(hDlg, IDC_TREE_PAGE), &is);
		is.item.pszText = TEXT("軌跡");
		is.item.lParam = 4;
		TreeView_InsertItem(GetDlgItem(hDlg, IDC_TREE_PAGE), &is);
		//ページ
		GetWindowRect(GetDlgItem(hDlg, IDC_STATIC_PAGE), &rc);
		pt.x = rc.left;
		pt.y = rc.top;
		ScreenToClient(hDlg, &pt);
		hDlgPage[0] = CreateDialogParam(hInstance, MAKEINTATOM(IDD_DIALOG_INIEDIT), hDlg, IniEditDialogProc, (LPARAM)hwnd);
		SetWindowPos(hDlgPage[0], GetDlgItem(hDlg, IDC_TREE_PAGE), pt.x, pt.y, rc.right-rc.left, rc.bottom-rc.top, SWP_NOACTIVATE);
		hDlgPage[1] = CreateDialogParam(hInstance, MAKEINTATOM(IDD_DIALOG_GENERAL), hDlg, GeneralDialogProc, (LPARAM)hwnd);
		SetWindowPos(hDlgPage[1], GetDlgItem(hDlg, IDC_TREE_PAGE), pt.x, pt.y, rc.right-rc.left, rc.bottom-rc.top, SWP_NOACTIVATE);
		hDlgPage[2] = CreateDialogParam(hInstance, MAKEINTATOM(IDD_DIALOG_NAVIEDIT), hDlg, NaviEditDialogProc, (LPARAM)hwnd);
		SetWindowPos(hDlgPage[2], GetDlgItem(hDlg, IDC_TREE_PAGE), pt.x, pt.y, rc.right-rc.left, rc.bottom-rc.top, SWP_NOACTIVATE);
		hDlgPage[3] = CreateDialogParam(hInstance, MAKEINTATOM(IDD_DIALOG_QUANTITY), hDlg, QuantityDialogProc, (LPARAM)hwnd);
		SetWindowPos(hDlgPage[3], GetDlgItem(hDlg, IDC_TREE_PAGE), pt.x, pt.y, rc.right-rc.left, rc.bottom-rc.top, SWP_NOACTIVATE);
		hDlgPage[4] = CreateDialogParam(hInstance, MAKEINTATOM(IDD_DIALOG_GESTURETRAIL), hDlg, GestureTrailDialogProc, (LPARAM)hwnd);
		SetWindowPos(hDlgPage[4], GetDlgItem(hDlg, IDC_TREE_PAGE), pt.x, pt.y, rc.right-rc.left, rc.bottom-rc.top, SWP_NOACTIVATE);
		for(i=0;i<MAX_PAGES;i++)
			bChanged[i] = FALSE;
		//システムメニュー
		hMenu = GetSystemMenu(hDlg, FALSE);
		InsertMenuText(hMenu, 0, TRUE, 0, NULL, FALSE);
		InsertMenuText(hMenu, 0, TRUE, 1, TEXT("OpenMauSujiRを終了(&X)"), FALSE);
		InsertMenuText(hMenu, 0, TRUE, 2, TEXT("ヘルプを起動(&H)..."), FALSE);
		InsertMenuText(hMenu, 0, TRUE, 3, TEXT("バージョン情報(&A)..."), FALSE);
		break;
	case WM_DESTROY:
		for(i=0;i<MAX_PAGES;i++)
		{
			if(hDlgPage[i])
				DestroyWindow(hDlgPage[i]);
			hDlgPage[i] = NULL;
		}
		hDlgOption = NULL;
		break;
	case WM_NOTIFY:
		pnmhdr = (LPNMHDR)lParam;
		if(pnmhdr->idFrom==IDC_TREE_PAGE)
		{
			LPNMTREEVIEW pnmtv = (LPNMTREEVIEW)lParam;
			int i;
			BOOL bExist = FALSE;
			switch(pnmtv->hdr.code)
			{
			case TVN_SELCHANGED:
				for(i=0;i<MAX_PAGES;i++)
				{
					if(pnmtv->itemNew.lParam==i)
						ShowWindow(hDlgPage[i], SW_SHOW);
					else
						ShowWindow(hDlgPage[i], SW_HIDE);
				}
				break;
			}
		}
		break;
	case WM_COMMAND:
		switch(LOWORD(wParam))
		{
		case IDC_BUTTON_EXIT:
			PostMessage(hwnd, WM_CLOSE, 0, 0);	//メインウィンドウにWM_CLOSEをポストする
			break;
		case IDC_BUTTON_HELP:
			OpenHelp();
			break;
		case IDC_BUTTON_DIAGNOSIS:
			ShowDiagnosis();
			break;
		case IDC_BUTTON_VERSION:
			ShowVersionInfo(hDlg);
			break;
		case IDOK:
		case 12321:	//12321=適用ボタン
			psn.hdr.code = PSN_APPLY;
			for(i=0;i<MAX_PAGES;i++)
			{
				if(hDlgPage[i])
					SendMessage(hDlgPage[i], WM_NOTIFY, 0, (LPARAM)&psn);
			}
			for(i=0;i<MAX_PAGES;i++)
				bChanged[i] = FALSE;
			EnableWindow(GetDlgItem(hDlg, 12321), FALSE);
			if(LOWORD(wParam)==IDOK)
				EndDialog(hDlg, IDOK);
			break;
		case IDCANCEL:
			psn.hdr.code = PSN_RESET;
			for(i=0;i<MAX_PAGES;i++)
			{
				if(hDlgPage[i])
					SendMessage(hDlgPage[i], WM_NOTIFY, 0, (LPARAM)&psn);
			}
			EndDialog(hDlg, IDCANCEL);
			break;
		}
		break;
	case WM_SYSCOMMAND:
		switch(LOWORD(wParam))
		{
		case 1:
			SendMessage(hDlg, WM_COMMAND, IDC_BUTTON_EXIT, 0);
			break;
		case 2:
			SendMessage(hDlg, WM_COMMAND, IDC_BUTTON_HELP, 0);
			break;
		case 3:
			SendMessage(hDlg, WM_COMMAND, IDC_BUTTON_VERSION, 0);
			break;
		default:
			return FALSE;
		}
		break;
	case PSM_CHANGED:
		for(i=0;i<MAX_PAGES;i++)
		{
			if(hDlgPage[i]==(HWND)wParam)
				bChanged[i] = TRUE;
		}
		EnableWindow(GetDlgItem(hDlg, 12321), TRUE);
		break;
	default:
		if(msg==WM_APP+WM_COMMAND)
		{
			switch(LOWORD(wParam))
			{
			case IDM_MOUSEHOOK:
				SendMessage(hDlgPage[1], WM_COMMAND, MAKEWPARAM(IDC_CHECKBOX_MOUSEHOOK, 0), 0);
				break;
			case IDM_WHEELREDIRECT:
				SendMessage(hDlgPage[1], WM_COMMAND, MAKEWPARAM(IDC_CHECKBOX_WHEELREDIRECT, 0), 0);
				break;
			case IDM_HIDEMAUSUJINAVI:
				CheckRadioButton(hDlgPage[2], IDC_RADIO_NAVITYPE_NONE, IDC_RADIO_NAVITYPE_FLOAT, IDC_RADIO_NAVITYPE_NONE);
				break;
			case IDM_SHOWMAUSUJINAVI:
				CheckRadioButton(hDlgPage[2], IDC_RADIO_NAVITYPE_NONE, IDC_RADIO_NAVITYPE_FLOAT, IDC_RADIO_NAVITYPE_FIXED);
				break;
			case IDM_TIPMAUSUJINAVI:
				CheckRadioButton(hDlgPage[2], IDC_RADIO_NAVITYPE_NONE, IDC_RADIO_NAVITYPE_FLOAT, IDC_RADIO_NAVITYPE_FLOAT);
				break;
			}
		}
		return FALSE;
	}
	return TRUE;
}

void MakeTrayMenu(HWND hWnd)
{
	HMENU hMenu, hSubMenu;
	POINT pt;

	PopupFlag = TRUE;
	hMenu = LoadMenu(hInstance, MAKEINTRESOURCE(IDR_TRAYMENU));
	hSubMenu = GetSubMenu(hMenu, 0);
	if(hDlgOption)
	{
		EnableMenuItem(hMenu, IDM_IMPORTSETTING, MF_BYCOMMAND|MF_GRAYED);
		EnableMenuItem(hMenu, IDM_EXPORTSETTING, MF_BYCOMMAND|MF_GRAYED);
	}
	if(NaviType==NaviTypeNone)
		CheckMenuRadioItem(hMenu, IDM_SHOWMAUSUJINAVI, IDM_TIPMAUSUJINAVI, IDM_HIDEMAUSUJINAVI, MF_BYCOMMAND);
	else if(NaviType==NaviTypeFixed)
		CheckMenuRadioItem(hMenu, IDM_SHOWMAUSUJINAVI, IDM_TIPMAUSUJINAVI, IDM_SHOWMAUSUJINAVI, MF_BYCOMMAND);
	else if(NaviType==NaviTypeFloat)
		CheckMenuRadioItem(hMenu, IDM_SHOWMAUSUJINAVI, IDM_TIPMAUSUJINAVI, IDM_TIPMAUSUJINAVI, MF_BYCOMMAND);
	if(MouseHookFlag == TRUE)
		SetMenuChecked(hMenu, IDM_MOUSEHOOK);
	if(!MouseHookFlag || IgnoreScroll)
		EnableMenuItem( hMenu, IDM_WHEELREDIRECT, MF_BYCOMMAND | MF_GRAYED );
	if(WheelRedirect)
		SetMenuChecked(hMenu, IDM_WHEELREDIRECT);
	InsertMenuText(hSubMenu, IDM_ENDMAUSUJI, FALSE, IDM_RESTARTELEVATED,
		IsElevated() ? TEXT("通常の権限で再起動(&R)") : TEXT("管理者として再起動(&R)..."), hDlgOption != NULL);
	InsertMenuText(hSubMenu, IDM_OPENHELP, FALSE, IDM_DIAGNOSIS, TEXT("ジェスチャー診断(&D)..."), FALSE);
	GetCursorPos(&pt);
	_SetForegroundWindow(hWnd);
	ShowPopupMenu(hSubMenu, TPM_RIGHTBUTTON|TPM_BOTTOMALIGN, pt.x, pt.y, hWnd);
	DestroyMenu(hMenu);
	PostMessage(hWnd, WM_NULL, 0, 0);
	PopupFlag = FALSE;
	SetTimer(hWnd, ID_NAVITIMER, NaviDeleteTime, NULL);
}

BOOL CheckButtonUp(int ButtonCode)
{
	BOOL ButtonUpFlag = FALSE;

	switch(ButtonCode)
	{
	case BUTTON_L:
		if(!(GetSystemMetrics(SM_SWAPBUTTON)) && !IsMouseButtonDown(VK_LBUTTON) ||
			(GetSystemMetrics(SM_SWAPBUTTON) && !IsMouseButtonDown(VK_RBUTTON)))
			ButtonUpFlag = TRUE;
		break;
	case BUTTON_M:
		if(!IsMouseButtonDown(VK_MBUTTON))
			ButtonUpFlag = TRUE;
		break;
	case BUTTON_R:
		if(!(GetSystemMetrics(SM_SWAPBUTTON)) && !IsMouseButtonDown(VK_RBUTTON) ||
			(GetSystemMetrics(SM_SWAPBUTTON) && !IsMouseButtonDown(VK_LBUTTON)))
			ButtonUpFlag = TRUE;
		break;
	case BUTTON_X1:
		if(!IsMouseButtonDown(VK_XBUTTON1))
			ButtonUpFlag = TRUE;
		break;
	case BUTTON_X2:
		if(!IsMouseButtonDown(VK_XBUTTON2))
			ButtonUpFlag = TRUE;
		break;
	}
	return ButtonUpFlag;
}

void DoubleClickProc(HWND hwnd, UINT id)
{
	DoubleClickFlag = -1;
	KillTimer(hwnd, ID_DBLCLKTIMER);
}

void HookCheckProc(HWND hwnd, UINT id)
{
	static POINT LastPos = {0,0};
	POINT TempPos;

	if(MouseHookFlag == TRUE)
	{
		GetCursorPos(&TempPos);
		if((TempPos.x != LastPos.x || TempPos.y != LastPos.y) && HookCheckFlag == FALSE)
		{
			MouseUnHook();
			SetMouseHook(hwnd);
		}
		LastPos = TempPos;
		HookCheckFlag = FALSE;
	}
}

void KuruKuruTimerProc(HWND hwnd, UINT id)
{
	KuruKuruTimeoutFlag = TRUE;
	SetKuruKuruFlag(FALSE);
	KillTimer(hwnd, ID_KURUKURUTIMER);
}

void KuruKuruScroll(HWND hWnd, int CursorPosx, int CursorPosy)
{
	static POINT LastPos;
	static int LastScrollCourse = 0;
	static int StartCourse = -1;
	static int LastMove = -1;
	static int PosDiffx = 0, PosDiffy = 0;
	static BOOL ScrollFlag = FALSE;
	static int RealScrollSensitivity = 0;	
	static int MoveValuex[4] = {0,0,0,0};
	static int MoveValuey[4] = {0,0,0,0};
	int TotalMoveValuex, TotalMoveValuey, DiffMoveValuex, DiffMoveValuey;
	int ScrollCount;
	int RealMove = -1;
	static int LastPosx = 0, LastPosy = 0;
	DOUBLE TempCircleRate = CircleRate;

	if(KuruKuruTimeoutFlag == TRUE)
	{
		KuruKuruTimeoutFlag = FALSE;
		StartCourse = 0;
		ScrollFlag = FALSE;
		LastMove = -1;
		RealScrollSensitivity = 0;
		MoveValuex[S_MOVE_UP] = 0;
		MoveValuex[S_MOVE_RIGHT] = 0;
		MoveValuex[S_MOVE_DOWN] = 0;
		MoveValuex[S_MOVE_LEFT] = 0;
		MoveValuey[S_MOVE_UP] = 0;
		MoveValuey[S_MOVE_RIGHT] = 0;
		MoveValuey[S_MOVE_DOWN] = 0;
		MoveValuey[S_MOVE_LEFT] = 0;
		PosDiffx = 0;
		PosDiffy = 0;
		GetCursorPos(&LastPos);
	}
	if(LastPosx == CursorPosx && LastPosy == CursorPosy)
		return;
	LastPosx = CursorPosx;
	LastPosy = CursorPosy;
	PosDiffx += CursorPosx - LastPos.x;
	PosDiffy += CursorPosy - LastPos.y;
	if((PosDiffx * PosDiffx) + (PosDiffy * PosDiffy) > ((MoveQuantity < 5 ? MoveQuantity : 5) * (MoveQuantity < 5 ? MoveQuantity : 5))) 
	{
		if(abs(PosDiffx) < abs(PosDiffy))
		{
			if(PosDiffy < 0)
				RealMove = S_MOVE_UP;
			else
				RealMove = S_MOVE_DOWN;
		}
		else
		{
			if(PosDiffx < 0)
				RealMove = S_MOVE_LEFT;
			else
				RealMove = S_MOVE_RIGHT;
		}
		MoveValuex[RealMove] += PosDiffx;
		MoveValuey[RealMove] += PosDiffy;
		if(LastMove == -1)
		{
			StartCourse = RealMove;
			LastMove = RealMove;
		}
		else if(LastMove != RealMove)
		{
			if(RealMove == (LastMove + 1) % 4)//右回り
			{
				if(ScrollFlag == FALSE)
				{
					if(LastScrollCourse == -1)//前回と同じ回転方向であれば
					{
						if(StartCourse != -1 && (StartCourse + 1) % 4 == RealMove)
						{
							TotalMoveValuex = abs(MoveValuex[0]) + abs(MoveValuex[1]) + abs(MoveValuex[2]) + abs(MoveValuex[3]);
							TotalMoveValuey = abs(MoveValuey[0]) + abs(MoveValuey[1]) + abs(MoveValuey[2]) + abs(MoveValuey[3]);
							DiffMoveValuex = abs(MoveValuex[0] + MoveValuex[1] + MoveValuex[2] + MoveValuex[3]);
							DiffMoveValuey = abs(MoveValuey[0] + MoveValuey[1] + MoveValuey[2] + MoveValuey[3]);
							if(TotalMoveValuex <= TotalMoveValuey * (2 - (TempCircleRate / 100))
								&& TotalMoveValuex >= TotalMoveValuey * (TempCircleRate / 100)
								&& DiffMoveValuex <= TotalMoveValuex * (1 - (TempCircleRate / 100))
								&& DiffMoveValuey <= TotalMoveValuey * (1 - (TempCircleRate / 100)))
							{
								ScrollFlag = TRUE;
								GetCursorPos(&LastPos);
								SetKuruKuruFlag(TRUE);
							}
							else
							{
								MoveValuex[RealMove] = PosDiffx;
								MoveValuey[RealMove] = PosDiffy;
								StartCourse = RealMove;
							}
						}
					}
					else
					{
						LastScrollCourse = -1;
						StartCourse = LastMove;
						RealScrollSensitivity = 0;
					}
				}
				else
				{
					LastScrollCourse = -1;
				}
			}
			else if((RealMove + 1) % 4 == LastMove)//左回り
			{
				if(ScrollFlag == FALSE)
				{
					if(LastScrollCourse == 1)
					{
						if(StartCourse != -1 && StartCourse == (RealMove + 1) % 4)
						{
							TotalMoveValuex = abs(MoveValuex[0]) + abs(MoveValuex[1]) + abs(MoveValuex[2]) + abs(MoveValuex[3]);
							TotalMoveValuey = abs(MoveValuey[0]) + abs(MoveValuey[1]) + abs(MoveValuey[2]) + abs(MoveValuey[3]);
							DiffMoveValuex = abs(MoveValuex[0] + MoveValuex[1] + MoveValuex[2] + MoveValuex[3]);
							DiffMoveValuey = abs(MoveValuey[0] + MoveValuey[1] + MoveValuey[2] + MoveValuey[3]);
							if(TotalMoveValuex <= TotalMoveValuey * (2 - (TempCircleRate / 100))
								&& TotalMoveValuex >= TotalMoveValuey * (TempCircleRate / 100)
								&& DiffMoveValuex <= TotalMoveValuex * (1 - (TempCircleRate / 100))
								&& DiffMoveValuey <= TotalMoveValuey * (1 - (TempCircleRate / 100)))
							{
								ScrollFlag = TRUE;
								GetCursorPos(&LastPos);
								SetKuruKuruFlag(TRUE);
							}
							else
							{
								MoveValuex[RealMove] = PosDiffx;
								MoveValuey[RealMove] = PosDiffy;
								StartCourse = RealMove;
							}
						}
					}
					else
					{
						LastScrollCourse = 1;
						StartCourse = LastMove;
						RealScrollSensitivity = 0;
					}
				}
				else
				{
					LastScrollCourse = 1;
				}
			}
			LastMove = RealMove;
		}
		if(ScrollFlag == TRUE)
		{
			RealScrollSensitivity += abs(PosDiffy);
			RealScrollSensitivity += abs(PosDiffx);
			if(RealScrollSensitivity >= ScrollSensitivity)
			{
				ScrollCount = RealScrollSensitivity / ScrollSensitivity;
				RealScrollSensitivity -= ScrollSensitivity * ScrollCount;
				PostMessage(WindowFromPoint(LastPos), WM_MOUSEWHEEL, MAKEWPARAM(0, 120 * ScrollCount * LastScrollCourse), MAKELPARAM(CursorPosx, CursorPosy));
			}
		}
		else
		{
			LastPos.x = CursorPosx;
			LastPos.y = CursorPosy;
		}
		PosDiffx = 0;
		PosDiffy = 0;
	}
	SetTimer(hWnd, ID_KURUKURUTIMER, KuruKuruTimeOut, NULL);
}

void FreeScroll(int CursorPosx, int CursorPosy, BOOL ScrollInitFlag, HWND hWnd)
{
	static HWND hwTarget;
	static POINT LastPos;
	static int MoveValuex;
	static int MoveValuey;
	int ScrollCount;

	if(ScrollInitFlag == TRUE)
	{
		MoveValuex = 0;
		MoveValuey = 0;
		GetCursorPos(&LastPos);
		hwTarget = hWnd;
		return;
	}
	MoveValuex += CursorPosx - LastPos.x;
	MoveValuey += LastPos.y - CursorPosy;
	if(abs(MoveValuex) >= ScrollSensitivity)
	{
		ScrollCount = MoveValuex / ScrollSensitivity;
		MoveValuex -= ScrollSensitivity * ScrollCount;
		PostMessage(hwTarget, WM_MOUSEHWHEEL, MAKEWPARAM(0, 120 * ScrollCount), MAKELPARAM(CursorPosx, CursorPosy));
	}
	if(abs(MoveValuey) >= ScrollSensitivity)
	{
		ScrollCount = MoveValuey / ScrollSensitivity;
		MoveValuey -= ScrollSensitivity * ScrollCount;
		PostMessage(hwTarget, WM_MOUSEWHEEL, MAKEWPARAM(0, 120 * ScrollCount), MAKELPARAM(CursorPosx, CursorPosy));
	}
}

LRESULT OnMauHook(HWND hwnd, WPARAM wParam, LPARAM lParam);

//クリックの送り直しの残り。フックと同じスレッドなので、Sleepで待たずにタイマーで続ける
struct CLICKREPLAY
{
	BOOL Pending;
	BOOL SendDown;	//押下をまだ送っていない
	int Button;
	UINT Down, Up, XButton;
	POINT Pos;	//押下を送る位置
	POINT Offset;	//押下を送った後に、カーソルを戻す量
	BOOL ToggleShift;	//解放を送る間だけ、Shiftの状態を逆にする
} Replay = {};

void ScheduleReplay(HWND hwnd, UINT Wait)
{
	Replay.Pending = TRUE;
	SetReplayFlag(TRUE);
	SetTimer(hwnd, ID_REPLAYTIMER, Wait, NULL);
}

//ボタンの操作を送る。Posを指定すると、先にカーソルを移す。まとめて送るので、間に次の操作が入らない
//SetCursorPosは使わない。処理の途中だったマウスの移動が後から反映され、移した位置が取り消されることがある
void SendReplayInput(const POINT *Pos, BOOL Down, BOOL Up)
{
	INPUT Input[6] = {};
	UINT Count = 0;
	BOOL ShiftDown = FALSE;

	if(Pos)
	{
		int Left = GetSystemMetrics(SM_XVIRTUALSCREEN), Top = GetSystemMetrics(SM_YVIRTUALSCREEN);
		int Width = GetSystemMetrics(SM_CXVIRTUALSCREEN), Height = GetSystemMetrics(SM_CYVIRTUALSCREEN);

		//画面全体を65536とした値で指定する。切り上げると、元のピクセルに戻る
		Input[Count].mi.dx = (LONG)(((LONGLONG)max(0, min(Pos->x - Left, Width - 1)) * 65536 + Width - 1) / Width);
		Input[Count].mi.dy = (LONG)(((LONGLONG)max(0, min(Pos->y - Top, Height - 1)) * 65536 + Height - 1) / Height);
		Input[Count].mi.dwFlags = MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;
		Count++;
	}
	if(Down)
	{
		Input[Count].mi.dwFlags = Replay.Down;
		Input[Count++].mi.mouseData = Replay.XButton;
	}
	//押下より先にShiftを変えると、項目の選び方に影響するおそれがある
	if(Up && Replay.ToggleShift)
	{
		//手で押しているShiftは、離したことにする。押し直すと、同時に手を離したとき、押されたまま残る
		if(GetAsyncKeyState(VK_LSHIFT) < 0)
			Input[Count++] = MakeKeyInput(VK_LSHIFT, KEYEVENTF_KEYUP);
		if(GetAsyncKeyState(VK_RSHIFT) < 0)
			Input[Count++] = MakeKeyInput(VK_RSHIFT, KEYEVENTF_KEYUP);
		if(GetAsyncKeyState(VK_SHIFT) >= 0)
		{
			Input[Count++] = MakeKeyInput(VK_LSHIFT, 0);
			ShiftDown = TRUE;
		}
	}
	if(Up)
	{
		Input[Count].mi.dwFlags = Replay.Up;
		Input[Count++].mi.mouseData = Replay.XButton;
	}
	if(ShiftDown)
		Input[Count++] = MakeKeyInput(VK_LSHIFT, KEYEVENTF_KEYUP);
	for(UINT i=0; i<Count; i++)
	{
		if(Input[i].type == INPUT_KEYBOARD)
			continue;
		Input[i].type = INPUT_MOUSE;
		Input[i].mi.dwExtraInfo = MAUSUJI_EXTRAINFO;
	}
	if(Count > 0)
		SendInputAsync(Input, Count);
}

//ClickがTRUEのときは解放も送る
void SendReplayDown(BOOL Click)
{
	POINT Pos;
	BOOL Moved;

	//待っている間に動いた分は、後で戻す
	GetCursorPos(&Pos);
	Moved = (Pos.x != Replay.Pos.x || Pos.y != Replay.Pos.y);
	if(Moved)
	{
		Replay.Offset.x += Pos.x - Replay.Pos.x;
		Replay.Offset.y += Pos.y - Replay.Pos.y;
	}
	SendReplayInput(Moved ? &Replay.Pos : NULL, TRUE, Click);
	Replay.SendDown = FALSE;
}

//残りをすべて送る
void FinishReplay(HWND hwnd)
{
	POINT Pos;
	BOOL Released, Moved;

	if(!Replay.Pending)
		return;
	Replay.Pending = FALSE;
	SetReplayFlag(FALSE);
	KillTimer(hwnd, ID_REPLAYTIMER);

	Released = CheckButtonUp(Replay.Button);
	if(Replay.SendDown)
	{
		//動かしていなければ、解放も同じ位置なので一組で送る
		BOOL Click = Released && Replay.Offset.x == 0 && Replay.Offset.y == 0;

		SendReplayDown(Click);
		if(Click)
			Released = FALSE;
	}
	Moved = (Replay.Offset.x != 0 || Replay.Offset.y != 0);
	if(Moved)
	{
		GetCursorPos(&Pos);
		Pos.x += Replay.Offset.x;
		Pos.y += Replay.Offset.y;
	}
	SendReplayInput(Moved ? &Pos : NULL, FALSE, Released);
}

//BeginReplayがTRUEを返したときに呼ぶ
void CloseReplay(HWND hwnd)
{
	if(HasDeferredButton())
		FinishReplay(hwnd);	//預かった操作より先に済ませる
	EndReplay();
}

void ReplayTimerProc(HWND hwnd)
{
	KillTimer(hwnd, ID_REPLAYTIMER);
	if(Replay.Pending && Replay.SendDown && !CheckButtonUp(Replay.Button))
	{
		SendReplayDown(FALSE);
		if(Replay.Offset.x != 0 || Replay.Offset.y != 0)
		{
			ScheduleReplay(hwnd, ClickWait);	//相手が押下を処理してから、カーソルを戻す
			return;
		}
	}
	FinishReplay(hwnd);
}

//呼び出す前に BeginReplay、状態の更新まで終えてから CloseReplay を呼ぶこと
//Posで押下を送り、Offsetだけカーソルを戻す。ボタンが離されていれば解放も送る
//DoubleClickがTRUEのときは、先に1回クリックし、間を空けてから行う
//ToggleShiftがTRUEのときは、最後の解放の間だけ、Shiftの状態を逆にする
void StartReplay(HWND hwnd, UINT DownButton, UINT UpButton, UINT XButton, POINT Pos, POINT Offset, BOOL DoubleClick, BOOL ToggleShift = FALSE)
{
	FinishReplay(hwnd);
	Replay.SendDown = TRUE;
	Replay.Button = Gesture.Button;
	Replay.Down = DownButton;
	Replay.Up = UpButton;
	Replay.XButton = XButton;
	Replay.Pos = Pos;
	Replay.Offset = Offset;
	Replay.ToggleShift = FALSE;
	Replay.Pending = TRUE;
	if(DoubleClick)
		SendReplayInput(&Pos, TRUE, TRUE);
	Replay.ToggleShift = ToggleShift;
	if(DoubleClick)
	{
		ScheduleReplay(hwnd, ClickWait * 2);
	}
	else
		ReplayTimerProc(hwnd);
}

void TimeOutProc(HWND hwnd, UINT id)
{
	BOOL GestureTimeOutFlag = FALSE;
	UINT DownButton, UpButton, XButton = 0x0000;
	POINT Offset;

	KillTimer(hwnd, ID_TIMEOUTTIMER);
	if(OnMauHook(hwnd, WM_GESTUREHOLD, 0))
	{
		TimeOutFlag = TRUE;
		return;
	}

	if(TimeOutFlag == FALSE)
		TimeOutFlag = TRUE;
	if(GestureTimeOutTimer == TRUE)
	{
		GestureTimeOutTimer = FALSE;
		GestureTimeOutFlag = TRUE;
	}
	KillTimer(hwnd, ID_TIMEOUTTIMER);
	if((Gesture.Level <= 0 && Gesture.Start == FALSE) ||
		(Gesture.Level <= MAX_GESTURE_LEVEL && GestureTimeOutFlag == TRUE))
	{
		GetGestureString(&Gesture.Modifier, &Gesture.Button, Gesture.Move, GestureString, 50);
		AddDiagnosis(Gesture.Level > 0 ? TEXT("途中で止まったので時間切れ。ふつうのボタン操作としてアプリへ送りました") :
			TEXT("時間内に動かなかったので時間切れ。ふつうのボタン操作としてアプリへ送りました"));
		CopyText(CommentString, TEXT("Time-out"));
		Gesture.Level = MAX_GESTURE_LEVEL + 2;
		SetButtonFlag(FALSE);
		SetHookFlag(FALSE);
		SetCursorNumber(0);
		switch(Gesture.Button)
		{
		case BUTTON_L:
			DownButton = MOUSEEVENTF_LEFTDOWN;
			UpButton = MOUSEEVENTF_LEFTUP;
			break;
		case BUTTON_M:
			DownButton = MOUSEEVENTF_MIDDLEDOWN;
			UpButton = MOUSEEVENTF_MIDDLEUP;
			break;
		case BUTTON_R:
			DownButton = MOUSEEVENTF_RIGHTDOWN;
			UpButton = MOUSEEVENTF_RIGHTUP;
			break;
		case BUTTON_X1:
			DownButton = MOUSEEVENTF_XDOWN;
			UpButton = MOUSEEVENTF_XUP;
			XButton = XBUTTON1;
			break;
		case BUTTON_X2:
			DownButton = MOUSEEVENTF_XDOWN;
			UpButton = MOUSEEVENTF_XUP;
			XButton = XBUTTON2;
			break;
		default:
			return;
		}
		//押下は始めた位置で送り、その後、今の位置に戻す。すぐに送るときは、SendReplayDownが今の位置との差を加える
		Offset.x = Offset.y = 0;
		if(Gesture.Button == Gesture.Move[0] && DoubleClickFlag == -1)
		{
			GetCursorPos(&Offset);
			Offset.x -= StartPos.x;
			Offset.y -= StartPos.y;
		}
		StartReplay(hwnd, DownButton, UpButton, XButton, StartPos, Offset, Gesture.Button == Gesture.Move[0] && DoubleClickFlag == -1);
		NaviRefresh(hwnd);
		if(Gesture.Start == TRUE)
			OnMauHook(hwnd, 0, 0);	//ここで終える。次の通知を待つと、先に解放が届いたときにアクションを実行してしまう
	}
}

void ApplyConfig(HWND hwnd)
{
	SetCursorHandle(GestureCursor, WaitCursor, CursorChange);
	SetWheelRedirectFlag(WheelRedirect);
	SetWheelActiveFlag(WheelActive);
	SetIgnoreScrollFlag(IgnoreScroll);
	SetPriorityClass(GetCurrentProcess(), Priority);
	if(ShowTaskTray)
		MyTaskTray(hwnd);
	else
		MyTaskTray(NULL);
	if(MouseGestureTrailDrawMode==1)
		SetMouseGestureTrailMode(0);
	else if(MouseGestureTrailDrawMode==2)
		SetMouseGestureTrailMode(1);
	else
		SetMouseGestureTrailModeAuto();

	if(hFont)
		DeleteObject(hFont);
	hFont = CreateNaviFont();
	if(NaviType != NaviTypeNone)
	{
		ShowMauSujiNavi(hwnd, TRUE);
	}
	CopyTextN(GestureString, NaviTitle, ARRAYSIZE(GestureString));
	NaviRefresh(hwnd);
	if(NaviType != NaviTypeNone)
	{
		ShowMauSujiNavi(hwnd, TRUE);
		SetTimer(hwnd, ID_NAVITIMER, NaviDeleteTime, NULL);
	}
}

void MouseGestureStringUpdate()
{
	GetGestureString(&Gesture.Modifier, &Gesture.Button, Gesture.Move, GestureString, 50);
}

void MouseGestureInit()
{
	int i;
	POINT apos;

	GetCursorPos(&apos);

	//Gestureを初期化
	GestureSerial++;
	Gesture.Level = 0;
	Gesture.Modifier = GetPressedModifier();
	for(i=0; i<MAX_GESTURE_LEVEL; i++)
		Gesture.Move[i] = 0;
	Gesture.Start = FALSE;
	//ジェスチャー文字列
	GetGestureString(&Gesture.Modifier, &Gesture.Button, NULL, GestureString, 50);
	//グローバル変数初期化
	StartPos = apos;
	RealPos = apos;
	DefPos = apos;
	LastPos = apos;
	//軌跡
	if(MouseGestureTrail)
	{
		GestureTrail.clear();
		MouseGestureTrailAddPos(apos);
	}
}

void MouseGestureTerm()
{
	if(MouseGestureTrail)
	{
		MouseGestureTrailEnd();
	}
}

void MouseGestureOnMouseMove()
{
	POINT apos;
	int PosDiffx, PosDiffy;

	GetCursorPos(&apos);

	PosDiffx = apos.x - LastPos.x;
	PosDiffy = apos.y - LastPos.y;

	int Threshold = ScaleForCursor(MoveQuantity < 5 ? MoveQuantity : 5);
	if((PosDiffx * PosDiffx) + (PosDiffy * PosDiffy) >= Threshold * Threshold)
	{
		if(Gesture.Level > 0 && Gesture.Move[Gesture.Level - 1] == GetGestureMove(PosDiffx, PosDiffy, Gesture.Level, Gesture.Move[0]))
		{
			DefPos = apos;
		}
		LastPos = apos;
		//軌跡
		if(MouseGestureTrail)
		{
			MouseGestureTrailAddPos(LastPos);
			DrawTrail();
		}
	}
}

void MouseGesture(int FoundTargetNumber)
{
	POINT apos;

	GetCursorPos(&apos);

	if(Gesture.Level < MAX_GESTURE_LEVEL)
	{
		int PosDiffx, PosDiffy;
		int FoundActionNumber;
		int StartThreshold = ScaleForCursor(GestureStartQuantity);
		int MoveThreshold = ScaleForCursor(MoveQuantity);

		PosDiffx = apos.x - DefPos.x;
		PosDiffy = apos.y - DefPos.y;

		if(Gesture.Start == FALSE && Gesture.Level == 0 &&
			((PosDiffx * PosDiffx) + (PosDiffy * PosDiffy) >= (StartThreshold * StartThreshold)))
		{
			Gesture.Start = TRUE;
			if(TimeOutType)
				GestureTimeOutTimer = TRUE;
			SetTarget();
			SetCursorNumber(2);
		}

		if(((PosDiffx * PosDiffx) + (PosDiffy * PosDiffy) >= (MoveThreshold * MoveThreshold)) &&
			Gesture.Button != Gesture.Move[0])
		{
			//ジェスチャーの方向を取得
			Gesture.Move[Gesture.Level] = GetGestureMove(PosDiffx, PosDiffy, Gesture.Level, Gesture.Move[0]);
			if(Gesture.Level == 0 || Gesture.Move[Gesture.Level] != Gesture.Move[Gesture.Level - 1])
			{
				//ジェスチャー文字列
				GetGestureString(&Gesture.Modifier, &Gesture.Button, Gesture.Move, GestureString, 50);
				//ジェスチャーを入力した
				Gesture.Level ++;
				//コメント文字列
				FoundActionNumber = SearchAction(FoundTargetNumber, 1);
				if(FoundActionNumber >= 0)
					CopyText( CommentString, Action[FoundActionNumber].Comment);
				else
					CopyText( CommentString, TEXT(""));
			}
			else
			{
				Gesture.Move[Gesture.Level] = 0;	//0に戻す
			}
		}
	}
}

//そのボタンやホイールから始まるアクションが、どれかのターゲットに登録されているか
BOOL IsStartButtonUsed(int Button)
{
	for(int i=0; i<(int)Action.size(); i++)
	{
		if(Action[i].Button == Button)
			return TRUE;
	}
	return FALSE;
}

//エクスプローラーのファイルやフォルダの一覧か、デスクトップか。タスクバーは含めない
static BOOL IsExplorerItemArea(HWND hWnd)
{
	TCHAR szClass[MAX_CLASSNAME];

	if(!GetClassName(GetAncestor(hWnd, GA_ROOT), szClass, MAX_CLASSNAME) ||
		(lstrcmp(szClass, TEXT("CabinetWClass")) && lstrcmp(szClass, TEXT("Progman")) && lstrcmp(szClass, TEXT("WorkerW"))))
		return FALSE;
	for(; hWnd; hWnd = GetAncestor(hWnd, GA_PARENT))
	{
		if(GetClassName(hWnd, szClass, MAX_CLASSNAME) &&
			(!lstrcmp(szClass, TEXT("SHELLDLL_DefView")) || !lstrcmp(szClass, TEXT("SysTreeView32"))))
			return TRUE;
	}
	return FALSE;
}

//「エクスプローラーの右クリックで旧メニューを開く」の対象か
static BOOL IsClassicMenuClick(HWND hWnd)
{
	//SM_SWAPBUTTONのときは、左ボタンが右クリックになる
	if(!ClassicMenu || Gesture.Button != (GetSystemMetrics(SM_SWAPBUTTON) ? BUTTON_L : BUTTON_R))
		return FALSE;
	//CtrlやAltと一緒にShiftを送ると、入力言語の切り替えなど、別の操作になる
	if(Gesture.Modifier & (MODIFIER_CONTROL|MODIFIER_ALT|MODIFIER_WIN))
		return FALSE;
	return IsExplorerItemArea(hWnd);
}

LRESULT OnMauHook(HWND hwnd, WPARAM wParam, LPARAM lParam)
{
	static BOOL ClassicMenuClick = FALSE;	//離したとき、旧メニューを開く
	static BOOL ClassicMenuOnly = FALSE;	//ジェスチャーの登録がなく、旧メニューのためだけに押下を止めた
	static int FoundTargetNumber, FoundActionNumber, LastClick = 0;
	static POINT FirstClickPos;
	int ScreenWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1;	//モニター構成は実行中に変わる
	int ScreenHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN) - 1;
	POINT CursorPos;
	int i, CursorPosition;
	UINT UpButtonMessage, DownButton, UpButton, XButton = 0x0000;
	int TempGestureLevel;

	if (PopupFlag == TRUE)
		return 0;

	TempGestureLevel = Gesture.Level;
	HookCheckFlag = TRUE;

	if(wParam == WM_GESTUREHOLD)
	{
		//ボタンを押したまま動かさずにタイムアウトした。登録がなければ0を返し、通常のタイムアウトとして扱う
		int Threshold = ScaleForCursor(GestureStartQuantity);
		BOOL Intercept = (FoundTargetNumber >= 0 && FoundTargetNumber < (int)Target.size()) ? Target[FoundTargetNumber].HookType : Default.HookType;

		if(Gesture.Button < BUTTON_L || Gesture.Button > BUTTON_X2 || CheckButtonUp(Gesture.Button) ||
			Gesture.Level != 0 || Gesture.Move[0] != 0 || (Intercept && Gesture.Start == TRUE))
			return 0;
		GetCursorPos(&CursorPos);
		CursorPos.x -= StartPos.x;
		CursorPos.y -= StartPos.y;
		if(CursorPos.x * CursorPos.x + CursorPos.y * CursorPos.y >= Threshold * Threshold)
			return 0;

		Gesture.Move[0] = MOVE_HOLD;
		if(ClassicMenuOnly || SearchAction(FoundTargetNumber, 1) < 0)	//コマンドが空の登録は、登録なしとして扱う
		{
			Gesture.Move[0] = 0;
			return 0;
		}
		DoubleClickProc(hwnd, ID_DBLCLKTIMER);	//次のクリックをダブルクリックとして数えない
		SetCursorNumber(0);
		SetTarget();
		MouseGestureStringUpdate();
		Gesture.Start = TRUE;
		Gesture.Level = MAX_GESTURE_LEVEL + 1;
	}

	switch(Gesture.Button)
	{
	case CORNER_TOP_A:
	case CORNER_TOP_B:
	case CORNER_TOP_C:
	case CORNER_BOTTOM_A:
	case CORNER_BOTTOM_B:
	case CORNER_BOTTOM_C:
	case CORNER_LEFT_A:
	case CORNER_LEFT_B:
	case CORNER_LEFT_C:
	case CORNER_RIGHT_A:
	case CORNER_RIGHT_B:
	case CORNER_RIGHT_C:
	case CORNER_TOPLEFT:
	case CORNER_TOPRIGHT:
	case CORNER_BOTTOMLEFT:
	case CORNER_BOTTOMRIGHT:
	case 0: //何もボタンが有効でないときにボタンが押された場合の処理
		//使わないホイールと中ボタンは、状態を変えずにすぐ返す
		//トラックポイントのスクロールは、中ボタンを押したまま細かいホイールを高頻度で送ってくる
		if(FinishActionNumber < 0)
		{
			if((wParam == WM_MOUSEWHEEL_UP && !IsStartButtonUsed(WHEEL_UP)) ||
				(wParam == WM_MOUSEWHEEL_DOWN && !IsStartButtonUsed(WHEEL_DOWN)) ||
				(wParam == WM_MOUSEWHEEL_LEFT && !IsStartButtonUsed(WHEEL_LEFT)) ||
				(wParam == WM_MOUSEWHEEL_RIGHT && !IsStartButtonUsed(WHEEL_RIGHT)) ||
				(wParam == WM_MBUTTONDOWN && !IsStartButtonUsed(BUTTON_M)))
				return 0;
		}
		GetCursorPos(&CursorPos);
		switch(wParam)
		{
		case WM_LBUTTONDOWN:
		case WM_NCLBUTTONDOWN:
		case WM_MBUTTONDOWN:
		case WM_NCMBUTTONDOWN:
		case WM_RBUTTONDOWN:
		case WM_NCRBUTTONDOWN:
		case WM_XBUTTON1DOWN:
		case WM_XBUTTON2DOWN:
			switch(wParam)
			{
			case WM_LBUTTONDOWN:
			case WM_NCLBUTTONDOWN:
				if(!(GetSystemMetrics(SM_SWAPBUTTON)))
					Gesture.Button = BUTTON_L;
				else
					Gesture.Button = BUTTON_R;
				break;
			case WM_MBUTTONDOWN:
			case WM_NCMBUTTONDOWN:
				Gesture.Button = BUTTON_M;
				break;
			case WM_RBUTTONDOWN:
			case WM_NCRBUTTONDOWN:
				if(!(GetSystemMetrics(SM_SWAPBUTTON)))
					Gesture.Button = BUTTON_R;
				else
					Gesture.Button = BUTTON_L;
				break;
			case WM_XBUTTON1DOWN:
				Gesture.Button = BUTTON_X1;
				break;
			case WM_XBUTTON2DOWN:
				Gesture.Button = BUTTON_X2;
				break;
			}

			MouseGestureInit();

			if(DoubleClickFlag == Gesture.Button &&
				abs(FirstClickPos.x - CursorPos.x) <= GetSystemMetrics(SM_CXDOUBLECLK) &&
				abs(FirstClickPos.y - CursorPos.y) <= GetSystemMetrics(SM_CYDOUBLECLK))
			{
				//ダブルクリック
				if(LastClick == Gesture.Button)
					DoubleClickFlag = 0;
				else
					DoubleClickFlag = -1;

				Gesture.Move[0] = Gesture.Button;	//ダブルクリック
				MouseGestureStringUpdate();
			}
			else
			{
				//ダブルクリック判定用タイマー
				DoubleClickFlag = Gesture.Button;
				FirstClickPos = CursorPos;
				SetTimer(hwnd, ID_DBLCLKTIMER, GetDoubleClickTime(), NULL);
			}
			break;
		case WM_LBUTTONDBLCLK:
		case WM_NCLBUTTONDBLCLK:
		case WM_MBUTTONDBLCLK:
		case WM_NCMBUTTONDBLCLK:
		case WM_RBUTTONDBLCLK:
		case WM_NCRBUTTONDBLCLK:
		case WM_XBUTTON1DBLCLK:
		case WM_XBUTTON2DBLCLK:
			switch(wParam)
			{
			case WM_LBUTTONDBLCLK:
			case WM_NCLBUTTONDBLCLK:
				if(!(GetSystemMetrics(SM_SWAPBUTTON)))
					Gesture.Button = BUTTON_L;
				else
					Gesture.Button = BUTTON_R;
				break;
			case WM_MBUTTONDBLCLK:
			case WM_NCMBUTTONDBLCLK:
				Gesture.Button = BUTTON_M;
				break;
			case WM_RBUTTONDBLCLK:
			case WM_NCRBUTTONDBLCLK:
				if(!(GetSystemMetrics(SM_SWAPBUTTON)))
					Gesture.Button = BUTTON_R;
				else
					Gesture.Button = BUTTON_L;
				break;
			case WM_XBUTTON1DBLCLK:
				Gesture.Button = BUTTON_X1;
				break;
			case WM_XBUTTON2DBLCLK:
				Gesture.Button = BUTTON_X2;
				break;
			}

			MouseGestureInit();

			if(DoubleClickFlag == Gesture.Button)
			{
				//ダブルクリック判定用タイマーを停止
				KillTimer(hwnd, ID_DBLCLKTIMER);
				DoubleClickFlag = -1;
			}

			Gesture.Move[0] = Gesture.Button;	//ダブルクリック
			MouseGestureStringUpdate();
			break;
		case WM_MOUSEWHEEL_UP:
		case WM_MOUSEWHEEL_DOWN:
		case WM_MOUSEWHEEL_LEFT:
		case WM_MOUSEWHEEL_RIGHT:
			if(wParam == WM_MOUSEWHEEL_UP)
				Gesture.Button = WHEEL_UP;
			else if(wParam == WM_MOUSEWHEEL_DOWN)
				Gesture.Button = WHEEL_DOWN;
			else if(wParam == WM_MOUSEWHEEL_LEFT)
				Gesture.Button = WHEEL_LEFT;
			else if(wParam == WM_MOUSEWHEEL_RIGHT)
				Gesture.Button = WHEEL_RIGHT;

			MouseGestureInit();

			if(Gesture.Button != 0)
				KillTimer(hwnd, ID_TIMER);
			CopyText(CommentString, TEXT(""));

			FoundTargetNumber = SearchTarget((HWND)lParam, FALSE);
			FoundActionNumber = SearchAction(FoundTargetNumber, 0);
			if(FoundActionNumber >= 0)
			{
				if((FoundTargetNumber < (int)Target.size() && Target[FoundTargetNumber].HookType) ||
					(FoundTargetNumber == (int)Target.size() && Default.HookType))
				{
					SetButtonFlag(TRUE);
					MaskMenuModifier(hwnd);
				}
			}
			else if(FinishActionNumber < 0)
			{
				//このターゲットではホイールを使わない
				Gesture.Button = 0;
				Gesture.Level = -2;
				return 0;
			}
			PostMessage(hwnd, MAUHOOK_MSG, 0, 0);
			return TRUE;
		default:
			//くるくるスクロール
			if(KuruKuruFlag && !IgnoreScroll)
				KuruKuruScroll(hwnd, CursorPos.x, CursorPos.y);
			//コーナーマウスを判定
			//主モニターの左や上にモニターがあると、仮想画面の原点は負になる
			CursorPos.x -= GetSystemMetrics(SM_XVIRTUALSCREEN);
			CursorPos.y -= GetSystemMetrics(SM_YVIRTUALSCREEN);
			if(CursorPos.x == 0 || CursorPos.x == ScreenWidth || CursorPos.y == 0 || CursorPos.y == ScreenHeight)
			{
				if(CursorPos.x <= CornerPosX && CursorPos.y <= CornerPosY)
				{
					CursorPosition = CORNER_TOPLEFT;
				}
				else if(CursorPos.x <= CornerPosX && CursorPos.y >= ScreenHeight - CornerPosY)
				{
					CursorPosition = CORNER_BOTTOMLEFT;
				}
				else if(CursorPos.x >= ScreenWidth - CornerPosX && CursorPos.y <= CornerPosY)
				{
					CursorPosition = CORNER_TOPRIGHT;
				}
				else if(CursorPos.x >= ScreenWidth - CornerPosX && CursorPos.y >= ScreenHeight - CornerPosY)
				{
					CursorPosition = CORNER_BOTTOMRIGHT;
				}
				else if(CursorPos.y <= 0)
				{
					if(CursorPos.x <= (ScreenWidth - (CornerPosX * 2)) / 3 + CornerPosX)
						CursorPosition = CORNER_TOP_A;
					else if(CursorPos.x >= ScreenWidth - ((ScreenWidth - (CornerPosX * 2)) / 3 + CornerPosX))
						CursorPosition = CORNER_TOP_C;
					else
						CursorPosition = CORNER_TOP_B;
				}
				else if(CursorPos.y >= ScreenHeight)
				{
					if(CursorPos.x <= (ScreenWidth - (CornerPosX * 2)) / 3 + CornerPosX)
						CursorPosition = CORNER_BOTTOM_A;
					else if(CursorPos.x >= ScreenWidth - ((ScreenWidth - (CornerPosX * 2)) / 3 + CornerPosX))
						CursorPosition = CORNER_BOTTOM_C;
					else
						CursorPosition = CORNER_BOTTOM_B;
				}
				else if(CursorPos.x <= 0)
				{
					if(CursorPos.y <= (ScreenHeight - (CornerPosY * 2)) / 3 + CornerPosY)
						CursorPosition = CORNER_LEFT_A;
					else if(CursorPos.y >= ScreenHeight - ((ScreenHeight - (CornerPosY * 2)) / 3 + CornerPosY))
						CursorPosition = CORNER_LEFT_C;
					else
						CursorPosition = CORNER_LEFT_B;
				}
				else if(CursorPos.x >= ScreenWidth)
				{
					if(CursorPos.y <= (ScreenHeight - (CornerPosY * 2)) / 3 + CornerPosY)
						CursorPosition = CORNER_RIGHT_A;
					else if(CursorPos.y >= ScreenHeight - ((ScreenHeight - (CornerPosY * 2)) / 3 + CornerPosY))
						CursorPosition = CORNER_RIGHT_C;
					else
						CursorPosition = CORNER_RIGHT_B;
				}
				else
				{
					CursorPosition = 0;	//?
				}
			}
			else
			{
				CursorPosition = 0;	//マウスカーソルが画面端にない
			}

			if((Gesture.Level > -2 && Gesture.Button != CursorPosition) ||
				(Gesture.Level == -2 && CursorPosition == 0))
			{
				Gesture.Button = CursorPosition;
				Gesture.Level = -1;
				if(Gesture.Button == 0)
				{
					if(FinishActionNumber > -1)
					{
						Gesture.Level = MAX_GESTURE_LEVEL + 1;
						Gesture.Start = FALSE;
						Gesture.Button = CORNER_FINISH;
					}
					else
					{
						KillTimer(hwnd, ID_TIMER);
						SetCursorNumber(0);
						if(NaviDrawFlag == TRUE && NaviDeleteTime > 0 && FoundTargetNumber >= 0)
						{
							if(NaviType == NaviTypeNone)
							{
							}
							else
							{
								NaviDrawFlag = FALSE;
								SetTimer(hwnd, ID_NAVITIMER, NaviDeleteTime, NULL);
							}
						}
					}
				}
				else
				{
					CopyText(CommentString, TEXT(""));

					FoundTargetNumber = SearchTarget(GetForegroundWindow(), TRUE);
					MouseGestureInit();
					FoundActionNumber = SearchAction(FoundTargetNumber, 0);
					if(FoundActionNumber >= 0)
					{
						//コーナーマウス用タイマー
						CopyText(CommentString, Action[FoundActionNumber].Comment);
						NaviRefresh(hwnd);
						SetCursorNumber(1);
						SetTimer(hwnd, ID_TIMER, CornerTime, NULL);
					}
					else
					{
						KillTimer(hwnd, ID_TIMER);
						Gesture.Level = -1;
						if(NaviDrawFlag == TRUE && NaviDeleteTime > 0 && FoundTargetNumber >= 0)
						{
							if(NaviType == NaviTypeNone)
							{
							}
							else
							{
								NaviDrawFlag = FALSE;
								SetTimer(hwnd, ID_NAVITIMER, NaviDeleteTime, NULL);
							}
						}
					}
				}
			}
			else
			{
				if(Gesture.Level == MAX_GESTURE_LEVEL)
				{
					Gesture.Level = MAX_GESTURE_LEVEL + 1;
					Gesture.Start = TRUE;
					SetCursorNumber(0);
				}
			}
			break;
		}

		if(Gesture.Button == BUTTON_L || Gesture.Button == BUTTON_M || Gesture.Button == BUTTON_R ||
			Gesture.Button == BUTTON_X1 || Gesture.Button == BUTTON_X2)
		{
			if(Gesture.Button != 0)
				KillTimer(hwnd, ID_TIMER);

			CopyText(CommentString, TEXT(""));
			LastClick = 0;
			TimeOutFlag = TRUE;

			FoundTargetNumber = SearchTarget((HWND)lParam, FALSE);
			FoundActionNumber = SearchAction(FoundTargetNumber, 0);
			ClassicMenuClick = FoundTargetNumber >= 0 && IsClassicMenuClick((HWND)lParam);
			ClassicMenuOnly = ClassicMenuClick && FoundActionNumber < 0;
			//右クリックのアクションとメニューの両方を使う設定なら、メニューがなくならないように、押下を止めない
			if(ClassicMenuClick && !ClassicMenuOnly && SearchAction(FoundTargetNumber, 1) >= 0 &&
				!(FoundTargetNumber < (int)Target.size() ? Target[FoundTargetNumber].HookType : Default.HookType))
				ClassicMenuClick = FALSE;
			if(FoundActionNumber >= 0 || ClassicMenuClick)
			{
				int Number;

				Number = SearchAction(FoundTargetNumber, 1);
				if(Number >= 0)
					CopyText(CommentString, Action[Number].Comment);

				if(!ClassicMenuClick &&
					((FoundTargetNumber < (int)Target.size() && !Target[FoundTargetNumber].HookType) ||
					(FoundTargetNumber == (int)Target.size() && !Default.HookType)))
				{
					Gesture.Start = TRUE;
					SetTimer(hwnd, ID_TIMEOUTTIMER, GestureTimeOut, NULL);	//ホールドの判定用
				}
				else
				{
					SetButtonFlag(TRUE);
					MaskMenuModifier(hwnd);
					if(!ClassicMenuOnly)
						SetCursorNumber(1);
					TimeOutFlag = FALSE;
					SetTimer(hwnd, ID_TIMEOUTTIMER, GestureTimeOut, NULL);
				}

				if(!ClassicMenuOnly && SearchAction(FoundTargetNumber, 2) == -1)
				{
					ClickOnlyFlag = TRUE;
					KillTimer(hwnd, ID_TIMEOUTTIMER);
					SetCursorNumber(2);
					TimeOutFlag = TRUE;
					Gesture.Start = TRUE;
					Gesture.Level = MAX_GESTURE_LEVEL + 1;
					SetTarget();
					NaviRefresh(hwnd);
				}
				else if(SearchAction(FoundTargetNumber, 1) >= 0)
				{
					NaviRefresh(hwnd);
				}
			}
			else
			{
				DiagnoseStart(FoundTargetNumber, (HWND)lParam);
				if(FoundTargetNumber < 0)
					CopyTextN(GestureString, NaviTitle, ARRAYSIZE(GestureString));
			}
			SetTimer(hwnd, ID_TIMER, CheckInterval, NULL);
			return TRUE;
		}
		break;
	case BUTTON_L:
		UpButtonMessage = WM_LBUTTONUP;
		DownButton = MOUSEEVENTF_LEFTDOWN;
		UpButton = MOUSEEVENTF_LEFTUP;
		break;
	case BUTTON_M:
		UpButtonMessage = WM_MBUTTONUP;
		DownButton = MOUSEEVENTF_MIDDLEDOWN;
		UpButton = MOUSEEVENTF_MIDDLEUP;
		break;
	case BUTTON_R:
		UpButtonMessage = WM_RBUTTONUP;
		DownButton = MOUSEEVENTF_RIGHTDOWN;
		UpButton = MOUSEEVENTF_RIGHTUP;
		break;
	case BUTTON_X1:
		UpButtonMessage = WM_XBUTTON1UP;
		DownButton = MOUSEEVENTF_XDOWN;
		UpButton = MOUSEEVENTF_XUP;
		XButton = XBUTTON1;
		break;
	case BUTTON_X2:
		UpButtonMessage = WM_XBUTTON2UP;
		DownButton = MOUSEEVENTF_XDOWN;
		UpButton = MOUSEEVENTF_XUP;
		XButton = XBUTTON2;
		break;
	case WHEEL_UP:
	case WHEEL_DOWN:
	case WHEEL_LEFT:
	case WHEEL_RIGHT:
		Gesture.Start = TRUE;
		if(FoundActionNumber >= 0)
			Gesture.Level = MAX_GESTURE_LEVEL + 1;
		else
			Gesture.Level = MAX_GESTURE_LEVEL + 2;
		break;
	}

	switch(Gesture.Button)
	{
	case BUTTON_L:
	case BUTTON_M:
	case BUTTON_R:
	case BUTTON_X1:
	case BUTTON_X2:
		if(wParam == UpButtonMessage)
		{
			KillTimer(hwnd, ID_TIMER);
			KillTimer(hwnd, ID_TIMEOUTTIMER);

			SetCursorNumber(0);

			if(Gesture.Move[0] == Gesture.Button || Gesture.Move[0] == 0)
			{
				if(TimeOutFlag == FALSE && Gesture.Start == FALSE)
				{
					if(ClassicMenuOnly || SearchAction(FoundTargetNumber, 1) < 0)
					{
						DiagnoseMissing(FoundTargetNumber, FALSE);
						SetHookFlag(FALSE);
						//1回目を送っていないダブルクリックは、2回分を送る
						POINT NoOffset = {0, 0};
						GetCursorPos(&CursorPos);
						StartReplay(hwnd, DownButton, UpButton, XButton, CursorPos, NoOffset,
							Gesture.Move[0] == Gesture.Button && DoubleClickFlag == -1, ClassicMenuClick);
						LastClick = Gesture.Button;
					}
					else
					{
						SetTarget();
						Gesture.Start = TRUE;
					}
				}

				if(ClickOnlyFlag == TRUE)
					Gesture.Level = MAX_GESTURE_LEVEL + 2;
				else
					Gesture.Level = MAX_GESTURE_LEVEL + 1;
			}
			else if(Gesture.Move[0] == BUTTON_L || Gesture.Move[0] == BUTTON_M || Gesture.Move[0] == BUTTON_R ||
				Gesture.Move[0] == BUTTON_X1 || Gesture.Move[0] == BUTTON_X2 ||
				Gesture.Move[0] == WHEEL_UP || Gesture.Move[0] == WHEEL_DOWN || Gesture.Move[0] == WHEEL_LEFT || Gesture.Move[0] == WHEEL_RIGHT)
			{
				Gesture.Level = MAX_GESTURE_LEVEL + 2;
				Gesture.Move[0] = 0;
			}
			else
			{
				Gesture.Level = MAX_GESTURE_LEVEL + 1;
			}
		}
		break;
	}

	if((TimeOutFlag == FALSE || Gesture.Start == TRUE) && Gesture.Level <= MAX_GESTURE_LEVEL)
	{
		if(Gesture.Button == BUTTON_L || Gesture.Button == BUTTON_M || Gesture.Button == BUTTON_R ||
			Gesture.Button == BUTTON_X1 || Gesture.Button == BUTTON_X2)
		{
			if(ClassicMenuOnly)
			{
				//動かすか、ほかの操作をしたら、待たずにふつうの右ドラッグとして送る。フックの中では送れないので、後で行う
				GetCursorPos(&CursorPos);
				if(wParam != 0 || abs(CursorPos.x - StartPos.x) >= GetSystemMetrics(SM_CXDRAG) || abs(CursorPos.y - StartPos.y) >= GetSystemMetrics(SM_CYDRAG))
					PostMessage(hwnd, SENDDRAG_MSG, 0, GestureSerial);
				return 0;
			}

			switch(wParam)
			{
			case WM_MOUSEWHEEL:
				if(lParam > 0)
					Gesture.Move[0] = WHEEL_UP;
				else if(lParam < 0)
					Gesture.Move[0] = WHEEL_DOWN;
				break;
			case WM_MOUSEHWHEEL:
				if(lParam < 0)
					Gesture.Move[0] = WHEEL_LEFT;
				else if(lParam > 0)
					Gesture.Move[0] = WHEEL_RIGHT;
				break;
			case WM_LBUTTONDOWN:
			case WM_NCLBUTTONDOWN:
				if((!(GetSystemMetrics(SM_SWAPBUTTON)) && Gesture.Button == BUTTON_L) ||
					(GetSystemMetrics(SM_SWAPBUTTON) && Gesture.Button == BUTTON_R))
					break;
				if(!(GetSystemMetrics(SM_SWAPBUTTON)))
					Gesture.Move[0] = BUTTON_L;
				else
					Gesture.Move[0] = BUTTON_R;
				break;
			case WM_MBUTTONDOWN:
			case WM_NCMBUTTONDOWN:
				if(Gesture.Button == BUTTON_M)
					break;
				Gesture.Move[0] = BUTTON_M;
				break;
			case WM_RBUTTONDOWN:
			case WM_NCRBUTTONDOWN:
				if((!(GetSystemMetrics(SM_SWAPBUTTON)) && Gesture.Button == BUTTON_R) ||
					(GetSystemMetrics(SM_SWAPBUTTON) && Gesture.Button == BUTTON_L))
					break;
				if(!(GetSystemMetrics(SM_SWAPBUTTON)))
					Gesture.Move[0] = BUTTON_R;
				else
					Gesture.Move[0] = BUTTON_L;
				break;
			case WM_XBUTTON1DOWN:
				if(Gesture.Button == BUTTON_X1)
					break;
				Gesture.Move[0] = BUTTON_X1;
				break;
			case WM_XBUTTON2DOWN:
				if(Gesture.Button == BUTTON_X2)
					break;
				Gesture.Move[0] = BUTTON_X2;
				break;
			}

			switch(wParam)
			{
			case WM_MOUSEWHEEL:
			case WM_MOUSEHWHEEL:
			case WM_LBUTTONDOWN:
			case WM_NCLBUTTONDOWN:
			case WM_MBUTTONDOWN:
			case WM_NCMBUTTONDOWN:
			case WM_RBUTTONDOWN:
			case WM_NCRBUTTONDOWN:
			case WM_XBUTTON1DOWN:
			case WM_XBUTTON2DOWN:
				//ロッカージェスチャー（Gesture.Buttonを押しながらGesture.Move[0]を押した）
				if(Gesture.Move[0] == 0)
					break;
				if(TimeOutFlag == FALSE)
				{
					SetCursorNumber(2);
					TimeOutFlag = TRUE;
					SetTarget();
				}
				Gesture.Start = TRUE;
				for(i=1; i<MAX_GESTURE_LEVEL; i++)
					Gesture.Move[i] = 0;
				Gesture.Level = MAX_GESTURE_LEVEL + 1;
				MouseGestureStringUpdate();
				break;
			default:
				MouseGestureOnMouseMove();
				if(Gesture.Level < MAX_GESTURE_LEVEL)
					MouseGesture(FoundTargetNumber);
				if(TimeOutType)
				{
					GetCursorPos(&CursorPos);
					if(GestureTimeOutTimer == TRUE && (RealPos.x != CursorPos.x || RealPos.y != CursorPos.y))
					{
						SetTimer(hwnd, ID_TIMEOUTTIMER, GestureTimeOut, NULL);
						RealPos = CursorPos;
					}
				}
				break;
			}
		}
	}

	if((Gesture.Level > MAX_GESTURE_LEVEL && Gesture.Start == TRUE) ||
		(Gesture.Level == MAX_GESTURE_LEVEL + 1 && Gesture.Start == FALSE))
	{
		GestureTimeOutTimer = FALSE;
		KillTimer(hwnd, ID_TIMER);
		MouseGestureTerm();

		if(Gesture.Level == MAX_GESTURE_LEVEL + 1 && Gesture.Start == TRUE)
		{
			FoundActionNumber = SearchAction(FoundTargetNumber, 1);
			if(FoundActionNumber >= 0)
			{
				//登録されているアクションが実行された
				CopyText(CommentString, Action[FoundActionNumber].Comment);
				NaviRefresh(hwnd);
				DiagnoseAction(FoundTargetNumber, FoundActionNumber);
				GetCursorPos(&FinishPos);
				MaskMenuModifier(hwnd);
				ImplementCommand(hwnd, FoundActionNumber, FALSE);	//コマンドを実行
			}
			else
			{
				//登録されていないアクションが実行された
				DiagnoseMissing(FoundTargetNumber, FALSE);
				CopyText(CommentString, TEXT("no entry"));
				NaviRefresh(hwnd);
			}
		}

		if(Gesture.Button == Gesture.Move[0])	//ダブルクリック
			Gesture.Move[0] = 0;

		switch(Gesture.Move[0])
		{
		case BUTTON_L:
		case BUTTON_M:
		case BUTTON_R:
		case BUTTON_X1:
		case BUTTON_X2:
		case WHEEL_UP:
		case WHEEL_DOWN:
		case WHEEL_LEFT:
		case WHEEL_RIGHT:
			//ロッカージェスチャー（R Lなど）
			Gesture.Level = MAX_GESTURE_LEVEL;
			SetTimer(hwnd, ID_TIMER, CheckInterval, NULL);
			break;
		default:
			if(Gesture.Level == MAX_GESTURE_LEVEL + 1 && ClickOnlyFlag == TRUE)
			{
				Gesture.Level = MAX_GESTURE_LEVEL;
				SetTimer(hwnd, ID_TIMER, CheckInterval, NULL);
				break;
			}

			if(FinishActionNumber > -1 &&
				(Gesture.Button == BUTTON_L || Gesture.Button == BUTTON_M || Gesture.Button == BUTTON_R ||
				Gesture.Button == BUTTON_X1 || Gesture.Button == BUTTON_X2 ||
				Gesture.Button == WHEEL_UP || Gesture.Button == WHEEL_DOWN ||
				Gesture.Button == WHEEL_LEFT || Gesture.Button == WHEEL_RIGHT || Gesture.Button == CORNER_FINISH))
			{
				GetCursorPos(&FinishPos);
				ImplementCommand(hwnd, FinishActionNumber, TRUE);	//コマンドを実行
			}

			ResetButtonFlag();
			Gesture.Button = 0;
			Gesture.Level = -2;
			ClickOnlyFlag = FALSE;

			if(NaviDrawFlag == TRUE && NaviDeleteTime > 0 && FoundTargetNumber >= 0)
			{
				if(NaviType == NaviTypeNone)
				{
				}
				else
				{
					NaviDrawFlag = FALSE;
					SetTimer(hwnd, ID_NAVITIMER, NaviDeleteTime, NULL);
				}
			}
			break;
		}
		return TRUE;
	}

	if(Gesture.Button > 0 && TempGestureLevel != Gesture.Level && Gesture.Start == TRUE)
		NaviRefresh(hwnd);

	return 0;
}

void OnTimer(HWND hwnd, UINT id)
{
	BOOL Begin;

	switch(id)
	{
	case ID_TIMER:
		switch(Gesture.Button)
		{
		case BUTTON_L:
			if(CheckButtonUp(Gesture.Button))
				PostMessage(hwnd, MAUHOOK_MSG, WM_LBUTTONUP, 0);
			else
				PostMessage(hwnd, MAUHOOK_MSG, 0, 0);
			break;
		case BUTTON_M:
			if(CheckButtonUp(Gesture.Button))
				PostMessage(hwnd, MAUHOOK_MSG, WM_MBUTTONUP, 0);
			else
				PostMessage(hwnd, MAUHOOK_MSG, 0, 0);
			break;
		case BUTTON_R:
			if(CheckButtonUp(Gesture.Button))
				PostMessage(hwnd, MAUHOOK_MSG, WM_RBUTTONUP, 0);
			else
				PostMessage(hwnd, MAUHOOK_MSG, 0, 0);
			break;
		case BUTTON_X1:
			if(CheckButtonUp(Gesture.Button))
				PostMessage(hwnd, MAUHOOK_MSG, WM_XBUTTON1UP, 0);
			else
				PostMessage(hwnd, MAUHOOK_MSG, 0, 0);
			break;
		case BUTTON_X2:
			if(CheckButtonUp(Gesture.Button))
				PostMessage(hwnd, MAUHOOK_MSG, WM_XBUTTON2UP, 0);
			else
				PostMessage(hwnd, MAUHOOK_MSG, 0, 0);
			break;
		case CORNER_TOP_A:
		case CORNER_TOP_B:
		case CORNER_TOP_C:
		case CORNER_BOTTOM_A:
		case CORNER_BOTTOM_B:
		case CORNER_BOTTOM_C:
		case CORNER_LEFT_A:
		case CORNER_LEFT_B:
		case CORNER_LEFT_C:
		case CORNER_RIGHT_A:
		case CORNER_RIGHT_B:
		case CORNER_RIGHT_C:
		case CORNER_TOPLEFT:
		case CORNER_TOPRIGHT:
		case CORNER_BOTTOMLEFT:
		case CORNER_BOTTOMRIGHT:
			//コーナーマウスのコマンドを実行する
			Gesture.Level = MAX_GESTURE_LEVEL;
			PostMessage(hwnd, MAUHOOK_MSG, 0, 0);
			break;
		}
		break;
	case ID_TRAYTIMER:
		KillTimer(hwnd, ID_TRAYTIMER);
		if(ShowTaskTray)
			MyTaskTray(hwnd);
		break;
	case ID_NAVITIMER:
		NaviDeleteProc(hwnd, id);
		break;
	case ID_TIMEOUTTIMER:
		Begin = BeginReplay();
		TimeOutProc(hwnd, id);
		if(Begin)
			CloseReplay(hwnd);
		break;
	case ID_REPLAYTIMER:
		Begin = BeginReplay();
		ReplayTimerProc(hwnd);
		if(Begin)
			CloseReplay(hwnd);
		break;
	case ID_DBLCLKTIMER:
		DoubleClickProc(hwnd, id);
		break;
	case ID_KURUKURUTIMER:
		KuruKuruTimerProc(hwnd, id);
		break;
	case ID_MODIFIERTIMER:
		ModifierTimerProc(hwnd, id);
		break;
	case ID_HOOKCHECKTIMER:
		HookCheckProc(hwnd, id);
		break;
	}
}

static BOOL bSaveFailed = FALSE;	//終了するときに設定を保存できなかった

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static UINT WM_TASKBARCREATED = RegisterWindowMessage(TEXT("TaskbarCreated"));
	static UINT WM_SHOWDIALOG = RegisterWindowMessage(SHOWDIALOG_MSGNAME);
	static BOOL IniEditFlag = FALSE;
	static CONFIG configTemp;
	BOOL bSaved;
	int RedirectTarget;
	BOOL bStopped;
	CONFIG config;

	switch( msg )
	{
	case WM_CREATE:
		hMainWindow = hwnd;
		AllowLowerIntegrityMessages(hwnd);
		hwndNavi = CreateWindowEx(
			WS_EX_TOPMOST|WS_EX_TOOLWINDOW,
			TEXT("OpenMauSujiRNavi"),
			NULL,
			WS_POPUP,
			0, 0, 0, 0,
			NULL, NULL, hInstance, hwnd);

		LoadConfig(&config);
		_SetConfig(&config);
		SetWindowPos(hwndNavi, NULL, MauSujiNavi.x, MauSujiNavi.y, 0, 0, SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
		ApplyConfig(hwnd);

		Gesture.Button = 0;
		Gesture.Level = -1;
		StartCommandThread();
		SetMouseHook(hwnd); //マウスフックを開始する
		SetTimer(hwnd, ID_HOOKCHECKTIMER, 5000, NULL);
		break;
	case WM_DESTROY:
		if(IniEditFlag)
		{
			bSaved = SaveConfig(&configTemp);
		}
		else
		{
			if(NaviType == NaviTypeFixed)
				GetWindowPosition(hwndNavi, &MauSujiNavi);
			_GetConfig(&config);
			bSaved = SaveConfig(&config);
		}

		if(hFont)
			DeleteObject(hFont);
		KillTimer(hwnd, ID_HOOKCHECKTIMER);
		KillTimer(hwnd, ID_TRAYTIMER);
		MouseUnHook(); //フックを終了する
		ModifierUnHook(hwnd);
		bStopped = StopCommandThread();
		MyTaskTray(NULL);
		if(bStopped)	//動いている間は、シェードの一覧に触れない
			UnShadeWindowAll();
		bSaveFailed = !bSaved;
		PostQuitMessage(0);
		break;
	case WM_QUERYENDSESSION:
		if(IniEditFlag)
		{
			SaveConfig(&configTemp);
		}
		else
		{
			if(NaviType == NaviTypeFixed)
				GetWindowPosition(hwndNavi, &MauSujiNavi);
			_GetConfig(&config);
			SaveConfig(&config);
			IniChange = FALSE;
		}
		KillTimer(hwnd, ID_HOOKCHECKTIMER);
		MouseUnHook(); //フックを終了する
		ModifierUnHook(hwnd);
		bStopped = StopCommandThread();
		MyTaskTray(NULL);
		if(bStopped)	//動いている間は、シェードの一覧に触れない
			UnShadeWindowAll();
		return TRUE;
	case WM_ENDSESSION:
		if(wParam)
		{
		}
		break;
	case WM_NCRBUTTONUP:
	case WM_RBUTTONUP:
		MakeTrayMenu(hwnd);
		break;
	case WM_COMMAND:
		switch(LOWORD(wParam))
		{
		case IDM_DIAGNOSIS:
			ShowDiagnosis();
			break;
		case IDM_OPENHELP:
			OpenHelp();
			break;
		case IDM_VERSIONINFO:
			ShowVersionInfo(hwnd);
			break;
		case IDM_MOUSEHOOK:
			if(IniEditFlag)
			{
				SendMessage(hDlgOption, (WM_APP+WM_COMMAND), MAKEWPARAM(IDM_MOUSEHOOK, 0), 0);
			}
			else
			{
				MouseHookFlag = !MouseHookFlag;
				if(MouseHookFlag)
					SetMouseHook(hwnd);
				else
					MouseUnHook();
			}
			break;
		case IDM_WHEELREDIRECT:
			if(IniEditFlag)
			{
				SendMessage(hDlgOption, (WM_APP+WM_COMMAND), MAKEWPARAM(IDM_WHEELREDIRECT, 0), 0);
			}
			else
			{
				WheelRedirect = !WheelRedirect;
				SetWheelRedirectFlag(WheelRedirect);
				IniChange = TRUE;
			}
			break;
		case IDM_SHOWDIALOG:
			if(IniEditFlag)
			{
				_SetForegroundWindow(hDlgOption);
			}
			else
			{
				IniEditFlag = TRUE;

				//現在の設定を保存
				if(NaviType == NaviTypeFixed)
					GetWindowPosition(hwndNavi, &MauSujiNavi);
				configTemp.target.clear();
				_GetConfig(&configTemp);
				//設定ダイアログを開く
				IniChange = FALSE;
				DarkDialogScope Scope;
				if(DialogBoxParam(hInstance, MAKEINTRESOURCE(IDD_DIALOG_OPTION), NULL, DialogProcOption, (LPARAM)hwnd)!=IDOK)
				{
					//キャンセルしたとき、設定を読み込み
					_SetConfig(&configTemp);
					ApplyConfig(hwnd);
				}
				IniEditFlag = FALSE;
			}
			break;
		case IDM_HIDEMAUSUJINAVI:
			if(IniEditFlag)
			{
				SendMessage(hDlgOption, (WM_APP+WM_COMMAND), MAKEWPARAM(IDM_HIDEMAUSUJINAVI, 0), 0);
			}
			else
			{
				if(NaviType != NaviTypeNone)
				{
					NaviType = NaviTypeNone;
					ShowMauSujiNavi(hwnd, NaviType);
				}
			}
			break;
		case IDM_SHOWMAUSUJINAVI:
			if(IniEditFlag)
			{
				SendMessage(hDlgOption, (WM_APP+WM_COMMAND), MAKEWPARAM(IDM_SHOWMAUSUJINAVI, 0), 0);
			}
			else
			{
				if(NaviType != NaviTypeFixed)
				{
					NaviType = NaviTypeFixed;
					NaviEditRefresh(hwnd);
					ShowMauSujiNavi(hwnd, NaviType);
				}
			}
			break;
		case IDM_TIPMAUSUJINAVI:
			if(IniEditFlag)
			{
				SendMessage(hDlgOption, (WM_APP+WM_COMMAND), MAKEWPARAM(IDM_TIPMAUSUJINAVI, 0), 0);
			}
			else
			{
				if(NaviType != NaviTypeFloat)
				{
					NaviType = NaviTypeFloat;
					NaviEditRefresh(hwnd);
					ShowMauSujiNavi(hwnd, NaviType);
				}
			}
			break;
		case IDM_RESTARTELEVATED:
			if(!IniEditFlag)
			{
				//UACの応答を待つ間にマウスの動作を妨げないよう、フックを外しておく
				MouseUnHook();
				if(RestartElevated(hwnd, !IsElevated()))
				{
					PostMessage(hwnd, WM_CLOSE, 0, 0);
				}
				else
				{
					if(MouseHookFlag)
						SetMouseHook(hwnd);
					if(IsElevated())
						ShowMessage(hwnd, TEXT("通常の権限で再起動できませんでした"), TEXT("OpenMauSujiR"), MB_OK|MB_ICONWARNING);
				}
			}
			break;
		case IDM_ENDMAUSUJI:
			//終了
			PostMessage(hwnd, WM_CLOSE, 0, 0);
			break;
		case IDM_IMPORTSETTING:
		case IDM_EXPORTSETTING:
			if(IniEditFlag)
			{
			}
			else
			{
				TCHAR szPath[MAX_PATH] = TEXT("MauSuji.ini");
				if(LOWORD(wParam)==IDM_IMPORTSETTING)
				{
					if(ShowMessage(hwnd, TEXT("設定をインポートすると現在の設定が破棄されます\n設定をインポートしますか？"), TEXT("設定をインポート"), MB_YESNO)==IDYES)
					{
						static const COMDLG_FILTERSPEC ConfigFiles[] = {{L"設定ファイル(*.xml;*.ini)", L"*.xml;*.ini"}, {L"すべてのファイル(*.*)", L"*.*"}};
						CopyText(szPath, TEXT("config.xml"));
						if(PickFile(hDlgOption, FALSE, TEXT("ファイル選択"), ConfigFiles, ARRAYSIZE(ConfigFiles), FOS_FILEMUSTEXIST, szPath))
						{
							//インポート
							if(lstrcmpi(PathFindExtension(szPath), TEXT(".xml")) == 0)
							{
								UINT IniVersion = 0;

								ConfigReadXmlFile(szPath, &config, &IniVersion);
								if(IniVersion == 0)
								{
									ShowMessage(hwnd, TEXT("OpenMauSuji の設定ファイルではありません"), TEXT("設定をインポート"), MB_OK|MB_ICONWARNING);
									break;
								}
								_SetConfig(&config);
							}
							else
								IniRead(szPath);
							SetWindowPos(hwnd, NULL, MauSujiNavi.x, MauSujiNavi.y, 0, 0, SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
							ApplyConfig(hwnd);
						}
					}
				}
				else
				{
					static const COMDLG_FILTERSPEC IniFiles[] = {{L"iniファイル(*.ini)", L"*.ini"}, {L"すべてのファイル(*.*)", L"*.*"}};
					if(PickFile(hDlgOption, TRUE, TEXT("ファイル選択"), IniFiles, ARRAYSIZE(IniFiles), FOS_OVERWRITEPROMPT, szPath))
					{
						//エクスポート
						if(!IniWrite(szPath))
							ShowMessage(hwnd, TEXT("ファイルに書き込めませんでした。\n管理者として動いているときも、書き込みは通常の権限で行います。\n別のフォルダを選んでください。"), TEXT("設定をエクスポート"), MB_OK|MB_ICONWARNING);
					}
				}
			}
		}
		break;
	case WM_TIMER:
		OnTimer(hwnd, (UINT)wParam);
		break;
	case WM_DWMCOMPOSITIONCHANGED:
		if(MouseGestureTrailDrawMode==0)
			SetMouseGestureTrailModeAuto();
		break;

	case MYMSG_TRAY:
		if(wParam == ID_MYTRAY)
		{
			switch(lParam)
			{
			case WM_LBUTTONDOWN:
				PostMessage(hwnd, WM_COMMAND, IDM_SHOWDIALOG, 0);
				break;
			case WM_RBUTTONUP:
				PostMessage(hwnd, WM_RBUTTONUP, 0, 0);
				break;
			case WM_MBUTTONUP:
				SendMessage(hwnd, WM_COMMAND, MAKEWPARAM(IDM_MOUSEHOOK, 0), 0);
				break;
			}
		}
		break;
	case STARTSCROLL_MSG:
		//ボタンを離した後に始めると、止める機会がなくカーソルが動かなくなる
		if(Gesture.Button != 0 && GestureSerial == (UINT)lParam)
			SetMouseScroll((SHORT)HIWORD(wParam), (SHORT)LOWORD(wParam));
		break;
	case SENDDRAG_MSG:
		//待っている間に、離したか、時間切れで送った後なら何もしない
		if(Gesture.Button != 0 && Gesture.Level == 0 && Gesture.Start == FALSE && GestureSerial == (UINT)lParam)
			OnTimer(hwnd, ID_TIMEOUTTIMER);
		return 0;
	case REPLAY_MSG:
		if(BeginReplay())
			CloseReplay(hwnd);
		return 0;
	case MAUHOOK_MSG:
	{
		//送り直しを始めるのは解放のときだけ。それ以外はフックの中から呼ばれることがあるので、囲まない
		BOOL Up = (wParam == WM_LBUTTONUP || wParam == WM_MBUTTONUP || wParam == WM_RBUTTONUP ||
			wParam == WM_XBUTTON1UP || wParam == WM_XBUTTON2UP);
		BOOL Begin = Up && BeginReplay();
		LRESULT Result = OnMauHook(hwnd, wParam, lParam);
		if(Begin)
			CloseReplay(hwnd);
		return Result;
	}
	case NAVIMINIMIZE_MSG:
		break;
	case FREESCROLL_MSG:
		FreeScroll((INT)wParam, (INT)lParam, FALSE, NULL);
		break;
	case KURUKURUHOOK_MSG:
		KuruKuruScroll(hwnd, (INT)wParam, (INT)lParam);
		break;
	case FREESCROLLSEARCH_MSG:
		RedirectTarget = SearchTarget((HWND)wParam, FALSE);
		if(RedirectTarget >= 0 && RedirectTarget < (int)Target.size())
			return (Target[RedirectTarget].FreeScroll)?TRUE:FALSE;
		else
			return (Default.FreeScroll)?TRUE:FALSE;
		break;
	case SETFOCUS_MSG:
		FocusWindow((HWND)lParam);
		break;
	case FREESCROLLINIT_MSG:
		FreeScroll(0, 0, TRUE, (HWND)wParam);
		break;
	default:
		if(msg==WM_TASKBARCREATED && ShowTaskTray)
			MyTaskTray(hwnd);
		if(msg==WM_SHOWDIALOG)
			PostMessage(hwnd, WM_COMMAND, IDM_SHOWDIALOG, 0);
		return DefWindowProc(hwnd, msg, wParam, lParam);
	}
	return 0;
}

BOOL CALLBACK FindWindowProc(HWND hWnd, LPARAM lParam)
{
	/* 見つかったウィンドウが、すでに起動しているアプリケーションのウィンドウか調べる */
	if(GetProp(hWnd, TEXT("OpenMauSujiRProp")))
	{
		PostMessage(hWnd, RegisterWindowMessage(SHOWDIALOG_MSGNAME), 0, 0);
		return FALSE; /* 列挙を中断 */
	}
	return TRUE;  /* 列挙を続ける */
}

static void StartCommandLine(LPTSTR StrCmdLine)
{
	TCHAR *p, *r;

	p = StrCmdLine;
	while(*p != '\0'){
		for(; *p == ' '; p++);
		if(*p == '\0') break;

		if(*p != '/'){
			if(*p == '"'){
				p++;
				for(p++; *p != '\0' && *p != '"'; p++);
			}else{
				for(; *p != '\0' && *p != ' '; p++);
			}
			if(*p != '\0') p++;
			continue;
		}

		for(p++; *p != '\0' && *p != ' '; p++){
			switch(*p)
			{
			case 'i':
			case 'I':
				p++;
				if(*p != ':') break;
				p++;
				if(*p == '"'){
					p++;
					for(r = p; *r != '\0' && *r != '"'; r++);
				}else{
					for(r = p; *r != '\0' && *r != ' '; r++);
				}
				if(r - p + 1<MAX_PATH)
					CopyTextN(szConfigFilePath, p, (int)(r - p + 1));
				p = r;
				if(*p == '\"') p++;
				break;
			case 'l':
			case 'L':
				LeftyMode = TRUE;
				break;
			}
			if(*p == '\0') break;
		}
	}
}

//MauHook.dll を、exeと同じフォルダから完全なパスで読み込む
//Windowsの部品は、リンクの設定(/DEPENDENTLOADFLAG:0x800)で System32 からだけ読み込む。exeのフォルダに置かれた偽のDLLを使わないため
//その設定では MauHook.dll も見つからなくなるので、遅延読み込みにして、使う前にここで読み込む
static HMODULE LoadHookDll()
{
	static HMODULE hModule = NULL;
	static HANDLE hFile = INVALID_HANDLE_VALUE;
	TCHAR szPath[MAX_PATH], szFinal[MAX_PATH + 4];
	DWORD Length;

	if(hModule)
		return hModule;
	Length = GetModuleFileName(NULL, szPath, MAX_PATH);
	if(Length == 0 || Length >= MAX_PATH ||
		FAILED(PathCchRemoveFileSpec(szPath, MAX_PATH)) || FAILED(PathCchAppend(szPath, MAX_PATH, TEXT("MauHook.dll"))))
		return NULL;
	//フックを使う間、Windowsはこのファイルをほかのアプリの中でも読み込む。終了まで開いたままにして、差し替えと移動を防ぐ
	for(int i=0; i<20; i++)
	{
		hFile = CreateFile(szPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		if(hFile != INVALID_HANDLE_VALUE || GetLastError() != ERROR_SHARING_VIOLATION)
			break;
		Sleep(50);
	}
	if(hFile == INVALID_HANDLE_VALUE)
		return NULL;
	//途中のフォルダのリンクを替えられても変わらないように、実際の場所を使う
	Length = GetFinalPathNameByHandle(hFile, szFinal, ARRAYSIZE(szFinal), FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
	if(Length > 0 && Length < ARRAYSIZE(szFinal) && StrCmpN(szFinal, TEXT("\\\\?\\"), 4) == 0 && szFinal[5] == ':')
		CopyText(szPath, szFinal + 4);
	hModule = LoadLibraryEx(szPath, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
	return hModule;
}

static FARPROC WINAPI DelayLoadHook(unsigned dliNotify, PDelayLoadInfo pdli)
{
	if(dliNotify == dliNotePreLoadLibrary && lstrcmpiA(pdli->szDll, "MauHook.dll") == 0)
		return (FARPROC)LoadHookDll();
	return NULL;
}
extern "C" const PfnDliHook __pfnDliNotifyHook2 = DelayLoadHook;

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
	HANDLE hMutex;
	Gdiplus::GdiplusStartupInput gdiplusStartupInput;
	WNDCLASSEX wcex;
	HWND hWnd;
	MSG msg;

	hInstance = hInst;

	//Windowsの部品が後から名前だけで読み込むDLL(cryptbase.dllなど)も、System32 からだけ探す
	SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);

	if(StrCmpNI(PathGetArgs(GetCommandLine()), TEXT("/task:"), 6) == 0)
		return RunTaskCommand(PathGetArgs(GetCommandLine()));

	Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, 0);	//暗い配色のメッセージでも使うので、最初に始める

	if(!LoadHookDll())
	{
		ShowMessage(NULL, TEXT("MauHook.dll を読み込めません。\nOpenMauSujiR.exe と同じフォルダに、同じ版の MauHook.dll を置いてください。"), TEXT("OpenMauSujiR"), MB_OK|MB_ICONWARNING);
		return 0;
	}

	//元の OpenMauSuji と同時に動くと、ボタンの操作を奪い合う。管理者として起動しているときは、アクセス拒否になる
	hMutex = OpenMutex(SYNCHRONIZE, FALSE, ORIGINAL_MUTEXNAME);
	if(hMutex != NULL || GetLastError() == ERROR_ACCESS_DENIED)
	{
		if(hMutex)
			CloseHandle(hMutex);
		ShowMessage(NULL, TEXT("元の OpenMauSuji (MauSuji.exe) が起動しています。\n終了してから、もう一度起動してください。"), TEXT("OpenMauSujiR"), MB_OK|MB_ICONWARNING);
		return 0;
	}

	//管理者として起動済みのときは、アクセス拒否になる
	hMutex = CreateMutex(NULL, FALSE, TEXT("OpenMauSujiR_SingleInstance")); //オブジェクト名は適当。ユニークである程良い
	BOOL bExists = (GetLastError() == ERROR_ALREADY_EXISTS || hMutex == NULL);
	if(bExists && StrStrI(GetCommandLine(), TEXT("/restart")))
	{
		//権限を切り替えて再起動したとき、前のプロセスが設定を保存して終了するまで待つ
		for(int i=0; i<100 && bExists; i++)
		{
			if(hMutex)
				CloseHandle(hMutex);
			Sleep(100);
			hMutex = CreateMutex(NULL, FALSE, TEXT("OpenMauSujiR_SingleInstance"));
			bExists = (GetLastError() == ERROR_ALREADY_EXISTS || hMutex == NULL);
		}
	}
	if(bExists) //既に同じオブジェクトがあったら
	{
		EnumWindows(&FindWindowProc, NULL);
		if(hMutex)
			CloseHandle(hMutex);
		return 0;
	}

	StartCommandLine(GetCommandLine());	//StartCommandLine(lpCmdLine);
	if(szConfigFilePath[0])
	{
		if(PathIsRelative(szConfigFilePath))	//相対パス
		{
			//絶対パスに変換
			if(!MakeAbsolutePath(szConfigFilePath))
			{
				ShowMessage(NULL, TEXT("/I: で指定された設定ファイルのパスが長すぎます。"), TEXT("OpenMauSujiR"), MB_OK|MB_ICONWARNING);
				return 0;
			}
		}
	}

	//設定されていれば管理者へ切り替える。UACで断られたときは、そのまま通常の権限で動く
	//「/restart」は権限を切り替えた後の起動なので、繰り返さない
	if(!IsElevated() && !StrStrI(GetCommandLine(), TEXT("/restart")))
	{
		CONFIG config;

		LoadConfig(&config);
		if(config.RunElevated && CanElevateSelf() && RestartElevated(NULL, TRUE))
		{
			if(hMutex)
				CloseHandle(hMutex);
			return 0;
		}
	}

	InitMouseGestureTrail(hInst);

	wcex.cbSize        = sizeof(WNDCLASSEX);
	wcex.style         = CS_HREDRAW|CS_VREDRAW;
	wcex.lpfnWndProc   = WndProc;
	wcex.cbClsExtra    = 0;
	wcex.cbWndExtra    = 0;
	wcex.hInstance     = hInstance;
	wcex.hIcon         = LoadSharedIcon(hInstance, MAKEINTRESOURCE(IDI_ICON1));
	wcex.hCursor       = LoadSharedCursor(NULL, IDC_ARROW);
	wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
	wcex.lpszMenuName  = NULL;
	wcex.lpszClassName = TEXT("OpenMauSujiR");
	wcex.hIconSm       = NULL;
	RegisterClassEx( &wcex );

	wcex.cbSize        = sizeof(WNDCLASSEX);
	wcex.style         = 0;
	wcex.lpfnWndProc   = WndProcNavi;
	wcex.cbClsExtra    = 0;
	wcex.cbWndExtra    = 0;
	wcex.hInstance     = hInstance;
	wcex.hIcon         = NULL;
	wcex.hCursor       = LoadSharedCursor(NULL, IDC_ARROW);
	wcex.hbrBackground = NULL;
	wcex.lpszMenuName  = NULL;
	wcex.lpszClassName = TEXT("OpenMauSujiRNavi");
	wcex.hIconSm       = NULL;
	RegisterClassEx( &wcex );

	hWnd = CreateWindowEx(
		0,
		TEXT("OpenMauSujiR"),
		TEXT("OpenMauSujiR"),
		WS_OVERLAPPEDWINDOW,
		CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
		NULL, NULL, hInstance, NULL);

	SetProp(hWnd, TEXT("OpenMauSujiRProp"), (HANDLE)1);
	LoadPlugins(hWnd);

	while(GetMessage(&msg, NULL, 0, 0))
	{
		if(hDlgDiagnosis && IsDialogMessage(hDlgDiagnosis, &msg))
			continue;
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}

	CloseHandle(hMutex);	//権限を切り替えて再起動するとき、次のプロセスはこれを待っている
	if(bSaveFailed && IsElevated())
		ShowMessage(NULL, TEXT("設定を保存できませんでした。\n管理者として動いているときも、保存は通常の権限で行います。\n通常の権限で書き込めるフォルダに置いてください。"), TEXT("OpenMauSujiR"), MB_OK|MB_ICONWARNING);

	if(hCommandThread)
	{
		//コマンドがまだ動いている。使用中のプラグインや変数を片付けずに終了する
		ExitProcess((UINT)msg.wParam);
	}
	UnloadPlugins();
	RemoveProp(hWnd, TEXT("OpenMauSujiRProp"));
	TermMouseGestureTrail(hInst);
	Gdiplus::GdiplusShutdown(gdiplusToken);

	return (int)msg.wParam;
}
