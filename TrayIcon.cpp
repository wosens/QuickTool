/////////////////////////////////////////////////////////////////////////////
// TrayIcon.cpp : implementation file
//
// This is a conglomeration of ideas from the MSJ "Webster" application,
// sniffing round the online docs, and from other implementations such
// as PJ Naughter's "CTrayIconifyIcon" (http://indigo.ie/~pjn/ntray.html)
// especially the "CTrayIcon::OnTrayNotification" member function.
//
// This class is a light wrapper around the windows system tray stuff. It
// adds an icon to the system tray with the specified ToolTip text and 
// callback notification value, which is sent back to the Parent window.
//
// The tray icon can be instantiated using either the constructor or by
// declaring the object and creating (and displaying) it later on in the
// program. eg.
//
//		CTrayIcon m_TrayIcon;	// Member variable of some class
//		
//		... 
//		// in some member function maybe...
//		m_TrayIcon.Create(pParentWnd, WM_MY_NOTIFY, "Click here", 
//						  hIcon, nTrayIconID);
//
// Clobbered together by Chris Maunder.
// 
//
/////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "TrayIcon.h"

// 4996（GetVersion 等已否决 API）压制移入本 .cpp：原置于 TrayIcon.h 泄漏给包含方（FR-5.7）2026.11.06
#pragma warning(push)
#pragma warning(disable: 4996)

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

IMPLEMENT_DYNAMIC(CTrayIcon, CObject)

/////////////////////////////////////////////////////////////////////////////
// CTrayIcon construction/creation/destruction

CTrayIcon::CTrayIcon()
{
    memset(&m_tnd, 0, sizeof(m_tnd));
    m_bEnabled = FALSE;
    m_bHidden  = FALSE;
}

CTrayIcon::CTrayIcon(CWnd* pWnd, UINT uCallbackMessage, LPCTSTR szToolTip, 
                     HICON icon, UINT uID)
{
    Create(pWnd, uCallbackMessage, szToolTip, icon, uID);
    m_bHidden = FALSE;
}

BOOL CTrayIcon::Create(CWnd* pWnd, UINT uCallbackMessage, LPCTSTR szToolTip, 
                       HICON icon, UINT uID)
{
    memset(&m_tnd, 0, sizeof(m_tnd));   // 统一清零：带参构造不再携带随机字段直传 Shell（FR-5.2）2026.11.06
    // this is only for Windows 95 (or higher)
    VERIFY(m_bEnabled = ( GetVersion() & 0xff ) >= 4);
    if (!m_bEnabled) return FALSE;

    //Make sure Notification window is valid
    VERIFY(m_bEnabled = (pWnd && ::IsWindow(pWnd->GetSafeHwnd())));
    if (!m_bEnabled) return FALSE;
    
    //Make sure we avoid conflict with other messages
    ASSERT(uCallbackMessage >= WM_USER);

    //Tray tooltip 超长不终止进程：改 _tcsncpy_s+_TRUNCATE 截断（原仅 Debug 断言护长，
// Release 超长走 CRT 无效参数处理器直接崩溃，审查 low）2026.11.08
    ASSERT(szToolTip != NULL);

    // load up the NOTIFYICONDATA structure
    m_tnd.cbSize = sizeof(NOTIFYICONDATA);
    m_tnd.hWnd	 = pWnd->GetSafeHwnd();
    m_tnd.uID	 = uID;
    m_tnd.hIcon  = icon;
    m_tnd.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    m_tnd.uCallbackMessage = uCallbackMessage;
    _tcsncpy_s(m_tnd.szTip,_countof(m_tnd.szTip), szToolTip, _TRUNCATE);   // 超长自动截断不终止进程（_tcscpy_s 实容量拷贝遇超长提示仍触发 CRT 无效参数，审查 low）2026.11.08

    // Set the tray icon
    VERIFY(m_bEnabled = Shell_NotifyIcon(NIM_ADD, &m_tnd));
    return m_bEnabled;
}

CTrayIcon::~CTrayIcon()
{
    RemoveIcon();
}


/////////////////////////////////////////////////////////////////////////////
// CTrayIcon icon manipulation

void CTrayIcon::MoveToRight()
{
    HideIcon();
    ShowIcon();
}

void CTrayIcon::RemoveIcon()
{
    if (!m_bEnabled) return;

    m_tnd.uFlags = 0;
    Shell_NotifyIcon(NIM_DELETE, &m_tnd);
    m_bEnabled = FALSE;
}

void CTrayIcon::HideIcon()
{
    if (m_bEnabled && !m_bHidden) {
        m_tnd.uFlags = NIF_ICON;
        Shell_NotifyIcon (NIM_DELETE, &m_tnd);
        m_bHidden = TRUE;
    }
}

void CTrayIcon::ShowIcon()
{
    if (m_bEnabled && m_bHidden) {
        m_tnd.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        Shell_NotifyIcon(NIM_ADD, &m_tnd);
        m_bHidden = FALSE;
    }
}

BOOL CTrayIcon::SetIcon(HICON hIcon)
{
    if (!m_bEnabled) return FALSE;

    m_tnd.uFlags = NIF_ICON;
    m_tnd.hIcon = hIcon;

    return Shell_NotifyIcon(NIM_MODIFY, &m_tnd);
}

BOOL CTrayIcon::SetIcon(LPCTSTR lpszIconName)
{
    HICON hIcon = AfxGetApp()->LoadIcon(lpszIconName);
    if (hIcon == NULL) return FALSE;    // 加载失败不再拿 NULL 去 NIM_MODIFY（FR-5.6）2026.11.06

    return SetIcon(hIcon);
}

