#pragma comment(linker, "/merge:.rdata=.text")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "pathcch.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comsupp.lib")
#pragma comment(lib, "xmllite.lib")
#pragma comment(lib, "UxTheme.lib")
#pragma comment(lib, "shcore.lib")
#pragma comment(lib, "taskschd.lib")
#pragma comment(lib, "mfuuid.lib")

#define WINVER          0x0A00
#define _WIN32_WINNT    0x0A00
#define _WIN32_IE       0x0A00

#include <windows.h>
#include <tchar.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <pathcch.h>
#include <gdiplus.h>
#include <comip.h>
#include <xmllite.h>
#include <UxTheme.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <shlobj.h>
#include <mfapi.h>
#include <mfmediaengine.h>
#include <exdisp.h>
#include <shellscalingapi.h>
#include <comdef.h>
#include <taskschd.h>
#include <sddl.h>
#define STRSAFE_NO_DEPRECATE
#include <strsafe.h>

#include <process.h>
#include <string>
#include <deque>
#include <vector>
#include <unordered_map>
#include <algorithm>

#ifndef WM_MOUSEHWHEEL
#define WM_MOUSEHWHEEL                  0x020E
#endif

#ifndef WM_DWMCOMPOSITIONCHANGED
#define WM_DWMCOMPOSITIONCHANGED        0x031E
#endif
