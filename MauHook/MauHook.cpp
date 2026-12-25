
#define WINVER          0x0A00
#define _WIN32_WINNT    0x0A00
#define _WIN32_IE       0x0A00

#include <windows.h>
#include <commctrl.h>
#include <strsafe.h>

#ifndef WM_MOUSEHWHEEL
#define WM_MOUSEHWHEEL                  0x020E
#endif

#include "MauHook.h"
#include "../MauSuji/main.h"

//他のプロセスに読み込まれたDLLからも参照する変数だけを共有する。
//共有セクションは低い権限のプロセスからも書き換えられるので、増やさないこと。
#pragma data_seg(".mshared")

HHOOK NextButtonSearchHook = NULL;
HWND CallDlg1 = NULL;
HCURSOR hcursor_gesture = NULL;
HCURSOR hcursor_wait = NULL;
BOOL ButtonSearchHook = FALSE;
int Cursor = 3;

#pragma data_seg()

//プロセスごとに登録する。共有すると、低い権限のプロセスが、管理者で動く本体に送らせるメッセージを選べてしまう
UINT uMsgSetTarget = 0;

//以下は本体(MauSuji.exe)のプロセスでのみ使用する
BOOL HookFlag = TRUE;	//TRUE:フック有効 FALSE:フック無効
//後始末に使うハンドル。共有側は注入先に見せる写しで、書き換えられることがあるので使わない
HHOOK OwnButtonSearchHook = NULL;
HWND OwnCallDlg = NULL;
HCURSOR OwnCursorGesture = NULL;
HCURSOR OwnCursorWait = NULL;
#define BUTTONSEARCH_PROP	TEXT("OpenMauSujiRButtonSearch")	//番号を受け取る入力欄の目印。低い権限のプロセスは付けられない
HHOOK NextMessageHook = NULL;	//フックプロシージャのハンドル
HHOOK KeyBoardHook = NULL;
HHOOK NextLowLevelHook = NULL;
HWND CallWnd = NULL;	//呼び出し元のウィンドウハンドル
HWND hwTarget = NULL;
HWND hCommandDialog = NULL;
HWND hSendKeyCombo = NULL;
BOOL ButtonFlag = FALSE;
BOOL WheelRedirectFlag = FALSE;
POINT MousePos = {0, 0};
BOOL ScrollFlag = FALSE;
BOOL WheelActiveFlag = FALSE;
BOOL KuruKuruFlag = FALSE;
BOOL FreeScrollFlag = FALSE;
BOOL IgnoreScrollFlag = FALSE;	//ホイールのメッセージに一切関与しない
int ScrollLine = 0;
int ScrollPage = 0;
UINT PhysicalDown = 0;	//物理的に押されているボタン(MK_xxxの組み合わせ)
UINT Swallowed = 0;	//押下を握りつぶしたため、システムからは離れて見えるボタン
volatile BOOL IgnoreInjectedFlag = FALSE;	//プログラムが送った入力に関与しない(別のスレッドから変更する)
BOOL ReplayFlag = FALSE;	//送り直しが残っている

//送り直しが終わる前に届いたボタン操作。終わってから順番に処理する
#define DEFERRED_EXTRAINFO	(MAUSUJI_EXTRAINFO + 1)
#define MAX_DEFERRED	32
BOOL ReplayBusy = FALSE;
int DeferredCount = 0;
struct { WPARAM Message; DWORD Data; } Deferred[MAX_DEFERRED];

int InLowLevelHook = 0;	//低レベルフックの処理中

HINSTANCE hInstDLL;		//DLLのインスタンスハンドル