BOOL CTrayIcon::SetIcon(UINT nIDResource)
{
    HICON hIcon = AfxGetApp()->LoadIcon(nIDResource);
    if (hIcon == NULL) return FALSE;    // 同上（FR-5.6）2026.11.06

    return SetIcon(hIcon);
}

BOOL CTrayIcon::SetStandardIcon(LPCTSTR lpIconName)
{
    HICON hIcon = LoadIcon(NULL, lpIconName);
    if (hIcon == NULL) return FALSE;    // 同上（FR-5.6）2026.11.06

    return SetIcon(hIcon);
}

BOOL CTrayIcon::SetStandardIcon(UINT nIDResource)
{
    HICON hIcon = LoadIcon(NULL, MAKEINTRESOURCE(nIDResource));
    if (hIcon == NULL) return FALSE;    // 同上（FR-5.6）2026.11.06

    return SetIcon(hIcon);
}
 
HICON CTrayIcon::GetIcon() const
{
    HICON hIcon = NULL;
    if (m_bEnabled)
        hIcon = m_tnd.hIcon;

    return hIcon;
}

/////////////////////////////////////////////////////////////////////////////
// CTrayIcon tooltip text manipulation

BOOL CTrayIcon::SetTooltipText(LPCTSTR pszTip)
{
    if (!m_bEnabled) return FALSE;

    m_tnd.uFlags = NIF_TIP;
    _tcsncpy_s(m_tnd.szTip,_countof(m_tnd.szTip), pszTip, _TRUNCATE);   // 同 Create：超长自动截断不终止进程 2026.11.08

    return Shell_NotifyIcon(NIM_MODIFY, &m_tnd);
}

BOOL CTrayIcon::SetTooltipText(UINT nID)
{
    CString strText;
    VERIFY(strText.LoadString(nID));

    return SetTooltipText(strText);
}

CString CTrayIcon::GetTooltipText() const
{
    CString strText;
    if (m_bEnabled)
        strText = m_tnd.szTip;

    return strText;
}

/////////////////////////////////////////////////////////////////////////////
// CTrayIcon notification window stuff

BOOL CTrayIcon::SetNotificationWnd(CWnd* pWnd)
{
    if (!m_bEnabled) return FALSE;

    //Make sure Notification window is valid
    ASSERT(pWnd && ::IsWindow(pWnd->GetSafeHwnd()));

    // Shell 不接受 NIM_MODIFY 换通知窗：先删图标→改 hWnd→按完整标志重加（FR-5.4）2026.11.06
// NIM_DELETE 返回值有意忽略：删失败（图标本就不在/已被系统回收）不阻断重加路径
    Shell_NotifyIcon(NIM_DELETE, &m_tnd);
    m_tnd.hWnd = pWnd->GetSafeHwnd();
    m_tnd.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;

// 重加失败同步 m_bEnabled：托盘图标已不存在，对象不得再报告可用（否则 SetToolTip 等静默失败）2026.11.08
    m_bEnabled = Shell_NotifyIcon(NIM_ADD, &m_tnd);
    return m_bEnabled;
}

CWnd* CTrayIcon::GetNotificationWnd() const
{
    return CWnd::FromHandle(m_tnd.hWnd);
}

/////////////////////////////////////////////////////////////////////////////
// CTrayIcon implentation of OnTrayNotification

LRESULT CTrayIcon::OnTrayNotification(WPARAM wParam, LPARAM lParam) 
{
    //Return quickly if its not for this tray icon
    if (wParam != m_tnd.uID)
        return 0L;

    CMenu menu, *pSubMenu;

    // Clicking with right button brings up a context menu
    if (LOWORD(lParam) == WM_RBUTTONUP)
    {	
        if(!m_tnd.uID) return 0;
        if (!menu.LoadMenu(m_tnd.uID)) return 0;
        if (!(pSubMenu = menu.GetSubMenu(0))) return 0;

        // Make first menu item the default (bold font)
        ::SetMenuDefaultItem(pSubMenu->m_hMenu, 0, TRUE);

        //Display and track the popup menu
        CPoint pos;
        GetCursorPos(&pos);
        ::SetForegroundWindow(m_tnd.hWnd);  
        ::TrackPopupMenu(pSubMenu->m_hMenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pos.x, pos.y, 0, m_tnd.hWnd, NULL);   // flags+WM_NULL 收尾（KB135788，FR-5.5）2026.11.06
        ::PostMessage(m_tnd.hWnd, WM_NULL, 0, 0);

        //pSubMenu->TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, pos.x, pos.y, this, NULL);
        menu.DestroyMenu();
    } 
    else if (LOWORD(lParam) == WM_LBUTTONDBLCLK) 
    {
        if(!m_tnd.uID) return 0;                              // 未加载菜单绝不取项发命令（FR-5.1）2026.11.06
        if (!menu.LoadMenu(m_tnd.uID)) return 0;

        // double click received, the default action is to execute first menu item
// 首项为弹出子菜单：取子菜单首项命令 ID；顶层首项是普通命令项时 GetSubMenu(0) 为 NULL，
// 回退取 menu.GetMenuItemID(0)（直接 return 0 丢双击默认动作，审查 low）2026.11.08
        UINT uCmdId = 0;
        if ((pSubMenu = menu.GetSubMenu(0)) != NULL)
            uCmdId = pSubMenu->GetMenuItemID(0);
        else
            uCmdId = menu.GetMenuItemID(0);
        if (uCmdId == (UINT)-1 || uCmdId == 0) {   // 仍是弹出项(-1)/分隔线(0)：无有效命令可发
            menu.DestroyMenu();
            return 0;
        }
        ::SetForegroundWindow(m_tnd.hWnd);
        ::SendMessage(m_tnd.hWnd, WM_COMMAND, uCmdId, 0);
        menu.DestroyMenu();
    }

    return 1;
}
#pragma warning(pop)
