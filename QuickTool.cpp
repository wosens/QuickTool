
// QuickTool.cpp : 定义应用程序的类行为。
//

#include "stdafx.h"
#include "QuickTool.h"
#include "QuickToolDlg.h"
#include "JumpListReader.h"   // v1.0.150 Jump List module (QT_JUMP_SELF_APPID for explicit AppUserModelID)
#include <memory>          // std::unique_ptr 管 shell 管理器生命周期（FR-1.2）2026.11.06

#ifdef _DEBUG
#define new DEBUG_NEW
#endif


// CQuickToolApp

BEGIN_MESSAGE_MAP(CQuickToolApp, CWinApp)
	ON_COMMAND(ID_HELP, &CWinApp::OnHelp)
END_MESSAGE_MAP()


// CQuickToolApp 构造

CQuickToolApp::CQuickToolApp()
{
	// 支持重新启动管理器
	m_dwRestartManagerSupportFlags = AFX_RESTART_MANAGER_SUPPORT_RESTART;

	// TODO: 在此处添加构造代码，
	// 将所有重要的初始化放置在 InitInstance 中
}


// 唯一的一个 CQuickToolApp 对象

CQuickToolApp theApp;

HANDLE g_hSingleInstanceMutex = NULL;   // 单实例互斥体（InitInstance 创建持有；提权重启发起后释放，stdafx.h 有 extern 声明）2026.11.09


// CQuickToolApp 初始化

// 单实例互斥的已有主窗枚举回调（2026.11.09）：按进程映像名==自身 exe 过滤，只激活
// 本程序（同 exe 路径）的已有实例主窗——同窗口类名/标题的其它程序（如复刻版）不误激活
static BOOL CALLBACK QtActivatePrevWndEnumProc(HWND hWnd, LPARAM lParam)
{
	DWORD dwPid = 0;
	::GetWindowThreadProcessId(hWnd, &dwPid);
	if (dwPid == 0) return TRUE;
	HANDLE hProc = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, dwPid);
	if (!hProc) return TRUE;
	WCHAR szPath[MAX_PATH] = { 0 };
	DWORD dwLen = MAX_PATH;
	BOOL bOk = ::QueryFullProcessImageNameW(hProc, 0, szPath, &dwLen);
	::CloseHandle(hProc);
	if (!bOk) return TRUE;
	WCHAR szSelf[MAX_PATH] = { 0 };
	::GetModuleFileNameW(NULL, szSelf, MAX_PATH);
	if (_wcsicmp(szPath, szSelf) != 0) return TRUE;    // 不同 exe：跳过
	*(HWND*)lParam = hWnd;
	return FALSE;                                       // 找到即停
}

BOOL CQuickToolApp::InitInstance()
{
	// 单实例互斥（2026.11.09）：已有本程序实例在跑时，激活其主窗并退出自身。
	// 防双开根治「主窗反复消失重现+门把手/主窗位置错乱」：两实例各自「贴边收缩/唤出」
	// 状态机在同一屏缘互踢，置顶对抗拉锯（互相压制/顶回）即表现为面板不停闪烁、
	// 两套窗口上下交叉。互斥体持有至进程退出（单实例语义必需），退出由系统回收
	g_hSingleInstanceMutex = ::CreateMutexW(NULL, FALSE, L"QuickTool_Cpp_SingleInstance");
	if (g_hSingleInstanceMutex == NULL)
		return FALSE;                                   // 创建失败（极少见）：保守退出防双开
	if (::GetLastError() == ERROR_ALREADY_EXISTS)
	{
		::CloseHandle(g_hSingleInstanceMutex);          // 已有实例：激活其主窗，自身退出
		HWND hWndPrev = NULL;
		::EnumWindows(QtActivatePrevWndEnumProc, (LPARAM)&hWndPrev);
		if (hWndPrev)
		{
			::ShowWindow(hWndPrev, SW_SHOW);            // 收缩隐藏态先显示（双开意图=想用面板）
			::SetWindowPos(hWndPrev, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
			::SetForegroundWindow(hWndPrev);
		}
		return FALSE;
	}
	// 如果一个运行在 Windows XP 上的应用程序清单指定要
	// 使用 ComCtl32.dll 版本 6 或更高版本来启用可视化方式，
	//则需要 InitCommonControlsEx()。  否则，将无法创建窗口。
	// v1.0.150: explicit AppUserModelID must be set before any window is created;
	// taskbar grouping and SHAddToRecentDocs(Jump List) ownership are keyed by it.
	::SetCurrentProcessExplicitAppUserModelID(QT_JUMP_SELF_APPID);

	INITCOMMONCONTROLSEX InitCtrls;
	InitCtrls.dwSize = sizeof(InitCtrls);
	// 将它设置为包括所有要在应用程序中使用的
	// 公共控件类。
	InitCtrls.dwICC = ICC_WIN95_CLASSES;
	InitCommonControlsEx(&InitCtrls);

	CWinApp::InitInstance();


	AfxEnableControlContainer();

	// 创建 shell 管理器，以防对话框包含
	// 任何 shell 树视图控件或 shell 列表视图控件。
	std::unique_ptr<CShellManager> pShellManager(new CShellManager);   // RAII：跨 DoModal 自动释放（FR-1.2）2026.11.06

	// 激活“Windows Native”视觉管理器，以便在 MFC 控件中启用主题
	CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerWindows));

	// 标准初始化
	// 如果未使用这些功能并希望减小
	// 最终可执行文件的大小，则应移除下列
	// 不需要的特定初始化例程
	// （SetRegistryKey 已移除：工程零注册表约定，配置恒走 exe 同目录 config.ini）2026.11.06

	CQuickToolDlg dlg;
	m_pMainWnd = &dlg;
	INT_PTR nResponse = dlg.DoModal();
	if (nResponse == IDOK)
	{
		// TODO: 在此放置处理何时用
		//  “确定”来关闭对话框的代码
	}
	else if (nResponse == IDCANCEL)
	{
		// TODO: 在此放置处理何时用
		//  “取消”来关闭对话框的代码
	}
	else if (nResponse == -1)
	{
		TRACE(traceAppMsg, 0, "警告: 对话框创建失败，应用程序将意外终止。\n");
		TRACE(traceAppMsg, 0, "警告: 如果您在对话框上使用 MFC 控件，则无法 #define _AFX_NO_MFC_CONTROLS_IN_DIALOGS。\n");
	}

	// shell 管理器由 unique_ptr 自动释放（FR-1.2：原手动 delete + new 后判 NULL 死代码已删）。

	// 由于对话框已关闭，所以将返回 FALSE 以便退出应用程序，
	//  而不是启动应用程序的消息泵。
	return FALSE;
}