//DLLメイン
BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwNotification, LPVOID lpReserved)
{
	UNREFERENCED_PARAMETER(hInstance);
	UNREFERENCED_PARAMETER(lpReserved);

	hInstDLL = hInstance;
	return TRUE;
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

HWND SearchScrollBar(HWND hWnd, LONG_PTR BarStyle)
{
	TCHAR szClassName[256] = TEXT("");
	LONG_PTR style;

	hWnd = GetTopWindow(hWnd);//子の最初のウィンドを取得
	while(hWnd != NULL)
	{
		GetClassName(hWnd, szClassName, 256);
		if(lstrcmpi(szClassName, TEXT("ScrollBar")) == 0)
		{
			style = GetWindowLongPtr(hWnd, GWL_STYLE);
			if((style & 0x0001) == BarStyle && (style & WS_VISIBLE) && !(style & WS_DISABLED))
			{//スクロールバーウィンドがある
				return hWnd;
			}
		}
		hWnd = GetNextWindow(hWnd, GW_HWNDNEXT);
	}
	return NULL;
}

void MouseScroll(int PosX, int PosY) //その場でスクロール
{
	POINT RealPos;

	GetCursorPos(&RealPos);

	if(abs(MousePos.x - PosX) >= ScrollLine)
	{
		if(abs(MousePos.x - PosX) >= ScrollPage)
		{
			if(MousePos.x > PosX)
				PostMessage(hwTarget, WM_HSCROLL, SB_PAGELEFT, (LPARAM)SearchScrollBar(hwTarget, SBS_HORZ));
			else
				PostMessage(hwTarget, WM_HSCROLL, SB_PAGERIGHT, (LPARAM)SearchScrollBar(hwTarget, SBS_HORZ));
		}
		else
		{
			if(MousePos.x > PosX)
				PostMessage(hwTarget, WM_HSCROLL, SB_LINELEFT, (LPARAM)SearchScrollBar(hwTarget, SBS_HORZ));
			else
				PostMessage(hwTarget, WM_HSCROLL, SB_LINERIGHT, (LPARAM)SearchScrollBar(hwTarget, SBS_HORZ));
		}
		MousePos.x = RealPos.x;
	}
	else
	{
		MousePos.x += (MousePos.x - PosX);
	}

	if(abs(MousePos.y - PosY) >= ScrollLine)
	{
		if(abs(MousePos.y - PosY) >= ScrollPage)
		{
			if(MousePos.y > PosY)
				PostMessage(hwTarget, WM_VSCROLL, SB_PAGEUP, (LPARAM)SearchScrollBar(hwTarget, SBS_VERT));
			else
				PostMessage(hwTarget, WM_VSCROLL, SB_PAGEDOWN, (LPARAM)SearchScrollBar(hwTarget, SBS_VERT));
		}
		else
		{
			if(MousePos.y > PosY)
				PostMessage(hwTarget, WM_VSCROLL, SB_LINEUP, (LPARAM)SearchScrollBar(hwTarget, SBS_VERT));
			else
				PostMessage(hwTarget, WM_VSCROLL, SB_LINEDOWN, (LPARAM)SearchScrollBar(hwTarget, SBS_VERT));
		}
		MousePos.y = RealPos.y;
	}
	else
	{
		MousePos.y += (MousePos.y - PosY);
	}
}
static HCURSOR LoadSystemCursor(LPCTSTR Name)
{
	return (HCURSOR)LoadImage(NULL, Name, IMAGE_CURSOR, 0, 0, LR_DEFAULTSIZE|LR_SHARED);
}

static HCURSOR LoadCursorFile(LPCTSTR Path)
{
	TCHAR szFull[MAX_PATH];

	if(!Path[0] || !GetLocalFilePath(Path, szFull, MAX_PATH))
		return NULL;
	return (HCURSOR)LoadImage(NULL, szFull, IMAGE_CURSOR, 0, 0, LR_DEFAULTSIZE|LR_LOADFROMFILE);
}

//このDLLを対象のプロセスに読み込めるか
//(ビット数が違うプロセスとAppContainerのプロセスには読み込まれない)
static BOOL IsInjectable(HWND hWnd)
{
	DWORD dwProcessId = 0;
	HANDLE hProcess, hToken;
	USHORT SelfMachine = 0, TargetMachine = 0, NativeMachine;	//64bitのプロセスは、どれもIMAGE_FILE_MACHINE_UNKNOWNになる
	BOOL bResult = FALSE;

	GetWindowThreadProcessId(hWnd, &dwProcessId);
	hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, dwProcessId);
	if(hProcess)
	{
		IsWow64Process2(GetCurrentProcess(), &SelfMachine, &NativeMachine);
		if(IsWow64Process2(hProcess, &TargetMachine, &NativeMachine) && SelfMachine == TargetMachine &&
			OpenProcessToken(hProcess, TOKEN_QUERY, &hToken))
		{
			DWORD dwAppContainer = 0, dwSize = 0;

			if(GetTokenInformation(hToken, TokenIsAppContainer, &dwAppContainer, sizeof(dwAppContainer), &dwSize))
				bResult = (dwAppContainer == 0);
			CloseHandle(hToken);
		}
		CloseHandle(hProcess);
	}
	return bResult;
}

