
// QuickToolDlg.cpp : 实现文件
//

#include "stdafx.h"
#include "QuickTool.h"
#include "QuickToolDlg.h"
#include "afxdialogex.h"
#include "BrowseForFolder.h"
#include "DlgPathManage.h"
#include "DlgInputBox.h"
#include "DlgSettings.h"   // 设置页（开机自动启动，v1.0.98）2026.11.03
#include <tlhelp32.h>       // CreateToolhelp32Snapshot：识别目标程序新旧进程 2026.10.21
#include <shlwapi.h>        // AssocQueryString：Recent 文档按扩展名关联处理器过滤 2026.10.30
#include <stdarg.h>         // EdgeLog 变参（va_list）2026.10.28
#include <stdio.h>          // EdgeLog 文件日志（FILE/_tfopen_s/_vftprintf_s）2026.10.28
#include "StartCatalog.h" // 开始菜单数据层 g_theCatalog（埋点/预建/落盘，v1.0.93）2026.11.02
#include "JumpListReader.h" // Jump List 最近打开读取/上报（任务栏右键同源数据，v1.0.150）2026.11.26
#include "ScheduleMgr.h"    // 月历日程数据层 g_theSched（Load/Tick/StopAlarm，v1.0.174）
#include <imm.h>          // ImmGetContext/ImmGetCompositionStringW：输入法组合串在场判定（IME 让位闸第二补面 v1.0.109）2026.11.05
#pragma comment(lib,"imm32.lib")

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

#define WM_ICON_NOTIFY  WM_USER+10
#define WM_ICONBAR_LAUNCH   (WM_USER+21)    // 图标单击启动（从列表 WM_LBUTTONUP 延迟到对话框执行，避免 ShellExecute 泵消息重入原生点击状态机）2026.10.20
#define WM_QT_FIRST_REFRESH    (WM_APP+303)  // 首次显示后延迟刷新树（WM_SHOWWINDOW 里同步刷数秒级，会把首帧拖到数秒后）2026.10.28
#define WM_QT_GROUPBAR_NOTIFY (WM_APP+302)  // 分组条→主对话框通知：LOWORD(wParam)=组序，HIWORD=动作(0 右键菜单/1 双击改名)，lParam=屏幕坐标 2026.10.26
#define QT_GB_ACT_MENU      0               // 分组条动作：右键弹分组管理菜单 2026.10.26
#define QT_GB_ACT_RENAME    1               // 分组条动作：双击重命名分组 2026.10.26

BOOL CreateShortcut(CString sPath, CString sLinkPath);  // 创建快捷方式（实现见后文）2026.10.20

// 图标区配置节 2026.10.20
#define ICON_INI_SECTION     _T("IconBar")
#define ICON_SPLITTER_CLASS  _T("QTIconSplitter")   // 分隔条窗口类名 2026.10.20
#define QT_GROUPBAR_CLASS    _T("QTIconGroupBar")   // 图标区分组条窗口类名 2026.10.26
#define QT_ICON_TIP_TIMER    2        // 悬停稳定计时器 id（自管 tooltip）2026.10.23
#define QT_ICON_TIP_DELAY    500      // 悬停稳定时延 ms（同系统默认悬停提示时延）2026.10.23
#define QT_ICON_TIP_EST_W    420      // tooltip 限宽（也用作越界预估算宽）2026.10.23
#define QT_ICON_DRAG_TIMER   4        // 拖动看护定时器 id（捕获被夺后兜底驱动/收尾）2026.10.27
#define QT_ICON_DRAG_TICK    30       // 拖动看护周期 ms 2026.10.27
#define QT_TREEVSPLIT_CLASS  _T("QTTreeVSplitter")  // 树↔窗口列表竖向分隔条窗口类 2026.10.27
#define QT_VSPLIT_H          4        // 竖向分隔条高度（像素）2026.10.27
#define QT_VSPLIT_REST_H     14       // 折叠态还原把手高度（完整按钮：边框+居中向上箭头）2026.11.23
#define QT_VSPLIT_ARROW_HALF_W  16    // 分隔条中央箭头命中区半宽（像素，命中区=全条高）2026.11.22
#define QT_WNDLIST_MIN_H     40       // 窗口列表最小高度（约两行）2026.10.27
#define QT_WNDLIST_DEF_H     140      // 窗口列表缺省高度（未保存记录时用）2026.10.27
#define QT_TREE_MIN_H        40       // 树最小保留高度（列表最多占到剩这么多）2026.10.27
#define QT_DWMWA_CLOAKED     14       // DWMWA_CLOAKED（动态取 DwmGetWindowAttribute，免链 dwmapi）2026.10.27
#define QT_EDGE_REGATE_MS 300         // 防振荡闸：收缩后短窗期内忽略再次唤出（防收缩/唤出高频翻转=闪）2026.10.28
#define QT_EDGE_REBUILD_MIN_MS 1000   // 图标分组控件重建限频：两次重建最小间隔（防高频销毁重建）2026.10.28
#define QT_TME_REARM_MIN_MS 200       // TME_LEAVE 重新武装限频：伪回执风暴闸（重武装→立即伪回执→再武装的泵速死循环，实测 ~2.7万行/秒日志+CPU 空转）2026.10.28
#define QT_WNDLIST_HOVER_TIMER 3      // 窗口列表组行悬停定时器 id（列表自身 SetTimer，与对话框号段 1/2 互不干扰）2026.10.30
#define QT_WNDLIST_HOVER_MS   300     // 组行悬停弹出实例菜单时延 2026.10.30
#define QT_WNDLIST_MENU_WATCH_MS 150  // 实例菜单开期光标监视周期（出组行即收起）2026.10.30
#define QT_FG_PUNCH_MIN_MS 2000       // 前台拳同前台硬闸：对同一前台窗口 2s 内只出一次激活组合拳（防维护拍与还前台拉锯出拳洪水）2026.11.03
#pragma comment(lib,"shlwapi.lib")    // AssocQueryString：Recent 文档按扩展名关联处理器过滤（§0.6 勘误口径）2026.10.30

// ==================== 贴边行为取证日志 2026.10.28 ====================
// 默认关：exe 同目录存在 QTL_log.flag 文件才写（首次用到时判定一次，缺省零开销）。
// 记录唤出/收缩/TOPMOST 摘补/样式自愈/控件重建各翻转点的时刻+光标+前台窗口，
// 用于定位"闪/消失"的具体翻转源；交付版不放假旗标文件即整链静默
// 两标志快路径无锁读（审查 low：形式数据竞争）：写仅在锁内完成后发布，volatile
// （MSVC 默认 /volatile:ms，读写具获取/释放语义）+锁退出保证可见性；x86 对齐指针/BOOL
// 读原子，竞争窗口最坏=旗标刚启用瞬间少记一条日志，属有意取舍（快路径零锁开销）
static FILE* volatile g_fpEdgeLog=NULL;      // 日志文件句柄（QTL_LogOpen 打开）
static BOOL volatile g_bEdgeLogTried=FALSE; // 是否已做过启用判定（只判一次）
// 三写入口互斥锁（FR-6.3）2026.11.06：主线程 EdgeLog/QtEdgeBarLog 与看护线程
// （LaunchWatchThread→QtWatchPunchSafe→QtPunchLog）并发写同一 FILE*，判定+写+fflush
// 整段持锁——防 QTL_LogOpen 双判皆真双开句柄覆盖泄漏与两线程行撕裂。进程静态对象于
// CRT 单线程初始化期构造/退出析构，免初始化竞态与句柄泄漏；无旗标常态走快路径不进锁
class CQtLogMutex{
public:
    CQtLogMutex(){ ::InitializeCriticalSection(&m_cs); }
    ~CQtLogMutex(){ ::DeleteCriticalSection(&m_cs); }
    void Lock(){ ::EnterCriticalSection(&m_cs); }
    void Unlock(){ ::LeaveCriticalSection(&m_cs); }
private:
    CRITICAL_SECTION m_cs;      // 纯 Win32 轻量临界区（取证日志专用，不引 MFC 同步头）
};
static CQtLogMutex g_lockEdgeLog;            // QTL 日志三写入口共用互斥（FR-6.3）

// 调用方须已持 g_lockEdgeLog（首判在各写入口内加锁后进行）
static void QTL_LogOpen(){
    g_bEdgeLogTried=TRUE;
    TCHAR szExe[MAX_PATH];
    DWORD dwLen=GetModuleFileName(NULL,szExe,MAX_PATH);
    if(dwLen<=0 || dwLen>=MAX_PATH) return;
    LPTSTR lpszSlash=_tcsrchr(szExe,_T('\\'));
    if(!lpszSlash) return;
    *lpszSlash=_T('\0');
    TCHAR szFlag[MAX_PATH],szLog[MAX_PATH];
    if(_sntprintf_s(szFlag,MAX_PATH,_TRUNCATE,_T("%s\\QTL_log.flag"),szExe)>=MAX_PATH) return;
    if(_sntprintf_s(szLog,MAX_PATH,_TRUNCATE,_T("%s\\QTL_log.txt"),szExe)>=MAX_PATH) return;
    if(GetFileAttributes(szFlag)==INVALID_FILE_ATTRIBUTES) return;   // 无旗标文件：保持关闭
    FILE* fpNew=NULL;
    if(_tfopen_s(&fpNew,szLog,_T("a"))!=0) fpNew=NULL;  // 打不开也不影响主流程
    g_fpEdgeLog=fpNew;   // 经局部变量落地再发布：volatile 变量取址传 _tfopen_s 二级指针类型不符 2026.11.08
}

// 写入口统一收口（FR-6.3）2026.11.06：无锁快路径读已判定标志（BOOL 对齐读原子、只
// 0→1 单向翻转）→未判先持锁补判/开文件→常态（无旗标）直接 FALSE 不进锁（NFR-7）；
// 返回 TRUE=已持锁且句柄可写，调用方写完 fflush 后必须 g_lockEdgeLog.Unlock()
static BOOL QtEdgeLogEnter(){
    if(!g_bEdgeLogTried){
        g_lockEdgeLog.Lock();
        if(!g_bEdgeLogTried) QTL_LogOpen();
        g_lockEdgeLog.Unlock();
    }
    if(!g_fpEdgeLog) return FALSE;
    g_lockEdgeLog.Lock();
    if(!g_fpEdgeLog){                          // 理论不可达（句柄只开不关），双判防御
        g_lockEdgeLog.Unlock();
        return FALSE;
    }
    return TRUE;
}

// 贴边行为取证日志 2026.10.28：前缀=时刻+光标+自身可见/TOPMOST+前台窗口（句柄/进程号），
// 后接调用方事件文本。仅 exe 旁存在 QTL_log.flag 时有输出，交付环境整链静默零开销
void CQuickToolDlg::EdgeLog(LPCTSTR a_szFmt,...){
    if(!QtEdgeLogEnter()) return;               // 首判+持锁收口（FR-6.3）2026.11.06
    SYSTEMTIME st;
    GetLocalTime(&st);
    POINT pnt={0,0};
    ::GetCursorPos(&pnt);
    HWND hFore=::GetForegroundWindow();
    DWORD dwForePid=0;
    if(hFore) ::GetWindowThreadProcessId(hFore,&dwForePid);
    _ftprintf_s(g_fpEdgeLog,_T("[%02u:%02u:%02u.%03u] cur=(%ld,%ld) vis=%d top=%d fore=0x%p/%lu "),
        st.wHour,st.wMinute,st.wSecond,st.wMilliseconds,
        pnt.x,pnt.y,IsWindowVisible()?1:0,(GetExStyle()&WS_EX_TOPMOST)?1:0,hFore,dwForePid);
    va_list aArgs;
    va_start(aArgs,a_szFmt);
    _vftprintf_s(g_fpEdgeLog,a_szFmt,aArgs);
    va_end(aArgs);
    _ftprintf_s(g_fpEdgeLog,_T("\n"));
    fflush(g_fpEdgeLog);
    g_lockEdgeLog.Unlock();                     // 写序列收尾放锁（FR-6.3）2026.11.06
}

// ==================== 界面语言/主题（"选择语言/选择主题"菜单实现）2026.10.22 ====================
QT_LANG  g_eQtLang  = QT_LANG_ZH;      // 运行时语言状态（stdafx.h 声明，LoadConfig/SaveConfig 持久化）
QT_THEME g_eQtTheme = QT_THEME_LIGHT;  // 运行时主题状态

// 双语文本表（索引见 stdafx.h 的 QT_TXT，顺序必须与枚举一致；带 %s 的条目供 Format 格式化）
static const LPCTSTR g_aQtTxtZh[QT_TXT_COUNT]={
    _T("功能"),_T("帮助"),_T("拖动移动窗口 · 拖边缘调整大小"),
    _T("管理目录(&M)"),_T("选择语言"),_T("English"),_T("简体中文"),_T("选择主题"),_T("亮主题"),_T("暗主题"),
    _T("关于(&A)"),_T("退出(&X)"),
    _T("添加文件(&A)"),_T("添加文件夹(&F)"),_T("创建文件夹"),_T("删除(&D)"),_T("改名"),_T("复制路径"),_T("复制文件名"),_T("刷新(&R)"),
    _T("打开文件所在位置"),_T("打开目标所在位置"),   // 后者 v1.0.206 统一命名（原「打开快捷键所指向的位置」）
    _T("打开目标所在位置"),_T("修改属性(&P)..."),_T("从图标区删除(&D)"),
    _T("确定要从图标区删除 \"%s\" 吗？（不删除原文件）"),_T("确定要删除 \"%s\" 吗？"),
    _T("打开属性对话框失败！"),_T("该文件已存在！"),_T("该文件夹已存在！"),_T("创建文件夹失败！"),
    _T("给文件名分配暂存空间时出错!"),_T("错误信息"),_T("目标文件夹已存在同名文件！"),_T("移动文件失败！"),_T("真的要删除吗？"),
    _T("修改文件名称"),_T("修改文件夹名称"),_T("修改"),_T("创建文件夹"),_T("文件夹名称"),
    _T("请选择目录"),_T("快速启动工具 · 轻量高效"),_T("版本"),_T("使 用 说 明"),_T("确 定"),_T("（未找到 Help.txt）"),
    _T("确定(&O)"),_T("取消(&C)"),_T("删除(&D)"),_T("路径管理"),
    _T("添加分组(&G)"),_T("重命名分组(&N)"),_T("删除分组(&D)"),
    _T("新建分组"),_T("分组名称"),_T("修改分组名称"),
    _T("确定要删除分组 \"%s\" 吗？\n组内 %d 个图标将一并从图标区移除（不删除原文件）"),_T("常用"),
_T("删除失败，文件可能被占用！"),
_T("关闭(&C)"),_T("运行(&R)"),_T("折叠(&O)"),_T("展开(&E)"),
_T("%d 个快捷方式文件正被占用，未能完成重排；内容不会丢失，关闭占用程序后重试即可。"),
_T("打开网络设置(&N)"),_T("打开声音设置(&S)"),_T("打开音量合成器(&M)"),
_T("周日"),_T("周一"),_T("周二"),_T("周三"),_T("周四"),_T("周五"),_T("周六"),
_T("未发现无线网络"),_T("无线服务未启用"),_T("已连接"),_T("+ 还有 %d 个网络"),_T("网络安全密钥"),_T("密钥不能为空"),
_T("调整日期和时间(&D)..."),_T("更改时区(&Z)..."),_T("今天"),
_T("日"),_T("一"),_T("二"),_T("三"),_T("四"),_T("五"),_T("六"),
_T("打开目标所在位置"),_T("复制路径"),_T("自动排序"),   // 首项 v1.0.206 统一命名（原「打开程序所在位置」）
_T("搜索程序"),_T("未找到匹配的程序"),
_T("控制面板"),_T("设置"),_T("注销"),_T("关机"),
_T("确定要注销当前用户吗？"),_T("确定要关闭计算机吗？"),
_T("打开控制面板"),_T("打开 Windows 设置"),_T("注销当前用户"),_T("关闭计算机"),
_T("启动失败：%s"),
_T("快速窗口"),_T("设置(&S)"),_T("设置"),_T("开机自动启动(&A)"),_T("开机启动设置失败！"),
_T("删除(&D)"),_T("清空(&C)"),_T("确定要清空全部历史记录吗？"),
_T("该目标的图标已存在于分组「%s」中，未重复添加。"),
_T("当前正以低权限（Low 完整性）运行，本程序及其启动的程序都可能无法写入文件。\n是否提升权限后重新启动？"),
_T("无法提升权限，本程序将继续以低权限运行：\n本程序及其启动的程序可能无法写入文件。"),
_T("最近打开的文件 - %s"),_T("文件"),_T("打开时间"),_T("来源"),_T("自动记录"),
_T("该进程暂无最近打开记录。"),
_T("双击条目用资源管理器定位文件"),
_T("更多 ..."),_T("双击打开该文件"),
_T("鼠标离开后自动折叠延时(毫秒)"),
_T("最近打开"),
_T("该进程暂无最近打开记录"),
_T("复制文件失败！"),
// ---- 月历日程/提醒（v1.0.174）----
_T("添加日程(&A)"),_T("修改日程(&E)"),_T("删除日程(&D)"),
_T("新建日程"),_T("修改日程"),
_T("类型"),_T("日程"),_T("生日"),_T("纪念日"),_T("倒数日"),
_T("提醒时间"),_T("日期"),_T("时间"),
_T("重复"),_T("不重复"),_T("每天"),_T("周一到周五"),_T("每周"),_T("周末"),_T("每月"),_T("每年"),_T("自定义"),
_T("频率"),_T("天"),_T("周"),_T("月"),_T("年"),
_T("每"),
_T("结束重复"),_T("永不重复"),_T("时间"),_T("次数"),
_T("提醒设置"),_T("提醒"),_T("开始时"),_T("5 分钟前"),_T("10 分钟前"),_T("15 分钟前"),_T("30 分钟前"),_T("1 小时前"),_T("1 天前"),_T("2 天前"),_T("1 周前"),_T("自定义"),
_T("天"),_T("小时"),_T("分钟"),
_T("闹钟提醒"),_T("到点播放闹铃"),
_T("备注"),
_T("自定义重复请至少勾选一项"),_T("结束日期须晚于提醒日期"),
_T("确定要删除该日程吗？\n%s"),
_T("关闭"),_T("点击本窗口任意处关闭"),
// ---- 日程摘要区（v1.0.175，与枚举同步尾插）----
_T("提示"),
_T("每个"),_T("的"),_T("、"),_T("，"),
_T("%d 日"),_T("%d 月"),_T("每 %d 天"),
_T("重复次数 %d 次"),_T("直到 %04d.%02d.%02d 日"),_T("永不结束"),_T("+闹铃"),
_T("%d年%d月%d日 %s"),
// ---- 日程管理窗（v1.0.178，与枚举同步尾插）----
_T("查看日程(&V)..."),
_T("日程管理"),
_T("全部"),_T("全部"),
_T("前一天"),_T("今天"),_T("后一天"),_T("本周"),_T("上月"),_T("本月"),_T("下月"),
_T("开始日期"),_T("结束日期"),_T("触发条件"),_T("结束条件"),_T("重复次数"),
_T("编辑日程(&E)..."),
_T("删除日程"),
_T("仅删除本次活动"),_T("删除此活动和将来的活动"),_T("删除所有活动"),
_T("请选择删除方式"),
_T("显示桌面"),_T("任务管理器"),   // 时钟区右键（2026.12.08 尾插：与枚举末尾同序）
_T("复制路径"),                    // 图标区右键：复制路径（2026.12.09 尾插：与枚举末尾同序）
_T("打开目标所在位置(&O)"),_T("复制路径(&P)"),   // 快速窗口搜索列表右键（2026.12.15 尾插：与枚举末尾同序）
};
static const LPCTSTR g_aQtTxtEn[QT_TXT_COUNT]={
    _T("Menu"),_T("Help"),_T("Drag to move · Drag edges to resize"),
    _T("Manage Folders(&M)"),_T("Language"),_T("English"),_T("简体中文"),_T("Theme"),_T("Light"),_T("Dark"),
    _T("About(&A)"),_T("Exit(&X)"),
    _T("Add File(&A)"),_T("Add Folder(&F)"),_T("New Folder"),_T("Delete(&D)"),_T("Rename"),_T("Copy Path"),_T("Copy File Name"),_T("Refresh(&R)"),
    _T("Open File Location"),_T("Open Target Location"),   // 后者 v1.0.206 统一命名（原 "Open Shortcut Target"）
    _T("Open Target Location"),_T("Properties(&P)..."),_T("Remove from Icon Bar(&D)"),
    _T("Delete \"%s\" from the icon bar? (original file is kept)"),_T("Delete \"%s\"?"),
    _T("Failed to open the properties dialog!"),_T("File already exists!"),_T("Folder already exists!"),_T("Failed to create the folder!"),
    _T("Failed to allocate buffer for the file name!"),_T("Error"),_T("A file with the same name already exists in the target folder!"),_T("Failed to move the file!"),_T("Delete the selected items?"),
    _T("Rename File"),_T("Rename Folder"),_T("Rename"),_T("New Folder"),_T("Folder name"),
    _T("Please select a folder"),_T("Fast launcher · Light & efficient"),_T("Version"),_T("U S A G E"),_T("OK"),_T("(Help.txt not found)"),
    _T("OK"),_T("Cancel"),_T("Delete(&D)"),_T("Manage Folders"),
    _T("Add Group(&G)"),_T("Rename Group(&N)"),_T("Delete Group(&D)"),
    _T("New Group"),_T("Group name"),_T("Rename Group"),
    _T("Delete group \"%s\"?\nIts %d icons will be removed from the icon bar (original files are kept)."),_T("General"),
_T("Failed to delete, the file may be in use!"),
_T("Close(&C)"),_T("Run(&R)"),_T("Collapse(&O)"),_T("Expand(&E)"),
_T("%d shortcut files are in use and were not fully re-ordered; nothing is lost. Close the locking program and retry."),
_T("Open Network Settings(&N)"),_T("Open Sound Settings(&S)"),_T("Open Volume Mixer(&M)"),
_T("Sun"),_T("Mon"),_T("Tue"),_T("Wed"),_T("Thu"),_T("Fri"),_T("Sat"),
_T("No wireless networks found"),_T("Wireless service is not running"),_T("Connected"),_T("+ %d more networks"),_T("Network security key"),_T("The key cannot be empty"),
_T("Adjust date and time(&D)..."),_T("Change time zone(&Z)..."),_T("Today"),
_T("S"),_T("M"),_T("T"),_T("W"),_T("T"),_T("F"),_T("S"),
_T("Open Target Location"),_T("Copy Path"),_T("Auto Sort"),   // 首项 v1.0.206 统一命名（原 "Open Program Location"）
_T("Search programs"),_T("No matching programs"),
_T("Control Panel"),_T("Settings"),_T("Log off"),_T("Shut down"),
_T("Log off the current user?"),_T("Shut down the computer?"),
_T("Open Control Panel"),_T("Open Windows Settings"),_T("Log off the current user"),_T("Shut down the computer"),
_T("Failed to launch: %s"),
_T("Quick Window"),_T("Settings(&S)"),_T("Settings"),_T("Start with Windows(&A)"),_T("Failed to update the startup setting!"),
_T("Delete(&D)"),_T("Clear(&C)"),_T("Clear all recent history?"),
_T("An icon for this target already exists in group \"%s\"; no duplicate was added."),
_T("Running with low privileges (Low integrity). This program and the programs it launches may be unable to write files.\nRestart with elevated privileges now?"),
_T("Privileges could not be elevated. The program continues with low privileges:\nit and the programs it launches may be unable to write files."),
_T("Recent Files - %s"),_T("File"),_T("Opened"),_T("Source"),_T("Automatic"),
_T("No recent-file records for this process."),
_T("Double-click an entry to locate it in Explorer"),
_T("More ..."),_T("Double-click to open the file"),
_T("Auto-fold delay after mouse leaves (ms)"),
_T("Recently Opened"),
_T("No recent-file records for this process"),
_T("Copy file failed!"),
// ---- Schedule & reminder (v1.0.174) ----
_T("Add Event(&A)"),_T("Edit Event(&E)"),_T("Delete Event(&D)"),
_T("New Event"),_T("Edit Event"),
_T("Type"),_T("Event"),_T("Birthday"),_T("Anniversary"),_T("Countdown"),
_T("Reminder Time"),_T("Date"),_T("Time"),
_T("Repeat"),_T("Never"),_T("Daily"),_T("Weekdays"),_T("Weekly"),_T("Weekends"),_T("Monthly"),_T("Yearly"),_T("Custom"),
_T("Frequency"),_T("Day"),_T("Week"),_T("Month"),_T("Year"),
_T("Every"),
_T("End Repeat"),_T("Never"),_T("On date"),_T("After"),
_T("Reminder"),_T("Remind"),_T("At start"),_T("5 min before"),_T("10 min before"),_T("15 min before"),_T("30 min before"),_T("1 hour before"),_T("1 day before"),_T("2 days before"),_T("1 week before"),_T("Custom"),
_T("days"),_T("hours"),_T("minutes"),
_T("Alarm"),_T("Play alarm sound when due"),
_T("Note"),
_T("Select at least one item for the custom repeat"),_T("The end date must be later than the reminder date"),
_T("Delete this event?\n%s"),
_T("Close"),_T("Click anywhere in this window to close"),
// ---- Schedule summary (v1.0.175, tail-inserted with the enum) ----
_T("Summary"),
_T("Every "),_T(" at "),_T(", "),_T(", "),
_T("day %d"),_T("month %d"),_T("Every %d days"),
_T("%d times"),_T("until %04d.%02d.%02d"),_T("never ends"),_T(" + Alarm"),
_T("%d-%02d-%02d %s"),
// ---- Event manager (v1.0.178, tail-inserted with the enum) ----
_T("View Events(&V)..."),
_T("Event Manager"),
_T("All types"),_T("All dates"),
_T("Prev Day"),_T("Today"),_T("Next Day"),_T("This Week"),_T("Last Month"),_T("This Month"),_T("Next Month"),
_T("Start Date"),_T("End Date"),_T("Trigger"),_T("End Condition"),_T("Repeat Count"),
_T("Edit Event(&E)..."),
_T("Delete Event"),
_T("Delete only this occurrence"),_T("Delete this and future occurrences"),_T("Delete all occurrences"),
_T("Choose how to delete"),
_T("Show Desktop"),_T("Task Manager"),   // clock menu (2026.12.08 tail-insert, same order as enum)
_T("Copy Path"),                    // icon menu (2026.12.09 tail-insert, same order as enum)
_T("Open Target Location(&O)"),_T("Copy Path(&P)"),   // quick-window search list menu (2026.12.15 tail-insert, same order as enum)
};
static_assert(sizeof(g_aQtTxtZh)/sizeof(g_aQtTxtZh[0])==QT_TXT_COUNT,"g_aQtTxtZh 条目数须与 QT_TXT 枚举一致");
static_assert(sizeof(g_aQtTxtEn)/sizeof(g_aQtTxtEn[0])==QT_TXT_COUNT,"g_aQtTxtEn 条目数须与 QT_TXT 枚举一致");

// 按当前语言取词（索引越界兜底中文首条）
LPCTSTR QtLS(QT_TXT a_eIdx){
    if(a_eIdx<0||a_eIdx>=QT_TXT_COUNT) return g_aQtTxtZh[0];
    return (g_eQtLang==QT_LANG_EN)?g_aQtTxtEn[a_eIdx]:g_aQtTxtZh[a_eIdx];
}

// 软件名随界面语言：英文模式显示"QuickTool"（与 exe 同名，不露中文），
// 中文模式显示"闪现"；主窗标题（自绘标题栏文字取自窗口标题）/tooltip/关于窗产品名共用。
// 中文来源仍为 DEF_APPLICATION_TITLE 单一出处 2026.10.22
CString QtAppTitle(){
    return (g_eQtLang==QT_LANG_EN)?CString(_T("QuickTool")):DEF_APPLICATION_TITLE;
}

// 主题配色表（亮=2026.10.21 以来现行配色；暗=深灰蓝系列）2026.10.22
struct QT_COLORS{
    COLORREF crCap1,crCap2;                            // 标题栏/关于窗头部渐变两端
    COLORREF crCapText,crCapTextIdle,crCapMenuText;    // 标题文字（激活/非激活）与菜单钮文字
    COLORREF crCapHot;                                 // 标题栏按钮悬停底色
    COLORREF crClient;                                 // 主窗客户区底色
    COLORREF crCtrlBk;                                 // 树/图标区控件底色（亮=系统白，暗=深灰蓝）
    COLORREF crTreeText;                               // 暗主题树控件文字色（亮主题走系统绘制不用）
    COLORREF crIconHot;                                // 图标区悬停高亮
    COLORREF crAboutTitle,crAboutText,crAboutLine;     // 关于窗节标题/正文/分隔线
    COLORREF crScrollTrack,crScrollBar;                // 关于窗滚动条底/滑块
    COLORREF crSplit;                                  // 图标区分隔条
};
static const QT_COLORS g_aQtColors[2]={
    {   // 亮主题（保持既有观感）
        RGB(0x23,0x2e,0x4a),RGB(0x2e,0x51,0x8e),
        RGB(255,255,255),RGB(200,210,230),RGB(200,212,235),
        RGB(88,110,168),
        RGB(246,248,251),
        RGB(255,255,255),
        RGB(0,0,0),
        RGB(204,228,247),
        RGB(52,84,140),RGB(70,80,96),RGB(70,120,210),
        RGB(224,230,238),RGB(150,170,200),
        RGB(214,220,230),
    },
    {   // 暗主题
        RGB(0x1f,0x22,0x2e),RGB(0x36,0x3c,0x52),
        RGB(235,238,245),RGB(150,158,178),RGB(188,196,214),
        RGB(74,90,140),
        RGB(43,46,58),
        RGB(43,46,58),
        RGB(222,226,234),
        RGB(70,86,132),
        RGB(158,176,210),RGB(200,206,218),RGB(90,110,160),
        RGB(58,62,76),RGB(96,106,128),
        RGB(70,76,92),
    },
};
// 当前主题配色
static const QT_COLORS& QtColors(){
    return g_aQtColors[(g_eQtTheme==QT_THEME_DARK)?1:0];
}

// 水平渐变填充（TRIVERTEX 需 16 位分量；标题栏/关于窗头部/收缩边条共用）2026.10.22
void QtGradientH(CDC* a_pDC,const CRect& a_rc,COLORREF a_cr1,COLORREF a_cr2){
    TRIVERTEX tv[2]={0};
    tv[0].x=a_rc.left;  tv[0].y=a_rc.top;    tv[0].Red=GetRValue(a_cr1)<<8; tv[0].Green=GetGValue(a_cr1)<<8; tv[0].Blue=GetBValue(a_cr1)<<8; tv[0].Alpha=0xff<<8;
    tv[1].x=a_rc.right; tv[1].y=a_rc.bottom; tv[1].Red=GetRValue(a_cr2)<<8; tv[1].Green=GetGValue(a_cr2)<<8; tv[1].Blue=GetBValue(a_cr2)<<8; tv[1].Alpha=0xff<<8;
    GRADIENT_RECT g[1]={{0,1}};
    a_pDC->GradientFill(tv,2,g,1,GRADIENT_FILL_RECT_H);
}

// 菜单是否含指定命令项（用于识别"选择语言/选择主题"弹出项）
static BOOL QtMenuHasCmd(CMenu* a_pMenu,UINT a_uCmd){
    return (a_pMenu && a_pMenu->GetSafeHmenu() && a_pMenu->GetMenuState(a_uCmd,MF_BYCOMMAND)!=0xFFFFFFFF);
}

// 菜单文本按当前语言替换：LoadMenu 得到的是运行时副本，每次弹出前调用即可切换语言，
// 资源文件保持中文不变；弹出项标题按其子项命令识别（语言/主题两个子菜单）2026.10.22
static void QtLocalizeMenu(CMenu* a_pMenu){
    if(!a_pMenu || !a_pMenu->GetSafeHmenu()) return;
    struct TagMenuTxt{ UINT uCmd; QT_TXT eTxt; };
    static const TagMenuTxt aMap[]={
        { ID_MENU_PATH_MANAGE,        QT_TXT_MNU_PATH_MGR },
        { ID_MENU_LANG_ENGLISH,       QT_TXT_MNU_LANG_EN },
        { ID_MENU_LANG_CHINESE,       QT_TXT_MNU_LANG_ZH },
        { ID_MENU_THEME_LIGHT,        QT_TXT_MNU_THEME_LIGHT },
        { ID_MENU_THEME_DARK,         QT_TXT_MNU_THEME_DARK },
        { ID_MENU_ABOUT,              QT_TXT_MNU_ABOUT },
        { ID_MENU_SETTINGS,           QT_TXT_MNU_SETTINGS },
        { ID_EXIT,                    QT_TXT_MNU_EXIT },
        { ID_POPMENU_ADD,             QT_TXT_POP_ADD_FILE },
        { ID_POPMENU_ADD_FOLDER,      QT_TXT_POP_ADD_FOLDER },
        { ID_POPMENU_CREATE_FOLDER,   QT_TXT_POP_CREATE_FOLDER },
        { ID_POPMENU_DELETE,          QT_TXT_POP_DELETE },
        { ID_POPMENU_RENAME,          QT_TXT_POP_RENAME },
        { ID_POPMENU_COPY_PATH,       QT_TXT_POP_COPY_PATH },
        { ID_POPMENU_COPY_NAME,       QT_TXT_POP_COPY_NAME },
        { ID_POPMENU_32785,           QT_TXT_POP_REFRESH },
        { ID_POPMENU_OPEN_FOLDER,     QT_TXT_POP_OPEN_LOCATION },
        { ID_POPMENU_OPEN_FOLDER_WITH_SHORTCUT, QT_TXT_POP_OPEN_SHORTCUT },
    };
    int iCount=a_pMenu->GetMenuItemCount();
    for(int i=0;i<iCount;i++){
        UINT uCmd=a_pMenu->GetMenuItemID(i);
        if(uCmd==(UINT)-1){
            // 弹出项：递归本地化子菜单，标题按子项命令识别后替换
            CMenu* pSub=a_pMenu->GetSubMenu(i);
            if(!pSub) continue;
            QtLocalizeMenu(pSub);
            QT_TXT eTitle=QT_TXT_COUNT;
            if(QtMenuHasCmd(pSub,ID_MENU_LANG_ENGLISH))        eTitle=QT_TXT_MNU_LANG;
            else if(QtMenuHasCmd(pSub,ID_MENU_THEME_LIGHT))    eTitle=QT_TXT_MNU_THEME;
            if(eTitle!=QT_TXT_COUNT){
                a_pMenu->ModifyMenu(i,MF_BYPOSITION|MF_POPUP,(UINT_PTR)pSub->GetSafeHmenu(),QtLS(eTitle));
            }
        }else{
            for(int k=0;k<(int)(sizeof(aMap)/sizeof(aMap[0]));k++){
                if(uCmd==aMap[k].uCmd){
                    a_pMenu->ModifyMenu(i,MF_BYPOSITION|MF_STRING,uCmd,QtLS(aMap[k].eTxt));
                    break;
                }
            }
        }
    }
}

// 语言/主题子菜单打单选圆点（弹出前调用，菜单上显示当前选择）2026.10.22
static void QtCheckLangTheme(CMenu* a_pMenu){
    if(!a_pMenu || !a_pMenu->GetSafeHmenu()) return;
    for(int i=0;i<a_pMenu->GetMenuItemCount();i++){
        CMenu* pSub=a_pMenu->GetSubMenu(i);
        if(!pSub) continue;
        if(QtMenuHasCmd(pSub,ID_MENU_LANG_ENGLISH)){
            pSub->CheckMenuRadioItem(ID_MENU_LANG_ENGLISH,ID_MENU_LANG_CHINESE,
                (g_eQtLang==QT_LANG_EN)?ID_MENU_LANG_ENGLISH:ID_MENU_LANG_CHINESE,MF_BYCOMMAND);
        }
        if(QtMenuHasCmd(pSub,ID_MENU_THEME_LIGHT)){
            pSub->CheckMenuRadioItem(ID_MENU_THEME_LIGHT,ID_MENU_THEME_DARK,
                (g_eQtTheme==QT_THEME_DARK)?ID_MENU_THEME_DARK:ID_MENU_THEME_LIGHT,MF_BYCOMMAND);
        }
    }
}

// ==================== CMyIconListCtrl 图标显示区 ====================
BEGIN_MESSAGE_MAP(CMyIconListCtrl, CListCtrl)
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_CAPTURECHANGED()                                            // 拖动中被夺捕获立即收尾 2026.10.27
    ON_WM_TIMER()                                                     // 自管 tooltip 计时 2026.10.23
    ON_WM_DROPFILES()
    ON_WM_ERASEBKGND()                                              // 暗主题底色 2026.10.22
    ON_NOTIFY_REFLECT(NM_CUSTOMDRAW, &CMyIconListCtrl::OnNMCustomdraw)
    ON_NOTIFY_REFLECT(LVN_GETINFOTIP, &CMyIconListCtrl::OnGetInfoTip)
    ON_NOTIFY_REFLECT(NM_RCLICK, &CMyIconListCtrl::OnRclick)
    ON_WM_INITMENUPOPUP()                                             // v1.0.160 右键菜单 owner=本控件：「最近打开」懒填充
END_MESSAGE_MAP()

CMyIconListCtrl::CMyIconListCtrl() {
    m_pOwner = NULL;
    m_iGroupIdx = -1;                               // 所属分组（创建时由 SetGroupIdx 指定）2026.10.26
    m_bDragging = FALSE;
    m_bDragCaptureLost = FALSE;                    // 拖动中捕获被夺标志 2026.10.27
    m_bDragEverLost = FALSE;                       // 本次拖动曾失捕（粘性）2026.10.27
    m_iDragItem = -1;
    m_iDropIndex = -1;
    m_iHoverItem = -1;
    m_bHoverTracked = FALSE;
    m_hwndTip = NULL;                               // 自绘 tooltip 窗（v1.0.134）2026.11.13
    m_iTipPendingItem = -1;
    m_bTipShown = FALSE;
    m_pntLastMouse = CPoint(-1, -1);                // tooltip 定位锚点：-1 表示尚无鼠标消息 2026.10.23
}

void CMyIconListCtrl::SetOwner(CQuickToolDlg* a_pOwner) {
    m_pOwner = a_pOwner;
}

// 记录所属分组索引（图标项回调都以"组+组内序"定位）2026.10.26
void CMyIconListCtrl::SetGroupIdx(int a_iIdx) {
    m_iGroupIdx = a_iIdx;
}

// 按图标矩形精确命中：LVM_SETICONSPACING 压缩网格后，项的空标签命中区
// 会盖住下一行图标导致点击串行，故只在图标自身矩形（含 4 像素容差）内判定 2026.10.20
int CMyIconListCtrl::IconHitTest(CPoint a_pnt) {
    if (!GetSafeHwnd()) return -1;
    CRect rcList;
    GetClientRect(&rcList);
    if (!rcList.PtInRect(a_pnt)) return -1;
    int iBest = -1;
    int iBestDist = INT_MAX;
    int iCount = GetItemCount();
    for (int i = 0; i < iCount; i++) {
        CRect rcIcon;
        if (!GetItemRect(i, &rcIcon, LVIR_ICON)) continue;
        if (rcIcon.PtInRect(a_pnt)) return i;       // 在图标矩形内直接命中
        // 矩形外的横/纵距离（在矩形内为 0）
        int iDx = (a_pnt.x < rcIcon.left) ? rcIcon.left - a_pnt.x : (a_pnt.x > rcIcon.right - 1 ? a_pnt.x - (rcIcon.right - 1) : 0);
        int iDy = (a_pnt.y < rcIcon.top) ? rcIcon.top - a_pnt.y : (a_pnt.y > rcIcon.bottom - 1 ? a_pnt.y - (rcIcon.bottom - 1) : 0);
        if (iDx > 4 || iDy > 4) continue;           // 距图标 4 像素外视为空白
        int iDist = iDx + iDy;
        if (iDist < iBestDist) {
            iBestDist = iDist;
            iBest = i;
        }
    }
    return iBest;
}

// 更新悬停项：索引变化时重绘新旧两项（浅蓝高亮由 NM_CUSTOMDRAW 绘制）；
// 重绘必须带擦除（TRUE），否则自绘的浅蓝背景像素不被清除导致移出后残留；
// 移出图标（a_iItem<0）时同时清除选中框，避免高亮框滞留 2026.10.20
void CMyIconListCtrl::SetHoverItem(int a_iItem) {
    if (m_iHoverItem == a_iItem) return;
    int iOld = m_iHoverItem;
    m_iHoverItem = a_iItem;
    if (m_iHoverItem < 0) SetItemState(-1, 0, LVIS_SELECTED);
    if (iOld >= 0) {
        CRect rcOld;
        if (GetItemRect(iOld, &rcOld, LVIR_BOUNDS)) InvalidateRect(&rcOld, TRUE);
    }
    if (m_iHoverItem >= 0) {
        CRect rcNew;
        if (GetItemRect(m_iHoverItem, &rcNew, LVIR_BOUNDS)) InvalidateRect(&rcNew, TRUE);
    }
}

// 清除悬停状态（列表重建后索引失效）2026.10.20
void CMyIconListCtrl::ResetHover() {
    m_iHoverItem = -1;
    m_bHoverTracked = FALSE;
    KillTimer(QT_ICON_TIP_TIMER);                  // 索引已失效，tooltip 一并撤下 2026.10.23
    m_iTipPendingItem = -1;
    HideIconTip();
}

// 应用 1pt 极小字体：列表不显示文字，仅为压缩空标签命中区高度，
// 防止上一项标签命中区盖住下一行图标导致点击串行 2026.10.20
void CMyIconListCtrl::ApplyTinyFont() {
    if (!GetSafeHwnd()) return;
    if (m_ftTiny.GetSafeHandle() == NULL) {
        NONCLIENTMETRICS ncm = { 0 };
        ncm.cbSize = sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
        LOGFONT lf = ncm.lfMessageFont;
        CClientDC dc(this);
        lf.lfHeight = -MulDiv(1, dc.GetDeviceCaps(LOGPIXELSY), 72);     // 1pt
        m_ftTiny.CreateFontIndirect(&lf);
    }
    SetFont(&m_ftTiny);
}

// Tooltip 放大到 11pt 系统消息字体并限宽换行（默认 infotip 字号太小看不清）2026.10.20
// ==================== v1.0.134 自绘 tooltip 窗（QTIconTip，同 Rust v2.0.68）====================
// 11pt 字体（首用创建；系统消息字体按 DPI 点制换算）
static HFONT QtIconTipFont() {
    static HFONT s_hft = NULL;
    if (s_hft == NULL) {
        NONCLIENTMETRICS ncm = { 0 };
        ncm.cbSize = sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
        LOGFONT lf = ncm.lfMessageFont;
        HDC hdcScrn = ::GetDC(NULL);
        lf.lfHeight = -MulDiv(11, ::GetDeviceCaps(hdcScrn, LOGPIXELSY), 72);
        ::ReleaseDC(NULL, hdcScrn);
        s_hft = ::CreateFontIndirect(&lf);
    }
    return s_hft;
}

// 自绘过程：多行文本+黄底黑框；HTTRANSPARENT 鼠标穿透；WM_ERASEBKGND 免底擦
static LRESULT CALLBACK QtIconTipProc(HWND a_hWnd, UINT a_uMsg, WPARAM a_wParam, LPARAM a_lParam) {
    switch (a_uMsg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = ::BeginPaint(a_hWnd, &ps);
        CRect rc;
        ::GetClientRect(a_hWnd, &rc);
        HPEN hFrame = ::CreatePen(PS_SOLID, 1, RGB(0, 0, 0));
        HPEN hOldP = (HPEN)::SelectObject(hdc, hFrame);
        HBRUSH hBrush = ::CreateSolidBrush(RGB(255, 255, 225));
        HBRUSH hOldB = (HBRUSH)::SelectObject(hdc, hBrush);
        ::Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
        ::SelectObject(hdc, hOldB);
        ::DeleteObject(hBrush);
        TCHAR szText[1024];
        int n = ::GetWindowText(a_hWnd, szText, _countof(szText));
        if (n > 0) {
            ::SetBkMode(hdc, TRANSPARENT);
            ::SetTextColor(hdc, RGB(0, 0, 0));
            HFONT hOldF = (HFONT)::SelectObject(hdc, QtIconTipFont());
            CRect rcT(rc.left + 6, rc.top + 4, rc.right - 6, rc.bottom - 4);
            ::DrawText(hdc, szText, n, &rcT, DT_LEFT | DT_TOP | DT_NOPREFIX | DT_WORDBREAK);
            ::SelectObject(hdc, hOldF);
        }
        ::SelectObject(hdc, hOldP);
        ::DeleteObject(hFrame);
        ::EndPaint(a_hWnd, &ps);
        return 0;
    }
    case WM_NCHITTEST:
        return HTTRANSPARENT;          // 鼠标穿透
    case WM_ERASEBKGND:
        return 1;                      // WM_PAINT 全幅自绘，免底擦闪烁
    }
    return ::DefWindowProc(a_hWnd, a_uMsg, a_wParam, a_lParam);
}

void CMyIconListCtrl::ApplyTipFont() {
    // v1.0.134 自绘 QTIconTip 后无原生 tooltip 字体面（保留空壳防调用点断裂）2026.11.13
}

// 自管 tracking tooltip 2026.10.23：本机窗口管控环境下 comctl 内建悬停管线被压制
// （LVS_EX_INFOTIP/字体/ALWAYSTIP 配置齐全但真实悬停不弹，且三路消息注入均无法驱动其
// 真实管线——tool 由 listview 真实悬停时才注册），改由自有悬停跟踪（悬停高亮同款管线，
// 实测在用户环境存活）+ 稳定计时后 TTM_TRACKACTIVATE 程序化直显：无悬停判定门槛、
// 无窗口激活门槛（点图标启动程序抢焦点后再悬停也能显示）
void CMyIconListCtrl::InitIconTip() {
    if (!GetSafeHwnd()) return;
    // v1.0.134 自绘 QTIconTip（同 Rust v2.0.68）：tooltips_class32 在实机被窗口管控
    // 工具针对（注入 LAYERED 致瞎/SHOW 拦截，用户「闪都没有闪」实害，三代修补无效）
    // ——改完全自控自绘窗：注册类+WM_PAINT 多行文本+直显直隐，无 TTM 状态机/无注入面
    if (m_hwndTip == NULL) {
        static BOOL s_bReg = FALSE;
        if (!s_bReg) {
            WNDCLASS wc = { 0 };
            wc.lpfnWndProc = ::DefWindowProc;         // 过程由 SubclassWindow 换成 QtIconTipProc
            wc.hInstance = AfxGetInstanceHandle();
            wc.lpszClassName = _T("QTIconTip");
            wc.hCursor = ::LoadCursor(NULL, IDC_ARROW);
            s_bReg = (::RegisterClass(&wc) != 0 || ::GetClassInfo(AfxGetInstanceHandle(), _T("QTIconTip"), &wc) != 0);
        }
        // owner 必须是顶层窗（列表自身是子窗——popup 挂子窗 parent 显示态机异常：
        // SetWindowPos(SWP_SHOWWINDOW) 定位成功但 WS_VISIBLE 不落地，实测 vis=0）
        HWND hOwner = ::GetAncestor(m_hWnd, GA_ROOT);
        if (hOwner == NULL) hOwner = m_hWnd;
        m_hwndTip = ::CreateWindowEx(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            _T("QTIconTip"), _T(""), WS_POPUP, 0, 0, 0, 0,
            hOwner, NULL, AfxGetInstanceHandle(), NULL);
        if (m_hwndTip != NULL) {
            ::SetWindowLongPtr(m_hwndTip, GWLP_WNDPROC, (LONG_PTR)QtIconTipProc);  // 自绘过程
        }
    }
    m_bTipShown = FALSE;
    m_iTipPendingItem = -1;
}

// 显示指定项 tooltip：tracking 直显，以鼠标为锚（光标右下，贴屏幕缘翻内侧/上方）2026.10.23
void CMyIconListCtrl::ShowIconTip(int a_iItem) {
    if (m_hwndTip == NULL || !m_pOwner || a_iItem < 0) return;
    CString sTip = m_pOwner->GetIconTip(m_iGroupIdx, a_iItem);
    if (sTip.IsEmpty()) return;
    CRect rcIcon;
    if (!GetItemRect(a_iItem, &rcIcon, LVIR_ICON)) return;
    // 固定缓冲写入（指针永不变语义保留；自绘窗文本经 SetWindowText 传递）
    int iCopy = sTip.GetLength() < (int)(_countof(m_szTipText) - 1) ? sTip.GetLength() : (int)(_countof(m_szTipText) - 1);
    if (iCopy > 0) memcpy(m_szTipText, (LPCTSTR)sTip, iCopy * sizeof(TCHAR));
    m_szTipText[iCopy] = _T('\0');
    ::SetWindowText(m_hwndTip, m_szTipText);
    // 估算尺寸（宽=最长行 11pt≈7px/符 CJK≈14 钳 60..420；高=行数×19+10；与 Rust v2.0.68 同源）
    int iMaxW = 0, iRows = 0;
    LPTSTR p = m_szTipText;
    while (*p) {
        LPTSTR q = p;
        while (*q && *q != _T('\r') && *q != _T('\n')) q++;

        int iW = 0;
        for (LPTSTR c = p; c < q; c++) iW += (*c > 0x2E7F) ? 14 : 7;
        if (iW > iMaxW) iMaxW = iW;
        iRows++;
        p = (*q) ? q + 1 : q;
        while (*p == _T('\r') || *p == _T('\n')) p++;

    }
    if (iRows == 0) iRows = 1;
    int iTw = iMaxW + 16;  if (iTw < 60) iTw = 60;   if (iTw > QT_ICON_TIP_EST_W) iTw = QT_ICON_TIP_EST_W;
    // v1.0.136 高度按 DT_CALCRECT 实测（含 420 限宽内 DT_WORDBREAK 自动折行——旧
    // 「CRLF 行数×19」不计折行，长路径高度不足文本被裁，用户「内容较多需自动改高度」）
    int iTh = iRows * 19 + 10;
    {
        HDC hdcCalc = ::GetDC(NULL);
        if (hdcCalc) {
            HFONT hOldF = (HFONT)::SelectObject(hdcCalc, QtIconTipFont());
            CRect rcCalc(0, 0, iTw - 12, 0);
            ::DrawText(hdcCalc, m_szTipText, iCopy, &rcCalc,
                DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_LEFT | DT_TOP);
            ::SelectObject(hdcCalc, hOldF);
            ::ReleaseDC(NULL, hdcCalc);
            if (rcCalc.Height() > 0) iTh = rcCalc.Height() + 8;
            if (iTh < 30) iTh = 30;
        }
    }
    // 锚点：最近鼠标位置（客户→屏幕）；无鼠标消息时取真实光标
    CPoint pntAnchor(-1, -1);
    if (m_pntLastMouse.x >= 0 && m_pntLastMouse.y >= 0) {
        pntAnchor = m_pntLastMouse;
        ClientToScreen(&pntAnchor);
    } else {
        GetCursorPos(&pntAnchor);
    }
    int iScrnW = GetSystemMetrics(SM_CXSCREEN);
    int iScrnH = GetSystemMetrics(SM_CYSCREEN);
    int iX = pntAnchor.x + 16;
    int iY = pntAnchor.y + 20;
    if (iX + iTw > iScrnW - 4) iX = pntAnchor.x - 12 - iTw;   // 右侧放不下翻左侧
    if (iY + iTh > iScrnH - 4) iY = pntAnchor.y - 8 - iTh;    // 底部放不下翻上方
    if (iX < 4) iX = 4;
    if (iY < 4) iY = 4;
    // 直显（v1.0.134 实测修正）：C++ 下 SetWindowPos(SWP_SHOWWINDOW) 对未显示 popup
    // 不落地 WS_VISIBLE（定位成功但 vis=0，二分取证；Rust 同参数正常）——改两步：
    // 先定位+尺寸+置顶，再 ShowWindow(SW_SHOWNOACTIVATE) 显式显示（外部实测有效）
    ::SetWindowPos(m_hwndTip, HWND_TOPMOST, iX, iY, iTw, iTh, SWP_NOACTIVATE);
    ::ShowWindow(m_hwndTip, SW_SHOWNOACTIVATE);
    ::InvalidateRect(m_hwndTip, NULL, TRUE);
    m_bTipShown = TRUE;
}

// 隐藏 tooltip（鼠标离开/按下/拖动/列表重建时调用）2026.10.23
void CMyIconListCtrl::HideIconTip() {
    if (m_hwndTip == NULL) return;
    // v1.0.134 自绘直控：SW_HIDE 即隐藏；后续 show 由 SetWindowPos(SWP_SHOWWINDOW) 重新亮出
    m_bTipShown = FALSE;
    ::ShowWindow(m_hwndTip, SW_HIDE);
}

// 外部收口：撤未到点计时+隐藏 tooltip 并清待显项（贴边收缩统一收口用，不销毁窗——
// 限频跳过重建时列表仍活，下次悬停需继续复用本窗直显）2026.11.17
void CMyIconListCtrl::ForceTipHide() {
    KillTimer(QT_ICON_TIP_TIMER);
    m_iTipPendingItem = -1;
    HideIconTip();
}

// 隐藏+销毁自管 tooltip 窗并复位句柄：QTIconTip 是 owner=主窗的 WS_POPUP，不是列表
// 子窗——列表 DestroyWindow 不带走它，句柄随 C++ 对象 delete 而丢失。不显式销毁则
// 每次收缩重建（ResetIconGroupsHidden）泄漏 N 个 popup；且若销毁时刻窗处显示态，
// 主窗 SW_HIDE 仅连带隐藏（逻辑可见），主窗再展开时系统自动恢复其显示——孤儿窗
// 永久浮屏且无任何代码能再隐藏（用户「tooltip 一直在屏上无法关闭」根因）2026.11.17
void CMyIconListCtrl::DestroyTipWindow() {
    KillTimer(QT_ICON_TIP_TIMER);
    m_iTipPendingItem = -1;
    m_bTipShown = FALSE;
    if (m_hwndTip != NULL) {
        ::ShowWindow(m_hwndTip, SW_HIDE);          // 先清 WS_VISIBLE：防主窗隐藏/展开周期把显示态连带隐藏后复活
        ::DestroyWindow(m_hwndTip);
        m_hwndTip = NULL;
    }
}

// ==================== 拖影窗 QtDragGhost ====================
// ImageList_Drag 拖影像画在桌面层，被本程序 TOPMOST 面板（每拍重申带内最前）整面
// 遮住——树/图标区拖动全程光标在面板内，拖起来看不见图标（用户：「都不知道
// 正在拖拽」）。改自建 WS_EX_TOPMOST|LAYERED 窗以 UpdateLayeredWindow 显示被拖项
// HICON（逐像素 α、真实抓取热点），拖动期间始终浮于面板之上贴光标走；
// 树/图标列表/窗口列表四处拖拽共用 Begin/Move/End 三入口 2026.11.09
static const TCHAR QT_DRAGGHOST_CLASS[] = _T("QtDragGhostWnd");
static HWND  g_hDragGhost = NULL;            // 拖影窗（进程内唯一，隐藏复用）
static HICON g_hDragGhostIcon = NULL;        // 当前显示的图标（Begin 接管，End 销毁）
static CPoint g_pntDragGhostHot(8, 8);       // 抓取热点（图标内贴光标的点）
static void QtDragGhostEnd();                // 前置声明（Begin 失败路径先行调用）

// 拖影像内容绘制：UpdateLayeredWindow per-pixel Alpha（premultiplied ARGB，2026.11.10
// 重试 v1.0.120 的 ULW 方案：先 ShowWindow 建立分层表面再 ULW——上次「窗口未显示即 ULW」
// 是 gle=31 嫌疑；图标经 QtEnsureIconAlpha 修复伪 32bpp 后 GetDIBits 取真 ARGB→预乘上屏，
// 半透明像素不再被 colorkey 底色污染。ULW 失败回落 LWA_COLORKEY（保显示优先）
static BOOL QtDragGhostPaint(CPoint a_pntScreen) {
    if (!g_hDragGhost || !g_hDragGhostIcon) return FALSE;
    ::ShowWindow(g_hDragGhost, SW_SHOWNOACTIVATE);           // 先显示建立 DWM 分层表面
    BOOL bOK = FALSE;
    ICONINFO ii;
    memset(&ii, 0, sizeof(ii));
    if (::GetIconInfo(g_hDragGhostIcon, &ii)) {
        HDC hdcScreen = ::GetDC(NULL);
        do {
            BITMAP bm;
            if (!ii.hbmColor || !::GetObject(ii.hbmColor, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) break;
            int cx = bm.bmWidth, cy = (bm.bmHeight < 0) ? -bm.bmHeight : bm.bmHeight;
            BITMAPINFO bi;
            memset(&bi, 0, sizeof(bi));
            bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bi.bmiHeader.biWidth = cx;
            bi.bmiHeader.biHeight = -cy;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            void* pvBits = NULL;
            HBITMAP hbm = ::CreateDIBSection(hdcScreen, &bi, DIB_RGB_COLORS, &pvBits, NULL, 0);
            if (!hbm || !pvBits) { ::DeleteObject(hbm); break; }
            HDC hdcMem = ::CreateCompatibleDC(hdcScreen);
            HBITMAP hbmOld = (HBITMAP)::SelectObject(hdcMem, hbm);
            DWORD* aPix = (DWORD*)pvBits;
            if (::GetDIBits(hdcMem, ii.hbmColor, 0, cy, aPix, &bi, DIB_RGB_COLORS) == cy) {
                BOOL bHasAlpha = FALSE;
                for (int k = 0; k < cx * cy; k++) { if ((aPix[k] & 0xFF000000) != 0) { bHasAlpha = TRUE; break; } }
                if (!bHasAlpha) {                    // 伪 32bpp：全不透明（拖影像调用方已修复，双保险）
                    for (int k = 0; k < cx * cy; k++) aPix[k] |= 0xFF000000;
                }
                for (int k = 0; k < cx * cy; k++) {  // 预乘（ULW AC_SRC_ALPHA 要求）
                    BYTE byA = (BYTE)(aPix[k] >> 24);
                    BYTE byR = (BYTE)(((aPix[k] >> 16) & 0xFF) * byA / 255);
                    BYTE byG = (BYTE)(((aPix[k] >> 8) & 0xFF) * byA / 255);
                    BYTE byB = (BYTE)((aPix[k] & 0xFF) * byA / 255);
                    aPix[k] = ((DWORD)byA << 24) | ((DWORD)byR << 16) | ((DWORD)byG << 8) | byB;
                }
                ::SelectObject(hdcMem, hbmOld);
                SIZE size = { cx, cy };
                POINT ptSrc = { 0, 0 };
                POINT ptDst = { a_pntScreen.x - g_pntDragGhostHot.x, a_pntScreen.y - g_pntDragGhostHot.y };
                BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
                bOK = ::UpdateLayeredWindow(g_hDragGhost, hdcScreen, &ptDst, &size, hdcMem, &ptSrc, 0, &bf, ULW_ALPHA);
                if (!bOK) QtEdgeBarLog(_T("DRAGGHOST ULW fail gle=%u (fallback colorkey)"), ::GetLastError());
            } else {
                ::SelectObject(hdcMem, hbmOld);
            }
            ::DeleteObject(hbm);
            ::DeleteDC(hdcMem);
        } while (0);
        ::ReleaseDC(NULL, hdcScreen);
        if (ii.hbmColor) ::DeleteObject(ii.hbmColor);
        if (ii.hbmMask) ::DeleteObject(ii.hbmMask);
    }
    if (bOK) {
        ::SetWindowPos(g_hDragGhost, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return TRUE;
    }
    // 回落：LWA_COLORKEY + DrawIconEx（保显示优先；半透明像素有轻微底色边）
    if (!::SetLayeredWindowAttributes(g_hDragGhost, RGB(1,0,1), 0, LWA_COLORKEY)) return FALSE;
    HDC hdc = ::GetDC(g_hDragGhost);
    RECT rc = { 0, 0, 16, 16 };
    HBRUSH hbr = ::CreateSolidBrush(RGB(1,0,1));
    ::FillRect(hdc, &rc, hbr);
    ::DeleteObject(hbr);
    ::DrawIconEx(hdc, 0, 0, g_hDragGhostIcon, 16, 16, 0, NULL, DI_NORMAL);
    ::ReleaseDC(g_hDragGhost, hdc);
    return ::SetWindowPos(g_hDragGhost, HWND_TOPMOST,
        a_pntScreen.x - g_pntDragGhostHot.x, a_pntScreen.y - g_pntDragGhostHot.y,
        0, 0, SWP_NOSIZE | SWP_NOACTIVATE) != 0;
}

static BOOL QtDragGhostEnsureClass() {
    static BOOL s_bDone = FALSE;
    if (s_bDone) return TRUE;
    WNDCLASS wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = ::DefWindowProc;
    wc.hInstance = AfxGetInstanceHandle();
    wc.lpszClassName = QT_DRAGGHOST_CLASS;
    s_bDone = (::RegisterClass(&wc) != 0 || ::GetClassInfo(AfxGetInstanceHandle(), QT_DRAGGHOST_CLASS, &wc));
    return s_bDone;
}

// 开始显示拖影像（接管 hIconTake 所有权；hot=图标内贴光标的点）
static BOOL QtDragGhostBegin(HICON hIconTake, int a_iHotX, int a_iHotY, CPoint a_pntScreen) {
    if (!hIconTake) return FALSE;
    QtDragGhostEnd();                            // 防异常残留（先清上一轮）
    if (!QtDragGhostEnsureClass()) { ::DestroyIcon(hIconTake); return FALSE; }
    if (!g_hDragGhost) {
        g_hDragGhost = ::CreateWindowEx(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
            QT_DRAGGHOST_CLASS, _T(""), WS_POPUP, 0, 0, 16, 16, NULL, NULL, AfxGetInstanceHandle(), NULL);
        if (!g_hDragGhost) { ::DestroyIcon(hIconTake); return FALSE; }
    }
    g_hDragGhostIcon = hIconTake;
    g_pntDragGhostHot = CPoint(a_iHotX, a_iHotY);
    if (!QtDragGhostPaint(a_pntScreen)) {        // ULW 与 colorkey 兜底全失败：不残留半套状态
        QtDragGhostEnd();
        return FALSE;
    }
    return TRUE;
}

// 拖影像跟随光标（面板置顶维护每拍也在重申，这里同步重申防被压）
static BOOL QtDragGhostMove(CPoint a_pntScreen) {
    if (!g_hDragGhost || !g_hDragGhostIcon) return FALSE;
    return ::SetWindowPos(g_hDragGhost, HWND_TOPMOST,
        a_pntScreen.x - g_pntDragGhostHot.x, a_pntScreen.y - g_pntDragGhostHot.y,
        0, 0, SWP_NOSIZE | SWP_NOACTIVATE) != 0;
}

// 收尾（幂等）：隐藏拖影窗+销毁图标；窗对象保留复用，进程退出随行回收
static void QtDragGhostEnd() {
    if (g_hDragGhost) ::ShowWindow(g_hDragGhost, SW_HIDE);
    if (g_hDragGhostIcon) { ::DestroyIcon(g_hDragGhostIcon); g_hDragGhostIcon = NULL; }
}

HICON CMyIconListCtrl::ExtractDragIcon(int a_iItem) {
    QT_ICON_GROUP* pGroup = m_pOwner ? m_pOwner->GetIconGroup(m_iGroupIdx) : NULL;
    if (!pGroup || !pGroup->pImgs) return NULL;
    if (a_iItem < 0 || a_iItem >= pGroup->aImgs.GetSize()) return NULL;
    return pGroup->pImgs->ExtractIcon((int)pGroup->aImgs[a_iItem]);   // 调用方接管（拖影窗 End 销毁）
}

// 定时器：QT_ICON_TIP_TIMER 悬停稳定计时到点显示 tooltip；QT_ICON_DRAG_TIMER 拖动看护兜底
//（捕获被夺期间以真实光标位置继续驱动拖动，物理左键抬起就地落点收尾）2026.10.23/10.27
void CMyIconListCtrl::OnTimer(UINT_PTR nIDEvent) {
    if (nIDEvent == QT_ICON_TIP_TIMER) {
        KillTimer(QT_ICON_TIP_TIMER);
        if (m_iTipPendingItem >= 0 && m_iTipPendingItem < GetItemCount()) {
            ShowIconTip(m_iTipPendingItem);
        }
        return;
    }
    if (nIDEvent == QT_ICON_DRAG_TIMER) {
        if (!m_bDragging) {                        // 拖动已结束：撤看护
            KillTimer(QT_ICON_DRAG_TIMER);
            return;
        }
        // 捕获从未被夺：消息驱动为主，无事可做（合成消息驱动的拖拽同样在此挡住，
        // 不会被"物理键未按下"误判收尾）2026.10.27
        if (!m_bDragEverLost) return;
        if (GetCapture() == this) {                // 期间已收回捕获：回归消息驱动
            m_bDragCaptureLost = FALSE;
            // 抬起消息可能在捕获瞬断间隙被别窗吃掉（实机跨组拖动常见）：曾失捕+
            // 物理左键已抬起 → 按当前光标落点就地收尾，否则拖动悬挂跟随鼠标、
            // 松手永远不落点（表现为"拖到别的分组放下无效"）2026.10.27
            if (GetKeyState(VK_LBUTTON) >= 0) {
                CPoint pnt(-1, -1);
                if (!GetCursorPos(&pnt)) pnt = m_pntLastMouse;
                ScreenToClient(&pnt);
                FinishDrag(TRUE, pnt);
            }
            return;
        }
        SetCapture();                              // 尝试收回捕获
        if (GetCapture() == this) {
            m_bDragCaptureLost = FALSE;
            return;
        }
        CPoint pnt(-1, -1);
        if (!GetCursorPos(&pnt)) return;           // 兜底驱动取真实光标位置
        ScreenToClient(&pnt);
        if (GetKeyState(VK_LBUTTON) >= 0) {        // 失捕期间物理左键已抬起：就地落点收尾
            FinishDrag(TRUE, pnt);
            return;
        }
        DragTrackPoint(pnt);                       // 仍按住：以真实光标位置继续驱动拖动
        return;
    }
    CListCtrl::OnTimer(nIDEvent);
}

// 鼠标离开图标区：清除悬停高亮与选中残留（SetHoverItem(-1) 内一并清选中）2026.10.20
void CMyIconListCtrl::OnMouseLeave() {
    // 2026.11.13 伪 LEAVE 复核（同 Rust v2.0.66，「tooltip 无法显示」治本）：实机取证
    // 真实悬停时 HEAL 摇窗每拍改窗样式→系统对子窗补发 WM_MOUSELEAVE——光标物理仍
    // 在窗上也被判离席，tooltip/hover 即被清且光标静止后永不复显（用户所见「不出」）。
    // 先读真实光标，仍在窗客户区内=伪影：忽略本次 LEAVE 并重新武装
    // TrackMouseEvent（真实离席时系统会再次投递），悬停态与 tooltip 均保持
    CPoint pntCursor;
    if (GetCursorPos(&pntCursor)) {
        ScreenToClient(&pntCursor);
        CRect rcClient;
        GetClientRect(&rcClient);
        if (rcClient.PtInRect(pntCursor)) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
            if (_TrackMouseEvent(&tme)) {
                m_bHoverTracked = TRUE;
                return;                                // 伪影吞掉：悬停态保持
            }
        }
    }
    m_bHoverTracked = FALSE;
    SetHoverItem(-1);
    KillTimer(QT_ICON_TIP_TIMER);                  // 真离席：弃未到点的 tooltip 计时 2026.10.23
    m_iTipPendingItem = -1;
    HideIconTip();
}

// 暗主题图标区底色为深灰蓝（系统默认白底刺眼且与主窗不符）；亮主题走系统白底 2026.10.22
BOOL CMyIconListCtrl::OnEraseBkgnd(CDC* pDC) {
    if (g_eQtTheme == QT_THEME_DARK) {
        CRect rc;
        GetClientRect(&rc);
        pDC->FillSolidRect(rc, QtColors().crCtrlBk);
        return TRUE;
    }
    return CListCtrl::OnEraseBkgnd(pDC);
}

// 悬停高亮自绘：悬停项图标下画圆角背景（颜色随主题：亮=浅蓝，暗=蓝灰）2026.10.20/10.22
void CMyIconListCtrl::OnNMCustomdraw(NMHDR* pNMHDR, LRESULT* pResult) {
    LPNMLVCUSTOMDRAW pLVCD = (LPNMLVCUSTOMDRAW)pNMHDR;
    *pResult = 0;
    if (pLVCD->nmcd.dwDrawStage == CDDS_PREPAINT) {
        *pResult = CDRF_NOTIFYITEMDRAW;
        return;
    }
    if (pLVCD->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
        int iItem = (int)pLVCD->nmcd.dwItemSpec;
        if (iItem == m_iHoverItem && m_iHoverItem >= 0) {
            CDC* pDC = CDC::FromHandle(pLVCD->nmcd.hdc);
            CRect rcIcon;
            if (GetItemRect(iItem, &rcIcon, LVIR_ICON)) {
                // 2026.11.13 高亮背景改图标区域中心±11（22x22：16x16 图标每边外扩 3px，
                // 同 Rust v2.0.61/63 像素基准）——LVIR_ICON 返回 24x20 含 padding，原
                // InflateRect(3,3)=30x26 比图标大一圈且随 padding 偏心（用户观察「背景
                // 与图标不对齐」）
                int iCx = (rcIcon.left + rcIcon.right) / 2;
                int iCy = (rcIcon.top + rcIcon.bottom) / 2;
                rcIcon.SetRect(iCx - 11, iCy - 11, iCx + 11, iCy + 11);
                CBrush brush(QtColors().crIconHot);
                CBrush* pOld = pDC->SelectObject(&brush);
                CPen pen(PS_NULL, 0, RGB(0, 0, 0));
                CPen* pOldPen = pDC->SelectObject(&pen);
                pDC->RoundRect(&rcIcon, CPoint(4, 4));
                pDC->SelectObject(pOld);
                pDC->SelectObject(pOldPen);
            }
            // 图标之后仍需系统画图标本身
            *pResult = CDRF_NOTIFYPOSTPAINT;
            return;
        }
        *pResult = CDRF_DODEFAULT;
        return;
    }
    if (pLVCD->nmcd.dwDrawStage == CDDS_ITEMPOSTPAINT) {
        *pResult = CDRF_DODEFAULT;
        return;
    }
}

// 记录按下位置与项索引（供拖动排序判定）；命中按图标矩形判定 2026.10.20
// 不调基类：原生 OnLButtonDown 内部 DragDetect 会泵走原地抬起时的 WM_LBUTTONUP，
// 导致单击启动收不到抬起消息；选中/焦点由下面 SetItemState 全权完成 2026.10.21
void CMyIconListCtrl::OnLButtonDown(UINT nFlags, CPoint point) {
    m_iDragItem = -1;
    m_iDropIndex = -1;
    KillTimer(QT_ICON_TIP_TIMER);                  // 按下即撤 tooltip（避免与启动/拖动叠加）2026.10.23
    m_iTipPendingItem = -1;
    HideIconTip();
    int iIndex = IconHitTest(point);
    if (iIndex >= 0) {
        m_iDragItem = iIndex;
        m_pntDragPoint = point;
        // 先整体清除再精确选中图标命中的项，保证唯一（基类按空标签区命中可能选错相邻项）2026.10.20
        SetItemState(-1, 0, LVIS_SELECTED);
        SetItemState(iIndex, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    } else {
        // 点在空白处清除系统选中，避免残留选中态误导
        SetItemState(-1, 0, LVIS_SELECTED);
    }
}

// 拖动排序：按下后移动超过 4 像素开始拖动；非拖动时跟踪悬停项 2026.10.20
void CMyIconListCtrl::OnMouseMove(UINT nFlags, CPoint point) {
    m_pntLastMouse = point;                         // 记录鼠标锚点（tooltip 以光标为锚定位）2026.10.23
    if (!m_bDragging) {
        // 悬停跟踪：命中测试更新高亮 2026.10.20
        if (!m_bHoverTracked) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
            if (_TrackMouseEvent(&tme)) m_bHoverTracked = TRUE;
        }
        // v1.0.136 hover 命中放宽到整格（HitTest；同 tooltip 命中一致，用户「经常无法
        // 显示 Hover 效果」根因=IconHitTest 仅 16x16+4px）；高亮绘制仍图标中心 22x22、
        // 单击启动仍按图标矩形（OnLButtonDown/Up 的 IconHitTest 不动）
        int iHover = HitTest(point);
        SetHoverItem(iHover);
        // 自管 tooltip：悬停项变化即重起稳定计时（同项内微动不重置，防抖不触发）2026.10.23
        if (iHover != m_iTipPendingItem) {
            m_iTipPendingItem = iHover;
            KillTimer(QT_ICON_TIP_TIMER);
            HideIconTip();
            // 2026.11.13 同步直显（废 TIP_DELAY 悬停计时，同 Rust v2.0.65）：本机窗口
            // 管控工具注入 LAYERED 触发主窗每拍 HEAL 摇窗风格、系统对子窗补发
            // WM_MOUSELEAVE 风暴，timer 武装后 ~7ms 即被 KillTimer 永不到点，
            // 500/400/150/0ms 四代延时皆永不显示（实机 TIPTRACE 取证）——进新项当拍
            // 直接显示，无定时器可竞态
            if (iHover >= 0) ShowIconTip(iHover);
        }
        if ((nFlags & MK_LBUTTON) && m_iDragItem >= 0) {
            CSize szDrag = point - m_pntDragPoint;
            if (abs(szDrag.cx) > 4 || abs(szDrag.cy) > 4) {
                // 拖动反馈改 QtDragGhost 拖影窗（TOPMOST 分层窗浮于面板之上，真实抓取热点）——
                // 原 ImageList_Drag 桌面层影像被 TOPMOST 面板整面遮住，拖起来什么都看不见
                // （热点按按下点 m_pntDragPoint 计，非当前 move 点）2026.11.09
                CRect rcIcon;
                int iHotX = 8, iHotY = 8;                       // 取矩形失败兜底：图标中心
                if (GetItemRect(m_iDragItem, &rcIcon, LVIR_ICON)) {
                    iHotX = m_pntDragPoint.x - rcIcon.left;
                    iHotY = m_pntDragPoint.y - rcIcon.top;
                }
                if (iHotX < 0) iHotX = 0;
                if (iHotX > 15) iHotX = 15;
                if (iHotY < 0) iHotY = 0;
                if (iHotY > 15) iHotY = 15;
                HICON hIcon = ExtractDragIcon(m_iDragItem);
                if (hIcon) {
                    CPoint pntScreen = point;
                    ClientToScreen(&pntScreen);
                    if (QtDragGhostBegin(hIcon, iHotX, iHotY, pntScreen)) {
                        SetCapture();
                        m_bDragging = TRUE;
                        m_bDragCaptureLost = FALSE;
                        m_bDragEverLost = FALSE;
                        m_iDropIndex = -1;
                        // 掐灭拖动打断源：拖动期间原生 tooltip 整体停用（收尾恢复）——其
                        // 悬停激活会抢占鼠标捕获，曾致拖拽中光标一碰图标即被整体取消。
                        // v1.0.55 起停用范围扩为全部分组+树：跨组拖动时真实光标扫过目标组
                        // 图标，目标组的内建 tooltip 同样会夺捕获（实机表现为"从甲组拖到
                        // 乙组失效"，消息级测试驱动源列表复现不了）2026.10.27
                        if (m_pOwner) m_pOwner->SetAllGroupTooltips(FALSE);
                        SetTimer(QT_ICON_DRAG_TIMER, QT_ICON_DRAG_TICK, NULL);   // 看护兜底 2026.10.27
                        KillTimer(QT_ICON_TIP_TIMER);  // 进入拖动排序，tooltip 撤下 2026.10.23
                        m_iTipPendingItem = -1;
                        HideIconTip();
                    } else {
                        ::DestroyIcon(hIcon);      // Begin 失败：图标自收（无影像继续拖，功能优先）
                    }
                }
            }
        }
        // 不转发基类（v1.0.60 起）：悬停高亮/命中/tooltip 全部自管（上方代码已完备，
        // OnLButtonDown 早即不调基类），原生热跟踪/内建 tooltip 在本列表无任何用途 2026.10.28
        return;
    }

    // 拖动中：跟随鼠标并检测落点；同样不调基类（理由同上）2026.10.27
    DragTrackPoint(point);
}

// 拖动跟踪（消息驱动与看护兜底共用）：拖影窗贴光标、按图标矩形更新落点、
// 本组空白处探跨组目标并切换光标；悬停树控件文件夹节点时高亮为反向拖放目标
//（图标拖入树移动文件）2026.10.27
void CMyIconListCtrl::DragTrackPoint(CPoint a_pntClient) {
    if (!m_bDragging) return;
    CPoint pntScreen = a_pntClient;
    ClientToScreen(&pntScreen);
    QtDragGhostMove(pntScreen);                     // 拖影窗跟随（TOPMOST，2026.11.09）
    // 树目标探测优先：命中文件夹节点即高亮（树文件夹=移动放下目标）2026.10.27
    HTREEITEM hFolder = NULL;
    if (m_pOwner && m_pOwner->HitTreeFolderDrop(pntScreen, hFolder)) {
        m_iDropIndex = -1;                          // 清图标落点态（树目标优先）
        m_pOwner->SetTreeDropHighlight(hFolder);
        CToolTipCtrl* pTipTree = m_pOwner->m_tvwFolder.GetToolTips();   // 树 tooltip 临时停用防抢捕获
        if (pTipTree && pTipTree->GetSafeHwnd()) pTipTree->Activate(FALSE);
        SetCursor(LoadCursor(NULL, IDC_ARROW));
        return;
    }
    if (m_pOwner) m_pOwner->SetTreeDropHighlight(NULL); // 离开树即清高亮
    int iHover = IconHitTest(a_pntClient);          // 与点击命中一致，按图标矩形判定 2026.10.20
    m_iDropIndex = (iHover >= 0 && iHover != m_iDragItem) ? iHover : -1;
    // 跨组拖放：拖出本组列表落到其它分组区域内也算有效目标（空白=追加到组尾）2026.10.26
    BOOL bCrossOK = FALSE;
    if (m_iDropIndex < 0 && m_pOwner) {
        int iGroup = -1, iIdx = -1;
        if (m_pOwner->ResolveIconDropTarget(pntScreen, iGroup, iIdx) && iGroup != m_iGroupIdx) bCrossOK = TRUE;
    }
    SetCursor(LoadCursor(NULL, (m_iDropIndex >= 0 || bCrossOK) ? IDC_ARROW : IDC_NO));
}

// 拖动收尾统一入口（OnLButtonUp/OnCaptureChanged/看护定时器共用）：
// a_bDrop=FALSE 仅收反馈不落点；a_bDrop=TRUE 按 m_iDropIndex/屏幕点执行换位或跨组移动 2026.10.27
void CMyIconListCtrl::FinishDrag(BOOL a_bDrop, CPoint a_pntClient) {
    if (!m_bDragging) return;                       // 幂等：重复收尾直接忽略
    KillTimer(QT_ICON_DRAG_TIMER);
    QtDragGhostEnd();                               // 收拖影像（TOPMOST 拖影窗，幂等）2026.11.09
    if (m_pOwner) m_pOwner->SetAllGroupTooltips(TRUE);  // 恢复拖动期间停用的全部原生 tooltip 2026.10.27
    // 先收态再放捕获：ReleaseCapture 会同步派发 WM_CAPTURECHANGED，
    // OnCaptureChanged 不得抢先清掉本次拖放的落点信息 2026.10.27
    int iFrom = m_iDragItem;
    int iDrop = m_iDropIndex;
    m_bDragging = FALSE;
    m_bDragCaptureLost = FALSE;
    m_bDragEverLost = FALSE;
    m_iDragItem = -1;
    m_iDropIndex = -1;
    if (GetCapture() == this) ReleaseCapture();
    if (!a_bDrop || !m_pOwner || iFrom < 0) {
        if (m_pOwner) m_pOwner->SetTreeDropHighlight(NULL);   // 所有收尾路径统一清树高亮 2026.10.27
        return;
    }
    // 放到树文件夹：图标项复制到该文件夹（v1.0.167 落点名=目标可执行文件文件名；
    // v1.0.165 复制语义：原件/条目保留）
    CPoint pntScreen = a_pntClient;
    ClientToScreen(&pntScreen);
    HTREEITEM hFolder = NULL;
    if (m_pOwner->HitTreeFolderDrop(pntScreen, hFolder)) {
        m_pOwner->SetTreeDropHighlight(NULL);
        m_pOwner->CopyIconItemToTree(m_iGroupIdx, iFrom, hFolder);
        return;
    }
    m_pOwner->SetTreeDropHighlight(NULL);           // 未落到树上：清残留高亮 2026.10.27
    if (iDrop >= 0 && iDrop != iFrom) {
        m_pOwner->MoveIconItem(m_iGroupIdx, iFrom, m_iGroupIdx, iDrop);      // 组内换位
    } else if (iDrop < 0) {
        // 拖到本组列表之外：若落在其它分组区域内则跨组移动（空白=追加到组尾）2026.10.26
        CPoint pntScreen = a_pntClient;
        ClientToScreen(&pntScreen);
        int iGroup = -1, iIdx = -1;
        if (m_pOwner->ResolveIconDropTarget(pntScreen, iGroup, iIdx) && iGroup != m_iGroupIdx) {
            m_pOwner->MoveIconItem(m_iGroupIdx, iFrom, iGroup, iIdx);
        }
    }
}

// 单击打开：按下后未构成拖动（移动 <4 像素）且抬起仍命中同一图标时运行；
// 启动放在抬起而非按下，避免想拖动排序时误启动 2026.10.20
void CMyIconListCtrl::OnLButtonUp(UINT nFlags, CPoint point) {
    if (m_bDragging) {
        // 伪抬起复核：物理左键仍按住（合成/异常注入的 WM_LBUTTONUP）→ 忽略，
        // 拖动继续，由真实抬起消息或看护定时器收尾 2026.10.27
        if (GetKeyState(VK_LBUTTON) < 0) return;
        FinishDrag(TRUE, point);                    // 正常抬起：带落点收尾 2026.10.27
        return;
    }
    // 快速二次按下会以 WM_LBUTTONDBLCLK 到达（不经过 OnLButtonDown），m_iDragItem 已清，不会二次启动；
    // 启动延迟到对话框消息处理（PostMessage），先清 m_iDragItem 防重入二次启动 2026.10.20
    int iDown = m_iDragItem;
    int iUpHit = IconHitTest(point);
    if (iDown >= 0 && m_pOwner && iUpHit == iDown) {
        m_pOwner->PostMessage(WM_ICONBAR_LAUNCH, (WPARAM)MAKELONG(iUpHit, m_iGroupIdx), 0);   // wParam=组|项 2026.10.26
    }
    m_iDragItem = -1;
}

// 拖动中鼠标捕获被夺：物理左键仍按住时不终止拖动（此前任何瞬时捕获易手都会整体
// 取消拖动，实机表现为拖拽中光标一碰图标即被取消）——标记失捕并尝试收回，期间由
// 看护定时器以真实光标位置继续驱动；键已抬起才正常收尾 2026.10.27
void CMyIconListCtrl::OnCaptureChanged(CWnd* /*pWnd*/) {
    if (!m_bDragging) return;
    if (GetKeyState(VK_LBUTTON) < 0) {              // 物理左键仍按住：拖动继续
        m_bDragCaptureLost = TRUE;
        m_bDragEverLost = TRUE;                     // 粘性：看护"抬起被吃就地收尾"的依据 2026.10.27
        SetCapture();                               // 尝试收回捕获；失败由看护定时器兜底
        if (GetCapture() == this) m_bDragCaptureLost = FALSE;
        return;
    }
    FinishDrag(FALSE, CPoint(0, 0));                // 键已抬起：收反馈不落点
}


// 经典拖放兜底：拖到图标区的文件直接加入本分组（不走树）2026.10.20/10.26
void CMyIconListCtrl::OnDropFiles(HDROP hDropInfo) {
    if (m_pOwner) {
        CStringArray aFiles;
        int iCount = DragQueryFile(hDropInfo, -1, NULL, 0);
        for (int i = 0; i < iCount; i++) {
            int iSize = DragQueryFile(hDropInfo, i, NULL, 0) + 1;
            CString sName;
            DragQueryFile(hDropInfo, i, sName.GetBuffer(iSize), iSize);
            sName.ReleaseBuffer();
            aFiles.Add(sName);
        }
        m_pOwner->AddIconFromDrop(aFiles, m_iGroupIdx);
    }
    ::DragFinish(hDropInfo);                    // 系统拖放句柄用毕即释放（原漏即每次拖放泄一个 HDROP，FR-6.1）2026.11.06
}

// Tooltip：显示原目标信息（文件名+路径）2026.10.20
void CMyIconListCtrl::OnGetInfoTip(NMHDR* pNMHDR, LRESULT* pResult) {
    NMLVGETINFOTIP* pTip = (NMLVGETINFOTIP*)pNMHDR;
    if (m_pOwner) {
        CString sTip = m_pOwner->GetIconTip(m_iGroupIdx, pTip->iItem);
        if (!sTip.IsEmpty()) {
            lstrcpyn(pTip->pszText, sTip, pTip->cchTextMax);
        }
    }
    *pResult = 0;
}

// 右键：命中图标弹项菜单（含分组管理项）；点空白处弹分组管理菜单 2026.10.20/10.26
void CMyIconListCtrl::OnRclick(NMHDR* pNMHDR, LRESULT* pResult) {
    // 从 NMITEMACTIVATE 取项索引与点击坐标（不依赖真实光标位置）；
    // iItem 依赖系统命中（受空标签区影响），故再用图标矩形精确复核 2026.10.20
    LPNMITEMACTIVATE pItem = (LPNMITEMACTIVATE)pNMHDR;
    int iIndex = IconHitTest(pItem->ptAction);
    if (!m_pOwner) { *pResult = 0; return; }
    if (iIndex >= 0) {
        m_pOwner->ShowIconMenu(m_iGroupIdx, iIndex, pItem->ptAction);
    } else {
        // 分组空白处：弹分组管理菜单（添加/重命名/删除当前分组）2026.10.26
        CPoint pntScreen = pItem->ptAction;
        ClientToScreen(&pntScreen);
        m_pOwner->ShowGroupMenu(m_iGroupIdx, pntScreen);
    }
    *pResult = 0;
}

// v1.0.160 图标区右键菜单 owner=本控件：WM_INITMENUPOPUP 直达此处理，委托主对话框
// 填充「最近打开」子菜单（判据=m_hIconJumpMenu 不匹配时主对话框内部直返，其余菜单不受影响）
void CMyIconListCtrl::OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu) {
    CListCtrl::OnInitMenuPopup(pPopupMenu, nIndex, bSysMenu);
    if (m_pOwner) m_pOwner->IconJumpInitMenuPopup(pPopupMenu, nIndex, bSysMenu);
}

// ==================== CMyIconDropTarget 图标区 OLE 拖放 ====================
CMyIconDropTarget::CMyIconDropTarget() {
    m_pOwner = NULL;
    m_iGroupIdx = -1;                               // 所属分组（创建时由 SetGroupIdx 指定）2026.10.26
    m_bLastGroup = FALSE;                           // 末组模式缺省关（SetLastGroupMode 开启）2026.10.29
}

// 末组模式（v1.0.70 缺陷①：注册到主对话框的面板级 OLE 目标用）：OnDragOver/OnDrop
// 命中图标面板空闲区时放行并入末组——资源管理器拖文件到最后一个分组
// 下方空白区不再被拒绝 2026.10.29
void CMyIconDropTarget::SetLastGroupMode(BOOL a_bLast) {
    m_bLastGroup = a_bLast;
}

void CMyIconDropTarget::SetOwner(CQuickToolDlg* a_pOwner) {
    m_pOwner = a_pOwner;
}

// 记录所属分组索引（放下即加入该分组）2026.10.26
void CMyIconDropTarget::SetGroupIdx(int a_iIdx) {
    m_iGroupIdx = a_iIdx;
}

DROPEFFECT CMyIconDropTarget::OnDragEnter(CWnd* pWnd, COleDataObject* pDataObject, DWORD dwKeyState, CPoint point) {
    if (!pDataObject->IsDataAvailable(CF_HDROP)) return DROPEFFECT_NONE;
    return DROPEFFECT_COPY;
}

DROPEFFECT CMyIconDropTarget::OnDragOver(CWnd* pWnd, COleDataObject* pDataObject, DWORD dwKeyState, CPoint point) {
    if (!pDataObject->IsDataAvailable(CF_HDROP)) return DROPEFFECT_NONE;
    // 末组模式：命中图标面板空闲区才放行（防误吃标题栏/树区的拖放）；
    // 非空闲区落点已被各组自己的注册目标接管，不会到达这里 2026.10.29
    if (m_bLastGroup && m_pOwner && !m_pOwner->HitIconGroupFreeArea(pWnd, point)) return DROPEFFECT_NONE;
    return DROPEFFECT_COPY;
}

void CMyIconDropTarget::OnDragLeave(CWnd* pWnd) {
}

BOOL CMyIconDropTarget::OnDrop(CWnd* pWnd, COleDataObject* pDataObject, DROPEFFECT dropEffect, CPoint point) {
    if (!pDataObject->IsDataAvailable(CF_HDROP)) return FALSE;
    // 末组模式：面板空闲区外的落点拒收（与 OnDragOver 同一界定）
    if (m_bLastGroup && m_pOwner && !m_pOwner->HitIconGroupFreeArea(pWnd, point)) return FALSE;

    STGMEDIUM stg;
    if (!pDataObject->GetData(CF_HDROP, &stg)) return FALSE;
    HDROP hDrop = (HDROP)GlobalLock(stg.hGlobal);
    if (hDrop && m_pOwner) {
        int iCount = DragQueryFile(hDrop, -1, NULL, 0);
        CStringArray aFiles;
        for (int i = 0; i < iCount; i++) {
            int iSize = DragQueryFile(hDrop, i, NULL, 0) + 1;
            CString sName;
            DragQueryFile(hDrop, i, sName.GetBuffer(iSize), iSize);
            sName.ReleaseBuffer();
            aFiles.Add(sName);
        }
        // 末组模式（面板级目标）：组序=-1 由 AddIconFromDrop 归到末组（无效组→末组）
        m_pOwner->AddIconFromDrop(aFiles, m_bLastGroup ? -1 : m_iGroupIdx);  // 放到哪个分组就进哪个组 2026.10.26/10.29
    }
    GlobalUnlock(stg.hGlobal);
    ReleaseStgMedium(&stg);
    return TRUE;
}


// 英文帮助兜底文本（与 Execute\Help_en.txt 内容保持一致（逐行同文）；英文模式下该文件缺失时
// 关于窗"使用说明"直接使用，保证英文界面不露中文）2026.10.22
static LPCTSTR g_aQtHelpEn[]={
    _T("Welcome to QuickTool"),
    _T(""),
    _T("QuickTool is a desktop enhancement tool: the new version almost fully replaces the Windows taskbar and Start menu - quick app launching, window management, system tray, volume / network / clock, app search and recent apps, all in an edge-docked, fully portable window."),
    _T(""),
    _T("1. App launching: directory tree + icon groups"),
    _T("1) Open Windows File Explorer and drag the programs you want (exe / shortcuts / folders) onto the QuickTool window; they are turned into shortcuts automatically."),
    _T("2) You can also add existing folders via \"Manage Folders\" on the title bar menu; contents are shown as a categorized directory tree."),
    _T("3) To the left of the tree is the icon area: frequently used apps in horizontal groups; a single click launches the app and forces its window to the front."),
    _T("4) Icons can be dragged within a group, across groups, or between the tree and the icon area. Right-click an icon to launch, delete, open the target location or view properties. Groups can be added, renamed and resized by dragging their edge."),
    _T(""),
    _T("2. Edge dock"),
    _T("Drag the main window to the left / right screen edge and it shrinks into a 6-pixel edge bar that takes no desktop space. Move the mouse near the bar and the main window flashes back instantly (without stealing focus; it steps aside when you click elsewhere, and yields to exclusive fullscreen apps)."),
    _T(""),
    _T("3. Taskbar management: window list"),
    _T("The running-window list below the tree is your new taskbar:"),
    _T("1) Click an entry to activate its window; click the foreground window again to minimize it."),
    _T("2) Multiple windows of the same app collapse into one group; hover the group row to pick an instance from the popup menu."),
    _T("3) Drag entries to reorder (order is remembered); drag an entry out of the list to create a shortcut."),
    _T("4) Right-click an entry: close / run a new instance / collapse-expand / open the program location / copy path, plus a recent-apps section at the bottom of the menu."),
    _T("5) Drag the separator above the list to adjust its height."),
    _T(""),
    _T("4. System tray area (bottom of the main window)"),
    _T("1) Leftmost is the Start slot: click it to open the Quick Window (see the next section)."),
    _T("2) To its right, system tray icons are mirrored live; left / right-click behavior matches the real system tray."),
    _T("3) The overflow button (down arrow) expands tray icons hidden by the system."),
    _T("4) System triple (x64 build): power (opens the system power menu); Wi-Fi (lists nearby hotspots and connects directly, right-click opens network settings); speaker (volume slider and mute, right-click opens sound settings)."),
    _T("5) The two-line clock at the far right: click for a month calendar, right-click to open date/time settings."),
    _T(""),
    _T("5. Quick Window (search launcher)"),
    _T("The Quick Window opened from the Start slot is your new Start menu:"),
    _T("1) The search box filters desktop apps, UWP apps (Calculator, Notepad, etc.), Control Panel items and system-settings keywords (e.g. \"uninstall\", \"bluetooth\") as you type; arrow keys select, Enter launches, Esc closes."),
    _T("2) The app area lists recently used apps (recorded automatically, up to 30), with four pinned tiles at the bottom: Control Panel / Settings / Sign out / Shut down."),
    _T("3) Right-click a tile to delete one record or clear the whole history."),
    _T(""),
    _T("6. Menus and settings"),
    _T("The \"Functions\" menu on the title bar: Manage Folders / Language (Chinese-English) / Theme (light-dark) / Settings (run at startup, written to the current user's registry Run key - the only registry item). \"Help - About\" shows this document."),
    _T(""),
    _T("Suggested usage:"),
    _T("1. Create a dedicated folder to hold software shortcuts, sorted into categories (e.g. Common apps, Image processing, Network, Development tools, Multimedia), then drag it into QuickTool or add it via \"Manage Folders\"; avoid putting original files into that folder, make sure it contains only shortcuts."),
    _T("2. Drag the most frequently used apps into the left icon area for one-click access."),
    _T("3. Keep QuickTool docked at a screen edge; together with the bottom tray area and the Quick Window it can fully replace the Windows taskbar and Start menu."),
    _T(""),
    _T("All run-time data stays next to the exe (Config.ini / QuickPos.ini / Icons\\, etc.); nothing is written to AppData - copy the folder to install, delete it to uninstall. Fully portable."),
};
static const int g_iQtHelpEnCount=sizeof(g_aQtHelpEn)/sizeof(g_aQtHelpEn[0]);

// 关于窗圆角半径：OnPaint 卡片圆角裁剪与 OnInitDialog 窗口外框顶部圆角共用，
// 两处必须同值，头部圆角与外框圆角才能严格贴合 2026.10.23
static const int s_iAboutRound=12;

// CAboutDlg 对话框用于应用程序“关于”菜单项
// 视觉：无系统标题栏的自绘卡片——深色渐变头部（图标+产品名+版本徽章）+
// 浅色帮助区（Help.txt 自绘文本）+ 底部圆角确定按钮 2026.10.21
class CAboutDlg : public CDialogEx
{
public:
    CAboutDlg();

// 对话框数据

#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_ABOUTBOX };
#endif

    protected:
    virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV 数据交换


// 实现

protected:
    DECLARE_MESSAGE_MAP()
public:
    virtual BOOL OnInitDialog();
    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);
    afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
    afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
    afx_msg HCURSOR OnQueryDragIcon();
private:
    void DrawButton(CDC* pDC);
    CRect GetButtonRect() const;
    CRect GetCloseRect() const;
    BOOL  m_bBtnHot;            // 确定按钮悬停
    BOOL  m_bCloseHot;          // 关闭钮悬停
    CFont m_ftTitle;            // 产品名 16pt Bold
    CFont m_ftVer;              // 版本徽章 9pt
    CFont m_ftHelp;             // 帮助正文 10pt
    CFont m_ftBtn;              // 按钮 10.5pt
    CString m_sHelp;            // Help.txt 内容
    int     m_iScroll;          // 帮助正文滚动偏移（滚轮）2026.10.21
    int     m_iTextHeight;      // 帮助正文完整高度（超出视口可滚动）2026.10.21
};

CAboutDlg::CAboutDlg() : CDialogEx(IDD_ABOUTBOX){
    m_bBtnHot=FALSE;
    m_bCloseHot=FALSE;
    m_iScroll=0;
    m_iTextHeight=0;
}

void CAboutDlg::DoDataExchange(CDataExchange* pDX){
    CDialogEx::DoDataExchange(pDX);
}

BOOL CAboutDlg::OnInitDialog()
{
    CDialogEx::OnInitDialog();

    // 去掉系统标题栏与边框，自绘整卡
    ModifyStyle(WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|WS_MINIMIZEBOX|WS_MAXIMIZEBOX,WS_POPUP);
    SetWindowPos(NULL,0,0,366,640,SWP_NOMOVE|SWP_NOZORDER);

    // 窗口外形随自绘卡片：模板 DS_MODALFRAME 残留的 WS_EX_DLGMODALFRAME 直角外框
    // 沿圆弧被系统裁掉，顶部两角与圆角头部同半径贴合；底部两角保持直角外框 2026.10.23
    CRect rcWin;
    GetWindowRect(&rcWin);
    CRgn rgnFrame;
    rgnFrame.CreateRoundRectRgn(0,0,rcWin.Width(),rcWin.Height()+s_iAboutRound,s_iAboutRound,s_iAboutRound);    // 高度外扩一个半径，底部圆弧移出窗外即成直角
    SetWindowRgn((HRGN)rgnFrame.Detach(),TRUE); // 区域句柄所有权移交系统，不得再 DeleteObject
    CenterWindow();

    // 模板里的旧控件（图标/静态/帮助编辑框/确定钮）全部隐藏，画面完全自绘 2026.10.21
    CWnd* pChild=GetWindow(GW_CHILD);
    while(pChild){
        pChild->ShowWindow(SW_HIDE);
        pChild=pChild->GetNextWindow();
    }

    // 字体（帮助 9.5pt、按钮 10.5pt 以 0.5pt 精度存为十倍值，其余整数 pt）2026.10.21
    CClientDC dc(this);
    int iDpiY=dc.GetDeviceCaps(LOGPIXELSY);
    struct TagFontDef{ CFont* pFont; int iPtX10; int iWeight; };    // 字号=十倍pt
    TagFontDef aDefs[]={ {&m_ftTitle,160,FW_SEMIBOLD}, {&m_ftVer,90,FW_NORMAL}, {&m_ftHelp,110,FW_NORMAL}, {&m_ftBtn,110,FW_SEMIBOLD} };
    for(int i=0;i<4;i++){
        LOGFONT lf={0};
        NONCLIENTMETRICS ncm={0};
        ncm.cbSize=sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
        lf=ncm.lfMessageFont;
        lf.lfWeight=aDefs[i].iWeight;
        lf.lfHeight=-MulDiv(aDefs[i].iPtX10,iDpiY,720);     // 十倍pt → 像素
        aDefs[i].pFont->CreateFontIndirect(&lf);
    }

    // 读取帮助信息（随界面语言：英文优先读 Help_en.txt，中文读 Help.txt——Sun 库
    // CConfigFile 按 UTF-8 解码，两文件均存 UTF-8；英文文件缺失时用内置英文兜底）2026.10.22
    CString sHelpFile=GetAppExePath()+((g_eQtLang==QT_LANG_EN)?_T("Help_en.txt"):_T("Help.txt"));
    CConfigFile ccFile;
    if(ccFile.Load(sHelpFile)){
        ccFile.GetAllText(m_sHelp);
    }
    if(m_sHelp.IsEmpty() && g_eQtLang==QT_LANG_EN){
        for(int i=0;i<g_iQtHelpEnCount;i++){
            if(i>0) m_sHelp+=_T("\r\n");
            m_sHelp+=g_aQtHelpEn[i];
        }
    }
    if(m_sHelp.IsEmpty()) m_sHelp=QtLS(QT_TXT_ABOUT_NO_HELP);

    return TRUE;
}

// 版本徽章文本（前缀随界面语言：版本/Version）
static CString AboutVersionBadge(){
    CString s=DEF_APPLICATION_VER;          // v1.0.40
    s.TrimLeft(_T("vV"));
    return CString(QtLS(QT_TXT_ABOUT_VER))+_T(" ")+s;
}

// 圆角矩形填充+描边
static void AboutRoundRect(CDC* pDC,const CRect& rc,int iRadius,COLORREF crFill,COLORREF crLine,int iLineW=0){
    CBrush br(crFill);
    CBrush* pOldBr=pDC->SelectObject(&br);
    CPen pen(iLineW>0?PS_SOLID:PS_NULL,iLineW,crLine);
    CPen* pOldPen=pDC->SelectObject(&pen);
    pDC->RoundRect(rc,CPoint(iRadius,iRadius));
    pDC->SelectObject(pOldBr);
    pDC->SelectObject(pOldPen);
}

// 底部确定按钮矩形
CRect CAboutDlg::GetButtonRect() const{
    CRect rc;
    GetClientRect(&rc);
    CRect rcBtn(rc.Width()/2-70,rc.bottom-52,rc.Width()/2+70,rc.bottom-16);
    return rcBtn;
}

// 右上角关闭钮矩形
CRect CAboutDlg::GetCloseRect() const{
    CRect rc;
    GetClientRect(&rc);
    return CRect(rc.right-38,10,rc.right-12,36);
}

// 绘制确定按钮（悬停/普通两态）
void CAboutDlg::DrawButton(CDC* pDC){
    CRect rc=GetButtonRect();
    COLORREF crFill=m_bBtnHot?RGB(68,138,255):RGB(45,110,230);
    AboutRoundRect(pDC,rc,8,crFill,crFill);
    CFont* pOld=pDC->SelectObject(&m_ftBtn);
    pDC->SetBkMode(TRANSPARENT);
    pDC->SetTextColor(RGB(255,255,255));
    pDC->DrawText(QtLS(QT_TXT_ABOUT_OK),&rc,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    pDC->SelectObject(pOld);
}

BEGIN_MESSAGE_MAP(CAboutDlg, CDialogEx)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_LBUTTONDOWN()
    ON_WM_MOUSEMOVE()
    ON_WM_SETCURSOR()
    ON_WM_MOUSEWHEEL()
END_MESSAGE_MAP()

// 自绘整个窗口：头部渐变+图标+产品名+版本徽章+关闭钮，中部帮助文本，底部按钮
void CAboutDlg::OnPaint()
{
    CPaintDC dcScreen(this);
    CRect rc;
    GetClientRect(&rc);
    if(rc.IsRectEmpty()) return;

    // 内存 DC 双缓冲：整卡先画进内存位图，再一次 BitBlt 上屏 2026.11.13。
    // 滚轮滚动帮助正文时每帧整卡重画，直绘屏幕「体底色清屏→渐变→图标→正文→
    // 按钮」逐笔可见，清屏与正文重绘间存在空底中间帧即肉眼闪烁；缓冲后上屏为
    // 单一原子帧，闪烁消除（按钮悬停重绘同样受益）
    CDC dc;
    dc.CreateCompatibleDC(&dcScreen);
    CBitmap bmpCard;
    bmpCard.CreateCompatibleBitmap(&dcScreen,rc.Width(),rc.Height());
    CBitmap* pOldBmp=dc.SelectObject(&bmpCard);

    // 整卡底色与圆角外形（区域背景透明化四角）——先整面铺体底色再裁圆角，
    // 圆角外四角不再残留内存位图未初始化像素（该区域本在窗口 Rgn 外不可见）
    CRgn rgn;
    rgn.CreateRoundRectRgn(0,0,rc.Width()+1,rc.Height()+1,s_iAboutRound,s_iAboutRound);
    dc.FillSolidRect(rc,QtColors().crClient);
    dc.SelectClipRgn(&rgn);

    // 头部深色渐变（藏蓝→靛蓝，随主题色表）
    const int iHeadH=118;
    CRect rcHead(0,0,rc.Width(),iHeadH);
    CRect rcBody(0,iHeadH,rc.Width(),rc.Height());
    QtGradientH(&dc,rcHead,QtColors().crCap1,QtColors().crCap2);    // 2026.10.22 取色走主题表
    // 头部底部 1px 高光分隔线
    dc.FillSolidRect(0,iHeadH-1,rc.Width(),1,QtColors().crAboutLine);

    // 身体浅色（暗主题为深底）
    dc.FillSolidRect(rcBody,QtColors().crClient);

    // 应用图标 40x40 于头部左侧：按显示尺寸精确提取（LoadIcon 固定 32px 拉伸会发虚）2026.10.21
    HICON hIcon=(HICON)LoadImage(AfxGetInstanceHandle(),MAKEINTRESOURCE(IDR_MAINFRAME),IMAGE_ICON,40,40,LR_DEFAULTCOLOR);
    if(!hIcon) hIcon=AfxGetApp()->LoadIcon(IDR_MAINFRAME);
    if(hIcon){
        ::DrawIconEx(dc.GetSafeHdc(),22,26,hIcon,40,40,0,NULL,DI_NORMAL);
        DestroyIcon(hIcon);
    }

    // 产品名
    CFont* pOldFont=dc.SelectObject(&m_ftTitle);
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor(RGB(255,255,255));
    CString sTitle=QtAppTitle();    // 产品名随界面语言（英文 QuickTool / 中文 闪现）2026.10.22
    dc.DrawText(sTitle,CRect(76,24,rc.Width()-48,54),DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);

    // 副标题（随界面语言）
    dc.SelectObject(&m_ftVer);
    dc.SetTextColor(RGB(190,208,235));
    dc.DrawText(QtLS(QT_TXT_ABOUT_SUBTITLE),CRect(76,54,rc.Width()-48,74),DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    dc.SelectObject(pOldFont);

    // 版本徽章（圆角胶囊）
    {
        dc.SelectObject(&m_ftVer);
        CString sVer=AboutVersionBadge();
        CSize sz=dc.GetTextExtent(sVer);
        CRect rcBadge(76,78,76+sz.cx+22,78+sz.cy+8);
        AboutRoundRect(&dc,rcBadge,sz.cy/2+4,RGB(70,120,210),RGB(120,165,240),1);
        dc.SetTextColor(RGB(225,238,255));
        dc.DrawText(sVer,&rcBadge,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }

    // 关闭钮（头部右上 ×）
    CRect rcClose=GetCloseRect();
    dc.SelectObject(&m_ftVer);
    dc.SetTextColor(m_bCloseHot?RGB(255,255,255):RGB(170,190,220));
    if(m_bCloseHot) AboutRoundRect(&dc,rcClose,6,RGB(226,74,74),RGB(226,74,74));
    dc.DrawText(_T("✕"),&rcClose,DT_CENTER|DT_VCENTER|DT_SINGLELINE);

    // “使用说明”小节标题（随界面语言与主题）
    pOldFont=dc.SelectObject(&m_ftBtn);
    dc.SetTextColor(QtColors().crAboutTitle);
    dc.DrawText(QtLS(QT_TXT_ABOUT_SECTION),CRect(22,iHeadH+14,rc.Width()-22,iHeadH+34),DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    dc.FillSolidRect(22,iHeadH+38,44,2,QtColors().crAboutLine);     // 标题下短线
    dc.SelectObject(pOldFont);

    // 帮助正文（自绘多行文本，滚轮可滚动查看超长内容）2026.10.21
    CRect rcText(22,iHeadH+50,rc.Width()-22,GetButtonRect().top-14);
    dc.SelectObject(&m_ftHelp);
    dc.SetTextColor(QtColors().crAboutText);
    // 先在内存测量完整高度
    {
        CDC dcMem;
        dcMem.CreateCompatibleDC(&dc);
        dcMem.SelectObject(&m_ftHelp);
        CRect rcMeasure(0,0,rcText.Width(),0);
        int iH=dcMem.DrawText(m_sHelp,&rcMeasure,DT_LEFT|DT_WORDBREAK|DT_CALCRECT);
        m_iTextHeight=iH;
    }
    int iMaxScroll=max(0,m_iTextHeight-rcText.Height());
    if(m_iScroll>iMaxScroll) m_iScroll=iMaxScroll;
    if(m_iScroll<0) m_iScroll=0;
    dc.SaveDC();
    dc.IntersectClipRect(rcText);
    dc.OffsetWindowOrg(0,m_iScroll);    // 上移内容实现滚动
    CRect rcDraw(rcText.left,rcText.top,rcText.right,rcText.top+m_iTextHeight);
    dc.DrawText(m_sHelp,&rcDraw,DT_LEFT|DT_WORDBREAK);
    dc.RestoreDC(-1);
    // 内容未满时隐藏滚动指示；有更多内容时在右缘画细滚动条
    if(iMaxScroll>0){
        CRect rcTrack(rc.right-6,rcText.top,rc.right-3,rcText.bottom);
        dc.FillSolidRect(rcTrack,QtColors().crScrollTrack);
        int iBarH=max(24,(int)((__int64)rcText.Height()*rcText.Height()/m_iTextHeight));
        int iBarY=rcText.top+(rcText.Height()-iBarH)*m_iScroll/iMaxScroll;
        dc.FillSolidRect(rc.right-6,iBarY,3,iBarH,QtColors().crScrollBar);
    }

    // 底部确定按钮；缓冲卡一次上屏（CPaintDC 裁剪=脏区，仅脏区拷贝）——
    // 须先 BitBlt 再还原默认位图：还原后内存 DC 回到 1x1 单色库存位图，源矩形被
    // 裁剪成退化拷贝（v1.0.210 即踩此坑：blt 返 TRUE 但屏幕永远纯白）2026.11.13
    DrawButton(&dc);
    dc.SelectClipRgn(NULL);
    dcScreen.BitBlt(0,0,rc.Width(),rc.Height(),&dc,0,0,SRCCOPY);
    dc.SelectObject(pOldBmp);
}

// 滚轮滚动帮助正文 2026.10.21
BOOL CAboutDlg::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
    if(m_iTextHeight>0){
        m_iScroll -= zDelta/2;      // 一格约 2.4 行的 1/2
        Invalidate(FALSE);
        return TRUE;
    }
    return CDialogEx::OnMouseWheel(nFlags, zDelta, pt);
}

BOOL CAboutDlg::OnEraseBkgnd(CDC* /*pDC*/)
{
    return TRUE;        // 全部在 OnPaint 绘制，防闪烁
}

// 点击：按钮=关窗；头部=拖动窗口；右上=关闭
void CAboutDlg::OnLButtonDown(UINT nFlags, CPoint point)
{
    if(GetButtonRect().PtInRect(point)){
        OnOK();
        return;
    }
    if(GetCloseRect().PtInRect(point)){
        OnOK();
        return;
    }
    CRect rcHead;
    GetClientRect(&rcHead);
    if(point.y<118){                        // 头部区域拖动
        PostMessage(WM_NCLBUTTONDOWN,HTCAPTION,MAKELPARAM(point.x,point.y));
        return;
    }
    CDialogEx::OnLButtonDown(nFlags, point);
}

void CAboutDlg::OnMouseMove(UINT nFlags, CPoint point)
{
    BOOL bBtn=GetButtonRect().PtInRect(point);
    BOOL bCls=GetCloseRect().PtInRect(point);
    if(bBtn!=m_bBtnHot || bCls!=m_bCloseHot){
        m_bBtnHot=bBtn;
        m_bCloseHot=bCls;
        Invalidate(FALSE);
    }
    CDialogEx::OnMouseMove(nFlags, point);
}

// 头部区域显示手型光标提示可拖动 2026.10.21
BOOL CAboutDlg::OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message)
{
    if(nHitTest==HTCLIENT){
        CPoint pnt;
        GetCursorPos(&pnt);
        ScreenToClient(&pnt);
        if(pnt.y<118 && !GetCloseRect().PtInRect(pnt)){
            SetCursor(LoadCursor(NULL,IDC_HAND));
            return TRUE;
        }
    }
    return CDialogEx::OnSetCursor(pWnd, nHitTest, message);
}

HCURSOR CAboutDlg::OnQueryDragIcon()
{
    return static_cast<HCURSOR>(AfxGetApp()->LoadIcon(IDR_MAINFRAME));
}


BEGIN_MESSAGE_MAP(CMyTreeCtrl, CTreeCtrl)
    ON_WM_DROPFILES()
    ON_NOTIFY_REFLECT(TVN_BEGINDRAG, &CMyTreeCtrl::OnTvnBegindrag)
    ON_NOTIFY_REFLECT(TVN_ITEMEXPANDING, &CMyTreeCtrl::OnTvnItemExpanding)  // 惰性加载 2026.10.29
    ON_WM_MOUSEMOVE()
    ON_WM_LBUTTONUP()
    ON_WM_TIMER()
    ON_NOTIFY_REFLECT(NM_CUSTOMDRAW, &CMyTreeCtrl::OnNMCustomdraw)  // 暗主题文字/底色自绘 2026.10.22
    ON_WM_INITMENUPOPUP()                                           // v1.0.169 右键菜单 owner=本控件：「最近打开」懒填充
    ON_WM_ERASEBKGND()                                              // 暗主题背景 2026.10.22
END_MESSAGE_MAP()

// v1.0.169 树右键菜单 owner=本控件（OnRclickTvwFolder 改 owner+TPM_RETURNCMD）：WM_INITMENUPOPUP
// 直达此处理，委托主对话框填「最近打开」子菜单——与 CMyIconListCtrl v1.0.160 委托同构
//（实机已验证形态；v1.0.164 的 owner=主对话框形态实机懒填充不产生条目，本轮对齐修复）
void CMyTreeCtrl::OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu) {
    CTreeCtrl::OnInitMenuPopup(pPopupMenu, nIndex, bSysMenu);
    if (m_pOwner) m_pOwner->IconJumpInitMenuPopup(pPopupMenu, nIndex, bSysMenu);
}

CMyTreeCtrl::CMyTreeCtrl() {
    m_pOwner = NULL;
    m_bDragging = FALSE;
    m_hDragItem = NULL;
    m_hDropTarget = NULL;
    m_iScrollDir = 0;
    m_bDropOnIcons = FALSE;         // 拖动悬停图标区标记 2026.10.26
    m_iDropGroup = -1;              // 拖动悬停的目标分组 2026.10.26
}

void CMyTreeCtrl::SetOwner(CQuickToolDlg* a_pOwner) {
    m_pOwner = a_pOwner;
}

// 暗主题树控件自绘：系统画法为 COLOR_WINDOW 白底黑字，暗主题改为深底浅字；
// 亮主题直接走系统绘制（返回 CDRF_DODEFAULT 保持既有观感）2026.10.22
void CMyTreeCtrl::OnNMCustomdraw(NMHDR* pNMHDR, LRESULT* pResult) {
    LPNMTVCUSTOMDRAW pDraw = (LPNMTVCUSTOMDRAW)pNMHDR;
    *pResult = CDRF_DODEFAULT;
    if (g_eQtTheme != QT_THEME_DARK) return;
    switch (pDraw->nmcd.dwDrawStage) {
    case CDDS_PREPAINT:
        *pResult = CDRF_NOTIFYITEMDRAW;
        return;
    case CDDS_ITEMPREPAINT:
        pDraw->clrText = QtColors().crTreeText;
        pDraw->clrTextBk = QtColors().crCtrlBk;
        *pResult = CDRF_DODEFAULT;
        return;
    }
}

// 暗主题擦除为深底色（系统擦除用 COLOR_WINDOW 白色）；亮主题走系统擦除 2026.10.22
BOOL CMyTreeCtrl::OnEraseBkgnd(CDC* pDC) {
    if (g_eQtTheme == QT_THEME_DARK) {
        CRect rc;
        GetClientRect(&rc);
        pDC->FillSolidRect(rc, QtColors().crCtrlBk);
        return TRUE;
    }
    return CTreeCtrl::OnEraseBkgnd(pDC);
}

void CMyTreeCtrl::OnDropFiles(HDROP hDropInfo) {
    // 树自收 WM_DROPFILES 兜底：DragQueryPoint 所得即树客户坐标，就地命中测试目标
    // 目录后直接送 HandleDropFiles（v1.0.89）2026.11.01。旧实现先调基类（基类
    // DragFinish 已释放句柄）再转发宿主按对话框坐标二次转换，双重错误。
    if (!m_pOwner) { CTreeCtrl::OnDropFiles(hDropInfo); return; }
    CString sTargetDir;
    POINT pntDrop;
    if (DragQueryPoint(hDropInfo, &pntDrop)) {
        UINT uFlags = 0;
        HTREEITEM hTarget = HitTest(pntDrop, &uFlags);
        if (hTarget) {
            CString* pPath = (CString*)GetItemData(hTarget);
            if (pPath && DirectoryExists(*pPath)) sTargetDir = *pPath;   // 占位节点 data 空跳过
        }
    }
    m_pOwner->HandleDropFiles(hDropInfo, sTargetDir);
    DragFinish(hDropInfo);                          // 句柄用毕即释放（自管，勿再依赖基类）
}

// ==================== 内部拖放 ====================
// 自建拖影像：提取被拖节点的 16x16 原图标（返回 HICON，调用方接管所有权）+ 热点=
// 按下点在节点矩形内的偏移（钳制 0..15）。影像层由 QtDragGhost 拖影窗承担（TOPMOST
// 分层窗浮于面板之上）——原 ImageList_Drag 桌面层影像被 TOPMOST 面板整面遮住，
// 拖起来看不见 2026.11.09
HICON CMyTreeCtrl::CreateTreeDragIcon(HTREEITEM a_hItem,CPoint a_pntPress,CPoint& a_rpntHot) {
    int iImg=-1,iSel=-1;
    if(!GetItemImage(a_hItem,iImg,iSel)) return NULL;
    CImageList* pSrc=GetImageList(TVSIL_NORMAL);
    if(!pSrc) return NULL;
    HICON hIcon=pSrc->ExtractIcon(iImg);
    if(!hIcon) return NULL;
    int iHotX=8,iHotY=8;                           // 取矩形失败兜底：图标中心
    CRect rcItem;
    if(GetItemRect(a_hItem,rcItem,TRUE)){
        iHotX=a_pntPress.x-rcItem.left;
        iHotY=a_pntPress.y-rcItem.top;
    }
    if(iHotX<0) iHotX=0;
    if(iHotX>15) iHotX=15;
    if(iHotY<0) iHotY=0;
    if(iHotY>15) iHotY=15;
    a_rpntHot=CPoint(iHotX,iHotY);
    return hIcon;
}

void CMyTreeCtrl::OnTvnBegindrag(NMHDR* pNMHDR, LRESULT* pResult) {
    LPNMTREEVIEW pNMTreeView = reinterpret_cast<LPNMTREEVIEW>(pNMHDR);
    m_hDragItem = pNMTreeView->itemNew.hItem;

    // 只允许拖动文件节点（不允许拖动文件夹）
    CString sPath = *(CString*)GetItemData(m_hDragItem);
    if (DirectoryExists(sPath)) {
        *pResult = 0;
        return;
    }

    // 拖动反馈改 QtDragGhost 拖影窗（TOPMOST 分层窗浮于面板之上，真实抓取热点）——
    // 原 ImageList_Drag 桌面层影像被 TOPMOST 面板整面遮住，拖起来什么都看不见 2026.11.09
    CPoint pntHot(0, 0);
    HICON hIcon = CreateTreeDragIcon(m_hDragItem, pNMTreeView->ptDrag, pntHot);
    if (hIcon) {
        CPoint pt;
        GetCursorPos(&pt);
        if (QtDragGhostBegin(hIcon, pntHot.x, pntHot.y, pt)) {
            SetCapture();
            m_bDragging = TRUE;
            m_bDropOnIcons = FALSE;     // 新拖动开始复位图标区悬停标记 2026.10.26
            m_iDropGroup = -1;          // 复位目标分组 2026.10.26
            // 掐灭拖动打断源：原生树 tooltip 悬停激活会抢占鼠标捕获冻结拖影跟随
            // （与 v1.0.52 图标列表同源病），拖动期间停用、收尾恢复 2026.10.27
            CToolTipCtrl* pTipNat = GetToolTips();
            if (pTipNat && pTipNat->GetSafeHwnd()) pTipNat->Activate(FALSE);
        } else {
            ::DestroyIcon(hIcon);       // Begin 失败：图标自收（无影像继续拖，功能优先）
        }
    }
    *pResult = 0;
}

// 更新拖放目标检测与高亮（拖动与自动滚动后共用）
void CMyTreeCtrl::UpdateDropTarget(CPoint point) {
    // 清除上一个高亮
    if (m_hDropTarget) {
        SetItemState(m_hDropTarget, 0, TVIS_DROPHILITED | TVIS_SELECTED);
        m_hDropTarget = NULL;
    }

    // 检测目标是否为文件夹
    UINT uFlags = 0;
    HTREEITEM hTarget = HitTest(point, &uFlags);
    if (hTarget && hTarget != m_hDragItem) {
        CString* pPath = (CString*)GetItemData(hTarget);
        if (pPath && DirectoryExists(*pPath)) {   // 占位节点 data 空跳过（FR-6.7）2026.11.06
            SetItemState(hTarget, TVIS_SELECTED, TVIS_SELECTED);   // 以选择状态显示目标文件夹 2026.8.27
            EnsureVisible(hTarget);
            m_hDropTarget = hTarget;
        }
    }
}

void CMyTreeCtrl::OnMouseMove(UINT nFlags, CPoint point) {
    if (m_bDragging) {
        CPoint pt;
        GetCursorPos(&pt);
        QtDragGhostMove(pt);                    // 屏幕坐标（拖影窗贴光标）2026.11.09
        m_pntDragPoint = point;

        // 悬停分组检测：拖到某个分组的条/列表上时支持直接放下加入该组 2026.10.26
        m_bDropOnIcons = FALSE;
        m_iDropGroup = -1;
        if (m_pOwner) {
            CPoint pntScreen = point;
            ClientToScreen(&pntScreen);
            int iGroup = m_pOwner->HitIconGroup(pntScreen);
            if (iGroup >= 0) {
                m_bDropOnIcons = TRUE;
                m_iDropGroup = iGroup;
            }
        }

        if (m_bDropOnIcons) {
            UpdateDropTarget(CPoint(-1, -1));   // 清除树内文件夹高亮
            KillTimer(2);                        // 停边缘自动滚动
            m_iScrollDir = 0;
            SetCursor(LoadCursor(NULL, IDC_ARROW));
        } else {

            // 靠近控件上/下边缘时启动自动滚动，否则无法拖到较远的文件夹 2026.8.27
            CRect rcClient;
            GetClientRect(&rcClient);
            const int iEdge = 16;                   // 边缘判定像素
            if (point.y <= iEdge) {
                m_iScrollDir = -1;
                SetTimer(2, 60, NULL);
            } else if (point.y >= rcClient.bottom - iEdge) {
                m_iScrollDir = 1;
                SetTimer(2, 60, NULL);
            } else {
                m_iScrollDir = 0;
                KillTimer(2);
            }

            // 实时更新落点（拖到文件夹节点即高亮+置 m_hDropTarget，非文件夹自动清高亮）
            // 2026.11.11：此调用自始缺失（仅 Timer2 边缘滚动路径更新过），中间区域拖动
            // m_hDropTarget 恒 NULL → 松手 EndDrag(FALSE)，树内拖动到 folders 全面失效；
            // 下方 SetCursor(m_hDropTarget?…) 本就是按实时更新设计的，补接丢失调用
            UpdateDropTarget(point);

            // 设置鼠标形状：有效目标显示箭头，无效目标显示禁止
            SetCursor(LoadCursor(NULL, m_hDropTarget ? IDC_ARROW : IDC_NO));
        }
    }
    CTreeCtrl::OnMouseMove(nFlags, point);
}

// 拖动靠近边缘时的自动滚动定时器 2026.8.27
void CMyTreeCtrl::OnTimer(UINT_PTR nIDEvent) {
    if (nIDEvent == 2 && m_bDragging && m_iScrollDir != 0) {
        SendMessage(WM_VSCROLL, MAKEWPARAM(m_iScrollDir < 0 ? SB_LINEUP : SB_LINEDOWN, 0));
        UpdateDropTarget(m_pntDragPoint);
        return;
    }
    CTreeCtrl::OnTimer(nIDEvent);
}

void CMyTreeCtrl::OnLButtonUp(UINT nFlags, CPoint point) {
    if (m_bDragging) {
        EndDrag(m_hDropTarget != NULL || m_bDropOnIcons);   // 图标区悬停也算有效放下 2026.10.26
    }
    CTreeCtrl::OnLButtonUp(nFlags, point);
}

void CMyTreeCtrl::EndDrag(BOOL bDrop) {
    CToolTipCtrl* pTipNat = GetToolTips();  // 恢复拖动期间停用的原生 tooltip 2026.10.27
    if (pTipNat && pTipNat->GetSafeHwnd()) pTipNat->Activate(TRUE);
    QtDragGhostEnd();                       // 收拖影像（TOPMOST 拖影窗，幂等）2026.11.09

    if (m_hDropTarget) {
        SetItemState(m_hDropTarget, 0, TVIS_DROPHILITED | TVIS_SELECTED);
    }

    ReleaseCapture();
    m_bDragging = FALSE;
    KillTimer(2);                  // 停止边缘自动滚动 2026.8.27
    m_iScrollDir = 0;
    SetCursor(LoadCursor(NULL, IDC_ARROW));

    if (bDrop && m_pOwner && m_hDragItem && m_hDropTarget) {
        CString sSource = *(CString*)GetItemData(m_hDragItem);
        CString sTargetDir = *(CString*)GetItemData(m_hDropTarget);
        m_pOwner->MoveShortcutToFolder(sSource, sTargetDir);
    } else if (bDrop && m_pOwner && m_hDragItem && m_bDropOnIcons) {
        // 放到悬停的分组：复用外部拖入逻辑（.lnk 复制/普通文件建快捷方式+目标去重）2026.10.26
        int iGroup = (m_iDropGroup >= 0) ? m_iDropGroup : 0;
        m_pOwner->AddTreeItemToIconBar(*(CString*)GetItemData(m_hDragItem), iGroup);
    }

    m_hDragItem = NULL;
    m_hDropTarget = NULL;
    m_bDropOnIcons = FALSE;
    m_iDropGroup = -1;
}

// ==================== CMyDropTarget ====================
CMyDropTarget::CMyDropTarget() : m_pOwner(NULL), m_hHighlight(NULL) {}

void CMyDropTarget::SetOwner(CQuickToolDlg* pOwner) {
    m_pOwner = pOwner;
}

DROPEFFECT CMyDropTarget::OnDragEnter(CWnd* pWnd, COleDataObject* pDataObject, DWORD dwKeyState, CPoint point) {
    if (!pDataObject->IsDataAvailable(CF_HDROP)) return DROPEFFECT_NONE;
    return UpdateHighlight(pWnd, point);
}

DROPEFFECT CMyDropTarget::OnDragOver(CWnd* pWnd, COleDataObject* pDataObject, DWORD dwKeyState, CPoint point) {
    if (!pDataObject->IsDataAvailable(CF_HDROP)) return DROPEFFECT_NONE;
    return UpdateHighlight(pWnd, point);
}

void CMyDropTarget::OnDragLeave(CWnd* pWnd) {
    ClearHighlight();
}

BOOL CMyDropTarget::OnDrop(CWnd* pWnd, COleDataObject* pDataObject, DROPEFFECT dropEffect, CPoint point) {
    if (!pDataObject->IsDataAvailable(CF_HDROP)) return FALSE;

    // 获取目标目录
    CString sTargetDir;
    if (m_hHighlight) {
        CTreeCtrl* pTree = (CTreeCtrl*)pWnd;
        sTargetDir = *(CString*)pTree->GetItemData(m_hHighlight);
    }
    ClearHighlight();

    // 提取文件列表
    STGMEDIUM stg;
    if (!pDataObject->GetData(CF_HDROP, &stg)) return FALSE;
    HDROP hDrop = (HDROP)GlobalLock(stg.hGlobal);
    if (hDrop && m_pOwner) {
        m_pOwner->HandleDropFiles(hDrop, sTargetDir);
    }
    GlobalUnlock(stg.hGlobal);
    ReleaseStgMedium(&stg);
    return TRUE;
}

DROPEFFECT CMyDropTarget::UpdateHighlight(CWnd* pWnd, CPoint point) {
    CTreeCtrl* pTree = (CTreeCtrl*)pWnd;
    UINT uFlags = 0;
    HTREEITEM hItem = pTree->HitTest(point, &uFlags);

    HTREEITEM hNewHighlight = NULL;
    if (hItem) {
        CString sPath = *(CString*)pTree->GetItemData(hItem);
        if (DirectoryExists(sPath)) {
            hNewHighlight = hItem;
        }
    }

    if (hNewHighlight != m_hHighlight) {
        ClearHighlight();
        if (hNewHighlight) {
            pTree->SetItemState(hNewHighlight, TVIS_DROPHILITED, TVIS_DROPHILITED);
            pTree->EnsureVisible(hNewHighlight);
            m_hHighlight = hNewHighlight;
        }
    }

    return hNewHighlight ? DROPEFFECT_COPY : DROPEFFECT_NONE;
}

void CMyDropTarget::ClearHighlight() {
    if (m_hHighlight && m_pOwner) {
        m_pOwner->m_tvwFolder.SetItemState(m_hHighlight, 0, TVIS_DROPHILITED);
        m_hHighlight = NULL;
    }
}

// CQuickToolDlg 对话框

// Config.ini 乱码检测：文件含 UTF-8 替换符字节序 EF BF BD（U+FFFD）即视作损坏——
// Sun CIniFile 按 UTF-8 读取，中文曾被按 GBK 误写落盘，读入即成 U+FFFD 并随退出保存固化 2026.10.28
static BOOL QtIniHasFFFD(const CString& a_sFile){
    CFile file;
    if(!file.Open(a_sFile, CFile::modeRead|CFile::shareDenyNone)) return FALSE;
    BOOL bFound=FALSE;
    ULONGLONG ullLen=file.GetLength();
    if(ullLen>0 && ullLen<=1024*1024){                  // 配置文件远小于 1MB，防异常超长误分配
        DWORD dwLen=(DWORD)ullLen;
        BYTE* pBuf=new BYTE[dwLen];
        UINT uRead=file.Read(pBuf, dwLen);
        for(UINT i=0;i+2<uRead;i++){                    // 搜索替换符字节序 EF BF BD
            if(pBuf[i]==0xEF && pBuf[i+1]==0xBF && pBuf[i+2]==0xBD){ bFound=TRUE; break; }
        }
        delete[] pBuf;
    }
    file.Close();
    return bFound;
}

void CQuickToolDlg::LoadConfig(){
    m_aViewPath.RemoveAll();
    // 编码自愈：INI 含 U+FFFD 时用干净备份 Config.ini.good 一键还原再加载（good 于文件干净时滚动刷新）；
    // 无干净备份则保持原样继续，程序可用性不受影响 2026.10.28
    CString sIniPath=GetAppExePath()+_T("Config.ini");
    CString sGoodPath=GetAppExePath()+_T("Config.ini.good");
    if(QtIniHasFFFD(sIniPath)){
        if(FileExists(sGoodPath) && !QtIniHasFFFD(sGoodPath) && CopyFile(sGoodPath, sIniPath, FALSE)){
            OutputDebugString(_T("[QuickTool] Config.ini 含乱码，已自 Config.ini.good 还原\n"));
        } else {
            OutputDebugString(_T("[QuickTool] Config.ini 含乱码且无干净备份可用，按原样加载\n"));
        }
    }
    CIniFile iniFile;
    if(iniFile.Load(sIniPath)){
        int iPathCount=iniFile.GetInt(_T("General"), _T("PathCount"),0);
        for(int i=0;i<iPathCount;i++){
            CString sGroup=Format(_T("Path%d"),i+1);
            CString sPath=iniFile.GetStr(sGroup, _T("Path"), _T(""));
            m_aViewPath.Add(sPath);
        }
        g_eQtLang =(QT_LANG)iniFile.GetInt(_T("General"),_T("Lang"),QT_LANG_ZH);       // 界面语言 2026.10.22
        g_eQtTheme=(QT_THEME)iniFile.GetInt(_T("General"),_T("Theme"),QT_THEME_LIGHT); // 界面主题 2026.10.22
        m_iWndListHeight=iniFile.GetInt(_T("General"),_T("WndListHeight"),QT_WNDLIST_DEF_H); // 窗口列表高度 2026.10.27
        m_bWndListCollapsed=iniFile.GetInt(_T("General"),_T("WndListCollapsed"),0)?TRUE:FALSE; // 窗口列表折叠态（非 0=折叠）2026.11.22
        m_iEdgeShrinkDelay=iniFile.GetInt(_T("General"),_T("EdgeShrinkDelay"),QT_EDGE_SHRINK_DEF_MS); // 鼠标离开后自动折叠延时 ms（v1.0.155）2026.11.27
        // v1.0.128 强制迁移（2026.11.10，Win32 API 直写绕开 CIniFile 不确定性）：旧值 0
        // 系 v1.0.121 时代自动提权默认所写——该默认造成 HIGH 宿主下 MEDIUM explorer
        // 拖放被 UIPI 拦（拖放无法接收）；迁移为 1 后不再自动提权（拖放优先）
        UINT uDecl=::GetPrivateProfileInt(_T("General"),_T("TrayElevateDeclined"),1,GetAppExePath()+_T("Config.ini"));
        if(uDecl==0){
            ::WritePrivateProfileString(_T("General"),_T("TrayElevateDeclined"),_T("1"),GetAppExePath()+_T("Config.ini"));
            g_bTrayElevateDeclined=TRUE;
        } else {
            g_bTrayElevateDeclined=(uDecl!=0);
        }
        // CIniFile 内存值同步（2026.11.10 修迁移被回滚：Win32 写 1 后，后续 SaveConfig
        // 用 CIniFile 内存旧值 0 全量覆盖——必须双写：文件+内存一致）
        iniFile.SetVarInt(_T("General"),_T("TrayElevateDeclined"),1);   // 迁移值同步内存（2026.11.10）
        iniFile.Save();
    }
    // 非法配置值兜底为默认（首帧绘制前读取，界面直接以保存的语言/主题出现）
    if(g_eQtLang!=QT_LANG_EN) g_eQtLang=QT_LANG_ZH;
    if(g_eQtTheme!=QT_THEME_DARK) g_eQtTheme=QT_THEME_LIGHT;
    if(m_iWndListHeight<QT_WNDLIST_MIN_H) m_iWndListHeight=QT_WNDLIST_MIN_H;             // 列表高度下限 2026.10.27
    if(m_iEdgeShrinkDelay<QT_EDGE_SHRINK_MIN_MS) m_iEdgeShrinkDelay=QT_EDGE_SHRINK_MIN_MS; // 折叠延时合法域钳制（v1.0.155）2026.11.27
    if(m_iEdgeShrinkDelay>QT_EDGE_SHRINK_MAX_MS) m_iEdgeShrinkDelay=QT_EDGE_SHRINK_MAX_MS;
    // 当配置的文件夹为空时，需要新增一个本地文件夹，并且将之加入到文件夹列表 2023.4.26
    if(m_aViewPath.GetCount()<=0){
        CString sOrigFolder=GetAppExePath()+_T("Shortcut\\");
        MakeSureDirectoryFileExist(sOrigFolder);
        m_aViewPath.Add(sOrigFolder);
    }
    // 文件干净时滚动刷新干净备份 Config.ini.good（覆盖复制），供下次启动自愈 2026.10.28
    if(!QtIniHasFFFD(sIniPath)) CopyFile(sIniPath, sGoodPath, FALSE);
}

inline void CQuickToolDlg::SaveConfig(){
    CIniFile iniFile;
    if(iniFile.Load(GetAppExePath()+ _T("Config.ini"))){
        int iPathCount=(int)m_aViewPath.GetSize();
        iniFile.SetVarInt(_T("General"),_T("PathCount"),iPathCount);
        for(int i=0;i<iPathCount;i++){
            CString sGroup=Format(_T("Path%d"),i+1);
            iniFile.SetVarStr(sGroup, _T("Path"),m_aViewPath[i]);
        }
        iniFile.SetVarInt(_T("General"),_T("TrayElevateDeclined"),g_bTrayElevateDeclined?1:0);  // 托盘提权 UAC 曾被拒绝 2026.11.09
        iniFile.SetVarInt(_T("General"),_T("Lang"),(int)g_eQtLang);       // 语言持久化 2026.10.22
        iniFile.SetVarInt(_T("General"),_T("Theme"),(int)g_eQtTheme);     // 主题持久化 2026.10.22
        iniFile.SetVarInt(_T("General"),_T("EdgeShrinkDelay"),m_iEdgeShrinkDelay);  // 离开后自动折叠延时持久化（v1.0.155）2026.11.27
    }
    iniFile.Save();
}

CQuickToolDlg::CQuickToolDlg(CWnd* pParent /*=NULL*/)
    : CDialogEx(IDD_QUICKTOOL_DIALOG, pParent)
{
    m_hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);

    m_bAboutOpen = FALSE;               // 关于窗未打开（v1.0.75 门把手挂起闸）2026.10.29
    m_bDesktopShown = FALSE;            // 未处于显示桌面态 2026.10.30
    m_bStop=false;
    m_bFirstShow=true;
    m_hRightMouseItem=NULL;
    m_hTreeDropHi=NULL;                 // 图标拖动悬停的树文件夹节点 2026.10.27
    m_hSplitter=NULL;                   // 2026.10.20
    m_iIconWidth=ICON_PANEL_DEF_WIDTH;  // 2026.10.20
    m_bSplitDrag=FALSE;                 // 2026.10.20
    m_bIconRight=FALSE;                 // 2026.10.20
    m_iIconMouseItem=-1;                // 2026.10.20
    m_iIconMouseGroup=-1;               // 图标区右键所在分组 2026.10.26
    m_hIconJumpMenu=NULL;               // 图标区「最近打开」子菜单判据句柄 v1.0.159
    m_dwIconJumpTick=0;                 // 图标区 Jump List 缓存时刻 v1.0.159
    m_iGroupDragIdx=-1;                 // 分组条高度拖动中分组 2026.10.26
    m_iGroupDragH0=0;                   // 分组条高度拖动起始高 2026.10.26
    m_pntGroupDragStart=CPoint(0,0);    // 分组条高度拖动起始点 2026.10.26
    m_iIconPanelFree=0;                 // 图标区底部空闲（布局时更新）2026.10.26
    m_bCapCloseHot=FALSE;               // 自绘标题栏关闭钮悬停 2026.10.21
    m_iCapMenuHot=-1;                   // 自绘标题栏菜单项悬停 2026.10.21
    m_iCapMenuW=52;                     // 兜底，OnInitDialog 实测后覆盖（防测量异常退化现状）2026.10.22
    m_dwFrontRetryTick=0;               // 展开期置前组合拳限频基准 2026.10.23
    m_iCoverStreak=0;                   // 带内顶回连续失败拍数（escalate 判定基准）2026.11.04
    m_iCoverCalm=0;                     // 遮挡压制快拍连续无遮挡拍数 v1.0.104
    m_bCoverFast=FALSE;                 // 遮挡压制快拍布防标志 v1.0.104
    m_bPoolPrewarm=FALSE;               // 搜索池空闲维护拍首拍未过 v1.0.188
    m_dwEdgeWakeTick=0;                 // 贴边唤出时刻（保持期/伪离开判定基准）2026.10.27
    m_iEdgeShrinkDelay=QT_EDGE_SHRINK_DEF_MS;  // 唤出保持期=离开后自动折叠延时（LoadConfig 覆盖）2026.11.27
    m_dwLastShrinkTick=0;               // 最近收缩时刻（防振荡闸基准；0=从未收缩过不设闸）2026.10.28
    m_dwLastRebuildTick=0;              // 图标分组控件重建限频基准 2026.10.28
    m_dwTmeRearmTick=0;                 // TME_LEAVE 重新武装限频基准 2026.10.28
    m_hVSplitter=NULL;                  // 树↔窗口列表竖向分隔条 2026.10.27
    m_iWndListHeight=QT_WNDLIST_DEF_H;  // 窗口列表高度（LoadConfig 覆盖）2026.10.27
    m_bVSplitDrag=FALSE;                // 竖向分隔条拖动中 2026.10.27
    m_bWndListCollapsed=FALSE;          // 窗口列表折叠态（LoadConfig 覆盖）2026.11.22
    m_bVSplitArrowHover=FALSE;          // 分隔条箭头悬停高亮 2026.11.22
    m_bVSplitTrackLeave=FALSE;          // 分隔条 TME_LEAVE 跟踪标志 2026.11.22
    m_pntVSplitLast=CPoint(0,0);        // 竖向分隔条拖动基准点 2026.10.27
    m_iWndListTick=0;                   // 窗口列表周期刷新计数 2026.10.27
    m_iSysAreaH=0;                      // 系统区高度（InitIconPanel 按主屏 DPI 算定一次）2026.10.30
    m_bCtxMenuOpen=FALSE;               // 无上下文菜单弹出（弹出期贴边不收缩）2026.10.31
}

CQuickToolDlg::~CQuickToolDlg(){
    // 删除托盘图标
    // m_tiIcon.RemoveIcon();
    ClearIconGroups();                  // 分组列表/图像列表/OLE目标/分组条（堆对象）2026.10.26
}

void CQuickToolDlg::DoDataExchange(CDataExchange* pDX)
{
    CDialogEx::DoDataExchange(pDX);
    DDX_Control(pDX,IDC_TVW_FOLDER,m_tvwFolder);
    // 图标区列表 2026.10.26 起按分组动态创建（模板控件已从资源移除），不再 DDX
}

// Shell 钩子注册消息号：RegisterShellHookWindow 后系统以此消息投递窗口事件（任务栏自身
// 收到同款消息才重画按钮），MFC 经 ON_REGISTERED_MESSAGE 接入 2026.10.30
UINT CQuickToolDlg::s_uMsgShellHook = ::RegisterWindowMessage(_T("SHELLHOOK"));

BEGIN_MESSAGE_MAP(CQuickToolDlg, CDialogEx)
    ON_WM_NCCALCSIZE()
    ON_WM_NCHITTEST()
    ON_WM_MOUSEACTIVATE()                              // 系统区带点击不激活主窗 2026.10.30
    ON_WM_NCPAINT()
    ON_WM_LBUTTONDOWN()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_MESSAGE(WM_APP+301,OnEdgeBarNotify)
    ON_MESSAGE(WM_APP+312,OnEdgeFlashActivate)   // 边条闪烁图标点击→激活对应窗口 2026.11.24
    ON_MESSAGE(WM_APP+310,OnSelfPunchTest)   // 前台拳节流自测钩子（QTL_selftest.flag 保护）2026.11.03
    ON_MESSAGE(WM_APP+311,OnStartupPrivilegeCheck)   // 启动期低完整性提权引导（v1.0.139）2026.11.17
    ON_MESSAGE(QT_WM_CATALOG_REBUILT,OnCatalogRebuilt)   // 搜索池后台重建完成→收线换池（v1.0.193）
    ON_WM_SYSCOMMAND()
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_QUERYDRAGICON()
    ON_WM_CLOSE()
    ON_WM_SHOWWINDOW()
    ON_WM_MOVE()
    ON_WM_TIMER()
    ON_COMMAND(ID_MENU_ADD_PATH,&CQuickToolDlg::OnMenuAddPath)
    ON_WM_SIZE()
    ON_WM_MOVING()
    ON_COMMAND(ID_EXIT,&CQuickToolDlg::OnExit)
    ON_WM_DESTROY()
    ON_COMMAND(ID_REFRESH,&CQuickToolDlg::OnRefresh)
    ON_NOTIFY(NM_CLICK,IDC_TVW_FOLDER,&CQuickToolDlg::OnClickTvwFolder)
    ON_COMMAND(ID_MENU_PATH_MANAGE,&CQuickToolDlg::OnMenuPathManage)
    ON_NOTIFY(NM_RCLICK, IDC_TVW_FOLDER, &CQuickToolDlg::OnRclickTvwFolder)
    ON_COMMAND(ID_POPMENU_DELETE, &CQuickToolDlg::OnPopmenuDeleteFile)
    ON_COMMAND(ID_POPMENU_ADD, &CQuickToolDlg::OnPopmenuAdd)
    ON_COMMAND(ID_POPMENU_ADD_FOLDER, &CQuickToolDlg::OnPopmenuAddFolder)
    ON_COMMAND(ID_POPMENU_CREATE_FOLDER, &CQuickToolDlg::OnPopmenuCreateFolder)
    ON_COMMAND(ID_POPMENU_32785, &CQuickToolDlg::OnPopmenu32785)
    ON_WM_DROPFILES()
    ON_COMMAND(ID_POPMENU_RENAME,&CQuickToolDlg::OnPopmenuRename)
    ON_COMMAND(ID_POPMENU_COPY_PATH,&CQuickToolDlg::OnPopmenuCopyPath)
    ON_COMMAND(ID_POPMENU_COPY_NAME,&CQuickToolDlg::OnPopmenuCopyName)
    ON_COMMAND(ID_POPMENU_OPEN_FOLDER,&CQuickToolDlg::OnPopmenuOpenFolder)
    ON_COMMAND(ID_MENU_ABOUT,CQuickToolDlg::OnAbout)
    ON_NOTIFY(TVN_SELCHANGED,IDC_TVW_FOLDER,&CQuickToolDlg::OnTvnSelchangedTvwFolder)
    ON_MESSAGE(WM_ICON_NOTIFY, OnTrayNotification)
    ON_MESSAGE(WM_ICONBAR_LAUNCH, OnIconBarLaunch)
    ON_COMMAND(ID_POPMENU_OPEN_FOLDER_WITH_SHORTCUT,&CQuickToolDlg::OnPopmenuOpenFolderWithShortcut)
    ON_COMMAND(ID_POPMENU_ICON_DELETE,&CQuickToolDlg::OnPopmenuIconDelete)          // 2026.10.20
    ON_COMMAND(ID_POPMENU_ICON_OPENFOLDER,&CQuickToolDlg::OnPopmenuIconOpenFolder)  // 2026.10.20
    ON_COMMAND(ID_POPMENU_ICON_PROPERTY,&CQuickToolDlg::OnPopmenuIconProperty)      // 修改属性 2026.10.21
    ON_COMMAND(ID_POPMENU_ICON_COPY_PATH,&CQuickToolDlg::OnPopmenuIconCopyPath)    // 图标区右键复制路径 2026.12.09
    ON_MESSAGE(WM_QT_GROUPBAR_NOTIFY,OnGroupBarNotify)                              // 分组条通知 2026.10.26
    ON_MESSAGE(WM_QT_FIRST_REFRESH,OnFirstShowRefresh)                              // 首次显示后异步刷树 2026.10.28                              // 分组条通知 2026.10.26
    ON_REGISTERED_MESSAGE(CQuickToolDlg::s_uMsgShellHook,OnShellHook)               // Shell 钩子：窗口事件驱动列表行刷新 2026.10.30
    ON_COMMAND(ID_POPMENU_GRP_ADD,&CQuickToolDlg::OnPopmenuGrpAdd)                  // 添加分组 2026.10.26
    ON_COMMAND(ID_POPMENU_GRP_RENAME,&CQuickToolDlg::OnPopmenuGrpRename)            // 重命名分组 2026.10.26
    ON_COMMAND(ID_POPMENU_GRP_DELETE,&CQuickToolDlg::OnPopmenuGrpDelete)            // 删除分组 2026.10.26
    ON_COMMAND(ID_MENU_LANG_ENGLISH,&CQuickToolDlg::OnMenuLangEnglish)              // 2026.10.22
    ON_COMMAND(ID_MENU_LANG_CHINESE,&CQuickToolDlg::OnMenuLangChinese)
    ON_COMMAND(ID_MENU_THEME_LIGHT,&CQuickToolDlg::OnMenuThemeLight)
    ON_COMMAND(ID_MENU_THEME_DARK,&CQuickToolDlg::OnMenuThemeDark)
    ON_COMMAND(ID_MENU_SETTINGS,&CQuickToolDlg::OnMenuSettings)                     // 设置页（开机启动）2026.11.03
    ON_COMMAND(8,&CQuickToolDlg::OnIconJumpMore)                                    // 图标区「更多 ...」v1.0.159
    ON_COMMAND_RANGE(200,219,&CQuickToolDlg::OnIconJumpItem)                        // 图标区「最近打开」条目 v1.0.159
    ON_WM_INITMENUPOPUP()                                           // 树右键「最近打开」懒填充（v1.0.164，弹出 owner=主对话框）
    ON_WM_ENTERMENULOOP()
    ON_WM_EXITMENULOOP()
END_MESSAGE_MAP()


LRESULT CQuickToolDlg::OnTrayNotification(WPARAM wParam,LPARAM lParam)
{
    if(LOWORD(lParam) == WM_LBUTTONDBLCLK){
        BOOL bShow=this->IsWindowVisible();
        if(!bShow) {
            //this->ShowWindow(SW_SHOW);
            AfxGetApp()->GetMainWnd()->ShowWindow(SW_SHOW);
            ::SetForegroundWindow(AfxGetApp()->GetMainWnd()->GetSafeHwnd());
        }
        else{
            AfxGetApp()->GetMainWnd()->ShowWindow(SW_HIDE);
        }
        return 0;
    }
    return m_tiIcon.OnTrayNotification(wParam,lParam);
}

BOOL CQuickToolDlg::OnInitDialog()
{
    CDialogEx::OnInitDialog();

    // IDM_ABOUTBOX 系统命令在应用程序菜单的范围内。

    ASSERT((IDM_ABOUTBOX & 0xFFF0) == IDM_ABOUTBOX);
    ASSERT(IDM_ABOUTBOX < 0xF000);

    CMenu* pSysMenu = GetSystemMenu(FALSE);
    if (pSysMenu != NULL)
    {
        BOOL bNameValid;
        CString strAboutMenu;
        bNameValid = strAboutMenu.LoadString(IDS_ABOUTBOX);
        ASSERT(bNameValid);
        if (!strAboutMenu.IsEmpty())
        {
            pSysMenu->AppendMenu(MF_SEPARATOR);
            pSysMenu->AppendMenu(MF_STRING, IDM_ABOUTBOX, strAboutMenu);
        }
    }

    AfxOleInit();
    // 设置此对话框的图标。当应用程序主窗口不是对话框时，框架将自动

    //  执行此操作

    SetIcon(m_hIcon, TRUE);			// 设置大图标
    // 工具窗口标题栏矮，32px 大图当小图标会被裁剪不显；从 ico 提取 16px 档专作小图标 2026.10.21
    {
        HICON hSmall=(HICON)LoadImage(AfxGetInstanceHandle(),MAKEINTRESOURCE(IDR_MAINFRAME),IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_DEFAULTCOLOR);
        if(hSmall){
            SetIcon(hSmall, FALSE);
            DestroyIcon(hSmall);
        }else{
            SetIcon(m_hIcon, FALSE);
        }
    }

    LoadConfig();
    g_theSched.LoadFile();                          // 月历日程：读 exe 同目录 Schedule.ini（错过的不补，v1.0.174）
    SetWindowText(Format(_T("%s %s"), QtAppTitle(), DEF_APPLICATION_VER));   // 软件名随界面语言（须在 LoadConfig 读取语言后设置，自绘标题栏文字取自窗口标题）2026.10.22
    SetTimer(1,200,NULL);
    m_tvwFolder.SetOwner(this);
    m_dropTarget.SetOwner(this);
    m_dropTarget.Register(&m_tvwFolder);
    // 图标区面板级 OLE 目标（v1.0.70 缺陷①）：接住落在末组下方空闲区的
    // 资源管理器拖入，入末组；各组自己的注册目标优先命中，不冲突 2026.10.29
    m_dropIconPanel.SetOwner(this);
    m_dropIconPanel.SetLastGroupMode(TRUE);
    m_dropIconPanel.Register(this);
    InitIconPanel();                                    // 初始化图标区 2026.10.20

    // Shell 钩子（任务栏同源事件）：窗口标题/图标变化由系统消息驱动窗口列表行级刷新，
    // 免轮询重取图标（闲时零开销）2026.10.30；本程序常提权运行，UIPI 默认拦截较低完整性
    // 进程（explorer）投来的消息，须显式放行该注册消息（同款问题见 .scf 特判注释）
    ::RegisterShellHookWindow(m_hWnd);
    if (s_uMsgShellHook) ::ChangeWindowMessageFilterEx(m_hWnd, s_uMsgShellHook, MSGFLT_ALLOW, NULL);
    // 经典 WM_DROPFILES 拖放投递放行（v1.0.119）：本程序常提权运行，UIPI 默认拦低完整性
    // 进程（explorer）投来的消息；OLE 注册目标不受影响，但 WS_EX_ACCEPTFILES 兜底路径
    // （对话框/树/分组列表各自的 OnDropFiles）在提权态会被静默丢弃——对三类拖放目标窗
    // 统一放行（同 ShellHook 先例）
    // v1.0.213 补链：经典拖放实际走 WM_DROPFILES → WM_COPYGLOBALDATA(0x0049) →
    // WM_COPYDATA 三段投递，DragQueryFile 取的 HDROP 数据经后两条跨进程消息送达；
    // 只放行 WM_DROPFILES 时提权实例（HIGH）对 MEDIUM explorer 拖入仍是静默丢弃
    // （本机实测 HIGH QuickTool + MEDIUM explorer 拖放无反应，AddDateToFile 三链全放
    // 行即正常）。v1.0.212 曾只对主窗 Ex 放行三链，树/分组列表子窗仍只放行第一条，
    // 拖到树/图标区仍无反应——改按 AddDateToFile 形态用进程级 ChangeWindowMessageFilter
    // 三链全放行，天然覆盖对话框、树、各分组列表及后续动态建组（v1.0.119 起的逐窗
    // Ex 放行随之废弃）。
    ::ChangeWindowMessageFilter(WM_DROPFILES, MSGFLT_ALLOW);
    ::ChangeWindowMessageFilter(0x0049, MSGFLT_ALLOW);   // WM_COPYGLOBALDATA
    ::ChangeWindowMessageFilter(WM_COPYDATA, MSGFLT_ALLOW);

    ModifyStyleEx(WS_EX_APPWINDOW,WS_EX_TOOLWINDOW);
    // MFC 对话框即使模板无 WS_CAPTION 也会强制补上；标题栏已并入客户区自绘，
    // 此处强制移除系统标题栏（含其文字/关闭钮，DWM 下不重画）2026.10.21
    ModifyStyle(WS_CAPTION|WS_SYSMENU,0,SWP_FRAMECHANGED);
    // 缩放防闪（v1.0.113）2026.11.05：WS_CLIPCHILDREN 令父窗擦除/重绘不覆盖子控件矩形，
    // WS_EX_COMPOSITED 令父窗+全部子窗同帧合成后再上屏（拖拽缩放每帧一次 blit），
    // 消除「父窗底色先铺满、子控件再重绘」的两段式闪跳；Timer1 摘外部注入
    // WS_EX 的清单（TRANSPARENT|LAYERED|NOACTIVATE）不含 COMPOSITED，不会被误摘
    ModifyStyle(0,WS_CLIPCHILDREN);
    ModifyStyleEx(0,WS_EX_COMPOSITED);

    CStickWindow* pWindows=new CStickWindow();
    pWindows->SetWindow(m_hWnd);
    m_asStick.AddWindow(pWindows);

    // 贴边收缩边条：主窗口隐藏后由独立边条窗口做唤出把手 2026.10.21
    m_edgeBar.CreateEdgeBar(this,GetScreenHeight(),480);    // 初建；OnShowWindow 位置恢复后按主窗口实际高重建
    SyncFlashUI();                                      // 闪烁集启动恒空，喂零流量基准（边条无任务=6px 常态）2026.11.24

    //m_tiIcon.Create(this,WM_ICON_NOTIFY,Format("%s %s",DEF_APPLICATION_TITLE,DEF_APPLICATION_VER),m_hIcon,IDR_MENU_POP);

    // 标题栏 tooltip：悬停标题栏空白区显示当前版本提示（第二行随界面语言）2026.10.21/10.22
    if(m_tipCaption.Create(this,TTS_ALWAYSTIP|TTS_NOPREFIX)){
        m_tipCaption.SetMaxTipWidth(300);
        m_tipCaption.AddTool(this,Format(_T("%s %s\r\n%s"),QtAppTitle(),DEF_APPLICATION_VER,QtLS(QT_TXT_CAP_TIP)));
        m_tipCaption.SetDelayTime(TTDT_INITIAL,400);
    }

    // 量取当前语言"功能/帮助"文本宽 → 菜单钮宽（LoadConfig 已读语言；切换时 ApplyLanguage 重测）
    // （FR-1 实测+12 方案，2026.10.22 提取为 MeasureCapMenuWidth 支持语言切换复测）
    MeasureCapMenuWidth();

    // 启动期低完整性检测（v1.0.139）：延迟到 OnInitDialog 返回后的首个泵拍处理（WM_APP+311），
    // 同步弹模态框会重入消息泵、Timer1 打在半初始化窗上
    PostMessage(WM_APP+311,0,0);

    return TRUE;  // 除非将焦点设置到控件，否则返回 TRUE

}

// ==================== 自绘标题栏 ====================
// 系统 NC 标题栏在 WS_POPUP+TOOLWINDOW 组合下不绘制图标（DWM 合成 NC 时不走应用
// 绘制），NC 打补丁不可靠；改为标准 borderless 做法：WM_NCCALCSIZE 把系统标题栏
// 高度归零（客户区从窗口顶开始），标题栏画在客户区顶部：
// 图标+标题文字+关闭钮（悬停变红），拖动区 NCHITTEST 返回 HTCAPTION 2026.10.21
#define QT_CAPTION_H 30                             // 自绘标题栏高度

// 标题栏区（客户区坐标）
CRect CQuickToolDlg::GetCaptionRect() const{
    CRect rc;
    GetClientRect(&rc);
    return CRect(0,0,rc.right,QT_CAPTION_H);
}
// 关闭钮（客户区坐标）
CRect CQuickToolDlg::GetCaptionCloseRect() const{
    CRect rc=GetCaptionRect();
    return CRect(rc.right-34,4,rc.right-8,QT_CAPTION_H-4);
}
// 标题栏菜单项矩形（功能/帮助；退出钮已由 × 承担 2026.10.21）
CRect CQuickToolDlg::GetCaptionMenuRect(int a_iIdx) const{
    CRect rc=GetCaptionRect();
    int iRight=rc.right-40;                         // 关闭钮左侧
    int iW=m_iCapMenuW>0?m_iCapMenuW:52;            // 实测宽；异常时退化为原 52px 方案 2026.10.22
    return CRect(iRight-iW-(1-a_iIdx)*iW,6,iRight-(1-a_iIdx)*iW,QT_CAPTION_H-6);
}

// NCCALCSIZE：完全 borderless——窗口无 NC 区域，客户区=整个窗口矩形，
// 标题栏画在客户区顶部，边缘缩放由 NCHITTEST 手工命中实现 2026.10.21
void CQuickToolDlg::OnNcCalcSize(BOOL bCalcValidRects, NCCALCSIZE_PARAMS* lpncsp)
{
    // 不调基类：客户区=窗口矩形（无标题栏/无边框），一切界面元素都在客户区内自绘
}

// 自绘标题栏（客户区顶部 QT_CAPTION_H 条带，配色随主题、按钮文字随语言）2026.10.21/10.22
void CQuickToolDlg::DrawCaptionBar(CDC* pDC)
{
    CRect rcCap=GetCaptionRect();
    BOOL bActive=(::GetForegroundWindow()==GetSafeHwnd());
    // 渐变条（与关于窗口头部一致，取色走主题表）
    QtGradientH(pDC,rcCap,QtColors().crCap1,QtColors().crCap2);
    // 16px 应用图标
    HICON hIcon=(HICON)LoadImage(AfxGetInstanceHandle(),MAKEINTRESOURCE(IDR_MAINFRAME),IMAGE_ICON,16,16,LR_DEFAULTCOLOR);
    if(hIcon){
        int iX=6, iY=(QT_CAPTION_H-16)/2;
        ::DrawIconEx(pDC->GetSafeHdc(),iX,iY,hIcon,16,16,0,NULL,DI_NORMAL);
        DestroyIcon(hIcon);
    }
    // 标题文字
    if(!m_ftCaption.GetSafeHandle()){
        NONCLIENTMETRICS ncm={0};
        ncm.cbSize=sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
        ncm.lfCaptionFont.lfHeight=-12;
        m_ftCaption.CreateFontIndirect(&ncm.lfCaptionFont);
    }
    CFont* pOld=pDC->SelectObject(&m_ftCaption);
    pDC->SetBkMode(TRANSPARENT);
    pDC->SetTextColor(bActive?QtColors().crCapText:QtColors().crCapTextIdle);
    CString sTitle;
    GetWindowText(sTitle);
    // 标题文字区动态计算：图标右侧(28) 到 最左菜单钮左侧，按当前宽度自适应，
    // 窄窗口才出现省略号 2026.10.21
    {
        CRect rcFirstMenu=GetCaptionMenuRect(0);
        int iTextRight=max(rcFirstMenu.left-8, 40);     // 至少留 40px，避免负宽
        pDC->DrawText(sTitle,CRect(28,0,iTextRight,QT_CAPTION_H),DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    }
    // 标题栏菜单项（功能/帮助），替代原 NC 菜单栏；退出由 × 关闭钮承担 2026.10.21
    const LPCTSTR aMenus[]={QtLS(QT_TXT_CAP_MENU),QtLS(QT_TXT_CAP_HELP)};
    for(int i=0;i<2;i++){
        CRect rcMenu=GetCaptionMenuRect(i);
        // 悬停高亮：圆角块（色随主题），高亮时文字白色保持清晰 2026.10.21/10.22
        if(m_iCapMenuHot==i) AboutRoundRect(pDC,rcMenu,4,QtColors().crCapHot,QtColors().crCapHot);
        pDC->SetTextColor(m_iCapMenuHot==i?RGB(255,255,255):QtColors().crCapMenuText);
        pDC->DrawText(aMenus[i],&rcMenu,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }
    pDC->SelectObject(pOld);
    // 关闭钮（悬停变红）
    CRect rcClose=GetCaptionCloseRect();
    if(m_bCapCloseHot) AboutRoundRect(pDC,rcClose,5,RGB(226,74,74),RGB(226,74,74));
    CFont* pOld2=pDC->SelectObject(&m_ftCaption);
    pDC->SetTextColor(m_bCapCloseHot?RGB(255,255,255):RGB(200,212,235));
    pDC->DrawText(_T("✕"),&rcClose,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    pDC->SelectObject(pOld2);
}

void CQuickToolDlg::OnNcPaint()
{
    CDialogEx::OnNcPaint();
    // 标题栏已并入客户区自绘（DrawCaptionBar），NC 无需补画
}

// 标题栏菜单项点击：功能/帮助弹出对应子菜单，退出关闭 2026.10.21
void CQuickToolDlg::OnCaptionMenu(int a_iIdx){
    CMenu menu;
    if(menu.LoadMenu(IDR_MENU1)){
        CMenu* pSub=NULL;
        if(a_iIdx==0) pSub=menu.GetSubMenu(0);          // 功能
        else if(a_iIdx==1) pSub=menu.GetSubMenu(1);     // 帮助
        if(pSub){
            QtLocalizeMenu(pSub);                       // 弹出前按当前语言取词（资源保持中文）2026.10.22
            if(a_iIdx==0) QtCheckLangTheme(pSub);       // 功能菜单：语言/主题子菜单打单选圆点显示当前选择 2026.10.22
            CRect rc=GetCaptionMenuRect(a_iIdx);
            ClientToScreen(&rc);
            // TrackPopupMenu 要求属主窗口在前台，否则菜单弹出不接收点击、
            // 点外部也不消失，会一直挂在屏幕上（实测残留屏幕中间）2026.10.21
            SetForegroundWindow();
            KillTimer(1);
            m_bCtxMenuOpen=TRUE;                        // 弹出期贴边不收缩（UpdateEdgeShrink/OnMouseLeave 挂起）2026.10.31
            pSub->TrackPopupMenu(TPM_LEFTALIGN|TPM_BOTTOMALIGN|TPM_RIGHTBUTTON,rc.left,rc.top,this);
            m_bCtxMenuOpen=FALSE;
            // 菜单关闭后补一次置前（TrackPopupMenu 消息泵结束后窗口可能失活）
            PostMessage(WM_NULL);
            SetForegroundWindow();
            SetTimer(1,200,NULL);
            return;
        }
    }
}

// ==================== 选择语言/选择主题（菜单命令实现）2026.10.22 ====================
// 切换语言：更新运行时语言并立即生效——重测标题栏按钮文本宽度、tooltip 换词、
// 整窗重绘；菜单每次弹出经 QtLocalizeMenu 按当前语言取词，无需重建；选择持久化 Config.ini
void CQuickToolDlg::ApplyLanguage(QT_LANG a_eLang){
    if(g_eQtLang==a_eLang) return;
    if(m_wndSysArea.GetSafeHwnd() && m_wndSysArea.IsStartMenuOpen()) m_wndSysArea.CloseSysPopups();   // v1.0.93：免活窗重排重绘竞态（词条/宽度即时生效）
    g_eQtLang=a_eLang;
    SaveConfig();
    SetWindowText(Format(_T("%s %s"),QtAppTitle(),DEF_APPLICATION_VER));    // 软件名随语言即时切换（DrawCaptionBar 取窗口标题绘制）2026.10.22
    MeasureCapMenuWidth();      // 英文按钮文本与中文宽度不同，重测 m_iCapMenuW
    UpdateCaptionTooltip();
    RedrawWindow(NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
}

// 切换主题：亮=2026.10.21 以来现行配色，暗=深灰蓝配色。标题栏/客户区/树/图标区/
// 分隔条/关于窗/收缩边条取色均走 QtColors()（或 g_eQtTheme），切换后整窗重绘即完成换肤
void CQuickToolDlg::ApplyTheme(QT_THEME a_eTheme){
    if(g_eQtTheme==a_eTheme) return;
    if(m_wndSysArea.GetSafeHwnd() && m_wndSysArea.IsStartMenuOpen()) m_wndSysArea.CloseSysPopups();   // v1.0.93：配色即时生效，免活窗残留旧主题
    g_eQtTheme=a_eTheme;
    SaveConfig();
    m_ilTreeImages.SetBkColor(QtColors().crCtrlBk); // 树图标底随主题（暗主题保持白底会露白块）
    // 图标区各组图像列表/列表底色 + 窗口列表底色随主题（2026.11.10 修暗主题图标白底）
    for(int gI=0;gI<m_aIconGroups.GetSize();gI++){
        QT_ICON_GROUP* pG=m_aIconGroups[gI];
        if(pG&&pG->pImgs&&pG->pImgs->GetSafeHandle()) pG->pImgs->SetBkColor(QtColors().crCtrlBk);
        if(pG&&pG->pList&&pG->pList->GetSafeHwnd()){
            pG->pList->SendMessage(LVM_SETBKCOLOR,0,(LPARAM)QtColors().crCtrlBk);
            COLORREF crTx=(g_eQtTheme==QT_THEME_DARK)?QtColors().crTreeText:RGB(0,0,0);
            pG->pList->SendMessage(LVM_SETTEXTCOLOR,0,(LPARAM)crTx);
            pG->pList->SendMessage(LVM_SETTEXTBKCOLOR,0,(LPARAM)QtColors().crCtrlBk);
        }
    }
    if(m_wndList.m_ilWnd.GetSafeHandle()) m_wndList.m_ilWnd.SetBkColor(QtColors().crCtrlBk);
    if(GetSafeHwnd()) m_wndList.SendMessage(LVM_SETBKCOLOR,0,(LPARAM)QtColors().crCtrlBk);
    RedrawWindow(NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    if(m_edgeBar.GetSafeHwnd() && m_edgeBar.IsWindowVisible()) m_edgeBar.Invalidate(FALSE); // 边条把手同色系
    m_wndSysArea.OnThemeChanged();  // 系统区：托盘图标白模板按主题重着色（箭头/底色随 OnPaint 自适应）2026.10.31
}

// 量取当前语言"功能/帮助"按钮文本宽 → 菜单钮宽=实测+12（初始化与语言切换时调用）2026.10.22
void CQuickToolDlg::MeasureCapMenuWidth(){
    if(!m_ftCaption.GetSafeHandle()){
        NONCLIENTMETRICS ncm={0};
        ncm.cbSize=sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
        ncm.lfCaptionFont.lfHeight=-12;             // 与 DrawCaptionBar 同参
        m_ftCaption.CreateFontIndirect(&ncm.lfCaptionFont);
    }
    CClientDC dc(this);
    CFont* pOldFt=dc.SelectObject(&m_ftCaption);
    int iMaxW=0;
    const LPCTSTR aCapMenus[]={QtLS(QT_TXT_CAP_MENU),QtLS(QT_TXT_CAP_HELP)};
    for(int i=0;i<2;i++){
        CRect rcTxt(0,0,0,0);
        dc.DrawText(aCapMenus[i],&rcTxt,DT_CALCRECT|DT_SINGLELINE);
        if(rcTxt.Width()>iMaxW) iMaxW=rcTxt.Width();
    }
    dc.SelectObject(pOldFt);
    m_iCapMenuW=iMaxW+12;                           // 测量异常时构造兜底 52 生效（异常时此值≈12+0）
}

// 标题栏 tooltip 按当前语言换词（标题+版本+操作提示）2026.10.22
void CQuickToolDlg::UpdateCaptionTooltip(){
    if(!m_tipCaption.GetSafeHwnd()) return;
    m_tipCaption.UpdateTipText(Format(_T("%s %s\r\n%s"),QtAppTitle(),DEF_APPLICATION_VER,QtLS(QT_TXT_CAP_TIP)),this);
}

// 选择语言：English / 简体中文（命令路由自语言子菜单）2026.10.22
void CQuickToolDlg::OnMenuLangEnglish(){
    ApplyLanguage(QT_LANG_EN);
}
void CQuickToolDlg::OnMenuLangChinese(){
    ApplyLanguage(QT_LANG_ZH);
}
// 选择主题：亮 / 暗（命令路由自主题子菜单）2026.10.22
void CQuickToolDlg::OnMenuThemeLight(){
    ApplyTheme(QT_THEME_LIGHT);
}
void CQuickToolDlg::OnMenuThemeDark(){
    ApplyTheme(QT_THEME_DARK);
}
// 设置页（v1.0.98）：功能菜单「设置」弹出，含开机自动启动项；v1.0.155 增自动折叠延时项
// 模态期同关于窗闸（m_bAboutOpen）：门把手/边条唤出与置顶维护链挂起，防模态死锁
void CQuickToolDlg::OnMenuSettings(){
    m_bAboutOpen = TRUE;                    // 模态窗在场：唤出链挂起（复用关于窗闸）
    CDlgSettings dlg(&m_iEdgeShrinkDelay);  // 确定即回写延时并立即生效（无需重启）2026.11.27
    dlg.DoModal();
    m_bAboutOpen = FALSE;
}

// 命中测试：四边/四角 6px 内返回缩放命中（borderless 手工缩放），
// 自绘标题栏区域返回 HTCAPTION（拖动），关闭钮/菜单钮返回 HTCLIENT
LRESULT CQuickToolDlg::OnNcHitTest(CPoint point)
{
    // 边缘缩放：窗口四周 6 像素热区（贴边收缩态不启用，避免与贴边吸附冲突）
    CRect rcWin;
    GetWindowRect(&rcWin);
    BOOL bShrinked=IsStickRight();                  // 收缩态窗口探出屏幕，缩放无意义
    const int iEdge=6;
    BOOL bL=(point.x-rcWin.left)<iEdge;
    BOOL bR=(rcWin.right-point.x)<=iEdge;
    BOOL bT=(point.y-rcWin.top)<iEdge;
    BOOL bB=(rcWin.bottom-point.y)<=iEdge;
    if(!bShrinked){
        if(bT && bL) return HTTOPLEFT;
        if(bT && bR) return HTTOPRIGHT;
        if(bB && bL) return HTBOTTOMLEFT;
        if(bB && bR) return HTBOTTOMRIGHT;
        if(bL) return HTLEFT;
        if(bR) return HTRIGHT;
        if(bT) return HTTOP;
        if(bB) return HTBOTTOM;
    }
    CPoint pnt=point;
    ScreenToClient(&pnt);
    CRect rcCap=GetCaptionRect();
    if(rcCap.PtInRect(pnt)){
        if(GetCaptionCloseRect().PtInRect(pnt)) return HTCLIENT;    // 关闭钮按客户区点击处理
        for(int i=0;i<2;i++){                                       // 菜单项按客户区点击处理
            if(GetCaptionMenuRect(i).PtInRect(pnt)) return HTCLIENT;
        }
        return HTCAPTION;                                           // 其余标题栏区域=拖动
    }
    return HTCLIENT;                                    // 全客户区窗口，无其余 NC 区域
}

// 系统区带（托盘镜像+时钟）点击不激活主窗（FR-5.3 任务栏语义：点托盘图标不把任务栏
// 变前台）。WM_MOUSEACTIVATE 的路由两说（发被点子窗经 DefWindowProc 上抛 / 直发顶层
// 父窗），本处理器按光标实测命中判据兜底，与 CSysAreaWnd::OnMouseActivate 双保险；
// 其余区域维持默认激活行为 2026.10.30
int CQuickToolDlg::OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message)
{
    POINT ptCur;
    if(::GetCursorPos(&ptCur)){
        CWnd* pWndPt=WindowFromPoint(ptCur);
        if(pWndPt!=NULL && pWndPt->GetSafeHwnd()==m_wndSysArea.GetSafeHwnd())
            return MA_NOACTIVATE;                       // 不激活但照常投递鼠标消息（点击转发照常）
    }
    return CDialogEx::OnMouseActivate(pDesktopWnd, nHitTest, message);
}

void CQuickToolDlg::OnLButtonDown(UINT nFlags, CPoint point)
{
    if(GetCaptionCloseRect().PtInRect(point)){
        PostMessage(WM_CLOSE);
        return;
    }
    for(int i=0;i<2;i++){
        if(GetCaptionMenuRect(i).PtInRect(point)){
            OnCaptionMenu(i);
            return;
        }
    }
    CDialogEx::OnLButtonDown(nFlags, point);
}

void CQuickToolDlg::OnMouseMove(UINT nFlags, CPoint point)
{
    BOOL bHot=GetCaptionCloseRect().PtInRect(point);
    int iMenuHot=-1;
    int iMenuCount=2;                       // 功能/帮助（退出已由 × 承担）
    for(int i=0;i<iMenuCount;i++){
        if(GetCaptionMenuRect(i).PtInRect(point)) iMenuHot=i;
    }
    if(bHot!=m_bCapCloseHot || iMenuHot!=m_iCapMenuHot){
        m_bCapCloseHot=bHot;
        m_iCapMenuHot=iMenuHot;
        InvalidateRect(GetCaptionRect(),FALSE);
    }
    // 标题栏 tooltip：仅在标题栏空白区（非按钮）时转发鼠标消息 2026.10.21
    if(GetCaptionRect().PtInRect(point) && !bHot && iMenuHot<0){
        MSG msg={m_hWnd,WM_MOUSEMOVE,nFlags,(point.y<<16)|point.x,0,0};
        m_tipCaption.RelayEvent(&msg);
    }
    CDialogEx::OnMouseMove(nFlags, point);
}

void CQuickToolDlg::OnSysCommand(UINT nID, LPARAM lParam)
{
    if ((nID & 0xFFF0) == IDM_ABOUTBOX)
    {
        m_bAboutOpen = TRUE;                // 关于窗模态中：门把手唤出链挂起（v1.0.75）2026.10.29
        CAboutDlg dlgAbout;
        dlgAbout.DoModal();
        m_bAboutOpen = FALSE;
    }
    else
    {
        CDialogEx::OnSysCommand(nID, lParam);
    }
}

// 如果向对话框添加最小化按钮，则需要下面的代码

//  来绘制图标。对于使用文档/视图模型的 MFC 应用程序，

//  这将由框架自动完成。


void CQuickToolDlg::OnPaint()
{
    if (IsIconic())
    {
        CPaintDC dc(this); // 用于绘制的设备上下文

        SendMessage(WM_ICONERASEBKGND, reinterpret_cast<WPARAM>(dc.GetSafeHdc()), 0);

        // 使图标在工作区中居中
        int cxIcon = GetSystemMetrics(SM_CXICON);
        int cyIcon = GetSystemMetrics(SM_CYICON);
        CRect rect;
        GetClientRect(&rect);
        int x = (rect.Width() - cxIcon + 1) / 2;
        int y = (rect.Height() - cyIcon + 1) / 2;

        // 绘制图标
        dc.DrawIcon(x, y, m_hIcon);
    }
    else
    {
        // 不调基类（其内部 BeginPaint 一次后再次构造 CPaintDC 裁剪不可靠）：
        // 对话框背景交给 WM_ERASEBKGND，这里只画自绘标题栏 2026.10.21
        CPaintDC dc(this);
        DrawCaptionBar(&dc);
    }
}

// 擦除阶段即画标题栏渐变与客户区底色（resize 时先于 OnPaint 上屏，消除残影/白闪）
BOOL CQuickToolDlg::OnEraseBkgnd(CDC* pDC)
{
    CRect rc;
    GetClientRect(&rc);
    // 客户区整体底色（标题栏以下部分，接近控件区背景；随主题取色 2026.10.22）
    pDC->FillSolidRect(rc,QtColors().crClient);
    // 标题栏渐变直接画上（DrawCaptionBar 后续在 OnPaint 叠加按钮与文字）
    DrawCaptionBar(pDC);
    return TRUE;                            // 已自行擦除，不再走系统白底
}

//当主对话框是最小化时系统调用此函数获取光标
// TODO: 在此添加消息处理程序代码
HCURSOR CQuickToolDlg::OnQueryDragIcon()
{
    return static_cast<HCURSOR>(m_hIcon);
}

void CQuickToolDlg::OnDestroy()
{
    if (!IsIconic()) {
    }
    g_theCatalog.ShutdownAsync();   // v1.0.193：后台池重建线程收线（置取消→Wait 3s→CloseHandle；先于窗口销毁，防线程回调已死窗）
    if(m_wndSysArea.GetSafeHwnd()) m_wndSysArea.CloseSysPopups();   // v1.0.93：先收开始菜单（保焦点归还路径；CloseSysPopups 幂等，既有弹出物一并收）
    m_asStick.SaveConfig(GetAppExePath()+_T("QuickPos.ini"));
    SaveConfig();
    g_theCatalog.SaveRecent();          // v1.0.93：最近程序落盘（脏检查；防抖余量在此一次性收口）
    SaveIconWidth();            // 图标区宽度持久化 2026.10.20
    SaveWndListHeight();        // 窗口列表高度持久化 2026.10.27
    ::DeregisterShellHookWindow(m_hWnd);     // 注销 Shell 钩子（窗口将销毁，防注册残留）2026.10.30
    g_theSched.StopAlarm();                      // 日程闹钟停止（提醒窗若在场随主窗销毁亦自停，v1.0.174）

    CDialogEx::OnDestroy();
}

void CQuickToolDlg::OnClose()
{
    CDialogEx::OnClose();
}

void CQuickToolDlg::OnShowWindow(BOOL bShow,UINT nStatus)
{
    CDialogEx::OnShowWindow(bShow,nStatus);
    if(!m_bFirstShow) return;
    m_bFirstShow=false;
    m_asStick.LoadConfig(GetAppExePath()+_T("QuickPos.ini"));

    // 位置已恢复：按主窗口实际高度重建边条（高=主窗口高，垂直居中）2026.10.21
    {
        CRect rc;
        GetWindowRect(&rc);
        m_edgeBar.DestroyWindow();
        m_edgeBar.CreateEdgeBar(this,GetScreenHeight(),rc.Height());
        SyncFlashUI();                                  // 重建后重喂闪烁集（新窗 m_iFlashCount=0，任务在则即刻加宽亮条）2026.11.24
    }

    // 树刷新改为投递消息在窗口显示之后异步执行：全量 LoadFolder 含逐文件图标提取，
    // 条目多时秒级耗时，同步跑在 WM_SHOWWindow 会把首帧拖到数秒后（启动慢根因）2026.10.28
    PostMessage(WM_QT_FIRST_REFRESH,0,0);
}

void CQuickToolDlg::DealMouseMove(){
}

void CQuickToolDlg::OnMove(int x,int y){
    // 贴边收缩已改为"隐藏主窗口+边条把手"方案，主窗口不再变形移动（OnMove 仅记位置）2026.10.21
    BOOL bRight=IsStickRight()?TRUE:FALSE;
    if(bRight!=m_bIconRight){
        LayoutIconPanel();
    }
    //     CDialogEx::OnMove(x,y);
}

void CQuickToolDlg::OnMoving(UINT fwSide,LPRECT pRect)
{
    CDialogEx::OnMoving(fwSide,pRect);
    
}

// 贴边收缩状态机（新方案）：收缩=主窗口整体隐藏+边条窗口显示；
// 鼠标进入边条热区=唤出主窗口+隐藏边条；唤出后鼠标移出主窗口矩形才再次收缩。
// 支持贴左缘与贴右缘（边条把手随主窗口同侧）2026.10.21/10.22
// 贴边判定：主窗口贴近哪一缘返回哪侧（-1=左，1=右，0=未贴）2026.10.22
int CQuickToolDlg::GetStickEdge(){
    CRect rcWin;
    GetWindowRect(&rcWin);
    int iScreenWidth=GetScreenWidth();
    BOOL bNearLeft =(rcWin.left<=8);                    // 与原贴边判据同容差
    BOOL bNearRight=(rcWin.right>=iScreenWidth-8);
    if(bNearLeft) return -1;
    if(bNearRight) return 1;
    return 0;
}

// 贴边唤出展开 2026.10.23：定位+显示+整窗立即重绘（关重绘防白闪，唤出路径共用）。
// 置前策略 v1.0.55 重构（全程不激活+被盖才出拳+出拳后归还前台）：
// · 用户要求唤出不得改变当前激活窗口——阶梯①②③全部 SWP_NOACTIVATE，正常机器上
//   原子 show+TOPMOST 一步进置顶带最前、前台/焦点自始至终不动；
// · 本机窗口管控会静默丢弃进程内 z 提升（TOPMOST 位提不上、普通层提升也被丢），
//   激活是唯一可靠的置前手段——但只在 IsCoveredAbove 实测仍被盖时才出组合拳，
//   且置顶位点亮后立即 ::SetForegroundWindow 把前台还给唤出前的原窗口：
//   用户感知=激活窗口没变、主窗浮在置顶带最上；
// · 若出拳后仍被盖（管控最恶劣情形），保留前台不再归还（可见优先于礼让）。
// 前台有 DX 独占全屏程序时仅普通层显示让位（不激活不打断全屏），与边条同策略
// 返回值 2026.10.28：TRUE=已唤出；FALSE=被防振荡闸拦下（收缩后 QT_EDGE_REGATE_MS 内），
// 调用方据此决定是否隐藏边条——闸期内保持把手可见，光标仍在把手上有真实 WM_MOUSEMOVE 再唤出
// QtImeHoldAbove 声明见 stdafx.h（v1.0.111 起非 static：边条 EnsureTopmost 同挂让位闸）
BOOL CQuickToolDlg::ExpandAtEdge(int a_iX,int a_iY,int a_iW,int a_iH){
    // 防振荡闸 2026.10.28：收缩/唤出高频翻转既是用户所见"窗口一直闪"，又伴随图标分组
    // 控件高频销毁重建（COMCTL32 崩溃触发形态）；闸期内直接不唤出
    DWORD dwNow=::GetTickCount();
    if(m_dwLastShrinkTick!=0 && dwNow-m_dwLastShrinkTick<QT_EDGE_REGATE_MS){
        EdgeLog(_T("EXPAND gate-blocked (regate %ums)"),(unsigned)(dwNow-m_dwLastShrinkTick));
        return FALSE;
    }
    m_dwEdgeWakeTick=dwNow;                            // 唤出时刻：保持期与伪离开判定基准 2026.10.27
    BOOL bFull=CEdgeBarWnd::IsForegroundFullScreen(m_hWnd);
    // v1.0.108 输入法让位（用户指令同 EnsureMainTopmost）：唤出瞬时路径的出拳/压制/
    // 复插带顶同样会把主窗插到候选/组合串窗之上——有输入法族窗时跳过 ⑤ 与
    // 收口兜底拳（①-④ 可见性链保留：唤出本身是用户显式召唤，必须显示）；
    // 候选窗随组合关闭后，维护拍自动恢复常维护。
    // v1.0.111：硬 hold 含下方链（候选窗已被弹出窗压住的方向）+ 软预持（本进程持焦
    // 且输入法开启态）——唤出瞬时拳同样会拖弹出窗越候选窗，两级一并让位
    HWND hMenuWnd=m_wndSysArea.StartMenuSafeHwnd();
    BOOL bImeHold=QtImeHoldAbove(m_hWnd,hMenuWnd);
    BOOL bSoft=(!bImeHold && QtImeSoftHold());
    // v1.0.119 拖放期并入让位集：唤出 ①-④ 可见性链保留（拖文件到屏缘唤出面板必须
    // 显示才接得住放下），仅跳过 ⑤ 与收口兜底拳——出拳抢前台/挂源线程会杀掉进行中的拖放
    BOOL bDragHold=QtDragInProgress();
    // v1.0.203 折叠托盘溢出窗让位：用户点溢出钮弹出的系统面板（NotifyIconOverflowWindow，
    // TOPMOST）在场时，唤出 ① 把本窗插到置顶带最前会盖住它，⑤/收口兜底拳的激活组合拳
    // 会令面板自收——并入让位集：①-④ 可见性链照常（显示后立即沉到面板之下），仅跳过激活拳
    HWND hTrayOvf=QtTrayOverflowWnd();
    BOOL bHoldAny=bImeHold||bSoft||bDragHold||(hTrayOvf!=NULL);
    HWND hPrevFore=::GetForegroundWindow();            // 唤出前的前台窗口（出拳后归还对象）2026.10.27
    EdgeLog(_T("EXPAND full=%d prevFore=0x%p (%d,%d %dx%d)"),bFull,hPrevFore,a_iX,a_iY,a_iW,a_iH);
    // v1.0.114 唤出缺绘制修复（用户实报：唤出后主窗不画、hover 才画）：旧的「关重绘→
    // SWP_NOREDRAW 显示→重开重绘→同步强刷」压制组合与 v1.0.113 的 WS_EX_COMPOSITED
    // 表面管理冲突（画入表面未呈现，hover 失效才推新表面——WM_SETREDRAW+COMPOSITED
    // 已知问题形态）；COMPOSITED 本身已保证唤出过程一帧一屏无中间帧，移除旧压制措施
    // 回归系统默认显示+失效路径，末尾同步强刷保留作完整性保障
    if(bFull){
        SetWindowPos(&wndTop,a_iX,a_iY,a_iW,a_iH,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        EdgeLog(_T("EXPAND fullscreen-yield path done vis=%d"),IsWindowVisible()?1:0);
    }else{
        // ① 原子 显示+TOPMOST（不激活）：正常环境一步进置顶带，激活状态不受影响
        SetWindowPos(&wndTopMost,a_iX,a_iY,a_iW,a_iH,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        // ② 管控可能把 ① 整体静默吞掉（返回成功却连 show 一起丢，主窗仍不可见）——
        //    不可见则原参重发；可见但 TOPMOST 位未亮则补提（均不激活，均带 show 自保）
        if(!IsWindowVisible() || !(GetExStyle()&WS_EX_TOPMOST))
            SetWindowPos(&wndTopMost,a_iX,a_iY,a_iW,a_iH,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        // ③ 仍未进置顶带 → 普通层最前兜底（仍不激活，带 show）
        if(!(GetExStyle()&WS_EX_TOPMOST))
            SetWindowPos(&wndTop,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
        // ④ 整链全被吞的终极兜底：仍不可见就直接显示（不激活）——唤出必须可见
        if(!IsWindowVisible())
            ShowWindow(SW_SHOWNOACTIVATE);
        // v1.0.203：折叠托盘面板在场=显示后即沉到其下（① 已把本窗插到置顶带最前盖住它）
        if(hTrayOvf) QtYieldToTrayOverflow(m_hWnd,_T("EXPAND"));
        // ⑤ 实测仍被其它进程可见窗口盖住才激活组合拳（AttachThreadInput+SwitchToThisWindow
        //    穿透前台锁；收尾重申 TOPMOST）；置顶位点亮（遮挡解除）后立即把前台还原
        if(IsCoveredAbove() && bHoldAny){
            EdgeLog(_T("EXPAND hold skip punch ime=%d ovf=%d"),bImeHold?1:0,(hTrayOvf!=NULL)?1:0);
        }else if(IsCoveredAbove()){
            // v1.0.107 唤出瞬时路径：遮挡方立即现形+对抗压制（不等 200ms 维护拍——
            // 唤出第一眼就被盖正是用户实报的主诉形态）
            HWND hOff=QtFindCoveringWnd(m_hWnd,8,8);
            if(hOff){
                QtLogCoverOffender(_T("EXPAND"),hOff,m_hWnd);
                QtSuppressCoverWnd(m_hWnd,hOff,_T("EXPAND"));
                SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
            }
            ForceWindowForeground(m_hWnd,TRUE);
            EdgeLog(_T("EXPAND punch covered -> top=%d covered=%d"),
                (GetExStyle()&WS_EX_TOPMOST)?1:0,IsCoveredAbove()?1:0);
            if(!IsCoveredAbove() && hPrevFore && hPrevFore!=m_hWnd && ::IsWindow(hPrevFore)){
                ::SetForegroundWindow(hPrevFore);
                // v1.0.104：还前台会把同为置顶带的前台窗抬回本窗之上——复插带顶消拉锯回退
                SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
                EdgeLog(_T("EXPAND foreground restored 0x%p"),hPrevFore);
            }
        }
    }
    RedrawWindow(NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    if(m_wndList.GetSafeHwnd() && !m_bWndListCollapsed) m_wndList.Refresh();   // 唤出即刷窗口列表（折叠态冻结不刷）2026.10.27/11.22
    // 唤出自检收口 2026.10.28（v1.0.68，缺陷①）：注入样式可能在收缩隐藏期再次落上，
    // 200ms 自愈首拍前用户已点到透明主窗（看得见点不着/全透明）——唤出完成处立即复核摘除；
    // TOPMOST 位未亮（管控静默吞 z 提升）时不再等 200ms 维护拍，直接激活组合拳兜底
    // （穿透前台锁唯一可靠；出拳后按既有约定归还前台）
    {
        LONG_PTR lEx=GetWindowLongPtr(m_hWnd,GWL_EXSTYLE);
        LONG_PTR lBad=WS_EX_TRANSPARENT|WS_EX_LAYERED|WS_EX_NOACTIVATE;
        if(lEx & lBad){
            EdgeLog(_T("EXPAND heal strip 0x%p -> 0x%p"),lEx,lEx & ~lBad);
            SetWindowLongPtr(m_hWnd,GWL_EXSTYLE,lEx & ~lBad);
        }
        // v1.0.108：输入法让位拍不出兜底拳（同 ⑤）
        if(!bFull && !bHoldAny && !(GetExStyle()&WS_EX_TOPMOST)){
            EdgeLog(_T("EXPAND topmost lost -> punch"));
            ForceWindowForeground(m_hWnd,TRUE);
            if(!IsCoveredAbove() && hPrevFore && hPrevFore!=m_hWnd && ::IsWindow(hPrevFore)){
                ::SetForegroundWindow(hPrevFore);
                // v1.0.104：还前台复插带顶（同上，消拉锯回退）
                SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
                EdgeLog(_T("EXPAND punch fore restored 0x%p"),hPrevFore);
            }
        }
    }
    EdgeLog(_T("EXPAND done vis=%d top=%d"),IsWindowVisible()?1:0,(GetExStyle()&WS_EX_TOPMOST)?1:0);
    return TRUE;
}

// 主窗上方是否有其它进程的可见窗口遮挡 2026.10.23：
// 沿 z 序向上遍历，凡可见且与本窗矩形实际相交（≥8x8px，排除边框级细交）的他人窗口
// 即算遮挡；自家窗口（边条/tooltip 等）不算。只信实测观感、不信 API 返回值——
// 本机 SetWindowPos 会"返回成功"却不动 z 序，校验必须看真实层叠结果。
// v1.0.107 改为 QtFindCoveringWnd 非空判断（单一事实源）：遍历与跳过规则整体上移
// 到共用助手，遮挡方身份自此可被日志记录（用户机取证需要）
BOOL CQuickToolDlg::IsCoveredAbove(){
    if(!IsWindowVisible()) return FALSE;
    return QtFindCoveringWnd(m_hWnd,8,8)!=NULL;
}

void QtEdgeBarLog(LPCTSTR a_szFmt,...);           // 前置声明：定义于本文件尾（QtPunchLog 旁），遮挡取证共用同一 QTL 日志

// v1.0.107 遮挡方取证（非 static：CEdgeBarWnd::EnsureTopmost 跨文件共用）：
// 返回 z 序上方第一个构成真实遮挡的他人窗口（NULL=无遮挡）。跳过规则与原
// IsCoveredAbove/IsCoveredByForeign 完全一致（点击穿透层/自家进程窗/无激活工具窗
// ime/tsf/sopy/sogou/pinyin/tooltip 黑名单），仅矩形相交阈值参数化（主窗 8x8px/
// 边条 2x2px）。四轮置顶修复均无遮挡方身份记录，「被管控吞 z 提升」「对抗窗持续
// 反压」「检测盲区」在用户机上无从区分——本轮起遮挡方现形
HWND QtFindCoveringWnd(HWND a_hSelf,int a_iMinW,int a_iMinH){
    CRect rcSelf;
    if(!::GetWindowRect(a_hSelf,&rcSelf)) return NULL;
    DWORD dwSelfPid=::GetCurrentProcessId();
    // v1.0.203 折叠托盘面板跳过：用户点溢出钮弹出的系统折叠托盘面板（NotifyIconOverflowWindow，
    // TOPMOST）与主窗底部系统区带几何相交（本机实测 160x53px）——它是用户主动要看的弹出物，
    // 理应压在本窗之上，不是遮挡。当遮挡方计败会触发快拍布防/对抗压制（HWND_BOTTOM 把面板
    // 压到最底）/激活组合拳（夺前台令面板自收），恰是「点开折叠托盘面板立刻被 QuickTool 盖住」
    // 的根因；面板在场期间置顶维护整体让位（EnsureMainTopmost/CEdgeBarWnd::EnsureTopmost）
    HWND hTrayOvf=QtTrayOverflowWnd();
    HWND hWalk=::GetWindow(a_hSelf,GW_HWNDPREV);      // z 序上方链
    for(int i=0;hWalk!=NULL && i<256;hWalk=::GetWindow(hWalk,GW_HWNDPREV),i++){
        if(hWalk==hTrayOvf) continue;                  // v1.0.203 折叠托盘面板不算遮挡
        if(!::IsWindowVisible(hWalk)) continue;
        // 点击穿透覆盖层（WS_EX_TRANSPARENT，如自动化光标层）不拦截交互、视觉上透明，
        // 不构成真实遮挡——否则唤出路径会被误判"始终被盖"而每 600ms 出激活组合拳，
        // 既违背"唤出不改变激活窗口"又造成焦点争夺闪烁 2026.10.28
        LONG_PTR lExOc=::GetWindowLongPtr(hWalk,GWL_EXSTYLE);
        if(lExOc & WS_EX_TRANSPARENT) continue;
        // 自家窗口先排除（v1.0.104 提前于无激活分支之前）：TSF 输入法服务按进程内加载
        // （实测本进程名下有 IME/SoPY_Status/Sogou_TSF_UI 等输入法 UI 窗），自家组合候选
        // 窗盖住本窗是输入法的正常形态，绝不可当遮挡顶回
        DWORD dwPid=0;
        ::GetWindowThreadProcessId(hWalk,&dwPid);
        if(dwPid==dwSelfPid) continue;
        // 无激活工具窗（TOOLWINDOW|NOACTIVATE）v1.0.104 细分：IME/TSF 输入法 UI 窗与
        // 系统 tooltip 仍整体跳过——顶回会把候选窗压到本窗后面，拼音组合串选字不可见
        // （2026.10.29 实测回归，类名黑名单各家输入法候选窗均命中）；其余无激活工具窗
        // 不跳过（旧版一刀切 continue 即「唤出仍被盖」检测盲区），落到矩形相交判定
        if(lExOc & WS_EX_TOOLWINDOW && lExOc & WS_EX_NOACTIVATE){
            TCHAR szCls[64]={0};
            ::GetClassName(hWalk,szCls,64);
            CString sClsLow(szCls);
            sClsLow.MakeLower();
            if(sClsLow.Find(_T("ime"))>=0 || sClsLow.Find(_T("tsf"))>=0
                || sClsLow.Find(_T("sopy"))>=0 || sClsLow.Find(_T("sogou"))>=0
                || sClsLow.Find(_T("pinyin"))>=0 || sClsLow.Find(_T("tooltip"))>=0){
                QtEdgeBarLog(_T("COVER skip ime/tooltip cls=%s"),szCls);
                continue;
            }
        }
        CRect rcOc;
        if(!::GetWindowRect(hWalk,&rcOc)) continue;
        CRect rcInter;
        if(rcInter.IntersectRect(&rcSelf,&rcOc) && rcInter.Width()>=a_iMinW && rcInter.Height()>=a_iMinH)
            return hWalk;
    }
    return NULL;
}

// v1.0.108 输入法弹窗让位判定（用户指令 2026.11.05：快速窗口 Z 序不得调到输入法弹窗之上）。
// v1.0.104 起的重申/出拳链路里，QtFindCoveringWnd 的输入法黑名单只挡了「遮挡检测」，
// 挡不住重申自身：候选/组合串窗在主窗上方时，无条件带顶重申会把主窗插到置顶带最前、
// 盖住输入法弹窗（黑名单绕过缺口）。判定：z 上方链存在「自家进程可见相交窗」
// （TSF 输入法 UI 挂本进程 pid：IME/SoPY_Status/Sogou_TSF_UI，兼及开始菜单/自家
// tooltip——让一拍无害）或「TOOLWINDOW|NOACTIVATE 且类名属输入法族的外来窗」
// （类名族与 QtFindCoveringWnd 黑名单完全同源）。返回 TRUE 时 EnsureMainTopmost
// 本拍停火（重申/位补提/出拳/压制全让位），检测与计败照常不减。
// 相交阈值 4x4：候选条可窄于遮挡判定的 8x8，保护方向宁松勿漏。
// v1.0.109 拆为单受害窗版（QtImeHoldVictim）供多窗复用
// v1.0.111 补下方链（用户复报「还是会遮住」实测定谳）：真实搜狗候选窗是非 TOPMOST
// 自管窗，显示时插到非置顶带顶——开菜单早于输字，弹出窗已被重申拖到带内最前，候选窗
// 落在弹出窗「下方」，上方链判据对此天然失明（hold 靠组合串直查撑着=只停火不修复，
// 已形成的遮挡持续）。补：下方链（GW_HWNDNEXT）找到可见相交的输入法族窗即 hold 且
// 经出参交出句柄供主动沉窗；外来窗位判据上链保持 TOOLWINDOW&&NOACTIVATE（防误判），
// 下链放宽为 TOOLWINDOW||NOACTIVATE（真实候选窗可点击、常无 NOACTIVATE 位）
static BOOL QtWndAbove(HWND a_hUpper,HWND a_hLower);    // v1.0.111 前置引用（定义在 QtSuppressCoverWnd 前，沉窗复验用）

static BOOL QtImeFamilyName(HWND a_hWnd){               // 输入法族类名判定（v1.0.111 抽出共用）
    TCHAR szCls[64]={0};
    if(!::GetClassName(a_hWnd,szCls,64)) return FALSE;
    CString sClsLow(szCls);
    sClsLow.MakeLower();
    return sClsLow.Find(_T("ime"))>=0 || sClsLow.Find(_T("tsf"))>=0
        || sClsLow.Find(_T("sopy"))>=0 || sClsLow.Find(_T("sogou"))>=0
        || sClsLow.Find(_T("pinyin"))>=0 || sClsLow.Find(_T("tooltip"))>=0;
}

// a_pbAbove=TRUE 输入法窗在受害窗上方（无须沉）；*a_phBelow 非空=受害窗正压着下方链
// 的输入法窗（须沉到其下）
static BOOL QtImeHoldVictim(HWND a_hVictim,BOOL* a_pbAbove,HWND* a_phBelow){
    if(a_pbAbove) *a_pbAbove=FALSE;
    if(a_phBelow) *a_phBelow=NULL;
    CRect rcSelf;
    if(!::GetWindowRect(a_hVictim,&rcSelf)) return FALSE;
    DWORD dwSelfPid=::GetCurrentProcessId();
    HWND hWalk=::GetWindow(a_hVictim,GW_HWNDPREV);      // 上方链（v1.0.109 原判据）
    for(int i=0;hWalk!=NULL && i<256;hWalk=::GetWindow(hWalk,GW_HWNDPREV),i++){
        if(!::IsWindowVisible(hWalk)) continue;
        CRect rcOc;
        if(!::GetWindowRect(hWalk,&rcOc)) continue;
        CRect rcInter;
        if(!rcInter.IntersectRect(&rcSelf,&rcOc) || rcInter.Width()<4 || rcInter.Height()<4) continue;
        DWORD dwPid=0;
        ::GetWindowThreadProcessId(hWalk,&dwPid);
        if(dwPid==dwSelfPid) return TRUE;               // 自家进程窗（输入法 UI/自家弹层均让位）
        LONG_PTR lExOc=::GetWindowLongPtr(hWalk,GWL_EXSTYLE);
        if(lExOc & WS_EX_TOOLWINDOW && lExOc & WS_EX_NOACTIVATE && QtImeFamilyName(hWalk))
            return TRUE;                                // 外来输入法族候选/组合窗
    }
    hWalk=::GetWindow(a_hVictim,GW_HWNDNEXT);           // 下方链（v1.0.111 新增：被遮方向取证）
    for(int i=0;hWalk!=NULL && i<256;hWalk=::GetWindow(hWalk,GW_HWNDNEXT),i++){
        if(!::IsWindowVisible(hWalk)) continue;
        CRect rcOc;
        if(!::GetWindowRect(hWalk,&rcOc)) continue;
        CRect rcInter;
        if(!rcInter.IntersectRect(&rcSelf,&rcOc) || rcInter.Width()<4 || rcInter.Height()<4) continue;
        DWORD dwPid=0;
        ::GetWindowThreadProcessId(hWalk,&dwPid);
        if(dwPid==dwSelfPid) continue;                  // 自家窗不作沉窗目标（无意义）
        LONG_PTR lExOc=::GetWindowLongPtr(hWalk,GWL_EXSTYLE);
        if(lExOc & (WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE) && QtImeFamilyName(hWalk)){
            if(a_phBelow) *a_phBelow=hWalk;
            return TRUE;                                // 受害窗正盖着输入法窗（遮已形成）
        }
    }
    return FALSE;
}

// v1.0.109 组合串在场判定（用户实报「搜索框输中文时输入法窗仍被快速窗口遮住」的根因
// 补面）：弹出窗被用户拖离主窗时，z 链启发式对「外来 pid 且类名不属族」的候选窗
// （微软拼音/QQ 拼音等）全部失灵——z 上方链走不到、类名族命不中。改为直问输入上下文：
// 本线程焦点窗属本进程且组合串非空＝正在输中文、候选窗必然在场，与类名/pid 全无关。
// 普通 EDIT（搜索框）非 TSF-aware 恒走 IMM 模拟层，此查询权威；组合串提交/清空后
// 返回 FALSE，维护拍自动恢复
static BOOL QtImeCompActive(){
    GUITHREADINFO gtiInfo={0};
    gtiInfo.cbSize=sizeof(gtiInfo);
    if(!::GetGUIThreadInfo(::GetCurrentThreadId(),&gtiInfo) || gtiInfo.hwndFocus==NULL) return FALSE;
    DWORD dwPid=0;
    ::GetWindowThreadProcessId(gtiInfo.hwndFocus,&dwPid);
    if(dwPid!=::GetCurrentProcessId()) return FALSE;    // 焦点不落本进程窗（防御，正常不会发生）
    HIMC hImc=::ImmGetContext(gtiInfo.hwndFocus);
    if(hImc==NULL) return FALSE;
    LONG lLen=::ImmGetCompositionStringW(hImc,GCS_COMPSTR,NULL,0);
    ::ImmReleaseContext(gtiInfo.hwndFocus,hImc);
    return lLen>0;
}

// v1.0.111 默认 IME 窗兜底（微软拼音等走默认 IME 窗的输入法）：本线程焦点窗的默认 IME
// 窗可见且与受害窗相交时交出句柄——组合串直查命中而 z 上下链都找不到候选窗（未知类名/
// 位不符）时的沉窗目标
static HWND QtImeDefaultImeWnd(HWND a_hVictim){
    GUITHREADINFO gtiInfo={0};
    gtiInfo.cbSize=sizeof(gtiInfo);
    if(!::GetGUIThreadInfo(::GetCurrentThreadId(),&gtiInfo) || gtiInfo.hwndFocus==NULL) return NULL;
    HWND hIme=::ImmGetDefaultIMEWnd(gtiInfo.hwndFocus);
    if(hIme==NULL || !::IsWindowVisible(hIme)) return NULL;
    CRect rcSelf,rcIme;
    if(!::GetWindowRect(a_hVictim,&rcSelf) || !::GetWindowRect(hIme,&rcIme)) return NULL;
    CRect rcInter;
    if(!rcInter.IntersectRect(&rcSelf,&rcIme) || rcInter.Width()<4 || rcInter.Height()<4) return NULL;
    return hIme;
}

// v1.0.111 主动让位修复（此前版本只停火不修复——弹出窗若在输字前已被重申拖到候选窗
// 上方，闸挡住后续重申也撤不掉已形成的遮挡，用户复报「还是会遮住」即此形态）：受害窗
// （自家）仍在输入法窗上方时，以 hwndInsertAfter=输入法窗把自家窗沉到其正下——只动
// 自家窗、不碰他人窗（避开压制链撞过的 err5 硬墙）；成功后复读 z 序验证。让位解除
// （组合串清/候选窗关）后主窗重申链自动把 owned 弹出窗带回带内，无须显式还原。
// 日志节流 1s 防刷屏
static void QtImeSinkBelow(HWND a_hVictim,HWND a_hIme,LPCTSTR a_szTag){
    if(!a_hVictim || !::IsWindow(a_hVictim) || !a_hIme || !::IsWindow(a_hIme)) return;
    if(!QtWndAbove(a_hVictim,a_hIme)) return;           // 已在其下：无须沉
    // v1.0.111 沙箱甄别实验补：受害窗是 owner 链上的 owned 窗（如开始菜单弹出窗 owned
    // by 主窗）时，USER32 强制 owned 恒在 owner 之上——直接把 owned 窗沉到输入法窗下会
    // 被 owner 拽回（主窗还压着输入法窗）。先自顶向下把 owner 链沉到输入法窗之下，
    // 受害窗再沉才站得住（owner 沉下后其 owned 上界解除）。owner 链同属本进程，
    // 与「只动自家窗」约束一致
    HWND aOwners[8];
    int iN=0;
    for(HWND hO=::GetWindow(a_hVictim,GW_OWNER); hO!=NULL && iN<8; hO=::GetWindow(hO,GW_OWNER))
        aOwners[iN++]=hO;
    BOOL bOk=TRUE;
    for(int i=iN-1;i>=0;i--){                           // 最顶层 owner 先沉
        if(QtWndAbove(a_hIme,aOwners[i])) continue;     // 该 owner 已在输入法窗之下
        if(!::SetWindowPos(aOwners[i],a_hIme,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE)) bOk=FALSE;
    }
    BOOL bOk2=::SetWindowPos(a_hVictim,a_hIme,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    BOOL bSunk=bOk2 && !QtWndAbove(a_hVictim,a_hIme);   // 复读实沉（管控环境可能静默吞）
    DWORD dwNow=::GetTickCount();
    static DWORD s_dwSinkTickLast=0;
    if(bSunk || dwNow-s_dwSinkTickLast>=1000){
        s_dwSinkTickLast=dwNow;
        TCHAR szCls[64]={0};
        ::GetClassName(a_hIme,szCls,64);
        QtEdgeBarLog(_T("MAIN-TOP ime-sink win=%s tgt=%s own=%d ok=%d/%d sunk=%d"),a_szTag,szCls,iN,bOk?1:0,bOk2?1:0,bSunk?1:0);
    }
}

// v1.0.111 软预持（拖顶于未然）：本进程窗持焦（带插入符=真文本输入位）且输入法处于
// 开启（中文）态=候选窗随时可随首键到场——而开菜单早于输字，弹出窗已被重申拖到带内
// 最前，候选窗（非 TOPMOST 自管窗）只会落到弹出窗下方形成遮挡，此期重申只会把弹出窗
// 按在候选窗上。故持焦+插入符+开启态即软停火（五闸同硬 hold；仅停火不沉窗——尚无确定
// 沉窗目标）。英文态（open=0）或焦点在非输入位（无插入符）不受影响照常维护；焦点出
// 本进程即恢复。供主窗/边条两维护入口共用（同线程调用合法）
BOOL QtImeSoftHold(){
    GUITHREADINFO gtiInfo={0};
    gtiInfo.cbSize=sizeof(gtiInfo);
    if(!::GetGUIThreadInfo(::GetCurrentThreadId(),&gtiInfo) || gtiInfo.hwndFocus==NULL) return FALSE;
    DWORD dwPid=0;
    ::GetWindowThreadProcessId(gtiInfo.hwndFocus,&dwPid);
    if(dwPid!=::GetCurrentProcessId()) return FALSE;    // 焦点不落本进程窗
    if(gtiInfo.hwndCaret==NULL) return FALSE;           // 无插入符=非文本输入位（主窗空白/按钮等）：候选窗无从出现，不预持（防误停火拖累无输入场景的重申维护）
    HIMC hImc=::ImmGetContext(gtiInfo.hwndFocus);
    if(hImc==NULL) return FALSE;
    BOOL bOpen=::ImmGetOpenStatus(hImc);
    ::ImmReleaseContext(gtiInfo.hwndFocus,hImc);
    return bOpen;
}

// v1.0.108 让位总闸（v1.0.109 扩双受害窗，v1.0.111 扩下方链+沉窗对出参）：a_hSelf=
// 主窗，a_hExtra=第二受害窗（开始菜单弹出窗，可 NULL）。主窗每拍无条件重申带顶时，
// owned 弹出窗随 owner 一并被插到置顶带最前——弹出窗被拖离主窗后，被压住的恰是弹出
// 窗上方的输入法候选/组合串窗（用户实报形态）；故 z 链判定对两窗各跑一遍（弹出窗先
// 判=沉窗对优先取弹出窗），再并上组合串在场判定兜外来未知类名 IME。
// v1.0.111 出参（可 NULL）：确认「受害窗正压着输入法窗」（被遮方向）时交出沉窗对
BOOL QtImeHoldAbove(HWND a_hSelf,HWND a_hExtra,HWND* a_phVictim,HWND* a_phIme){
    if(a_phVictim) *a_phVictim=NULL;
    if(a_phIme) *a_phIme=NULL;
    HWND hVictims[2]={NULL,NULL};
    if(a_hExtra!=NULL && ::IsWindow(a_hExtra) && ::IsWindowVisible(a_hExtra)) hVictims[0]=a_hExtra;
    hVictims[1]=a_hSelf;
    for(int i=0;i<2;i++){
        if(hVictims[i]==NULL) continue;
        BOOL bAbove=FALSE;
        HWND hBelow=NULL;
        if(QtImeHoldVictim(hVictims[i],&bAbove,&hBelow)){
            if(hBelow!=NULL && a_phVictim && *a_phVictim==NULL){
                *a_phVictim=hVictims[i];
                *a_phIme=hBelow;
            }
            return TRUE;
        }
    }
    if(QtImeCompActive()){
        for(int i=0;i<2;i++){                           // 默认 IME 窗兜底交沉窗对
            if(hVictims[i]==NULL) continue;
            HWND hIme=QtImeDefaultImeWnd(hVictims[i]);
            if(hIme!=NULL){
                if(a_phVictim){ *a_phVictim=hVictims[i]; *a_phIme=hIme; }
                break;
            }
        }
        return TRUE;
    }
    return FALSE;
}

// v1.0.107 遮挡方身份行（非 static：EdgeBarWnd.cpp 共用）：类名/标题/pid/映像名/
// 全矩形/相交矩形/自身置顶位。映像名经 QueryFullProcessImageName
// （PROCESS_QUERY_LIMITED_INFORMATION 低权查询；高完整性级别进程打不开记 ?）
void QtLogCoverOffender(LPCTSTR a_szTag,HWND a_hOff,HWND a_hSelf){
    if(!a_hOff || !::IsWindow(a_hOff)) return;
    TCHAR szCls[64]={0},szTitle[128]={0};
    ::GetClassName(a_hOff,szCls,64);
    ::GetWindowText(a_hOff,szTitle,128);
    DWORD dwPid=0;
    ::GetWindowThreadProcessId(a_hOff,&dwPid);
    TCHAR szExe[MAX_PATH]={0};
    HANDLE hProc=::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,dwPid);
    if(hProc){
        DWORD dwLen=MAX_PATH;
        if(!::QueryFullProcessImageName(hProc,0,szExe,&dwLen)){
            szExe[0]=_T('?');
        }
        ::CloseHandle(hProc);
    }else{
        szExe[0]=_T('?');
    }
    CRect rcSelf,rcOff,rcInter;
    ::GetWindowRect(a_hSelf,&rcSelf);
    ::GetWindowRect(a_hOff,&rcOff);
    rcInter.IntersectRect(&rcSelf,&rcOff);
    QtEdgeBarLog(_T("%s offender cls=%s title=%s pid=%lu exe=%s rect=(%ld,%ld %ldx%ld) inter=(%ld,%ld %ldx%ld) offtop=%d"),
        a_szTag,szCls,szTitle,(unsigned long)dwPid,szExe,
        (long)rcOff.left,(long)rcOff.top,(long)rcOff.Width(),(long)rcOff.Height(),
        (long)rcInter.left,(long)rcInter.top,(long)rcInter.Width(),(long)rcInter.Height(),
        (::GetWindowLongPtr(a_hOff,GWL_EXSTYLE)&WS_EX_TOPMOST)?1:0);
}

// a_hUpper 是否在 a_hLower 的 z 序上方（沿上方链 walks，512 步封顶防异常环）
static BOOL QtWndAbove(HWND a_hUpper,HWND a_hLower){
    HWND h=a_hLower;
    for(int i=0;i<512 && h!=NULL;i++){
        h=::GetWindow(h,GW_HWNDPREV);
        if(h==a_hUpper) return TRUE;
    }
    return FALSE;
}

// v1.0.107 对抗压制（非 static：EdgeBarWnd.cpp 共用）：把遮挡窗压下去——出拳目标
// 是遮挡方而非本窗，绕开「本窗 z 提升被窗口管控静默吞」死路（v1.0.102 readme 已录
// 本机存在该形态，此路径下旧机制只有死路）。①HWND_BOTTOM 压底：TOPMOST 窗经此失去
// 置顶位沉入普通带底；②兜底带内压下：SetWindowPos(hOff,hSelf) 把遮挡窗插到本窗正
// 后方（带内相邻位，邻位插入方向以回读 z 序验证为准）；两步均 SWP_NOACTIVATE|
// NOMOVE|NOSIZE 不激活不动位。失败（SetWindowPos 返回 FALSE）记 deny+GetLastError
// ——UIPI 高完整性级别窗不可压形态自此留痕。返回 TRUE=压制后遮挡解除。
// 系统壳面（任务栏/桌面）绝不压制：任务栏本就常驻置顶，主窗与其带内竞争即可，
// HWND_BOTTOM 压任务栏/桌面属破坏性动作
BOOL QtSuppressCoverWnd(HWND a_hSelf,HWND a_hOff,LPCTSTR a_szTag){
    if(!a_hOff || !::IsWindow(a_hOff) || !a_hSelf || !::IsWindow(a_hSelf)) return FALSE;
    TCHAR szCls[64]={0};
    ::GetClassName(a_hOff,szCls,64);
    if(_tcsicmp(szCls,_T("Shell_TrayWnd"))==0 || _tcsicmp(szCls,_T("Progman"))==0
        || _tcsicmp(szCls,_T("WorkerW"))==0){
        QtEdgeBarLog(_T("%s suppress skip shell cls=%s"),a_szTag,szCls);
        return FALSE;
    }
    BOOL bOk1=::SetWindowPos(a_hOff,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    DWORD dwErr1=bOk1?0:(::GetLastError());
    BOOL bCleared=!QtWndAbove(a_hOff,a_hSelf);
    BOOL bOk2=TRUE;                                   // 步②未触发时日志位记 1（未尝试）
    DWORD dwErr2=0;
    if(!bCleared){
        bOk2=::SetWindowPos(a_hOff,a_hSelf,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        dwErr2=bOk2?0:(::GetLastError());
        bCleared=!QtWndAbove(a_hOff,a_hSelf);
    }
    QtEdgeBarLog(_T("%s suppress ret1=%d err1=%lu ret2=%d err2=%lu cleared=%d cls=%s"),
        a_szTag,bOk1?1:0,(unsigned long)dwErr1,bOk2?1:0,(unsigned long)dwErr2,bCleared?1:0,szCls);
    return bCleared;
}

// ==================== 折叠托盘面板让位（v1.0.203）====================
// 用户实报：点托盘区下拉箭头（溢出钮）弹出系统折叠托盘面板后，QuickTool 窗口立刻盖住它，
// 无法查看折叠图标。面板=explorer 的 NotifyIconOverflowWindow（TOPMOST|TOOLWINDOW，本机
// 实测矩形与主窗展开矩形相交 160x53px），原置顶维护链把它当普通「遮挡方」三连击（见
// EnsureMainTopmost 让位注释）。本函数为单一事实源：可见才返回句柄——贴边收缩豁免
// （CSysAreaWnd::IsTrayOverflowOpen）、遮挡检测跳过（QtFindCoveringWnd）、主窗/边条置顶
// 维护让位、唤出/溢出钮点击后的沉窗全部经此判定，类名只此一处
HWND QtTrayOverflowWnd(){
    HWND hOvf=::FindWindow(_T("NotifyIconOverflowWindow"),NULL);
    return (hOvf && ::IsWindowVisible(hOvf))?hOvf:NULL;
}

// 让位沉窗：a_hSelf（主窗或边条）仍在面板上方时以 hwndInsertAfter=面板 把自家窗沉到其正下
// ——只动自家窗、绝不碰 explorer 的面板（压制链的 HWND_BOTTOM 会把用户刚点开的面板整个
// 压到最底）。已在其下=无操作；自身隐藏=无操作（收缩态主窗无可见遮挡可言，唤出路径显示
// 后另行沉窗）。位带不一致兜底（面板非 TOPMOST 而自家窗 TOPMOST：置顶窗无法沉到非置顶窗
// 之下）先摘自家 TOPMOST 再沉，面板收起后 EnsureMainTopmost 位补提自动恢复。沉后复读 z 序
// 验证（本机窗口管控可能静默吞 z 操作），日志 1s 节流防刷屏（同 QtImeSinkBelow）
void QtYieldToTrayOverflow(HWND a_hSelf,LPCTSTR a_szTag){
    HWND hOvf=QtTrayOverflowWnd();
    if(!hOvf || !a_hSelf || !::IsWindow(a_hSelf) || a_hSelf==hOvf) return;
    if(!::IsWindowVisible(a_hSelf)) return;
    if(!QtWndAbove(a_hSelf,hOvf)) return;             // 面板已在自家窗上方：无须沉
    if((::GetWindowLongPtr(a_hSelf,GWL_EXSTYLE)&WS_EX_TOPMOST) && !(::GetWindowLongPtr(hOvf,GWL_EXSTYLE)&WS_EX_TOPMOST))
        ::SetWindowPos(a_hSelf,HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    BOOL bOk=::SetWindowPos(a_hSelf,hOvf,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    BOOL bSunk=bOk && !QtWndAbove(a_hSelf,hOvf);      // 复读实沉
    DWORD dwNow=::GetTickCount();
    static DWORD s_dwSinkTickLast=0;
    if(bSunk || dwNow-s_dwSinkTickLast>=1000){
        s_dwSinkTickLast=dwNow;
        QtEdgeBarLog(_T("%s tray-overflow-sink self-top=%d ok=%d sunk=%d"),a_szTag,
            (::GetWindowLongPtr(a_hSelf,GWL_EXSTYLE)&WS_EX_TOPMOST)?1:0,bOk?1:0,bSunk?1:0);
    }
}

// 本线程可见 #32768 菜单窗枚举回调（QtThreadInMenuMode 专用）：命中即短路
static BOOL CALLBACK QtMenuWndEnumProc(HWND hWnd,LPARAM lParam){
    TCHAR szCls[16]={0};
    if(::GetClassName(hWnd,szCls,16) && _tcscmp(szCls,_T("#32768"))==0 && ::IsWindowVisible(hWnd)){
        *(BOOL*)lParam=TRUE;
        return FALSE;
    }
    return TRUE;
}

// 本线程是否处于菜单模态（TrackPopupMenu 模态循环中）v1.0.105 建 v1.0.106 换判据：
// 模态循环期间 WM_TIMER 照常被菜单泵分发，置顶维护若照跑会把主窗/边条插到置顶带最前、
// 压住同置顶带的 #32768 菜单窗（v1.0.104 每拍无条件重申引入的回归：除树/标题栏（弹前
// KillTimer(1) 幸存）外各区域右键菜单"弹出后立刻消失"根因）——各置顶维护入口据此冻结
// 全部 z 序操作（含组合拳 SetForegroundWindow 会杀菜单），菜单关闭后下一拍自动恢复。
// v1.0.105 初版用 GetGUIThreadInfo 的 GUI_INMENUMODE 线程标志，实机暴露残留缺陷：
// 菜单异常终止（EndMenu 强杀/属主隐藏中断模态）时标志可滞留不清；且搜狗 TSF 输入法 UI
// 窗挂本进程线程（实测 SoPY 窗群在本进程 pid 下），输入法内部菜单态同样置位——标志
// 滞留即置顶维护被冻死任意时长，其它置顶窗盖上来无人顶回=用户实报「唤出主窗又会被
// 遮挡、疑似与右键菜单相关」（v1.0.105 当天回归）。改按危害存在性检测：本线程可见
// #32768 菜单窗在场才冻结——菜单窗生命周期与 TrackPopupMenu 模态严格同存亡（进入即建、
// 结束即销毁），关了即无、永不残留；重申 z 序只在菜单窗真在场时才有危害，判据与危害
// 完全对齐。时序无缝：压菜单的 SetWindowPos 只发生在置顶维护拍内，拍内先查在场——
// #32768 创建后的任何拍都能检出；全工程 TrackPopupMenu 均在主 UI 线程，线程级检测全覆盖
BOOL QtThreadInMenuMode(){
    BOOL bInMenu=FALSE;
    ::EnumThreadWindows(::GetCurrentThreadId(),QtMenuWndEnumProc,(LPARAM)&bInMenu);
    return bInMenu;
}

// 托盘宿主 UIPI 拒消息连拍到 → 主对话框 OnTimer 消费执行提权重启（SysArea SweepTray 置位）
BOOL g_bTrayElevateRequest = FALSE;
// 用户曾拒绝提权 UAC（持久化 Config.ini [General] TrayElevateDeclined=1）：此后不再弹提权窗
BOOL g_bTrayElevateDeclined = FALSE;
BOOL g_bTrayElevateSuppressed = FALSE;   // 用户拒绝 UAC 后置位：SweepTray 停止计数与请求（日志一次）

// 图标 Alpha 修复（2026.11.10）：部分旧式图标是「伪 32bpp」（位图 32bpp 但 Alpha 通道
// 全 0）——在 ILC_COLOR32 列表中 comctl 按 per-pixel Alpha 绘制会整枚不可见（图标消失）。
// 检查 Alpha 全 0 即改写为全不透明并重建 HICON；真 Alpha（任一像素非 0）原样返回。
// 主界面图标装载三路（树加载/图标区 AddIconItem/分组迁移）统一经此收口
static HICON QtEnsureIconAlpha(HICON a_hIcon){
    if(!a_hIcon) return NULL;
    ICONINFO ii; memset(&ii,0,sizeof(ii));
    if(!::GetIconInfo(a_hIcon,&ii)) return a_hIcon;
    HICON hRet=a_hIcon;
    BITMAP bm; memset(&bm,0,sizeof(bm));
    do{
        if(!ii.hbmColor || !ii.hbmMask) break;
        if(::GetObject(ii.hbmColor,sizeof(bm),&bm)!=sizeof(bm)) break;
        if(bm.bmBitsPixel!=32 || bm.bmWidth<=0 || bm.bmHeight<=0) break;   // 非 32bpp：mask 绘制路径无此病
        int cx=bm.bmWidth, cy=(bm.bmHeight<0)?-bm.bmHeight:bm.bmHeight;
        if(cx>256 || cy>256) break;                                        // 防御异常尺寸
        BITMAPINFO bi; memset(&bi,0,sizeof(bi));
        bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=cx; bi.bmiHeader.biHeight=-cy;
        bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32;
        bi.bmiHeader.biCompression=BI_RGB;
        int iBytes=cx*cy*4;
        BYTE* pby=(BYTE*)::HeapAlloc(::GetProcessHeap(),HEAP_ZERO_MEMORY,iBytes);
        if(!pby) break;
        HDC hdcScr=::GetDC(NULL);
        BOOL bFull=FALSE;
        if(hdcScr && ::GetDIBits(hdcScr,ii.hbmColor,0,cy,pby,&bi,DIB_RGB_COLORS)==cy){
            BOOL bHasAlpha=FALSE;
            for(int i=3;i<iBytes;i+=4){ if(pby[i]!=0){ bHasAlpha=TRUE; break; } }
            if(!bHasAlpha){
                // 伪 32bpp（Alpha 全 0）：按掩码合成 Alpha（2026.11.10）——原「全置 0xFF」
                // 会把掩码透明区也变不透明（低 bpp 转换位图透明区常为白/黑）→ 白色方块
                // 背景残留（用户实报写字板类）；改逐像素读掩码：mask 位=1（透明）→ α=0
                // 且 RGB 置 0（防预乘残留）；mask 位=0（不透明）→ α=255
                int iStride=(cx+31)/32*4;                               // 1bpp 掩码行字节对齐
                BYTE* pbyMask=(BYTE*)::HeapAlloc(::GetProcessHeap(),HEAP_ZERO_MEMORY,iStride*cy);
                if(pbyMask){
                    BITMAPINFO biM; memset(&biM,0,sizeof(biM));
                    biM.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
                    biM.bmiHeader.biWidth=cx; biM.bmiHeader.biHeight=-cy;
                    biM.bmiHeader.biPlanes=1; biM.bmiHeader.biBitCount=1;
                    biM.bmiHeader.biCompression=BI_RGB;
                    if(::GetDIBits(hdcScr,ii.hbmMask,0,cy,pbyMask,&biM,DIB_RGB_COLORS)==cy){
                        for(int y=0;y<cy;y++){
                            for(int x=0;x<cx;x++){
                                int iPix=y*cx+x;
                                BYTE byBit=(pbyMask[y*iStride+(x>>3)]>>(7-(x&7)))&1;
                                if(byBit){                              // 掩码透明：α=0 且 RGB 清零
                                    pby[iPix*4]=0; pby[iPix*4+1]=0; pby[iPix*4+2]=0; pby[iPix*4+3]=0;
                                }else{                                 // 掩码不透明：α=255 保留原色
                                    pby[iPix*4+3]=0xFF;
                                }
                            }
                        }
                        bFull=TRUE;
                    }
                    ::HeapFree(::GetProcessHeap(),0,pbyMask);
                }
                if(!bFull){                                             // 掩码读取失败兜底：全不透明（保显示）
                    for(int i=3;i<iBytes;i+=4) pby[i]=0xFF;
                    bFull=TRUE;
                }
            }
        }
        if(hdcScr) ::ReleaseDC(NULL,hdcScr);
        if(bFull){
            // 重建：Color 位图（改写后）+ 原 mask（保留镂空区语义）
            void* pv=NULL;
            HBITMAP hbmNew=::CreateDIBSection(hdcScr,&bi,DIB_RGB_COLORS,&pv,NULL,0);
            if(hbmNew && pv){
                memcpy(pv,pby,iBytes);
                ICONINFO iiNew; memset(&iiNew,0,sizeof(iiNew));
                iiNew.fIcon=TRUE;
                iiNew.hbmColor=hbmNew;
                iiNew.hbmMask=ii.hbmMask;                                 // 借用原 mask（CreateIconIndirect 拷贝）
                HICON hNew=::CreateIconIndirect(&iiNew);
                if(hNew){
                    ::DestroyIcon(a_hIcon);
                    hRet=hNew;
                }
                ::DeleteObject(hbmNew);
            }
        }
        ::HeapFree(::GetProcessHeap(),0,pby);
    }while(0);
    if(ii.hbmColor) ::DeleteObject(ii.hbmColor);
    if(ii.hbmMask) ::DeleteObject(ii.hbmMask);
    return hRet;
}

// 拖放进行期停火判据（v1.0.119）：从资源管理器/其它程序向本窗拖文件的期间，置顶// 拖放进行期停火判据（v1.0.119）：从资源管理器/其它程序向本窗拖文件的期间，置顶
// 重申/对抗压制/出拳抢前台/AttachThreadInput 都会打断源进程的拖放模态循环
// （DoDragDrop 对前台与输入队列变化敏感，出拳即拖死——用户实机 QTL_log 2026-11-09
// 13:52 段=拖动中 escalate punch+suppress 连发，「拖放建快捷方式全失效」根因）。
// 判据两条任一命中即停火，拖动结束（释放/取消）下一拍自动恢复：
// ①系统拖放助手窗 SysDragImage 在场：有拖影的拖放（Explorer 全部拖放）全程保持，
//   拖动结束即销毁、无残留；
// ②前台线程被外进程窗口捕获：无拖影的自绘拖放兑底（OLE 拖放源线程全程持鼠标捕获）。
BOOL QtDragInProgress(){
    if(::FindWindow(_T("SysDragImage"),NULL)) return TRUE;
    HWND hFore=::GetForegroundWindow();
    DWORD dwForeTid=hFore?::GetWindowThreadProcessId(hFore,NULL):0;
    if(!dwForeTid) return FALSE;
    GUITHREADINFO gti;
    memset(&gti,0,sizeof(gti));
    gti.cbSize=sizeof(gti);
    if(!::GetGUIThreadInfo(dwForeTid,&gti) || !gti.hwndCapture) return FALSE;
    DWORD dwPid=0;
    ::GetWindowThreadProcessId(gti.hwndCapture,&dwPid);
    return dwPid && dwPid!=::GetCurrentProcessId();
}

// 进程完整性级别（v1.0.123；v1.0.139 修两段式首查恒 FALSE 的潜伏 bug）：TokenIntegrityLevel RID
//（0=打不开/失败，调用方按未知处理）
DWORD QtProcessIntegrityLevel(DWORD a_dwPid){
    HANDLE hProc=::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,a_dwPid);
    if(!hProc) return 0;
    HANDLE hTok=NULL;
    DWORD dwRid=0;
    if(::OpenProcessToken(hProc,TOKEN_QUERY,&hTok)){
        DWORD dwLen=0;
        // 两段式首查（v1.0.139 修）：NULL 缓冲时 API 按约定恒返回 FALSE+写入所需长度（返回值
        // 不代表成败），原写法与 dwLen 判断 && 短路令本函数佰返回 0——v1.0.123 起潜伏，
        // 托盘链抑制分支从未真触发（日志 17 条 suppressed 全为 declined 兜底，IL 0x 零命中）
        ::GetTokenInformation(hTok,TokenIntegrityLevel,NULL,0,&dwLen);
        if(dwLen>=sizeof(DWORD)*2){
            BYTE* pBuf=(BYTE*)::HeapAlloc(::GetProcessHeap(),HEAP_ZERO_MEMORY,dwLen);
            if(pBuf){
                if(::GetTokenInformation(hTok,TokenIntegrityLevel,pBuf,dwLen,&dwLen)){
                    PSID pSid=((TOKEN_MANDATORY_LABEL*)pBuf)->Label.Sid;
                    BYTE byCnt=*::GetSidSubAuthorityCount(pSid);
                    if(byCnt>0) dwRid=*::GetSidSubAuthority(pSid,byCnt-1);
                }
                ::HeapFree(::GetProcessHeap(),0,pBuf);
            }
        }
        ::CloseHandle(hTok);
    }
    ::CloseHandle(hProc);
    return dwRid;
}

// 托盘宿主提权重启（v1.0.123 重制）：仅当自身完整性低于托盘宿主（UIPI 是拒绝根因，
// 提权到同级即恢复）才 runas——同级/更高仍被拒=explorer 侧保护（提权无用）→ 永久抑制。
// 24h 提权冷却窗（Config.ini [General] TrayElevateLastTick 秒）防提权链循环重启
// （v1.0.123 的 180s 窗口到期即重试，HIGH 实例仍被拒造成主窗每约 3 分钟消失重现一次）
// （v1.0.122 实测：每 5s 一轮 runas 造成主窗反复消失重现回归）。runas 异步弹 UAC
//（不阻塞 UI）；用户拒绝 UAC → declined 持久化不再自动请求
void QtTrayRelaunchElevated(){
    // ① 冷却窗：距上次提权不足 180s（秒刻度）→ 本轮抑制（防循环重启）
    DWORD dwNowSec=::GetTickCount()/1000;
    CIniFile iniCfg;
    BOOL bHaveCfg=iniCfg.Load(GetAppExePath()+_T("Config.ini"));
    DWORD dwLast=0;
    if(bHaveCfg) dwLast=(DWORD)iniCfg.GetInt(_T("General"),_T("TrayElevateLastTick"),0);
    if(dwLast!=0 && dwNowSec>dwLast && dwNowSec-dwLast<86400){
        QtEdgeBarLog(_T("TRAY-ELEVATE cooldown (%us since last, 24h window), suppressed"),dwNowSec-dwLast);
        return;
    }
    // ② 自身已 HIGH 或同级/更高完整性仍被拒 → explorer 侧保护，提权无用 → 永久抑制并落盘
    DWORD dwSelf=QtProcessIntegrityLevel(::GetCurrentProcessId());
    HWND hTray=::FindWindow(_T("Shell_TrayWnd"),NULL);
    DWORD dwHostPid=0;
    if(hTray) ::GetWindowThreadProcessId(hTray,&dwHostPid);
    DWORD dwHost=dwHostPid?QtProcessIntegrityLevel(dwHostPid):0;
    // 自身已 HIGH（用户级最高完整性）即抑制：HIGH 仍被拒=宿主侧保护，任何提权都无用
    // （v1.0.123 首版仅判 dwSelf>=dwHost，宿主探测在多 explorer 环境不可靠致 HIGH 链
    // 每 180s 重试一次、主窗周期性消失重现——用户报障形态）2026.11.10
    if((dwHost!=0 && dwSelf>=dwHost) || dwSelf>=0x3000){
        g_bTrayElevateDeclined=TRUE;
        g_bTrayElevateSuppressed=TRUE;
        if(bHaveCfg){
            iniCfg.SetVarInt(_T("General"),_T("TrayElevateDeclined"),1);
            iniCfg.SetVarInt(_T("General"),_T("TrayElevateLastTick"),dwNowSec);
            iniCfg.Save();
        }
        QtEdgeBarLog(_T("TRAY-ELEVATE suppressed (self IL 0x%X >= host IL 0x%X, denial is explorer-side)"),dwSelf,dwHost);
        return;
    }
    // ③ runas 提权重启（异步弹 UAC；最后一次拒绝 UAC 后 declined 持久化不再自动请求）
    TCHAR szExe[MAX_PATH];
    DWORD dwLen=::GetModuleFileName(NULL,szExe,MAX_PATH);
    if(dwLen<=0 || dwLen>=MAX_PATH) return;
    SHELLEXECUTEINFO sei;
    memset(&sei,0,sizeof(sei));
    sei.cbSize=sizeof(sei);
    sei.fMask=SEE_MASK_FLAG_NO_UI;              // 异步：绝不挂 UI 等用户点 UAC
    sei.lpVerb=_T("runas");
    sei.lpFile=szExe;
    sei.nShow=SW_SHOWNORMAL;
    if(::ShellExecuteEx(&sei)){
        if(bHaveCfg){
            iniCfg.SetVarInt(_T("General"),_T("TrayElevateLastTick"),dwNowSec);
        }
        // 自锁 declined（2026.11.10 修循环残留）：无论 UAC 结果如何，自动提权一次后
        // 即永久停止自动提权——UAC 通过则新实例接管；UAC 被拒/超时取消则新实例未起
        // 且旧实例已退，declined 落盘保证用户手动重启后不再进入提权循环
        g_bTrayElevateDeclined=TRUE;
        if(bHaveCfg) iniCfg.SetVarInt(_T("General"),_T("TrayElevateDeclined"),1);
        if(bHaveCfg) iniCfg.Save();
        QtEdgeBarLog(_T("TRAY-ELEVATE relaunched elevated (declined self-locked)"));
        // 主动释放单实例互斥：提权交接才能完成（新实例不再被互斥要求「激活旧实例退出」）
        if(g_hSingleInstanceMutex){
            ::CloseHandle(g_hSingleInstanceMutex);
            g_hSingleInstanceMutex=NULL;
        }
        ::PostQuitMessage(0);       // 新实例已起：本实例经 DoModal 泵收 WM_QUIT 正常走退出链
        return;
    }
    DWORD dwGLE=::GetLastError();
    if(dwGLE==1223){                // ERROR_CANCELLED：用户拒绝 UAC
        g_bTrayElevateDeclined=TRUE;
        if(bHaveCfg){
            iniCfg.SetVarInt(_T("General"),_T("TrayElevateDeclined"),1);
            iniCfg.SetVarInt(_T("General"),_T("TrayElevateLastTick"),dwNowSec);
            iniCfg.Save();
        }
        QtEdgeBarLog(_T("TRAY-ELEVATE cancelled by user -> declined persisted"));
    } else {
        QtEdgeBarLog(_T("TRAY-ELEVATE launch fail gle=%u"),dwGLE);
    }
}

// 主窗口展开期置前维护 2026.10.23：贴边展开期间窗口被系统/其它窗口压下去即顶回，
// 防止唤出后又被别的软件窗口盖住；a_bAllow=FALSE（DX 独占全屏/收缩）摘除 TOPMOST
// 让位还原常态。仅在状态与目标不符时才动窗口，供 200ms 周期调用不闪烁。
// v1.0.55 重构：唤出已改为全程不激活（前台必非本窗），旧"前台为本窗才出拳"门槛令
// 维护永远停摆——这正是"有时弹出的主窗仍被普通窗口挡住"的成因；改为"实测被盖+
// 鼠标在保持区+限频"即出组合拳，出拳点亮置顶位后立即把前台还给原窗口（激活不变、
// 主窗留在置顶带），避免与其它软件反复争夺焦点
void CQuickToolDlg::EnsureMainTopmost(BOOL a_bAllow){
    // 关于窗/模态打开中：不出置前拳（TOPMOST 主窗会盖住非置顶的模态窗）v1.0.75 2026.10.29
    if(m_bAboutOpen || !IsWindowEnabled()) return;
    // 菜单模态期整体冻结（v1.0.105）：TrackPopupMenu 循环期 WM_TIMER 照常分发，本函数每拍
    // 无条件重申 HWND_TOPMOST 会把主窗插到置顶带最前、压住 #32768 菜单窗（右键菜单"弹出后
    // 立刻消失"根因）；组合拳 SetForegroundWindow 同杀菜单。覆盖主拍/快拍/收缩还原全部调用点
    if(QtThreadInMenuMode()) return;
    // 拖放进行期整体冻结（v1.0.119）：跨进程拖放期间本函数的带顶重申/对抗压制/出拳
    // （含 AttachThreadInput 挂源线程）都会中断源进程 DoDragDrop——拖文件进来建快捷
    // 方式全灭的根因；拖动结束自动恢复（判据见 QtDragInProgress）
    if(QtDragInProgress()) return;
    // v1.0.108 输入法弹窗让位闸（用户指令：快速窗口 Z 序不得调到输入法弹窗之上）：
    // 上方有输入法族窗（自家 pid 可见相交窗，或 TOOLWINDOW|NOACTIVATE 类名族外来窗）
    // 时本拍停火——位补提/带顶重申/出拳/压制全让位（任一 z 提升都可能把主窗插到
    // 候选/组合串窗之上）；检测与计败照常不减。翻转记一行防刷屏。
    // v1.0.109 扩展：第二受害窗=开始菜单弹出窗（重申会把 owned 弹出窗一并拖到输入法
    // 窗之上——搜索框输中文被遮的用户实报形态）+ 组合串在场兜外来未知类名 IME
    // v1.0.111：①硬 hold 补下方链（搜狗候选窗为非 TOPMOST 自管窗，落在已被拖到带内
    // 最前的弹出窗「下方」——上方链失明的被遮方向），确认被遮即主动沉自家窗到候选窗
    // 之下（只停火不修复=已形成的遮挡持续，用户复报「还是会遮住」的定谳根因）；
    // ②软预持：本进程窗持焦且输入法开启态即停火（候选窗随时随首键到场，重申只会把
    // 弹出窗按在候选窗上；英文态不受影响）
    HWND hMenuWnd=m_wndSysArea.StartMenuSafeHwnd();
    HWND hSinkVictim=NULL,hSinkIme=NULL;
    BOOL bImeHold=QtImeHoldAbove(m_hWnd,hMenuWnd,&hSinkVictim,&hSinkIme);
    static BOOL s_bImeHoldLast=FALSE;
    if(bImeHold!=s_bImeHoldLast){
        EdgeLog(_T("MAIN-TOP ime-hold %d"),bImeHold?1:0);
        s_bImeHoldLast=bImeHold;
    }
    BOOL bSoft=(!bImeHold && QtImeSoftHold());
    static BOOL s_bImeSoftLast=FALSE;
    if(bSoft!=s_bImeSoftLast){
        EdgeLog(_T("MAIN-TOP ime-soft %d"),bSoft?1:0);
        s_bImeSoftLast=bSoft;
    }
    BOOL bHoldAny=bImeHold||bSoft;
    if(bImeHold && hSinkVictim && hSinkIme)           // 主动让位：被遮方向确认即沉回
        QtImeSinkBelow(hSinkVictim,hSinkIme,(hSinkVictim==hMenuWnd)?_T("popup"):_T("main"));
    // v1.0.203 折叠托盘面板让位（用户实报：点溢出钮弹出系统折叠托盘面板后 QuickTool 窗口
    // 立刻盖住它，无法查看折叠图标）：面板属 explorer、TOPMOST，与主窗底部系统区带几何
    // 相交（本机实测 160x53px）。原维护链对它三连击——①每拍无条件重申 HWND_TOPMOST 把
    // 主窗插到置顶带最前压住面板；②面板被 QtFindCoveringWnd 判成「遮挡方」→快拍布防+
    // 连败 3 拍 QtSuppressCoverWnd 把面板压到 HWND_BOTTOM；③激活组合拳夺前台令面板
    // 自收。并入让位集（同输入法 hold：位补提/带顶重申/出拳/压制全停火，检测计败取证
    // 照常），并主动沉到面板之下（只动自家窗）；面板收起后下一拍重申链自动回带顶，
    // 无须显式还原。翻转记一行防刷屏
    HWND hTrayOvf=QtTrayOverflowWnd();
    BOOL bOvfHold=(hTrayOvf!=NULL);
    static BOOL s_bOvfHoldLast=FALSE;
    if(bOvfHold!=s_bOvfHoldLast){
        EdgeLog(_T("MAIN-TOP tray-overflow-hold %d"),bOvfHold?1:0);
        s_bOvfHoldLast=bOvfHold;
    }
    if(bOvfHold) QtYieldToTrayOverflow(m_hWnd,_T("MAIN-TOP"));
    bHoldAny=bHoldAny||bOvfHold;
    BOOL bTop=(GetExStyle()&WS_EX_TOPMOST)!=0;
    if(a_bAllow && !bTop && !bHoldAny){
        SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        if(!(GetExStyle()&WS_EX_TOPMOST))
            SetWindowPos(&wndTop,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); // TOPMOST 被拒→普通层最前兜底
        EdgeLog(_T("MAIN-TOP reassert allow=%d now=%d"),a_bAllow,(GetExStyle()&WS_EX_TOPMOST)?1:0);
        bTop=(GetExStyle()&WS_EX_TOPMOST)!=0;
    }
    else if(!a_bAllow && bTop){
        EdgeLog(_T("MAIN-TOP remove (allow=0)"));
        SetWindowPos(&wndNoTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        m_iCoverStreak=0;                             // 让位期遮挡计数无意义，复位
        return;
    }
    // 带内顶回（任务栏式遮挡解除，v1.0.101 建 v1.0.104 强化）：TOPMOST 位已亮≠置顶带内
    // 最前——其它进程的 TOPMOST 窗口后创建/后提升会压到本窗前面（用户实测「弹出的主窗
    // 仍被其它窗口遮挡」主因）。v1.0.104 改为每拍无条件重申 HWND_TOPMOST：不再依赖遮挡
    // 实测作触发条件——IsCoveredAbove 对 IME 候选/点击穿透层有检测盲区，遮挡方完全可能
    // 落在盲区里压住本窗而不触发顶回；任务栏式每拍直接插回置顶带最前，盲区遮挡一并解除。
    // 全程 SWP_NOACTIVATE|NOMOVE|NOSIZE——不激活、不动位置、无闪烁，本窗已在带顶时系统
    // 自然空操作。随后复读实测仍被盖才累计连续失败拍数（本机窗口管控会静默吞进程内
    // z 提升），供组合拳限频收紧判定
    if(a_bAllow){
        // v1.0.104 每拍无条件重申 HWND_TOPMOST（任务栏式，位亮态）：不再依赖遮挡
        // 实测作触发条件——IsCoveredAbove 对 IME 候选/点击穿透层有检测盲区，遮挡方完全可能
        // 落在盲区里压住本窗而不触发顶回；任务栏式每拍直接插回置顶带最前，盲区遮挡一并解除。
        // v1.0.107 关键修：位亮不再是遮挡维护前置条件——本机窗口管控/沙箱时段会静默吞
        // z 提升（reassert now=0 连发实证），原版 `a_bAllow && bTop` 门在位被吞态把遮挡
        // 计败/身份取证/升级出拳/对抗压制整体锁死（streak 恒 0，v1.0.102 readme 已录该
        // 形态，用户机恰是此形态——被盖无人管）；改为位被吞时照常实测+计败+取证+压制
        // v1.0.108：让位拍跳过重申本身（候选窗在上，重申=把它压到主窗后面）；
        // 下方检测/计败/取证照常
        if(bTop && !bHoldAny) SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        HWND hOff=QtFindCoveringWnd(m_hWnd,8,8);
        if(hOff){
            m_iCoverStreak++;
            // v1.0.107 遮挡方身份取证：streak=1/3/15 各记一行（类名/标题/pid/映像名/
            // 矩形/置顶位）；双侧置顶位均亮而遮挡仍在=「被吞」或「对抗窗反压」嫌疑
            // （swallow-suspect），配合 suppress 行的 ret/err 可在用户机上区分三形态
            if(m_iCoverStreak==1 || m_iCoverStreak==3 || m_iCoverStreak==15){
                QtLogCoverOffender(_T("MAIN-TOP"),hOff,m_hWnd);
                if((GetExStyle()&WS_EX_TOPMOST) && (::GetWindowLongPtr(hOff,GWL_EXSTYLE)&WS_EX_TOPMOST))
                    EdgeLog(_T("MAIN-TOP swallow-suspect self-top=1 off-top=1 streak=%d"),m_iCoverStreak);
            }
            if(m_iCoverStreak==3)
                EdgeLog(_T("MAIN-TOP in-band raise failing streak=3"));
        }else if(m_iCoverStreak!=0){
            EdgeLog(_T("MAIN-TOP in-band raise cleared (streak %d)"),m_iCoverStreak);   // 遮挡解除取证（含首发解除与连败后解除）
            m_iCoverStreak=0;
        }
    }else if(m_iCoverStreak!=0) m_iCoverStreak=0;     // 未被盖/让位期：计数即失效
    // 组合拳重申：上方被实测遮挡 + 鼠标确实在主窗保持区（用户正在用本窗）+ 距上次出拳
    // ≥限频才动手。限频缺省 600ms 防与其它软件反复争夺焦点；带内顶回连续 ≥3 拍失败
    // （z 提升被窗口管控静默吞、遮挡方可能持续重申自身置顶）时收紧为 300ms 压制，
    // 并记 escalate 取证 v1.0.101
    if(a_bAllow && !bHoldAny && IsCoveredAbove()){
        DWORD dwNow=::GetTickCount();
        BOOL bEscalate=(m_iCoverStreak>=3);
        DWORD dwLimit=bEscalate?300:600;
        if(dwNow-m_dwFrontRetryTick>=dwLimit){
            if(bEscalate)
                EdgeLog(_T("MAIN-TOP punch escalate streak=%d limit=300ms"),m_iCoverStreak);
            POINT pnt;
            ::GetCursorPos(&pnt);
            CRect rcSelf;
            GetWindowRect(&rcSelf);
            rcSelf.InflateRect(12,8);                 // 与唤出保持区同容差
            // 唤出保持期内不受光标位置限制：刚唤出的面板必须保持可见（指令2 本意），
            // 光标还在赶来途中不能因不在保持区就放任被盖 2026.10.27
            BOOL bHold=(dwNow-m_dwEdgeWakeTick<(DWORD)m_iEdgeShrinkDelay);   // v1.0.155：固定 1500ms 改设置页可配的 m_iEdgeShrinkDelay（缺省 500ms）
            if(bHold || rcSelf.PtInRect(pnt)){
                m_dwFrontRetryTick=dwNow;
                // v1.0.107 对抗压制（streak≥3 收紧形态随 punch 300ms 限频）：先取当前
                // 遮挡方现形，带内顶回连续失败的对抗窗直接压底——出拳目标改为遮挡方，
                // 绕开「本窗 z 提升被静默吞」死路；压制后复插带顶确保带内最前
                HWND hOff=QtFindCoveringWnd(m_hWnd,8,8);
                if(bEscalate && hOff){
                    QtLogCoverOffender(_T("MAIN-TOP"),hOff,m_hWnd);
                    QtSuppressCoverWnd(m_hWnd,hOff,_T("MAIN-TOP"));
                    SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
                }
                HWND hPrevFore=::GetForegroundWindow();
                EdgeLog(_T("MAIN-TOP punch covered=1 hold=%d prevFore=0x%p"),bHold?1:0,hPrevFore);
                ForceWindowForeground(m_hWnd,TRUE);
                // 置顶位点亮（遮挡解除）即还原前台：用户当前激活窗口不受影响。
                // v1.0.104：还前台会把同为置顶带的前台窗抬回本窗之上——紧接复插带顶，
                // 消除「顶回→还前台→又被盖」的拉锯回退（实测被盖判定在还原前做的，
                // 还原动作本身可能再次改变带内 z 序）
                if(!IsCoveredAbove() && hPrevFore && hPrevFore!=m_hWnd && ::IsWindow(hPrevFore)){
                    ::SetForegroundWindow(hPrevFore);
                    SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
                    EdgeLog(_T("MAIN-TOP punch fore restored 0x%p"),hPrevFore);
                }
            }
        }
    }
}

// 收缩态重建图标分组控件：销毁并按配置重建全部分组（列表/自管 tooltip/图像列表/OLE 目标/
// 分组条），使下一次唤出所处的控件状态与进程首次唤出等价——首次唤出在本机被大量实证安全，
// 而跨收缩-再唤出周期的后续唤出会在约 1 秒内触发 COMCTL32 读已释放堆崩溃（本机消息层与
// comctl 子类窗口交互的环境问题，2026.10.28 多轮二分：与处理代码内容/tooltip/LVM 流量均
// 无关，v1.0.59-64 各种防御皆无效）；重建全程处于隐藏态，用户无感知 2026.10.28
// 限频 2026.10.28：QT_EDGE_REBUILD_MIN_MS 内不重复重建——收缩/唤出振荡时高频销毁重建
// 正是崩溃触发形态；闸+保持期下正常节奏（≥1500ms 一轮）不会触发限频，仅拦病理振荡
void CQuickToolDlg::ResetIconGroupsHidden(){
    if(!GetSafeHwnd()) return;
    DWORD dwNow=::GetTickCount();
    if(m_dwLastRebuildTick!=0 && dwNow-m_dwLastRebuildTick<QT_EDGE_REBUILD_MIN_MS){
        EdgeLog(_T("REBUILD skip (limit %ums)"),(unsigned)(dwNow-m_dwLastRebuildTick));
        return;
    }
    m_dwLastRebuildTick=dwNow;
    ClearIconGroups();
    LoadIconBar();
    EdgeLog(_T("REBUILD done"));
}

// 光标实测是否在贴边保持区 2026.10.28：主窗矩形上下各放 8px、贴边侧再放 12px（覆盖边条
// 热区）——与 200ms 轮询保持判定完全同一几何；WM_MOUSELEAVE 收缩前用它复核真实光标，
// 伪/陈旧回执（光标仍在窗内）一律不收缩，根治"鼠标还在主窗上窗口就消失"
BOOL CQuickToolDlg::IsCursorInEdgeKeepZone(){
    int iEdge=GetStickEdge();
    if(iEdge==0) return FALSE;
    POINT pnt;
    if(!::GetCursorPos(&pnt)) return FALSE;             // 取不到光标：按不在区处理（宁可由轮询收尾）
    CRect rcSelf;
    GetWindowRect(&rcSelf);
    rcSelf.InflateRect(0,8);
    if(iEdge<0) rcSelf.left-=12;
    else        rcSelf.right+=12;
    return rcSelf.PtInRect(pnt)!=FALSE;
}

// 贴边收缩统一收口 2026.10.28：还原非置顶→显示边条并同步画出把手→隐藏主窗→限频重建控件
// （先显后隐 2026.11.27）。两处收缩路径（200ms 轮询/WM_MOUSELEAVE）共用，并在此记防振荡闸基准时刻
void CQuickToolDlg::ShrinkAtEdge(){
    m_dwLastShrinkTick=::GetTickCount();
    EdgeLog(_T("SHRINK"));
    m_wndSysArea.CloseSysPopups();                        // 收缩前收起折叠托盘/音量弹出窗（主窗已隐而弹窗仍浮=孤儿，任务4）2026.10.31
    // 收缩前撤全部自绘 tooltip（各组图标 tip+窗口列表行 tip）2026.11.17：QTIconTip 是
    // owner=主窗的 WS_POPUP——主窗 SW_HIDE 仅连带隐藏（逻辑可见），主窗展开时系统自动
    // 复活显示态 tooltip；此后不扫过列表就永不触发 LEAVE，轻则行 tip 常驻浮屏、重则
    // 图标区旧窗经重建后句柄丢失成永久孤儿（用户「tooltip 一直在屏上无法关闭」主根因）
    for(int i=0;i<GetIconGroupCount();i++){
        QT_ICON_GROUP* pGroup=GetIconGroup(i);
        if(pGroup && pGroup->pList) pGroup->pList->ForceTipHide();
    }
    m_wndList.HideRowTip();
    EnsureMainTopmost(FALSE);                           // 还原非置顶，不把唤出期的 TOPMOST 带进常态 2026.10.23
    // 先显把手并同步画出、再隐藏主窗 2026.11.27（用户「缩到把手时把手没有立刻出现」根因修复）：
    // 仅 ShowWindow 时上屏的只是 STATIC 类背景（浅灰），真把手要等 WM_PAINT——被下方的同步
    // 重建（本机日志 SHRINK→REBUILD done 中位 408ms）堵在消息循环后面；同步绘制后把手像素
    // 已进表面，DWM 下一帧即上屏，与主窗消失落在同帧/相邻帧无空窗期。边条是主窗的 owned
    // 窗口，owner SW_HIDE 不连带隐藏 owned 窗（仅最小化才连带），先显后隐顺序安全
    m_edgeBar.ShowBar();
    m_edgeBar.RedrawWindow(NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW);
    ShowWindow(SW_HIDE);
    ResetIconGroupsHidden();                            // 收缩即重建（隐藏态无感知，限频防振荡）2026.10.28
}

// 任意鼠标按下即收起系统区弹出物（任务4 2026.10.31）：QuickTool 主窗/子控件任意位置点击
// 都应隐藏已弹出的折叠托盘溢出窗（NotifyIconOverflowWindow）与音量滑块弹出窗——
// 经 PreTranslateMessage 全树拦截（模态 RunModalLoop 的泵经 WalkPreTranslateTree 上溯
// 到本窗，子控件消息全覆盖）；豁免两类点击：溢出箭头槽自身（其 BM_CLICK 自带弹/收
// 切换，先收会吞掉弹开动作）与音量弹出窗本体（窗口自有外部点击关闭逻辑）
BOOL CQuickToolDlg::PreTranslateMessage(MSG* pMsg){
    if((pMsg->message==WM_LBUTTONDOWN||pMsg->message==WM_RBUTTONDOWN||pMsg->message==WM_MBUTTONDOWN)
        && pMsg->hwnd && ::IsWindow(pMsg->hwnd)){
        if(!m_wndSysArea.IsPopupKeepClick(pMsg->hwnd,pMsg->message,pMsg->lParam)) m_wndSysArea.CloseSysPopups();
    }
    return CDialogEx::PreTranslateMessage(pMsg);
}

void CQuickToolDlg::UpdateEdgeShrink(){
    if(!m_edgeBar.GetSafeHwnd()) return;
    CRect rcWin;
    GetWindowRect(&rcWin);
    int iScreenWidth=GetScreenWidth();
    // 屏幕指标变化检测（DPI 缩放比/分辨率运行中变更）2026.11.11：非 DPI-aware 进程
    // 一改缩放比屏幕虚拟坐标整体缩水/回弹，把手态下边条（及隐藏主窗）矩形全部停在
    // 旧坐标——出屏则由下方出屏自愈兜底，屏内离缘错位（如 125%→100% 把手停在
    // x=1530 距右缘 390px，不相交判据永不触发）则需主动重对齐。首拍缓存 0 不触发；
    // 侧别由 ShowBar 内 AlignToWindow 既有 bNearLeft/bNearRight 判定（主窗旧矩形仍
    // 贴原缘或保持原侧），无需新增选边代码；主窗展开态不加码——变化后光标必不在
    // 保持区→既有收缩链路自动收→ShowBar 已重对齐
    int iScreenHeight=GetScreenHeight();
    if(m_iLastScreenWidth!=0 && (m_iLastScreenWidth!=iScreenWidth || m_iLastScreenHeight!=iScreenHeight)
       && m_edgeBar.IsBarVisible()) m_edgeBar.ShowBar();
    m_iLastScreenWidth=iScreenWidth;
    m_iLastScreenHeight=iScreenHeight;
    int iEdge=GetStickEdge();                           // -1=贴左缘，1=贴右缘，0=未贴
    if(iEdge==0){
        // 未贴边：确保边条隐藏、主窗口可见，并还原非置顶（唤出期 TOPMOST 在此兜底还原）2026.10.23
        EnsureMainTopmost(FALSE);
        if(m_edgeBar.IsBarVisible()) m_edgeBar.HideBar();
        if(!IsWindowVisible()) ShowWindow(SW_SHOW);
        return;
    }
    POINT pnt;
    GetCursorPos(&pnt);
    // 唤出保持：主窗口可见时，鼠标在窗口矩形内或在边条热区（贴边侧外 6px 条带）
    // 都算"还在使用"，保持显示；鼠标真正离开贴边侧区域才收缩 2026.10.21/10.22
    if(IsWindowVisible()){
        // 上下文菜单弹出中不收缩：菜单展开在主窗外，光标必然"离开保持区"，200ms 轮询会把
        // 菜单属主（主窗）直接隐藏→TrackPopupMenu 失去属主整菜单瞬间消失（右键菜单
        // "弹出后立刻就隐藏"根因）2026.10.31
        // v1.0.93：开始菜单展开同样在主窗外，不收缩（R2）；v1.0.96：折叠托盘溢出窗在场同理——
        // 光标移向溢出窗必出保持区，先收缩会把主窗连带溢出窗一起收走（托盘图标点不到）2026.11.03
        if(m_bCtxMenuOpen || m_wndSysArea.IsStartMenuOpen() || m_wndSysArea.IsTrayOverflowOpen()) return;   // v1.0.93 开始菜单（R2）/v1.0.96 溢出窗
        // 唤出保持期内不收缩：刚唤出的主窗至少完整停留一个保持期——光标未及进入
        // （合成唤出/快速掠过）时 200ms 判定会立即跟收，配合 OnMouseLeave 伪回执
        // 忽略即 v1.0.56 "唤出 3s 从未可见"的间歇根因；保持期内置顶维护照常 2026.10.27
        // v1.0.155：保持期长度改设置页可配（缺省 500ms，原固定 1500ms）2026.11.27
        if(::GetTickCount()-m_dwEdgeWakeTick<(DWORD)m_iEdgeShrinkDelay) return;
        if(IsCursorInEdgeKeepZone()) return;            // 鼠标还在窗口/边条区域，保持（同一几何判据）2026.10.28
        ShrinkAtEdge();                                 // 鼠标已离开：统一收口收缩 2026.10.28
        return;
    }
    // 死态自愈：主窗隐藏而边条也被隐藏=无从唤出（唤出 show 被整体吞且伪回执不再显条
    // 的极端链），恢复把手保证始终有唤出入口 2026.10.27
    if(!m_edgeBar.HitBar(pnt) && !m_edgeBar.IsBarVisible()) m_edgeBar.ShowBar();
    // 出屏自愈（DPI 缩放比运行中变更）：本进程非 DPI-aware，缩放比一改屏幕虚拟坐标整体
    // 缩水（如 1920→1536），已显边条的 x 仍停在旧物理值上→整条越出屏幕，而
    // IsWindowVisible 仍 TRUE、上面的死态自愈永不触发→把手永久消失（左缘 x=0 不受
    // 影响，仅右缘复现）。矩形与当前主屏完全不相交即按当前 metrics 重新对齐（ShowBar
    // 内 AlignToWindow 现算 iX=屏宽-条宽+纵向夹取）并补 TOPMOST，把手即刻回屏内。
    // 主窗展开态出屏无需此处管：光标必不在保持区→既有收缩链路自动收→ShowBar 重对齐
    if(m_edgeBar.IsBarVisible()){
        CRect rcBar,rcInt,rcScreen(0,0,GetScreenWidth(),GetScreenHeight());
        m_edgeBar.GetWindowRect(&rcBar);
        if(!rcInt.IntersectRect(&rcBar,&rcScreen)) m_edgeBar.ShowBar();
    }
    // 关于窗/模态打开中：门把手不触发唤出（把手保持可见，关窗后即可恢复）v1.0.75 2026.10.29
    if(m_bAboutOpen || !IsWindowEnabled()) return;
    // 主窗口隐藏中：鼠标进入边条热区→唤出
    if(m_edgeBar.HitBar(pnt)){
        int iW=rcWin.Width();
        int iH=rcWin.Height();
        int iX=(iEdge<0)?0:iScreenWidth-iW;             // 展开到对应贴边位置
        int iY=rcWin.top;
        if(iY<0) iY=0;
        int iSH=GetScreenHeight();
        if(iY>iSH-iH) iY=iSH-iH;
        // 丝滑唤出（关重绘→原子定位+显示→重开重绘并整窗立即重画）+ 置顶唤出 2026.10.23；
        // 闸拦下（返回 FALSE）则保持边条可见，光标在把手上由下一拍/WM_MOUSEMOVE 再试 2026.10.28
        if(ExpandAtEdge(iX,iY,iW,iH)){
            m_edgeBar.HideBar();
            TrackMouseLeave();                          // 与事件路径一致：武装离窗即缩（OnMouseLeave 光标实测把关）2026.10.27
        }
    }
}

void CQuickToolDlg::OnTimer(UINT_PTR nIDEvent){
    // 托盘宿主 UIPI 拒消息连拍到（SysArea 请求）：提权重启自身——本进程对 HIGH 托盘
    // 宿主的托盘消息全被拒（镜像/三联/溢出钮全失效），提权到同级即恢复；用户曾拒绝
    // UAC（declined）则跳过不再弹 2026.11.09
    if(g_bTrayElevateRequest){
        g_bTrayElevateRequest=FALSE;
        if(g_bTrayElevateDeclined){
            g_bTrayElevateSuppressed=TRUE;  // declined 后停掉 SweepTray 的计数与请求（防日志刷屏）
            QtEdgeBarLog(_T("TRAY-ELEVATE suppressed (declined)"));
        } else {
            QtTrayRelaunchElevated();
        }
    }
    if(nIDEvent==4){                                        // 搜索池空闲维护拍：v1.0.93 一次性预建 → v1.0.188 周期化
        if(!m_bPoolPrewarm){                                // 首拍=启动预建（原行为：空闲 5s 构建一次）；随后转 30s 周期
            m_bPoolPrewarm=TRUE;
            SetTimer(4,30000,NULL);
        }
        // 周期拍：stale-while-revalidate 收尾——快速窗口打开遇 TTL 过期已改为旧池即显
        // （EnsureIndex 只置挂起标记不再同步重建），此处趁菜单/拖放/快速窗口不在场时
        // 静默重建，下次打开零等待且拿到新池；重建会销毁池内图标并整体重建 m_aPool，
        // 快速窗口可见时池下标/句柄被视图引用，必须跳过（关窗后下一拍补上，≤30s）
        // v1.0.193：重建改后台线程（BeginRebuildAsync，完成 QT_WM_CATALOG_REBUILT 通知
        // 处理器换池）——原 EnsureIndex(TRUE) 同步全量重建仍在 UI 线程，杀软/慢盘下
        // 500ms 预算实跑 20s+ 曾卡死电脑（快速窗口关闭后下一拍命中，点击无响应）
        // v1.0.200：补回丢失的启动预建——v1.0.193 改后台线程时把 v1.0.188 首拍同步
        // EnsureIndex 弄丢（IsRefreshPending 恒 FALSE 池从未建过），致每次启动后首开
        // 快速窗口都落回 Open() 的同步建池秒级阻塞；条件放宽为 挂起重建 OR 池未建，
        // 首拍即 BeginRebuildAsync 后台预建（UI 零阻塞），首开由 Open() 分支即显空窗
        // 等建毕通知现场填充
        if(!QtThreadInMenuMode() && !QtDragInProgress()
            && !m_wndSysArea.IsStartMenuOpen()
            && (g_theCatalog.IsRefreshPending() || !g_theCatalog.IsIndexReady())
            && !g_theCatalog.IsBuildingAsync()){
            g_theCatalog.BeginRebuildAsync(m_hWnd);
        }
        return;                                             // 周期常驻不再回收，空闲拍成本=几次数值比较
    }
    if(nIDEvent==5){                                        // v1.0.104 遮挡压制快拍：被盖期 60ms 只跑置顶维护，
        if(QtThreadInMenuMode()) return;                    // 菜单模态期冻结 z 操作但保活定时器不回收——菜单关后立即恢复压制（v1.0.105）
        if(QtDragInProgress()) return;                      // 拖放进行期同冻结（v1.0.119）：快拍出拳/压制会杀掉源进程拖放；保活等拖动结束后恢复
        if(IsWindowVisible() && GetStickEdge()!=0 && !CEdgeBarWnd::IsForegroundFullScreen(m_hWnd)){
            EnsureMainTopmost(TRUE);                        // 任务栏式贴身压制（组合拳自带 600/300ms 限频不放大）
            m_edgeBar.EnsureTopmost(TRUE);
            if(!IsCoveredAbove() && !m_edgeBar.IsCoveredByForeign()){
                m_iCoverCalm++;
                if(m_iCoverCalm>=10){                       // 连续 10 拍（≈600ms）实测无遮挡→回收快拍回常态
                    KillTimer(5);
                    if(m_bCoverFast){ m_bCoverFast=FALSE; EdgeLog(_T("MAIN-TOP fastbeat disarm")); }
                }
            }else m_iCoverCalm=0;
        }else{ KillTimer(5); if(m_bCoverFast){ m_bCoverFast=FALSE; EdgeLog(_T("MAIN-TOP fastbeat disarm (hidden)")); } }
        return;
    }
    g_theSched.Tick();                                // 月历日程到点检查（O(条数) 缓存比对，无忙等；菜单模态期不喂拍但关后 ≤200ms 补上，v1.0.174）
    UpdateEdgeShrink();
    // 闪烁任务清理（v1.0.144）2026.11.24：窗口销毁/已前台/30s 无 FLASH 续期→移除
    // （任务栏闪灯自停语义；NOFG 型闪烁已由前台判据覆盖）；变化即同步边条+列表两面
    if(m_aFlashTasks.GetSize()>0){
        DWORD dwNow=::GetTickCount();
        BOOL bChanged=FALSE;
        HWND hForeFlash=::GetForegroundWindow();
        for(int i=(int)m_aFlashTasks.GetSize()-1;i>=0;i--){
            HWND hF=m_aFlashTasks[i].hWnd;
            if(!::IsWindow(hF) || hF==hForeFlash || dwNow-m_aFlashTasks[i].dwTick>30000){
                m_aFlashTasks.RemoveAt(i);
                bChanged=TRUE;
            }
        }
        if(bChanged) SyncFlashUI();
    }
    // 主窗隐藏（收缩态）时列表不可见不必刷 2026.10.27
    if(m_wndList.GetSafeHwnd()){
        m_iWndListTick++;
        if(m_iWndListTick>=5){
            m_iWndListTick=0;
            if(IsWindowVisible() && !m_bWndListCollapsed) m_wndList.Refresh();   // 折叠态冻结不刷（还原时唤出/展开即刷）2026.11.22
        }
    }
    // 底部系统区带（托盘镜像+时钟，FR-5）2026.10.30：仅展开可见时喂帧（内部每 5 拍≈1s
    // 做时钟串比对+托盘 Sweep）；收缩态随主窗隐藏不喂
    if(IsWindowVisible() && m_wndSysArea.GetSafeHwnd()) m_wndSysArea.OnHostTick();
    g_theCatalog.FlushIfDirty();                            // v1.0.93：最近程序防抖落盘（内部 10s 节流，零负担）
    // 唤出保持期主窗置顶维护 2026.10.23：贴边展开期间 TOPMOST 被丢/被其它置顶窗口
    // 压住即补回；前台出现 DX 独占全屏时摘 TOPMOST 让位（与边条同策略）
    if(IsWindowVisible() && GetStickEdge()!=0)
        EnsureMainTopmost(!CEdgeBarWnd::IsForegroundFullScreen(m_hWnd));
    // 边条永久置顶维护：TOPMOST 被丢即补回；前台出现 DX 独占全屏时让位（退出全屏自动恢复）2026.10.22
    m_edgeBar.EnsureTopmost(!CEdgeBarWnd::IsForegroundFullScreen(m_hWnd));
    // 遮挡压制快拍布防（v1.0.104）：常态 200ms 拍实测任一窗被盖即启 60ms 子拍贴身压制
    // ——拉锯期（遮挡方自身也在重申置顶）用户肉眼可见的覆盖窗从 ≤200ms 压到 ≤60ms；
    // 子拍自动回收见 OnTimer ID=5
    if(IsWindowVisible() && GetStickEdge()!=0 && !CEdgeBarWnd::IsForegroundFullScreen(m_hWnd)
        && (IsCoveredAbove() || m_edgeBar.IsCoveredByForeign())){
        SetTimer(5,60,NULL);
        m_iCoverCalm=0;                              // 上轮 disarm 残值清零（否则再布防首个无遮挡拍即回收，独立审查 v1.0.104）
        if(!m_bCoverFast){ m_bCoverFast=TRUE; EdgeLog(_T("MAIN-TOP fastbeat arm (covered)")); }
    }
    // 自愈：应用自身从不使用点击穿透/分层透明/禁止激活，若窗口被外部工具注入
    // WS_EX_TRANSPARENT（看得见点不着）或 WS_EX_LAYERED(alpha≈0)/WS_EX_NOACTIVATE
    // （表现为"边条唤出后主窗口肉眼不可见"，2026.10.22 实测曾被外部自动化工具注入，
    // 且注入可发生在收缩隐藏期间），周期性摘除——隐藏态也摘，唤出必然干净 2026.10.21/10.23
    {
        LONG_PTR lEx=GetWindowLongPtr(m_hWnd,GWL_EXSTYLE);
        LONG_PTR lBad=WS_EX_TRANSPARENT|WS_EX_LAYERED|WS_EX_NOACTIVATE;
        if(lEx & lBad){
            EdgeLog(_T("HEAL strip bad exstyle 0x%p -> 0x%p"),lEx,lEx & ~lBad);
            SetWindowLongPtr(m_hWnd,GWL_EXSTYLE,lEx & ~lBad);
        }
    }
    CDialogEx::OnTimer(nIDEvent);
}

// 自测钩子启用判定：exe 旁存在 QTL_selftest.flag 才允许（交付环境无旗标=零影响，
// 先例=QTL_log.flag 取证旗标；每次现查不缓存，便于运行中创建/删除旗标切换）2026.11.03
static BOOL QtSelfTestEnabled(){
    TCHAR szExe[MAX_PATH];
    DWORD dwLen=GetModuleFileName(NULL,szExe,MAX_PATH);
    if(dwLen<=0 || dwLen>=MAX_PATH) return FALSE;
    LPTSTR lpszSlash=_tcsrchr(szExe,_T('\\'));
    if(!lpszSlash) return FALSE;
    *lpszSlash=_T('\0');
    TCHAR szFlag[MAX_PATH];
    if(_sntprintf_s(szFlag,MAX_PATH,_TRUNCATE,_T("%s\\QTL_selftest.flag"),szExe)>=MAX_PATH) return FALSE;
    return ::GetFileAttributes(szFlag)!=INVALID_FILE_ATTRIBUTES;
}

// 前台拳节流自测钩子（v1.0.95，验收取证用）：外部 post WM_APP+310（wParam=连击次数，缺省 5），
// 进程内以「出拳→还原前台」节奏连击 ForceWindowForeground——精确复现 ExpandAtEdge/EnsureMainTopmost
// 维护拍「出拳点亮置顶位后立即还前台」的拉锯形态（同前台洪水场景），供 PUNCH/PUNCH-SKIP 日志取证。
// 无 QTL_selftest.flag 时零操作；目标=主窗（本进程可置前成功，保证每次出拳完整走完链路）
LRESULT CQuickToolDlg::OnSelfPunchTest(WPARAM a_wParam, LPARAM a_lParam){   // 参数补 a_ 前缀（FR-6.13）2026.11.06
    UNREFERENCED_PARAMETER(a_lParam);
    if(!QtSelfTestEnabled()) return 0;
    int iCount=(int)a_wParam;
    if(iCount<=0) iCount=5;
    if(iCount>50) iCount=50;                        // 上限防误用
    HWND hTarget=m_hWnd;
    HWND hFore0=::GetForegroundWindow();
    if(hFore0==hTarget){                            // 主窗已前台：目标换边条（避免 hFore==a_hWnd 短路）
        hTarget=m_edgeBar.GetSafeHwnd();
        if(!hTarget) return 0;
    }
    for(int i=0;i<iCount;i++){
        ForceWindowForeground(hTarget);
        if(hFore0 && ::IsWindow(hFore0) && hFore0!=hTarget)
            ::SetForegroundWindow(hFore0);          // 还原前台（模拟维护拍拉锯——节流闸针对的真实形态）
        ::Sleep(50);
    }
    return 0;
}

// 边条 OnMouseMove 同步通知：直接唤出主窗口（事件驱动，Timer 轮询做兜底）2026.10.21
static BOOL QtIsTaskbarListableWnd(HWND a_hWnd);     // 任务栏同规则可列窗谓词（定义在窗口列表枚举处）前置声明 2026.11.24

// Shell 钩子 FLASH→收录闪烁任务（后台窗任务栏闪灯，如微信新消息）2026.11.24：
// 任务栏同规则过滤（QtIsTaskbarListableWnd 单源谓词）+ 已前台不收录；同 hwnd 去重
// 重录仅续期+图标刷新；最新置顶，溢出丢最旧；显示面同步走 SyncFlashUI
void CQuickToolDlg::AddFlashTask(HWND a_hWnd){
    if(!QtIsTaskbarListableWnd(a_hWnd)) return;
    if(::GetForegroundWindow()==a_hWnd) return;         // 已前台的不算错过
    DWORD dwNow=::GetTickCount();
    for(int i=0;i<(int)m_aFlashTasks.GetSize();i++){
        if(m_aFlashTasks[i].hWnd==a_hWnd){
            m_aFlashTasks[i].dwTick=dwNow;              // 重录：续期+图标内容刷新
            m_aFlashTasks[i].hIcon=m_wndList.GetWndSmallIcon(a_hWnd);
            return;
        }
    }
    QT_FLASH_TASK t;
    t.hWnd=a_hWnd;
    t.hIcon=m_wndList.GetWndSmallIcon(a_hWnd);          // 句柄归目标窗口所有，不 DestroyIcon
    t.dwTick=dwNow;
    m_aFlashTasks.InsertAt(0,t);                        // 最新置顶
    if(m_aFlashTasks.GetSize()>QT_FLASH_MAX) m_aFlashTasks.RemoveAt(m_aFlashTasks.GetSize()-1);
    SyncFlashUI();
}

// 闪烁任务→双显示面同步（每拍喂，内部零流量判同）2026.11.24：边条=加宽图标条+闪烁
// （主窗弹出时边条整体隐藏，即「主窗弹出立刻隐藏弹出图标」）；窗口列表=闪烁行暖色高亮
void CQuickToolDlg::SyncFlashUI(){
    int iCount=(int)m_aFlashTasks.GetSize();
    m_edgeBar.SetFlashTasks(iCount>0?m_aFlashTasks.GetData():NULL,iCount);
    static HWND s_aBuf[QT_FLASH_MAX];                   // 每拍 hwnd 快照（≤6 元素，UI 线程单点调用）
    for(int i=0;i<iCount;i++) s_aBuf[i]=m_aFlashTasks[i].hWnd;
    m_wndList.SetFlashHwnds(iCount>0?s_aBuf:NULL,iCount);
}

// 边条闪烁图标点击（WM_APP+312，边条 WM_LBUTTONDOWN 直发）2026.11.24：切换到该窗口
// 并从闪烁集移除；不走 WM_APP+301 唤出链——主窗保持收缩，图标条随移除撤宽
// v1.0.145：弃用 ActivateWnd（其首分支"点已激活=最小化"对提醒点击是错的——微信类
// 后台自动激活窗在点击瞬间持前台、或 IsWndActivated 前台飘走兑底误判时，点图标反被
// 最小化），内联专用必切序列：图标化恢复/隐藏显示→已前台仅提带顶→组合拳置前→校验
// 非目标 120ms 重试一次；任何分支不发 SC_MINIMIZE
LRESULT CQuickToolDlg::OnEdgeFlashActivate(WPARAM a_wParam, LPARAM a_lParam){
    UNREFERENCED_PARAMETER(a_wParam);                   // 槽位号冗余，以 hwnd 为准
    HWND hFlash=(HWND)a_lParam;
    if(hFlash && ::IsWindow(hFlash)){
        for(int i=0;i<(int)m_aFlashTasks.GetSize();i++){
            if(m_aFlashTasks[i].hWnd==hFlash){
                if(::IsIconic(hFlash)) ::ShowWindow(hFlash,SW_RESTORE);         // 图标化先恢复
                else if(!::IsWindowVisible(hFlash)) ::ShowWindow(hFlash,SW_SHOW);   // 隐藏则显示
                if(::GetForegroundWindow()==hFlash){
                    ::SetWindowPos(hFlash,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);   // 已前台仅提普通带最前防被盖
                }else{
                    ForceWindowForeground(hFlash,FALSE);                        // 置前组合拳
                    if(::GetForegroundWindow()!=hFlash){                        // 首拳未夺：120ms 后重试一次
                        ::Sleep(120);
                        if(::IsIconic(hFlash)) ::ShowWindow(hFlash,SW_RESTORE);
                        ForceWindowForeground(hFlash,FALSE);
                        if(::GetForegroundWindow()==hFlash)
                            ::SetWindowPos(hFlash,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
                    }
                }
                m_aFlashTasks.RemoveAt(i);
                SyncFlashUI();
                break;
            }
        }
    }
    return 0;
}

LRESULT CQuickToolDlg::OnEdgeBarNotify(WPARAM a_wParam, LPARAM a_lParam){   // 参数补 a_ 前缀（FR-6.13）2026.11.06
    UNREFERENCED_PARAMETER(a_wParam);          // 本入口只作唤出触发，不消费参数
    UNREFERENCED_PARAMETER(a_lParam);
    if(m_bAboutOpen || !IsWindowEnabled())
        return 0;                           // 关于窗/模态打开中：门把手不触发唤出（防模态下置前链死锁）v1.0.75 2026.10.29
    if(m_edgeBar.GetSafeHwnd() && !IsWindowVisible()){
        // 先摘外部注入的隐形样式再唤出，保证本次唤出即刻可见可交互 2026.10.23
        LONG_PTR lEx=GetWindowLongPtr(m_hWnd,GWL_EXSTYLE);
        LONG_PTR lBad=WS_EX_TRANSPARENT|WS_EX_LAYERED|WS_EX_NOACTIVATE;
        if(lEx & lBad){
            SetWindowLongPtr(m_hWnd,GWL_EXSTYLE,lEx & ~lBad);
        }
        UpdateEdgeShrink();                 // 内部按 GetCursorPos 判定并唤出
        // 双保险：判定因坐标差失败时强制唤出（边条上有真实鼠标事件，必然该唤出）；
        // 闸拦下（返回 FALSE）则保持边条可见，把手上真实 WM_MOUSEMOVE 会再触发 2026.10.28
        if(!IsWindowVisible()){
            CRect rcWin;
            GetWindowRect(&rcWin);
            int iX=m_edgeBar.IsLeftSide()?0:GetScreenWidth()-rcWin.Width();   // 展开到边条同侧 2026.10.22
            int iY=rcWin.top;
            if(iY<0) iY=0;
            int iSH=GetScreenHeight();
            if(iY>iSH-rcWin.Height()) iY=iSH-rcWin.Height();
            if(ExpandAtEdge(iX,iY,rcWin.Width(),rcWin.Height())){   // 置顶唤出（与状态机同路径，内含防闪/防振荡）2026.10.23
                m_edgeBar.HideBar();
                TrackMouseLeave();                  // 注册离窗检测，鼠标离开后自动收缩
            }
        }
    }
    return 0;
}

// StartupElevateDeclined 落盘（v1.0.139）：Low 完整性下受 No-Write-Up 策略限制，写
// Medium 标签的 Config.ini 可能被拒（此时下次启动仍会提示——本身即低权限的可感知提醒），
// 失败记日志取证（Low 下日志文件同被拒写，外部取证为准）
static void QtStartupElevateLockDeclined(CIniFile& a_iniCfg, BOOL a_bHaveCfg){
    if(!a_bHaveCfg) return;
    a_iniCfg.SetVarInt(_T("General"),_T("StartupElevateDeclined"),1);
    if(!a_iniCfg.Save()) QtEdgeBarLog(_T("STARTUP-ELEVATE declined persist failed (low IL no-write-up)"));
}

// 启动期低完整性检测与提权引导（v1.0.139）：OnInitDialog 末尾 post WM_APP+311 延迟到首帧后
// 处理。仅当自身完整性低于 MEDIUM（0x2000，如沙箱/受限容器以 Low 运行）才提示——Low 下
// 本程序及其启动的子进程（继承父进程完整性级别）都可能无法写入文件；用户确认后 runas
// 提权重启（同托盘链 v1.0.123 模式：释放单实例互斥供新实例接管、本实例退出）；用户拒绝/
// 提升失败（含 UAC 被拒 1223）均持久化 [General] StartupElevateDeclined=1 不再打扰，失败
// 另弹告知框说明后果。重置提示：删 Config.ini 该键后重启。
LRESULT CQuickToolDlg::OnStartupPrivilegeCheck(WPARAM a_wParam, LPARAM a_lParam){   // 参数 a_ 前缀（FR-6.13）2026.11.06
    UNREFERENCED_PARAMETER(a_wParam);
    UNREFERENCED_PARAMETER(a_lParam);
    // ① 自身完整性：0=探测失败按未知处理，MEDIUM+（含手动管理员启动的 HIGH）均正常不打扰
    DWORD dwIL=QtProcessIntegrityLevel(::GetCurrentProcessId());
    if(dwIL==0 || dwIL>=0x2000) return 0;             // SECURITY_MANDATORY_MEDIUM_RID
    // ② 曾拒绝过（Config.ini [General] StartupElevateDeclined）：静默跳过
    CIniFile iniCfg;
    BOOL bHaveCfg=iniCfg.Load(GetAppExePath()+_T("Config.ini"));
    if(bHaveCfg && iniCfg.GetInt(_T("General"),_T("StartupElevateDeclined"),0)!=0){
        QtEdgeBarLog(_T("STARTUP-ELEVATE declined persisted, skip (IL 0x%X)"),dwIL);
        return 0;
    }
    // ③ 询问是否提升权限重启（子进程继承完整性级别：宿主低权限会拖累其启动的程序）
    if(AfxMessageBox(QtLS(QT_TXT_MSG_LOWIL_ASK),MB_YESNO|MB_ICONQUESTION)!=IDYES){
        QtStartupElevateLockDeclined(iniCfg,bHaveCfg);
        QtEdgeBarLog(_T("STARTUP-ELEVATE declined by user (IL 0x%X)"),dwIL);
        return 0;
    }
    // ④ runas 提权重启：成功则释放单实例互斥并退出本实例（新实例为 HIGH 不再进本链）
    TCHAR szExe[MAX_PATH];
    DWORD dwLen=::GetModuleFileName(NULL,szExe,MAX_PATH);
    if(dwLen==0 || dwLen>=MAX_PATH) return 0;
    SHELLEXECUTEINFO sei;
    memset(&sei,0,sizeof(sei));
    sei.cbSize=sizeof(sei);
    sei.fMask=SEE_MASK_FLAG_NO_UI;
    sei.lpVerb=_T("runas");
    sei.lpFile=szExe;
    sei.nShow=SW_SHOWNORMAL;
    if(::ShellExecuteEx(&sei)){
        // 无论 UAC 后续结果如何都自锁 declined（同托盘链 v1.0.123 权衡）：UAC 通过则新
        // 实例接管；UAC 被拒则新实例未起，自锁防下次启动再次询问打扰
        QtStartupElevateLockDeclined(iniCfg,bHaveCfg);
        QtEdgeBarLog(_T("STARTUP-ELEVATE relaunched elevated (IL 0x%X)"),dwIL);
        if(g_hSingleInstanceMutex){
            ::CloseHandle(g_hSingleInstanceMutex);
            g_hSingleInstanceMutex=NULL;
        }
        ::PostQuitMessage(0);       // 本实例经 DoModal 泵收 WM_QUIT 走正常退出链（同托盘链）
        return 0;
    }
    // ⑤ 提升失败（用户拒 UAC=ERROR_CANCELLED/策略禁 UAC 等）：告知后果并自锁不再打扰
    QtEdgeBarLog(_T("STARTUP-ELEVATE fail gle=%u (IL 0x%X)"),::GetLastError(),dwIL);
    QtStartupElevateLockDeclined(iniCfg,bHaveCfg);
    AfxMessageBox(QtLS(QT_TXT_MSG_LOWIL_FAIL),MB_OK|MB_ICONWARNING);
    return 0;
}

// 搜索池后台重建完成（QT_WM_CATALOG_REBUILT，v1.0.193）：收线+安全时换池。
// 守卫与 Timer4 挂起条件同源：菜单模态/拖放/快速窗口可见期池下标与图标句柄正被视图
// 引用，不可换——不 apply 则 pending 保持，下一拍 Timer4 重新 BeginRebuildAsync（后台
// 线程重建本就零 UI 阻塞，重跑一次成本仅后台 CPU）；wParam=0 取消路径同收线不换池
// v1.0.200 首填分支：池从未建过（首开快速窗口触发的后台建池完成）时窗口正开着等数据
// ——旧池为空、视图必为空（DefaultView/Query 空池零条目），无在用句柄/下标，换池安全，
// 故 IsStartMenuOpen 不再拦首填；换池后立即 RefreshStartMenuData 现场重取视图填充，
// 否则列表要空到用户下次开窗；稳态（池已建、过期重建、窗开着）维持现状不 apply 不扰动
LRESULT CQuickToolDlg::OnCatalogRebuilt(WPARAM a_wParam, LPARAM a_lParam){   // 参数 a_ 前缀（FR-6.13）
    UNREFERENCED_PARAMETER(a_lParam);
    BOOL bFirstFill=!g_theCatalog.IsIndexReady();  // EndRebuildAsync 换池前置位 m_bIndexOk，先记
    BOOL bApply=(a_wParam!=0)
        && !QtThreadInMenuMode() && !QtDragInProgress()
        && (bFirstFill || !m_wndSysArea.IsStartMenuOpen());
    BOOL bOpen=m_wndSysArea.IsStartMenuOpen();
    QtEdgeBarLog(_T("SM-REBUILT wP=%u firstfill=%d apply=%d open=%d"),   // 取证（QTL_log.flag 门控）v1.0.200
        (unsigned)a_wParam,bFirstFill?1:0,bApply?1:0,bOpen?1:0);
    g_theCatalog.EndRebuildAsync(a_lParam,bApply);
    if(bApply && bFirstFill && bOpen)
        m_wndSysArea.RefreshStartMenuData();   // 打开中的快速窗口现场刷新（搜索词保留重过滤+整窗重绘）
    return 0;
}

// 注册主窗口 WM_MOUSELEAVE（唤出后鼠标离开即收缩）2026.10.21
// v1.0.69 风暴闸：本机伪回执可同步/连续送达（重武装→立即回执→再武装的泵速死循环，
// 实测收缩态 + 光标停在保持区内时 ~2.7 万行/秒 LEAVE 日志 + CPU 空转）——重新武装
// 统一收口到这里并限频 ≥QT_TME_REARM_MIN_MS；拦截期 200ms 轮询已全权收口保持/收缩，
// 漏掉一拍 TME_LEAVE 不影响行为。返回 FALSE=本次被闸拦下（未武装）
BOOL CQuickToolDlg::TrackMouseLeave(){
    DWORD dwNow=::GetTickCount();
    if(m_dwTmeRearmTick!=0 && dwNow-m_dwTmeRearmTick<QT_TME_REARM_MIN_MS) return FALSE;
    m_dwTmeRearmTick=dwNow;
    TRACKMOUSEEVENT tme={sizeof(tme),TME_LEAVE,m_hWnd,0};
    _TrackMouseEvent(&tme);
    return TRUE;
}

// 鼠标离开主窗口：贴边状态下收缩为边条（左/右缘均可）2026.10.21/10.22
// v1.0.66 收缩前光标实测 2026.10.28：WM_MOUSELEAVE 回执一律不直接信——伪回执（光标不在
// 窗内时 TME_LEAVE 立即回执，v1.0.57 实测 15/15）与陈旧回执（保持期后送达的历史回执）
// 都会在光标仍在窗内时收缩，即"鼠标还在主窗上窗口就消失"的直接成因；与 200ms 轮询
// 同一保持区判据（IsCursorInEdgeKeepZone），光标实测仍在区内→忽略回执并重新武装跟踪，
// 确实离开→统一收口收缩
void CQuickToolDlg::OnMouseLeave()
{
    if(!IsWindowVisible()) return;
    if(GetStickEdge()==0) return;                       // 仅贴边状态收缩（左/右缘）2026.10.22
    if(m_bCtxMenuOpen || m_wndSysArea.IsStartMenuOpen() || m_wndSysArea.IsTrayOverflowOpen()) return;   // 上下文菜单/开始菜单/折叠托盘溢出窗在场中：光标在弹出物上=预期离开，不收缩 2026.10.31/2026.11.02/2026.11.03
    BOOL bInZone=IsCursorInEdgeKeepZone();
    if(::GetTickCount()-m_dwEdgeWakeTick<(DWORD)m_iEdgeShrinkDelay){   // v1.0.155：保持期可配（缺省 500ms）
        // 唤出保持期不收缩（v1.0.57 语义）：伪回执/快速掠过由 200ms 判定收尾；
        // 光标确在保持区则重新武装（内部 ≥200ms 限频防风暴），保持期后的真实离开仍即时收缩
        if(bInZone) TrackMouseLeave();
        EdgeLog(_T("LEAVE hold-ignore inZone=%d"),bInZone?1:0);
        return;
    }
    if(bInZone){
        // 光标实测仍在区内：伪/陈旧回执，忽略。重新武装走 TrackMouseLeave 内部限频——
        // 本机伪回执可同步/连续送达，不限频即"重武装→立即伪回执"泵速死循环（v1.0.69）；
        // 拦截期内漏掉的跟踪由 200ms 轮询全权兜底（保持/收缩判定不依赖 TME_LEAVE）
        TrackMouseLeave();
        EdgeLog(_T("LEAVE stale-ignore (cursor in zone)"));
        return;
    }
    ShrinkAtEdge();
}

void CQuickToolDlg::OnMenuAddPath(){
    CBrowseForFolder dlg(this->GetSafeHwnd(),QtLS(QT_TXT_SELECT_DIR),_T(""));
    if(dlg.SelectFolder()){
        m_aViewPath.Add(dlg.GetSelectedFolder());
        SaveConfig();
        OnRefresh();
    }
}

void CQuickToolDlg::OnSize(UINT nType,int cx,int cy)
{
    LayoutIconPanel();
    CDialogEx::OnSize(nType,cx,cy);
    // 缩放防闪（v1.0.113）2026.11.05：旧实现此处 RedrawWindow(RDW_ALLCHILDREN|
    // RDW_UPDATENOW) 整窗含全部子控件同步强刷（旧尺寸残影的补丁），拖拽缩放
    // 每帧都全量重绘是闪烁主放大器；主窗已挂 WS_CLIPCHILDREN+WS_EX_COMPOSITED，
    // MoveWindow 失效即同帧合成上屏，不再需要人工强刷——删除（OnEraseBkgnd
    // 擦除时即画标题栏渐变的措施保留，作无合成场景兜底）
}

// ==================== 图标区实现 2026.10.20 ====================

// 分隔条窗口过程：拖动调节图标区宽度 2026.10.20
LRESULT CALLBACK CQuickToolDlg::IconSplitterProc(HWND a_hWnd,UINT a_uMsg,WPARAM a_wParam,LPARAM a_lParam){
    CQuickToolDlg* pOwner=(CQuickToolDlg*)::GetWindowLongPtr(a_hWnd,GWLP_USERDATA);
    if(a_uMsg==WM_LBUTTONDOWN){
        if(pOwner){
            pOwner->m_bSplitDrag=TRUE;
            CPoint pnt((short)LOWORD(a_lParam),(short)HIWORD(a_lParam));
            ::ClientToScreen(a_hWnd,&pnt);      // 按下点在分隔条客户区，转屏幕坐标作基准
            pOwner->m_pntSplitLast=pnt;
            ::SetCapture(a_hWnd);
        }
        return 0;
    }
    if(a_uMsg==WM_MOUSEMOVE){
        if(pOwner && pOwner->m_bSplitDrag && ::GetCapture()==a_hWnd){
            CRect rcDlg;
            pOwner->GetClientRect(&rcDlg);
            // 捕获期间鼠标消息坐标是相对分隔条客户区（3 像素宽），
            // 转屏幕坐标后取帧间位移即可，不依赖真实光标位置
            CPoint pntCurr((short)LOWORD(a_lParam),(short)HIWORD(a_lParam));
            ::ClientToScreen(a_hWnd,&pntCurr);
            // 帧间位移量，按图标区方向换算：图标在左向右拖加宽，图标在右向左拖加宽
            int iDelta=pntCurr.x-pOwner->m_pntSplitLast.x;
            pOwner->m_pntSplitLast=pntCurr;
            if(iDelta==0) return 0;
            int iNew=pOwner->m_bIconRight ? pOwner->m_iIconWidth-iDelta : pOwner->m_iIconWidth+iDelta;
            if(iNew<ICON_PANEL_MIN_WIDTH) iNew=ICON_PANEL_MIN_WIDTH;
            if(iNew>rcDlg.Width()/2) iNew=rcDlg.Width()/2;
            if(iNew!=pOwner->m_iIconWidth){
                pOwner->m_iIconWidth=iNew;
                pOwner->LayoutIconPanel();
            }
        }
        return 0;
    }
    if(a_uMsg==WM_LBUTTONUP){
        if(pOwner && pOwner->m_bSplitDrag){
            pOwner->m_bSplitDrag=FALSE;
            if(::GetCapture()==a_hWnd) ::ReleaseCapture();
            pOwner->SaveIconWidth();
        }
        return 0;
    }
    if(a_uMsg==WM_PAINT){
        // 分隔条自绘底色随主题（窗口类无背景刷，避免残留杂物/暗主题刺眼白条）2026.10.22
        PAINTSTRUCT ps;
        HDC hDC=::BeginPaint(a_hWnd,&ps);
        RECT rc;
        ::GetClientRect(a_hWnd,&rc);
        HBRUSH hBr=::CreateSolidBrush(QtColors().crSplit);
        if(hBr){
            ::FillRect(hDC,&rc,hBr);
            ::DeleteObject(hBr);
        }
        ::EndPaint(a_hWnd,&ps);
        return 0;
    }
    if(a_uMsg==WM_SETCURSOR){
        ::SetCursor(LoadCursor(NULL,IDC_SIZEWE));
        return TRUE;
    }
    return ::DefWindowProc(a_hWnd,a_uMsg,a_wParam,a_lParam);
}

// 分组条窗口过程 2026.10.26：绘制分组名（超宽 DT_END_ELLIPSIS 截断）+抓手点；
// 左键按住上下拖动改本组高度（捕获式，消息即达不依赖真实光标）；右键弹分组管理菜单；
// 双击重命名。GWLP_USERDATA=主对话框，GWL_ID=组序。
LRESULT CALLBACK CQuickToolDlg::GroupBarProc(HWND a_hWnd,UINT a_uMsg,WPARAM a_wParam,LPARAM a_lParam){
    CQuickToolDlg* pOwner=(CQuickToolDlg*)::GetWindowLongPtr(a_hWnd,GWLP_USERDATA);
    int iIdx=(int)::GetWindowLongPtr(a_hWnd,GWL_ID);
    switch(a_uMsg){
    case WM_PAINT:{
        PAINTSTRUCT ps;
        HDC hDC=::BeginPaint(a_hWnd,&ps);
        RECT rc;
        ::GetClientRect(a_hWnd,&rc);
        // 底色随主题 + 底缘分隔线
        HBRUSH hBr=::CreateSolidBrush(QtColors().crSplit);
        if(hBr){
            ::FillRect(hDC,&rc,hBr);
            ::DeleteObject(hBr);
        }
        HPEN hPen=::CreatePen(PS_SOLID,1,QtColors().crScrollBar);
        if(hPen){
            HPEN hOld=(HPEN)::SelectObject(hDC,hPen);
            ::MoveToEx(hDC,rc.left,rc.bottom-1,NULL);
            ::LineTo(hDC,rc.right,rc.bottom-1);
            ::SelectObject(hDC,hOld);
            ::DeleteObject(hPen);
        }
        // 分组名：11pt，超出条宽自动截断为省略号（用户要求）2026.10.26
        if(pOwner && pOwner->m_ftGroupBar.GetSafeHandle()){
            QT_ICON_GROUP* pGroup=pOwner->GetIconGroup(iIdx);
            CString sBarName=pGroup?pGroup->sName:CString(_T(""));
            HFONT hOld=(HFONT)::SelectObject(hDC,pOwner->m_ftGroupBar.GetSafeHandle());
            ::SetBkMode(hDC,TRANSPARENT);
            ::SetTextColor(hDC,QtColors().crAboutTitle);
            RECT rcTxt=rc;
            rcTxt.left+=6;
            rcTxt.right-=16;                        // 右侧留抓手区
            ::DrawText(hDC,sBarName,-1,&rcTxt,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
            ::SelectObject(hDC,hOld);
            // 抓手点：2 列 3 行 2x2 小点（提示可上下拖动改高度）；
            // 首组条在面板最顶、上方无组不可拖，不画抓手（v1.0.72）2026.10.29
            if(iIdx>0){
                HBRUSH hDot=::CreateSolidBrush(QtColors().crAboutTitle);
                if(hDot){
                    for(int r=0;r<3;r++){
                        for(int c=0;c<2;c++){
                            RECT rcDot={rc.right-11+c*4,rc.top+4+r*4,rc.right-11+c*4+2,rc.top+4+r*4+2};
                            ::FillRect(hDC,&rcDot,hDot);
                        }
                    }
                    ::DeleteObject(hDot);
                }
            }
        }
        ::EndPaint(a_hWnd,&ps);
        return 0;
    }
    case WM_SETCURSOR:
        // 首组条不可拖：保持默认箭头（v1.0.72）2026.10.29
        if(iIdx>0){
            ::SetCursor(LoadCursor(NULL,IDC_SIZENS));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:{
        if(!pOwner||iIdx<=0) return 0;             // 首组条在面板顶：上方无组，不启动拖动 2026.10.29
        QT_ICON_GROUP* pGroup=pOwner->GetIconGroup(iIdx-1);
        if(!pGroup||pOwner->GetIconGroupEffHeight(iIdx-1)<=0) return 0;   // 上方组整组隐藏/未布局：不启动拖动（防 iEff=0 起拖异常跳变）2026.11.03
        // 记录拖动起点与上方组当前有效高度（条 N=组 N-1 底边，拖它改组 N-1 高度）2026.10.29
        CPoint pnt((short)LOWORD(a_lParam),(short)HIWORD(a_lParam));
        ::ClientToScreen(a_hWnd,&pnt);
        pOwner->m_iGroupDragIdx=iIdx;
        pOwner->m_pntGroupDragStart=pnt;
        pOwner->m_iGroupDragH0=pOwner->GetIconGroupEffHeight(iIdx-1);
        ::SetCapture(a_hWnd);
        return 0;
    }
    case WM_MOUSEMOVE:{
        if(!pOwner||pOwner->m_iGroupDragIdx!=iIdx||::GetCapture()!=a_hWnd) return 0;
        CPoint pnt((short)LOWORD(a_lParam),(short)HIWORD(a_lParam));
        ::ClientToScreen(a_hWnd,&pnt);
        int iH=pOwner->m_iGroupDragH0+(pnt.y-pOwner->m_pntGroupDragStart.y);
        pOwner->ResizeIconGroup(iIdx-1,iH);        // 改的是上方组高度 2026.10.29
        ::SetCursor(LoadCursor(NULL,IDC_SIZENS));
        return 0;
    }
    case WM_LBUTTONUP:{
        if(pOwner&&pOwner->m_iGroupDragIdx==iIdx&&::GetCapture()==a_hWnd){
            ::ReleaseCapture();
            pOwner->m_iGroupDragIdx=-1;
            pOwner->SaveIconGroups();               // 高度落定即持久化
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        if(pOwner&&pOwner->m_iGroupDragIdx==iIdx) pOwner->m_iGroupDragIdx=-1;
        return 0;
    case WM_RBUTTONUP:{
        if(pOwner){
            CPoint pnt((short)LOWORD(a_lParam),(short)HIWORD(a_lParam));
            ::ClientToScreen(a_hWnd,&pnt);
            pOwner->PostMessage(WM_QT_GROUPBAR_NOTIFY,MAKEWPARAM(iIdx,QT_GB_ACT_MENU),MAKELPARAM(pnt.x,pnt.y));
        }
        return 0;
    }
    case WM_LBUTTONDBLCLK:{
        if(pOwner){
            CPoint pnt((short)LOWORD(a_lParam),(short)HIWORD(a_lParam));
            ::ClientToScreen(a_hWnd,&pnt);
            pOwner->PostMessage(WM_QT_GROUPBAR_NOTIFY,MAKEWPARAM(iIdx,QT_GB_ACT_RENAME),MAKELPARAM(pnt.x,pnt.y));
        }
        return 0;
    }
    }
    return ::DefWindowProc(a_hWnd,a_uMsg,a_wParam,a_lParam);
}

// ==================== 任务栏式窗口列表（树下方）2026.10.27 ====================

CMyWndListCtrl::CMyWndListCtrl() {
    m_pOwner = NULL;
    m_bImgCreated = FALSE;
    m_hLastFore = NULL;
    m_iForeIdx = -1;
    m_bOrderDirty = FALSE;                              // 稳定序落盘标记 2026.10.28
    m_bManualOrder = FALSE;                             // 手动序固化标志（LoadOrder 回读 [WndList]Manual）2026.12.01
    m_bDragging = FALSE;                                // 行内拖拽 2026.10.28
    m_iDragItem = -1;
    m_iDropIndex = -1;
    m_bDragMoved = FALSE;
    m_iHoverRow = -1;
    m_hwndTipRow = NULL;
    m_iTipRow = -1;
    m_bTipTracked = FALSE;
    m_pntTipAnchor = CPoint(-1, -1);                                   // 组行悬停 2026.10.30
    m_bInstMenuOpen = FALSE;                            // 实例菜单模态 2026.10.30
    m_bThumbDrag = FALSE;                               // FR-4 拇指拖动 2026.10.30
    m_bSbDrag = FALSE;                                  // 拇指自绘拖动 2026.10.31
    m_iSbGrabOff = 0;                                   // 自绘拖动抓取偏移 2026.10.31
    m_dwPidNameTick = 0;                                // 进程映像名快照基准 2026.10.31
    m_bRefreshPending = FALSE;                          // 拖动期挂起刷新 2026.10.30
    m_dwThumbTick = 0;
    m_bDragOut = FALSE;                                 // FR-1 拖出列表 2026.10.30
    m_dwRecentTick = 0;                                 // Recent 缓存时刻 2026.10.30
    m_hJumpRep = NULL;                                  // Jump List 懒填充上下文 2026.11.26
    m_dwJumpTick = 0;                                   // Jump List 缓存时刻 2026.11.26
    m_hJumpMenu = NULL;                                 // 「最近打开」子菜单 HMENU（懒填充判据，菜单一轮一清）2026.11.28
}

void CMyWndListCtrl::SetOwner(CQuickToolDlg* a_pOwner) {
    m_pOwner = a_pOwner;
}

BEGIN_MESSAGE_MAP(CMyWndListCtrl, CListCtrl)
    // NM_CLICK 映射已移除（v1.0.70）：激活链改由 OnLButtonUp 驱动，双路径会
    // 一次单击先激活再误判“已激活→最小化” 2026.10.29
    ON_WM_LBUTTONDOWN()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_LBUTTONUP()
    ON_WM_CAPTURECHANGED()
    ON_WM_VSCROLL()                                     // FR-4 拇指拖动（内建滚动条消息直达列表自身）2026.10.30
    ON_WM_NCLBUTTONDOWN()                               // 滚动条拇指按下接管自绘拖动 2026.10.31
    ON_WM_TIMER()                                       // 组行悬停→实例菜单 2026.10.30
    ON_WM_MOUSEACTIVATE()
    ON_WM_ERASEBKGND()
    ON_WM_INITMENUPOPUP()                                 // 「打开」子菜单将展开时懒填充（v1.0.152）2026.11.26
    ON_NOTIFY_REFLECT(NM_CUSTOMDRAW, &CMyWndListCtrl::OnNMCustomdraw)
    ON_NOTIFY_REFLECT(NM_RCLICK, &CMyWndListCtrl::OnNMRclick)  // FR-2 右键菜单 2026.10.30
END_MESSAGE_MAP()

// 建字体/图像列表/单列（Create 成功后调用一次）2026.10.27
void CMyWndListCtrl::Init() {
    if (!GetSafeHwnd()) return;
    // 11pt 列表字体（界面新代码缺省字体）
    NONCLIENTMETRICS ncm = {0};
    ncm.cbSize = sizeof(ncm);
    SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    LOGFONT lf = ncm.lfMessageFont;
    CClientDC dc(this);
    lf.lfHeight = -MulDiv(11, dc.GetDeviceCaps(LOGPIXELSY), 72);
    m_ftList.CreateFontIndirect(&lf);
    SetFont(&m_ftList);
    m_bImgCreated = m_ilWnd.Create(16, 16, ILC_COLOR32, 32, 16) ? TRUE : FALSE;
    m_ilWnd.SetBkColor(QtColors().crCtrlBk);            // 图像列表底随主题（mask 透明区填充色）2026.11.10
    SendMessage(LVM_SETBKCOLOR, 0, (LPARAM)QtColors().crCtrlBk);   // 视图背景随主题 2026.11.10
    SetExtendedStyle(LVS_EX_DOUBLEBUFFER);             // 双缓冲：滚动改整帧内存合成后位块拷贝，消滚轮/拖滚动条逐帧擦底重绘闪烁（同 SchedMgrDlg 列表做法）2026.12.11
    SetImageList(&m_ilWnd, LVSIL_SMALL);
    InsertColumn(0, _T(""), LVCFMT_LEFT, 100);
    AdjustColumnWidth();
    LoadOrder();                                        // 稳定序基准（[WndList] 持久化顺序键）2026.10.28
}

// 单列宽=客户区宽（布局/尺寸变化时调用）2026.10.27
void CMyWndListCtrl::AdjustColumnWidth() {
    if (!GetSafeHwnd()) return;
    CRect rc;
    GetClientRect(&rc);
    if (rc.Width() > 0) SetColumnWidth(0, rc.Width());
}

// 取窗口小图标：WM_GETICON(ICON_SMALL2/SMALL/BIG)→GCLP_HICONSM→WM_QUERYDRAGICON 兜底
// 2026.10.27。返回句柄归目标窗口/系统所有，调用方不得 DestroyIcon（图像列表 Add 复制
// 内容；QUERYDRAGICON 兜底句柄同样入表复用，一次性开销可忽略）
HICON CMyWndListCtrl::GetWndSmallIcon(HWND a_hWnd) {
    ULONG_PTR uRes = 0;
    static const int aType[] = {2, 0, 1};           // ICON_SMALL2 / ICON_SMALL / ICON_BIG
    for (int i = 0; i < 3; i++) {
        if (::SendMessageTimeout(a_hWnd, WM_GETICON, aType[i], 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 120, &uRes) && uRes)
            return (HICON)uRes;
    }
    uRes = (ULONG_PTR)::GetClassLongPtr(a_hWnd, GCLP_HICONSM);
    if (uRes) return (HICON)uRes;
    if (::SendMessageTimeout(a_hWnd, WM_QUERYDRAGICON, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 120, &uRes) && uRes)
        return (HICON)uRes;
    return (HICON)::LoadImage(NULL, IDI_APPLICATION, IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
}

// EnumWindows 回调：按任务栏规则过滤可见顶层窗口（上下文=QT_WNDENUM）2026.10.27
struct QT_WNDENUM {
    CPtrArray    aWnds;                             // 窗口句柄（z 序，任务栏同序）
    CStringArray aTitles;                           // 对应窗口标题
};

// 任务栏同规则可列窗判定（窗口列表枚举与闪烁任务收录共用一源）2026.11.24：可见顶层
// 非本进程、非工具窗、有属主且非 APPWINDOW 不算、桌面/托盘类不算、无标题不算、DWM
// 投隐（UWP 挂起幽灵窗）不算
static BOOL QtIsTaskbarListableWnd(HWND a_hWnd) {
    if (!::IsWindowVisible(a_hWnd)) return FALSE;
    DWORD dwPid = 0;
    ::GetWindowThreadProcessId(a_hWnd, &dwPid);
    if (dwPid == ::GetCurrentProcessId()) return FALSE;         // 本进程窗口不进列表
    LONG_PTR lEx = ::GetWindowLongPtr(a_hWnd, GWL_EXSTYLE);
    if (lEx & WS_EX_TOOLWINDOW) return FALSE;                    // 工具窗不进任务栏
    HWND hOwner = ::GetWindow(a_hWnd, GW_OWNER);
    if (hOwner && !(lEx & WS_EX_APPWINDOW)) return FALSE;        // 有属主且非 APPWINDOW：不进任务栏
    TCHAR szCls[64] = {0};
    ::GetClassName(a_hWnd, szCls, 64);
    if (!_tcsicmp(szCls, _T("Progman")) || !_tcsicmp(szCls, _T("WorkerW")) || !_tcsicmp(szCls, _T("Shell_TrayWnd")))
        return FALSE;                                            // 桌面/托盘不进任务栏
    if (::GetWindowTextLength(a_hWnd) <= 0) return FALSE;        // 无标题不进任务栏
    typedef HRESULT (WINAPI *PFN_DwmGetWindowAttribute)(HWND, DWORD, void*, DWORD);
    static PFN_DwmGetWindowAttribute s_pfnDwm = NULL;
    static BOOL s_bTried = FALSE;
    if (!s_bTried) {
        s_bTried = TRUE;
        HMODULE hDwm = ::GetModuleHandle(_T("dwmapi.dll"));
        if (!hDwm) hDwm = ::LoadLibrary(_T("dwmapi.dll"));      // 进程常驻不卸载（每次枚举取句柄开销大）
        if (hDwm) s_pfnDwm = (PFN_DwmGetWindowAttribute)::GetProcAddress(hDwm, "DwmGetWindowAttribute");
    }
    if (s_pfnDwm) {
        DWORD dwCloaked = 0;
        if (SUCCEEDED(s_pfnDwm(a_hWnd, QT_DWMWA_CLOAKED, &dwCloaked, sizeof(dwCloaked))) && dwCloaked)
            return FALSE;
    }
    return TRUE;
}

static BOOL CALLBACK WndListEnumProc(HWND a_hWnd, LPARAM a_lParam) {
    QT_WNDENUM* pCtx = (QT_WNDENUM*)a_lParam;
    if (!pCtx) return TRUE;
    if (!QtIsTaskbarListableWnd(a_hWnd)) return TRUE;           // 过滤规则单源化 2026.11.24
    TCHAR szTitle[256] = {0};
    ::GetWindowText(a_hWnd, szTitle, 256);
    pCtx->aWnds.Add((LPVOID)a_hWnd);
    pCtx->aTitles.Add(szTitle);
    return TRUE;
}

// 重新枚举窗口并同步前台选中态 2026.10.27：条目=图标+标题，lParam 存 hwnd；
// 当前前台窗口对应条目置选中态。
// v1.0.61 重构为快照比对同步：窗口集与前台都没变时零 LVM 流量直接返回——每秒
// DeleteAllItems+全量 InsertItem+SetItemState 在本机 WM_NOTIFY 管控环境下产生持续
// 通知流量，悬停图标状态下约 1 秒即触发 COMCTL32 读已释放堆崩溃（0xC0000005，
// 2026.10.28 三例转储同签名同故障字段偏移）；窗口集变化（开/关/最小化窗口）仍是
// 1 秒内可见的全量重建，任务栏语义不变
// v1.0.68 稳定序（缺陷③）：EnumWindows 按 z 序返回，激活任一窗口其行即跳位——
// 改按 m_aOrder（hwnd 首见位次记忆：关闭压缩、持久化 [WndList]；新窗原追加尾，
// v1.0.171 起改双键插入、手动序固化后仍追加尾）重排，前台变化只移自绘选择带不动行序
// v1.0.78 折叠显示层（FR-3）2026.10.30：快照比对基准恒窗口粒度（m_aWndsPrev，§0.1
// 口径——折叠后显示行 lParam≠窗口序列，照抄旧显示行比对会每拍误判「不一致」重建闪烁）；
// 显示行（含组行）永远由 ApplyCollapseState 从窗口粒度数据派生，两分支都做显示层校准+
// 前台校准（§0.2/§0.3：组内前台切换只移高亮带不重建、高亮经组员映射指组行）
void CMyWndListCtrl::Refresh() {
    if (!GetSafeHwnd()) return;
    if (!m_bImgCreated) return;
    // FR-4：拇指拖动/行拖拽进行中挂起重建式刷新（DeleteAllItems+滚动恢复与拇指随动
    // 互相打架=回弹根因），松手立即补一次；拖动态陈旧自清（5s 无新 THUMBTRACK=
    // ENDSCROLL 丢失）防标志永真冻结刷新 2026.10.30
    if (m_bThumbDrag && ::GetTickCount() - m_dwThumbTick > 5000) m_bThumbDrag = FALSE;
    if (m_bThumbDrag || m_bDragging) {
        m_bRefreshPending = TRUE;
        return;
    }
    QT_WNDENUM ctx;
    ::EnumWindows(WndListEnumProc, (LPARAM)&ctx);
    // 先清已销毁窗口的图标/exe 缓存与顺序记忆（不可边遍历边删，先收集再删）
    CArray<HWND, HWND> aDead;
    POSITION pos = m_mapImg.GetStartPosition();
    while (pos) {
        HWND hKey = NULL;
        int iVal = 0;
        m_mapImg.GetNextAssoc(pos, hKey, iVal);
        if (!::IsWindow(hKey)) aDead.Add(hKey);
    }
    for (int i = 0; i < (int)aDead.GetSize(); i++) m_mapImg.RemoveKey(aDead[i]);
    {
        CArray<HWND, HWND> aDeadExe;
        POSITION posExe = m_mapExe.GetStartPosition();
        while (posExe) {
            HWND hKey = NULL;
            CString sVal;
            m_mapExe.GetNextAssoc(posExe, hKey, sVal);
            if (!::IsWindow(hKey)) aDeadExe.Add(hKey);
        }
        for (int i = 0; i < (int)aDeadExe.GetSize(); i++) m_mapExe.RemoveKey(aDeadExe[i]);
    }
    for (int i = (int)m_aOrder.GetSize() - 1; i >= 0; i--) {
        if (!::IsWindow(m_aOrder[i])) {
            m_aOrder.RemoveAt(i);
            m_bOrderDirty = TRUE;                       // 关闭压缩落盘一次 2026.10.28
        }
    }
    for (int i = 0; i < (int)ctx.aWnds.GetSize(); i++) {
        BOOL bKnown = FALSE;
        for (int j = 0; j < (int)m_aOrder.GetSize(); j++) {
            if (m_aOrder[j] == ctx.aWnds[i]) { bKnown = TRUE; break; }
        }
        if (!bKnown) {
            // v1.0.171 双键插入规则：手动序未固化→按（进程名→窗口名）两次排序找对应位置插入；
            // 用户拖拽调整过（m_bManualOrder）→保持追加尾，既有顺序不再被自动修改。
            // 两种模式下已列窗口都不重排——只有新窗插入才位移（插入点之后整体后移一位）。
            if (m_bManualOrder) m_aOrder.Add((HWND)ctx.aWnds[i]);
            else m_aOrder.InsertAt(SortedInsertIndex((HWND)ctx.aWnds[i]), (HWND)ctx.aWnds[i]);
            m_bOrderDirty = TRUE;
        }
    }
    if (m_bOrderDirty) SaveOrder();
    // 按稳定序重排枚举结果（m_aOrder 外的兜底排尾）
    CArray<HWND,HWND>   aWnds;                          // 稳定序后的 hwnd
    CStringArray        aTitles;                        // 平行标题
    for (int i = 0; i < (int)m_aOrder.GetSize(); i++) {
        for (int j = 0; j < (int)ctx.aWnds.GetSize(); j++) {
            if (ctx.aWnds[j] == m_aOrder[i]) {
                aWnds.Add(m_aOrder[i]);
                aTitles.Add(ctx.aTitles[j]);
                break;
            }
        }
    }
    // 快照比对（§0.1 恒窗口粒度）：窗口序列与上次一致 → 显示层校准+前台校准后返回
    BOOL bSame = ((int)m_aWndsPrev.GetSize() == (int)aWnds.GetSize());
    if (bSame) {
        for (int i = 0; i < (int)aWnds.GetSize(); i++) {
            if (m_aWndsPrev[i] != (HWND)aWnds[i]) { bSame = FALSE; break; }
        }
    }
    HWND hFore = ::GetForegroundWindow();
    if (bSame) {
        // §0.2 一致分支也走显示层校准：折叠开关切换经右键→Refresh 落此径（派生行序
        // 一致时零 LVM 流量，AC-10 组内切前台不重建不闪烁）
        ApplyCollapseState();
        UpdateForeHighlight(hFore);
        return;
    }
    // 窗口集有变：更新窗口粒度快照与平行标题 → 图标装载 → 整体重建显示行（派生）
    m_aWndsPrev.Copy(aWnds);
    m_aTitlesPrev.RemoveAll();
    for (int i = 0; i < (int)aTitles.GetSize(); i++) m_aTitlesPrev.Add(aTitles[i]);
    for (int i = 0; i < (int)m_aWndsPrev.GetSize(); i++) {  // 图标装载（窗口粒度，缓存复用）
        HWND hWnd = m_aWndsPrev[i];
        int iVal = 0;
        if (!m_mapImg.Lookup(hWnd, iVal)) {
            HICON hIco = GetWndSmallIcon(hWnd);
            int iAdded = hIco ? m_ilWnd.Add(hIco) : -1;
            iVal = (iAdded >= 0) ? iAdded : 0;
            m_mapImg[hWnd] = iVal;
        }
    }
    m_iForeIdx = -1;                                    // 重建后由前台校准重定位
    ApplyCollapseState();                               // 重建显示行（内含滚动恢复）
    UpdateForeHighlight(hFore);
}

// Shell 钩子事件行级刷新（v1.0.77）2026.10.30：HSHELL_REDRAW 语义="标题或图标变了"（任务栏
// 收到同款消息才重画按钮），HSHELL_FLASH（=REDRAW|HIGHBIT）为闪烁态变化——两码归一按
// "图标+标题就地刷新"处理，不依赖 lParam 极性（单行一次 GetWindowText+WM_GETICON 开销可
// 忽略，顺带修复窗口集不变时标题也永不更新的滞留）。只刷已列窗口：m_mapImg 未命中说明尚未
// 收录（新窗口仍由 1s 快照同步首见收录，首见即取当前图标）；不动行结构/不重建列表，图像
// 索引原地 Replace（复制内容，句柄归目标窗口所有不 DestroyIcon，同 GetWndSmallIcon 约定）
void CMyWndListCtrl::HandleShellEvent(UINT a_uCode, HWND a_hWnd) {
    if (!GetSafeHwnd() || !m_bImgCreated) return;
    if ((a_uCode & ~((UINT)HSHELL_HIGHBIT)) != HSHELL_REDRAW) return;   // 闪烁高位归一到 REDRAW 语义（别的事件码不碰）
    if (!::IsWindow(a_hWnd)) return;
    int iImg = 0;
    if (!m_mapImg.Lookup(a_hWnd, iImg)) return;          // 未收录窗口交给快照同步
    int iRow = -1;                                       // 找对应行（lParam 存 hwnd）
    int iCount = GetItemCount();
    for (int i = 0; i < iCount; i++) {
        if ((HWND)GetItemData(i) == a_hWnd) { iRow = i; break; }
    }
    if (iRow < 0) return;                                // 缓存在而行不在（即将被快照重建/已收起）不动
    if (iRow < (int)m_aRow.GetSize() && m_aRow[iRow].bGroup)
        return;                                          // 组行文本/图标由显示层派生维护，钩子就地刷新只服务单窗行 2026.10.30
    HICON hIco = GetWndSmallIcon(a_hWnd);                // 重取当前图标 → 缓存索引原地换图
    if (hIco) m_ilWnd.Replace(iImg, hIco);
    TCHAR szTitle[256] = {0};                            // 标题同步（HSHELL_REDRAW 也覆盖改名）
    ::GetWindowText(a_hWnd, szTitle, 256);
    SetItemText(iRow, 0, szTitle);
}

// 闪烁任务行高亮同步（主对话框 SyncFlashUI 每拍喂）2026.11.24：hwnd 集零变化零流量
// （不破 Refresh 头注的零 LVM 流量基准）；变化仅置缓存+重绘，选中态/前台带不动
void CMyWndListCtrl::SetFlashHwnds(HWND* a_pHwnds,int a_iCount){
    if(a_iCount<0) a_iCount=0;
    BOOL bSame=(a_iCount==m_aFlashHwnds.GetSize());
    if(bSame){
        for(int i=0;i<a_iCount && bSame;i++) if((HWND)m_aFlashHwnds[i]!=a_pHwnds[i]) bSame=FALSE;
    }
    if(bSame) return;
    m_aFlashHwnds.RemoveAll();
    for(int i=0;i<a_iCount;i++) m_aFlashHwnds.Add(a_pHwnds[i]);
    if(GetSafeHwnd()) Invalidate(FALSE);
}

// 行是否闪烁任务行（代表 hwnd∈闪烁集；组行 hRep 命中则整组行高亮，同任务栏组按钮语义）2026.11.24
BOOL CMyWndListCtrl::IsFlashRow(int a_iRow) const {
    if(a_iRow<0 || a_iRow>=(int)m_aRow.GetSize()) return FALSE;
    HWND hRep=m_aRow[a_iRow].hRep;
    for(int i=0;i<(int)m_aFlashHwnds.GetSize();i++){
        if((HWND)m_aFlashHwnds[i]==hRep) return TRUE;
    }
    return FALSE;
}

// ==================== FR-4 滚动条拖动修复 2026.10.30 ====================
// SB_THUMBTRACK 置拖动态（主帧 Refresh 据此挂起重建式刷新=消回弹/跳动），
// THUMBPOSITION/ENDSCROLL 清拖动态并补一次挂起的刷新。
// 路由结论（本机验证口径）：列表内建滚动条的 WM_VSCROLL 直接发给列表自身（非反射/
// 非父窗转发），子类消息映射即可捕获；MFC 命中映射后不再走 DefWindowProc 且
// CListCtrl::OnVScroll 基类为空实现——必须显式 DefWindowProc 交回原生 wndproc 驱动
// 拇指随动，否则消息被吃掉、拖动失效（本任务最可能的实现坑，计划 §0.4）
void CMyWndListCtrl::OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar) {
    BOOL bEnd = (nSBCode == SB_THUMBPOSITION || nSBCode == SB_ENDSCROLL);
    if (nSBCode == SB_THUMBTRACK) {
        m_bThumbDrag = TRUE;
        m_dwThumbTick = ::GetTickCount();
    } else if (bEnd) {
        m_bThumbDrag = FALSE;
    }
    DefWindowProc(WM_VSCROLL, MAKEWPARAM(nSBCode, nPos),
        (LPARAM)(pScrollBar ? pScrollBar->GetSafeHwnd() : NULL));   // 还原 lParam=滚动条句柄
    if (bEnd && !m_bThumbDrag && m_bRefreshPending) {
        m_bRefreshPending = FALSE;
        Refresh();                                       // 松手立即补一次（拖动期延迟≤拖动时长）
    }
}

// ==================== 滚动条拇指自绘拖动 2026.10.31 ====================
// 原生拇指随动=USER32 内核侧 SB 跟踪循环（在 WM_NCLBUTTONDOWN 的 DefWindowProc 内同步等待
// 硬件输入驱动），本机环境下实测不可依赖且消息级测试不可达（注入的 WM_MOUSEMOVE 不进内核
// 循环）；箭头/轨道分页不受影响。改为按下落在拇指矩形内即接管：自捕获+自映射 y→目标行
// →LVM_SCROLL 相对滚动，行为可控可测。拇指几何与滚动信息自算（GetScrollInfo nPos 单位=行，
// 探针实测 LINEDOWN 后 nPos==GetTopIndex）

// 竖滚动条拇指矩形（客户坐标系；滚动条位于客户区右侧非客户带，x∈[客户宽,客户宽+SM_CXVSCROLL)）
BOOL CMyWndListCtrl::SbThumbRect(CRect& a_rcThumb) const {
    SCROLLINFO si = {0};
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    if (!::GetScrollInfo(GetSafeHwnd(), SB_VERT, &si)) return FALSE;
    if ((int)si.nPage <= 0 || si.nMax <= si.nMin || (int)si.nPage >= si.nMax - si.nMin + 1) return FALSE;   // 无滚动量
    CRect rcCli;
    ::GetClientRect(GetSafeHwnd(), &rcCli);
    int iSw = ::GetSystemMetrics(SM_CXVSCROLL);
    int iArrow = ::GetSystemMetrics(SM_CYVSCROLL);
    int iTrackTop = rcCli.top + iArrow;                  // 轨道=上/下箭头之间（客户高近似全轨，边框≤2px 自洽）
    int iTrackH = rcCli.Height() - 2 * iArrow;
    int iRange = si.nMax - si.nMin - (int)si.nPage + 1;  // 可滚动行数
    int iThumbH = iTrackH * (int)si.nPage / (si.nMax - si.nMin + 1);
    if (iThumbH < 8) iThumbH = 8;                        // 最小可抓高度
    if (iThumbH > iTrackH) iThumbH = iTrackH;
    if (iTrackH - iThumbH <= 0 || iRange <= 0) return FALSE;
    int iThumbTop = iTrackTop + (si.nPos - si.nMin) * (iTrackH - iThumbH) / iRange;
    a_rcThumb.SetRect(rcCli.right, iThumbTop, rcCli.right + iSw, iThumbTop + iThumbH);
    return TRUE;
}

// 拇指按下接管（HTVSCROLL 且点在拇指矩形内）；箭头/轨道点击走默认（内核分页循环不受影响）
void CMyWndListCtrl::OnNcLButtonDown(UINT nHitTest, CPoint point) {
    if (nHitTest == HTVSCROLL) {
        CPoint pntCli = point;                           // NC 消息 point=屏幕坐标
        ScreenToClient(&pntCli);
        CRect rcThumb;
        if (SbThumbRect(rcThumb) && rcThumb.PtInRect(pntCli)) {
            m_bSbDrag = TRUE;
            m_iSbGrabOff = pntCli.y - (rcThumb.top + rcThumb.bottom) / 2;   // 保持抓取点相对拇指的偏移
            m_bThumbDrag = TRUE;                         // 复用 FR-4 守卫：拖动期挂起重建式刷新防回弹
            m_dwThumbTick = ::GetTickCount();
            SetCapture();
            return;                                      // 不转发基类：接管即绕开内核跟踪循环
        }
    }
    Default();                                           // 其余 NC 按下（标题/边缘/箭头/轨道）走默认
}

// 拖动映射：客户 y→目标拇指中心→目标行→LVM_SCROLL 相对补滚（行距取首可见行实测高）
void CMyWndListCtrl::SbDragTrack(CPoint a_pnt) {
    SCROLLINFO si = {0};
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    if (!::GetScrollInfo(GetSafeHwnd(), SB_VERT, &si)) { EndSbDrag(); return; }
    CRect rcThumb;
    if (!SbThumbRect(rcThumb)) { EndSbDrag(); return; }  // 拖动中列表收缩至无滚动量：即止
    CRect rcCli;
    ::GetClientRect(GetSafeHwnd(), &rcCli);
    int iArrow = ::GetSystemMetrics(SM_CYVSCROLL);
    int iTrackTop = rcCli.top + iArrow;
    int iTrackH = rcCli.Height() - 2 * iArrow;
    int iThumbH = rcThumb.Height();
    int iRange = si.nMax - si.nMin - (int)si.nPage + 1;
    if (iRange <= 0 || iTrackH - iThumbH <= 0) { EndSbDrag(); return; }
    int iCy = a_pnt.y - m_iSbGrabOff;                    // 目标拇指中心 y
    int iTarget = si.nMin + (iCy - iThumbH / 2 - iTrackTop) * iRange / (iTrackH - iThumbH);
    if (iTarget < si.nMin) iTarget = si.nMin;
    if (iTarget > si.nMax - (int)si.nPage + 1) iTarget = si.nMax - (int)si.nPage + 1;
    int iCur = GetTopIndex();
    if (iTarget == iCur) return;
    CRect rcRow;
    int iRowH = GetItemRect(iCur, rcRow, LVIR_BOUNDS) ? rcRow.Height() : 0;
    if (iRowH <= 0) {                                    // 兜底：客户高/每页行数
        int iPerPage = GetCountPerPage();
        iRowH = iPerPage > 0 ? rcCli.Height() / iPerPage : 0;
    }
    if (iRowH > 0) {
        Scroll(CSize(0, (iTarget - iCur) * iRowH));
        m_dwThumbTick = ::GetTickCount();                // 拖动活跃（5s 自清基准刷新）
    }
}

// 自绘拖动收尾（抬起/捕获被夺/几何失效统一入口，幂等）：清态+放捕获+补挂起刷新
void CMyWndListCtrl::EndSbDrag() {
    if (!m_bSbDrag) return;
    m_bSbDrag = FALSE;
    m_bThumbDrag = FALSE;
    if (GetCapture() == this) ReleaseCapture();
    if (m_bRefreshPending) {
        m_bRefreshPending = FALSE;
        Refresh();                                       // 拖动期挂起的重建此刻补（同 FR-4 松手语义）
    }
}

// ==================== FR-3 折叠显示层 + FR-1/2 共享基础 2026.10.30 ====================

// pid→进程映像名（原始大小写；Toolhelp32 快照带 1s 缓存，快照缺失/找不到返回空）
// 2026.10.31 分组键数据源改造：QueryFullProcessImageName 返回"当前文件系统路径的文件名段"，
// 运行中被改名的进程（本项目 Exe Update 机制即改名 .old-时间戳 落 ~temp）各自不同——
// 4 个同名 AutoCode1.exe 窗口实测解析出 3 条不同路径，按全路径分组只并出 2 个（用户报障）。
// Toolhelp32 的 szExeFile 反映进程创建时的映像名（内核 ImageFileName，不受后续改名影响），
// 上述 4 窗口统一为 "AutoCode1.exe"——与 Windows 任务栏按 AppUserModelID 的同名归组语义
// 一致。快照在内核侧完成，同等/更高完整性目标均可见，不受 OpenProcess ACL 拒绝影响
CString CMyWndListCtrl::PidImageName(DWORD a_dwPid) {
    CString sName;
    if (!a_dwPid) return sName;
    DWORD dwNow = ::GetTickCount();
    if (m_mapPidName.IsEmpty() || m_dwPidNameTick == 0 || dwNow < m_dwPidNameTick
        || dwNow - m_dwPidNameTick > 1000) {                // 1s 失效（进程生灭节奏，代价≈1-3ms/次）
        m_mapPidName.RemoveAll();
        HANDLE hSnap = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (hSnap != INVALID_HANDLE_VALUE) {
            PROCESSENTRY32 pe = {0};
            pe.dwSize = sizeof(pe);
            if (::Process32First(hSnap, &pe)) {
                do {
                    m_mapPidName.SetAt(pe.th32ProcessID, CString(pe.szExeFile));
                } while (::Process32Next(hSnap, &pe));
            }
            ::CloseHandle(hSnap);                           // 快照句柄全路径关闭
            m_dwPidNameTick = dwNow;
        }
    }
    m_mapPidName.Lookup(a_dwPid, sName);
    return sName;
}

// hwnd→进程映像名小写（折叠分组键；带会话缓存随死窗清理）
// 2026.10.31：键从"exe 全路径小写"改为"映像名小写"——同名 exe（不同目录/不同版本副本/被
// 改名进程）恒归同组，见 PidImageName 头注；OpenProcess 不再参与（免 ACL 拒绝→空键→散组）
// v1.0.87：空键不可信缓存——新进程窗口首见拍若落在 PidImageName 1s 快照缓存的空窗期
// （快照拍于该进程创建前），空串曾被永久缓存，同名实例间歇落单不归组且永不自愈（双路径
// TGrp 4 实例实测折叠成 3+1）；空键每拍重解析，快照更新后即自愈（PidImageName 自带 1s
// 缓存，重试代价≈一次映射查找）
CString CMyWndListCtrl::WndExeKey(HWND a_hWnd) {
    CString sKey;
    if (!a_hWnd) return sKey;
    if (m_mapExe.Lookup(a_hWnd, sKey) && !sKey.IsEmpty()) return sKey;
    DWORD dwPid = 0;
    ::GetWindowThreadProcessId(a_hWnd, &dwPid);
    if (dwPid != ::GetCurrentProcessId()) {                 // 本进程窗口不进列表，防御
        sKey = PidImageName(dwPid);
        sKey.MakeLower();
    }
    m_mapExe.SetAt(a_hWnd, sKey);
    return sKey;
}

// hwnd 是否属于 hRep 所在折叠组（同 exe 键；组行仅存在于折叠键上）
BOOL CMyWndListCtrl::WndInGroup(HWND a_hWnd, HWND a_hRep) {
    if (!a_hWnd || !a_hRep) return FALSE;
    if (a_hWnd == a_hRep) return TRUE;
    CString sKey = WndExeKey(a_hRep);
    if (sKey.IsEmpty()) return FALSE;
    return WndExeKey(a_hWnd) == sKey;
}

// 显示行 → 代表 hwnd（组行=组首；越界 NULL）
HWND CMyWndListCtrl::RowHwnd(int a_iRow) const {
    if (a_iRow < 0 || a_iRow >= (int)m_aRow.GetSize()) return NULL;
    return m_aRow[a_iRow].hRep;
}

// 已激活判定（2026.10.30）：单点 hFore==a_hWnd 过脆——置前组合拳被前台锁拒后目标从未真正
// 成前台而高亮带已点亮（实测时间线两轮）、前台易为属主弹窗/IME 悬浮/最小化过渡 NULL/本软件
// 主窗自身时均失效；按 Explorer 任务栏语义扩为：直接前台 || 前台沿属主链命中目标 || 最近已知
// 前台是目标且当前前台已飘走（NULL/本软件主窗）
BOOL CMyWndListCtrl::IsWndActivated(HWND a_hWnd) const {
    if (!a_hWnd) return FALSE;
    HWND hFore = ::GetForegroundWindow();
    if (hFore == a_hWnd) return TRUE;                       // 目标即前台
    for (HWND hOwner = hFore; hOwner != NULL; hOwner = ::GetWindow(hOwner, GW_OWNER)) {
        if (hOwner == a_hWnd) return TRUE;                  // 前台为目标的属主弹窗
    }
    if (m_hLastFore == a_hWnd && (!hFore || (m_pOwner != NULL && hFore == m_pOwner->GetSafeHwnd()))) {
        return TRUE;                                        // 前台飘走按最近已知前台
    }
    return FALSE;
}

// 激活/最小化共享路径（自 ActivateRow 抽取，组行实例菜单复用同一函数，FR-3.4）：
// 已激活→SC_MINIMIZE（Explorer 同款消息，跨完整性级别比 ShowWindow 稳）；图标化→SW_RESTORE；
// 其余→置前组合拳
void CMyWndListCtrl::ActivateWnd(HWND a_hWnd) {
    if (!a_hWnd || !::IsWindow(a_hWnd)) return;
    // 已最小化窗口在本机管控类环境下可仍是 GetForegroundWindow（最小化不转移前台，
    // 实测两轮），此时必须走恢复而非对 iconic 窗口做无效的最小化 2026.10.27
    if (IsWndActivated(a_hWnd) && !::IsIconic(a_hWnd)) {
        ::PostMessage(a_hWnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);   // 已激活：最小化（Explorer 同款）
        m_hLastFore = NULL;                                 // 前台即将易主，快照作废防误判
        if (m_iForeIdx != -1) { m_iForeIdx = -1; ApplySelection(-1); Invalidate(FALSE); }   // 高亮带+选中态即时回收
        return;
    }
    if (::IsIconic(a_hWnd)) ::ShowWindow(a_hWnd, SW_RESTORE);
    CQuickToolDlg::ForceWindowForeground(a_hWnd, FALSE); // 置前组合拳（穿透前台锁）
}

// 前台校准（§0.3 经映射）：hFore→显示行 = 单窗行 lParam==hFore 或 组行且 hFore∈组员；
// 组行 lParam=组首，照抄 lParam 相等比较会漏组内其它实例（AC-10 折叠组高亮丢失）
void CMyWndListCtrl::UpdateForeHighlight(HWND a_hFore) {
    if (!a_hFore) {
        m_hLastFore = NULL;
        if (m_iForeIdx != -1) { m_iForeIdx = -1; ApplySelection(-1); Invalidate(FALSE); }
        return;
    }
    if (a_hFore == m_hLastFore && m_iForeIdx >= 0) return;   // 无变化零流量
    int iNew = -1;
    for (int i = 0; i < (int)m_aRow.GetSize(); i++) {
        if (!m_aRow[i].bGroup) {
            if (m_aRow[i].hRep == a_hFore) { iNew = i; break; }
        } else if (WndInGroup(a_hFore, m_aRow[i].hRep)) {    // 组内任何成员前台→高亮指组行
            iNew = i; break;
        }
    }
    m_hLastFore = a_hFore;
    if (iNew != m_iForeIdx) {
        m_iForeIdx = iNew;
        ApplySelection(iNew);                             // 选中态随前台带同步（任务2：选中=当前任务，其余清空）
        Invalidate(FALSE);
    }
}

// 选中态收口（任务2 2026.10.31）：点一个任务=该行选中、其余任务全部取消选中。
// 仅在前台带变化/用户点击时调用（零 LVM 流量基准不破——每秒 SetItemState 洪泛曾在
// 本机 WM_NOTIFY 管控环境触发 COMCTL32 堆崩溃，见 Refresh 头注）
void CMyWndListCtrl::ApplySelection(int a_iRow) {
    if (!GetSafeHwnd()) return;
    SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);    // 清全表选中/焦点
    if (a_iRow >= 0 && a_iRow < GetItemCount())
        SetItemState(a_iRow, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
}

// 显示层派生（§0.1/§0.2）：遍历窗口粒度序 m_aWndsPrev，exe 键∈m_mapCollapsed=TRUE 的
// 成员在组首成员序位合成组行（图标=组首实例图标、标题=进程主名+" (N)" Q12），其余单窗
// 行；lParam 恒=代表 hwnd。派生结果与当前显示（m_aRow）一致时零 LVM 流量（增量校准），
// 不同（折叠开关切换/窗口集变化）才整表重建行并恢复滚动
void CMyWndListCtrl::ApplyCollapseState() {
    if (!GetSafeHwnd() || !m_bImgCreated) return;
    // 派生期望行序
    CArray<QT_WND_ROW,QT_WND_ROW&> aWant;
    for (int i = 0; i < (int)m_aWndsPrev.GetSize(); i++) {
        HWND hWnd = m_aWndsPrev[i];
        CString sKey = WndExeKey(hWnd);
        BOOL bCol = FALSE;
        if (!sKey.IsEmpty()) m_mapCollapsed.Lookup(sKey, bCol);
        if (!bCol) {
            QT_WND_ROW row;                             // 逐成员赋值（v140 不支持含 NSDMI 结构的聚合初始化 C2440，Win32 构建修复 v1.0.172）
            row.hRep = hWnd;
            row.bGroup = FALSE;
            aWant.Add(row);
            continue;
        }
        BOOL bHas = FALSE;                               // 已建组行（同键）则成员并入不再显示
        for (int j = 0; j < (int)aWant.GetSize(); j++) {
            if (aWant[j].bGroup && WndExeKey(aWant[j].hRep) == sKey) { bHas = TRUE; break; }
        }
        if (!bHas) {
            QT_WND_ROW row;                             // 组首成员序位建组行（逐成员赋值，同上）
            row.hRep = hWnd;
            row.bGroup = TRUE;
            aWant.Add(row);
        }
    }
    // 与当前显示一致：零 LVM 流量（AC-10 折叠期组内切前台不重建不闪烁）
    BOOL bSame = ((int)m_aRow.GetSize() == (int)aWant.GetSize());
    if (bSame) {
        for (int i = 0; i < (int)aWant.GetSize(); i++) {
            if (m_aRow[i].hRep != aWant[i].hRep || m_aRow[i].bGroup != aWant[i].bGroup) { bSame = FALSE; break; }
        }
    }
    if (bSame) return;
    // 整表重建显示行：前台高亮带索引随之失效，必须重置——否则折叠/展开切换且前台未变时
    // UpdateForeHighlight 早退（条件含 m_iForeIdx>=0），高亮带停留在重建后新行集的旧索引
    // 上错位且逐拍不自愈（迭代 0 评审 major）；重置后随即全量重定位（含组行映射）
    m_iForeIdx = -1;
    m_hLastFore = NULL;
    // 整表重建显示行（滚动位置先记后恢复）
    int iTop = GetTopIndex();
    SetRedraw(FALSE);
    DeleteAllItems();
    m_aRow.Copy(aWant);
    for (int i = 0; i < (int)m_aRow.GetSize(); i++) {
        HWND hRep = m_aRow[i].hRep;
        int iImg = 0;
        m_mapImg.Lookup(hRep, iImg);
        CString sText;
        if (m_aRow[i].bGroup) {
            // 组行标题：进程主名+" (N)"（Q12 缺省；组员数按窗口粒度序统计）。显示名取
            // 原始大小写 exe 路径——sKey 已 MakeLower，直接取主名会显示全小写（迭代 1 评审 nit）
            CString sKey = WndExeKey(hRep);
            int iN = 0;
            if (!sKey.IsEmpty()) {
                for (int j = 0; j < (int)m_aWndsPrev.GetSize(); j++) {
                    if (WndExeKey(m_aWndsPrev[j]) == sKey) iN++;
                }
            }
            // 组行标题显示名：创建时映像名原始大小写（2026.10.31 与分组键同源——
            // ResolveWndExePath 的当前路径文件名段对被改名进程会显示 ".old-时间戳" 尾巴）
            DWORD dwPidRep = 0;
            ::GetWindowThreadProcessId(hRep, &dwPidRep);
            CString sName = PidImageName(dwPidRep);
            if (sName.IsEmpty()) sName = sKey;               // 快照缺失退回小写键
            sText = Format(_T("%s (%d)"), (LPCTSTR)sName, iN);
        } else {
            for (int j = 0; j < (int)m_aWndsPrev.GetSize(); j++) {
                if (m_aWndsPrev[j] == hRep) { sText = m_aTitlesPrev[j]; break; }
            }
        }
        LVITEM lv = {0};
        lv.mask = LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM;
        lv.iItem = i;
        lv.iImage = iImg;
        lv.pszText = (LPTSTR)(LPCTSTR)sText;
        lv.lParam = (LPARAM)hRep;
        InsertItem(&lv);
    }
    // 恢复用户滚动位置：LVM_SCROLL 是相对滚动（像素），按"目标行-当前行"×行距补滚；
    // 行距用 GetItemRect 实测（GETITEMSPACING 与实际行高不符会过冲，探针实测 3→5→9 过冲）
    int iPerPage = GetCountPerPage();
    if (iTop > 0 && iPerPage > 0 && GetItemCount() > iPerPage) {
        CRect rcRow;
        int iRowH = GetItemRect(0, rcRow, LVIR_BOUNDS) ? rcRow.Height() : 0;
        if (iRowH <= 0) {
            CRect rcList;
            GetClientRect(&rcList);
            iRowH = rcList.Height() / iPerPage;
        }
        int iDeltaRows = iTop - GetTopIndex();
        if (iDeltaRows != 0 && iRowH > 0) Scroll(CSize(0, iDeltaRows * iRowH));
    }
    SetRedraw(TRUE);
    Invalidate(FALSE);
}

// 清悬停计时（悬停与拖拽互斥；抬起/按下/离组行统一收口）
void CMyWndListCtrl::KillHover() {
    if (!m_bInstMenuOpen) {                              // 菜单开期定时器是收起监视，不经此清
        KillTimer(QT_WNDLIST_HOVER_TIMER);
        m_iHoverRow = -1;
    }
}

// 隐藏行 tooltip 并清行号（收缩收口/按下即撤共用）：行号一并复位，保证此后鼠标微动
// 同行也能重新直显（同图标列表按下范式）；窗不销毁——窗口列表对象不重建，句柄恒有效
void CMyWndListCtrl::HideRowTip() {
    m_iTipRow = -1;
    if (m_hwndTipRow != NULL) ::ShowWindow(m_hwndTipRow, SW_HIDE);
}

// v1.0.135 鼠标离开：伪 LEAVE 光标复核（HEAL 摇窗补发，同 Rust v2.0.66/图标列表）+
// 行悬停 tooltip 隐藏 2026.11.13
void CMyWndListCtrl::OnMouseLeave() {
    m_bTipTracked = FALSE;
    CPoint pntCursor;
    if (GetCursorPos(&pntCursor)) {
        ScreenToClient(&pntCursor);
        CRect rcClient;
        GetClientRect(&rcClient);
        if (rcClient.PtInRect(pntCursor)) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
            if (_TrackMouseEvent(&tme)) {
                m_bTipTracked = TRUE;
                return;                                 // 伪影吞掉：悬停态保持
            }
        }
    }
    m_iTipRow = -1;
    if (m_hwndTipRow != NULL) ::ShowWindow(m_hwndTipRow, SW_HIDE);
}

// 悬停计时：到点仍在原组行→弹实例菜单；菜单开期转为光标监视（出组行矩形即 EndMenu
// 收起——WM_CANCELMODE 投递对 TrackPopupMenu 模态循环未必生效，直接 EndMenu 结束本
// 线程菜单循环稳妥）
// 任务6 2026.10.31：收起监视区=组行 ∪ 本线程菜单矩形——此前仅组行矩形，菜单首项在
// 组行下缘外（弹出即向下展开），光标一移进菜单 EndMenu 立刻收起，用户根本没机会选
//（"移到第一个菜单项菜单立刻隐藏"根因）。菜单矩形经 GUITHREADINFO.hwndMenu 取本线程
// 当前模态菜单窗口，取不到（系统降级）则退回仅组行判据，行为同旧版不更劣
static BOOL CALLBACK QtMenuEnumProc(HWND hWnd, LPARAM lParam) {
    TCHAR szCls[16] = {0};
    ::GetClassName(hWnd, szCls, 16);
    if (_tcscmp(szCls, _T("#32768")) == 0) {             // 本线程模态菜单窗口（TrackPopupMenu 期间唯一）
        CRect rc;
        if (::GetWindowRect(hWnd, &rc) && !rc.IsRectEmpty()) *(CRect*)lParam = rc;
        return FALSE;                                    // 找到即止
    }
    return TRUE;
}

static BOOL QtCursorInThreadMenu() {
    DWORD dwTid = ::GetCurrentThreadId();
    GUITHREADINFO gti = {0};
    gti.cbSize = sizeof(GUITHREADINFO);
    if (!::GetGUIThreadInfo(dwTid, &gti) || !(gti.flags & GUI_INMENUMODE)) return FALSE;   // 菜单未开
    CRect rcMenu(0, 0, 0, 0);
    ::EnumThreadWindows(dwTid, QtMenuEnumProc, (LPARAM)&rcMenu);
    if (rcMenu.IsRectEmpty()) return FALSE;
    CPoint pnt;
    ::GetCursorPos(&pnt);
    return rcMenu.PtInRect(pnt) != FALSE;
}

void CMyWndListCtrl::OnTimer(UINT_PTR nIDEvent) {
    if (nIDEvent != QT_WNDLIST_HOVER_TIMER) { CListCtrl::OnTimer(nIDEvent); return; }
    CPoint pnt;
    ::GetCursorPos(&pnt);
    CRect rcRow;
    BOOL bOnRow = (m_iHoverRow >= 0 && m_iHoverRow < GetItemCount() &&
        GetItemRect(m_iHoverRow, rcRow, LVIR_BOUNDS));
    if (bOnRow) {
        ClientToScreen(rcRow);                           // GetItemRect 为客户坐标
        bOnRow = rcRow.PtInRect(pnt);
    }
    if (m_bInstMenuOpen) {
        if (!bOnRow && !QtCursorInThreadMenu()) ::EndMenu();   // 光标出组行且不在菜单内：收起（任务6 并集判据）
        return;
    }
    KillTimer(QT_WNDLIST_HOVER_TIMER);
    int iRow = m_iHoverRow;
    m_iHoverRow = -1;
    if (bOnRow && iRow >= 0) TrackInstanceMenu(iRow);    // 仍在原组行才弹
}

// 组行悬停实例菜单（FR-3.3）：列出组内全部窗口标题，选中即 ActivateWnd（与单击窗口行
// 同一函数，FR-3.4）+ 乐观高亮到组行；菜单开期 150ms 光标监视出组行即收
void CMyWndListCtrl::TrackInstanceMenu(int a_iRow) {
    if (a_iRow < 0 || a_iRow >= (int)m_aRow.GetSize() || !m_aRow[a_iRow].bGroup) return;
    CString sKey = WndExeKey(m_aRow[a_iRow].hRep);
    if (sKey.IsEmpty()) return;
    CArray<HWND,HWND> aMembers;
    for (int i = 0; i < (int)m_aWndsPrev.GetSize(); i++) {
        if (WndExeKey(m_aWndsPrev[i]) == sKey) aMembers.Add(m_aWndsPrev[i]);
    }
    if (aMembers.GetSize() <= 0) return;
    CMenu menu;
    if (!menu.CreatePopupMenu()) return;
    for (int i = 0; i < (int)aMembers.GetSize(); i++) {
        TCHAR szTitle[128] = {0};
        ::GetWindowText(aMembers[i], szTitle, 128);
        if (!szTitle[0]) _tcscpy_s(szTitle, 128, _T("?"));
        menu.AppendMenu(MF_STRING, 100 + i, szTitle);
    }
    CPoint pnt;
    ::GetCursorPos(&pnt);
    // 行为决策记档：TrackPopupMenu 需前台属主才能点外部/ESC 收起，此处 SetForegroundWindow
    // 是其前置条件——悬停弹出路径因此会把 QuickTool 抢到前台（打断用户当前输入焦点）。
    // 右键路径系用户显式动作可接受；悬停路径的免抢方案（仅主窗已前台才弹/非激活置前）
    // 会改变 FR-3.3 交互或致菜单收不拢，暂维持现状（迭代 0 评审 minor 记档项）
    if (m_pOwner) m_pOwner->SetForegroundWindow();       // TrackPopupMenu 需前台属主（否则点外部不消失）
    m_iHoverRow = a_iRow;
    m_bInstMenuOpen = TRUE;
    SetTimer(QT_WNDLIST_HOVER_TIMER, QT_WNDLIST_MENU_WATCH_MS, NULL);   // 菜单开期光标监视
    if (m_pOwner) m_pOwner->m_bCtxMenuOpen = TRUE;       // 弹出期贴边不收缩 2026.10.31
    int iCmd = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON, pnt.x, pnt.y, this);
    if (m_pOwner) m_pOwner->m_bCtxMenuOpen = FALSE;
    KillTimer(QT_WNDLIST_HOVER_TIMER);
    m_bInstMenuOpen = FALSE;
    m_iHoverRow = -1;
    PostMessage(WM_NULL);                                // TrackPopupMenu 收尾惯例
    if (iCmd >= 100 && iCmd - 100 < (int)aMembers.GetSize()) {
        HWND hSel = aMembers[iCmd - 100];
        ActivateWnd(hSel);
        if (m_iForeIdx != a_iRow) {                      // 乐观高亮到组行（周期刷新按真实前台校正）
            m_iForeIdx = a_iRow;
            m_hLastFore = hSel;
            ApplySelection(a_iRow);                      // 选中态随选（任务2 同口径）2026.10.31
            Invalidate(FALSE);
        }
    }
}

// ==================== FR-2 右键菜单 + Recent 历史文档 2026.10.30 ====================

// Recent 目标过滤（§0.6 勘误口径）：目标==exe（程序快捷方式）或 目标扩展名的关联处理器
// ==exe（文档快捷方式，如 foo.txt→notepad.exe；Recent\*.lnk 指向文档本身，纯路径相等
// 匹配不到历史文档）；UWP 关联返回非 exe 串不匹配即跳过。
// 2026.10.31：扩展名→处理器解析（AssocQueryString）逐条调用是次要耗时源，加扫描轮次级
// 缓存（键=小写扩展名，含"解析失败=空串"的负缓存），每扩展名至多解析一次
static BOOL QtMatchRecentTarget(LPCTSTR a_lpszTarget, const CString& a_sExe,
    CMap<CString,LPCTSTR,CString,LPCTSTR>* a_pExtCache) {
    if (!a_lpszTarget || !a_lpszTarget[0]) return FALSE;
    if (CString(a_lpszTarget).CompareNoCase(a_sExe) == 0) return TRUE;
    CString sExt = ::PathFindExtension(a_lpszTarget);
    sExt.MakeLower();
    if (sExt.IsEmpty()) return FALSE;
    CString sHandler;
    if (!(a_pExtCache && a_pExtCache->Lookup(sExt, sHandler))) {
        TCHAR szHandler[MAX_PATH] = {0};
        DWORD dwLen = MAX_PATH;
        HRESULT hr = ::AssocQueryString(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, sExt, _T("open"), szHandler, &dwLen);
        sHandler = SUCCEEDED(hr) ? CString(szHandler) : CString();
        if (a_pExtCache) a_pExtCache->SetAt(sExt, sHandler);   // 失败也缓存：空串=已知无关联，防重复解析
    }
    return !sHandler.IsEmpty() && sHandler.CompareNoCase(a_sExe) == 0;
}

// Recent 枚举条目（文件+mtime，排序用）
struct QT_RECENT_FILE {
    FILETIME ft;
    CString  sPath;
};

// FR-2.4 Recent 历史文档扫描：%APPDATA%\Microsoft\Windows\Recent\*.lnk 按 mtime 降序
// 逐个解析（仅 Load+GetPath 直读存储路径，不 Resolve——2026.10.31 删除，见解析段注），
// 命中过滤者保留前 10 条（Q3 缺省）；扫描预算 100ms 超时即止（R7 宁缺勿卡）；
// 结果按 exe 键会话缓存 30s（二次右键 <100ms 直接命中）
void CMyWndListCtrl::CollectRecentDocs(const CString& a_sExe, CStringArray& a_aPaths) {
    a_aPaths.RemoveAll();
    if (a_sExe.IsEmpty()) return;
    DWORD dwNow = ::GetTickCount();
    if (!m_sRecentKey.IsEmpty() && m_sRecentKey.CompareNoCase(a_sExe) == 0
        && dwNow >= m_dwRecentTick && dwNow - m_dwRecentTick < 30000) {
        for (int i = 0; i < (int)m_aRecentCache.GetSize(); i++) a_aPaths.Add(m_aRecentCache[i]);
        return;                                          // 命中缓存
    }
    TCHAR szAppData[MAX_PATH] = {0};
    if (::GetEnvironmentVariable(_T("APPDATA"), szAppData, MAX_PATH) <= 0) return;
    CString sDir = CString(szAppData) + _T("\\Microsoft\\Windows\\Recent\\");
    // 预算起点提到枚举前（2026.10.31 修复：原在枚举+排序后才起表，Recent 条目多时枚举段
    // 不受预算约束；"右键菜单反应很慢"的一半成因）。解析段另加条数上限，双重封顶
    DWORD dwStart = ::GetTickCount();
    // 枚举 .lnk（FindFirstFile 全路径关闭，防句柄泄露）
    CArray<QT_RECENT_FILE,QT_RECENT_FILE&> aFiles;
    WIN32_FIND_DATA wfd;
    HANDLE hFind = ::FindFirstFile(sDir + _T("*.lnk"), &wfd);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            QT_RECENT_FILE rf;
            rf.ft = wfd.ftLastWriteTime;
            rf.sPath = sDir + wfd.cFileName;
            aFiles.Add(rf);
        } while (::FindNextFile(hFind, &wfd));
        ::FindClose(hFind);
    }
    // mtime 降序（选择排序，Recent 文件量百级够用）——解析是大头，只从最新开始解析
    for (int i = 0; i < (int)aFiles.GetSize() - 1; i++) {
        int iMax = i;
        for (int j = i + 1; j < (int)aFiles.GetSize(); j++) {
            if (CompareFileTime(&aFiles[j].ft, &aFiles[iMax].ft) > 0) iMax = j;
        }
        if (iMax != i) {
            QT_RECENT_FILE rfTmp = aFiles[i];
            aFiles[i] = aFiles[iMax];
            aFiles[iMax] = rfTmp;
        }
    }
    // 解析条数封顶 64（2026.10.31 修复：Recent 数百条时逐条 COM 解析是慢主因；历史文档
    // 命中集中在新近段，截断不影响实用性）——与 100ms 时间预算双重封顶
    int iParseMax = (int)aFiles.GetSize();
    if (iParseMax > 64) iParseMax = 64;
    // 解析（COM 已由 AfxOleInit 初始化）。2026.10.31 二次提速：删除逐条 pslLink->Resolve()——
    // Resolve 对失联/网络目标同步探测卷与文件系统可单条阻塞数百 ms~秒级，且预算检查只在
    // 条与条之间，一条卡死全菜单等待（"右键菜单还是慢"残余主因）；GetPath 直接读 .lnk 存储
    // 的目标路径（写入时的原始路径），匹配与打开语义不变，仅放弃"目标被移动后的追踪定位"
    //（Recent 历史文档场景可接受）。条均耗时回到 <1ms，64 条上限内总耗时数十 ms
    IShellLink* pslLink = NULL;
    IPersistFile* ppfFile = NULL;
    CMap<CString,LPCTSTR,CString,LPCTSTR> mapExt;            // 扩展名→关联处理器轮次级缓存
    if (SUCCEEDED(::CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_IShellLink, (LPVOID*)&pslLink)) && pslLink) {
        if (SUCCEEDED(pslLink->QueryInterface(IID_IPersistFile, (LPVOID*)&ppfFile)) && ppfFile) {
            USES_CONVERSION;
            for (int i = 0; i < iParseMax && (int)a_aPaths.GetSize() < 10; i++) {
                if (::GetTickCount() - dwStart > 100) break;     // R7：超预算即止
                if (FAILED(ppfFile->Load(T2COLE(aFiles[i].sPath), STGM_READ))) continue;
                TCHAR szTarget[MAX_PATH] = {0};
                WIN32_FIND_DATA wfdT;
                if (FAILED(pslLink->GetPath(szTarget, MAX_PATH, &wfdT, 0))) continue;
                if (QtMatchRecentTarget(szTarget, a_sExe, &mapExt)) a_aPaths.Add(aFiles[i].sPath);
            }
        }
    }
    if (ppfFile) ppfFile->Release();                     // COM 接口全路径 Release
    if (pslLink) pslLink->Release();
    // 写会话缓存（30s）
    m_sRecentKey = a_sExe;
    m_dwRecentTick = dwNow;
    m_aRecentCache.RemoveAll();
    for (int i = 0; i < (int)a_aPaths.GetSize(); i++) m_aRecentCache.Add(a_aPaths[i]);
}

// 客户点按 y 就近吸附可见行（任务5 2026.10.31）：行高亮带视觉整行可点，但 HitTest 的
// LVHT_ONITEM 只认图标/文字命中——点在行尾空白/行间空隙返回 -1 直接吞掉右键菜单。本函数
// 按点落在哪行的 LVIR_BOUNDS 纵向区间即返回该行（x 不参与：行带整宽同属该行），
// 可见行范围外返回 -1（不吸附到列表外空白）
int CMyWndListCtrl::HitNearestRow(CPoint a_pnt) {
    CRect rcRow;
    int iCnt = GetItemCount();
    for (int i = GetTopIndex(); i < iCnt; i++) {
        if (!GetItemRect(i, rcRow, LVIR_BOUNDS)) break;   // 不可见区取矩形失败即止
        if (a_pnt.y >= rcRow.top && a_pnt.y < rcRow.bottom) return i;
        if (a_pnt.y < rcRow.top) break;                   // 点在首可见行上方空隙：无行
    }
    return -1;
}

// FR-2 右键行菜单：关闭/运行/折叠(展开)/打开目标所在位置/复制路径 五固定项 + Recent 历史文档段（非空时分隔线+
// 文件名项）；全部动态构建（resource.h 零改动），TPM_RETURNCMD 返回值分发；组行语义
// （Q4 缺省）：关闭=遍历组员、运行=新实例不解除折叠、折叠↔展开按组态切词条
// 任务5 2026.10.31：命中点改用通知自带 NMITEMACTIVATE.ptAction（右键发生时刻客户坐标）
// ——此前取实时 GetCursorPos，通知处理时光标已微移/落行间隙时 HitTest 落空静默返回，
// 即"右键经常不出菜单"主因；另加就近吸附与死行即时刷新
// ==================== v1.0.150 Jump List 最近打开文件列表窗 ====================
// 内存模板模态对话框（不占 .rc 资源，UTF-16 rc 零改动）：报表列表展示 QtJumpReadByProcess
// 结果（文件/打开时间/来源），双击条目 explorer /select 定位；字体 11pt（界面新代码缺省）；
// 无记录走空态提示。数据与任务栏右键应用图标所见同源（Jump List 落盘文件）。
#define QT_JUMPDLG_LIST 2001                    // 运行期创建的列表控件 ID（内存模板无控件，避开资源段）
#define QT_JUMPDLG_HINT 2002                    // 底栏提示 STATIC ID

// v1.0.158 窗口几何/列宽持久化键（QuickPos.ini [JumpListDlg]；CStartMenuWnd::LoadRect/SaveRect 同式）
#define QT_JUMPDLG_MIN_W 420                    // 最小窗口宽（px，WM_GETMINMAXINFO 钳制）
#define QT_JUMPDLG_MIN_H 260                    // 最小窗口高（px）
#define QT_JUMPDLG_DEF_W 760                    // 无记录缺省宽（px）
#define QT_JUMPDLG_DEF_H 480                    // 无记录缺省高（px）

// v1.0.158 读取 QuickPos.ini [JumpListDlg] Left/Top/Width/Height/ColW0..2；离屏钳制回屏、
// 宽高/列宽越界弃用缺省；bRc=窗口矩形（空矩形=无记录）bCol=三列宽（-1=该项无记录走缺省）
static void QtJumpDlgLoadGeom(CRect& a_rc, int a_iCol[3]) {
    a_rc.SetRect(0, 0, 0, 0);
    for (int i = 0; i < 3; i++) a_iCol[i] = -1;
    CIniFile iniFile;
    if (!iniFile.Load(GetAppExePath() + _T("QuickPos.ini"))) return;
    const int iNone = 0x7FFFFFFF;
    int iL = iniFile.GetInt(_T("JumpListDlg"), _T("Left"), iNone);
    int iT = iniFile.GetInt(_T("JumpListDlg"), _T("Top"), iNone);
    int iW = iniFile.GetInt(_T("JumpListDlg"), _T("Width"), iNone);
    int iH = iniFile.GetInt(_T("JumpListDlg"), _T("Height"), iNone);
    for (int i = 0; i < 3; i++) a_iCol[i] = iniFile.GetInt(_T("JumpListDlg"), Format(_T("ColW%d"), i), -1);
    if (iL == iNone || iT == iNone || iW == iNone || iH == iNone) return;
    if (iW < QT_JUMPDLG_MIN_W || iW > 4000 || iH < QT_JUMPDLG_MIN_H || iH > 3000) return;   // 异常尺寸弃用
    for (int i = 0; i < 3; i++) if (a_iCol[i] < 0 || a_iCol[i] > 4000) a_iCol[i] = -1;      // 异常列宽弃用
    CRect rc(iL, iT, iL + iW, iT + iH);
    HMONITOR hMon = ::MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    if (::GetMonitorInfo(hMon, &mi)) {
        RECT rcInt;
        if (!::IntersectRect(&rcInt, &rc, &mi.rcWork)) return;   // 完全离屏→弃用缺省
        if (rc.left < mi.rcWork.left) rc.OffsetRect(mi.rcWork.left - rc.left, 0);
        if (rc.right > mi.rcWork.right) rc.OffsetRect(mi.rcWork.right - rc.right, 0);
        if (rc.top < mi.rcWork.top) rc.OffsetRect(0, mi.rcWork.top - rc.top);
        if (rc.bottom > mi.rcWork.bottom) rc.OffsetRect(0, mi.rcWork.bottom - rc.bottom);
    }
    a_rc = rc;
}

// v1.0.158 关闭时落盘窗口矩形与三列宽（CIniFile Load-改-Save 保节回写；a_pRc 非 NULL 才写几何）
static void QtJumpDlgSaveGeom(const CRect* a_pRc, const int a_iCol[3]) {
    CIniFile iniFile;
    if (!iniFile.Load(GetAppExePath() + _T("QuickPos.ini"))) return;   // 读不到不重写（保节红线）
    if (a_pRc) {
        iniFile.SetVarInt(_T("JumpListDlg"), _T("Left"), a_pRc->left);
        iniFile.SetVarInt(_T("JumpListDlg"), _T("Top"), a_pRc->top);
        iniFile.SetVarInt(_T("JumpListDlg"), _T("Width"), a_pRc->Width());
        iniFile.SetVarInt(_T("JumpListDlg"), _T("Height"), a_pRc->Height());
    }
    static const LPCTSTR aColKeys[3] = {_T("ColW0"), _T("ColW1"), _T("ColW2")};
    for (int i = 0; i < 3; i++) {
        if (a_iCol[i] > 0) iniFile.SetVarInt(_T("JumpListDlg"), aColKeys[i], a_iCol[i]);
    }
    iniFile.Save();
}

class CQtJumpListDlg : public CDialog {
public:
    CQtJumpListDlg(const CString& a_sProc, const CStringArray& a_aPaths,
        const CStringArray& a_aSrcs, const CArray<FILETIME,FILETIME&>& a_aFts,
        const CStringArray& a_aTargets, const CStringArray& a_aArgs,
        CWnd* a_pOwner, BOOL a_bOpenMode = FALSE)
        : m_sProc(a_sProc), m_pPaths(&a_aPaths), m_pSrcs(&a_aSrcs), m_pFts(&a_aFts),
          m_pTargets(&a_aTargets), m_pArgs(&a_aArgs), m_pOwner(a_pOwner), m_bOpenMode(a_bOpenMode) {}
    virtual BOOL OnInitDialog() {
        CDialog::OnInitDialog();
        // 11pt 界面字体（与窗口列表同源换算）
        NONCLIENTMETRICS ncm = {0};
        ncm.cbSize = sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
        LOGFONT lf = ncm.lfMessageFont;
        CDC* pDc = GetDC();
        lf.lfHeight = -MulDiv(11, pDc->GetDeviceCaps(LOGPIXELSY), 72);
        ReleaseDC(pDc);
        m_ftUi.CreateFontIndirect(&lf);
        SetFont(&m_ftUi);
        // 标题（模板期尚未组装好 QtLS，改在此处最终化，双语切换即时生效）
        CString sTitle;
        sTitle.Format(QtLS(QT_TXT_JUMP_TITLE), (LPCTSTR)m_sProc);
        SetWindowText(sTitle);
        // v1.0.158 持久化几何应用（无记录=缺省尺寸、不指定位置；模板已去 DS_CENTER 由缺省定位）
        CRect rcGeom;
        int iCol[3] = {-1, -1, -1};
        QtJumpDlgLoadGeom(rcGeom, iCol);
        if (!rcGeom.IsRectNull()) {
            SetWindowPos(NULL, rcGeom.left, rcGeom.top, rcGeom.Width(), rcGeom.Height(), SWP_NOZORDER | SWP_NOACTIVATE);
        }
        CRect rcCli;
        GetClientRect(&rcCli);
        if (!m_list.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_CLIPSIBLINGS,
            CRect(6, 6, rcCli.Width() - 6, rcCli.Height() - 28), this, QT_JUMPDLG_LIST)) return TRUE;
        m_list.SetFont(&m_ftUi);
        m_list.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_LABELTIP | LVS_EX_INFOTIP);
        int iCol1 = (iCol[1] > 0) ? iCol[1] : 110;       // 列宽：记录优先，缺省次之
        int iCol2 = (iCol[2] > 0) ? iCol[2] : 130;
        int iCol0 = (iCol[0] > 0) ? iCol[0] : max(120, rcCli.Width() - 12 - iCol1 - iCol2);
        m_list.InsertColumn(0, QtLS(QT_TXT_JUMP_COL_PATH), LVCFMT_LEFT, iCol0);
        m_list.InsertColumn(1, QtLS(QT_TXT_JUMP_COL_TIME), LVCFMT_LEFT, iCol1);
        m_list.InsertColumn(2, QtLS(QT_TXT_JUMP_COL_SRC), LVCFMT_LEFT, iCol2);
        SYSTEMTIME st;
        for (int i = 0; i < (int)m_pPaths->GetSize(); i++) {
            int iRow = m_list.InsertItem(i, m_pPaths->GetAt(i));
            CString sTime = _T("-");
            const FILETIME& rFt = m_pFts->GetAt(i);
            if ((rFt.dwHighDateTime || rFt.dwLowDateTime) && FileTimeToSystemTime(&rFt, &st)) {
                sTime.Format(_T("%04d-%02d-%02d %02d:%02d"), st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
            }
            m_list.SetItemText(iRow, 1, sTime);
            CString sSrc = m_pSrcs->GetAt(i);
            if (sSrc.IsEmpty()) sSrc = QtLS(QT_TXT_JUMP_SRC_AUTO);
            m_list.SetItemText(iRow, 2, sSrc);
        }
        // 底栏提示（有记录=操作提示，无记录=空态文案）
        CRect rcHint(6, rcCli.Height() - 26, rcCli.Width() - 6, rcCli.Height() - 6);
        m_stHint.Create(_T(""), WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_CENTERIMAGE, rcHint, this, 2002);
        m_stHint.SetFont(&m_ftUi);
        m_stHint.SetWindowText(m_pPaths->GetSize() > 0
            ? QtLS(m_bOpenMode ? QT_TXT_JUMP_TIP_OPEN : QT_TXT_JUMP_TIP) : QtLS(QT_TXT_JUMP_EMPTY));
        return TRUE;
    }
    afx_msg void OnNMDblclkList(NMHDR* pNMHDR, LRESULT* pResult) {
        *pResult = 0;
        int iSel = m_list.GetNextItem(-1, LVNI_SELECTED);
        if (iSel < 0 || iSel >= (int)m_pPaths->GetSize()) return;
        HWND hOwner = m_pOwner ? m_pOwner->GetSafeHwnd() : NULL;
        if (m_bOpenMode) {                               // 「更多 ...」选择窗：双击=打开条目（与子菜单条目同语义）v1.0.153
            JumpItemOpen(hOwner, iSel);                  // v1.0.158 启动器型条目=带参启动宿主（任务栏点击同语义）
            return;
        }
        CString sPath = m_pPaths->GetAt(iSel);
        ::ShellExecute(hOwner, _T("open"),               // 定位选中文件（目录亦可 /select）
            _T("explorer.exe"), _T("/select,") + sPath, _T(""), SW_SHOWNORMAL);
    }
    // v1.0.158 条目打开：启动器型条目（sArgs 非空）=ShellExecute(宿主 exe, 参数)——与任务栏
    // 点击同语义（如 MPlatform_QT 带工程参数启动）；其余=系统默认关联程序打开原路径
    void JumpItemOpen(HWND a_hOwner, int a_iSel) {
        if (a_iSel < 0 || a_iSel >= (int)m_pPaths->GetSize()) return;
        CString sArgs = m_pArgs->GetAt(a_iSel);
        if (!sArgs.IsEmpty()) {
            HINSTANCE hInstJump = ::ShellExecute(a_hOwner, _T("open"), m_pTargets->GetAt(a_iSel), sArgs, NULL, SW_SHOWNORMAL);
            if ((INT_PTR)hInstJump > 32) g_theCatalog.RecordLaunch(m_pTargets->GetAt(a_iSel));   // v1.0.208 启动器型条目埋点（宿主 exe；入口自滤）
        } else {
            ::ShellExecute(a_hOwner, _T("open"), m_pPaths->GetAt(a_iSel), NULL, NULL, SW_SHOWNORMAL);
        }
    }
    virtual void OnOK() { CDialog::OnOK(); }         // 回车关闭（无默认钮，重申缺省行为）
    afx_msg void OnSize(UINT a_uType, int a_iCx, int a_iCy) {   // v1.0.158 列表/底栏随窗重排
        if (m_list.GetSafeHwnd()) m_list.MoveWindow(6, 6, a_iCx - 12, a_iCy - 34);
        if (m_stHint.GetSafeHwnd()) m_stHint.MoveWindow(6, a_iCy - 26, a_iCx - 12, 20);
    }
    afx_msg void OnGetMinMaxInfo(MINMAXINFO* a_pMMI) {          // v1.0.158 最小尺寸钳制
        a_pMMI->ptMinTrackSize.x = QT_JUMPDLG_MIN_W;
        a_pMMI->ptMinTrackSize.y = QT_JUMPDLG_MIN_H;
    }
    afx_msg void OnDestroy() {                       // v1.0.158 关闭即落盘几何+列宽（两种模式共用同一份）
        if (m_list.GetSafeHwnd()) {
            CRect rcWnd;
            GetWindowRect(&rcWnd);
            int iCol[3] = {m_list.GetColumnWidth(0), m_list.GetColumnWidth(1), m_list.GetColumnWidth(2)};
            QtJumpDlgSaveGeom(&rcWnd, iCol);
        }
        CDialog::OnDestroy();
    }
protected:
    CString m_sProc;
    const CStringArray* m_pPaths;                    // 宿主数组直引（MFC 容器禁拷贝，只读存活于模态期）
    const CStringArray* m_pSrcs;
    const CArray<FILETIME,FILETIME&>* m_pFts;
    const CStringArray* m_pTargets;                  // v1.0.158 条目 LNK 目标（启动器型=宿主 exe）
    const CStringArray* m_pArgs;                     // v1.0.158 条目启动参数（非空=带参启动）
    CWnd* m_pOwner;
    BOOL m_bOpenMode;                                // TRUE=双击打开文件（更多窗）；FALSE=双击资源管理器定位（查看器窗）
    CListCtrl m_list;
    CStatic m_stHint;
    CFont m_ftUi;
    DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CQtJumpListDlg, CDialog)
    ON_NOTIFY(NM_DBLCLK, QT_JUMPDLG_LIST, &CQtJumpListDlg::OnNMDblclkList)
    ON_WM_SIZE()
    ON_WM_GETMINMAXINFO()
    ON_WM_DESTROY()
END_MESSAGE_MAP()

// v1.0.159 Jump List 全量选择窗共用弹出入口（窗口列表「更多 ...」与图标区「更多 ...」同款）：
// 内存模板模态（不占 .rc；WS_THICKFRAME 可调、几何列宽走 QuickPos.ini [JumpListDlg]）
static void QtJumpShowDlg(HWND a_hOwner,const CString& a_sProc,const CStringArray& a_aPaths,
    const CStringArray& a_aSrcs,const CArray<FILETIME,FILETIME&>& a_aFts,
    const CStringArray& a_aTargets,const CStringArray& a_aArgs)
{
    CQtJumpListDlg dlg(a_sProc,a_aPaths,a_aSrcs,a_aFts,a_aTargets,a_aArgs,NULL,TRUE);
    BYTE byTpl[640] = {0};
    DLGTEMPLATE* pTpl = (DLGTEMPLATE*)byTpl;
    pTpl->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | DS_MODALFRAME;   // 可调边框、几何走 QuickPos.ini
    pTpl->cdit = 0;                                  // 无预置控件（列表/提示运行期创建）
    pTpl->x = 0; pTpl->y = 0;
    pTpl->cx = 300; pTpl->cy = 170;
    WORD* pw = (WORD*)(pTpl + 1);
    *pw++ = 0;                                       // 无菜单
    *pw++ = 0;                                       // 预定义窗口类
    CString sTitle;
    sTitle.Format(QtLS(QT_TXT_JUMP_TITLE), (LPCTSTR)a_sProc);
    for (int i = 0; i <= sTitle.GetLength(); i++) *pw++ = (WORD)sTitle.GetAt(i);
    dlg.InitModalIndirect((LPCDLGTEMPLATE)pTpl, CWnd::FromHandle(a_hOwner));
    dlg.DoModal();
}

// ==================== v1.0.152 「打开」子菜单懒填充 + 30s 会话缓存 ====================
// 右键菜单构建期不再采集 Jump List（实测 devenv 行菜单弹出被拖到 ~1.1s，主源=快捷方式
// 反查全扫数百 lnk）；子菜单将展开时（WM_INITMENUPOPUP）才采集并插入 200+i 文件条目，
// 采集结果按 exe 键缓存 30s（仿 CollectRecentDocs 缓存式），重复右键/展开零采集。

// 会话缓存有效性（键=exe 全路径不区分大小写；30s）
BOOL CMyWndListCtrl::JumpCacheValid(const CString& a_sExe) {
    if (a_sExe.IsEmpty() || m_sJumpKey.IsEmpty() || m_sJumpKey.CompareNoCase(a_sExe) != 0) return FALSE;
    DWORD dwNow = ::GetTickCount();
    return dwNow >= m_dwJumpTick && dwNow - m_dwJumpTick < 30000;
}

// 采集（缓存未命中才执行）：pid→主窗→QtJumpReadByProcess，结果入 m_aJumpCache
void CMyWndListCtrl::EnsureJumpCollected(HWND a_hRep, const CString& a_sExe) {
    if (a_sExe.IsEmpty()) { m_aJumpCache.clear(); return; }
    if (JumpCacheValid(a_sExe)) return;                  // 命中缓存
    m_aJumpCache.clear();
    DWORD dwPid = 0;
    ::GetWindowThreadProcessId(a_hRep, &dwPid);
    QtJumpReadByProcess(QtJumpFindMainWindow(dwPid), std::wstring(a_sExe.GetString()), m_aJumpCache);
    m_sJumpKey = a_sExe;
    m_dwJumpTick = ::GetTickCount();
}

// 子菜单将展开：占位判据=「最近打开」子菜单 HMENU（v1.0.158 起 删除「最近打开的文件...」项、
// 子菜单建期即空）→ 超额首插「更多 ...」+其下分隔线+最多 20 个文件条目；0 条插置灰空态提示项
// （v1.0.153 子菜单最多直列最近 20 个文件（用户需求），超出走「更多」选择窗）
void CMyWndListCtrl::OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu) {
    CListCtrl::OnInitMenuPopup(pPopupMenu, nIndex, bSysMenu);
    if (bSysMenu || pPopupMenu == NULL) return;
    if (m_hJumpMenu == NULL || pPopupMenu->GetSafeHmenu() != m_hJumpMenu) return;   // 仅「最近打开」子菜单（v1.0.158 HMENU 判据）
    if (pPopupMenu->GetMenuItemCount() > 0) return;     // v1.0.179 幂等守卫：子菜单建期即空，非空=本轮已填——同轮菜单反复悬停重入 WM_INITMENUPOPUP 不再整组重插（否则每悬停一次多一份）
    if (m_sJumpExe.IsEmpty()) return;                    // exe 未解析行：不采集不填充
    EnsureJumpCollected(m_hJumpRep, m_sJumpExe);
    const int iJumpMenuMax = 20;                         // 子菜单直列上限
    int iPos = 0;
    if ((int)m_aJumpCache.size() > iJumpMenuMax) {
        pPopupMenu->InsertMenu(iPos++, MF_STRING | MF_BYPOSITION, 8, QtLS(QT_TXT_JUMP_MORE));   // 超额首项固定「更多 ...」
        pPopupMenu->InsertMenu(iPos++, MF_SEPARATOR | MF_BYPOSITION);                           // 「更多 ...」下方分隔线（v1.0.158）
    }
    int nShow = (int)m_aJumpCache.size() < iJumpMenuMax ? (int)m_aJumpCache.size() : iJumpMenuMax;
    for (int j = 0; j < nShow; j++) {
        CString sName = GetFileName(CString(m_aJumpCache[j].sPath.c_str()));
        sName.Replace(_T("&"), _T("&&"));                // 菜单助记符转义：文件名含 & 不误造快捷键
        pPopupMenu->InsertMenu(iPos++, MF_STRING | MF_BYPOSITION, 200 + j, sName);
    }
    if (nShow <= 0) pPopupMenu->AppendMenu(MF_STRING | MF_GRAYED, 0, QtLS(QT_TXT_JUMP_EMPTY_SUB));   // 空态置灰提示（命令 0 不产生动作）
}

// 右键「最近打开的文件」列表窗（v1.0.150 建，v1.0.151 改收预采集数据，v1.0.153 增打开模式）：
// 数据由 EnsureJumpCollected 统一采集（子菜单懒填充/本入口共用，30s 缓存），读失败按
// 空记录呈现（窗仍弹，提示空态文案）；a_bOpenMode=TRUE（「更多 ...」入口）双击打开文件，
// FALSE（查看器入口）双击资源管理器定位
void CMyWndListCtrl::ShowJumpListDlg(HWND a_hRep, const CString& a_sExe, const std::vector<QT_JUMP_ITEM>& a_aJump, BOOL a_bOpenMode) {
    DWORD dwPid = 0;
    ::GetWindowThreadProcessId(a_hRep, &dwPid);
    CStringArray aPaths;
    CStringArray aSrcs;
    CStringArray aTargets;
    CStringArray aArgs;
    CArray<FILETIME,FILETIME&> aFts;
    for (size_t i = 0; i < a_aJump.size(); i++) {
        FILETIME ftOpen = a_aJump[i].ftOpen;           // CArray::Add 形参非 const 引用，先取局部副本
        aPaths.Add(a_aJump[i].sPath.c_str());
        aSrcs.Add(a_aJump[i].sCategory.c_str());
        aTargets.Add(a_aJump[i].sTarget.c_str());      // 启动器型条目带目标/参数（带参启动=任务栏同语义）
        aArgs.Add(a_aJump[i].sArgs.c_str());
        aFts.Add(ftOpen);
    }
    CString sName = PidImageName(dwPid);
    if (sName.IsEmpty()) sName = GetFileName(a_sExe);
    QtJumpShowDlg(m_pOwner ? m_pOwner->GetSafeHwnd() : NULL, sName, aPaths, aSrcs, aFts, aTargets, aArgs);
}

void CMyWndListCtrl::OnNMRclick(NMHDR* pNMHDR, LRESULT* pResult) {
    *pResult = 0;
    NMITEMACTIVATE* pNIA = (NMITEMACTIVATE*)pNMHDR;
    CPoint pntCli = pNIA->ptAction;
    if (pntCli.x == 0 && pntCli.y == 0) {                 // 通知未填坐标（非真实点击注入）回退实时光标
        ::GetCursorPos(&pntCli);
        ScreenToClient(&pntCli);
    }
    UINT uFlags = 0;
    int iHit = HitTest(pntCli, &uFlags);
    if (iHit < 0) iHit = HitNearestRow(pntCli);           // 行空白段/行间空隙：按 y 吸附所在行（任务5）
    if (iHit < 0 || iHit >= GetItemCount() || iHit >= (int)m_aRow.GetSize()) return;
    HWND hRep = m_aRow[iHit].hRep;
    BOOL bGroup = m_aRow[iHit].bGroup;
    if (!hRep || !::IsWindow(hRep)) { Refresh(); return; }   // 死行：即时重建显示行，本次退出（下次右键即正常，任务5）
    KillHover();                                         // 右键即取消悬停起算
    // 收缩挂起守卫提前到慢路径之前（任务5）：exe 解析+Recent 扫描可达数百 ms，此间贴边
    // 轮询若收缩会把菜单属主（主窗）藏掉——菜单还没弹出就没了
    if (m_pOwner) m_pOwner->m_bCtxMenuOpen = TRUE;
    CString sExe;
    if (m_pOwner) CQuickToolDlg::ResolveWndExePath(hRep, sExe);
    BOOL bHasExe = !sExe.IsEmpty();
    // 实例数（折叠项可用性判定）；折叠组行恒可展开
    CString sKey = WndExeKey(hRep);
    int iInst = 0;
    if (!sKey.IsEmpty()) {
        for (int i = 0; i < (int)m_aWndsPrev.GetSize(); i++) {
            if (WndExeKey(m_aWndsPrev[i]) == sKey) iInst++;
        }
    }
    // Recent 历史文档（仅解析出 exe 才扫；30s 会话缓存）
    CStringArray aDocs;
    if (bHasExe) CollectRecentDocs(sExe, aDocs);
    // v1.0.152：菜单构建不再同步采集 Jump List（实测右键→菜单弹出被拖到 ~1.1s，主源=快捷方式
    // 反查全扫）。「最近打开」子菜单居第一位（v1.0.157 按用户需求删除 v1.0.151 的「打开」子菜单）。
    // v1.0.158 按用户需求删除子菜单内「最近打开的文件(&J)...」项：子菜单建期即空、HMENU 存入
    // m_hJumpMenu 作懒填充判据（OnInitMenuPopup 展开时填充，EnsureJumpCollected 30s 会话缓存）
    CMenu menu;
    if (!menu.CreatePopupMenu()) { if (m_pOwner) m_pOwner->m_bCtxMenuOpen = FALSE; return; }
    CMenu menuRecent;                                   // v1.0.157「最近打开」子菜单（唯一子菜单，居第一位）
    if (bHasExe && menuRecent.CreatePopupMenu()) {
        menu.AppendMenu(MF_POPUP, (UINT_PTR)menuRecent.GetSafeHmenu(), QtLS(QT_TXT_WR_RECENT_SUB));   // 空占位，展开时懒填充（200+i/8 命令分发不变）
        m_hJumpMenu = menuRecent.GetSafeHmenu();
    }
    menu.AppendMenu(MF_STRING, 1, QtLS(QT_TXT_WR_CLOSE));
    menu.AppendMenu(MF_STRING | (bHasExe ? 0 : MF_GRAYED), 2, QtLS(QT_TXT_WR_RUN));
    if (bGroup) menu.AppendMenu(MF_STRING, 3, QtLS(QT_TXT_WR_EXPAND));
    else menu.AppendMenu(MF_STRING | ((iInst >= 2 && !sKey.IsEmpty()) ? 0 : MF_GRAYED), 3, QtLS(QT_TXT_WR_COLLAPSE));
    menu.AppendMenu(MF_SEPARATOR);                       // 打开位置/复制路径段（与"运行"同随 bHasExe 灰显）2026.11.02
    menu.AppendMenu(MF_STRING | (bHasExe ? 0 : MF_GRAYED), 4, QtLS(QT_TXT_WR_OPENLOC));
    menu.AppendMenu(MF_STRING | (bHasExe ? 0 : MF_GRAYED), 5, QtLS(QT_TXT_WR_COPYPATH));
    menu.AppendMenu(MF_STRING, 6, QtLS(QT_TXT_WR_AUTOSORT));   // 自动排序（按进程名）2026.11.25
    m_hJumpRep = hRep;                                   // 子菜单懒填充/查看器兜底的采集上下文
    m_sJumpExe = bHasExe ? sExe : CString();
    if (aDocs.GetSize() > 0) {
        menu.AppendMenu(MF_SEPARATOR);
        for (int i = 0; i < (int)aDocs.GetSize(); i++) {
            menu.AppendMenu(MF_STRING, 100 + i, GetFileName(aDocs[i]));
        }
    }
    CPoint pntMenu = pntCli;
    ClientToScreen(&pntMenu);                             // 菜单位=命中行点位（ptAction 同源，光标再移不漂移）
    if (m_pOwner) m_pOwner->SetForegroundWindow();       // TrackPopupMenu 需前台属主（点外部/ESC 才消失）
    int iCmd = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON, pntMenu.x, pntMenu.y, this);
    if (m_pOwner) m_pOwner->m_bCtxMenuOpen = FALSE;
    PostMessage(WM_NULL);
    m_hJumpMenu = NULL;                                  // 菜单已毁（含子菜单），判据句柄失效（v1.0.158）
    switch (iCmd) {
    case 1:                                              // 关闭：组行=遍历组员 CloseWndSafe（Q4）
        if (bGroup) {
            if (!sKey.IsEmpty()) {
                for (int i = 0; i < (int)m_aWndsPrev.GetSize(); i++) {
                    if (WndExeKey(m_aWndsPrev[i]) == sKey) CQuickToolDlg::CloseWndSafe(m_aWndsPrev[i]);
                }
            }
        } else {
            CQuickToolDlg::CloseWndSafe(hRep);           // 失败（UIPI 拒绝等）仅返 FALSE，不失响应
        }
        break;
    case 2:                                              // 运行：新实例（不解除折叠，Q4）
        if (bHasExe && m_pOwner) m_pOwner->LaunchExeAndWatch(sExe, sExe);
        break;
    case 3:                                              // 折叠/展开切换（同键互逆，AC-7）
        if (!sKey.IsEmpty()) {
            m_mapCollapsed.SetAt(sKey, !bGroup);
            Refresh();                                   // 一致分支走显示层校准增量生效
        }
        break;
    case 4:                                              // 打开程序所在位置：explorer /select 定位并选中该 exe
        if (bHasExe) {
            ::ShellExecute(m_pOwner ? m_pOwner->GetSafeHwnd() : NULL, _T("open"),
                _T("explorer.exe"), _T("/select,") + sExe, _T(""), SW_SHOWNORMAL);
        }
        break;
    case 5:                                              // 复制路径：exe 完整路径入剪贴板
        if (bHasExe && m_pOwner) m_pOwner->CopyTextToClipboard(sExe);
        break;
    case 6:                                              // 自动排序：按进程名重排稳定序并落盘 2026.11.25
        AutoSortByProcessName();
        break;
    case 8:                                              // 更多 ...：>20 条时首项，弹全量历史文件选择窗（双击打开）v1.0.153
        EnsureJumpCollected(hRep, sExe);
        ShowJumpListDlg(hRep, sExe, m_aJumpCache, TRUE);
        break;
    default:
        if (iCmd >= 100 && iCmd - 100 < (int)aDocs.GetSize()) {
            ::ShellExecute(m_pOwner ? m_pOwner->GetSafeHwnd() : NULL, _T("open"),
                aDocs[iCmd - 100], NULL, NULL, SW_SHOWNORMAL);   // 系统默认关联程序打开（FR-2.5）
        }
        if (iCmd >= 200 && iCmd - 200 < (int)m_aJumpCache.size()) {    // 「最近打开」子菜单条目：v1.0.158 启动器型带参启动（任务栏同语义），其余默认关联打开
            const QT_JUMP_ITEM& rIt = m_aJumpCache[iCmd - 200];
            if (!rIt.sArgs.empty()) {
                HINSTANCE hInstJump = ::ShellExecute(m_pOwner ? m_pOwner->GetSafeHwnd() : NULL, _T("open"),
                    CString(rIt.sTarget.c_str()), CString(rIt.sArgs.c_str()), NULL, SW_SHOWNORMAL);
                if ((INT_PTR)hInstJump > 32) g_theCatalog.RecordLaunch(CString(rIt.sTarget.c_str()));   // v1.0.208 启动器型条目埋点（宿主 exe；入口自滤非 exe/相对路径）
            } else {
                ::ShellExecute(m_pOwner ? m_pOwner->GetSafeHwnd() : NULL, _T("open"),
                    CString(rIt.sPath.c_str()), NULL, NULL, SW_SHOWNORMAL);
            }
        }
        break;
    }
}

// ==================== 窗口列表稳定序 + 行内拖拽换位 2026.10.28（v1.0.68 缺陷③） ====================

// 读 Config.ini [WndList] 顺序键（Init 后一次；键=窗口标题，值=登记序；Manual=手动序固化标志
// v1.0.171）。键用标题而非 hwnd：hwnd 每次启动重排无记忆性，标题跨会话稳定（同标题窗口合并取首个，
// 顺序覆盖键按计划约定）。缺键=首次使用，EnumWindows z 序即初始序（见 Refresh 插入逻辑）
void CMyWndListCtrl::LoadOrder() {
    m_aOrder.RemoveAll();
    m_bOrderDirty = FALSE;
    m_bManualOrder = FALSE;                         // 缺省自动双键插入模式；下方读 [WndList]Manual 覆盖
    if (!m_pOwner) return;
    CIniFile iniFile;
    if (!iniFile.Load(GetAppExePath() + _T("Config.ini"))) return;
    m_bManualOrder = iniFile.GetInt(_T("WndList"), _T("Manual"), 0) ? TRUE : FALSE;  // v1.0.171 跨会话保持手动序
    int iCnt = iniFile.GetInt(_T("WndList"), _T("Count"), 0);
    if (iCnt <= 0 || iCnt > 512) return;                // 防御异常配置
    for (int i = 0; i < iCnt; i++) {
        CString sTitle = iniFile.GetStr(_T("WndList"), Format(_T("Title%d"), i), _T(""));
        if (sTitle.IsEmpty()) continue;
        // 标题→现存的顶层窗口（同标题取枚举首个；找不到的条目跳过——窗口没开）
        HWND hFound = ::FindWindow(NULL, sTitle);
        if (!hFound) continue;
        BOOL bKnown = FALSE;
        for (int j = 0; j < (int)m_aOrder.GetSize(); j++) {
            if (m_aOrder[j] == hFound) { bKnown = TRUE; break; }
        }
        if (!bKnown) m_aOrder.Add(hFound);
    }
}

// 顺序落盘（拖拽落定/压缩后；只写 [WndList] 节，其余内容 CIniFile 原样回存）。
// v1.0.70：改为整节重建——先从容器剔除旧 [WndList] 节再追加新行。原因：
// 窗口标题含 '[' 时 CIniFile::SetVar 的节边界判定（行内含 '[' 即认为下一节）
// 误把键行当节头，新键插行而旧键残留，Title 键随每次拖拽无限膨胀
// （实测 Config.ini Title24/Title25 各出现两次）。整节剔除后无论历史文件
// 重复多少次都收敛为一套 2026.10.29
void CMyWndListCtrl::SaveOrder() {
    m_bOrderDirty = FALSE;
    if (!m_pOwner) return;
    CIniFile iniFile;
    if (!iniFile.Load(GetAppExePath() + _T("Config.ini"))) return;
    // 剔除旧 [WndList] 节（自节头行起、到下一个节头行或文件尾，含全部陈旧/重复键）
    CStringArray* pData = iniFile.GetData();
    if (pData != NULL) {
        int iSec = -1;
        for (int i = 0; i < (int)pData->GetSize(); i++) {
            CString sLine = pData->GetAt(i);
            sLine.TrimLeft();
            if (sLine.CompareNoCase(_T("[WndList]")) == 0) { iSec = i; break; }
        }
        if (iSec >= 0) {
            int iEnd = (int)pData->GetSize();
            for (int i = iSec + 1; i < (int)pData->GetSize(); i++) {
                CString sLine = pData->GetAt(i);
                sLine.TrimLeft();
                if (sLine.GetLength() > 1 && sLine.GetAt(0) == _T('[') && sLine.GetAt(sLine.GetLength()-1) == _T(']')) {
                    iEnd = i;                                // 下一节头：剔除终止
                    break;
                }
            }
            for (int i = iEnd - 1; i >= iSec; i--) pData->RemoveAt(i);   // 倒序剔除，索引不乱
        }
        // 追加新节（文件末尾；剔除后不存在同名节，无重复风险）
        pData->Add(_T("[WndList]"));
        pData->Add(Format(_T("Count=%d"), (int)m_aOrder.GetSize()));
        pData->Add(Format(_T("Manual=%d"), m_bManualOrder ? 1 : 0));   // 手动序固化标志（v1.0.171）
        for (int i = 0; i < (int)m_aOrder.GetSize(); i++) {
            TCHAR szTitle[256] = {0};
            ::GetWindowText(m_aOrder[i], szTitle, 256);
            CString sLine = Format(_T("Title%d="), i);
            sLine += szTitle;
            pData->Add(sLine);
        }
        // 不调 iniFile.SetData(pData)：pData 即 GetData() 返回的内部 m_aFileContainer 自身，
        // SetData 会先 RemoveAll 清空源再复制（自赋值→0 行）→ Save 回读空文件校验失败静默
        // 返回 false，窗口列表拖拽排序永远不落盘（v1.0.71 修复，黑盒 v70_ini_test 复现验证）。
        // 就地修改 pData 后直接 Save 即为最终数据 2026.10.29
    }
    iniFile.Save();
}

// hwnd 的稳定序位次（未登记=排尾，保底返回大位次）
int CMyWndListCtrl::OrderRank(HWND a_hWnd) {
    for (int i = 0; i < (int)m_aOrder.GetSize(); i++) {
        if (m_aOrder[i] == a_hWnd) return i;
    }
    return 0x7FFFFFFF;
}

// 新窗双键排序插入位次（v1.0.171）：第一键=进程名（exe 映像名，解析失败回退窗口标题，
// 与 AutoSortByProcessName 同源同回退），第二键=窗口标题；均为 CompareNoCase 不分大小写。
// 从 m_aOrder 头起找第一个「新窗键<既有键」的位置插其前——既有项相对序不变（稳定插入），
// 无更靠前项=返回末尾。m_bManualOrder=TRUE 时不调用（新窗恒追加尾，见 Refresh）。
int CMyWndListCtrl::SortedInsertIndex(HWND a_hWnd) {
    CString sExe = WndExeKey(a_hWnd);                   // 进程名键（带会话缓存）
    CString sNewName = sExe.IsEmpty() ? CString() : GetFileName(sExe);
    TCHAR szNewTitle[256] = {0};
    ::GetWindowText(a_hWnd, szNewTitle, 256);
    CString sNewTitle = szNewTitle;
    if (sNewName.IsEmpty()) sNewName = sNewTitle;       // exe 解析失败：标题顶进程名键（同自动排序回退）
    for (int i = 0; i < (int)m_aOrder.GetSize(); i++) {
        HWND hIt = m_aOrder[i];
        CString sItExe = WndExeKey(hIt);
        CString sItName = sItExe.IsEmpty() ? CString() : GetFileName(sItExe);
        TCHAR szItTitle[256] = {0};
        ::GetWindowText(hIt, szItTitle, 256);
        CString sItTitle = szItTitle;
        if (sItName.IsEmpty()) sItName = sItTitle;
        int iCmp = sNewName.CompareNoCase(sItName);     // 第一次排序：进程名
        if (iCmp < 0) return i;                         // 新窗进程名靠前→插此行前
        if (iCmp > 0) continue;
        iCmp = sNewTitle.CompareNoCase(sItTitle);       // 第二次排序：窗口名（进程名相同才比到）
        if (iCmp < 0) return i;
    }
    return (int)m_aOrder.GetSize();                     // 未命中=排尾
}

// FR-2 右键「自动排序」2026.11.25：按进程名（exe 映像名）升序重排稳定序。
// 键=WndExeKey（exe 全路径小写，带会话缓存）取文件名得进程名；解析失败回退窗口标题；
// CompareNoCase 不分大小写升序，等键按原位次保持相对序（稳定排序）。
// m_aOrder 恒窗口粒度（Q6 缺省），折叠组行显示序由 ApplyCollapseState 自动派生，
// 排序后组内成员仍连续；结果落 [WndList] 既有持久化链路（SaveOrder 整节重建，
// v1.0.71 修复路径），本次排序覆盖拖拽记忆顺序。
void CMyWndListCtrl::AutoSortByProcessName() {
    int iCnt = (int)m_aOrder.GetSize();
    if (iCnt < 2) return;                               // 0/1 行无可排
    struct QT_SORT_KEY { CString sName; int iRank; };   // 键=进程名；iRank=原位次（稳定性兜底）
    CArray<QT_SORT_KEY, QT_SORT_KEY&> aKeys;
    for (int i = 0; i < iCnt; i++) {
        QT_SORT_KEY k;
        HWND hWnd = m_aOrder[i];
        k.iRank = i;
        CString sExe = WndExeKey(hWnd);
        if (!sExe.IsEmpty()) k.sName = GetFileName(sExe);
        else {                                          // exe 解析失败：回退窗口标题参与排序
            TCHAR szTitle[256] = {0};
            ::GetWindowText(hWnd, szTitle, 256);
            k.sName = szTitle;
        }
        aKeys.Add(k);
    }
    // 选择排序就地同步重排 m_aOrder（元素少免回调比较器；iRank 兜底等键不换位=稳定）
    for (int i = 0; i < iCnt - 1; i++) {
        int iMin = i;
        for (int j = i + 1; j < iCnt; j++) {
            int iCmp = aKeys[j].sName.CompareNoCase(aKeys[iMin].sName);
            if (iCmp < 0 || (iCmp == 0 && aKeys[j].iRank < aKeys[iMin].iRank)) iMin = j;
        }
        if (iMin != i) {
            QT_SORT_KEY kTmp = aKeys[i]; aKeys[i] = aKeys[iMin]; aKeys[iMin] = kTmp;
            HWND hTmp = m_aOrder[i]; m_aOrder[i] = m_aOrder[iMin]; m_aOrder[iMin] = hTmp;
        }
    }
    m_bOrderDirty = TRUE;
    m_bManualOrder = FALSE;                         // 显式自动排序=恢复双键插入模式（v1.0.171）
    SaveOrder();                                        // 顺序落盘（拖拽落定同链路）
    Refresh();                                          // 立即重建显示行（折叠态/前台带一并校准）
}

// 行内拖拽启动：按下即捕获，移动超阈值(6px)才置拖动态（区分单击）
void CMyWndListCtrl::BeginRowDrag(CPoint a_pnt) {
    m_pntDragStart = a_pnt;
    m_bDragMoved = FALSE;
    m_iDragItem = -1;
    m_iDropIndex = -1;
    UINT uFlags = 0;
    int iHit = HitTest(a_pnt, &uFlags);
    if (iHit >= 0) {
        m_iDragItem = iHit;
        SetCapture();
    }
}

// 拖拽跟踪：落位行=光标下的行（拖到本行上半=插其前，下半=插其后，语义上 MoveItem 直接换位）；
// 靠近上/下缘自动滚动；FR-1 拖出转换（2026.10.30）：已成拖拽且光标出列表窗口→转拖出态
// （粘性：置位后本次不回内，二态严格互斥 R6）——建拖拽像锁桌面跟随，后续仅 DragMove
void CMyWndListCtrl::DragTrackPoint(CPoint a_pntClient) {
    if (m_bDragOut) {                                    // 拖出态：只推进拖影像，不走列表内逻辑
        CPoint pntScreen = a_pntClient;
        ClientToScreen(&pntScreen);
        QtDragGhostMove(pntScreen);
        return;
    }
    CRect rc;
    GetClientRect(&rc);
    if (a_pntClient.y < rc.top + 12) Scroll(CSize(0, -18));
    else if (a_pntClient.y > rc.bottom - 12) Scroll(CSize(0, 18));
    UINT uFlags = 0;
    int iHit = HitTest(a_pntClient, &uFlags);
    int iNew = (iHit >= 0) ? iHit : -1;
    if (iNew != m_iDropIndex) {
        m_iDropIndex = iNew;
        Invalidate(FALSE);
    }
    if (!m_bDragMoved && (abs(a_pntClient.x - m_pntDragStart.x) > 6 || abs(a_pntClient.y - m_pntDragStart.y) > 6)) {
        m_bDragMoved = TRUE;
        // 行内换位同样起拖影像：被拖行程序图标贴光标（此前行内拖拽无影像，
        // 用户不知道正在拖拽；与树/图标区同用 QtDragGhost 拖影窗）2026.11.09
        HICON hIcon = ExtractWndRowIcon(m_iDragItem);
        if (hIcon) {
            CPoint pntScreen = a_pntClient;
            ClientToScreen(&pntScreen);
            if (!QtDragGhostBegin(hIcon, 8, 8, pntScreen)) ::DestroyIcon(hIcon);
        }
    }
    if (m_bDragMoved) {
        CPoint pntScreen = a_pntClient;
        ClientToScreen(&pntScreen);
        QtDragGhostMove(pntScreen);                  // 行内拖影像跟随光标
    }
    // 光标拖出列表窗口（含标题边框，捕获态仍收 WM_MOUSEMOVE）→ 转拖出态
    if (a_pntClient.x < 0 || a_pntClient.y < 0
        || a_pntClient.x > rc.right || a_pntClient.y > rc.bottom) {
        m_bDragOut = TRUE;
        m_iDropIndex = -1;                               // 落位指示作废
        // 拖影像沿用行内换位已起的 QtDragGhost（同图标贴光标跨列表继续跟随）
    }
}

// 拖拽统一收尾（幂等）：落位换行序+落盘，清拖拽态；拖出态转 FinishDragOut（FR-1）。
// 释放捕获收口（v1.0.70 缺陷④）：BeginRowDrag 按下即 SetCapture，凡经此收尾
// （抬起/捕获易手）都必须 ReleaseCapture——否则点过一行后列表永久持有鼠标捕获，
// 同窗树控件/图标列表再也收不到任何鼠标消息 2026.10.29
// FR-3 组行拖块搬移（2026.10.30）：源为组行→整组成员块在 m_aOrder 内搬移（Q6 缺省：
// 持久化恒窗口粒度、组块连续）；落位锚=目标显示行代表 hwnd 映射回 m_aOrder 内位置
// （目标组行=其组块前/后、目标单窗行=该 hwnd 前/后），上下方向按落点在源的上/下判定
void CMyWndListCtrl::FinishDrag(BOOL a_bDrop) {
    if (m_bDragOut) { FinishDragOut(); return; }         // 拖出路径另有收尾（含捕获被夺）
    if (!m_bDragging && m_iDragItem < 0 && !m_bDragMoved) return;
    QtDragGhostEnd();                                // 行内拖影像收口（幂等）2026.11.09
    BOOL bReordered = FALSE;
    if (a_bDrop && m_bDragMoved && m_iDragItem >= 0 && m_iDropIndex >= 0 && m_iDropIndex != m_iDragItem
        && m_iDragItem < (int)m_aRow.GetSize() && m_iDropIndex < (int)m_aRow.GetSize()) {
        // 源成员块：组行=同 exe 全组成员（窗口粒度序）；单窗行=自身
        HWND hSrcRep = m_aRow[m_iDragItem].hRep;
        CString sKeySrc = m_aRow[m_iDragItem].bGroup ? WndExeKey(hSrcRep) : CString();
        CArray<HWND,HWND> aBlock;
        if (!sKeySrc.IsEmpty()) {
            for (int i = 0; i < (int)m_aWndsPrev.GetSize(); i++) {
                if (WndExeKey(m_aWndsPrev[i]) == sKeySrc) aBlock.Add(m_aWndsPrev[i]);
            }
        } else {
            aBlock.Add(hSrcRep);
        }
        // 落位锚块：目标显示行代表 hwnd（组行=其组块成员）
        HWND hDstRep = m_aRow[m_iDropIndex].hRep;
        CString sKeyDst = m_aRow[m_iDropIndex].bGroup ? WndExeKey(hDstRep) : CString();
        CArray<HWND,HWND> aDstBlock;
        if (!sKeyDst.IsEmpty()) {
            for (int i = 0; i < (int)m_aWndsPrev.GetSize(); i++) {
                if (WndExeKey(m_aWndsPrev[i]) == sKeyDst) aDstBlock.Add(m_aWndsPrev[i]);
            }
        } else {
            aDstBlock.Add(hDstRep);
        }
        if (aBlock.GetSize() > 0 && aDstBlock.GetSize() > 0) {
            BOOL bAfter = (m_iDropIndex > m_iDragItem);  // 落点在源下方=插锚后（原换位语义）
            // m_aOrder 内先整块移除源成员
            for (int b = 0; b < (int)aBlock.GetSize(); b++) {
                for (int i = 0; i < (int)m_aOrder.GetSize(); i++) {
                    if (m_aOrder[i] == aBlock[b]) { m_aOrder.RemoveAt(i); break; }
                }
            }
            // 锚窗=锚块首成员（前插）/末成员（后插），在移除后的 m_aOrder 里定位
            HWND hAnchorWnd = bAfter ? aDstBlock[(int)aDstBlock.GetSize() - 1] : aDstBlock[0];
            int iIns = -1;
            for (int i = 0; i < (int)m_aOrder.GetSize(); i++) {
                if (m_aOrder[i] == hAnchorWnd) { iIns = bAfter ? i + 1 : i; break; }
            }
            if (iIns < 0) iIns = (int)m_aOrder.GetSize();
            for (int b = 0; b < (int)aBlock.GetSize(); b++) {
                if (iIns > (int)m_aOrder.GetSize()) iIns = (int)m_aOrder.GetSize();
                m_aOrder.InsertAt(iIns, aBlock[b]);
                iIns++;
            }
            m_bOrderDirty = TRUE;
            bReordered = TRUE;
            m_bManualOrder = TRUE;                   // 手动序固化（v1.0.171）：此后新窗只追加尾，自动逻辑不再动序
        }
    }
    // 清态必须在 Refresh 之前：Refresh 入口守卫认 m_bDragging/m_bDragMoved，先刷后清
    // 会把落位刷新推迟到下一拍 2026.10.30
    m_bDragging = FALSE;
    m_iDragItem = -1;
    m_iDropIndex = -1;
    m_bDragMoved = FALSE;
    if (bReordered) Refresh();                           // 按新序重排显示（走快照比对→显示层校准）
    if (GetCapture() == this) ReleaseCapture();     // 收尾必放捕获（见函数头注释）
    Invalidate(FALSE);
}

// 拖出行图标（2026.11.09）：行程序 16x16 图标（返回 HICON，调用方接管所有权，
// 由 QtDragGhost 拖影窗 End 统一销毁；取不到回退组内首图标）
HICON CMyWndListCtrl::ExtractWndRowIcon(int a_iRow) {
    if (a_iRow < 0 || a_iRow >= (int)m_aRow.GetSize()) return NULL;
    int iImg = -1;
    m_mapImg.Lookup(m_aRow[a_iRow].hRep, iImg);
    if (iImg < 0) iImg = 0;
    if (!m_ilWnd.GetSafeHandle()) return NULL;
    return m_ilWnd.ExtractIcon(iImg);
}

// FR-1 拖出收尾（2026.10.30）：DragLeave+销像→屏幕点 ResolveIconDropTarget 失败/
// 行窗口已亡（AC-2 taskkill 后释放）/exe 解析失败→静默中止零副作用→否则 exe 经
// AddIconFromDrop 落到目标分组指定位（组行拖出同样落地该 exe 一次 .lnk，不按实例数）；
// 统一清全部拖拽态（含取消路径）
void CMyWndListCtrl::FinishDragOut() {
    if (!m_bDragOut && m_iDragItem < 0) return;          // 幂等
    QtDragGhostEnd();                                // 收拖影像（TOPMOST 拖影窗，幂等）2026.11.09
    int iSrc = m_iDragItem;
    if (iSrc >= 0 && iSrc < (int)m_aRow.GetSize() && m_pOwner) {
        HWND hRep = m_aRow[iSrc].hRep;
        if (hRep && ::IsWindow(hRep)) {                  // 已亡窗口静默中止（AC-2）
            CPoint pnt;
            GetCursorPos(&pnt);
            int iGroup = 0, iIndex = 0;
            if (m_pOwner->ResolveIconDropTarget(pnt, iGroup, iIndex)) {
                CString sExe;
                if (CQuickToolDlg::ResolveWndExePath(hRep, sExe)) {   // 解析失败静默中止（FR-1.2）
                    CStringArray aFiles;
                    aFiles.Add(sExe);
                    m_pOwner->AddIconFromDrop(aFiles, iGroup, iIndex);   // 去重/建 .lnk/落盘全链复用
                }
            }
        }
    }
    m_bDragOut = FALSE;
    m_bDragging = FALSE;
    m_iDragItem = -1;
    m_iDropIndex = -1;
    m_bDragMoved = FALSE;
    if (GetCapture() == this) ReleaseCapture();
    Invalidate(FALSE);
}

// 按下：记行+捕获（不转发基类——防其内部选中滚动与拖拽打架；单击语义改由抬起驱动）；
// 按下即清悬停计时（悬停与拖拽互斥，T4）2026.10.30
void CMyWndListCtrl::OnLButtonDown(UINT nFlags, CPoint point) {
    if (m_bDragging) return;
    KillHover();
    HideRowTip();                                  // 按下即撤行 tooltip（同图标列表范式；点行激活全屏窗后 tip 凭 TOPMOST 浮在别人窗上无 LEAVE 可清）2026.11.17
    BeginRowDrag(point);
}

// 移动：拖拽态则跟踪（含拖出转换）；非拖动走组行悬停起算（组行→300ms 定时，行变重置）；
// 悬停与拖拽互斥 2026.10.30
void CMyWndListCtrl::OnMouseMove(UINT nFlags, CPoint point) {
    if (m_bSbDrag) {                                     // 滚动条拇指自绘拖动（优先于行拖拽/悬停）2026.10.31
        SbDragTrack(point);
        return;
    }
    if ((nFlags & MK_LBUTTON) && m_iDragItem >= 0) {
        if (!m_bDragging && (abs(point.x - m_pntDragStart.x) > 6 || abs(point.y - m_pntDragStart.y) > 6)) {
            m_bDragging = TRUE;                         // 超阈值正式启动
            GetToolTips();                              // 令 comctl tooltip 内部状态与拖拽共存（不弹即可）
        }
        if (m_bDragging) DragTrackPoint(point);
        return;                                         // 拖拽期不转发基类（同图标区做法）
    }
    m_pntTipAnchor = point;                             // v1.0.135 tooltip 锚点（客户坐标）2026.11.13
    if (!(nFlags & MK_LBUTTON) && !m_bInstMenuOpen) {   // 菜单模态期不重起悬停
        UINT uFlags = 0;
        int iHit = HitTest(point, &uFlags);
        int iHover = iHit;                              // v1.0.136 hover 命中=整格（同 tooltip；启动/按下仍按图标矩形）
        if (iHit >= 0 && iHit < (int)m_aRow.GetSize() && m_aRow[iHit].bGroup) {
            if (m_iHoverRow != iHit) {                  // 行变即重置 300ms 稳定窗
                m_iHoverRow = iHit;
                SetTimer(QT_WNDLIST_HOVER_TIMER, QT_WNDLIST_HOVER_MS, NULL);
            }
        } else if (m_iHoverRow != -1) {
            KillHover();                                // 离组行/无行即清
        }
        // v1.0.135 行悬停 tooltip（自绘 QTIconTip 同款窗，同 Rust v2.0.69）：进新行当拍
        // 直显（文本=完整标题+exe 路径两行，窄列截断补全）；同图标列表范式无定时器竞态
        if (!m_bTipTracked) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
            if (_TrackMouseEvent(&tme)) m_bTipTracked = TRUE;
        }
        if (iHit != m_iTipRow) {
            m_iTipRow = iHit;
            if (m_hwndTipRow != NULL) ::ShowWindow(m_hwndTipRow, SW_HIDE);
            if (iHit >= 0 && iHit < (int)m_aRow.GetSize()) {
                if (m_hwndTipRow == NULL) {
                    static BOOL s_bReg2 = FALSE;
                    if (!s_bReg2) {
                        WNDCLASS wc = { 0 };
                        wc.lpfnWndProc = ::DefWindowProc;
                        wc.hInstance = AfxGetInstanceHandle();
                        wc.lpszClassName = _T("QTIconTip");
                        wc.hCursor = ::LoadCursor(NULL, IDC_ARROW);
                        s_bReg2 = (::RegisterClass(&wc) != 0 || ::GetClassInfo(AfxGetInstanceHandle(), _T("QTIconTip"), &wc) != 0);
                    }
                    HWND hOwner = ::GetAncestor(m_hWnd, GA_ROOT);
                    if (hOwner == NULL) hOwner = m_hWnd;
                    m_hwndTipRow = ::CreateWindowEx(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                        _T("QTIconTip"), _T(""), WS_POPUP, 0, 0, 0, 0,
                        hOwner, NULL, AfxGetInstanceHandle(), NULL);
                    if (m_hwndTipRow != NULL)
                        ::SetWindowLongPtr(m_hwndTipRow, GWLP_WNDPROC, (LONG_PTR)QtIconTipProc);
                }
                if (m_hwndTipRow != NULL) {
                    CString sText = GetItemText(iHit, 0);
                    HWND hRow = RowHwnd(iHit);
                    if (hRow != NULL) {
                        CString sExe = WndExeKey(hRow);
                        if (!sExe.IsEmpty()) sText += _T("\r\n") + sExe;
                    }
                    ::SetWindowText(m_hwndTipRow, sText);
                    // 估算尺寸（同图标列表公式）
                    int iMaxW = 0, iRows = 0;
                    LPCTSTR p = (LPCTSTR)sText;
                    while (*p) {
                        LPCTSTR q = p;
                        while (*q && *q != _T('\r') && *q != _T('\n')) q++;
                        int iW = 0;
                        for (LPCTSTR c = p; c < q; c++) iW += (*c > 0x2E7F) ? 14 : 7;
                        if (iW > iMaxW) iMaxW = iW;
                        iRows++;
                        p = (*q) ? q + 1 : q;
                    }
                    if (iRows == 0) iRows = 1;
                    int iTw = iMaxW + 16;  if (iTw < 60) iTw = 60;   if (iTw > 420) iTw = 420;
                    // v1.0.136 高度 DT_CALCRECT 实测（同组列表，含自动折行）
                    int iTh = iRows * 19 + 10;
                    {
                        HDC hdcCalc = ::GetDC(NULL);
                        if (hdcCalc) {
                            HFONT hOldF = (HFONT)::SelectObject(hdcCalc, QtIconTipFont());
                            CRect rcCalc(0, 0, iTw - 12, 0);
                            ::DrawText(hdcCalc, (LPCTSTR)sText, sText.GetLength(), &rcCalc,
                                DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_LEFT | DT_TOP);
                            ::SelectObject(hdcCalc, hOldF);
                            ::ReleaseDC(NULL, hdcCalc);
                            if (rcCalc.Height() > 0) iTh = rcCalc.Height() + 8;
                            if (iTh < 30) iTh = 30;
                        }
                    }
                    CPoint pntAnchor(-1, -1);
                    if (m_pntTipAnchor.x >= 0 && m_pntTipAnchor.y >= 0) {
                        pntAnchor = m_pntTipAnchor;
                        ClientToScreen(&pntAnchor);
                    } else {
                        GetCursorPos(&pntAnchor);
                    }
                    int iScrnW = GetSystemMetrics(SM_CXSCREEN);
                    int iScrnH = GetSystemMetrics(SM_CYSCREEN);
                    int iX = pntAnchor.x + 16;
                    int iY = pntAnchor.y + 20;
                    if (iX + iTw > iScrnW - 4) iX = pntAnchor.x - 12 - iTw;
                    if (iY + iTh > iScrnH - 4) iY = pntAnchor.y - 8 - iTh;
                    if (iX < 4) iX = 4;
                    if (iY < 4) iY = 4;
                    ::SetWindowPos(m_hwndTipRow, HWND_TOPMOST, iX, iY, iTw, iTh, SWP_NOACTIVATE);
                    ::ShowWindow(m_hwndTipRow, SW_SHOWNOACTIVATE);
                    ::InvalidateRect(m_hwndTipRow, NULL, TRUE);
                }
            }
        }
    }
    CListCtrl::OnMouseMove(nFlags, point);
}

// 抬起：拖拽中→就地落定；按下行有效且未成拖拽→行点击（激活/最小化，v1.0.70 缺陷②）。
// 不再转发基类：其内部依赖的按下跟踪在自管捕获下已缺失，转发反而可能残留
// 选中/滚动副作用；二压以 WM_LBUTTONDBLCLK 到达不经 OnLButtonDown，
// m_iDragItem 已清→第二次 up 不触发，双击行不会误最小化 2026.10.29
// FR-1 拖出收尾/FR-3 组行单击无动作（悬停菜单选成员）2026.10.30
void CMyWndListCtrl::OnLButtonUp(UINT nFlags, CPoint point) {
    if (m_bSbDrag) {                                     // 滚动条拇指拖动收笔（捕获态下抬起以客户消息到达）2026.10.31
        EndSbDrag();
        return;
    }
    if (m_bDragOut) {
        FinishDragOut();                                // 拖出落图标区/失败静默中止
        return;
    }
    if (m_bDragging || m_bDragMoved) {
        FinishDrag(TRUE);
        return;                                         // 拖拽过的抬起不再走基类（防误触发原地选中滚动）
    }
    if (m_iDragItem >= 0) {
        UINT uFlags = 0;
        int iHit = HitTest(point, &uFlags);             // 抬起点仍在按下行才算单击（行内按下拖出取消）
        int iDown = m_iDragItem;
        m_iDragItem = -1;                               // 先清按下态防重入
        if (GetCapture() == this) ReleaseCapture();     // 单击路径同样必须放捕获（缺陷④）
        KillHover();                                    // 抬起即清悬停（点击优先于悬停菜单）
        if (iHit == iDown && !(iDown >= 0 && iDown < (int)m_aRow.GetSize() && m_aRow[iDown].bGroup))
            ActivateRow(iDown);                         // 组行单击无动作（FR-3.2）
        return;
    }
}

// 捕获被夺：就地收尾（拖拽反馈不残留；真抬起另有 WM_LBUTTONUP）
void CMyWndListCtrl::OnCaptureChanged(CWnd* pWnd) {
    if (pWnd != this && m_bSbDrag) {                     // 拇指拖动捕获被夺：就地收尾 2026.10.31
        EndSbDrag();
    }
    if (pWnd != this && (m_bDragging || m_iDragItem >= 0)) {
        FinishDrag(TRUE);
    }
    if (GetCapture() == this) ReleaseCapture();     // 捕获易手路径同样放捕（缺陷④）
    CListCtrl::OnCaptureChanged(pWnd);
}

// 行点击激活/最小化（任务栏逻辑，自 NM_CLICK 迁为抬起驱动，v1.0.70 缺陷②）：
// a_iItem=行索引。按下不调基类后 comctl 内部按下跟踪缺失、抬起不再派发 NM_CLICK，
// 激活链必须由 OnLButtonUp 显式驱动；消息映射已同步移除 NM_CLICK 防双路径触发
// （激活后再触发一次会误判“已激活→最小化”）2026.10.29
// 激活动作自 2026.10.30 起走 ActivateWnd（T2 抽取共享，实例菜单复用同一函数 FR-3.4）
void CMyWndListCtrl::ActivateRow(int a_iItem) {
    if (a_iItem < 0 || a_iItem >= (int)m_aRow.GetSize()) return;
    HWND hWnd = m_aRow[a_iItem].hRep;
    if (!hWnd || !::IsWindow(hWnd)) return;
    ActivateWnd(hWnd);
    // 点击立即选中：不等 1s 周期刷新，乐观置本行为前台高亮行；周期 Refresh 按真实
    // 前台快照校正（激活被拒时下拍自动回退）2026.10.29
    // 任务2 2026.10.31：本行设为选中态并清其余全部选中（ApplySelection 收口）
    ApplySelection(a_iItem);
    if (m_iForeIdx != a_iItem) {
        m_iForeIdx = a_iItem;
        m_hLastFore = hWnd;
        Invalidate(FALSE);
    }
}

// 点击不激活本窗（任务栏语义：点按钮不把任务栏自己变前台）2026.10.27
int CMyWndListCtrl::OnMouseActivate(CWnd* /*pDesktopWnd*/, UINT /*nHitTest*/, UINT /*message*/) {
    return MA_NOACTIVATE;
}

// 暗主题底色（同树/图标区做法；亮主题走系统白底）2026.10.27
BOOL CMyWndListCtrl::OnEraseBkgnd(CDC* pDC) {
    if (g_eQtTheme == QT_THEME_DARK) {
        CRect rc;
        GetClientRect(&rc);
        pDC->FillSolidRect(rc, QtColors().crCtrlBk);
        return TRUE;
    }
    return CListCtrl::OnEraseBkgnd(pDC);
}

// 行绘制：暗主题文字/文字底色自绘；选中行（=当前前台窗口）两主题均画高亮带——
// 亮主题系统非激活选中色过淡、暗主题原本被刷成普通底色，均致"激活窗口=选择状态"
// 不可见，统一用应用高亮蓝保证可见 2026.10.27
void CMyWndListCtrl::OnNMCustomdraw(NMHDR* pNMHDR, LRESULT* pResult) {
    LPNMLVCUSTOMDRAW pDraw = (LPNMLVCUSTOMDRAW)pNMHDR;
    *pResult = CDRF_DODEFAULT;
    switch (pDraw->nmcd.dwDrawStage) {
    case CDDS_PREPAINT:
        *pResult = CDRF_NOTIFYITEMDRAW;
        return;
    case CDDS_ITEMPREPAINT:
        if ((int)pDraw->nmcd.dwItemSpec == m_iForeIdx) {    // 选中带=前台行纯自绘 2026.10.28
            pDraw->clrTextBk = QtColors().crIconHot;       // 选中带=应用高亮蓝（两主题一致）
            pDraw->clrText = (g_eQtTheme == QT_THEME_DARK) ? QtColors().crCapText : RGB(0,0,0);
        } else if (IsFlashRow((int)pDraw->nmcd.dwItemSpec)) {   // 闪烁任务行=暖色高亮带（任务栏闪灯选中态语义，两主题统一暖色）2026.11.24
            pDraw->clrTextBk = (g_eQtTheme==QT_THEME_DARK)?RGB(0x5a,0x40,0x12):RGB(255,214,130);
            pDraw->clrText = (g_eQtTheme == QT_THEME_DARK) ? QtColors().crTreeText : RGB(0,0,0);
        } else if (g_eQtTheme == QT_THEME_DARK) {
            pDraw->clrText = QtColors().crTreeText;
            pDraw->clrTextBk = QtColors().crCtrlBk;
        }
        *pResult = CDRF_DODEFAULT;
        return;
    }
}

// 树↔窗口列表竖向分隔条窗口过程：上下拖动改窗口列表高度（列表在下方：上拖=列表增高、
// 分隔条跟手上移；下拖相反），抬手持久化 2026.10.27；v1.0.103 修拖动方向（原 +iDelta
// 使条与光标反向——几何 LayoutIconPanel：条 y=树底−列表高−条高，列表高增→条上移）2026.11.04
LRESULT CALLBACK CQuickToolDlg::TreeVSplitterProc(HWND a_hWnd, UINT a_uMsg, WPARAM a_wParam, LPARAM a_lParam) {
    CQuickToolDlg* pOwner = (CQuickToolDlg*)::GetWindowLongPtr(a_hWnd, GWLP_USERDATA);
    if (a_uMsg == WM_LBUTTONDOWN) {
        CPoint pnt((short)LOWORD(a_lParam), (short)HIWORD(a_lParam));
        if (pOwner && pOwner->m_rcVSplitArrow.PtInRect(pnt)) {
            pOwner->ToggleWndListCollapsed();       // 箭头点击：折叠列表（画向下箭头时）/还原列表（画向上箭头时）2026.11.22
            return 0;
        }
        if (pOwner && !pOwner->m_bWndListCollapsed) {
            pOwner->m_bVSplitDrag = TRUE;
            ::ClientToScreen(a_hWnd, &pnt);         // 按下点转屏幕坐标作帧间位移基准
            pOwner->m_pntVSplitLast = pnt;
            ::SetCapture(a_hWnd);
        }
        return 0;
    }
    if (a_uMsg == WM_MOUSEMOVE) {
        if (pOwner && pOwner->m_bVSplitDrag && ::GetCapture() == a_hWnd) {
            // 捕获期间消息坐标相对分隔条客户区（4 像素高），转屏幕取帧间位移即可
            CPoint pntCurr((short)LOWORD(a_lParam), (short)HIWORD(a_lParam));
            ::ClientToScreen(a_hWnd, &pntCurr);
            int iDelta = pntCurr.y - pOwner->m_pntVSplitLast.y;
            pOwner->m_pntVSplitLast = pntCurr;
            if (iDelta == 0) return 0;
            int iNew = pOwner->m_iWndListHeight - iDelta;   // 上拖(iDelta<0)=列表增高条跟手上移；下拖相反（v1.0.103 修反向）
            if (iNew < QT_WNDLIST_MIN_H) iNew = QT_WNDLIST_MIN_H;
            if (iNew != pOwner->m_iWndListHeight) {
                pOwner->m_iWndListHeight = iNew;
                pOwner->LayoutIconPanel();          // 上限（给树留最小高度）由布局夹取
            }
            return 0;
        }
        // 箭头悬停高亮（进入/离开命中区各重绘一次；折叠还原把手悬停同路径）2026.11.22
        if (pOwner && !pOwner->m_bVSplitDrag) {
            CPoint pnt((short)LOWORD(a_lParam), (short)HIWORD(a_lParam));
            BOOL bHover = pOwner->m_rcVSplitArrow.PtInRect(pnt) ? TRUE : FALSE;
            if (bHover != pOwner->m_bVSplitArrowHover) {
                pOwner->m_bVSplitArrowHover = bHover;
                ::InvalidateRect(a_hWnd, NULL, FALSE);
            }
            if (!pOwner->m_bVSplitTrackLeave) {
                TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, a_hWnd, 0 };
                if (::TrackMouseEvent(&tme)) pOwner->m_bVSplitTrackLeave = TRUE;
            }
        }
        return 0;
    }
    if (a_uMsg == WM_MOUSELEAVE) {
        if (pOwner && pOwner->m_bVSplitArrowHover) {
            pOwner->m_bVSplitArrowHover = FALSE;
            ::InvalidateRect(a_hWnd, NULL, FALSE);
        }
        if (pOwner) pOwner->m_bVSplitTrackLeave = FALSE;
        return 0;
    }
    if (a_uMsg == WM_LBUTTONUP) {
        if (pOwner && pOwner->m_bVSplitDrag) {
            pOwner->m_bVSplitDrag = FALSE;
            if (::GetCapture() == a_hWnd) ::ReleaseCapture();
            pOwner->SaveWndListHeight();
        }
        return 0;
    }
    if (a_uMsg == WM_PAINT) {
        // 分隔条自绘底色随主题（同图标区分隔条做法）2026.10.27；中央箭头按钮：
        // 展开态=分隔条中央向下箭头（点击折叠列表）；折叠态=还原把手画边框按钮+
        // 居中向上箭头（整条可点，点击还原列表）2026.11.22/23
        PAINTSTRUCT ps;
        HDC hDC = ::BeginPaint(a_hWnd, &ps);
        RECT rc;
        ::GetClientRect(a_hWnd, &rc);
        HBRUSH hBr = ::CreateSolidBrush(QtColors().crSplit);
        if (hBr) {
            ::FillRect(hDC, &rc, hBr);
            ::DeleteObject(hBr);
        }
        if (pOwner) {
            CPoint pntCenter((rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2);
            BOOL bUp = pOwner->m_bWndListCollapsed;         // 折叠态把手画向上箭头，展开画向下
            CRect rcBtn;
            if (bUp) {
                // 折叠态：还原把手=完整按钮（内缩 1px 边框+按钮底），视觉上明确是可点入口 2026.11.23
                rcBtn = CRect(rc.left + 1, rc.top + 1, rc.right - 1, rc.bottom - 1);
                HBRUSH hBrFace = ::CreateSolidBrush(pOwner->m_bVSplitArrowHover ? QtColors().crIconHot : QtColors().crCtrlBk);
                if (hBrFace) {
                    ::FillRect(hDC, rcBtn, hBrFace);
                    ::DeleteObject(hBrFace);
                }
                ::FrameRect(hDC, rcBtn, (HBRUSH)::GetStockObject(GRAY_BRUSH));
                pntCenter = CPoint((rcBtn.left + rcBtn.right) / 2, (rcBtn.top + rcBtn.bottom) / 2);
            } else {
                CRect rcHit = pOwner->m_rcVSplitArrow;
                if (pOwner->m_rcVSplitArrow.IsRectEmpty()) {// 布局前首绘：按当前客户区现算命中区
                    rcHit = CRect(pntCenter.x - QT_VSPLIT_ARROW_HALF_W, rc.top,
                        pntCenter.x + QT_VSPLIT_ARROW_HALF_W, rc.bottom);
                }
                rcBtn = rcHit;
                if (pOwner->m_bVSplitArrowHover) {          // 展开态悬停淡高亮底（双主题各配色）
                    HBRUSH hBrHot = ::CreateSolidBrush(QtColors().crIconHot);
                    if (hBrHot) {
                        ::FillRect(hDC, rcBtn, hBrHot);
                        ::DeleteObject(hBrHot);
                    }
                }
            }
            POINT aPts[3] = {
                { pntCenter.x - QT_VSPLIT_ARROW_HALF_W / 2, pntCenter.y + (bUp ? 0 : -1) },
                { pntCenter.x + QT_VSPLIT_ARROW_HALF_W / 2, pntCenter.y + (bUp ? 0 : -1) },
                { pntCenter.x, pntCenter.y + (bUp ? -2 : 2) },
            };
            HPEN hPen = ::CreatePen(PS_SOLID, 1, QtColors().crAboutText);
            if (hPen) {
                HPEN hPenOld = (HPEN)::SelectObject(hDC, hPen);
                HBRUSH hBrOld = (HBRUSH)::SelectObject(hDC, ::GetStockObject(NULL_BRUSH));
                ::Polygon(hDC, aPts, 3);
                ::SelectObject(hDC, hPenOld);
                ::SelectObject(hDC, hBrOld);
                ::DeleteObject(hPen);
            }
        }
        ::EndPaint(a_hWnd, &ps);
        return 0;
    }
    if (a_uMsg == WM_SETCURSOR) {
        // 折叠态还原把手=整条按钮光标（点击语义）；展开态仅箭头命中区用普通箭头，其余上下缩放 2026.11.22/23
        DWORD dwPos = ::GetMessagePos();
        CPoint pnt((short)LOWORD(dwPos), (short)HIWORD(dwPos));
        ::ScreenToClient(a_hWnd, &pnt);
        if (pOwner && pOwner->m_rcVSplitArrow.PtInRect(pnt))
            ::SetCursor(LoadCursor(NULL, IDC_ARROW));
        else
            ::SetCursor(LoadCursor(NULL, IDC_SIZENS));
        return TRUE;
    }
    return ::DefWindowProc(a_hWnd, a_uMsg, a_wParam, a_lParam);
}

// 创建树下方窗口列表与竖向分隔条 2026.10.27
void CQuickToolDlg::InitWndList() {
    if (m_hVSplitter == NULL) {
        WNDCLASSEX wc = {0};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = TreeVSplitterProc;
        wc.hInstance = AfxGetInstanceHandle();
        wc.lpszClassName = QT_TREEVSPLIT_CLASS;
        wc.hCursor = LoadCursor(NULL, IDC_SIZENS);
        if (!::GetClassInfoEx(AfxGetInstanceHandle(), QT_TREEVSPLIT_CLASS, &wc)) {
            ::RegisterClassEx(&wc);
        }
        m_hVSplitter = ::CreateWindowEx(0, QT_TREEVSPLIT_CLASS, _T(""), WS_CHILD | WS_VISIBLE,
            0, 0, 10, QT_VSPLIT_H, m_hWnd, NULL, AfxGetInstanceHandle(), NULL);
        ::SetWindowLongPtr(m_hVSplitter, GWLP_USERDATA, (LONG_PTR)this);
    }
    if (m_wndList.GetSafeHwnd() == NULL) {
        // 单列报告视图无表头；SHAREIMAGELISTS：图像列表归我们所有，防控件代删
        DWORD dwStyle = WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS |
                        LVS_NOCOLUMNHEADER | LVS_SHAREIMAGELISTS | WS_BORDER | WS_TABSTOP;
        if (m_wndList.Create(dwStyle, CRect(0, 0, 10, 10), this, 30001)) {
            m_wndList.SetOwner(this);
            m_wndList.Init();
            m_wndList.Refresh();
        }
    }
}

// 保存窗口列表高度+折叠态 2026.10.27/11.22
void CQuickToolDlg::SaveWndListHeight() {
    CIniFile iniFile;
    iniFile.Load(GetAppExePath() + _T("Config.ini"));
    iniFile.SetVarInt(_T("General"), _T("WndListHeight"), m_iWndListHeight);
    iniFile.SetVarInt(_T("General"), _T("WndListCollapsed"), m_bWndListCollapsed ? 1 : 0);
    iniFile.Save();
}

// 切换窗口列表折叠态（分隔条箭头点击入口）2026.11.22：折叠=列表+分隔条隐藏、
// 恢复把手贴树底（画向上箭头），还原时回原高度并重启周期刷新；状态持久化落盘
void CQuickToolDlg::ToggleWndListCollapsed() {
    m_bWndListCollapsed = !m_bWndListCollapsed;
    SaveWndListHeight();
    LayoutIconPanel();      // 重排树/分隔条/列表（折叠态布局见 LayoutIconPanel 分支）
}

// 初始化图标区控件（2026.10.26 起按分组动态创建列表，模板控件已移除）2026.10.20
void CQuickToolDlg::InitIconPanel(){
    // 分组条 11pt 名称字体（分组条窗口过程绘制取用，主对话框统一持有）2026.10.26
    if(!m_ftGroupBar.GetSafeHandle()){
        NONCLIENTMETRICS ncm={0};
        ncm.cbSize=sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
        LOGFONT lf=ncm.lfMessageFont;
        CClientDC dc(this);
        lf.lfHeight=-MulDiv(11,dc.GetDeviceCaps(LOGPIXELSY),72);    // 11pt
        m_ftGroupBar.CreateFontIndirect(&lf);
    }

    // 读取保存的宽度
    CIniFile iniFile;
    if(iniFile.Load(GetAppExePath()+_T("Config.ini"))){
        m_iIconWidth=iniFile.GetInt(ICON_INI_SECTION,_T("PanelWidth"),ICON_PANEL_DEF_WIDTH);
    }
    if(m_iIconWidth<ICON_PANEL_MIN_WIDTH) m_iIconWidth=ICON_PANEL_MIN_WIDTH;
    m_bIconRight=FALSE;

    // 创建 3 像素分隔条（图标区↔树，拖动改图标区宽度）
    if(m_hSplitter==NULL){
        WNDCLASSEX wc={0};
        wc.cbSize=sizeof(wc);
        wc.lpfnWndProc=IconSplitterProc;
        wc.hInstance=AfxGetInstanceHandle();
        wc.lpszClassName=ICON_SPLITTER_CLASS;
        wc.hCursor=LoadCursor(NULL,IDC_SIZEWE);
        if(!::GetClassInfoEx(AfxGetInstanceHandle(),ICON_SPLITTER_CLASS,&wc)){
            ::RegisterClassEx(&wc);
        }
        m_hSplitter=::CreateWindowEx(0,ICON_SPLITTER_CLASS,_T(""),WS_CHILD|WS_VISIBLE,0,0,ICON_SPLITTER_WIDTH,10,m_hWnd,NULL,AfxGetInstanceHandle(),NULL);
        ::SetWindowLongPtr(m_hSplitter,GWLP_USERDATA,(LONG_PTR)this);
    }

    // 分组条窗口类（名称显示+上下拖动改组高度+右键管理）2026.10.26
    {
        WNDCLASSEX wcBar={0};
        wcBar.cbSize=sizeof(wcBar);
        wcBar.lpfnWndProc=GroupBarProc;
        wcBar.hInstance=AfxGetInstanceHandle();
        wcBar.lpszClassName=QT_GROUPBAR_CLASS;
        wcBar.hCursor=LoadCursor(NULL,IDC_SIZENS);      // 上下拖动改高度
        wcBar.style=CS_DBLCLKS;                          // 支持双击重命名
        if(!::GetClassInfoEx(AfxGetInstanceHandle(),QT_GROUPBAR_CLASS,&wcBar)){
            ::RegisterClassEx(&wcBar);
        }
    }

    // 加载分组与图标项（每组建：列表+图像列表+OLE目标+分组条）
    LoadIconBar();

    // 树下方任务栏式窗口列表 + 竖向分隔条 2026.10.27
    InitWndList();

    // 主窗底部系统区带（托盘镜像+时钟，FR-5）2026.10.30：高度按主屏 DPI 算定一次（36
    // 逻辑像素），创建于首次布局前（贴 STATIC 类+MFC 子类化，同边条模式）
    if(m_iSysAreaH<=0){
        CClientDC dc(this);
        m_iSysAreaH=MulDiv(36,dc.GetDeviceCaps(LOGPIXELSY),72);
    }
    if(m_wndSysArea.GetSafeHwnd()==NULL) m_wndSysArea.Create(this);

    // 初始布局
    LayoutIconPanel();
}

// 窗口是否吸附在屏幕右缘（决定图标区在左还是在右）2026.10.20
BOOL CQuickToolDlg::IsStickRight(){
    CRect rcWin;
    GetWindowRect(&rcWin);
    int iScreenWidth=GetScreenWidth();
    // 收缩态窗口右缘会超出屏幕，因此用贴近期望判定
    return rcWin.right>=iScreenWidth-8;
}

// 按客户区大小摆放图标区/分隔条/树控件 2026.10.20
// 图标区缺省在左；窗口吸附到屏幕右缘时镜像：图标区在右，树控件在左
void CQuickToolDlg::LayoutIconPanel(){
    CRect rc;
    GetClientRect(rc);
    int iClientWidth=rc.Width();
    int iHeight=rc.Height();
    if(iHeight<=0 || iClientWidth<=0) return;
    m_bIconRight=IsStickRight()?TRUE:FALSE;

    // 限制宽度范围
    int iWidth=m_iIconWidth;
    if(iWidth<ICON_PANEL_MIN_WIDTH) iWidth=ICON_PANEL_MIN_WIDTH;
    if(iWidth>iClientWidth/2) iWidth=iClientWidth/2;

    int iInner=iHeight-QT_CAPTION_H-5-m_iSysAreaH;  // 顶部自绘标题栏+底部 5 像素+系统区带（FR-5）2026.10.21/10.30
    if(iInner<0) iInner=0;
    const int iTop=QT_CAPTION_H+3;      // 控件起始 y（标题栏下 3 像素）

    // 底部系统区带（整宽、贴 rcInner 底；窗口极矮时藏防重叠，FR-5.6/AC-15）2026.10.30
    if(m_wndSysArea.GetSafeHwnd()){
        if(iInner>0){
            m_wndSysArea.MoveWindow(5,iTop+iInner,iClientWidth-10,m_iSysAreaH,TRUE);
            m_wndSysArea.ShowWindow(SW_SHOW);
        } else {
            m_wndSysArea.ShowWindow(SW_HIDE);
        }
    }

    CRect rcIcons,rcSplit,rcTree;
    if(!m_bIconRight){
        // 图标区在左
        rcIcons=CRect(5,iTop,5+iWidth,iTop+iInner);
        rcSplit=CRect(5+iWidth,iTop,5+iWidth+ICON_SPLITTER_WIDTH,iTop+iInner);
        rcTree =CRect(5+iWidth+ICON_SPLITTER_WIDTH,iTop,iClientWidth-5,iTop+iInner);
    } else {
        // 图标区在右
        rcTree =CRect(5,iTop,iClientWidth-5-iWidth-ICON_SPLITTER_WIDTH,iTop+iInner);
        rcSplit=CRect(iClientWidth-5-iWidth-ICON_SPLITTER_WIDTH,iTop,iClientWidth-5-iWidth,iTop+iInner);
        rcIcons=CRect(iClientWidth-5-iWidth,iTop,iClientWidth-5,iTop+iInner);
    }
    if(rcTree.Width()<10) rcTree.right=rcTree.left+10;
    if(m_hSplitter) ::MoveWindow(m_hSplitter,rcSplit.left,rcSplit.top,rcSplit.Width(),rcSplit.Height(),TRUE);
    // 树侧纵向三分：树（上）+竖向分隔条+任务栏式窗口列表（下，高度持久化）2026.10.27
    int iListH=m_iWndListHeight;
    if(iListH<QT_WNDLIST_MIN_H) iListH=QT_WNDLIST_MIN_H;
    int iMaxList=rcTree.Height()-QT_TREE_MIN_H-QT_VSPLIT_H;   // 给树保底 QT_TREE_MIN_H
    if(iMaxList<0) iMaxList=0;
    if(iListH>iMaxList) iListH=iMaxList;
    if(rcTree.Height()<=QT_TREE_MIN_H) iListH=0;              // 窗口过小：藏列表保树
    if(m_bWndListCollapsed) iListH=0;                         // 折叠态：树填满树侧、仅底部扣还原把手 2026.11.23
    CRect rcTreeTop=rcTree,rcVS=rcTree,rcList=rcTree;
    BOOL bListOn=(iListH>0 && m_wndList.GetSafeHwnd()!=NULL);
    if(bListOn){
        rcTreeTop.bottom=rcTree.bottom-iListH-QT_VSPLIT_H;
        rcVS.top=rcTreeTop.bottom;
        rcVS.bottom=rcVS.top+QT_VSPLIT_H;
        rcList.top=rcVS.bottom;
    }
    if(m_hVSplitter){
        if(m_bWndListCollapsed){
            // 折叠态：分隔条转「还原把手」贴树底——14px 完整按钮（边框+居中向上箭头，
            // 整条可点、全把手普通箭头光标）。v1.0.140 沿用 4px sliver 且向上三角顶点
            // 被客户区裁剪=用户找不到还原入口，v1.0.141 改完整按钮 2026.11.23
            CRect rcBar=rcTree;
            rcBar.top=rcTree.bottom-QT_VSPLIT_REST_H;
            rcBar.bottom=rcTree.bottom;
            ::ShowWindow(m_hVSplitter,SW_SHOW);
            ::MoveWindow(m_hVSplitter,rcBar.left,rcBar.top,rcBar.Width(),QT_VSPLIT_REST_H,TRUE);
            m_rcVSplitArrow=CRect(0,0,rcBar.Width(),QT_VSPLIT_REST_H);      // 整条=按钮命中区 2026.11.23
            rcTreeTop.bottom=rcBar.top;     // 树底=把手上沿：树填充原列表腾出的区域 2026.11.23
        } else {
            ::ShowWindow(m_hVSplitter,bListOn?SW_SHOW:SW_HIDE);
            if(bListOn){
                ::MoveWindow(m_hVSplitter,rcVS.left,rcVS.top,rcVS.Width(),QT_VSPLIT_H,TRUE);
                m_rcVSplitArrow=CRect(rcVS.Width()/2-QT_VSPLIT_ARROW_HALF_W,0,
                    rcVS.Width()/2+QT_VSPLIT_ARROW_HALF_W,QT_VSPLIT_H);     // 命中区=分隔条客户坐标 2026.11.22
            } else {
                m_rcVSplitArrow.SetRectEmpty();                              // 列表整藏（窗口过小）：无箭头 2026.11.22
            }
        }
    }
    if(m_wndList.GetSafeHwnd()) m_wndList.ShowWindow((bListOn&&!m_bWndListCollapsed)?SW_SHOW:SW_HIDE);  // 折叠态恒藏（刷新冻结）2026.11.22
    if(bListOn && !m_bWndListCollapsed){
        m_wndList.MoveWindow(rcList);
        m_wndList.AdjustColumnWidth();
    }
    if(m_tvwFolder.GetSafeHwnd()) m_tvwFolder.MoveWindow(rcTreeTop);

    // 分组纵向堆叠（2026.10.29 v1.0.72 起每组=分组条在上+列表在下：名称栏位于本组顶部，
    // 条 N 是组 N-1 与组 N 的分界线，拖条 N 改的是上方组 N-1 的高度、被拖条 1:1 跟随光标；
    // 首组条在面板最顶部、上方无组不可拖——调整首组高度须拖第二根条）。
    // 布局归一化（2026.11.03）：保存高之和超出面板时按比例压缩各组显示高（只写 iEff 不回写
    // 保存高，拖条固化语义不变），下限 QT_GROUP_MIN_H；下限仍放不下时按序摆放放得下的组、
    // 其余组整组隐藏（条+列表 SW_HIDE、不参与命中）——任何条/列表不得越出面板底界，
    // 越界条不可达即"新增分组拖不动/看不到"根因；空间充足时维持既有行为（保存高、末组铺满）
    m_rcIconPanel=rcIcons;
    int iAvail=rcIcons.Height();
    int iGroupCount=GetIconGroupCount();
    int iLastIdx=iGroupCount-1;
    int aMap[QT_LAYOUT_MAX_GRP];            // 有效组序号→堆叠序号映射
    int aEff[QT_LAYOUT_MAX_GRP];            // 各组显示高（唯一落点 iEff，不回写保存高）
    BYTE abyHide[QT_LAYOUT_MAX_GRP];        // 整组隐藏（下限都放不下的尾部组）
    int iValid=0;
    BOOL bLastAuto=FALSE;                   // 末组保存高<=0：铺满剩余
    int iSumOther=0;                        // 非末组期望高之和
    for(int i=0;i<iGroupCount && iValid<QT_LAYOUT_MAX_GRP;i++){
        QT_ICON_GROUP* pGroup=GetIconGroup(i);
        if(!pGroup) continue;
        aMap[iValid]=i;
        aEff[iValid]=(pGroup->iHeight>0)?pGroup->iHeight:QT_GROUP_DEF_H;
        if(i==iLastIdx && pGroup->iHeight<=0) bLastAuto=TRUE;
        else if(i<iLastIdx) iSumOther+=aEff[iValid];
        abyHide[iValid]=0;
        iValid++;
    }
    int iBudget=iAvail-iValid*QT_GROUP_BAR_H;   // 列表区总预算（各组名称条占满后）
    if(iValid>0){
        BOOL bFit=bLastAuto?(iBudget-iSumOther>=QT_GROUP_MIN_H)
                           :(iSumOther+aEff[iValid-1]<=iBudget);
        if(!bFit){
            // 溢出→等比例压缩（下限 QT_GROUP_MIN_H）：累计法整分 Σcut=iOver 精确无凑整残差
            int aWantMin[QT_LAYOUT_MAX_GRP];
            int aRed[QT_LAYOUT_MAX_GRP];
            int iSumWantMin=0;
            int iSumRed=0;
            for(int k=0;k<iValid;k++){
                aWantMin[k]=(aEff[k]>QT_GROUP_MIN_H)?aEff[k]:QT_GROUP_MIN_H;
                aRed[k]=aWantMin[k]-QT_GROUP_MIN_H;
                iSumWantMin+=aWantMin[k];
                iSumRed+=aRed[k];
            }
            if(iBudget>=0 && iSumWantMin<=iBudget){
                int iOver=iSumWantMin-iBudget;
                int iAcc=0, iCutPrev=0;
                for(int k=0;k<iValid;k++){
                    if(aRed[k]>0 && iOver>0){
                        iAcc+=iOver*aRed[k];
                        int iCutNow=iAcc/iSumRed;
                        aEff[k]=aWantMin[k]-(iCutNow-iCutPrev);
                        iCutPrev=iCutNow;
                    } else {
                        aEff[k]=aWantMin[k];
                    }
                }
            } else {
                // 下限仍放不下：按序摆放放得下的组（各保下限），其余整组隐藏（越界条根除）
                int iRemainC=(iBudget>0)?iBudget:0;
                int iLastPlaced=-1;
                for(int k=0;k<iValid;k++){
                    if(iRemainC>=QT_GROUP_MIN_H){
                        aEff[k]=QT_GROUP_MIN_H;
                        iRemainC-=QT_GROUP_MIN_H;
                        iLastPlaced=k;
                    } else {
                        aEff[k]=0;
                        abyHide[k]=1;
                    }
                }
                if(iLastPlaced>=0 && iRemainC>0) aEff[iLastPlaced]+=iRemainC;   // 剩余给末个摆放组，面板不留死区
            }
        } else if(bLastAuto) {
            aEff[iValid-1]=iBudget-iSumOther;      // 充足：末组铺满（既有行为）
        }
    }
    int iY=rcIcons.top;
    int iRemain=iAvail;
    for(int k=0;k<iValid;k++){
        QT_ICON_GROUP* pGroup=GetIconGroup(aMap[k]);
        if(!pGroup) continue;
        if(abyHide[k]){
            pGroup->iEff=0;
            if(pGroup->hBar && ::IsWindowVisible(pGroup->hBar)) ::ShowWindow(pGroup->hBar,SW_HIDE);
            if(pGroup->pList && pGroup->pList->GetSafeHwnd() && pGroup->pList->IsWindowVisible()) pGroup->pList->ShowWindow(SW_HIDE);
            continue;
        }
        if(pGroup->hBar){
            ::MoveWindow(pGroup->hBar,rcIcons.left,iY,rcIcons.Width(),QT_GROUP_BAR_H,TRUE);
            if(!::IsWindowVisible(pGroup->hBar)) ::ShowWindow(pGroup->hBar,SW_SHOW);
        }
        iY+=QT_GROUP_BAR_H;                          // 先占本组顶部名称条 2026.10.29
        iRemain-=QT_GROUP_BAR_H;
        if(pGroup->pList && pGroup->pList->GetSafeHwnd()){
            pGroup->pList->MoveWindow(rcIcons.left,iY,rcIcons.Width(),aEff[k]);
            if(!pGroup->pList->IsWindowVisible()) pGroup->pList->ShowWindow(SW_SHOW);
        }
        pGroup->iEff=aEff[k];
        iY+=aEff[k];
        iRemain-=aEff[k];
        if(iRemain<0) iRemain=0;
    }
    m_iIconPanelFree=(iRemain>0)?iRemain:0;     // 底部空闲（末组拖高的增量来源）
}

// ==================== 图标区分组（结构/布局/交互/持久化）2026.10.26 ====================

// 分组数
int CQuickToolDlg::GetIconGroupCount(){
    return (int)m_aIconGroups.GetSize();
}

// 取分组（越界 NULL）
QT_ICON_GROUP* CQuickToolDlg::GetIconGroup(int a_iIdx){
    if(a_iIdx<0||a_iIdx>=GetIconGroupCount()) return NULL;
    return m_aIconGroups.GetAt(a_iIdx);         // GetAt 已是 QT_ICON_GROUP*（FR-6.12）2026.11.06
}

// 分组当前有效高度（布局结果；未布局过时为 0）
int CQuickToolDlg::GetIconGroupEffHeight(int a_iIdx){
    QT_ICON_GROUP* pGroup=GetIconGroup(a_iIdx);
    return pGroup?pGroup->iEff:0;
}

// 追加分组：建结构+全套控件（列表/图像列表/OLE目标/分组条），返回新组
QT_ICON_GROUP* CQuickToolDlg::AppendIconGroup(const CString& a_sName,int a_iHeight,const CString& a_sDir){
    QT_ICON_GROUP* pGroup=new QT_ICON_GROUP;
    pGroup->sName=a_sName.IsEmpty()?QtLS(QT_TXT_GRP_DEFAULT):a_sName;
    pGroup->iHeight=a_iHeight;
    // 组目录名：显式指定（配置/迁移）则直接信任——磁盘已存在的是本组历史目录，
    // 不得误判撞名后缀；自动生成（新建组/无配置）才净化+查重 2026.10.31
    BOOL bAutoDir=a_sDir.IsEmpty();
    pGroup->sDir=bAutoDir?QtSanitizeDirName(pGroup->sName):a_sDir;
    if(bAutoDir){
        CString sBase=pGroup->sDir;
        for(int iTry=2;;iTry++){
            BOOL bClash=FALSE;
            for(int k=0;k<GetIconGroupCount()&&!bClash;k++){
                QT_ICON_GROUP* pG=GetIconGroup(k);
                if(pG&&pG->sDir.CompareNoCase(pGroup->sDir)==0) bClash=TRUE;
            }
            if(!bClash){
                WIN32_FIND_DATA fd={0};                // 磁盘无主同名目录/文件也不占用（防误吃遗留）
                HANDLE hFind=FindFirstFile(GetIconDir()+pGroup->sDir,&fd);
                if(hFind!=INVALID_HANDLE_VALUE){
                    FindClose(hFind);
                    bClash=TRUE;
                }
            }
            if(!bClash) break;
            pGroup->sDir=Format(_T("%s_%d"),sBase,iTry);
        }
    }
    MakeSureDirectoryFileExist(GetIconDir()+pGroup->sDir+_T("\\"));   // 入列前创建组目录
    int iIdx=GetIconGroupCount();
    CreateGroupCtrl(pGroup,iIdx);
    m_aIconGroups.Add(pGroup);                  // CTypedPtrArray 直存 QT_ICON_GROUP*（FR-6.12）2026.11.06
    return pGroup;
}

// 删除分组：组目录整体进回收站（可恢复），销毁控件与结构 2026.10.26/10.31
void CQuickToolDlg::RemoveIconGroup(int a_iIdx){
    QT_ICON_GROUP* pGroup=GetIconGroup(a_iIdx);
    if(!pGroup) return;
    // 组目录整体进回收站（组内 .lnk 随目录可恢复；回收失败目录留存也无害——无主目录不会被误用）2026.10.31
    QtDeleteToRecycleBin(GetIconDir()+pGroup->sDir);
    DestroyGroupCtrl(pGroup);
    m_aIconGroups.RemoveAt(a_iIdx);
    delete pGroup;
    // 其后分组的组序整体前移（列表/拖放目标的组索引同步刷新）
    for(int i=a_iIdx;i<GetIconGroupCount();i++){
        QT_ICON_GROUP* pG=GetIconGroup(i);
        if(pG){
            if(pG->pList){
                pG->pList->SetGroupIdx(i);
                // 子控件 ID 与 CreateGroupCtrl 的 20000+组序 同步重编（否则删组后新增分组会撞 ID）2026.10.27
                if(pG->pList->GetSafeHwnd()) pG->pList->SetDlgCtrlID(20000+i);
            }
            if(pG->pDrop) pG->pDrop->SetGroupIdx(i);
            if(pG->hBar) ::SetWindowLongPtr(pG->hBar,GWL_ID,(LONG_PTR)i);
        }
    }
}

// 销毁全部分组（析构/整装重载）
void CQuickToolDlg::ClearIconGroups(){
    for(int i=0;i<GetIconGroupCount();i++){
        QT_ICON_GROUP* pGroup=GetIconGroup(i);
        if(pGroup){
            DestroyGroupCtrl(pGroup);
            delete pGroup;
        }
    }
    m_aIconGroups.RemoveAll();
}

// 建一套分组控件：列表（含自管 tooltip/紧凑间距/经典拖放）+16x16 图像列表+OLE 目标+分组条
void CQuickToolDlg::CreateGroupCtrl(QT_ICON_GROUP* a_pGroup,int a_iIdx){
    if(!a_pGroup) return;
    a_pGroup->pImgs=new CImageList;
    a_pGroup->pImgs->Create(16,16,ILC_COLOR32,5,5);
    a_pGroup->pImgs->SetBkColor(QtColors().crCtrlBk);   // 图像列表底随主题（mask 透明区填充色）2026.11.10

    a_pGroup->pList=new CMyIconListCtrl;
    a_pGroup->pList->SetOwner(this);
    a_pGroup->pList->SetGroupIdx(a_iIdx);
    // 与原模板控件同风格（LVS_ICON|AUTOARRANGE|SHOWSELALWAYS|BORDER）；SHAREIMAGELISTS：
    // 图像列表归我们所有，控件销毁不得代删，防双重销毁 2026.10.26
    DWORD dwStyle=WS_CHILD|WS_VISIBLE|LVS_ICON|LVS_AUTOARRANGE|LVS_SHOWSELALWAYS|LVS_SHAREIMAGELISTS|WS_BORDER|WS_TABSTOP;
    if(!a_pGroup->pList->Create(dwStyle,CRect(0,0,10,10),this,20000+a_iIdx)) {
        delete a_pGroup->pList;
        a_pGroup->pList=NULL;
        a_pGroup->pImgs->DeleteImageList();
        delete a_pGroup->pImgs;
        a_pGroup->pImgs=NULL;
        return;
    }
    a_pGroup->pList->SetImageList(a_pGroup->pImgs,LVSIL_NORMAL);
    // 1pt 极小字体：压缩空标签命中区，防点击串行（同原单列表方案）2026.10.20
    a_pGroup->pList->ApplyTinyFont();
    // 紧凑图标间距（16 图标 + 8 空隙）
    a_pGroup->pList->SendMessage(LVM_SETICONSPACING,0,(LPARAM)MAKELPARAM(24,24));
    // 自管 tracking tooltip（撤内建 infotip 管线防双弹，机制见 v1.0.46）2026.10.23
    a_pGroup->pList->SendMessage(LVM_FIRST+54, LVS_EX_INFOTIP, 0);
    a_pGroup->pList->ApplyTipFont();
    a_pGroup->pList->InitIconTip();
    // 列表/图像列表底色随主题（2026.11.10 修暗主题图标白底，对齐 QuickToolRust）：
    // LVM_SETBKCOLOR=视图背景/mask 透明区填充色；SETTEXTCOLOR/SETTEXTBKCOLOR=标签文字
    COLORREF crBk=QtColors().crCtrlBk;
    a_pGroup->pList->SendMessage(LVM_SETBKCOLOR,0,(LPARAM)crBk);
    COLORREF crTx=(g_eQtTheme==QT_THEME_DARK)?QtColors().crTreeText:RGB(0,0,0);
    a_pGroup->pList->SendMessage(LVM_SETTEXTCOLOR,0,(LPARAM)crTx);
    COLORREF crTextBk=(g_eQtTheme==QT_THEME_DARK)?QtColors().crCtrlBk:RGB(255,255,255);
    a_pGroup->pList->SendMessage(LVM_SETTEXTBKCOLOR,0,(LPARAM)crTextBk);
    // 经典 WM_DROPFILES 兜底（资源管理器拖入）
    a_pGroup->pList->ModifyStyleEx(0,WS_EX_ACCEPTFILES);
    // OLE 拖放目标（每组一个，放下即入该组）
    a_pGroup->pDrop=new CMyIconDropTarget;
    a_pGroup->pDrop->SetOwner(this);
    a_pGroup->pDrop->SetGroupIdx(a_iIdx);
    a_pGroup->pDrop->Register(a_pGroup->pList);
    // 提权态经典 WM_DROPFILES 兜底投递放行（v1.0.213 起进程级三链全放行，
    // 同 OnInitDialog，此处逐窗放行不再需要）

    // 分组条（名称显示+拖高度+右键管理）
    a_pGroup->hBar=::CreateWindowEx(0,QT_GROUPBAR_CLASS,_T(""),WS_CHILD|WS_VISIBLE,
        0,0,10,QT_GROUP_BAR_H,m_hWnd,(HMENU)(INT_PTR)a_iIdx,AfxGetInstanceHandle(),NULL);
    if(a_pGroup->hBar){
        ::SetWindowLongPtr(a_pGroup->hBar,GWLP_USERDATA,(LONG_PTR)this);
    }
}

// 毁一套分组控件（顺序：先撤 OLE 目标，再毁列表/图像列表/分组条）
void CQuickToolDlg::DestroyGroupCtrl(QT_ICON_GROUP* a_pGroup){
    if(!a_pGroup) return;
    if(a_pGroup->pDrop){
        a_pGroup->pDrop->Revoke();
        delete a_pGroup->pDrop;
        a_pGroup->pDrop=NULL;
    }
    if(a_pGroup->pList){
        a_pGroup->pList->DestroyTipWindow();       // 先毁自管 tooltip 窗（owner=主窗 popup 不随列表销毁，防孤儿泄漏/主窗展开复活）2026.11.17
        a_pGroup->pList->DestroyWindow();
        delete a_pGroup->pList;
        a_pGroup->pList=NULL;
    }
    if(a_pGroup->pImgs){
        a_pGroup->pImgs->DeleteImageList();
        delete a_pGroup->pImgs;
        a_pGroup->pImgs=NULL;
    }
    if(a_pGroup->hBar){
        ::DestroyWindow(a_pGroup->hBar);
        a_pGroup->hBar=NULL;
    }
}

// 拖分组条改组高度：先把各组当前有效高度固化为保存值，再调目标组高度。
// 2026.10.29 v1.0.72 起分组条=下方组的顶边兼上方组的底边（布局：条在上、列表在下），
// 拖条 N 改上方组 N-1 的高度、被拖条 1:1 跟随光标；首组条在面板顶不可拖：
// 增高（下拖）空间来源①紧邻下方组依次压缩（其余分组条保持不动）②下方组全部到底后吃底部
// 空闲（下方整块下移，末组常态路径）③收不满按能收的量收敛（条滞后光标=正常夹持）；
// 收缩（上拖）让出的空间交给紧邻下方组（其余分组条保持不动），末组下方无人接自然沉为底部空闲
void CQuickToolDlg::ResizeIconGroup(int a_iIdx,int a_iH){
    int iCount=GetIconGroupCount();
    if(a_iIdx<0||a_iIdx>=iCount) return;
    if(a_iH<QT_GROUP_MIN_H) a_iH=QT_GROUP_MIN_H;
    for(int i=0;i<iCount;i++){
        QT_ICON_GROUP* pGroup=GetIconGroup(i);
        // 固化有效高（双向，v1.0.97）：布局归一化（2026.11.03）可把保存高压缩到显示高之下
        // （iHeight>iEff），旧单向固化（仅 iHeight<iEff）留下膨胀保存高——拖动增量按保存高计算，
        // 压缩差额没"还清"前布局零变化，分组条表现为拖不动/一拖反跳；改为可见组（iEff>0）
        // 保存高统一对齐显示高，隐藏组（iEff==0 整组隐藏）保存高保留供窗口长高后恢复
        if(pGroup && pGroup->iEff>0 && pGroup->iHeight!=pGroup->iEff) pGroup->iHeight=pGroup->iEff;
    }
    QT_ICON_GROUP* pSelf=GetIconGroup(a_iIdx);
    if(!pSelf) return;
    int iExtra=a_iH-pSelf->iHeight;
    if(iExtra>0){
        for(int i=a_iIdx+1;i<iCount&&iExtra>0;i++){   // ①紧邻下方组依次压缩（保底 QT_GROUP_MIN_H）
            QT_ICON_GROUP* pBelow=GetIconGroup(i);
            if(!pBelow) continue;
            int iCan=pBelow->iHeight-QT_GROUP_MIN_H;
            if(iCan>0){
                int iTake=(iCan<iExtra)?iCan:iExtra;
                pBelow->iHeight-=iTake;
                iExtra-=iTake;
            }
        }
        if(iExtra>0){                      // ②再吃底部空闲（下方整块随之下移）
            int iFree=(m_iIconPanelFree>0)?m_iIconPanelFree:0;
            int iTake=(iFree<iExtra)?iFree:iExtra;
            iExtra-=iTake;
            m_iIconPanelFree-=iTake;
        }
        if(iExtra>0){                      // ③收不满：只增长到能收的量
            a_iH-=iExtra;
            if(a_iH<QT_GROUP_MIN_H) a_iH=QT_GROUP_MIN_H;
        }
    } else if(iExtra<0){
        int iGive=-iExtra;                 // 收缩：空间交给紧邻下方组（末组无人接→底部空闲）
        for(int i=a_iIdx+1;i<iCount&&iGive>0;i++){
            QT_ICON_GROUP* pBelow=GetIconGroup(i);
            if(!pBelow) continue;
            pBelow->iHeight+=iGive;
            iGive=0;
        }
    }
    pSelf->iHeight=a_iH;
    LayoutIconPanel();
}

// 屏幕点命中的分组（分组条或组内列表），-1 无。
// v1.0.70 缺陷①：末组分组条以下的图标面板空闲区不属于任何组（堆叠布局
// 末组铺满剩余仅在 iHeight<=0 时，保存过高度/多组时下方常有数百 px 空闲），
// 用户把图标/树节点拖往最后一个分组时大多数落在这片区域——返回末组
// 使其成为有效落点（光标反馈与松手落点随本函数自动修正）2026.10.29
int CQuickToolDlg::HitIconGroup(CPoint a_pntScreen,BOOL a_bFreeFallback){
    for(int i=0;i<GetIconGroupCount();i++){
        QT_ICON_GROUP* pGroup=GetIconGroup(i);
        if(!pGroup) continue;
        if(pGroup->hBar && !::IsWindowVisible(pGroup->hBar)) continue;   // 布局归一化整组隐藏的组不参与命中（防隐形组吃拖放落点）2026.11.03
        if(pGroup->hBar){
            CRect rcBar;
            ::GetWindowRect(pGroup->hBar,&rcBar);
            if(rcBar.PtInRect(a_pntScreen)) return i;
        }
        if(pGroup->pList && pGroup->pList->GetSafeHwnd()){
            CRect rcList;
            pGroup->pList->GetWindowRect(&rcList);
            if(rcList.PtInRect(a_pntScreen)) return i;
        }
    }
    // 未命中任何组：落在图标面板内的空闲区→认作末组（面板外/无组仍 -1）。
    // a_bFreeFallback=FALSE 关键兜底（HitIconGroupFreeArea 判空闲区用，防自合吉）；
    // m_rcIconPanel 为客户区坐标，先转坐标再判（不能拿屏幕点直接套客户矩形）
    if(a_bFreeFallback && GetIconGroupCount()>0){
        QT_ICON_GROUP* pLast=GetIconGroup(GetIconGroupCount()-1);
        if(pLast && pLast->hBar && !::IsWindowVisible(pLast->hBar)) return -1;   // 末组整组隐藏：空闲区不认作末组（落到隐形组的图标无法再取出）2026.11.03
        CPoint pntClient=a_pntScreen;
        ScreenToClient(&pntClient);
        if(m_rcIconPanel.PtInRect(pntClient)) return GetIconGroupCount()-1;
    }
    return -1;
}

// 屏幕点解析为图标拖放目标：落在某组列表内→组+组内序（命中图标=其序，空白=组尾）；
// 落在某组分组条上→该组组尾追加（条是分组的可见标识，v1.0.53 起位于各组底部，
// 只认列表矩形会漏掉"拖到分组条上"的常见落点，表现为跨组拖放失败）2026.10.27
BOOL CQuickToolDlg::ResolveIconDropTarget(CPoint a_pntScreen,int& a_riGroup,int& a_riIndex){
    for(int i=0;i<GetIconGroupCount();i++){
        QT_ICON_GROUP* pGroup=GetIconGroup(i);
        if(!pGroup||!pGroup->pList||!pGroup->pList->GetSafeHwnd()) continue;
        if(pGroup->hBar && !::IsWindowVisible(pGroup->hBar)) continue;   // 布局归一化整组隐藏的组不吃落点 2026.11.03
        CRect rcList;
        pGroup->pList->GetWindowRect(&rcList);
        if(!rcList.PtInRect(a_pntScreen)) continue;
        CPoint pntClient=a_pntScreen;
        pGroup->pList->ScreenToClient(&pntClient);
        int iIdx=pGroup->pList->IconHitTest(pntClient);
        a_riGroup=i;
        a_riIndex=(iIdx>=0)?iIdx:(int)pGroup->aLnks.GetSize();
        return TRUE;
    }
    for(int i=0;i<GetIconGroupCount();i++){
        QT_ICON_GROUP* pGroup=GetIconGroup(i);
        if(!pGroup||!pGroup->hBar) continue;
        if(!::IsWindowVisible(pGroup->hBar)) continue;                   // 布局归一化整组隐藏的组不吃落点 2026.11.03
        CRect rcBar;
        if(!::GetWindowRect(pGroup->hBar,&rcBar)) continue;
        if(rcBar.PtInRect(a_pntScreen)){
            a_riGroup=i;
            a_riIndex=(int)pGroup->aLnks.GetSize();    // 组尾追加
            return TRUE;
        }
    }
    // v1.0.70 缺陷①：未命中任何组列表/条，但落在图标面板内的空闲区→
    // 解析为末组组尾追加（与 HitIconGroup 同一兜底口径，拖动光标与
    // 松手落点共用本函数，光标反馈自动修正）2026.10.29
    if(GetIconGroupCount()>0){                          // 先转客户坐标再判面板矩形
        QT_ICON_GROUP* pLast=GetIconGroup(GetIconGroupCount()-1);
        if(pLast && pLast->hBar && !::IsWindowVisible(pLast->hBar)) return FALSE;   // 末组整组隐藏：空闲区不解析为末组 2026.11.03
        CPoint pntClient=a_pntScreen;
        ScreenToClient(&pntClient);
        if(m_rcIconPanel.PtInRect(pntClient)){
            a_riGroup=GetIconGroupCount()-1;
            a_riIndex=(int)GetIconGroup(GetIconGroupCount()-1)->aLnks.GetSize();
            return TRUE;
        }
    }
    return FALSE;
}

// 控件客户点是否落在图标面板的空闲区（v1.0.70 缺陷①，面板级 OLE 目标用）：
// a_pWnd=OLE 回调给的命中窗口（主对话框），客户点转屏幕后需未命中任何
// 组列表/分组条且在面板矩形内才算空闲区——防误吃标题栏/树区/分组区的拖放 2026.10.29
BOOL CQuickToolDlg::HitIconGroupFreeArea(CWnd* a_pWnd,CPoint a_pntClient){
    if(!a_pWnd || a_pWnd->GetSafeHwnd()!=m_hWnd) return FALSE;   // 仅认主对话框坐标
    CPoint pntScreen=a_pntClient;
    ClientToScreen(&pntScreen);
    if(HitIconGroup(pntScreen,FALSE)>=0) return FALSE;           // 命中组列表/条（关兜底判定）：非空闲区
    CPoint pntPanel=pntScreen;
    ScreenToClient(&pntPanel);
    return m_rcIconPanel.PtInRect(pntPanel);                     // 面板内无组区域= 空闲区
}

// 拖动期间整体停用/恢复全部分组列表+树的原生 tooltip 2026.10.27：原生悬停管线"只认
// 真实鼠标"，实机拖动中捕获一旦瞬断、光标正扫过任一分组的图标，该组内建 tooltip 即
// 激活并抢占鼠标捕获（v1.0.52 只掐了源列表自身，跨组拖动仍会被目标组夺走——用户报的
// "从网络组拖不到开发组"）；拖动启动时全部停用、FinishDrag 统一恢复
void CQuickToolDlg::SetAllGroupTooltips(BOOL a_bActive){
    CToolTipCtrl* pTipTree=m_tvwFolder.GetToolTips();
    if(pTipTree&&pTipTree->GetSafeHwnd()) pTipTree->Activate(a_bActive);
    for(int i=0;i<GetIconGroupCount();i++){
        QT_ICON_GROUP* pGroup=GetIconGroup(i);
        if(!pGroup||!pGroup->pList) continue;
        CToolTipCtrl* pTip=pGroup->pList->GetToolTips();
        if(pTip&&pTip->GetSafeHwnd()) pTip->Activate(a_bActive);
    }
}

// 图标快捷方式目录（exe 同目录 Icons\）2026.10.20
CString CQuickToolDlg::GetIconDir(){
    CString sDir=GetAppExePath()+ICON_DIR_NAME;
    MakeSureDirectoryFileExist(sDir);
    return sDir;
}

// 组名净化为合法目录名（替换 \\/:*?"<>|，去首尾空格与点；空→Group）2026.10.31
CString CQuickToolDlg::QtSanitizeDirName(const CString& a_sName){
    CString sOut=a_sName;
    sOut.Trim(_T(" ."));
    if(sOut.IsEmpty()) return _T("Group");
    for(int i=0;i<sOut.GetLength();i++){
        if(_tcschr(_T("\\/:*?\"<>|"),sOut[i])) sOut.SetAt(i,_T('_'));
    }
    return sOut;
}

// 组目录全路径（带尾 \\；不存在则创建）；组 sDir 空时由组名净化补齐 2026.10.31
CString CQuickToolDlg::GetGroupIconDir(int a_iGroup){
    QT_ICON_GROUP* pGroup=GetIconGroup(a_iGroup);
    if(!pGroup) return _T("");
    if(pGroup->sDir.IsEmpty()) pGroup->sDir=QtSanitizeDirName(pGroup->sName);
    CString sDir=GetIconDir()+pGroup->sDir+_T("\\");
    MakeSureDirectoryFileExist(sDir);
    return sDir;
}

// MoveFile 校验+重试（杀毒/资源管理器瞬时占用扫描；3 次×200ms）2026.10.31
BOOL CQuickToolDlg::SafeMoveFile(LPCTSTR a_lpszFrom,LPCTSTR a_lpszTo){
    for(int i=0;i<3;i++){
        if(MoveFile(a_lpszFrom,a_lpszTo)) return TRUE;
        if(i<2) Sleep(200);
    }
    return FALSE;
}

// 删除文件/目录到回收站（可恢复；替代 DeleteFile 永久删——历史上丢 .lnk 的教训）2026.10.31
BOOL CQuickToolDlg::QtDeleteToRecycleBin(LPCTSTR a_lpszPath){
    CString sPath=a_lpszPath;
    sPath+=_T('\0');                                // SHFileOperation 要求双 \0 结尾
    SHFILEOPSTRUCT fo={0};
    fo.hwnd=m_hWnd;
    fo.wFunc=FO_DELETE;
    fo.pFrom=(LPCTSTR)sPath;
    fo.fFlags=FOF_ALLOWUNDO|FOF_NOCONFIRMATION|FOF_SILENT|FOF_NOERRORUI;
    return SHFileOperation(&fo)==0;
}

// 旧结构（≤v1.0.80：Icons 根平铺全局编号 .lnk + GroupItemsN 名单映射）一次性迁入
// Icons\组目录\：严格按旧 GroupItemsN 映射搬移（原名保留，组内序号天然保序）；
// 不在任何名单的孤儿 .lnk 归第一组目录并以组内最大序号+1 命名。
// 鲁棒：首次迁移先全量备份到 Icons\~backup\（含 Config.ini 供回滚）；每次 MoveFile
// 校验重试，失败留原位——根目录仍有 .lnk 下次启动自动重试，绝不丢文件 2026.10.31
int CQuickToolDlg::MigrateFlatIcons(CStringArray& a_aDirs,CStringArray& a_aItems){
    if(a_aDirs.GetSize()<=0) return 0;
    CString sRoot=GetIconDir();

    // 枚举根目录平铺 .lnk（非递归，~backup 子目录不受影响）
    CStringArray aFiles;
    CByteArray   aMoved;
    CFileFind ff;
    BOOL bFound=ff.FindFile(sRoot+_T("*.lnk"));
    while(bFound){
        bFound=ff.FindNextFile();
        if(ff.IsDots()) continue;
        aFiles.Add(ff.GetFileName());
        aMoved.Add(0);
    }
    ff.Close();
    if(aFiles.GetSize()<=0) return 0;

    // 首次迁移全量备份（固定目录；已存在则跳过——部分失败重试不重复备份）
    CString sBak=sRoot+_T("~backup\\");
    if(!DirectoryExists(sBak)){
        MakeSureDirectoryFileExist(sBak);
        for(int k=0;k<(int)aFiles.GetSize();k++)
            CopyFile(sRoot+aFiles[k],sBak+aFiles[k],TRUE);
        CopyFile(GetAppExePath()+_T("Config.ini"),sBak+_T("Config.ini"),TRUE);
    }

    int iFail=0;
    // ① 按旧 GroupItemsN 映射搬移（原名进对应组目录，目录已由 AppendIconGroup 建好）
    for(int g=0;g<(int)a_aDirs.GetSize()&&g<(int)a_aItems.GetSize();g++){
        CString sDir=sRoot+a_aDirs[g]+_T("\\");
        CString sItem=a_aItems[g];
        int iPos=0;
        while(iPos>=0&&iPos<sItem.GetLength()){
            int iNext=sItem.Find(_T('|'),iPos);
            CString sName=(iNext<0)?sItem.Mid(iPos):sItem.Mid(iPos,iNext-iPos);
            iPos=(iNext<0)?-1:iNext+1;
            sName.Trim();
            if(sName.IsEmpty()) continue;
            for(int k=0;k<(int)aFiles.GetSize();k++){
                if(aMoved[k]) continue;
                if(aFiles[k].CompareNoCase(sName)==0){
                    if(!SafeMoveFile(sRoot+aFiles[k],sDir+aFiles[k])) iFail++;
                    aMoved[k]=1;
                    break;
                }
            }
        }
    }
    // ② 孤儿（不在任何映射）→ 第一组目录，命名=组内最大序号+1；分配时逐个跳过
    // 目标目录已存在的名字（MoveFile 拒绝覆盖已存在文件，撞名会永久失败留根）2026.10.31
    int iSeq=0;
    CFileFind ff2;
    BOOL bFound2=ff2.FindFile(sRoot+a_aDirs[0]+_T("\\*.lnk"));
    while(bFound2){
        bFound2=ff2.FindNextFile();
        if(ff2.IsDots()) continue;
        int iNum=_ttoi(ff2.GetFileName());
        if(iNum>iSeq) iSeq=iNum;
    }
    ff2.Close();
    for(int k=0;k<(int)aFiles.GetSize();k++){
        if(aMoved[k]) continue;
        CString sNewName;
        do{
            iSeq++;
            sNewName=Format(_T("%03d.lnk"),iSeq);
        }while(FileExists(sRoot+a_aDirs[0]+_T("\\")+sNewName));
        if(!SafeMoveFile(sRoot+aFiles[k],sRoot+a_aDirs[0]+_T("\\")+sNewName)) iFail++;
    }
    SaveIconGroups();       // 迁移即落盘 GroupDirN（否则重启读不到目录映射会重建出 _2 后缀目录）2026.10.31
    return iFail;
}

// 按数据数组重建分组列表项（只显示图标不显示文字，名称与路径由 Tooltip 展示）2026.10.26
void CQuickToolDlg::RebuildGroupItems(QT_ICON_GROUP* a_pGroup){
    if(!a_pGroup||!a_pGroup->pList||!a_pGroup->pList->GetSafeHwnd()) return;
    a_pGroup->pList->ResetHover();
    a_pGroup->pList->DeleteAllItems();
    for(int i=0;i<(int)a_pGroup->aLnks.GetSize();i++){
        UINT uImage=(i<(int)a_pGroup->aImgs.GetSize())?a_pGroup->aImgs[i]:0;
        LVITEM lv={0};
        lv.mask=LVIF_IMAGE;
        lv.iItem=i;
        lv.iImage=(int)uImage;
        a_pGroup->pList->InsertItem(&lv);
    }
}

// 从 Icons\组目录 加载全部图标分组 2026.10.20/10.26/10.31
// v1.0.81 目录化：分组归属唯一事实源=文件系统目录（Icons\<组目录>\*.lnk），
// 顺序=组内文件名序号；Config.ini [IconBar] 只存 GroupCount/GroupName%d/GroupHeight%d/GroupDir%d；
// 检测到 Icons 根仍平铺 .lnk（≤v1.0.80 旧结构）先 MigrateFlatIcons 迁移再加载。
// 每次调用整体重建分组控件（结构变化少、调用频度低，简单可靠优先）。
void CQuickToolDlg::LoadIconBar(){
    // 读分组定义
    CStringArray aNames;
    CUIntArray   aHeights;
    CStringArray aItems;
    CStringArray aDirs;                          // v1.0.81 组目录名 2026.10.31
    CIniFile iniFile;
    int iGroupCount=0;
    if(iniFile.Load(GetAppExePath()+_T("Config.ini"))){
        iGroupCount=iniFile.GetInt(ICON_INI_SECTION,_T("GroupCount"),0);
        if(iGroupCount<0) iGroupCount=0;
        if(iGroupCount>64) iGroupCount=64;          // 防御异常配置
        for(int i=0;i<iGroupCount;i++){
            aNames.Add(iniFile.GetStr(ICON_INI_SECTION,Format(_T("GroupName%d"),i+1),_T("")));
            aHeights.Add((UINT)iniFile.GetInt(ICON_INI_SECTION,Format(_T("GroupHeight%d"),i+1),0));
            aItems.Add(iniFile.GetStr(ICON_INI_SECTION,Format(_T("GroupItems%d"),i+1),_T("")));   // 旧键：仅作迁移映射用
            aDirs.Add(iniFile.GetStr(ICON_INI_SECTION,Format(_T("GroupDir%d"),i+1),_T("")));       // v1.0.81 组目录名
        }
    }
    if(iGroupCount<=0){
        // 无分组配置（老版本首次升级）：单个默认分组，高度<=0=铺满
        iGroupCount=1;
        aNames.Add(QtLS(QT_TXT_GRP_DEFAULT));
        aHeights.Add(0);
        aItems.Add(_T(""));
        aDirs.Add(_T(""));
    }

    // 整体重建分组控件（清空旧结构）
    ClearIconGroups();

    // 建组（名称空则用"分组N"占位）；目录名去重后的实际值回填（迁移映射用）2026.10.31
    BOOL bDirMissing=FALSE;
    for(int i=0;i<iGroupCount;i++){
        CString sName=aNames[i];
        if(sName.IsEmpty()) sName=Format(_T("%s%d"),QtLS(QT_TXT_GRP_DEFAULT),i+1);
        if(aDirs[i].IsEmpty()) bDirMissing=TRUE;    // 配置缺 GroupDirN（含无根 .lnk 的旧库）：定名后须落盘
        QT_ICON_GROUP* pGroup=AppendIconGroup(sName,(int)aHeights[i],aDirs[i]);
        aDirs[i]=pGroup->sDir;
    }

    // 旧结构迁移：Icons 根仍平铺 .lnk（≤v1.0.80）→ 按旧 GroupItemsN 映射搬入组目录
    // （内部全量备份+逐文件校验重试，失败留原位下次启动自动重试，不丢文件）2026.10.31
    MigrateFlatIcons(aDirs,aItems);
    if(bDirMissing) SaveIconGroups();     // 无迁移动作时也把定好的目录名落盘（防重启重建后缀目录）

    // 组内加载：各组目录枚举 .lnk 按文件名升序（组内序号即顺序；残留 __tmp_ 前缀排最前也不丢）2026.10.31
    for(int g=0;g<GetIconGroupCount();g++){
        CString sDir=GetGroupIconDir(g);
        CStringArray aFiles;
        CFileFind ff;
        BOOL bFound=ff.FindFile(sDir+_T("*.lnk"));
        while(bFound){
            bFound=ff.FindNextFile();
            if(ff.IsDots()) continue;
            aFiles.Add(ff.GetFileName());
        }
        ff.Close();
        for(int i=1;i<aFiles.GetSize();i++){        // 插入排序按文件名升序
            CString sKey=aFiles[i];
            int j=i-1;
            while(j>=0&&aFiles[j].CompareNoCase(sKey)>0){
                aFiles[j+1]=aFiles[j];
                j--;
            }
            aFiles[j+1]=sKey;
        }
        for(int k=0;k<aFiles.GetSize();k++) AddIconItem(g,sDir+aFiles[k]);
    }

    // 重建各分组列表
    for(int g=0;g<GetIconGroupCount();g++){
        QT_ICON_GROUP* pGroup=GetIconGroup(g);
        if(!pGroup) continue;
        RebuildGroupItems(pGroup);
        if(pGroup->pList&&pGroup->pList->GetSafeHwnd()) pGroup->pList->Arrange(LVA_ALIGNTOP);
    }
    LayoutIconPanel();
}

// 组内添加一个图标项（a_sLnkPath 为 .lnk 文件路径）2026.10.20/10.26
// 图标不带"快捷方式"小箭头：SHGetFileInfo 直接取 lnk 图标会被系统叠加箭头标识，
// 故改为解析 lnk 的图标位置（尊重"更改图标"自定义；未自定义则用目标文件图标），
// 再按图标索引从原图标源提取干净图标 2026.10.21
void CQuickToolDlg::AddIconItem(int a_iGroup,const CString& a_sLnkPath){
    QT_ICON_GROUP* pGroup=GetIconGroup(a_iGroup);
    if(!pGroup) return;
    HICON hIcon=NULL;
    CString sIconPath;
    int iIconIndex=0;
    if(GetShortcutIconLocation(a_sLnkPath,sIconPath,iIconIndex)){
        hIcon=ExtractOneIcon(sIconPath,iIconIndex);
    }
    if(!hIcon){
        // 解析失败退回系统方式（带箭头总比空图标好）2026.10.21
        SHFILEINFO sfi={0};
        if(SHGetFileInfo(a_sLnkPath,0,&sfi,sizeof(sfi),SHGFI_ICON|SHGFI_SMALLICON)){
            hIcon=sfi.hIcon;
        }
    }
    UINT uImage=0;
    if(hIcon){
        hIcon=QtEnsureIconAlpha(hIcon);           // 伪 32bpp（Alpha 全 0）修复，防 32bpp 列表下图标消失 2026.11.10
        uImage=(UINT)(INT_PTR)pGroup->pImgs->Add(hIcon);
        DestroyIcon(hIcon);
    }
    pGroup->aLnks.Add(a_sLnkPath);
    pGroup->aImgs.Add(uImage);
}

// 取快捷方式的图标位置（文件路径+索引）：优先 lnk 自定义图标，
// 未设置则回退到目标路径（系统对 lnk 默认显示目标图标）2026.10.21
BOOL CQuickToolDlg::GetShortcutIconLocation(const CString& a_sLnkPath,CString& a_sIconPath,int& a_iIconIndex){
    BOOL bGot=FALSE;
    IShellLink* psl=NULL;
    HRESULT hr=CoCreateInstance(CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,IID_IShellLink,(LPVOID*)&psl);
    if(SUCCEEDED(hr)){
        IPersistFile* ppf=NULL;
        if(SUCCEEDED(psl->QueryInterface(IID_IPersistFile,(LPVOID*)&ppf))){
            USES_CONVERSION;
            if(SUCCEEDED(ppf->Load(T2COLE(a_sLnkPath),STGM_READ))){
                TCHAR szIcon[MAX_PATH]={0};
                int iId=0;
                if(SUCCEEDED(psl->GetIconLocation(szIcon,MAX_PATH,&iId)) && szIcon[0]!=_T('\0')){
                    a_sIconPath=szIcon;
                    a_iIconIndex=iId;
                    bGot=TRUE;
                }else{
                    // lnk 未自定义图标：默认显示目标文件图标（无箭头）
                    a_sIconPath=GetShortcutTargetPath(a_sLnkPath);
                    a_iIconIndex=0;
                    bGot=!a_sIconPath.IsEmpty();
                }
            }
            ppf->Release();
        }
        psl->Release();
    }
    return bGot;
}

// 从指定文件提取第 a_iIconIndex 个小图标（独立句柄，调用方 DestroyIcon）2026.10.21
HICON CQuickToolDlg::ExtractOneIcon(const CString& a_sFile,int a_iIconIndex){
    if(a_sFile.IsEmpty()) return NULL;
    HICON hIcon=NULL;
    // 正序号取第 a_iIconIndex 个小图标（2026.11.10）：原「负序号」是 ExtractIconEx 的
    // 探测总数模式——不填充句柄，永远落到下方大图标 fallback；而大图标（32x32）在
    // 16x16 图像列表缩放时真 Alpha 图标（如记事本）的透明角被混入白底，即用户所见
    // 「记事本图标背景白色、计算器正常」（计算器为满矩形 α255 图标对缩放不敏感）
    ExtractIconEx(a_sFile,a_iIconIndex,NULL,&hIcon,1);
    if(!hIcon){
        // 该索引没有小图标则取大图标缩用
        HICON hLarge=NULL;
        ExtractIconEx(a_sFile,a_iIconIndex,&hLarge,NULL,1);
        if(hLarge){
            hIcon=hLarge;       // 大图标直接用（显示时列表自缩放）
        }
    }
    return hIcon;
}

// 删除一个图标项（默认同时删除 .lnk；a_bDeleteFile=FALSE 仅收列表——文件已另行移动）
// 2026.10.20/10.26/10.27
void CQuickToolDlg::RemoveIconItem(int a_iGroup,int a_iIndex,BOOL a_bDeleteFile){
    QT_ICON_GROUP* pGroup=GetIconGroup(a_iGroup);
    if(!pGroup) return;
    if(a_iIndex<0||a_iIndex>=pGroup->aLnks.GetSize()) return;
    if(a_bDeleteFile) QtDeleteToRecycleBin(pGroup->aLnks[a_iIndex]);   // 回收站可恢复 2026.10.31
    pGroup->aLnks.RemoveAt(a_iIndex);
    pGroup->aImgs.RemoveAt(a_iIndex);
    RebuildGroupItems(pGroup);
    if(pGroup->pList&&pGroup->pList->GetSafeHwnd()) pGroup->pList->Arrange(LVA_ALIGNTOP);
    SaveIconSort();
}

// 处理拖到分组的文件（非快捷方式自动转换为快捷方式，保留原图标）2026.10.20/10.26
// a_iIndex=-1 组尾追加（原行为，既有调用不动）；有效值=组内指定位插入（FR-1 窗口
// 列表拖出落点序，2026.10.30）
void CQuickToolDlg::AddIconFromDrop(CStringArray& a_aFiles,int a_iGroup,int a_iIndex){
    if(GetIconGroupCount()<=0) return;
    if(a_iGroup<0||a_iGroup>=GetIconGroupCount()) a_iGroup=GetIconGroupCount()-1;   // 无效组→末组
    QT_ICON_GROUP* pTarget=GetIconGroup(a_iGroup);
    if(!pTarget) return;
    BOOL bAdded=FALSE;
    CString sDir=GetGroupIconDir(a_iGroup);       // v1.0.81 落到目标组目录（带尾 \）2026.10.31
    // 既有图标目标路径先批量解析成集合（每个 .lnk 只解析一次），查重在集合上比对——
    // 原双重循环内对全组逐图标现场 CoCreateInstance+Load，拖 N 个文件即 N×全组图标次
    // 同步 COM 往返全在 UI 线程（冻结根因，FR-6.9）2026.11.06
    CStringArray aExistTargets;
    CStringArray aExistGroups;                  // 既有目标所在分组名（查重命中反馈定位用）
    for(int g=0;g<GetIconGroupCount();g++){
        QT_ICON_GROUP* pGroup=GetIconGroup(g);
        if(!pGroup) continue;
        for(int k=0;k<pGroup->aLnks.GetSize();k++){
            aExistTargets.Add(GetShortcutTargetPath(pGroup->aLnks[k]));
            aExistGroups.Add(pGroup->sName);
        }
    }
    int iDupCount=0;                            // 查重跳过计数
    CString sDupGroup;                          // 首个命中目标所在分组名（空=未命中）
    for(int i=0;i<a_aFiles.GetSize();i++){
        CString sFile=a_aFiles[i];

        // 忽略已存在的同目标图标项（跨全部分组查重，集合比对）
        CString sNewTarget=GetShortcutTargetPath(sFile);
        BOOL bExist=FALSE;
        for(int j=0;j<aExistTargets.GetSize();j++){
            if(aExistTargets[j].CompareNoCase(sNewTarget)==0){
                bExist=TRUE;
                if(sDupGroup.IsEmpty()) sDupGroup=aExistGroups[j];
                break;
            }
        }
        if(bExist){ iDupCount++; continue; }

        CString sLnkPath;
        if(sFile.Right(4).CompareNoCase(_T(".lnk"))==0){
            // 已是快捷方式：复制过来（保留原有图标）；组目录内同名已存在则加 _2/_3 后缀，
            // 禁止覆盖（CopyFile 第三参 FALSE=允许覆盖，会无声丢掉既有 .lnk）2026.10.31
            CString sName=GetFileNameExtend(sFile,false);
            if(sName.IsEmpty()) sName=GetFileName(sFile);
            CString sLnkName=sName+_T(".lnk");
            for(int iTry=2;FileExists(sDir+sLnkName);iTry++)
                sLnkName=Format(_T("%s_%d.lnk"),sName,iTry);
            sLnkPath=sDir+sLnkName;
            // 已有 .lnk 也走 CreateShortcut：补填起始位置=目标所在目录（v1.0.194 用户需求；
            // 解析失败内部回退直接复制保留原字段，命名去重逻辑不受影响）2026.12.08
            if(!CreateShortcut(sFile,sLnkPath)) continue;
        } else if(FileExists(sFile)||DirectoryExists(sFile)){
            // 非快捷方式：自动创建快捷方式（图标与原文件一致）
            CString sName=GetFileNameExtend(sFile,false);
            if(sName.IsEmpty()) sName=GetFileName(sFile);
            sLnkPath=sDir+sName+_T(".lnk");
            if(!CreateShortcut(sFile,sLnkPath)) continue;
        } else {
            continue;
        }
        AddIconItem(a_iGroup,sLnkPath);
        if(a_iIndex>=0&&a_iIndex<(int)pTarget->aLnks.GetSize()-1){
            // 尾追项挪到指定位（数据数组换位，显示由 RebuildGroupItems 重建）2026.10.30
            CString sLnkTmp=pTarget->aLnks[(int)pTarget->aLnks.GetSize()-1];
            UINT uImgTmp=pTarget->aImgs[(int)pTarget->aImgs.GetSize()-1];
            pTarget->aLnks.RemoveAt((int)pTarget->aLnks.GetSize()-1);
            pTarget->aImgs.RemoveAt((int)pTarget->aImgs.GetSize()-1);
            pTarget->aLnks.InsertAt(a_iIndex,sLnkTmp);
            pTarget->aImgs.InsertAt(a_iIndex,(UINT)uImgTmp);
            a_iIndex++;                            // 多文件连拖顺延（本次仅单文件路径用）
        }
        aExistTargets.Add(sNewTarget);              // 已落地项入查重集合（同批再拖同目标只留首份，语义同原逐图标实时查重）
        bAdded=TRUE;
    }
    if(bAdded){
        RebuildGroupItems(pTarget);
        if(pTarget->pList&&pTarget->pList->GetSafeHwnd()) pTarget->pList->Arrange(LVA_ALIGNTOP);
        SaveIconSort();
    } else if(iDupCount==a_aFiles.GetSize()&&!sDupGroup.IsEmpty()){
        // 整批拖入全部因目标已存在被查重跳过：给可见反馈（原为静默 continue，
        // 用户完全无感知，视作"拖动无效"——2026.11.17 树拖入 VS2015.lnk 报障）。
        // 部分跳过（既有新增又有重复）不打扰，界面已见新增即自明
        AfxMessageBox(Format(QtLS(QT_TXT_MSG_ICON_DUP),(LPCTSTR)sDupGroup),MB_ICONINFORMATION);
    }
}

// 树节点拖放到分组：复用外部文件拖入逻辑（.lnk 复制/普通文件自动建快捷方式+目标去重）2026.10.26
void CQuickToolDlg::AddTreeItemToIconBar(CString a_sFilePath,int a_iGroup){
    if(a_sFilePath.IsEmpty()) return;
    CStringArray aFiles;
    aFiles.Add(a_sFilePath);
    AddIconFromDrop(aFiles,a_iGroup);
}

// 按当前内存分组归属+顺序落盘（v1.0.81 组目录结构：每组目录内 001.lnk 起独立编号）
// 阶段①归位+临时名（文件不在本组目录也在此步直接移入）→ 阶段②组内重编号。
// 鲁棒：每次 MoveFile 校验+重试；失败保持原名（跨组失败项留原目录原路径=回滚到移动前，
// 重启即回原组）或 __tmp 名（重启仍被加载，字典序排最前）——内存路径恒指向真实文件，
// 任何失败不丢数据；失败项汇总提示用户 2026.10.31
void CQuickToolDlg::SaveIconSort(){
    int iFailTotal=0;
    // 阶段①：全部 → 本组目录内临时名 __tmp_组_序.lnk
    for(int g=0;g<GetIconGroupCount();g++){
        QT_ICON_GROUP* pGroup=GetIconGroup(g);
        if(!pGroup) continue;
        CString sDir=GetGroupIconDir(g);
        for(int i=0;i<pGroup->aLnks.GetSize();i++){
            CString sTmp=sDir+Format(_T("__tmp_%02d_%03d.lnk"),g,i);
            if(SafeMoveFile(pGroup->aLnks[i],sTmp)) pGroup->aLnks[i]=sTmp;
            else iFailTotal++;                       // 归位/改名失败：留原目录原名（内存路径不变仍真实）
        }
    }
    // 阶段②：组内重编号 001..N（跳过失败项仍占用的名字，避免互撞）
    for(int g=0;g<GetIconGroupCount();g++){
        QT_ICON_GROUP* pGroup=GetIconGroup(g);
        if(!pGroup) continue;
        CString sDir=GetGroupIconDir(g);
        CStringArray aHeld;                          // 失败项仍占用的文件名
        for(int i=0;i<pGroup->aLnks.GetSize();i++){
            CString sName=GetFileName(pGroup->aLnks[i]);
            if(sName.Left(7)!=_T("__tmp_")) aHeld.Add(sName);
        }
        int iSeq=0;
        for(int i=0;i<pGroup->aLnks.GetSize();i++){
            if(GetFileName(pGroup->aLnks[i]).Left(7)==_T("__tmp_")) continue;   // 失败项不动
            iSeq++;
            CString sNewName=Format(_T("%03d.lnk"),iSeq);
            BOOL bHeld=TRUE;
            while(bHeld){                            // 名字被失败项占用则顺延
                bHeld=FALSE;
                for(int k=0;k<(int)aHeld.GetSize();k++){
                    if(aHeld[k].CompareNoCase(sNewName)==0){
                        bHeld=TRUE;
                        iSeq++;
                        sNewName=Format(_T("%03d.lnk"),iSeq);
                        break;
                    }
                }
            }
            CString sNew=sDir+sNewName;
            if(SafeMoveFile(pGroup->aLnks[i],sNew)) pGroup->aLnks[i]=sNew;
            else iFailTotal++;                       // 留 __tmp 名：重启仍加载（排最前），不丢
        }
    }
    SaveIconGroups();
    if(iFailTotal>0) AfxMessageBox(Format(QtLS(QT_TXT_MSG_ICON_MOVE_FAIL),iFailTotal),MB_ICONWARNING);
}

// 分组定义持久化 Config.ini [IconBar]：GroupCount + 每组 Name/Height/Dir 2026.10.26/10.31
// v1.0.81 不再写 GroupItemsN——分组归属与顺序的唯一事实源是"组目录+文件名序号"，
// 消除清单映射与磁盘脱节的串组根源（旧键残留无害，新加载不再读取）；
// 写前滚备 Config.ini.bak（历史真实发生过整文件损坏，20261028 留档）
void CQuickToolDlg::SaveIconGroups(){
    CopyFile(GetAppExePath()+_T("Config.ini"),GetAppExePath()+_T("Config.ini.bak"),FALSE);
    CIniFile iniFile;
    iniFile.Load(GetAppExePath()+_T("Config.ini"));
    int iCount=GetIconGroupCount();
    iniFile.SetVarInt(ICON_INI_SECTION,_T("GroupCount"),iCount);
    for(int i=0;i<iCount;i++){
        QT_ICON_GROUP* pGroup=GetIconGroup(i);
        if(!pGroup) continue;
        if(pGroup->sDir.IsEmpty()) pGroup->sDir=QtSanitizeDirName(pGroup->sName);
        iniFile.SetVarStr(ICON_INI_SECTION,Format(_T("GroupName%d"),i+1),pGroup->sName);
        iniFile.SetVarInt(ICON_INI_SECTION,Format(_T("GroupHeight%d"),i+1),pGroup->iHeight);
        iniFile.SetVarStr(ICON_INI_SECTION,Format(_T("GroupDir%d"),i+1),pGroup->sDir);
    }
    iniFile.Save();
}

// 图标项换位（组内换序/跨组移动；跨组时图标经 HICON 迁入目标组图像列表）2026.10.20/10.26
void CQuickToolDlg::MoveIconItem(int a_iFromGroup,int a_iFrom,int a_iToGroup,int a_iTo){
    QT_ICON_GROUP* pFrom=GetIconGroup(a_iFromGroup);
    QT_ICON_GROUP* pTo=GetIconGroup(a_iToGroup);
    if(!pFrom||!pTo) return;
    if(a_iFrom<0||a_iFrom>=pFrom->aLnks.GetSize()) return;
    if(a_iTo<0||a_iTo>pTo->aLnks.GetSize()) return;     // 目标序允许=组尾追加

    // 跨组：图像索引分属两个图像列表，经 HICON 迁移（Extract 后 Add，索引重算）
    UINT uImg=pFrom->aImgs[a_iFrom];
    if(a_iFromGroup!=a_iToGroup){
        HICON hIcon=pFrom->pImgs->ExtractIcon((int)uImg);
        if(hIcon){
            uImg=(UINT)(INT_PTR)pTo->pImgs->Add(QtEnsureIconAlpha(hIcon));   // 伪 32bpp Alpha 修复 2026.11.10
            DestroyIcon(hIcon);
        } else {
            uImg=0;
        }
    }
    CString sLnk=pFrom->aLnks[a_iFrom];
    pFrom->aLnks.RemoveAt(a_iFrom);
    pFrom->aImgs.RemoveAt(a_iFrom);
    if(a_iTo>pTo->aLnks.GetSize()) a_iTo=(int)pTo->aLnks.GetSize();
    pTo->aLnks.InsertAt(a_iTo,sLnk);
    pTo->aImgs.InsertAt(a_iTo,uImg);

    RebuildGroupItems(pFrom);
    if(pFrom->pList&&pFrom->pList->GetSafeHwnd()) pFrom->pList->Arrange(LVA_ALIGNTOP);
    if(pTo!=pFrom){
        RebuildGroupItems(pTo);
        if(pTo->pList&&pTo->pList->GetSafeHwnd()) pTo->pList->Arrange(LVA_ALIGNTOP);
    }
    SaveIconSort();
}

// 运行图标项指向的程序（由 WM_ICONBAR_LAUNCH 延迟触发，wParam=组|项）2026.10.20/10.26
LRESULT CQuickToolDlg::OnIconBarLaunch(WPARAM wParam, LPARAM lParam) {
    LaunchIcon((int)HIWORD(wParam), (int)LOWORD(wParam));
    return 0;
}

// 首次显示后的树刷新（WM_QT_FIRST_REFRESH 触发）：全量 LoadFolder 逐文件提取图标，
// 量大时秒级耗时；从 WM_SHOWWINDOW 同步执行改为显示后异步补刷，启动立即可见 2026.10.28
LRESULT CQuickToolDlg::OnFirstShowRefresh(WPARAM a_wParam, LPARAM a_lParam){   // 参数补 a_ 前缀（FR-6.13）2026.11.06
    UNREFERENCED_PARAMETER(a_wParam);
    UNREFERENCED_PARAMETER(a_lParam);
    SetTimer(4,5000,NULL);      // v1.0.93 预建搜索池计时；v1.0.188 提到树刷新之前（OnRefresh 全量逐文件图标提取秒级，先挂表池就绪更早）；ID=4 按窗口分域与列表控件 QT_ICON_DRAG_TIMER 不冲突
    OnRefresh();
    return 0;
}

// Shell 钩子消息（RegisterShellHookWindow 注册后系统投递，任务栏同源）：wParam=HSHELL 事件码，
// lParam=目标窗口句柄。仅转发窗口列表做行级刷新（标题/图标变化）；窗口集增删与前台选中态
// 仍由既有 1s 快照同步负责——钩子不承担全集维护，职责单一，闲时零开销 2026.10.30
LRESULT CQuickToolDlg::OnShellHook(WPARAM a_wParam, LPARAM a_lParam) {
    if (m_wndList.GetSafeHwnd() && !m_bWndListCollapsed) m_wndList.HandleShellEvent((UINT)a_wParam, (HWND)a_lParam);  // 折叠态冻结不刷 2026.11.22
    // HSHELL_FLASH（=REDRAW|HIGHBIT）：后台窗任务栏闪灯（新消息等）→收录闪烁任务 2026.11.24
    if ((((UINT)a_wParam) & ~HSHELL_HIGHBIT)==HSHELL_REDRAW && (((UINT)a_wParam) & HSHELL_HIGHBIT))
        AddFlashTask((HWND)a_lParam);
    return 0;
}

// 运行图标项指向的程序 2026.10.20
// ===================== 显示桌面 .scf 特判（v1.0.76）2026.10.30 =====================
// 背景：.scf（Shell Command File）的注册表关联 SHCmdFile\shell\open\command = explorer.exe（无 %1、无 DDE），
// 经 ShellExecute 打开只会空启 explorer 即退（返回值还是成功，静默无效果）；而本机窗口几乎全部
// 提权运行，explorer（中完整性）压不动提权窗口（UIPI），实测连任务栏"显示桌面"按钮、Shell.Application
// 的 ToggleDesktop/MinimizeAll 都无效——shell 全套管线失效。故特判由本程序自实现：
// 本程序提权运行时高→低 IL 不受限，SC_MINIMIZE 可压全部完整性级别的窗口
struct tagEnumMinimizeCtx{
    DWORD dwSelfPid;                    // 本进程 ID（跳过自身窗口）
    CArray<HWND,HWND>* paHwnds;         // 收集被压窗口句柄（再点还原用）
};

// 枚举回调：压下一个普通应用窗口（跳过自身/属窗/工具窗/桌面与任务栏/DWM 披隐窗）。
// 用 PostMessage(SC_MINIMIZE) 异步发送：不阻塞 UI 线程（挂起窗不发消息也不卡面板）
BOOL CALLBACK QtEnumMinimizeProc(HWND hWnd,LPARAM a_lParam){
    tagEnumMinimizeCtx* pCtx=(tagEnumMinimizeCtx*)a_lParam;
    DWORD dwPid=0;
    GetWindowThreadProcessId(hWnd,&dwPid);
    if(dwPid==pCtx->dwSelfPid) return TRUE;                                 // 不动自己
    if(!IsWindowVisible(hWnd)||IsIconic(hWnd)) return TRUE;                 // 隐藏/已最小化跳过
    if(GetWindow(hWnd,GW_OWNER)) return TRUE;                               // 有属主的弹出窗不压
    if(GetWindowLongPtr(hWnd,GWL_EXSTYLE)&WS_EX_TOOLWINDOW) return TRUE;    // 工具窗不压
    TCHAR szClass[32]={0};
    GetClassName(hWnd,szClass,32);
    if(_tcsicmp(szClass,_T("Progman"))==0||_tcsicmp(szClass,_T("WorkerW"))==0||
       _tcsicmp(szClass,_T("Shell_TrayWnd"))==0) return TRUE;                // 桌面/任务栏不压
    typedef HRESULT (WINAPI*PFN_DwmGetWindowAttribute)(HWND,DWORD,PVOID,DWORD);
    static PFN_DwmGetWindowAttribute s_pfnDwm=NULL;                         // dwmapi 动态加载（系统 DLL，进程内常驻无害）
    if(!s_pfnDwm){
        HMODULE hDwm=LoadLibrary(_T("dwmapi.dll"));
        if(hDwm) s_pfnDwm=(PFN_DwmGetWindowAttribute)GetProcAddress(hDwm,"DwmGetWindowAttribute");
    }
    if(s_pfnDwm){
        BOOL bCloaked=FALSE;
        if(SUCCEEDED(s_pfnDwm(hWnd,14,&bCloaked,sizeof(bCloaked)))&&bCloaked) return TRUE;  // DWMWA_CLOAKED：披隐窗（挂起 UWP 等）不压
    }
    PostMessage(hWnd,WM_SYSCOMMAND,SC_MINIMIZE,0);
    pCtx->paHwnds->Add(hWnd);
    return TRUE;
}

// 目标是否"显示桌面".scf：扩展名 .scf 且内容 [Taskbar] Command=ToggleDesktop（GetPrivateProfileString 读 GBK/ANSI 内容的 ASCII 节键无编码问题）
BOOL CQuickToolDlg::IsToggleDesktopScf(LPCTSTR a_lpszPath){
    CString sPath=a_lpszPath;
    if(sPath.GetLength()<4||sPath.Right(4).CompareNoCase(_T(".scf"))!=0) return FALSE;
    TCHAR szCmd[64]={0};
    GetPrivateProfileString(_T("Taskbar"),_T("Command"),_T(""),szCmd,64,a_lpszPath);
    return _tcsicmp(szCmd,_T("ToggleDesktop"))==0;
}

// 自实现显示桌面：首点最小化全部普通窗口；再点还原本次压下的窗口（用户已手动还原的跳过）。
// 本程序若非提权运行，提权窗口会拒收（高→低才放行），表现退化为只压低 IL 窗口，可接受
void CQuickToolDlg::LaunchToggleDesktop(){
    if(m_bDesktopShown){
        for(int i=0;i<m_aShownDesktopHwnds.GetSize();i++){
            HWND hWnd=m_aShownDesktopHwnds[i];
            if(hWnd&&::IsWindow(hWnd)&&::IsIconic(hWnd)) ::PostMessage(hWnd,WM_SYSCOMMAND,SC_RESTORE,0);
        }
        m_aShownDesktopHwnds.RemoveAll();
        m_bDesktopShown=FALSE;
        return;
    }
    tagEnumMinimizeCtx ctx;
    ctx.dwSelfPid=GetCurrentProcessId();
    ctx.paHwnds=&m_aShownDesktopHwnds;
    m_aShownDesktopHwnds.RemoveAll();
    EnumWindows(QtEnumMinimizeProc,(LPARAM)&ctx);
    m_bDesktopShown=TRUE;
}

// 目标程序已在运行时，ShellExecute 建的新进程会把已有实例置前后退出，但该切换
// 常被系统前台锁拦截（表现为"进程在、窗口不弹"）；启动后由后台线程轮询目标
// 主窗口并强制提到前台（线程化避免主线程轮询冻结界面）2026.10.21
struct tagLaunchWatch{
    CString sTargetExe;                         // 目标 exe 文件名（小写，快照预筛）
    CString sTargetFull;                        // 目标 exe 全路径（小写，精确比对；空=按名匹配）
    CMap<DWORD,DWORD,DWORD,DWORD> mapOld;       // 启动前已存在的同名进程 ID
};

// 进程 ID→exe 全路径（全路径 pid 匹配用，2026.10.30）：OpenProcess(QUERY_LIMITED)+
// QueryFullProcessImageNameW；句柄全路径 CloseHandle；失败仅返 FALSE 不抛错
static BOOL GetProcImagePath(DWORD a_dwPid,CString& a_rsPath){
    a_rsPath.Empty();
    HANDLE hProc=::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,a_dwPid);
    if(!hProc) return FALSE;
    TCHAR szPath[MAX_PATH]={0};
    DWORD dwLen=MAX_PATH;
    BOOL bOk=::QueryFullProcessImageNameW(hProc,0,szPath,&dwLen);
    ::CloseHandle(hProc);
    if(!bOk||!szPath[0]) return FALSE;
    a_rsPath=szPath;
    a_rsPath.MakeLower();
    return TRUE;
}

// 窗口→进程 exe 全路径（T2 共享基础，2026.10.30）：GetWindowThreadProcessId→OpenProcess
// (PROCESS_QUERY_LIMITED_INFORMATION)→QueryFullProcessImageNameW；任一步失败 FALSE
// 不抛错；进程句柄全路径 CloseHandle
BOOL CQuickToolDlg::ResolveWndExePath(HWND a_hWnd,CString& a_rsExe){
    a_rsExe.Empty();
    if(!a_hWnd||!::IsWindow(a_hWnd)) return FALSE;
    DWORD dwPid=0;
    ::GetWindowThreadProcessId(a_hWnd,&dwPid);
    if(dwPid==0) return FALSE;
    HANDLE hProc=::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,dwPid);
    if(!hProc) return FALSE;
    TCHAR szPath[MAX_PATH]={0};
    DWORD dwLen=MAX_PATH;
    BOOL bOk=::QueryFullProcessImageNameW(hProc,0,szPath,&dwLen);
    ::CloseHandle(hProc);
    if(!bOk||!szPath[0]) return FALSE;
    a_rsExe=szPath;
    return TRUE;
}

// 温和安全关闭（T2 共享基础，2026.10.30）：WM_CLOSE 经 SendMessageTimeout(SMTO_ABORTIFHUNG,
// 2s)；失败（目标挂起/UIPI 拒绝）仅返 FALSE，不强杀不失响应（AC-5）
BOOL CQuickToolDlg::CloseWndSafe(HWND a_hWnd){
    if(!a_hWnd||!::IsWindow(a_hWnd)) return FALSE;
    DWORD_PTR dwRes=0;
    return ::SendMessageTimeout(a_hWnd,WM_CLOSE,0,0,SMTO_ABORTIFHUNG,2000,&dwRes)!=0;
}

// 启动并看护前台（T2 自 LaunchIcon 抽取，2026.10.30）：a_sLaunch=交给 ShellExecute 的
// 启动对象（.lnk 或 exe 全路径），a_sMatchExe=旧 pid 快照/新进程识别用的目标 exe——
// 双入参防语义漂移（经 .lnk 启动时两者不同）；工作目录取 a_sMatchExe 所在目录（与原
// LaunchIcon 行为一致）。watch 对象所有失败路径 delete 全保留（内存泄露自检）
BOOL CQuickToolDlg::LaunchExeAndWatch(const CString& a_sLaunch,const CString& a_sMatchExe){
    if(a_sLaunch.IsEmpty()) return FALSE;
    CString sWorkDir=GetFilePath(a_sMatchExe);
    // 记录启动前已存在的进程 ID 集合（按目标 exe 名匹配），用于识别新进程
    CString sTargetExe=a_sMatchExe;
    sTargetExe.MakeLower();
    int iExePos=sTargetExe.ReverseFind(_T('\\'));
    if(iExePos>=0) sTargetExe=sTargetExe.Mid(iExePos+1);
    tagLaunchWatch* pWatch=new tagLaunchWatch;
    // 全路径精确匹配（2026.10.30）：同名异径进程（本机存在多副本 HarnessAgent 并行）不应
    // 计入旧实例/新进程识别；路径不可查（权限拒）的进程回退按名匹配计入旧集合（宁可漏
    // 识别新进程被误置前，不误把并行副本当新进程拽前）
    CString sTargetFull=a_sMatchExe;
    sTargetFull.MakeLower();
    if(sTargetFull.Find(_T('\\'))<0) sTargetFull.Empty();    // 非全路径入参则退化为按名匹配
    if(!sTargetExe.IsEmpty()){
        HANDLE hSnap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        if(hSnap!=INVALID_HANDLE_VALUE){
            PROCESSENTRY32 pe={0};
            pe.dwSize=sizeof(pe);
            if(Process32First(hSnap,&pe)){
                do{
                    CString sName=pe.szExeFile;
                    sName.MakeLower();
                    if(sName!=sTargetExe) continue;
                    if(!sTargetFull.IsEmpty()){
                        CString sProcPath;
                        BOOL bHasPath=GetProcImagePath(pe.th32ProcessID,sProcPath);
                        if(bHasPath && sProcPath!=sTargetFull) continue;    // 同名异径：不计入
                    }
                    pWatch->mapOld[pe.th32ProcessID]=pe.th32ProcessID;
                }while(Process32Next(hSnap,&pe));
            }
            CloseHandle(hSnap);
        }
    }

    // v1.0.100 出拳前置授权：本进程刚收用户输入、天然有让渡资格——先放行「任意进程」
    // 前台激活权，再启动。保底被启动目标（devenv 等 WPF 程序启动握手敏感）自身的
    // 激活序列不受本进程后续动作影响而失败（窗口在、焦点悬空僵尸态）
    ::AllowSetForegroundWindow(ASFW_ANY);
    HINSTANCE hInst=ShellExecute(m_hWnd,_T("open"),a_sLaunch,_T(""),sWorkDir,SW_SHOWNORMAL);
    if((INT_PTR)hInst<=32){ delete pWatch; return FALSE; }    // 启动失败
    g_theCatalog.RecordLaunch(a_sMatchExe);                  // 启动埋点（v1.0.93；空/非绝对/非 .exe 在入口过滤）

    // 首次启动（此前无同名进程）：系统自己会把新窗口置前，无需接管
    if(pWatch->mapOld.GetCount()==0){ delete pWatch; return TRUE; }

    pWatch->sTargetExe=sTargetExe;
    pWatch->sTargetFull=sTargetFull;

    // 轮询提升放到工作线程：主线程同步 Sleep 轮询 3 秒会冻结界面 2026.10.21
    UINT uTid=0;
    HANDLE hThread=(HANDLE)_beginthreadex(NULL,0,LaunchWatchThread,pWatch,0,&uTid);
    if(hThread) CloseHandle(hThread);           // 线程句柄即交，自我管理生命周期
    else delete pWatch;
    return TRUE;
}

void CQuickToolDlg::LaunchIcon(int a_iGroup,int a_iIndex){
    QT_ICON_GROUP* pGroup=GetIconGroup(a_iGroup);
    if(!pGroup) return;
    if(a_iIndex<0||a_iIndex>=pGroup->aLnks.GetSize()) return;
    CString sLnk=pGroup->aLnks[a_iIndex];
    CString sTarget=GetShortcutTargetPath(sLnk);
    if(IsToggleDesktopScf(sTarget)){ LaunchToggleDesktop(); return; }   // 显示桌面 .scf：自实现切换（本机关联/COM 全失效）2026.10.30
    if(LaunchExeAndWatch(sLnk,sTarget))            // 中段启动+看护链已抽取共享（T2），对外语义不变 2026.10.30
        QtJumpReportSelf(std::wstring(sTarget.GetString()));   // v1.0.150 文档打开上报 Jump List（exe/.lnk 内部自滤）
}

// 看护路径安全置前（实现见 QtPunchLog 之后）：先声明供 LaunchWatchThread 调用 v1.0.100
static void QtWatchPunchSafe(HWND a_hWnd);

// 后台轮询：新进程主窗口出现即安全置前（单发 SetForegroundWindow）；3 秒未见新进程则把
// 旧实例主窗口置前 2026.10.21
// v1.0.100 重制：①出拳由 ForceWindowForeground 全组合改 QtWatchPunchSafe——原组合含
// SwitchToThisWindow/AttachThreadInput，落在启动中目标（devenv 等 WPF 程序）的激活握手
// 上会产生「窗口在、焦点无」僵尸（键盘死、菜单开不了，2026.11.03 用户实测）；②总轮询窗
// 3s→10s：多实例程序冷启动建主窗可超 3s（devenv 实测 3.5s+），旧逻辑此时会误把旧实例
// 提前，恰好抢走新目标正在进行的激活；③旧实例提升仅两种情形放行——新进程从未出现（拉
// 起过慢/失败，循旧语义）或出现后退出（单实例转发手递手完成）；新进程在但未建窗→继续
// 等，绝不提升
// 脚本/文档类目标（.bat/.cmd 等）由 shell 代理打开，不存在"单实例旧窗口"，
// 乱提升会把无关同名进程窗口拽到前台、挤掉新开的脚本窗口 2026.10.21
UINT CALLBACK CQuickToolDlg::LaunchWatchThread(LPVOID a_pParam){
    tagLaunchWatch* pWatch=(tagLaunchWatch*)a_pParam;
    CString sTargetExe=pWatch->sTargetExe;
    CString sTargetFull=pWatch->sTargetFull;
    // 非 exe 目标（脚本/文档）：只做"新进程置前"，不做旧实例提升
    BOOL bIsExe=(sTargetExe.Right(4)==_T(".exe"));
    HWND hStable=NULL;                              // 稳定窗复核（连续两轮同一可见非最小化主窗才置前）
    BOOL bNewEverSeen=FALSE;                        // 新进程曾出现过
    BOOL bNewGone=FALSE;                            // 出现后已退出（转发手递手完成）

    for(int i=0;i<100;i++){                         // v1.0.100：总窗 30→100 拍（3s→10s）
        Sleep(100);
        HANDLE hSnap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        if(hSnap==INVALID_HANDLE_VALUE){ delete pWatch; return 0; }
        DWORD dwNewPid=0;
        PROCESSENTRY32 pe={0};
        pe.dwSize=sizeof(pe);
        if(Process32First(hSnap,&pe)){
            do{
                CString sName=pe.szExeFile;
                sName.MakeLower();
                if(sName!=sTargetExe) continue;
                DWORD dwOldChk=0;
                if(pWatch->mapOld.Lookup(pe.th32ProcessID,dwOldChk)) continue;   // 旧进程；Lookup 出参勿写 dwNewPid（防空判污染）
                if(!sTargetFull.IsEmpty()){
                    CString sProcPath;
                    if(!GetProcImagePath(pe.th32ProcessID,sProcPath)) continue;      // 路径不可查：不认作新进程
                    if(sProcPath!=sTargetFull) continue;                             // 同名异径并行副本：不认作新进程
                }
                dwNewPid=pe.th32ProcessID;
                break;
            }while(Process32Next(hSnap,&pe));
        }
        CloseHandle(hSnap);
        if(dwNewPid==0){
            if(bNewEverSeen){ bNewGone=TRUE; break; }   // 出现后退出：转发手递手完成 → 提升旧实例
            if(i>=29) break;                            // 3 秒未见新进程：循旧语义按单实例已运行 → 提升旧实例
            hStable=NULL; continue;                     // 暂未见新进程（中途退出则稳定窗清零）
        }
        bNewEverSeen=TRUE;
        HWND hNew=FindMainWindowOfPid(dwNewPid);
        if(hNew && !::IsIconic(hNew)){
            if(hStable==hNew){
                // 连续两轮（≥200ms）同一主窗、可见且非最小化：目标显示序列已落定再置前。
                // 初生窗口（Qt 类框架首帧序列未完成）被立即置前存在被隐藏的竞态 2026.10.30
                QtWatchPunchSafe(hNew);                 // v1.0.100：安全置前（全组合拳撤出看护路径）
                delete pWatch;
                return 0;
            }
            hStable=hNew;                           // 首轮仅登记，下轮复核
            continue;
        }
        hStable=NULL;
        // 新进程在但还没建主窗口（或主窗最小化中），继续等——不提升旧实例 2026.11.03
    }

    // 仅当目标是 exe 且新进程「从未出现」或「已退出」才提升旧实例主窗口（全路径过滤）；
    // 新进程存活未建窗超时场景不提升（避免抢走其正在进行的启动激活）2026.11.03
    if(bIsExe && (!bNewEverSeen || bNewGone)){
        HANDLE hSnap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        if(hSnap!=INVALID_HANDLE_VALUE){
            PROCESSENTRY32 pe={0};
            pe.dwSize=sizeof(pe);
            if(Process32First(hSnap,&pe)){
                do{
                    CString sName=pe.szExeFile;
                    sName.MakeLower();
                    if(sName!=sTargetExe) continue;
                    if(!sTargetFull.IsEmpty()){
                        CString sProcPath;
                        if(!GetProcImagePath(pe.th32ProcessID,sProcPath)) continue;
                        if(sProcPath!=sTargetFull) continue;
                    }
                    HWND hOld=FindMainWindowOfPid(pe.th32ProcessID);
                    if(hOld){
                        QtWatchPunchSafe(hOld);     // v1.0.100：同走安全置前
                        break;
                    }
                }while(Process32Next(hSnap,&pe));
            }
            CloseHandle(hSnap);
        }
    }
    delete pWatch;
    return 0;
}

// 取进程的主可见顶层窗口（无属主、非工具窗）2026.10.21
// 2026.10.30 修正恒 NULL 缺陷：lambda 无捕获拿不到 pid，旧写法把传出指针强转 DWORD 当
// pid 比对（x64 下恒不等），致看护线程自上线起从未找到过任何主窗——改经 lParam 传
// {pid,出参} 结构，pid 判定与窗口筛选用同一数据源
HWND CQuickToolDlg::FindMainWindowOfPid(DWORD a_dwPid){
    struct tagFindPidWnd{
        DWORD dwPid;
        HWND hFound;
    } fp={a_dwPid,NULL};
    EnumWindows([](HWND hWnd,LPARAM lParam)->BOOL{
        tagFindPidWnd* pFp=(tagFindPidWnd*)lParam;
        DWORD dwPid=0;
        ::GetWindowThreadProcessId(hWnd,&dwPid);
        if(dwPid!=pFp->dwPid) return TRUE;
        if(!::IsWindowVisible(hWnd)) return TRUE;
        if(::GetWindow(hWnd,GW_OWNER)) return TRUE;
        LONG_PTR lEx=::GetWindowLongPtr(hWnd,GWL_EXSTYLE);
        if(lEx & WS_EX_TOOLWINDOW) return TRUE;
        LONG_PTR lStyle=::GetWindowLongPtr(hWnd,GWL_STYLE);
        if(!(lStyle & WS_CAPTION)) return TRUE;     // 无标题栏的多为隐藏辅助窗
        pFp->hFound=hWnd;
        return FALSE;
    },(LPARAM)&fp);
    return fp.hFound;
}

// 前台拳禁用闸（测试/沙箱隔离；TRUE=禁用）：满足其一即禁——①编译期宏 QT_TEST_BUILD（测试
// 构建：vcxproj 预处理定义手工加，交付构建不加）；②环境变量 QT_NO_FG_PUNCH=1；③exe 旁
// QTL_noactivate.flag 文件（旗标先例=QTL_log.flag）。禁用后激活组合拳链（SetForeground-
// Window/SwitchToThisWindow/AttachThreadInput）整链关闭，仅留 ShowWindow/SetWindowPos 显示
// 路径——Agent 自动化跑测试实例对桌面零打扰 2026.11.03
static BOOL QtFgPunchDisabled(){
#ifdef QT_TEST_BUILD
    return TRUE;
#else
    static int s_iTried=0;                        // 0=未判 1=允许 2=禁用（只判一次，缺省零开销）
    if(s_iTried!=0) return (s_iTried==2);
    s_iTried=1;
    TCHAR szVal[8]={0};
    if(::GetEnvironmentVariable(_T("QT_NO_FG_PUNCH"),szVal,8)>0 && szVal[0]==_T('1')){
        s_iTried=2;
        return TRUE;
    }
    TCHAR szExe[MAX_PATH];
    DWORD dwLen=::GetModuleFileName(NULL,szExe,MAX_PATH);
    if(dwLen>0 && dwLen<MAX_PATH){
        LPTSTR lpszSlash=_tcsrchr(szExe,_T('\\'));
        if(lpszSlash){
            *lpszSlash=_T('\0');
            TCHAR szFlag[MAX_PATH];
            if(_sntprintf_s(szFlag,MAX_PATH,_TRUNCATE,_T("%s\\QTL_noactivate.flag"),szExe)<MAX_PATH
                && ::GetFileAttributes(szFlag)!=INVALID_FILE_ATTRIBUTES){
                s_iTried=2;
                return TRUE;
            }
        }
    }
    return FALSE;
#endif
}

// 前台拳专项日志（供静态 ForceWindowForeground 使用——EdgeLog 为非静态成员不可达；
// 共用旗标开关/文件句柄/QTL_LogOpen 判定，无 EdgeLog 的主窗状态前缀）2026.11.03
static void QtPunchLog(LPCTSTR a_szFmt,...){
    if(!QtEdgeLogEnter()) return;               // 首判+持锁收口（FR-6.3）2026.11.06
    SYSTEMTIME st;
    GetLocalTime(&st);
    _ftprintf_s(g_fpEdgeLog,_T("[%02u:%02u:%02u.%03u] "),st.wHour,st.wMinute,st.wSecond,st.wMilliseconds);
    va_list aArgs;
    va_start(aArgs,a_szFmt);
    _vftprintf_s(g_fpEdgeLog,a_szFmt,aArgs);
    va_end(aArgs);
    _ftprintf_s(g_fpEdgeLog,_T("\n"));
    fflush(g_fpEdgeLog);
    g_lockEdgeLog.Unlock();                     // 写序列收尾放锁（FR-6.3）2026.11.06
}

// 边条置顶维护取证日志（非 static：CEdgeBarWnd::EnsureTopmost 跨文件调用）2026.11.04：
// 与 QtPunchLog 同款旗标/共用文件句柄——边条若自开句柄会撞主窗独占持锁（写入失败静默丢）
void QtEdgeBarLog(LPCTSTR a_szFmt,...){
    if(!QtEdgeLogEnter()) return;               // 首判+持锁收口（FR-6.3）2026.11.06
    SYSTEMTIME st;
    GetLocalTime(&st);
    _ftprintf_s(g_fpEdgeLog,_T("[%02u:%02u:%02u.%03u] "),st.wHour,st.wMinute,st.wSecond,st.wMilliseconds);
    va_list aArgs;
    va_start(aArgs,a_szFmt);
    _vftprintf_s(g_fpEdgeLog,a_szFmt,aArgs);
    va_end(aArgs);
    _ftprintf_s(g_fpEdgeLog,_T("\n"));
    fflush(g_fpEdgeLog);
    g_lockEdgeLog.Unlock();                     // 写序列收尾放锁（FR-6.3）2026.11.06
}

// 看护路径安全置前（LaunchWatchThread 专用）：有效性检查+出拳禁用闸+显示还原+单发
// SetForegroundWindow。不做 BringWindowToTop/SwitchToThisWindow/AttachThreadInput：
// 后两者会改目标线程输入队列的焦点归属/并队，落在启动中目标的激活握手序列上即留
// 「窗口在、焦点无」僵尸（键盘死、菜单开不了——devenv 2026.11.03 用户实测症状）。
// 用户刚点过本进程时本进程握有前台权，单发 SetForegroundWindow 即可被放行；目标自身
// 激活与出拳竞态时以先到者为准，互不损伤（不并队即不改对方队列状态）v1.0.100
static void QtWatchPunchSafe(HWND a_hWnd){
    if(!a_hWnd || !::IsWindow(a_hWnd)) return;
    if(QtFgPunchDisabled()){
        QtPunchLog(_T("WATCH-PUNCH-DISABLED tgt=0x%p"),a_hWnd);
        if(!::IsWindowVisible(a_hWnd) || ::IsIconic(a_hWnd)) ::ShowWindow(a_hWnd,SW_RESTORE);
        return;                                   // 测试/沙箱：只还原显示，绝不夺前台
    }
    if(!::IsWindowVisible(a_hWnd) || ::IsIconic(a_hWnd)) ::ShowWindow(a_hWnd,SW_RESTORE);
    ::SetForegroundWindow(a_hWnd);
    QtPunchLog(_T("WATCH-PUNCH tgt=0x%p ok=%d"),a_hWnd,(::GetForegroundWindow()==a_hWnd)?1:0);
}

// 输入队列挂接 RAII 包装：构造挂接/析构拆除，任何提前 return 路径必不留挂（旧实现顺序
// 排在函数尾拆挂，中间 return 即漏挂——第三方前台线程激活握手被打断的隐患之一）2026.11.03
struct QT_THREAD_ATTACH{
    DWORD dwCur,dwTgt;
    QT_THREAD_ATTACH(DWORD a_dwCur,DWORD a_dwTgt):dwCur(a_dwCur),dwTgt(a_dwTgt){
        if(dwTgt && dwTgt!=dwCur) ::AttachThreadInput(dwCur,dwTgt,TRUE);
        else dwTgt=0;                             // 同线程/空句柄不能挂（ERROR_INVALID_PARAMETER）
    }
    ~QT_THREAD_ATTACH(){ if(dwTgt && dwTgt!=dwCur) ::AttachThreadInput(dwCur,dwTgt,FALSE); }
};

// SwitchToThisWindow：系统内部切窗路径，绕过后台进程前台锁（按需惰性绑定）2026.11.03 抽出
static void QtSwitchToThisWindow(HWND a_hWnd){
    HMODULE hUser32=::GetModuleHandle(_T("user32.dll"));
    if(!hUser32) return;
    typedef void (WINAPI *PFNSwitchToThisWindow)(HWND,BOOL);
    PFNSwitchToThisWindow pSwitch=(PFNSwitchToThisWindow)::GetProcAddress(hUser32,"SwitchToThisWindow");
    if(pSwitch) pSwitch(a_hWnd,TRUE);
}

// 强制把目标窗口提到前台（后台进程调用受前台锁限制）。v1.0.94 出拳收紧 2026.11.03：
// ①不再挂「当前前台线程」——挂第三方前台线程使对方激活握手处于本进程拆挂时机的波及
// 半径（实测第三方窗口从此点任务栏唤不醒）；用户触发的调用链（边条/图标区/窗口列表
// 点击）本进程刚收过输入事件、天然具备改前台权，SetForegroundWindow 无需挂接即被放行；
// ②顺序=SetForegroundWindow+SwitchToThisWindow 先行，仅未成才挂「目标线程」（挂目标不
// 伤第三方）重试一次；③挂接全走 RAII；④同前台 2s 硬闸（QT_FG_PUNCH_MIN_MS）：200ms
// 维护拍与「出拳后还前台」拉锯会形成对同一受害窗口的出拳洪水，反复打断其激活握手；
// ⑤TOPMOST 重申与前台拳解耦：先行 SetWindowPos(NOACTIVATE)（不扰前台、不受任何闸拦）；
// ⑥测试/沙箱（QtFgPunchDisabled）整链禁拳只留显示路径；第二发 SetForegroundWindow
// 连招删除（竞态放大器，无增益）
// a_bKeepTopmost=TRUE（唤出主窗用）2026.10.23：保持置顶带不回落；且即使窗口已是前台也
// 继续走完（唤出场景"已前台但仍被盖"同样要修 z）
void CQuickToolDlg::ForceWindowForeground(HWND a_hWnd, BOOL a_bKeepTopmost){
    if(!a_hWnd || !::IsWindow(a_hWnd)) return;
    HWND hFore=::GetForegroundWindow();
    if(hFore==a_hWnd && !a_bKeepTopmost) return;
    // TOPMOST 重申先行：NOACTIVATE 不改激活态，任何闸都不拦 2026.11.03
    if(a_bKeepTopmost)
        ::SetWindowPos(a_hWnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    if(QtFgPunchDisabled()){
        QtPunchLog(_T("PUNCH-DISABLED tgt=0x%p"),a_hWnd);
        if(!::IsWindowVisible(a_hWnd) || ::IsIconic(a_hWnd)) ::ShowWindow(a_hWnd,SW_RESTORE);
        return;                                   // 测试/沙箱：只还原显示，绝不夺前台
    }
    // 仅不可见/最小化才需要 SW_RESTORE：对刚出生、初始化序列未完成的外来窗口（Qt 类框架
    // 对外部 ShowWindow 与自身显示序列竞态敏感，曾致经启动看护置前的新窗被立即隐藏），
    // 可见且非最小化时跳过，不与目标进程自身的显示流程互相踩踏 2026.10.30
    if(!::IsWindowVisible(a_hWnd) || ::IsIconic(a_hWnd)) ::ShowWindow(a_hWnd,SW_RESTORE);
    DWORD dwCurTid=::GetCurrentThreadId();
    DWORD dwTgtTid=::GetWindowThreadProcessId(a_hWnd,NULL);
    // 同前台 2s 硬闸：闸内已重申过置顶位，不再出拳（日志取证）2026.11.03
    static HWND s_hPunchForeLast=NULL;            // 上次出拳时的前台窗口（闸基准）
    static DWORD s_dwPunchTickLast=0;             // 上次出拳时刻
    DWORD dwNow=::GetTickCount();
    if(hFore && hFore==s_hPunchForeLast && dwNow-s_dwPunchTickLast<QT_FG_PUNCH_MIN_MS){
        QtPunchLog(_T("PUNCH-SKIP tgt=0x%p fore=0x%p (%ums)"),a_hWnd,hFore,(unsigned)(dwNow-s_dwPunchTickLast));
        return;
    }
    s_hPunchForeLast=hFore;
    s_dwPunchTickLast=dwNow;
    ::BringWindowToTop(a_hWnd);
    ::SetForegroundWindow(a_hWnd);
    QtSwitchToThisWindow(a_hWnd);                 // 系统内部切窗路径，绕过后台进程前台锁
    if(::GetForegroundWindow()!=a_hWnd && dwTgtTid && dwTgtTid!=dwCurTid){
        // 未成才挂目标线程重试一次（只挂目标，不波及第三方前台线程）2026.11.03
        QtPunchLog(_T("PUNCH-RETRY tgt=0x%p (attach)"),a_hWnd);
        QT_THREAD_ATTACH att(dwCurTid,dwTgtTid);
        ::BringWindowToTop(a_hWnd);
        ::SetForegroundWindow(a_hWnd);
        QtSwitchToThisWindow(a_hWnd);
    }
    QtPunchLog(_T("PUNCH tgt=0x%p ok=%d"),a_hWnd,(::GetForegroundWindow()==a_hWnd)?1:0);
}

// 快捷方式解析信息结构（v1.0.146 自文件尾上移：GetIconTip 需栈上实例化取备注，
// 不完整类型仅可作指针形参无法实例化；GetShortcutFileInfo 定义仍在文件尾不改）
struct tagShortcutInfo{
    CString sExecuteFile;
    CString sPath;
    int iCmd;
    CString sDesc;
};
BOOL GetShortcutFileInfo(LPCTSTR lpszFileName,OUT tagShortcutInfo* a_pShortcutInfo);

// 图标项 Tooltip 文本（原目标信息：文件名+备注+路径）2026.10.20/10.26；v1.0.146 加备注行：
// .lnk 单次 IShellLink 解析同时取目标与 GetDescription（快捷方式属性"备注"字段），备注
// 非空时紧随文件名一行（用户自注最贴近条目；顺带消除原先"解析目标一次+备注再解析一次"
// 的双解析开销）。非 .lnk（目标直接拖入成文件项）无备注字段，行为不变
CString CQuickToolDlg::GetIconTip(int a_iGroup,int a_iIndex){
    QT_ICON_GROUP* pGroup=GetIconGroup(a_iGroup);
    if(!pGroup||a_iIndex<0||a_iIndex>=pGroup->aLnks.GetSize()) return _T("");
    CString sLnk=pGroup->aLnks[a_iIndex];
    CString sLower=sLnk;
    sLower.MakeLower();
    CString sTarget=sLnk;
    CString sDesc;
    if(sLower.Right(4)==_T(".lnk")){
        tagShortcutInfo siInfo;
        if(GetShortcutFileInfo((LPCTSTR)sLnk,&siInfo)){
            if(!siInfo.sPath.IsEmpty()) sTarget=siInfo.sPath;
            sDesc=siInfo.sDesc;                             // 快捷方式备注
        }
    }
    CString sTip=GetFileName(sTarget);
    if(sTip.IsEmpty()) sTip=GetFileName(sLnk);
    if(!sDesc.IsEmpty()) sTip+=_T("\r\n")+sDesc;
    CString sPath=GetFilePath(sTarget);
    if(!sPath.IsEmpty()) sTip+=_T("\r\n")+sPath;
    return sTip;
}

// 向菜单追加分组管理项（仅一个分组时"删除"置灰——至少保留一个分组）2026.10.26
static void AppendGroupMenuItems(CMenu& a_menu,int a_iGroupCount){
    a_menu.AppendMenu(MF_STRING,ID_POPMENU_GRP_ADD,QtLS(QT_TXT_GRP_ADD));
    a_menu.AppendMenu(MF_STRING,ID_POPMENU_GRP_RENAME,QtLS(QT_TXT_GRP_RENAME));
    UINT uFlags=MF_STRING;
    if(a_iGroupCount<=1) uFlags|=MF_GRAYED;
    a_menu.AppendMenu(uFlags,ID_POPMENU_GRP_DELETE,QtLS(QT_TXT_GRP_DELETE));
}

// 菜单首帧强制重绘回调（v1.0.162 根治版）：右键菜单弹出后菜单项不可见、鼠标移动才现形
// （用户多轮实报）。根因=非前台/无初绘状态下菜单窗不会自发整幅重绘；PostMessage 直投
// WM_MOUSEMOVE 只画高亮条（绕过菜单跟踪管线），唯有**系统级真实鼠标移动**能驱动跟踪
// 管线完成整幅初绘（用户手动移动鼠标即此机理）。治法=光标 1px 微移后归位（SetCursorPos
// 净位移为零、肉眼不可感知），系统即产生真实 WM_MOUSEMOVE 驱动菜单完成初绘；RDW 兜底。
// 30ms/150ms 两次触发
static void CALLBACK QtMenuFirstPaintProc(HWND a_hWnd,UINT a_uMsg,UINT_PTR a_idEvent,DWORD a_dwTime){
    UNREFERENCED_PARAMETER(a_hWnd);UNREFERENCED_PARAMETER(a_uMsg);UNREFERENCED_PARAMETER(a_dwTime);
    ::KillTimer(NULL,a_idEvent);                        // 一次性：触发即拆（SetTimer(NULL,0,..) 之 id 以回调实参为准）
    HWND hMenu=NULL;
    while((hMenu=::FindWindowEx(NULL,hMenu,_T("#32768"),NULL))!=NULL){
        if(::GetWindowThreadProcessId(hMenu,NULL)==::GetCurrentThreadId() && ::IsWindowVisible(hMenu)){
            POINT pt;                                   // 光标 1px 微移归位：产生系统级鼠标移动驱动菜单初绘
            if(::GetCursorPos(&pt)){
                ::SetCursorPos(pt.x+1,pt.y);
                ::SetCursorPos(pt.x,pt.y);
            }
            ::RedrawWindow(hMenu,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW);
            break;
        }
    }
}

// v1.0.159 图标区 lnk→目标 exe 全路径（直读 .lnk 存储目标，不做 Resolve 追踪防失联目标阻塞；
// 目标非 .exe 返回空=该项不加「最近打开」子菜单）。COM 已由 AfxOleInit 初始化
static CString QtResolveLnkExe(const CString& a_sLnk);   // 前置声明（实现于 ShowGroupMenu 之后）

// 图标区右键菜单（「最近打开」子菜单 + 图标项菜单 + 分组管理项）2026.10.20/10.26；v1.0.159 加「最近打开」
void CQuickToolDlg::ShowIconMenu(int a_iGroup,int a_iIndex,CPoint a_pntClient){
    m_iIconMouseGroup=a_iGroup;
    m_iIconMouseItem=a_iIndex;
    m_hIconJumpMenu=NULL;
    m_sIconJumpExe.Empty();
    CMenu menu;
    menu.CreatePopupMenu();
    CMenu menuRecent;                                   // 「最近打开」子菜单（首项占位，展开时懒填充，同窗口列表）
    QT_ICON_GROUP* pGroup=GetIconGroup(a_iGroup);
    if(pGroup&&a_iIndex>=0&&a_iIndex<(int)pGroup->aLnks.GetSize()){
        CString sExe=QtResolveLnkExe(pGroup->aLnks[a_iIndex]);
        if(!sExe.IsEmpty()&&menuRecent.CreatePopupMenu()){
            m_sIconJumpExe=sExe;
            menu.AppendMenu(MF_POPUP,(UINT_PTR)menuRecent.GetSafeHmenu(),QtLS(QT_TXT_WR_RECENT_SUB));
            m_hIconJumpMenu=menuRecent.GetSafeHmenu();
        }
    }
    menu.AppendMenu(MF_STRING,ID_POPMENU_ICON_OPENFOLDER,QtLS(QT_TXT_ICON_OPEN));
    menu.AppendMenu(MF_STRING,ID_POPMENU_ICON_COPY_PATH,QtLS(QT_TXT_ICON_COPY_PATH));   // 复制 lnk 指向的目标文件路径 2026.12.09
    menu.AppendMenu(MF_STRING,ID_POPMENU_ICON_PROPERTY,QtLS(QT_TXT_ICON_PROPERTY));     // 修改目标/路径/图标 2026.10.21
    menu.AppendMenu(MF_STRING,ID_POPMENU_ICON_DELETE,QtLS(QT_TXT_ICON_DELETE));
    menu.AppendMenu(MF_SEPARATOR);
    AppendGroupMenuItems(menu,GetIconGroupCount());    // 分组管理项（添加/重命名/删除）2026.10.26
    if(pGroup&&pGroup->pList&&pGroup->pList->GetSafeHwnd()){
        pGroup->pList->ClientToScreen(&a_pntClient);   // 列表客户区坐标→屏幕（弹菜单定位）
    }else{
        ClientToScreen(&a_pntClient);
    }
    // 右键菜单空白修复 v2（2026.11.29 用户复报 v1.0.159 改 SetForegroundWindow 后仍空白；
    // v1.0.158 挂队列+补首帧款亦空白）。与用户实测正常的窗口列表右键完全同构：
    // ①AttachThreadInput 挂当前前台线程共享输入态（使 SetForegroundWindow 在前台权限被
    //   管控压制时也真正生效），②SetForegroundWindow(本窗) 后弹菜单（系统做完整初绘），
    // ③弹出 owner=分组列表控件本体+TPM_RETURNCMD（窗口列表同款），收尾 WM_NULL；
    // ④补首帧定时器 30ms/150ms 双保险（前台获取失败时强制重绘菜单窗）
    HWND hFore=::GetForegroundWindow();
    DWORD dwForeTid=hFore?::GetWindowThreadProcessId(hFore,NULL):0;
    DWORD dwMyTid=::GetCurrentThreadId();
    BOOL bAttached=FALSE;
    if(dwForeTid && dwForeTid!=dwMyTid) bAttached=::AttachThreadInput(dwMyTid,dwForeTid,TRUE);
    m_bCtxMenuOpen=TRUE;                                // 弹出期贴边不收缩 2026.10.31
    SetForegroundWindow();
    ::SetTimer(NULL,0,30,QtMenuFirstPaintProc);         // 双保险：30ms 补首帧
    ::SetTimer(NULL,0,150,QtMenuFirstPaintProc);        // 双保险：150ms 再补
    CWnd* pMenuOwner=(pGroup&&pGroup->pList&&pGroup->pList->GetSafeHwnd())?(CWnd*)pGroup->pList:(CWnd*)this;
    UINT uCmd=menu.TrackPopupMenu(TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_LEFTALIGN,a_pntClient.x,a_pntClient.y,pMenuOwner);
    m_bCtxMenuOpen=FALSE;
    if(bAttached) ::AttachThreadInput(dwMyTid,dwForeTid,FALSE);
    PostMessage(WM_NULL);
    m_hIconJumpMenu=NULL;                               // 菜单已毁，判据句柄失效
    switch(uCmd){
    case 8:                                             // 「更多 ...」：全量历史选择窗
        OnIconJumpMore();
        break;
    case ID_POPMENU_ICON_OPENFOLDER:  OnPopmenuIconOpenFolder(); break;
    case ID_POPMENU_ICON_COPY_PATH:   OnPopmenuIconCopyPath();   break;
    case ID_POPMENU_ICON_PROPERTY:    OnPopmenuIconProperty();   break;
    case ID_POPMENU_ICON_DELETE:      OnPopmenuIconDelete();     break;
    case ID_POPMENU_GRP_ADD:          OnPopmenuGrpAdd();         break;
    case ID_POPMENU_GRP_RENAME:       OnPopmenuGrpRename();      break;
    case ID_POPMENU_GRP_DELETE:       OnPopmenuGrpDelete();      break;
    default:
        if(uCmd>=200) OnIconJumpItem(uCmd);             // 「最近打开」条目（越界由 OnIconJumpItem 内部滤）
        break;                                          // 0=点菜单外/ESC 收起：无动作
    }
}

// 分组管理右键菜单（分组条/分组空白处右键）2026.10.26
// v1.0.168 用户复报"无图标选中（空白处）菜单项不显示、有图标选中则正常"：对齐实测正常的
// ShowIconMenu 机制——弹出 owner=分组列表控件本体+TPM_RETURNCMD 分发（v1.0.160 轮图标菜单
// 即靠 owner 迁移转好，本函数此前仍保留 owner=主对话框旧形态，命令经 RETURNCMD switch
// 直调处理函数与 ShowIconMenu 尾部同款）
void CQuickToolDlg::ShowGroupMenu(int a_iGroup,CPoint a_pntScreen){
    m_iIconMouseGroup=a_iGroup;
    m_iIconMouseItem=-1;
    QT_ICON_GROUP* pGroup=GetIconGroup(a_iGroup);
    if(!pGroup) return;
    CMenu menu;
    menu.CreatePopupMenu();
    AppendGroupMenuItems(menu,GetIconGroupCount());
    // 菜单空白修复 v2 同 ShowIconMenu（2026.11.29）：挂前台线程+SetForegroundWindow 后弹菜单
    // （系统完整初绘）+补首帧定时器双保险，收尾 WM_NULL 惯例保留
    HWND hFore=::GetForegroundWindow();
    DWORD dwForeTid=hFore?::GetWindowThreadProcessId(hFore,NULL):0;
    DWORD dwMyTid=::GetCurrentThreadId();
    BOOL bAttached=FALSE;
    if(dwForeTid && dwForeTid!=dwMyTid) bAttached=::AttachThreadInput(dwMyTid,dwForeTid,TRUE);
    m_bCtxMenuOpen=TRUE;                               // 弹出期贴边不收缩 2026.10.31
    SetForegroundWindow();
    ::SetTimer(NULL,0,30,QtMenuFirstPaintProc);        // 双保险：30ms 补首帧
    ::SetTimer(NULL,0,150,QtMenuFirstPaintProc);       // 双保险：150ms 再补
    CWnd* pMenuOwner=(pGroup->pList&&pGroup->pList->GetSafeHwnd())?(CWnd*)pGroup->pList:(CWnd*)this;   // 与 ShowIconMenu 同：owner=列表控件
    UINT uCmd=menu.TrackPopupMenu(TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_LEFTALIGN,a_pntScreen.x,a_pntScreen.y,pMenuOwner);
    m_bCtxMenuOpen=FALSE;
    if(bAttached) ::AttachThreadInput(dwMyTid,dwForeTid,FALSE);
    PostMessage(WM_NULL);
    switch(uCmd){                                      // v1.0.168 RETURNCMD 分发（同 ShowIconMenu 尾部）
    case ID_POPMENU_GRP_ADD:          OnPopmenuGrpAdd();         break;
    case ID_POPMENU_GRP_RENAME:       OnPopmenuGrpRename();     break;
    case ID_POPMENU_GRP_DELETE:       OnPopmenuGrpDelete();     break;
    default:                          break;                    // 0=点菜单外/ESC 收起：无动作
    }
}

// v1.0.159 图标区 lnk→目标 exe 全路径（直读 .lnk 存储目标，不做 Resolve 追踪防失联目标阻塞；
// 目标非 .exe 返回空=该项不加「最近打开」子菜单）。COM 已由 AfxOleInit 初始化
static CString QtResolveLnkExe(const CString& a_sLnk){
    CString sExe;
    IShellLink* psl=NULL;
    if(FAILED(::CoCreateInstance(CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,IID_IShellLink,(LPVOID*)&psl))||!psl) return sExe;
    IPersistFile* ppf=NULL;
    if(SUCCEEDED(psl->QueryInterface(IID_IPersistFile,(LPVOID*)&ppf))&&ppf){
        USES_CONVERSION;
        if(SUCCEEDED(ppf->Load(T2COLE(a_sLnk),STGM_READ))){
            TCHAR szTarget[MAX_PATH*2]={0};
            WIN32_FIND_DATA wfdT;
            if(SUCCEEDED(psl->GetPath(szTarget,MAX_PATH*2,&wfdT,0))&&szTarget[0]){
                int iLen=lstrlen(szTarget);
                if(iLen>=4&&lstrcmpi(szTarget+iLen-4,_T(".exe"))==0) sExe=szTarget;
            }
        }
        ppf->Release();                                // COM 接口全路径 Release
    }
    psl->Release();
    return sExe;
}

// v1.0.159 图标区「最近打开」缓存采集（exe 键 30s，与窗口列表 EnsureJumpCollected 同式）：
// 先经 .lnk 反查显式 AppID 读哈希落盘（与任务栏同源），无则 exe 路径哈希多候选回退
// v1.0.163 目标 exe 正在运行 → 找其主窗（toolhelp 快照按全路径匹配，再取可见主窗）；
// 找不到/未运行返回 NULL。图标区「最近打开」优先走此路=与任务列表右键完全同源同序
static HWND QtFindRunningExeMainWindow(const CString& a_sExe){
    HANDLE hSnap=::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(hSnap==INVALID_HANDLE_VALUE) return NULL;
    PROCESSENTRY32W pe;
    pe.dwSize=sizeof(pe);
    CString sWantBase=GetFileName(a_sExe);
    sWantBase.MakeLower();
    HWND hMain=NULL;
    BOOL bHave=::Process32FirstW(hSnap,&pe);
    while(bHave && !hMain){
        CString sImg=pe.szExeFile;
        sImg.MakeLower();
        if(sImg==sWantBase){                            // 映像名快筛，再全路径精确比对
            HANDLE hProc=::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pe.th32ProcessID);
            if(hProc){
                wchar_t szPath[MAX_PATH*2]={0};
                DWORD dwLen=MAX_PATH*2;
                if(::QueryFullProcessImageNameW(hProc,0,szPath,&dwLen)){
                    CString sRun(szPath);
                    if(sRun.CompareNoCase(a_sExe)==0) hMain=QtJumpFindMainWindow(pe.th32ProcessID);
                }
                ::CloseHandle(hProc);
            }
        }
        bHave=::Process32NextW(hSnap,&pe);
    }
    ::CloseHandle(hSnap);
    return hMain;
}

void CQuickToolDlg::EnsureIconJumpCollected(){
    if(m_sIconJumpExe.IsEmpty()){ m_aIconJumpCache.clear(); return; }
    DWORD dwNow=::GetTickCount();
    if(m_sIconJumpKey.CompareNoCase(m_sIconJumpExe)==0
       && dwNow>=m_dwIconJumpTick && dwNow-m_dwIconJumpTick<30000) return;   // 命中缓存
    m_aIconJumpCache.clear();
    // ① 目标 exe 正在运行：找其主窗按进程读（QtJumpReadByProcess 全链=显式 AppID/.lnk 反查/
    //    路径哈希/目标精确匹配，与任务列表右键完全同源同序；v1.0.163 修图标区少读两级致
    //    MPlatform_QT 等仅经显式 AppID/目标匹配落盘的应用在图标区空列表）
    HWND hMain=QtFindRunningExeMainWindow(m_sIconJumpExe);
    if(hMain && QtJumpReadByProcess(hMain,std::wstring(m_sIconJumpExe.GetString()),m_aIconJumpCache)
       && !m_aIconJumpCache.empty()){
        m_sIconJumpKey=m_sIconJumpExe;
        m_dwIconJumpTick=::GetTickCount();
        return;
    }
    m_aIconJumpCache.clear();
    // ② 未运行/读失败：lnk 反查显式 AppID 读哈希落盘
    std::wstring sAppId;
    if(QtJumpResolveAppIdByShortcut(std::wstring(m_sIconJumpExe.GetString()),sAppId))
        QtJumpReadByAppId(sAppId,m_aIconJumpCache);
    // ③ 路径哈希多候选（KNOWNFOLDER 归一）
    if(m_aIconJumpCache.empty())
        QtJumpReadByExePath(std::wstring(m_sIconJumpExe.GetString()),m_aIconJumpCache);
    // ④ 目标精确匹配（v1.0.158 第③级半：启动器型宿主无 AppID 无路径哈希落盘时，取「条目
    //    目标==该 exe」最多的落盘文件全量返回）
    if(m_aIconJumpCache.empty())
        QtJumpReadByTargetExe(std::wstring(m_sIconJumpExe.GetString()),m_aIconJumpCache);
    m_sIconJumpKey=m_sIconJumpExe;
    m_dwIconJumpTick=::GetTickCount();
}

// v1.0.159 图标区「最近打开」子菜单懒填充（判据=m_hIconJumpMenu；展开时经 30s 缓存采集）：
// >20 条首插「更多 ...」(id 8)+紧邻分隔线，最多直列 20 条 (id 200+i，& 转义)，0 条置灰空态。
// v1.0.160 起由 CMyIconListCtrl::OnInitMenuPopup 委托调用（弹出 owner=分组列表控件，
// WM_INITMENUPOPUP 直达控件，与窗口列表右键同构）
void CQuickToolDlg::IconJumpInitMenuPopup(CMenu* pPopupMenu,UINT nIndex,BOOL bSysMenu){
    EdgeLog(_T("JumpFillEnter sys=%d popup=0x%p jump=0x%p exeEmpty=%d"),   // 填充尝试取证（QTL_log.flag 门控）：区分懒填充委托/树急切构建期两路触发 v1.0.170
            bSysMenu?1:0,(void*)(pPopupMenu?pPopupMenu->GetSafeHmenu():NULL),
            (void*)m_hIconJumpMenu,m_sIconJumpExe.IsEmpty()?1:0);
    if(bSysMenu||pPopupMenu==NULL) return;
    if(m_hIconJumpMenu==NULL||pPopupMenu->GetSafeHmenu()!=m_hIconJumpMenu) return;   // 仅「最近打开」子菜单
    if(pPopupMenu->GetMenuItemCount()>0) return;        // v1.0.179 幂等守卫：子菜单建期即空，非空=本轮已填——同轮菜单反复悬停重入 WM_INITMENUPOPUP 不再整组重插（否则每悬停一次多一份）
    if(m_sIconJumpExe.IsEmpty()) return;
    EnsureIconJumpCollected();
    EdgeLog(_T("IconJumpFill cache=%d"),(int)m_aIconJumpCache.size());   // 填充取证（QTL_log.flag 门控）v1.0.164
    const int iJumpMenuMax=20;                          // 子菜单直列上限（同窗口列表）
    int iPos=0;
    if((int)m_aIconJumpCache.size()>iJumpMenuMax){
        pPopupMenu->InsertMenu(iPos++,MF_STRING|MF_BYPOSITION,8,QtLS(QT_TXT_JUMP_MORE));   // 超额首项固定「更多 ...」
        pPopupMenu->InsertMenu(iPos++,MF_SEPARATOR|MF_BYPOSITION);                         // 「更多 ...」下方分隔线
    }
    int nShow=(int)m_aIconJumpCache.size()<iJumpMenuMax?(int)m_aIconJumpCache.size():iJumpMenuMax;
    for(int j=0;j<nShow;j++){
        CString sName=GetFileName(CString(m_aIconJumpCache[j].sPath.c_str()));
        sName.Replace(_T("&"),_T("&&"));                // 菜单助记符转义：文件名含 & 不误造快捷键
        pPopupMenu->InsertMenu(iPos++,MF_STRING|MF_BYPOSITION,200+j,sName);
    }
    if(nShow<=0) pPopupMenu->AppendMenu(MF_STRING|MF_GRAYED,0,QtLS(QT_TXT_JUMP_EMPTY_SUB));   // 空态置灰提示
    EdgeLog(_T("JumpFillDone items=%d sub=0x%p"),pPopupMenu->GetMenuItemCount(),   // 填充结果取证：区分插入失败/显示引擎换柄 v1.0.170
            (void*)pPopupMenu->GetSafeHmenu());
}

// v1.0.159 图标区「更多 ...」：全量历史选择窗（内存模板模态，双击打开=任务栏同语义）
void CQuickToolDlg::OnIconJumpMore(){
    if(m_sIconJumpExe.IsEmpty()) return;
    EnsureIconJumpCollected();
    CStringArray aPaths,aSrcs,aTargets,aArgs;
    CArray<FILETIME,FILETIME&> aFts;
    for(size_t i=0;i<m_aIconJumpCache.size();i++){
        FILETIME ftOpen=m_aIconJumpCache[i].ftOpen;    // CArray::Add 形参非 const 引用，先取局部副本
        aPaths.Add(m_aIconJumpCache[i].sPath.c_str());
        aSrcs.Add(m_aIconJumpCache[i].sCategory.c_str());
        aTargets.Add(m_aIconJumpCache[i].sTarget.c_str());
        aArgs.Add(m_aIconJumpCache[i].sArgs.c_str());
        aFts.Add(ftOpen);
    }
    CString sName=GetFileName(m_sIconJumpExe);
    QtJumpShowDlg(GetSafeHwnd(),sName,aPaths,aSrcs,aFts,aTargets,aArgs);
}

// v1.0.159 图标区「最近打开」条目：启动器型带参启动宿主（任务栏点击同语义），其余默认关联打开
void CQuickToolDlg::OnIconJumpItem(UINT a_nID){
    int i=(int)a_nID-200;
    if(i<0||i>=(int)m_aIconJumpCache.size()) return;
    const QT_JUMP_ITEM& rIt=m_aIconJumpCache[i];
    if(!rIt.sArgs.empty()){
        HINSTANCE hInstJump=::ShellExecute(GetSafeHwnd(),_T("open"),CString(rIt.sTarget.c_str()),CString(rIt.sArgs.c_str()),NULL,SW_SHOWNORMAL);
        if((INT_PTR)hInstJump>32) g_theCatalog.RecordLaunch(CString(rIt.sTarget.c_str()));   // v1.0.208 启动器型条目埋点（宿主 exe；入口自滤非 exe/相对路径）
    }
    else
        ::ShellExecute(GetSafeHwnd(),_T("open"),CString(rIt.sPath.c_str()),NULL,NULL,SW_SHOWNORMAL);
}

// v1.0.164 树右键「最近打开」子菜单懒填充（树菜单弹出 owner=主对话框，WM_INITMENUPOPUP 直达
// 对话框；判据复用图标区 m_hIconJumpMenu，采集/填充/分发全链复用 IconJumpInitMenuPopup
// +OnIconJumpMore/OnIconJumpItem——三类右键（窗口列表/图标区/树）同一份「最近打开」实现）
void CQuickToolDlg::OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu) {
    EdgeLog(_T("OnInitMenuPopup popup=0x%p jump=0x%p exeEmpty=%d"),         // 树菜单懒填充取证（QTL_log.flag 门控）v1.0.164
            (void*)(pPopupMenu?pPopupMenu->GetSafeHmenu():NULL),
            (void*)m_hIconJumpMenu,m_sIconJumpExe.IsEmpty()?1:0);
    CDialogEx::OnInitMenuPopup(pPopupMenu, nIndex, bSysMenu);
    IconJumpInitMenuPopup(pPopupMenu, nIndex, bSysMenu);    // 内部自判 HMENU：非「最近打开」子菜单直接返回
}

// 弹输入框重命名分组（分组条双击/菜单"重命名分组"共用）2026.10.26
void CQuickToolDlg::RenameIconGroup(int a_iIdx){
    QT_ICON_GROUP* pGroup=GetIconGroup(a_iIdx);
    if(!pGroup) return;
    CString sName=pGroup->sName;
    CInputBox dlg(QtLS(QT_TXT_INP_RENAME_GROUP),QtLS(QT_TXT_INP_GROUP_NAME),&sName);
    if(dlg.DoModal()!=IDOK||sName.IsEmpty()||sName==pGroup->sName) return;
    // 目录名随组名同步（磁盘可读性）；撞他组/无主同名目录则后缀，改名失败保留旧目录（功能无损）2026.10.31
    CString sNewDir=QtSanitizeDirName(sName);
    CString sBase=sNewDir;
    for(int iTry=2;;iTry++){
        BOOL bClash=FALSE;
        for(int k=0;k<GetIconGroupCount()&&!bClash;k++){
            QT_ICON_GROUP* pG=GetIconGroup(k);
            if(pG&&pG!=pGroup&&pG->sDir.CompareNoCase(sNewDir)==0) bClash=TRUE;
        }
        if(!bClash&&sNewDir.CompareNoCase(pGroup->sDir)!=0){
            WIN32_FIND_DATA fd={0};                   // 磁盘无主同名目录也不占用（自己的旧目录不算撞）
            HANDLE hFind=FindFirstFile(GetIconDir()+sNewDir,&fd);
            if(hFind!=INVALID_HANDLE_VALUE){
                FindClose(hFind);
                bClash=TRUE;
            }
        }
        if(!bClash) break;
        sNewDir=Format(_T("%s_%d"),sBase,iTry);
    }
    if(sNewDir!=pGroup->sDir){
        CString sOldPath=GetIconDir()+pGroup->sDir;
        CString sNewPath=GetIconDir()+sNewDir;
        if(MoveFile(sOldPath,sNewPath)){            // 目录改名（同卷 MoveFile 有效）；占用失败保留旧目录
            for(int i=0;i<pGroup->aLnks.GetSize();i++)
                pGroup->aLnks[i]=sNewPath+_T("\\")+GetFileName(pGroup->aLnks[i]);
            pGroup->sDir=sNewDir;
        }
    }
    pGroup->sName=sName;
    SaveIconGroups();
    if(pGroup->hBar) ::InvalidateRect(pGroup->hBar,NULL,TRUE);
}

// 分组条通知：右键弹分组管理菜单 / 双击重命名 2026.10.26
LRESULT CQuickToolDlg::OnGroupBarNotify(WPARAM a_wParam,LPARAM a_lParam){   // 参数补 a_ 前缀（FR-6.13）2026.11.06
    int iIdx=(int)LOWORD(a_wParam);
    int iAct=(int)HIWORD(a_wParam);
    CPoint pntScreen((short)LOWORD(a_lParam),(short)HIWORD(a_lParam));
    if(!GetIconGroup(iIdx)) return 0;
    if(iAct==QT_GB_ACT_RENAME){
        RenameIconGroup(iIdx);
    }else{
        ShowGroupMenu(iIdx,pntScreen);
    }
    return 0;
}

// 添加分组（右键菜单）：弹输入框取名，缺省高度两行图标，追加到末尾 2026.10.26
void CQuickToolDlg::OnPopmenuGrpAdd(){
    CString sName;
    CInputBox dlg(QtLS(QT_TXT_INP_NEW_GROUP),QtLS(QT_TXT_INP_GROUP_NAME),&sName);
    if(dlg.DoModal()!=IDOK||sName.IsEmpty()) return;
    AppendIconGroup(sName,QT_GROUP_DEF_H);
    LayoutIconPanel();
    SaveIconGroups();
}

// 重命名分组（右键菜单，目标是右键所在分组）2026.10.26
void CQuickToolDlg::OnPopmenuGrpRename(){
    int iGroup=m_iIconMouseGroup;
    m_iIconMouseGroup=-1;
    RenameIconGroup(iGroup);
}

// 删除分组（右键菜单）：确认后组内 .lnk 一并删除（原文件保留）2026.10.26
void CQuickToolDlg::OnPopmenuGrpDelete(){
    int iGroup=m_iIconMouseGroup;
    m_iIconMouseGroup=-1;
    QT_ICON_GROUP* pGroup=GetIconGroup(iGroup);
    if(!pGroup) return;
    if(GetIconGroupCount()<=1) return;                 // 至少保留一个分组
    if(AfxMessageBox(Format(QtLS(QT_TXT_MSG_DEL_GROUP),pGroup->sName,(int)pGroup->aLnks.GetSize()),MB_YESNO)!=IDYES) return;
    RemoveIconGroup(iGroup);
    LayoutIconPanel();
    SaveIconSort();
}

// 保存图标区宽度 2026.10.20
void CQuickToolDlg::SaveIconWidth(){
    CIniFile iniFile;
    iniFile.Load(GetAppExePath()+_T("Config.ini"));
    iniFile.SetVarInt(ICON_INI_SECTION,_T("PanelWidth"),m_iIconWidth);
    iniFile.Save();
}

// 从图标区删除（右键菜单）2026.10.20/10.26
void CQuickToolDlg::OnPopmenuIconDelete(){
    int iGroup=m_iIconMouseGroup;
    int iItem=m_iIconMouseItem;
    m_iIconMouseGroup=-1;
    m_iIconMouseItem=-1;
    if(iItem<0) return;
    if(AfxMessageBox(Format(QtLS(QT_TXT_MSG_DEL_ICON),GetIconTip(iGroup,iItem)),MB_YESNO)==IDYES){
        RemoveIconItem(iGroup,iItem);
    }
}

// 打开图标目标所在位置（右键菜单）2026.10.20/10.26
void CQuickToolDlg::OnPopmenuIconOpenFolder(){
    int iGroup=m_iIconMouseGroup;
    int iItem=m_iIconMouseItem;
    m_iIconMouseGroup=-1;
    m_iIconMouseItem=-1;
    QT_ICON_GROUP* pGroup=GetIconGroup(iGroup);
    if(!pGroup||iItem<0||iItem>=pGroup->aLnks.GetSize()) return;
    CString sTarget=GetShortcutTargetPath(pGroup->aLnks[iItem]);
    if(FileExists(sTarget)){
        ShellExecute(NULL,_T("open"),_T("explorer.exe"),_T("/select,")+sTarget,_T(""),SW_SHOWNORMAL);
    } else if(DirectoryExists(sTarget)){
        ShellExecute(NULL,_T("open"),sTarget,NULL,NULL,SW_SHOWNORMAL);
    }
}

// 复制图标目标路径到剪贴板（右键菜单）：.lnk 指向的目标文件完整路径（非 .lnk/解析失败为原路径），
// 与树右键「复制路径」同语义：复用 GetShortcutTargetPath+CopyTextToClipboard 2026.12.09
void CQuickToolDlg::OnPopmenuIconCopyPath(){
    int iGroup=m_iIconMouseGroup;
    int iItem=m_iIconMouseItem;
    m_iIconMouseGroup=-1;
    m_iIconMouseItem=-1;
    QT_ICON_GROUP* pGroup=GetIconGroup(iGroup);
    if(!pGroup||iItem<0||iItem>=pGroup->aLnks.GetSize()) return;
    CopyTextToClipboard(GetShortcutTargetPath(pGroup->aLnks[iItem]));
}

// 修改图标项属性（右键菜单）：系统快捷方式属性页可改目标/起始位置/图标 2026.10.21
// 取消（.lnk 未变）则不动列表；真修改则整体重建——不能用 CImageList::Remove 删旧图，
// Remove 会把后续图标整体前移而组内图像索引不同步，导致全部图标错位/清空 2026.10.21
void CQuickToolDlg::OnPopmenuIconProperty(){
    int iGroup=m_iIconMouseGroup;
    int iItem=m_iIconMouseItem;
    m_iIconMouseGroup=-1;
    m_iIconMouseItem=-1;
    QT_ICON_GROUP* pGroup=GetIconGroup(iGroup);
    if(!pGroup) return;
    if(iItem<0||iItem>=pGroup->aLnks.GetSize()) return;
    CString sLnk=pGroup->aLnks[iItem];

    // 记录属性页打开前的 .lnk 修改时间，用于识别"取消/未改动" 2026.10.21
    FILETIME ftOld={0};
    WIN32_FIND_DATA fd={0};
    HANDLE hFind=FindFirstFile(sLnk,&fd);
    if(hFind!=INVALID_HANDLE_VALUE){
        ftOld=fd.ftLastWriteTime;
        FindClose(hFind);
    }

    // SHObjectProperties 以模态方式打开 .lnk 的属性页（目标/起始位置/更改图标），
    // 返回即表示页已关闭（不管是否修改）2026.10.21
    BOOL bOk=SHObjectProperties(m_hWnd,SHOP_FILEPATH,sLnk,NULL);
    if(!bOk){
        AfxMessageBox(QtLS(QT_TXT_MSG_PROP_FAIL));
        return;
    }

    // 修改时间未变说明点了取消（或未实际保存），保持原样；
    // 系统落盘可能有短暂延迟，最多等 1 秒 2026.10.21
    BOOL bChanged=FALSE;
    for(int i=0;i<10;i++){
        hFind=FindFirstFile(sLnk,&fd);
        if(hFind!=INVALID_HANDLE_VALUE){
            bChanged=(CompareFileTime(&fd.ftLastWriteTime,&ftOld)!=0);
            FindClose(hFind);
        }
        if(bChanged) break;
        Sleep(100);
    }
    if(!bChanged) return;

    // 属性确实被修改：整体重建图标区（LoadIconBar 按文件名序号+分组配置重载，
    // 各组图像列表与数据数组索引天然一致，Tooltip 随组内 aLnks 同步）2026.10.21/10.26
    LoadIconBar();
}


void CQuickToolDlg::OnExit(){
    //PostQuitMessage(0);
    EndDialog(0);
}

void CQuickToolDlg::OnAbout(){
    m_bAboutOpen = TRUE;                    // 关于窗模态中：门把手唤出链挂起（v1.0.75）2026.10.29
    CAboutDlg dlg;
    dlg.DoModal();
    m_bAboutOpen = FALSE;
}

// void CQuickToolDlg::OnEnterMenuLoop(BOOL bIsTrackPopupMenu){
//     KillTimer(1);
//     CDialogEx::OnEnterMenuLoop(bIsTrackPopupMenu);
// }
// 
// void CQuickToolDlg::OnExitMenuLoop(BOOL bIsTrackPopupMenu){
//     SetTimer(1, 200, NULL);
//     CDialogEx::OnExitMenuLoop(bIsTrackPopupMenu);
// }

void CQuickToolDlg::ClearIconList(){
    m_ilTreeImages.DeleteImageList();
    // 32bpp per-pixel Alpha（2026.11.10）：旧 ILC_COLOR24 丢 Alpha 通道，暗主题下图标
    // 透明像素被底色/白色填充露白块（原 SetBkColor 填底色只是症状掩盖）；32bpp 列表
    // 由 comctl 自动 per-pixel 混合，底色 CLR_NONE 透明
    m_ilTreeImages.Create(16,16,ILC_COLOR32,5,5);
    m_ilTreeImages.SetBkColor(CLR_NONE);

    m_tvwFolder.SetImageList(&m_ilTreeImages,TVSIL_NORMAL);
}

HTREEITEM CQuickToolDlg::AddTreeNode(HTREEITEM a_hParentNode,CString a_sFileName,CString a_sName,int a_iIcon){
    // 新建节点
    TVINSERTSTRUCT tvBoot;
    tvBoot.hParent=a_hParentNode;
    tvBoot.hInsertAfter=NULL;
    tvBoot.item.mask=TVIF_TEXT;
    tvBoot.item.pszText=a_sName.GetBuffer();
    tvBoot.hInsertAfter=m_tvwFolder.InsertItem(&tvBoot);                      // 新建节点

//             m_tvwFolder.SetItemData(tvBoot.hInsertAfter,(DWORD_PTR)a_pPack);
    m_aAllPath.push_back(a_sFileName);
    m_tvwFolder.SetItemData(tvBoot.hInsertAfter,(DWORD_PTR)&*m_aAllPath.rbegin());
    m_tvwFolder.SetItemImage(tvBoot.hInsertAfter,a_iIcon,a_iIcon);
    return tvBoot.hInsertAfter;
}

// 加载文件夹的所有文件 2022.3.17
// void CQuickToolDlg::LoadFolder(CString a_sPath,HTREEITEM a_hParentNode){
//     CFileFind ff;
//     CString szDir=a_sPath;
//     if (szDir.Right(1)!=_T("\\")) szDir+=_T("\\");
//     szDir+=_T("*.*");
// 
//     BOOL bfile=ff.FindFile(szDir);
//     while (bfile)
//     {
//         if (m_bStop) return;
//         bfile=ff.FindNextFile();
//         CString sFileName=ff.GetFilePath();
//         CString sName=GetFileName(sFileName);
//         // 得到文件升图标
//         SHFILEINFO sfi;
//         SHGetFileInfo(sFileName, 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON);
//         // 添加文件图标到 m_ilTreeImages
//         int iIconIndex = m_ilTreeImages.Add(sfi.hIcon);
//         DestroyIcon(sfi.hIcon);
//         if (ff.IsDirectory()&&!ff.IsDots()) {
//             HTREEITEM hItem=AddTreeNode(a_hParentNode,sFileName,sName,iIconIndex);
//             LoadFolder(ff.GetFilePath(),hItem);
//         }
//         if (!ff.IsDots()&&!ff.IsDirectory()) {
//             HTREEITEM hItem=AddTreeNode(a_hParentNode,sFileName,sName,iIconIndex);
//         }
//         //else if(!ff.IsDots()&&!ff.IsDirectory())  FindFile(ff.GetFilePath());
//     }
//     ff.Close();
// }

// 加载文件夹的所有文件 【修复完整版】
void CQuickToolDlg::LoadFolder(CString a_sPath, HTREEITEM a_hParentNode)
{
    // 停止标记
    if (m_bStop) return;

    CFileFind ff;
    CString szDir = a_sPath;

    // 路径格式化
    if (szDir.Right(1) != _T("\\"))
        szDir += _T("\\");
    szDir += _T("*.*");

    // 开始查找
    BOOL bfile = ff.FindFile(szDir);
    while (bfile)    {
        if (m_bStop)        {
            ff.Close();
            return;
        }
        bfile = ff.FindNextFile();

        CString sFileName = ff.GetFilePath();
        CString sName = ff.GetFileName();
        // 跳过 . 和 ..
        if (ff.IsDots()) {
            continue;
        }

        int iIconIndex = 0;
        // ==========================
        // 获取图标（安全版）
        // ==========================
        SHFILEINFO sfi = { 0 };
        if (SHGetFileInfo(sFileName, 0, &sfi, sizeof(sfi),
            SHGFI_ICON | SHGFI_SMALLICON))        {
            iIconIndex = m_ilTreeImages.Add(QtEnsureIconAlpha(sfi.hIcon));   // 伪 32bpp Alpha 修复（树列表已 32bpp 防图标消失）2026.11.10
            DestroyIcon(sfi.hIcon); // 用完立刻销毁
        }

        // ==========================
        // 目录：加节点+占位子节点（惰性加载：不再递归，展开时才加载本层子项，v1.0.74）2026.10.29
        // ==========================
        if (ff.IsDirectory())        {
            HTREEITEM hItem = AddTreeNode(a_hParentNode, sFileName, sName, iIconIndex);
            m_tvwFolder.InsertItem(QT_TREE_DUMMY_TEXT, hItem);  // 占位子节点：无路径数据不入 m_aAllPath，仅为展开箭头
        }
        // ==========================
        // 文件：添加节点
        // ==========================
        else        {
            AddTreeNode(a_hParentNode, sFileName, sName, iIconIndex);
        }
    }

    ff.Close();
}

// 惰性加载：文件夹展开前把占位子节点换成本层真实子项（v1.0.74）2026.10.29
// 真实节点 item data 恒非空（AddTreeNode 设 m_aAllPath 元素指针），占位按
// “文本为占位串+唯一子项+data 空”三重判定；收缩动作与已加载节点不动作
void CMyTreeCtrl::OnTvnItemExpanding(NMHDR* pNMHDR, LRESULT* pResult){
    LPNMTREEVIEW pNM=(LPNMTREEVIEW)pNMHDR;
    *pResult=0;
    if(pNM->action!=TVE_EXPAND) return;                       // 只处理展开
    HTREEITEM hItem=pNM->itemNew.hItem;
    if(!hItem) return;
    HTREEITEM hChild=GetChildItem(hItem);
    if(!hChild) return;
    if(GetItemText(hChild).Compare(QT_TREE_DUMMY_TEXT)!=0) return;  // 已加载（真实子项）
    if(GetNextSiblingItem(hChild)) return;                     // 多子项必非占位
    if(GetItemData(hChild)!=NULL) return;                      // 占位无数据（三重判定收口）
    DeleteItem(hChild);
    CString* pPath=(CString*)GetItemData(hItem);
    if(pPath&&m_pOwner) m_pOwner->LoadFolder(*pPath,hItem);    // 只加载本层（子目录再挂占位）
}

void CQuickToolDlg::RemoveSubtreePaths(HTREEITEM hNode) {
    HTREEITEM hChild = m_tvwFolder.GetChildItem(hNode);
    while (hChild) {
        RemoveSubtreePaths(hChild);
        CString* pPath = (CString*)m_tvwFolder.GetItemData(hChild);
        if (pPath) m_aAllPath.remove(*pPath);
        HTREEITEM hNext = m_tvwFolder.GetNextSiblingItem(hChild);
        m_tvwFolder.DeleteItem(hChild);
        hChild = hNext;
    }
}

void CQuickToolDlg::RefreshTree(HTREEITEM hNode, const CString& sSelectPath) {
    // 保存水平滚动位置，避免 EnsureVisible 导致横向滚动
    SCROLLINFO si = { sizeof(SCROLLINFO) };
    si.fMask = SIF_POS;
    m_tvwFolder.GetScrollInfo(SB_HORZ, &si);
    int iHScroll = si.nPos;

    if (hNode == NULL) {
        // 全量刷新
        CString sSavedPath;
        HTREEITEM hSel = m_tvwFolder.GetSelectedItem();
        if (hSel) sSavedPath = *(CString*)m_tvwFolder.GetItemData(hSel);
        CString sSelect = sSelectPath.IsEmpty() ? sSavedPath : sSelectPath;

        m_tvwFolder.DeleteAllItems();
        m_aAllPath.clear();
        ClearIconList();
        for (int i = 0; i < m_aViewPath.GetCount(); i++) {
            LoadFolder(m_aViewPath[i], NULL);
        }

        if (!sSelect.IsEmpty()) {
            HTREEITEM hItem = FindTreeItemByPath(sSelect);
            if (hItem) {
                m_tvwFolder.EnsureVisible(hItem);
                m_tvwFolder.SelectItem(hItem);
            }
        }
    } else {
        // 节点级刷新：刷新 hNode 的子节点
        CString sDirPath = *(CString*)m_tvwFolder.GetItemData(hNode);
        RemoveSubtreePaths(hNode);
        LoadFolder(sDirPath, hNode);
        m_tvwFolder.Expand(hNode, TVE_EXPAND);

        if (!sSelectPath.IsEmpty()) {
            HTREEITEM hItem = FindTreeItemByPath(sSelectPath);
            if (hItem) {
                m_tvwFolder.EnsureVisible(hItem);
                m_tvwFolder.SelectItem(hItem);
            }
        }
    }

    // 恢复水平滚动位置
    m_tvwFolder.SetScrollPos(SB_HORZ, iHScroll);
}

// 单目录一层同步刷新（拖放/移动/新建链路专用，v1.0.89）2026.11.01
// 与 RefreshTree 节点级重载的本质区别：不删除重建目标目录的子树——已展开子目录
// 的展开态与其已加载内容、兄弟根目录全部原样保持；只对目标目录的直接子项做差分：
// 删磁盘上已消失的、补树中缺失的。a_hNode 为 NULL 表示顶层（顶层条目即各视图
// 目录的内容，树中无根节点本体，多根时逐根按「父目录精确匹配」分段差分）；目标
// 节点未加载过（折叠+占位在）直接返回（惰性加载展开时自然取新内容，零重建），
// 已加载后折叠的照常差分（视觉零变化、数据保新鲜）。目标目录自身已从磁盘消失
// 时仅手术式移除该节点。
void CQuickToolDlg::RefreshTreeOneLevel(HTREEITEM a_hNode, const CString& a_sSelectPath) {
    // 顶层=第一个视图目录（无节点本体）；根路径为空则树本就为空
    CString sDirPath;
    if (a_hNode) {
        CString* pPath = (CString*)m_tvwFolder.GetItemData(a_hNode);
        if (!pPath) return;
        sDirPath = *pPath;
    } else {
        sDirPath = GetFirstPath();
        if (sDirPath.IsEmpty()) return;
    }

    // 目标目录已消失：手术式移除节点后返回（不重载任何其他目录）
    if (!DirectoryExists(sDirPath)) {
        if (a_hNode) {
            RemoveSubtreePaths(a_hNode);
            CString* pSelf = (CString*)m_tvwFolder.GetItemData(a_hNode);
            if (pSelf) m_aAllPath.remove(*pSelf);
            HTREEITEM hParent = m_tvwFolder.GetParentItem(a_hNode);
            m_tvwFolder.DeleteItem(a_hNode);
            if (hParent) m_tvwFolder.SelectItem(hParent);
        }
        return;
    }

    // 节点级：折叠态处理——未加载过（占位子节点在）直接返回（展开时惰性加载自然
    // 取新，零重建）；已加载后折叠的照常差分：子项隐藏、变更不可见（视觉零变化），
    // 但数据保持新鲜，展开即见新项（v1.0.89）2026.11.01
    if (a_hNode) {
        UINT uState = m_tvwFolder.GetItemState(a_hNode, TVIS_EXPANDED);
        if (!(uState & TVIS_EXPANDED)) {
            HTREEITEM hChild = m_tvwFolder.GetChildItem(a_hNode);
            if (hChild) {
                BOOL bDummy = (m_tvwFolder.GetItemText(hChild).Compare(QT_TREE_DUMMY_TEXT) == 0)
                              && m_tvwFolder.GetNextSiblingItem(hChild) == NULL
                              && m_tvwFolder.GetItemData(hChild) == NULL;
                if (bDummy) return;
            }
        }
    }

    // 保存水平滚动位置，避免 EnsureVisible 导致横向滚动
    SCROLLINFO si = { sizeof(SCROLLINFO) };
    si.fMask = SIF_POS;
    m_tvwFolder.GetScrollInfo(SB_HORZ, &si);
    int iHScroll = si.nPos;

    if (!a_hNode) {
        // ==================== 顶层（多视图目录）逐根差分 ====================
        // 顶层条目按所属视图目录分段（前缀匹配）；每根只差分自己的段：
        // 删磁盘已消失的、记下缺失的；缺失项按根序补插到该根段尾（段空落树尾，
        // 与 RefreshTree 全量重建的根序分组约定一致）。嵌套根属病态配置：
        // 差分后条目仍在（可能挪到段尾），不丢数据。
        int iRootCount = (int)m_aViewPath.GetSize();
        vector<vector<CString> > aRootDisks(iRootCount);
        for (int iRoot = 0; iRoot < iRootCount; iRoot++) {
            CString sRoot = m_aViewPath[iRoot];
            if (sRoot.Right(1) != _T("\\")) sRoot += _T("\\");
            if (!DirectoryExists(sRoot)) continue;
            CFileFind ffRoot;
            CString szRoot = sRoot + _T("*.*");
            BOOL bRootFile = ffRoot.FindFile(szRoot);
            while (bRootFile) {
                bRootFile = ffRoot.FindNextFile();
                if (m_bStop) { ffRoot.Close(); return; }
                if (ffRoot.IsDots()) continue;
                aRootDisks[iRoot].push_back(ffRoot.GetFilePath());
            }
            ffRoot.Close();
        }
        // 删磁盘已消失的顶层条目（存活者从所属根名集中除去，余=待补插）
        // 条目归属判定=其父目录恰好等于某视图根（精确匹配）：嵌套根（根2在根1内）
        // 的条目仍归其真父根，不会被外层根的差分误删；父目录不属任何根的条目原样保留
        for (HTREEITEM hChild = m_tvwFolder.GetRootItem(); hChild; ) {
            HTREEITEM hNext = m_tvwFolder.GetNextSiblingItem(hChild);
            CString* pPath = (CString*)m_tvwFolder.GetItemData(hChild);
            if (pPath) {
                int iSlash = pPath->ReverseFind(_T('\\'));
                CString sParent = (iSlash >= 0) ? pPath->Left(iSlash + 1) : CString(_T(""));
                int iBelong = -1;
                for (int iRoot = 0; iRoot < iRootCount && iBelong < 0; iRoot++) {
                    CString sRoot = m_aViewPath[iRoot];
                    if (sRoot.Right(1) != _T("\\")) sRoot += _T("\\");
                    if (sParent.CompareNoCase(sRoot) == 0) iBelong = iRoot;
                }
                bool bFound = false;
                if (iBelong >= 0) {
                    for (size_t i = 0; i < aRootDisks[iBelong].size(); i++) {
                        if (aRootDisks[iBelong][i].CompareNoCase(*pPath) == 0) {
                            bFound = true;
                            aRootDisks[iBelong].erase(aRootDisks[iBelong].begin() + i);
                            break;
                        }
                    }
                }
                if (!bFound && iBelong >= 0) {
                    RemoveSubtreePaths(hChild);
                    m_aAllPath.remove(*pPath);
                    m_tvwFolder.DeleteItem(hChild);
                }
            }
            hChild = hNext;
        }
        // 按根序补插缺失项（段尾锚=父目录恰为该根的最后一个存活顶层条目）
        for (int iRoot = 0; iRoot < iRootCount; iRoot++) {
            if (aRootDisks[iRoot].empty()) continue;
            CString sRoot = m_aViewPath[iRoot];
            if (sRoot.Right(1) != _T("\\")) sRoot += _T("\\");
            HTREEITEM hAnchor = NULL;
            for (HTREEITEM h = m_tvwFolder.GetRootItem(); h; h = m_tvwFolder.GetNextSiblingItem(h)) {
                CString* pPath = (CString*)m_tvwFolder.GetItemData(h);
                if (!pPath) continue;
                int iSlash = pPath->ReverseFind(_T('\\'));
                CString sParent = (iSlash >= 0) ? pPath->Left(iSlash + 1) : CString(_T(""));
                if (sParent.CompareNoCase(sRoot) == 0) hAnchor = h;
            }
            for (size_t i = 0; i < aRootDisks[iRoot].size(); i++) {
                InsertTreeNodeOneLevel(NULL, aRootDisks[iRoot][i], hAnchor);  // 顶层插到锚点之后（段内保序）
                hAnchor = FindTreeItemByPath(aRootDisks[iRoot][i]);           // 追加后锚点前移（段内顺序）
            }
        }
    } else {
        // ==================== 节点级（单目录）一层差分 ====================
        // 1) 扫目标目录一层取名集（大小写不敏感比对，兼容磁盘目录名大小写变化）
        vector<CString> aDiskNames;
        CFileFind ff;
        CString szDir = sDirPath;
        if (szDir.Right(1) != _T("\\")) szDir += _T("\\");
        szDir += _T("*.*");
        BOOL bFile = ff.FindFile(szDir);
        while (bFile) {
            bFile = ff.FindNextFile();
            if (m_bStop) { ff.Close(); return; }
            if (ff.IsDots()) continue;
            aDiskNames.push_back(ff.GetFilePath());
        }
        ff.Close();

        // 2) 遍历直接子节点：磁盘上已消失的手术式移除；仍存在的从名集中除去（余=待补插）
        for (HTREEITEM hChild = m_tvwFolder.GetChildItem(a_hNode); hChild; ) {
            HTREEITEM hNext = m_tvwFolder.GetNextSiblingItem(hChild);
            CString* pPath = (CString*)m_tvwFolder.GetItemData(hChild);
            if (pPath) {
                bool bFound = false;
                for (size_t i = 0; i < aDiskNames.size(); i++) {
                    if (aDiskNames[i].CompareNoCase(*pPath) == 0) { bFound = true; aDiskNames.erase(aDiskNames.begin() + i); break; }
                }
                if (!bFound) {
                    RemoveSubtreePaths(hChild);                      // 递归清子孙路径（子目录可能已展开加载）
                    m_aAllPath.remove(*pPath);
                    m_tvwFolder.DeleteItem(hChild);
                }
            }
            hChild = hNext;
        }

        // 3) 补插树中缺失的磁盘项（目录挂 QT_TREE_DUMMY_TEXT 占位，做法同 LoadFolder）
        for (size_t i = 0; i < aDiskNames.size(); i++) {
            InsertTreeNodeOneLevel(a_hNode, aDiskNames[i]);
        }
    }

    // 4) 选中定位（缺省保持当前选中不动作）
    if (!a_sSelectPath.IsEmpty()) {
        HTREEITEM hItem = FindTreeItemByPath(a_sSelectPath);
        if (hItem) {
            m_tvwFolder.EnsureVisible(hItem);
            m_tvwFolder.SelectItem(hItem);
        }
    }

    // 恢复水平滚动位置
    m_tvwFolder.SetScrollPos(SB_HORZ, iHScroll);
}

// 单条目插树（RefreshTreeOneLevel 差分补插共用）：取小图标、路径入 m_aAllPath、
// 目录挂 QT_TREE_DUMMY_TEXT 占位子节点；a_hParent=NULL 且 a_hAfter=NULL 时为顶层
// 末尾追加，顶层带锚点时插到 a_hAfter 之后（段内保持根序分组）（v1.0.89）2026.11.01
HTREEITEM CQuickToolDlg::InsertTreeNodeOneLevel(HTREEITEM a_hParent, const CString& a_sPath, HTREEITEM a_hAfter) {
    SHFILEINFO sfi = { 0 };
    int iIconIndex = 0;
    if (SHGetFileInfo(a_sPath, 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON)) {
        iIconIndex = m_ilTreeImages.Add(QtEnsureIconAlpha(sfi.hIcon));   // 伪 32bpp Alpha 修复 2026.11.10
        DestroyIcon(sfi.hIcon);
    }
    // 顶层带锚点：插到锚点之后（同层）；其余形态（含节点级）与 AddTreeNode 一致末尾追加
    HTREEITEM hItem = NULL;
    if (a_hParent == NULL && a_hAfter) {
        TVINSERTSTRUCT tvIns = { 0 };
        tvIns.hParent = NULL;
        tvIns.hInsertAfter = a_hAfter;
        tvIns.item.mask = TVIF_TEXT;
        tvIns.item.pszText = GetFileName(a_sPath).GetBuffer();
        hItem = m_tvwFolder.InsertItem(&tvIns);
        if (hItem) {
            m_aAllPath.push_back(a_sPath);
            m_tvwFolder.SetItemData(hItem, (DWORD_PTR)&*m_aAllPath.rbegin());
            m_tvwFolder.SetItemImage(hItem, iIconIndex, iIconIndex);
        }
    } else {
        hItem = AddTreeNode(a_hParent, a_sPath, GetFileName(a_sPath), iIconIndex);
    }
    if (hItem && (GetFileAttributes(a_sPath) & FILE_ATTRIBUTE_DIRECTORY)) {
        m_tvwFolder.InsertItem(QT_TREE_DUMMY_TEXT, hItem);           // 占位子节点：仅为展开箭头
    }
    return hItem;
}


void CQuickToolDlg::OnRefresh(){
    RefreshTree();
}

// 根据路径查找树节点
HTREEITEM CQuickToolDlg::FindTreeItemByPath(CString sPath, HTREEITEM hParent) {
    // v1.0.166 尾随反斜杠归一：子节点 data=ff.GetFilePath()（无尾随\），根节点=Config
    // Path（有尾随\），查询方多在补 \ 后传入——两侧各自取副本 TrimRight 后再比较
    //（不改存储数据），修复图标拖到深层文件夹后 hTarget=NULL 刷错根、树不即时显示
    //（需手动刷新才见新文件） v1.0.166
    sPath.TrimRight(_T('\\'));
    HTREEITEM hChild = hParent ? m_tvwFolder.GetChildItem(hParent) : m_tvwFolder.GetRootItem();
    while(hChild){
        CString* pItemPath = (CString*)m_tvwFolder.GetItemData(hChild);
        if(pItemPath){
            CString sItemNorm = *pItemPath;                 // 局部副本归一，不动存储串
            sItemNorm.TrimRight(_T('\\'));
            if(sItemNorm.CompareNoCase(sPath) == 0) return hChild;   // 占位节点 data 为空：跳过防空指针解引用（v1.0.89）2026.11.01
        }
        HTREEITEM hFound = FindTreeItemByPath(sPath, hChild);
        if(hFound) return hFound;
        hChild = m_tvwFolder.GetNextSiblingItem(hChild);
    }
    return NULL;
}

// 运行程序并且等待返回 2021.9.3
bool ExecuteCommand(CString a_sProgram,CString a_sParams,CString a_sPath) {
    SHELLEXECUTEINFO sei;
    memset(&sei,0,sizeof(SHELLEXECUTEINFO));
    sei.cbSize=sizeof(SHELLEXECUTEINFO);
    sei.fMask=SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb=_T("open");
    sei.lpFile=(a_sProgram.GetBuffer(0));

    sei.lpParameters=a_sParams;
    sei.lpDirectory=a_sPath;
    sei.nShow=SW_HIDE;
    if (!ShellExecuteEx(&sei)) {
//         printf(_T("HaoZipC 程序启动失败,确认%s是存在的可执行程序。"),a_sProgram));

        return false;
    }
    WaitForSingleObject(sei.hProcess,INFINITE);
    CloseHandle(sei.hProcess);
    return true;
}

// CreateFileShortcut 已删除（FR-6.5）2026.11.06：全工程零调用零声明的死代码，
// 且实现有 SetPath(lpszWorkDir) 覆盖目标、保存路径尾部误加 "\\" 两处缺陷——删除比修补更净。
// （v1.0.146：tagShortcutInfo 结构定义上移至 GetIconTip 前——栈上实例化需完整类型）

// 获取快捷方式文件的地址 2022.3.18

BOOL GetShortcutFileInfo(LPCTSTR lpszFileName,OUT tagShortcutInfo* a_pShortcutInfo){
    HRESULT hr;
    IShellLink     *pLink;  //IShellLink接口指针  
    IPersistFile   *ppf; //IPersisFil接口指针  
    //创建IShellLink接口  

    hr = CoCreateInstance(CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,IID_IShellLink,(void**)&pLink);
    if (FAILED(hr))
        return FALSE;

    //从IShellLink接口得到IPersistFile接口  
    hr = pLink->QueryInterface(IID_IPersistFile,(void**)&ppf);
    if (FAILED(hr)) {
        pLink->Release();
        return FALSE;
    }

    hr = ppf->Load(lpszFileName,STGM_READ);    // 误传 TRUE(=STGM_WRITE) 改只读（FR-6.4）2026.11.06
    TCHAR sTemp[MAX_PATH];
    pLink->GetDescription(sTemp,MAX_PATH);
    a_pShortcutInfo->sDesc=sTemp;
    pLink->GetShowCmd(&a_pShortcutInfo->iCmd);
    memset(sTemp,0,MAX_PATH);
    WIN32_FIND_DATA fdFindData;
    pLink->GetPath(sTemp,MAX_PATH,&fdFindData,0);
    a_pShortcutInfo->sPath=sTemp;

    ppf->Release();
    pLink->Release();
    return SUCCEEDED(hr);
}

void CQuickToolDlg::OnClickTvwFolder(NMHDR *pNMHDR,LRESULT *pResult)
{
    CPoint point;
    GetCursorPos(&point);
    m_tvwFolder.ScreenToClient(&point);
    UINT uFlags;
    HTREEITEM CurrentItem;
    CurrentItem=m_tvwFolder.HitTest(point,&uFlags);
    if(!CurrentItem) return;
    CString* pFileName=(CString*)m_tvwFolder.GetItemData(CurrentItem);
    if(!pFileName) return;                       // 占位子节点无数据（懒加载占位），防 NULL 解引用（FR-6.7）2026.11.06
    CString sFileName = *pFileName;
    if(DirectoryExists(sFileName) && !(uFlags & TVHT_ONITEMBUTTON)){
        m_tvwFolder.Expand(CurrentItem, TVE_TOGGLE);
    }
    else if(FileExists(sFileName)){
        //AfxMessageBox(s);
        sFileName.MakeLower();
        if(sFileName.Right(4)==_T(".lnk")){
            tagShortcutInfo siInfo;
            GetShortcutFileInfo(sFileName.GetBuffer(0),&siInfo);
            sFileName =siInfo.sPath;
        }
        if(IsToggleDesktopScf(sFileName)){ LaunchToggleDesktop(); *pResult=0; return; }  // 显示桌面 .scf：自实现切换 2026.10.30
        CString sPath=GetFilePath(sFileName);
        // 改变当前目录
        //SetCurrentDirectory(sPath);
        HINSTANCE hInstTree=ShellExecute(NULL,_T("open"), sFileName.GetBuffer(),_T(""),sPath.GetBuffer(),SW_SHOWNORMAL);
        if((INT_PTR)hInstTree>32){ g_theCatalog.RecordLaunch(sFileName);   // v1.0.93 启动埋点（.lnk 已解目标全路径；非 exe 入口过滤）
            QtJumpReportSelf(std::wstring(sFileName.GetString()));   // v1.0.150 文档打开上报 Jump List（exe/.lnk 内部自滤）
        }
    }
    *pResult = 0;
}

void CQuickToolDlg::OnMenuPathManage()
{
    CDlgPathManage dlg(&m_aViewPath);
    if(dlg.DoModal()==IDOK){
        SaveConfig();
        OnRefresh();
    }
}

void CQuickToolDlg::OnRclickTvwFolder(NMHDR* pNMHDR, LRESULT* pResult){
    CPoint pntPoint;
    GetCursorPos(&pntPoint);
    CMenu menu;
    VERIFY(menu.LoadMenu(IDR_MENU_POP));

    // 记录右键选择的节点 2024.3.4
    UINT uFlags;
    CPoint pntRightFolder=pntPoint;
    m_tvwFolder.ScreenToClient(&pntRightFolder);
    m_hRightMouseItem = m_tvwFolder.HitTest(pntRightFolder,&uFlags);

    CMenu* pPopup = menu.GetSubMenu(0);
    ASSERT(pPopup != NULL);
    QtLocalizeMenu(pPopup);                                 // 弹出前按当前语言取词 2026.10.22
    // v1.0.164 树右键「最近打开」子菜单（与窗口列表/图标区同款逻辑）：.lnk 节点解析目标 exe、
    // .exe 节点用自身（其余类型不加=图标区「非 .exe 不加」同规则），空占位子菜单居第一位，
    // 展开时经主对话框 OnInitMenuPopup→IconJumpInitMenuPopup 懒填充，点击 200+i/8 命令
    // 经既有消息映射复用图标区分发（树菜单资源 ID 全在 32779+，与 8/200..219 无冲突）
    m_sIconJumpExe.Empty();
    m_hIconJumpMenu=NULL;
    CString sTreePath=GetCurrFilePath();
    CString sTreeExe;
    if(sTreePath.GetLength()>=4 && lstrcmpi(sTreePath.Right(4),_T(".lnk"))==0){
        sTreeExe=QtResolveLnkExe(sTreePath);                // 直读 .lnk 存储目标（目标非 .exe 返回空=不加）
    } else if(sTreePath.GetLength()>=4 && lstrcmpi(sTreePath.Right(4),_T(".exe"))==0 && FileExists(sTreePath)){
        sTreeExe=sTreePath;                                 // .exe 节点直接用自身作采集键
    }
    if(!sTreeExe.IsEmpty()){
        CMenu menuRecent;                                   // 「最近打开」子菜单（局部存活覆盖模态 TrackPopupMenu）
        if(menuRecent.CreatePopupMenu()){
            m_sIconJumpExe=sTreeExe;
            pPopup->InsertMenu(0,MF_POPUP|MF_BYPOSITION,(UINT_PTR)menuRecent.GetSafeHmenu(),QtLS(QT_TXT_WR_RECENT_SUB));
            m_hIconJumpMenu=menuRecent.GetSafeHmenu();
            // v1.0.170 构建期急切填充：树菜单为 LoadMenu 资源子菜单形态，其子菜单
            // WM_INITMENUPOPUP 投递在实机不可依赖（v1.0.164 owner=对话框/v1.0.169
            // owner=树控件两轮实机均空）——菜单弹出前条目即就位（判据自匹配：
            // m_hIconJumpMenu 刚设），填毕清判据防懒填充二次插入重复条目
            IconJumpInitMenuPopup(&menuRecent,0,FALSE);
            m_hIconJumpMenu=NULL;
        }
    }
    CWnd* pWndPopupOwner = this;

    while (pWndPopupOwner->GetStyle() & WS_CHILD)
        pWndPopupOwner = pWndPopupOwner->GetParent();

    // v1.0.169 菜单 owner=树控件本体+TPM_RETURNCMD（对齐 CMyIconListCtrl v1.0.160 实机已验证
    // 形态：WM_INITMENUPOPUP 经树控件委托 IconJumpInitMenuPopup 懒填充「最近打开」；v1.0.164
    // 的 owner=主对话框形态实机展开子菜单无任何条目）。命令经 switch 直调既有处理函数，
    // 与消息映射 ON_COMMAND 各项一一对应、语义零变化
    KillTimer(1);
    m_bCtxMenuOpen=TRUE;                               // 弹出期贴边不收缩 2026.10.31
    pWndPopupOwner->SetForegroundWindow();             // TrackPopupMenu 需前台属主（窗口列表/图标区同式）v1.0.164
    UINT uCmd=pPopup->TrackPopupMenu(TPM_RETURNCMD|TPM_LEFTALIGN|TPM_RIGHTBUTTON,
        pntPoint.x,pntPoint.y,&m_tvwFolder);
    m_bCtxMenuOpen=FALSE;
    m_hIconJumpMenu=NULL;                              // 菜单已毁（含子菜单），判据句柄失效（v1.0.164）
    SetTimer(1, 200, NULL);
    m_pntOldPoint=pntPoint;
    switch(uCmd){
    case ID_POPMENU_ADD:                       OnPopmenuAdd();                 break;
    case ID_POPMENU_ADD_FOLDER:                OnPopmenuAddFolder();           break;
    case ID_POPMENU_CREATE_FOLDER:             OnPopmenuCreateFolder();        break;
    case ID_POPMENU_DELETE:                    OnPopmenuDeleteFile();          break;
    case ID_POPMENU_RENAME:                    OnPopmenuRename();              break;
    case ID_POPMENU_COPY_PATH:                 OnPopmenuCopyPath();            break;
    case ID_POPMENU_COPY_NAME:                 OnPopmenuCopyName();            break;
    case ID_POPMENU_32785:                     OnPopmenu32785();               break;
    case ID_POPMENU_OPEN_FOLDER:               OnPopmenuOpenFolder();          break;
    case ID_POPMENU_OPEN_FOLDER_WITH_SHORTCUT: OnPopmenuOpenFolderWithShortcut(); break;
    case 8:                                    OnIconJumpMore();               break;   // 「更多 ...」（复用图标区命令号）
    default:
        if(uCmd>=200) OnIconJumpItem(uCmd);             // 「最近打开」条目（越界由 OnIconJumpItem 内部滤）
        break;                                          // 0=点菜单外/ESC 收起：无动作
    }

    *pResult = 0;
}

// 获得右键选择的节点的完整路径 2023.4.25
CString CQuickToolDlg::GetCurrFilePath() {
    if(!m_hRightMouseItem) return _T("");
    CString* pPath=(CString*)m_tvwFolder.GetItemData(m_hRightMouseItem);
    if(!pPath) return _T("");                    // 占位/已删节点防 NULL 解引用（FR-6.7）2026.11.06
    return *pPath;
}

// 删除快捷键
void CQuickToolDlg::OnPopmenuDeleteFile(){
    CString sFilePath = GetCurrFilePath();
    if(sFilePath.IsEmpty()) return;
    if(!FileExists(sFilePath) && !DirectoryExists(sFilePath)) return;

    if (AfxMessageBox(Format(QtLS(QT_TXT_MSG_DEL_FILE),sFilePath), MB_YESNO) == IDYES) {
        SHFILEOPSTRUCT shfo = {0};
        shfo.wFunc = FO_DELETE;
        shfo.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION;
        // SHFILEOPSTRUCT 需要双 null 结尾的字符串
        CString sPath = sFilePath;
        int nLen = sPath.GetLength() + 2;
        TCHAR* pszPath = new TCHAR[nLen];
        memset(pszPath, 0, nLen * sizeof(TCHAR));
        _tcscpy_s(pszPath, nLen, sPath);
        shfo.pFrom = pszPath;
        int iShRet = SHFileOperation(&shfo);
        delete[] pszPath;
        if(iShRet!=0 || shfo.fAnyOperationsAborted){
            // 删除失败（被占用等）/系统确认中被取消：提示且不动树（v1.0.74）2026.10.29
            AfxMessageBox(QtLS(QT_TXT_MSG_DEL_FAIL),MB_OK|MB_ICONWARNING);
            return;
        }
        // 手术式删除：仅移除该节点与子孙路径，不重载所在目录/全树（v1.0.74）2026.10.29
        // 旧实现 RefreshTree(hParent)：删顶层条目时 hParent=NULL 触发全树重建，深层条目也重载整个目录
        RemoveSubtreePaths(m_hRightMouseItem);
        CString* pSelfPath=(CString*)m_tvwFolder.GetItemData(m_hRightMouseItem);
        if(pSelfPath) m_aAllPath.remove(*pSelfPath);
        HTREEITEM hParent = m_tvwFolder.GetParentItem(m_hRightMouseItem);
        m_tvwFolder.DeleteItem(m_hRightMouseItem);
        m_hRightMouseItem=NULL;                              // 删后即置空防野句柄
        if(hParent) m_tvwFolder.SelectItem(hParent);
    }
}

// 修改文件或文件夹名称
void CQuickToolDlg::OnPopmenuRename() {
    CString sFilePath = GetCurrFilePath();
    if (sFilePath.IsEmpty()) return;

    bool bIsFile = FileExists(sFilePath);
    bool bIsDir = !bIsFile && DirectoryExists(sFilePath);
    if (!bIsFile && !bIsDir) return;

    // 提取父路径和旧名称
    CString sParentDir, sOldName, sExt;
    if (bIsFile) {
        sParentDir = GetFilePath(sFilePath);
        CString sFile = GetFileName(sFilePath);
        sOldName = GetFileNameExtend(sFile, false);
        sExt = GetFileNameExtend(sFile, true);
    } else {
        // GetFilePath对目录返回自身路径，需手动提取父目录
        int iPos = sFilePath.ReverseFind(_T('\\'));
        sParentDir = (iPos != -1) ? sFilePath.Left(iPos + 1) : _T("");
        sOldName = (iPos != -1) ? sFilePath.Mid(iPos + 1) : sFilePath;
    }

    CString sInput = sOldName;
    LPCTSTR lpszTitle = bIsFile ? QtLS(QT_TXT_INP_RENAME_FILE) : QtLS(QT_TXT_INP_RENAME_DIR);
    CInputBox dlg(lpszTitle, QtLS(QT_TXT_INP_MODIFY), &sInput);
    if (dlg.DoModal() != IDOK) return;

    CString sNewName = sInput;
    if (sNewName == sOldName) return;

    if (bIsFile && !sExt.IsEmpty()) sNewName += _T(".") + sExt;   // 无扩展名不拼尾部"."（FR-6.6）2026.11.06
    CString sNewPath = sParentDir + sNewName;

    bool bExists = bIsFile ? FileExists(sNewPath) : DirectoryExists(sNewPath);
    if (bExists) {
        AfxMessageBox(bIsFile ? QtLS(QT_TXT_MSG_FILE_EXISTS) : QtLS(QT_TXT_MSG_DIR_EXISTS));
    } else {
        if (!MoveFile(sFilePath, sNewPath)) {   // 改名失败弹提示不再静默（FR-6.6）2026.11.06
            AfxMessageBox(QtLS(QT_TXT_MSG_MOVE_FAIL));
            return;
        }
        HTREEITEM hParent = m_tvwFolder.GetParentItem(m_hRightMouseItem);
        RefreshTree(hParent, sNewPath);
    }
}

// 复制文本到剪贴板
void CQuickToolDlg::CopyTextToClipboard(const CString& a_sText) {
    if (a_sText.IsEmpty()) return;
    if (!::OpenClipboard(GetSafeHwnd())) return;
    ::EmptyClipboard();
    int iCount = a_sText.GetLength() + 1;
    HGLOBAL hGlobal = ::GlobalAlloc(GMEM_MOVEABLE, iCount * sizeof(TCHAR));
    if (hGlobal != NULL) {
        LPTSTR lpszData = (LPTSTR)::GlobalLock(hGlobal);
        if (lpszData != NULL) {
            _tcscpy_s(lpszData, iCount, (LPCTSTR)a_sText);
            ::GlobalUnlock(hGlobal);
            UINT uFormat = (sizeof(TCHAR) == sizeof(WCHAR)) ? CF_UNICODETEXT : CF_TEXT;
            if (::SetClipboardData(uFormat, hGlobal) == NULL) {
                ::GlobalFree(hGlobal);    // 系统接管失败时释放
            }
        } else {
            ::GlobalFree(hGlobal);
        }
    }
    ::CloseClipboard();
}

// 获得快捷方式所指向的路径，非快捷方式则返回原路径
CString CQuickToolDlg::GetShortcutTargetPath(CString a_sFilePath) {
    CString sLower = a_sFilePath;
    sLower.MakeLower();
    if (sLower.Right(4) == _T(".lnk")) {
        tagShortcutInfo siInfo;
        if (GetShortcutFileInfo((LPCTSTR)a_sFilePath, &siInfo) && !siInfo.sPath.IsEmpty()) {
            a_sFilePath = siInfo.sPath;
        }
    }
    return a_sFilePath;
}

// 复制完整路径到剪贴板（快捷方式则复制其指向的目标路径）
void CQuickToolDlg::OnPopmenuCopyPath() {
    CString sFilePath = GetCurrFilePath();
    if (sFilePath.IsEmpty()) return;
    CopyTextToClipboard(GetShortcutTargetPath(sFilePath));
}

// 复制文件名到剪贴板（快捷方式则复制其指向的目标文件名）
void CQuickToolDlg::OnPopmenuCopyName() {
    CString sFilePath = GetCurrFilePath();
    if (sFilePath.IsEmpty()) return;
    CopyTextToClipboard(GetFileName(GetShortcutTargetPath(sFilePath)));
}

// 根据文件路径创建快捷方式
BOOL CreateShortcut(CString sPath, CString sLinkPath) {
    // 如果 sPath 是快捷方式：读源 lnk 解析目标并把「起始位置」补填为目标所在目录
    // （图标/参数/备注/显示方式等其余字段经载入接口原样保留；COM 载入或目标解析失败
    // 回退直接复制保留原字段）2026.12.08
    if(sPath.Right(4).CompareNoCase(_T(".lnk")) == 0){
        HRESULT hresLnk;
        IShellLink* pslLnk;
        hresLnk = CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_IShellLink, (LPVOID*)&pslLnk);
        if (SUCCEEDED(hresLnk)) {
            IPersistFile* ppfLnk;
            hresLnk = pslLnk->QueryInterface(IID_IPersistFile, (LPVOID*)&ppfLnk);
            if (SUCCEEDED(hresLnk)) {
                USES_CONVERSION;
                if (SUCCEEDED(ppfLnk->Load(T2COLE(sPath), STGM_READ))) {
                    TCHAR szTarget[MAX_PATH] = _T("");
                    // SLGP_RAWPATH 取 lnk 记录的目标路径，不触发网络解析（快且无副作用）
                    if (SUCCEEDED(pslLnk->GetPath(szTarget, MAX_PATH, NULL, SLGP_RAWPATH)) && szTarget[0] != _T('\0')) {
                        CString sTarget = szTarget;
                        // 相对路径目标补全为相对源 lnk 所在目录（绝对/UNC 路径不动）
                        if (sTarget.Find(_T(':')) < 0 && sTarget.Left(2) != _T("\\\\")) {
                            int iSlashS = sPath.ReverseFind(_T('\\'));
                            if (iSlashS > 0) sTarget = sPath.Left(iSlashS + 1) + sTarget;
                        }
                        int iSlashT = sTarget.ReverseFind(_T('\\'));
                        // 起始位置=目标所在目录（用户需求 2026.12.08：拖入已有 .lnk 同样补填）
                        if (iSlashT > 0) pslLnk->SetWorkingDirectory(sTarget.Left(iSlashT));
                        hresLnk = ppfLnk->Save(T2COLE(sLinkPath), TRUE);
                    } else {
                        hresLnk = E_FAIL;   // 目标为空（非文件类目标）→回退直接复制
                    }
                } else {
                    hresLnk = E_FAIL;       // 源 lnk 载入失败→回退直接复制
                }
                ppfLnk->Release();
            }
            pslLnk->Release();
        }
        if (SUCCEEDED(hresLnk)) return TRUE;
        return CopyFile(sPath, sLinkPath, FALSE);
    }
    HRESULT hres;
    IShellLink* psl;
    // Get a pointer to the IShellLink interface.
    hres = CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_IShellLink, (LPVOID*)&psl);
    if (SUCCEEDED(hres)) {
        IPersistFile* ppf;
        // Set the path to the shortcut target, and add the description.
        psl->SetPath(sPath);
        // 起始位置=目标文件所在目录（用户需求 2026.11.09：拖入 exe/文件建快捷方式除目标外
        // 还要填充起始位置；根目录目标不设由系统默认；拖入已有 .lnk 由上方分支同样补填）
        int iSlash = sPath.ReverseFind(_T('\\'));
        if (iSlash > 0) psl->SetWorkingDirectory(sPath.Left(iSlash));
        //psl->SetDescription(L"My Shortcut");
        // Query IShellLink for the IPersistFile interface, used for saving the
        // shortcut in persistent storage.
        hres = psl->QueryInterface(IID_IPersistFile, (LPVOID*)&ppf);
        if (SUCCEEDED(hres)) {
            // Save the link by calling IPersistFile::Save.
            // CString 转换为 LPCOLESTR
            USES_CONVERSION;
            hres = ppf->Save(T2COLE(sLinkPath), TRUE);
            ppf->Release();
        }
        psl->Release();
    }
    return SUCCEEDED(hres);
}

// 获得第一个路径
CString CQuickToolDlg::GetFirstPath() {
    CString sPath;
    if (m_aViewPath.GetSize() > 0) {
        sPath = m_aViewPath[0];
        if (sPath.GetLength() > 0) {
            if(sPath.Right(1) != _T("\\")) sPath += _T("\\");
        }
    }
    return sPath;
}

// 添加一个文件到快捷方式
void CQuickToolDlg::AddFileToShort(CString a_sFilePath, CString a_sTargetDir) {
    CString sDir = a_sTargetDir.IsEmpty() ? GetFirstPath() : a_sTargetDir;
    if(sDir.Right(1) != _T("\\")) sDir += _T("\\");
    CString sShortName = GetFileNameExtend(a_sFilePath, false);
    if(sShortName.IsEmpty()) sShortName = GetFileName(a_sFilePath);
    CString sLinkPath = sDir + sShortName + _T(".lnk");
    CreateShortcut(a_sFilePath, sLinkPath);
}

// 添加一个快捷键
void CQuickToolDlg::OnPopmenuAdd(){
    if(GetFirstPath().IsEmpty()) return;
    CString sFile;
    CFileDialog dlg(TRUE);
    if (dlg.DoModal() == IDOK) {
        sFile = dlg.GetPathName();
        AddFileToShort(sFile);
        QtJumpReportSelf(std::wstring((LPCTSTR)sFile));   // v1.0.150 选定文件上报 Jump List（exe/.lnk 内部自滤）
        SaveConfig();
        HTREEITEM hRoot = FindTreeItemByPath(GetFirstPath());
        RefreshTreeOneLevel(hRoot);                 // 仅根目录一层差分同步（不清树，v1.0.89）2026.11.01
    }
}
// 添加一个文件夹
void CQuickToolDlg::OnPopmenuAddFolder(){
    OnMenuAddPath();
}

// 创建文件夹 2026.4.8
void CQuickToolDlg::OnPopmenuCreateFolder(){
    CString sDir;

    if(m_hRightMouseItem){
        CString sPath = *(CString*)m_tvwFolder.GetItemData(m_hRightMouseItem);
        // 确定目标目录：右键的是文件则在同目录创建，是文件夹则在其中创建
        if(DirectoryExists(sPath)){
            sDir = sPath;
        } else if(FileExists(sPath)){
            sDir = GetFilePath(sPath);
        }
    }

    // 空白区域右键则使用第一个根目录
    if(sDir.IsEmpty()) sDir = GetFirstPath();
    if(sDir.IsEmpty()) return;
    if(sDir.Right(1) != _T("\\")) sDir += _T("\\");

    CString sFolderName;
    CInputBox dlg(QtLS(QT_TXT_INP_NEW_DIR), QtLS(QT_TXT_INP_DIR_NAME), &sFolderName);
    if (dlg.DoModal() == IDOK && !sFolderName.IsEmpty()) {
        CString sNewDir = sDir + sFolderName;
        if(DirectoryExists(sNewDir)){
            AfxMessageBox(QtLS(QT_TXT_MSG_DIR_EXISTS));
            return;
        }
        if(CreateDirectory(sNewDir, NULL)){
            HTREEITEM hParent = FindTreeItemByPath(sDir);
            RefreshTreeOneLevel(hParent, sNewDir);  // 仅目标目录一层差分同步（子目录展开态保持，v1.0.89）2026.11.01
        } else {
            AfxMessageBox(QtLS(QT_TXT_MSG_MKDIR_FAIL));
        }
    }
}

// 刷新
void CQuickToolDlg::OnPopmenu32785(){
    OnRefresh();
}

// 处理拖放文件（OLE和WM_DROPFILES共用） 2026.4.7
// 刷新策略（v1.0.89）2026.11.01：不再全树刷新——目标目录明确时仅单层同步该目录
// （已展开子目录原样保持），其余情况同步顶层一层。
// 拖入文件夹一律只建快捷方式，不再加入路径管理（v1.0.112）2026.11.05。
void CQuickToolDlg::HandleDropFiles(HDROP hDropInfo, CString sTargetDir){
    int DropCount = DragQueryFile(hDropInfo, -1, NULL, 0);
    for (int i = 0; i < DropCount; i++){
        int NameSize = DragQueryFile(hDropInfo, i, NULL, 0);
        TCHAR* sName = new TCHAR[NameSize + 1];
        memset(sName, 0, NameSize + 1);
        // new 后判 NULL 死代码已删（失败走异常，判空永假且 memset 后再判顺序颠倒）（FR-6.8）2026.11.06
        DragQueryFile(hDropInfo, i, sName, NameSize + 1);

        if(FileExists(sName)) AddFileToShort(sName, sTargetDir);
        if(DirectoryExists(sName)){
            // 拖入文件夹一律只建快捷方式，不再加入路径管理（v1.0.112）2026.11.05；
            // 空目标目录时 AddFileToShort 自动落到 GetFirstPath()
            if(!sTargetDir.IsEmpty() || !GetFirstPath().IsEmpty()){
                AddFileToShort(sName, sTargetDir);
            }
        }
        delete[] sName;
    }
    SaveConfig();
    if (!sTargetDir.IsEmpty()) {
        RefreshTreeOneLevel(FindTreeItemByPath(sTargetDir));          // 仅目标目录一层差分同步
    } else {
        RefreshTreeOneLevel(NULL);                                    // 顶层=第一个视图目录，单层同步
    }
}

// 移动快捷方式到指定文件夹 2026.4.7
void CQuickToolDlg::MoveShortcutToFolder(CString sSourceFile, CString sTargetDir) {
    if(sTargetDir.Right(1) != _T("\\")) sTargetDir += _T("\\");
    CString sDestFile = sTargetDir + GetFileName(sSourceFile);

    // 检查是否已在目标文件夹中
    CString sSourceDir = GetFilePath(sSourceFile);
    if (sSourceDir == sTargetDir) return;

    // 检查目标是否已有同名文件
    if (FileExists(sDestFile)) {
        AfxMessageBox(QtLS(QT_TXT_MSG_SAME_NAME));
        return;
    }

    if (MoveFile(sSourceFile, sDestFile)) {
        SaveConfig();
        HTREEITEM hTarget = FindTreeItemByPath(sTargetDir);
        RefreshTreeOneLevel(hTarget, sDestFile);                      // 仅目标目录一层差分同步（子目录展开态保持，v1.0.89）2026.11.01
    } else {
        AfxMessageBox(QtLS(QT_TXT_MSG_MOVE_FAIL));
    }
}

// 屏幕点命中树内文件夹节点：点在树控件内且落在文件夹节点上（图标拖入树的目标探测）
// 2026.10.27
BOOL CQuickToolDlg::HitTreeFolderDrop(CPoint a_pntScreen, HTREEITEM& a_rhFolder) {
    a_rhFolder = NULL;
    if (!m_tvwFolder.GetSafeHwnd()) return FALSE;
    CRect rcTree;
    m_tvwFolder.GetWindowRect(&rcTree);            // CWnd 版返回 void，句柄有效性已在上行校验
    if (rcTree.IsRectEmpty()) return FALSE;
    if (!rcTree.PtInRect(a_pntScreen)) return FALSE;
    CPoint pnt = a_pntScreen;
    m_tvwFolder.ScreenToClient(&pnt);
    UINT uFlags = 0;
    HTREEITEM hItem = m_tvwFolder.HitTest(pnt, &uFlags);
    if (!hItem) return FALSE;
    CString* pPath = (CString*)m_tvwFolder.GetItemData(hItem);
    if (!pPath) return FALSE;                       // 占位节点无数据（FR-6.7）2026.11.06
    if (!DirectoryExists(*pPath)) return FALSE;     // 只接受文件夹节点
    a_rhFolder = hItem;
    return TRUE;
}

// 树拖放目标高亮：以选择状态显示目标文件夹（与树内拖动 UpdateDropTarget 同款观感；
// 换目标先清旧，a_hFolder=NULL 全清）2026.10.27
void CQuickToolDlg::SetTreeDropHighlight(HTREEITEM a_hFolder) {
    if (!m_tvwFolder.GetSafeHwnd()) {
        m_hTreeDropHi = NULL;
        return;
    }
    if (m_hTreeDropHi && m_hTreeDropHi != a_hFolder) {
        m_tvwFolder.SetItemState(m_hTreeDropHi, 0, TVIS_SELECTED);
    }
    m_hTreeDropHi = a_hFolder;
    if (a_hFolder) {
        m_tvwFolder.SetItemState(a_hFolder, TVIS_SELECTED, TVIS_SELECTED);
    }
}

// 图标项复制到树文件夹（反向拖放）：.lnk 复制到目标文件夹并刷新树出新节点。
// v1.0.165 改移动为复制（用户需求"拖过去的时候原有的快捷方式不能删除"：图标区条目
// 与 Icons 源文件均保留，不 RemoveIconItem/不 SaveConfig）；v1.0.167 按用户需求落点
// 名=目标可执行文件的文件名（GetShortcutTargetPath 解析目标 basename+.lnk，解析失败
// 回退原名）——复制语义下源文件在 Icons 原样保留，改名不再有"两边都没有"之虞；
// 同名冲突弹提示中止
void CQuickToolDlg::CopyIconItemToTree(int a_iGroup, int a_iIndex, HTREEITEM a_hFolder) {
    if (!a_hFolder || !m_tvwFolder.GetSafeHwnd()) return;
    QT_ICON_GROUP* pGroup = GetIconGroup(a_iGroup);
    if (!pGroup) return;
    if (a_iIndex < 0 || a_iIndex >= pGroup->aLnks.GetSize()) return;
    CString sSource = pGroup->aLnks[a_iIndex];
    CString sTargetDir = *(CString*)m_tvwFolder.GetItemData(a_hFolder);
    if (!DirectoryExists(sTargetDir)) return;
    if (sTargetDir.Right(1) != _T("\\")) sTargetDir += _T("\\");
    // 落点文件名=目标可执行文件文件名（v1.0.167 用户需求：006.lnk→devenv.lnk 这类
    // 可辨识名；目标解析失败回退源文件原名）
    CString sName = GetFileNameExtend(GetShortcutTargetPath(sSource), false);
    if (sName.IsEmpty()) sName = GetFileNameExtend(sSource, false);
    if (sName.IsEmpty()) sName = GetFileName(sSource);
    CString sDestFile = sTargetDir + sName + _T(".lnk");
    CString sSourceDir = GetFilePath(sSource);
    if (sSourceDir == sTargetDir) return;           // 已在目标文件夹中：无需复制
    if (FileExists(sDestFile)) {
        AfxMessageBox(QtLS(QT_TXT_MSG_SAME_NAME));
        return;
    }
    if (!CopyFile(sSource, sDestFile, TRUE)) {      // bFailIfExists=TRUE：绝不覆盖目标
        AfxMessageBox(QtLS(QT_TXT_MSG_COPY_FAIL));
        return;
    }
    // 复制语义：源文件/图标条目/配置原样保留，仅树侧差分出新节点
    HTREEITEM hTarget = FindTreeItemByPath(sTargetDir);
    RefreshTreeOneLevel(hTarget, sDestFile);        // 仅目标目录一层差分同步（子目录展开态保持，v1.0.89）2026.11.01
}

void CQuickToolDlg::OnDropFiles(HDROP hDropInfo){
    // WM_DROPFILES备用路径（拖到对话框非树控件区域时触发）
    // 坐标修正（v1.0.89）2026.11.01：DragQueryPoint 返回对话框客户坐标，旧实现
    // 直接当树客户坐标 HitTest 必错位；先对话框 ClientToScreen 再树 ScreenToClient。
    CString sDropTargetDir;
    POINT dropPoint;
    if(DragQueryPoint(hDropInfo, &dropPoint)){
        CPoint pntTree(dropPoint);
        ClientToScreen(&pntTree);
        m_tvwFolder.ScreenToClient(&pntTree);
        UINT uFlags = 0;
        HTREEITEM hTarget = m_tvwFolder.HitTest(pntTree, &uFlags);
        if(hTarget){
            CString* pPath = (CString*)m_tvwFolder.GetItemData(hTarget);
            if(pPath && DirectoryExists(*pPath)){   // 占位节点 data 空跳过
                sDropTargetDir = *pPath;
            }
        }
    }
    HandleDropFiles(hDropInfo, sDropTargetDir);
    CDialogEx::OnDropFiles(hDropInfo);
}

void CQuickToolDlg::OnTvnSelchangedTvwFolder(NMHDR *pNMHDR,LRESULT *pResult)
{
    LPNMTREEVIEW pNMTreeView = reinterpret_cast<LPNMTREEVIEW>(pNMHDR);
    // TODO: 在此添加控件通知处理程序代码
    *pResult = 0;
}

// 打开快捷键所在的文件夹
void CQuickToolDlg::OnPopmenuOpenFolder(){
    CString sFilePath = GetCurrFilePath();
    if(FileExists(sFilePath)){
        //CString sPath = GetFilePath(sFilePath);
        ShellExecute(NULL,_T("open"),_T("explorer.exe"),_T("/select,") + sFilePath,_T(""),SW_SHOWNORMAL);
    } else if(DirectoryExists(sFilePath)){
        ShellExecute(NULL,_T("open"),sFilePath,NULL,NULL,SW_SHOWNORMAL);
    }
}

// 如果是快捷方式，则返回该快捷方式指向的文件名 2025.4.28
CString GetShortcutTarget(CString sFilePath){
    IShellLink* psl;
    HRESULT hres = CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_IShellLink, (LPVOID*)&psl);
    if (SUCCEEDED(hres)) {
        IPersistFile* ppf;
        hres = psl->QueryInterface(IID_IPersistFile, (LPVOID*)&ppf);
        if (SUCCEEDED(hres)) {
            // Save the link by calling IPersistFile::Save.
            // CString 转换为 LPCOLESTR
            USES_CONVERSION;
            hres = ppf->Load(T2COLE(sFilePath), STGM_READ);
            if (SUCCEEDED(hres)) {
                TCHAR sPath[MAX_PATH];
                psl->GetPath(sPath, MAX_PATH, NULL, 0);
                ppf->Release();                 // 成功路径按序补释放：原早退每次解析泄 2 个 COM 引用（FR-6.2）2026.11.06
                psl->Release();
                return sPath;
            }
            ppf->Release();                     // Load 失败同样先放 ppf（原只在 QueryInterface 失败路径释放）
        }
        psl->Release();
    }
    return _T("");
}

void CQuickToolDlg::OnPopmenuOpenFolderWithShortcut(){
    CString sFilePath = GetShortcutTarget(GetCurrFilePath());
    if(FileExists(sFilePath)){
        ShellExecute(NULL,_T("open"),_T("explorer.exe"),_T("/select,") + sFilePath,_T(""),SW_SHOWNORMAL);
    } else if(DirectoryExists(sFilePath)){
        ShellExecute(NULL,_T("open"),sFilePath,NULL,NULL,SW_SHOWNORMAL);
    }
}