static DWORD WINAPI FocusThread(LPVOID lpParameter)
{
	HWND hWnd = (HWND)lpParameter, hRoot;
	DWORD dwTarget, dwSelf, dwProcess = 0;
	MSG msg;

	PeekMessage(&msg, NULL, WM_USER, WM_USER, PM_NOREMOVE);	//入力の処理をつなげるには、メッセージの列が要る
	hRoot = GetAncestor(hWnd, GA_ROOT);
	if(hRoot == NULL)
		return 0;
	//応答しないアプリに、入力の処理をつなげない
	if(!SendMessageTimeout(hRoot, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 500, NULL))
		return 0;

	if(GetForegroundWindow() != hRoot)
		_SetForegroundWindow(hRoot);

	dwTarget = GetWindowThreadProcessId(hWnd, &dwProcess);
	dwSelf = GetCurrentThreadId();
	if(dwProcess != GetCurrentProcessId() && AttachThreadInput(dwSelf, dwTarget, TRUE))
	{
		SetFocus(hWnd);
		AttachThreadInput(dwSelf, dwTarget, FALSE);
	}
	return 0;
}

//DLLを読み込めないウィンドウに、外側からフォーカスを移す
//相手が途中で応答をやめると戻らないので、別のスレッドで行い、待つ時間を限る。待つ間も、フックの呼び出しは処理する
void FocusWindow(HWND hWnd)
{
	static HANDLE hThread = NULL;
	ULONGLONG End = GetTickCount64() + 1000, Now;
	MSG msg;

	if(hThread)
	{
		if(WaitForSingleObject(hThread, 0) == WAIT_TIMEOUT)
			return;	//前の相手がまだ応答しない
		CloseHandle(hThread);
	}
	hThread = CreateThread(NULL, 0, FocusThread, hWnd, 0, NULL);
	if(hThread == NULL)
		return;
	while((Now = GetTickCount64()) < End && MsgWaitForMultipleObjects(1, &hThread, FALSE, (DWORD)(End - Now), QS_SENDMESSAGE) == WAIT_OBJECT_0 + 1)
		PeekMessage(&msg, NULL, 0, 0, PM_NOREMOVE|PM_QS_SENDMESSAGE);
}

static void RequestFocus(HWND hWnd)
{
	if(hWnd == NULL)
		return;

	if(NextMessageHook != NULL && IsInjectable(hWnd))	//フックを登録できなかったときは、相手の中で処理されない
		PostMessage(hWnd, uMsgSetTarget, 0, 0);	//MessageHookProcが処理する
	else if(InLowLevelHook > 0)
		PostMessage(CallWnd, SETFOCUS_MSG, 0, (LPARAM)hWnd);	//フック中は相手の応答を待てない
	else
		FocusWindow(hWnd);
}

//ボタンのメッセージを処理する。戻り値がTRUEのとき、メッセージを握りつぶす
//押下を握りつぶしたボタンは必ず解放も握りつぶし、通した押下の解放は必ず通す
static BOOL OnLowLevelButton(WPARAM wParam, PMSLLHOOKSTRUCT mousehooks)
{
	UINT Bit;
	UINT Message = (UINT)wParam;
	BOOL Down = FALSE;

	switch(wParam)
	{
	case WM_LBUTTONDOWN:
		Down = TRUE;
	case WM_LBUTTONUP:
		Bit = MK_LBUTTON;
		break;
	case WM_RBUTTONDOWN:
		Down = TRUE;
	case WM_RBUTTONUP:
		Bit = MK_RBUTTON;
		break;
	case WM_MBUTTONDOWN:
		Down = TRUE;
	case WM_MBUTTONUP:
		Bit = MK_MBUTTON;
		break;
	case WM_XBUTTONDOWN:
		Down = TRUE;
	case WM_XBUTTONUP:
		if(HIWORD(mousehooks->mouseData) == XBUTTON1)
		{
			Bit = MK_XBUTTON1;
			Message = WM_XBUTTON1DOWN;
		}
		else
		{
			Bit = MK_XBUTTON2;
			Message = WM_XBUTTON2DOWN;
		}
		break;
	default:
		return FALSE;
	}

	if(mousehooks->dwExtraInfo == MAUSUJI_EXTRAINFO ||
		(IgnoreInjectedFlag && (mousehooks->flags & LLMHF_INJECTED) && mousehooks->dwExtraInfo != DEFERRED_EXTRAINFO))
	{
		//マウ筋R自身とプラグインが送ったメッセージは常に通す
		if(Down)
			Swallowed &= ~Bit;
		else if(PhysicalDown & Bit)
			Swallowed |= Bit;
		return FALSE;
	}

	//送り直しが終わるまで、手で行ったボタン操作を預かる
	//(フックの中で入力を送ると、元の入力を握りつぶせなくなるので、ここでは送らない)
	if((ReplayBusy || ReplayFlag) && mousehooks->dwExtraInfo != DEFERRED_EXTRAINFO && DeferredCount < MAX_DEFERRED)
	{
		Deferred[DeferredCount].Message = wParam;
		Deferred[DeferredCount].Data = HIWORD(mousehooks->mouseData);
		DeferredCount++;
		if(!ReplayBusy)
			PostMessage(CallWnd, REPLAY_MSG, 0, 0);
		return TRUE;
	}

	if(!Down)
	{
		PhysicalDown &= ~Bit;
		if(Swallowed & Bit)
		{
			Swallowed &= ~Bit;
			return TRUE;
		}
		return FALSE;
	}

	PhysicalDown |= Bit;
	Swallowed &= ~Bit;
	if(!HookFlag)
		return FALSE;

	if(hwTarget == NULL)
	{
		hwTarget = WindowFromPoint(mousehooks->pt);
		if(!SendMessage(CallWnd, MAUHOOK_MSG, Message, (LPARAM)hwTarget))
			hwTarget = NULL;	//メニュー表示中などで処理されなかった
	}
	else
	{
		PostMessage(CallWnd, MAUHOOK_MSG, Message, 0);
	}

	if(ButtonFlag)
	{
		Swallowed |= Bit;
		return TRUE;
	}
	return FALSE;
}

LRESULT CALLBACK MessageHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
	MSG *msg = (MSG *)lParam;

	if(uMsgSetTarget == 0)
		uMsgSetTarget = RegisterWindowMessage(TEXT("OpenMauSujiRMsgSetTarget"));

	if(nCode==HC_ACTION)
	{
		switch(Cursor)
		{
		case 0:
			SetCursor(LoadSystemCursor(IDC_ARROW));
			Cursor = 3;
			break;
		case 1:
			SetCursor(hcursor_wait);
			break;
		case 2:
			SetCursor(hcursor_gesture);
			break;
		}

		if(msg->message == uMsgSetTarget)
		{
			SetFocus(msg->hwnd);
			msg->message = WM_NULL;
			msg->wParam = 0;
			msg->lParam = 0;
			return FALSE;
		}
	}
	return CallNextHookEx(NextMessageHook, nCode, wParam, lParam);
}

LRESULT CALLBACK ButtonSearchHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
	CWPSTRUCT *pcwp = (CWPSTRUCT *)lParam;
	TCHAR buffer[20];

	if(nCode==HC_ACTION)
	{
		if(pcwp->message==WM_COMMAND)
		{
			UnhookWindowsHookEx(NextButtonSearchHook);
			ButtonSearchHook = FALSE;
			StringCchPrintf(buffer, ARRAYSIZE(buffer), TEXT("%d"), LOWORD(pcwp->wParam));
			//共有領域の値なので、1回だけ読み、別のウィンドウに書き換えられていないか確かめる
			HWND hDlgItem = *(HWND volatile *)&CallDlg1;
			if(GetProp(hDlgItem, BUTTONSEARCH_PROP))
				SendMessageTimeout(hDlgItem, WM_SETTEXT, 0, (LPARAM)buffer, SMTO_ABORTIFHUNG, 200, NULL);	//他のアプリの中で動くので、待ち続けない
		}
	}
	return CallNextHookEx(NextButtonSearchHook, nCode, wParam, lParam);
}

//ホイール回転でアクティブ。ホイール自体はWindowsがマウスの下のウィンドウに届ける
static void ActivateWheelTarget(HWND hWnd)
{
	HWND hRoot = GetAncestor(hWnd, GA_ROOT), hForeground = GetForegroundWindow();

	if(!WheelActiveFlag || !hRoot || hRoot == hForeground)
		return;
	//使用中のアプリが出した一覧やメニューは、前面を移すと閉じてしまう
	if((GetWindowLongPtr(hRoot, GWL_STYLE) & WS_CAPTION) != WS_CAPTION &&
		GetWindowThreadProcessId(hRoot, NULL) == GetWindowThreadProcessId(hForeground, NULL))
		return;
	PostMessage(CallWnd, SETFOCUS_MSG, 0, (LPARAM)hWnd);	//フックの中では相手の応答を待てない
}

static LRESULT LowLevelMouse(int nCode, WPARAM wParam, LPARAM lParam)
{
	PMSLLHOOKSTRUCT mousehooks = (PMSLLHOOKSTRUCT)lParam;
	HWND RedirectTarget;
	UINT WheelMessage;

	//管理者として動いているとき、通常の権限のプログラムが作った操作には関与しない
	//ジェスチャーとして扱うと、管理者の権限でコマンドを実行させられる。dwExtraInfoは相手も同じ値にできるので、先に調べる
	if(nCode == HC_ACTION && (mousehooks->flags & LLMHF_LOWER_IL_INJECTED))
		return CallNextHookEx(NextLowLevelHook, nCode, wParam, lParam);
	//送り直しの途中は、状態が決まっていないので本体に知らせない。ボタンはOnLowLevelButtonが預かる
	if(ReplayBusy && (wParam == WM_MOUSEMOVE || wParam == WM_MOUSEWHEEL || wParam == WM_MOUSEHWHEEL))
		return CallNextHookEx(NextLowLevelHook, nCode, wParam, lParam);
	if(IgnoreScrollFlag && (wParam == WM_MOUSEWHEEL || wParam == WM_MOUSEHWHEEL))
		return CallNextHookEx(NextLowLevelHook, nCode, wParam, lParam);
	if(IgnoreInjectedFlag && (mousehooks->flags & LLMHF_INJECTED) && (wParam == WM_MOUSEWHEEL || wParam == WM_MOUSEHWHEEL))
		return CallNextHookEx(NextLowLevelHook, nCode, wParam, lParam);

	if(nCode==HC_ACTION)
	{
		switch(wParam)
		{
		case WM_LBUTTONUP:
		case WM_MBUTTONUP:
		case WM_RBUTTONUP:
		case WM_XBUTTONDOWN:
		case WM_XBUTTONUP:
			FreeScrollFlag = FALSE;
		case WM_LBUTTONDOWN:
		case WM_MBUTTONDOWN:
		case WM_RBUTTONDOWN:
			if(OnLowLevelButton(wParam, mousehooks))
				return TRUE;
			break;
		case WM_NCMOUSEMOVE:
		case WM_MOUSEMOVE:
			if(KuruKuruFlag)
			{
				SendMessage(CallWnd, KURUKURUHOOK_MSG, mousehooks->pt.x, mousehooks->pt.y);
				return TRUE;
			}
			else if(FreeScrollFlag)
			{
				SendMessage(CallWnd, FREESCROLL_MSG, mousehooks->pt.x, mousehooks->pt.y);
				return TRUE;
			}
			else if(ScrollFlag)
			{
				if(mousehooks->pt.x != MousePos.x || mousehooks->pt.y != MousePos.y)
					MouseScroll(mousehooks->pt.x, mousehooks->pt.y);
				return TRUE;
			}
			else
			{
//				HitTestCheck(MAKELPARAM(mousehooks->pt.x, mousehooks->pt.y));
			}
			if(HookFlag)
				SendMessage(CallWnd, MAUHOOK_MSG, 0, 0);
			break;
		case WM_MOUSEWHEEL:
			if((SHORT)HIWORD(mousehooks->mouseData) > 0)
				WheelMessage = WM_MOUSEWHEEL_UP;
			else
				WheelMessage = WM_MOUSEWHEEL_DOWN;

			if(hwTarget==NULL)
			{
				hwTarget = WindowFromPoint(mousehooks->pt);
				if(!SendMessage(CallWnd, MAUHOOK_MSG, WheelMessage, (LPARAM)hwTarget))
					hwTarget = NULL;
			}
			else
			{
				PostMessage(CallWnd, MAUHOOK_MSG, WM_MOUSEWHEEL, (LPARAM)(SHORT)HIWORD(mousehooks->mouseData));
			}

			if(ButtonFlag)
			{
				return TRUE;
			}
			else
			{
				if(WheelRedirectFlag)	//スクロールを監視する
				{
					RedirectTarget = WindowFromPoint(mousehooks->pt);
					ActivateWheelTarget(RedirectTarget);
					if(SendMessage(CallWnd, FREESCROLLSEARCH_MSG, (WPARAM)RedirectTarget, 0))	//フリースクロール
					{
						if(WheelMessage==WM_MOUSEWHEEL_DOWN)
						{
							//フリースクロール開始
							FreeScrollFlag = TRUE;
							SendMessage(CallWnd, FREESCROLLINIT_MSG, (WPARAM)RedirectTarget, 0);
						}
						else
						{
							FreeScrollFlag = FALSE;
						}
						return TRUE;
					}
				}
			}
			break;
		case WM_MOUSEHWHEEL:
			if((SHORT)HIWORD(mousehooks->mouseData) < 0)
				WheelMessage = WM_MOUSEWHEEL_LEFT;
			else
				WheelMessage = WM_MOUSEWHEEL_RIGHT;

			if(hwTarget==NULL)
			{
				hwTarget = WindowFromPoint(mousehooks->pt);
				if(!SendMessage(CallWnd, MAUHOOK_MSG, WheelMessage, (LPARAM)hwTarget))
					hwTarget = NULL;
			}
			else
			{
				PostMessage(CallWnd, MAUHOOK_MSG, WM_MOUSEHWHEEL, (LPARAM)(SHORT)HIWORD(mousehooks->mouseData));
			}

			if(ButtonFlag)
			{
				return TRUE;
			}
			else
			{
				if(WheelRedirectFlag)	//スクロールを監視する
					ActivateWheelTarget(WindowFromPoint(mousehooks->pt));
			}
			break;
		}
	}
	return CallNextHookEx(NextLowLevelHook, nCode, wParam, lParam);
}

LRESULT CALLBACK LowLevelMouseHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
	LRESULT Result;

	InLowLevelHook++;
	Result = LowLevelMouse(nCode, wParam, lParam);
	InLowLevelHook--;
	return Result;
}

//物理的にボタンが押されているか
//握りつぶしたボタンはGetKeyStateでは調べられない
BOOL IsMouseButtonDown(int VirtualKey)
{
	switch(VirtualKey)
	{
	case VK_LBUTTON:
		return (PhysicalDown & MK_LBUTTON) != 0;
	case VK_RBUTTON:
		return (PhysicalDown & MK_RBUTTON) != 0;
	case VK_MBUTTON:
		return (PhysicalDown & MK_MBUTTON) != 0;
	case VK_XBUTTON1:
		return (PhysicalDown & MK_XBUTTON1) != 0;
	case VK_XBUTTON2:
		return (PhysicalDown & MK_XBUTTON2) != 0;
	}
	return FALSE;
}

void SetCursorNumber(int CursorNumber)
{
	if(Cursor < 4)
		Cursor = CursorNumber;
}

//このPCのドライブにあるファイルの絶対パスを求める。ネットワーク上など、それ以外の形ならFALSE
//設定ファイルでネットワーク上のファイルを指定されると、他のPCへ接続し、認証の情報を送ってしまう
BOOL GetLocalFilePath(LPCTSTR Path, LPTSTR FullPath, DWORD Size)
{
	TCHAR Root[4] = TEXT("?:\\");
	DWORD Length;

	//「\??\」で始まる形は、Windowsの内部の書き方。ネットワーク上も指せるのに、GetFullPathNameではローカルに見える
	if((Path[0] == '\\' || Path[0] == '/') && (Path[1] == '\\' || Path[1] == '/' || Path[1] == '?'))
		return FALSE;
	Length = GetFullPathName(Path, Size, FullPath, NULL);
	if(Length == 0 || Length >= Size || Length < 4 || FullPath[1] != ':' || FullPath[2] != '\\')	//COM1などの装置名は「\\.\」で始まる形になる
		return FALSE;
	Root[0] = FullPath[0];
	return GetDriveType(Root) != DRIVE_REMOTE;
}

void SetCursorHandle(LPTSTR GestureCursor, LPTSTR WaitCursor, BOOL CursorChange)
{
	if(CursorChange)
	{	
		if(OwnCursorGesture != NULL)
			DestroyCursor(OwnCursorGesture);

		if(OwnCursorWait != NULL)
			DestroyCursor(OwnCursorWait);

		OwnCursorGesture = LoadCursorFile(GestureCursor);
		if(OwnCursorGesture==NULL)
			OwnCursorGesture = LoadSystemCursor(IDC_CROSS);
		hcursor_gesture = OwnCursorGesture;

		OwnCursorWait = LoadCursorFile(WaitCursor);
		if(OwnCursorWait==NULL)
			OwnCursorWait = LoadSystemCursor(IDC_APPSTARTING);
		hcursor_wait = OwnCursorWait;
		Cursor = 3;
	}
	else
		Cursor = 4;
}

void SetButtonFlag(BOOL Flag)
{
	ButtonFlag = Flag;
}

void SetHookFlag(BOOL fEnable)
{
	HookFlag = fEnable;
}

void ResetButtonFlag()
{
	HookFlag = TRUE;
	hwTarget = NULL;
	ButtonFlag = FALSE;
	ScrollFlag = FALSE;
}
//フックの開始
void SetMouseHook(HWND hWnd)
{
	CallWnd = hWnd;

	//誤動作を防止するためとりあえず初期化
	HookFlag = TRUE;
	hwTarget = NULL;
	ButtonFlag = FALSE;

	//GetAsyncKeyStateは左右入れ替え前のボタンを返す
	BOOL Swap = GetSystemMetrics(SM_SWAPBUTTON);
	PhysicalDown =
		((GetAsyncKeyState(Swap ? VK_RBUTTON : VK_LBUTTON) < 0) ? MK_LBUTTON : 0) |
		((GetAsyncKeyState(Swap ? VK_LBUTTON : VK_RBUTTON) < 0) ? MK_RBUTTON : 0) |
		((GetAsyncKeyState(VK_MBUTTON) < 0) ? MK_MBUTTON : 0) |
		((GetAsyncKeyState(VK_XBUTTON1) < 0) ? MK_XBUTTON1 : 0) |
		((GetAsyncKeyState(VK_XBUTTON2) < 0) ? MK_XBUTTON2 : 0);
	Swallowed = 0;

	uMsgSetTarget = RegisterWindowMessage(TEXT("OpenMauSujiRMsgSetTarget"));

	//フックを開始する
	//ボタンは低レベルフックで検出するので、相手のビット数や種類に関係なく動作する
	NextMessageHook = SetWindowsHookEx(WH_GETMESSAGE, MessageHookProc, hInstDLL, 0);
	NextLowLevelHook = SetWindowsHookEx(WH_MOUSE_LL, LowLevelMouseHookProc, hInstDLL, 0);
	//DLLを登録できる数はWindows全体で限られる。低レベルフックは他のプロセスに読み込まれないので、DLLを指定しなくても動く
	if(NextLowLevelHook == NULL)
		NextLowLevelHook = SetWindowsHookEx(WH_MOUSE_LL, LowLevelMouseHookProc, NULL, 0);
}

BOOL CALLBACK PostNullProc(HWND hWnd, LPARAM lParam)
{
	PostMessage(hWnd, WM_NULL, 0, 0);
	return TRUE;
}
//フックの終了
void MouseUnHook(void)
{
	if(NextMessageHook)
		UnhookWindowsHookEx(NextMessageHook);
	if(NextLowLevelHook)
		UnhookWindowsHookEx(NextLowLevelHook);
	NextMessageHook = NULL;
	NextLowLevelHook = NULL;
	EnumWindows(PostNullProc, 0);
}

void SetButtonSearchHook(HWND hDlgItem)
{
	ButtonSearchUnHook();	//前のものが残っていれば外す
	ButtonSearchHook = TRUE;
	CallDlg1 = OwnCallDlg = hDlgItem;
	SetProp(hDlgItem, BUTTONSEARCH_PROP, (HANDLE)1);
	//管理者として実行中でも、通常権限のアプリから結果を受け取れるようにする
	ChangeWindowMessageFilterEx(hDlgItem, WM_SETTEXT, MSGFLT_ALLOW, NULL);
	NextButtonSearchHook = OwnButtonSearchHook = SetWindowsHookEx(WH_CALLWNDPROC, ButtonSearchHookProc, hInstDLL, 0);
}

void ButtonSearchUnHook(void)
{
	if(OwnButtonSearchHook)
		UnhookWindowsHookEx(OwnButtonSearchHook);
	if(OwnCallDlg)
	{
		ChangeWindowMessageFilterEx(OwnCallDlg, WM_SETTEXT, MSGFLT_RESET, NULL);
		RemoveProp(OwnCallDlg, BUTTONSEARCH_PROP);
	}
	OwnButtonSearchHook = NULL;
	OwnCallDlg = NULL;
	NextButtonSearchHook = NULL;
	ButtonSearchHook = FALSE;
	CallDlg1 = NULL;
}

LRESULT CALLBACK KeyBoardHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
	if(nCode >= 0 && hSendKeyCombo != NULL && GetFocus() == hSendKeyCombo)
	{
		if(GetKeyState( (int)wParam ) & 0x8000)
			SendMessage(hCommandDialog, WM_KEYBOARD_MSG, wParam, lParam);
		return TRUE;
	}
	return CallNextHookEx(KeyBoardHook, nCode, wParam, lParam);
}

void SetSendKeyComboHook(HWND hDlg, HWND hCmb)
{
	hCommandDialog = hDlg;
	hSendKeyCombo = hCmb;
	KeyBoardHook = SetWindowsHookEx(WH_KEYBOARD, KeyBoardHookProc, hInstDLL, GetCurrentThreadId());
}

void SetSendKeyComboUnHook(void)
{
	if(KeyBoardHook)
		UnhookWindowsHookEx(KeyBoardHook);
}

void SetTarget()
{
	RequestFocus(hwTarget);
	Sleep(0);
}

HWND GetTargetHandle()
{
	return hwTarget;
}

HWND GetWindowFocus(HWND hWnd)
{
	GUITHREADINFO gti;

	ZeroMemory(&gti, sizeof(gti));
	gti.cbSize = sizeof(gti);
	if(GetGUIThreadInfo(GetWindowThreadProcessId(hWnd, NULL), &gti) && gti.hwndFocus)
		return gti.hwndFocus;
	return hWnd;
}

void SetWheelRedirectFlag(BOOL Flag)
{
	WheelRedirectFlag = Flag;
}

HWND GetRootWindow(HWND hWnd)
{
	return GetAncestor(hWnd, GA_ROOT);
}

void SetMouseScroll(int S_Line, int S_Page)
{
	ScrollLine = S_Line;
	ScrollPage = S_Page;
	ScrollFlag = TRUE;
	GetCursorPos(&MousePos);
	return;
}

void SetWheelActiveFlag(BOOL Flag)
{
	WheelActiveFlag = Flag;
}

void SetIgnoreScrollFlag(BOOL Flag)
{
	IgnoreScrollFlag = Flag;
	if(Flag)
	{
		FreeScrollFlag = FALSE;
		KuruKuruFlag = FALSE;
	}
}

//プラグインは印のない入力を送るので、実行中だけ使う。手で行った操作は引き続き検出する
void SetIgnoreInjectedFlag(BOOL Flag)
{
	IgnoreInjectedFlag = Flag;
}

struct SENDINPUTPARAM
{
	const INPUT *Input;
	UINT Count;
};

static DWORD WINAPI SendInputThread(LPVOID lpParam)
{
	SENDINPUTPARAM *Param = (SENDINPUTPARAM*)lpParam;

	SendInput(Param->Count, (LPINPUT)Param->Input, sizeof(INPUT));
	return 0;
}

//別のスレッドから入力を送り、終わるまで、フックの呼び出しだけを処理しながら待つ
//フックのスレッドから直接送ると、他の入力がフックの応答を待っているときに、互いに待ち合って約0.6秒止まり、
//時間切れになった入力がフックを通らずにアプリへ届く
void SendInputAsync(const INPUT *Input, UINT Count)
{
	SENDINPUTPARAM Param = {Input, Count};
	HANDLE hThread = NULL;
	MSG msg;

	if(InLowLevelHook == 0)	//フックの中では、この入力がフックの終わりを待つので、直接送る
		hThread = CreateThread(NULL, 0, SendInputThread, &Param, 0, NULL);
	if(hThread == NULL)
	{
		SendInput(Count, (LPINPUT)Input, sizeof(INPUT));
		return;
	}
	while(MsgWaitForMultipleObjects(1, &hThread, FALSE, INFINITE, QS_SENDMESSAGE) == WAIT_OBJECT_0 + 1)
		PeekMessage(&msg, NULL, 0, 0, PM_NOREMOVE|PM_QS_SENDMESSAGE);
	CloseHandle(hThread);
}

//EndReplayまでの間に手で行ったボタン操作を預かる。既に始まっていればFALSEを返す
BOOL BeginReplay()
{
	if(ReplayBusy)
		return FALSE;
	ReplayBusy = TRUE;
	return TRUE;
}

BOOL HasDeferredButton()
{
	return DeferredCount > 0;
}

//預かったボタン操作を、届いた順に処理する。フックの中では呼ばないこと
void EndReplay()
{
	BOOL Swap = GetSystemMetrics(SM_SWAPBUTTON);

	if(!ReplayBusy)
		return;
	for(int i=0; i<DeferredCount; i++)	//処理している間に増えることがある
	{
		DWORD Flags = 0;

		switch(Deferred[i].Message)
		{
		case WM_LBUTTONDOWN:
			Flags = Swap ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN;
			break;
		case WM_LBUTTONUP:
			Flags = Swap ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
			break;
		case WM_RBUTTONDOWN:
			Flags = Swap ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_RIGHTDOWN;
			break;
		case WM_RBUTTONUP:
			Flags = Swap ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_RIGHTUP;
			break;
		case WM_MBUTTONDOWN:
			Flags = MOUSEEVENTF_MIDDLEDOWN;
			break;
		case WM_MBUTTONUP:
			Flags = MOUSEEVENTF_MIDDLEUP;
			break;
		case WM_XBUTTONDOWN:
			Flags = MOUSEEVENTF_XDOWN;
			break;
		case WM_XBUTTONUP:
			Flags = MOUSEEVENTF_XUP;
			break;
		}
		INPUT Input = {};
		Input.type = INPUT_MOUSE;
		Input.mi.dwFlags = Flags;
		Input.mi.mouseData = Deferred[i].Data;
		Input.mi.dwExtraInfo = DEFERRED_EXTRAINFO;
		SendInputAsync(&Input, 1);
	}
	DeferredCount = 0;
	ReplayBusy = FALSE;
}

//TRUEの間に手で行ったボタン操作は預かり、REPLAY_MSG で知らせる
void SetReplayFlag(BOOL Flag)
{
	ReplayFlag = Flag;
}

void SetKuruKuruFlag(BOOL Flag)
{
	KuruKuruFlag = Flag;
}
