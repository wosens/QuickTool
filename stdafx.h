
// stdafx.h : 标准系统包含文件的包含文件，
// 或是经常使用但不常更改的
// 特定于项目的包含文件

#pragma once

#ifndef VC_EXTRALEAN
#define VC_EXTRALEAN            // 从 Windows 头中排除极少使用的资料
#endif

#include "targetver.h"

#define _ATL_CSTRING_EXPLICIT_CONSTRUCTORS      // 某些 CString 构造函数将是显式的

// 关闭 MFC 对某些常见但经常可放心忽略的警告消息的隐藏
#define _AFX_ALL_WARNINGS

#include <afxwin.h>         // MFC 核心组件和标准组件
#include <afxext.h>         // MFC 扩展


#include <afxdisp.h>        // MFC 自动化类



#ifndef _AFX_NO_OLE_SUPPORT
#include <afxdtctl.h>           // MFC 对 Internet Explorer 4 公共控件的支持
#endif
#ifndef _AFX_NO_AFXCMN_SUPPORT
#include <afxcmn.h>             // MFC 对 Windows 公共控件的支持
#endif // _AFX_NO_AFXCMN_SUPPORT

#include <afxcontrolbars.h>     // 功能区和控件条的 MFC 支持

#include <tlhelp32.h>       // Toolhelp32 进程快照（窗口列表分组键取映像名）2026.10.31



#include "SunBase.h"


typedef list<CString> CListString;


const CString DEF_APPLICATION_TITLE =_T("闪现");      // 软件名中文来源；英文模式经 QtAppTitle() 显示"QuickTool" 2026.10.22
const CString DEF_APPLICATION_VER   =_T("v1.0.115");  // 保留 v 前缀，AboutVersionBadge 已 TrimLeft("vV") 适配 2026.10.22；v1.0.108=输入法弹窗让位闸（用户指令：快速窗口 Z 序不得调到输入法弹窗之上——v1.0.104 起的无条件带顶重申/出拳/压制会把主窗插到置顶带最前，盖住拼音候选/组合串窗，而输入法黑名单只挡了遮挡检测路径挡不住 z 提升动作本身；新增 QtImeHoldAbove：z 上方链有自家进程可见相交窗或 TOOLWINDOW|NOACTIVATE 类名族（ime/tsf/sopy/sogou/pinyin/tooltip）外来窗时本拍停火，EnsureMainTopmost 位补提/重申/出拳三闸+ExpandAtEdge 唤出瞬时拳两闸让位，检测计败照常，翻转记 MAIN-TOP ime-hold 行）2026.11.05；v1.0.109=让位闸第二受害窗+组合串直查（用户实报：搜索框输中文时输入法窗仍被快速窗口遮住——主窗重申带顶会把 owned 开始菜单弹出窗一并拖到输入法窗之上，且弹出窗被拖离主窗后 z 链/类名族启发式对外来 pid 未知类名 IME 全失灵；QtImeHoldAbove 扩双参：z 链判定对主窗+弹出窗矩形各跑一遍（QtImeHoldVictim），并上 QtImeCompActive 直问输入上下文——本线程焦点窗属本进程且组合串非空即让位，与类名/pid 无关）2026.11.05；v1.0.110=exe文件图标改为quicktool.ico（Windows取资源ID最小ICON作exe文件图标，原IDI_ICON2=133老图标split1.ico<IDR_MAINFRAME=143永久抢占；resource.h图标ID重排133→144/134→145、_APS 144→146（两图标全工程零代码引用），rc图标声明按ID升序重排IDR_MAINFRAME置首，版本五处同步）2026.11.05；v1.0.111=让位闸主动修复+下方链+软预持（用户复报「还是会遮住」实测定谳：真实搜狗候选窗为非 TOPMOST 自管窗，显示时插到非置顶带顶——开菜单早于输字，弹出窗已被重申拖到带内最前，候选窗落在弹出窗「下方」，v1.0.109 上方链判据对此失明、组合串直查只撑停火，已形成的遮挡持续；QtImeHoldVictim 补下方链 GW_HWNDNEXT 可见相交输入法族窗取证并交沉窗句柄、下链位判据放宽 TOOLWINDOW||NOACTIVATE（真实候选窗可点击常无 NOACTIVATE 位）；新增 QtImeSinkBelow 主动沉窗=确认被遮方向时以 hwndInsertAfter=候选窗把自家窗沉到其正下（只动自家窗避 err5，解除后重申链自动复位）；新增 QtImeSoftHold 软预持=本进程窗持焦且 ImmGetOpenStatus 开启即五闸停火（候选窗随时随首键到场，拖顶于未然，英文态零影响）；EnsureMainTopmost/ExpandAtEdge 两拳/边条 EnsureTopmost 统一接线，QtImeHoldAbove 改非 static 入 stdafx.h 声明）2026.11.05
CString QtAppTitle();  // 按当前语言返回软件名：英文"QuickTool"/中文"闪现"（主窗标题/标题栏 tooltip/关于窗共用）2026.10.22
BOOL QtThreadInMenuMode();  // 本线程是否处于 TrackPopupMenu 菜单模态（可见 #32768 菜单窗在场检测，v1.0.106 换判据防 GUI_INMENUMODE 残留冻死置顶维护）：模态循环期间 WM_TIMER 照常分发，置顶维护入口据此冻结 z 序操作（实现在 QuickToolDlg.cpp）
HWND QtFindCoveringWnd(HWND a_hSelf,int a_iMinW,int a_iMinH);   // v1.0.107 遮挡方取证：z 序上方第一个构成真实遮挡的他人窗（NULL=无遮挡；跳过规则与遮挡检测同源，相交阈值参数化主窗 8x8/边条 2x2；实现在 QuickToolDlg.cpp）
void QtLogCoverOffender(LPCTSTR a_szTag,HWND a_hOff,HWND a_hSelf); // v1.0.107 遮挡方身份行（类名/标题/pid/映像名/矩形/置顶位，写 QTL_log.txt；实现在 QuickToolDlg.cpp）
BOOL QtSuppressCoverWnd(HWND a_hSelf,HWND a_hOff,LPCTSTR a_szTag); // v1.0.107 对抗压制：遮挡窗 HWND_BOTTOM 压底+带内邻位压下（每步回读 z 序验证；失败记 deny+GetLastError；系统壳面绝不压；实现在 QuickToolDlg.cpp）
BOOL QtImeHoldAbove(HWND a_hSelf,HWND a_hExtra,HWND* a_phVictim=NULL,HWND* a_phIme=NULL); // v1.0.108 输入法让位总闸（v1.0.109 双受害窗，v1.0.111 下方链+沉窗对出参：确认受害窗压着输入法窗时交出句柄；实现在 QuickToolDlg.cpp）
BOOL QtImeSoftHold();   // v1.0.111 软预持：本进程窗持焦（带插入符=文本输入位）且输入法开启（中文）态=候选窗随时到场期，置顶重申全链停火（实现在 QuickToolDlg.cpp）


// ==================== 界面语言/主题运行时状态 2026.10.22 ====================
// 状态定义与双语文本表见 QuickToolDlg.cpp；持久化于 exe 同目录 Config.ini [General] Lang/Theme
enum QT_LANG  { QT_LANG_ZH = 0, QT_LANG_EN = 1 };         // 界面语言（缺省简体中文）
enum QT_THEME { QT_THEME_LIGHT = 0, QT_THEME_DARK = 1 };  // 界面主题（缺省亮）
extern QT_LANG  g_eQtLang;
extern QT_THEME g_eQtTheme;

// 双语文本表索引（中/英文案见 QuickToolDlg.cpp 的 g_aQtTxtZh/g_aQtTxtEn，经 QtLS 取词）
enum QT_TXT {
    QT_TXT_CAP_MENU = 0,      // 标题栏"功能"钮
    QT_TXT_CAP_HELP,          // 标题栏"帮助"钮
    QT_TXT_CAP_TIP,           // 标题栏 tooltip 操作提示行
    QT_TXT_MNU_PATH_MGR,      // 菜单：管理目录
    QT_TXT_MNU_LANG,          // 菜单：选择语言（弹出项标题）
    QT_TXT_MNU_LANG_EN,       // 菜单：English
    QT_TXT_MNU_LANG_ZH,       // 菜单：简体中文
    QT_TXT_MNU_THEME,         // 菜单：选择主题（弹出项标题）
    QT_TXT_MNU_THEME_LIGHT,   // 菜单：亮主题
    QT_TXT_MNU_THEME_DARK,    // 菜单：暗主题
    QT_TXT_MNU_ABOUT,         // 菜单：关于
    QT_TXT_MNU_EXIT,          // 菜单：退出
    QT_TXT_POP_ADD_FILE,      // 树右键：添加文件
    QT_TXT_POP_ADD_FOLDER,    // 树右键：添加文件夹
    QT_TXT_POP_CREATE_FOLDER, // 树右键：创建文件夹
    QT_TXT_POP_DELETE,        // 树右键：删除
    QT_TXT_POP_RENAME,        // 树右键：改名
    QT_TXT_POP_COPY_PATH,     // 树右键：复制路径
    QT_TXT_POP_COPY_NAME,     // 树右键：复制文件名
    QT_TXT_POP_REFRESH,       // 树右键：刷新
    QT_TXT_POP_OPEN_LOCATION, // 树右键：打开文件所在位置
    QT_TXT_POP_OPEN_SHORTCUT, // 树右键：打开快捷键所指向的位置
    QT_TXT_ICON_OPEN,         // 图标区右键：打开目标位置
    QT_TXT_ICON_PROPERTY,     // 图标区右键：修改属性
    QT_TXT_ICON_DELETE,       // 图标区右键：从图标区删除
    QT_TXT_MSG_DEL_ICON,      // 确认框：从图标区删除 %s（含 %s 占位）
    QT_TXT_MSG_DEL_FILE,      // 确认框：删除 %s（含 %s 占位）
    QT_TXT_MSG_PROP_FAIL,     // 打开属性对话框失败
    QT_TXT_MSG_FILE_EXISTS,   // 该文件已存在
    QT_TXT_MSG_DIR_EXISTS,    // 该文件夹已存在
    QT_TXT_MSG_MKDIR_FAIL,    // 创建文件夹失败
    QT_TXT_MSG_ALLOC_FAIL,    // 分配暂存空间出错
    QT_TXT_MSG_ERR_TITLE,     // 消息框标题：错误信息
    QT_TXT_MSG_SAME_NAME,     // 目标文件夹已存在同名文件
    QT_TXT_MSG_MOVE_FAIL,     // 移动文件失败
    QT_TXT_MSG_DEL_PATHS,     // 路径管理：真的要删除吗
    QT_TXT_INP_RENAME_FILE,   // 输入框：修改文件名称（标题标签）
    QT_TXT_INP_RENAME_DIR,    // 输入框：修改文件夹名称（标题标签）
    QT_TXT_INP_MODIFY,        // 输入框：修改（窗口标题）
    QT_TXT_INP_NEW_DIR,       // 输入框：创建文件夹（标题标签）
    QT_TXT_INP_DIR_NAME,      // 输入框：文件夹名称（窗口标题）
    QT_TXT_SELECT_DIR,        // 浏览对话框标题：请选择目录
    QT_TXT_ABOUT_SUBTITLE,    // 关于窗副标题
    QT_TXT_ABOUT_VER,         // 关于窗版本徽章前缀（版本/Version）2026.10.22
    QT_TXT_ABOUT_SECTION,     // 关于窗"使用说明"节标题
    QT_TXT_ABOUT_OK,          // 关于窗"确定"按钮
    QT_TXT_ABOUT_NO_HELP,     // 关于窗：未找到 Help.txt
    QT_TXT_BTN_OK,            // 通用按钮：确定
    QT_TXT_BTN_CANCEL,        // 通用按钮：取消
    QT_TXT_BTN_DELETE,        // 通用按钮：删除
    QT_TXT_DLG_PATH_MGR,      // 路径管理窗标题
    QT_TXT_GRP_ADD,           // 图标区分组右键：添加分组 2026.10.26
    QT_TXT_GRP_RENAME,        // 图标区分组右键：重命名分组
    QT_TXT_GRP_DELETE,        // 图标区分组右键：删除分组
    QT_TXT_INP_NEW_GROUP,     // 输入框：新建分组（标题标签）
    QT_TXT_INP_GROUP_NAME,    // 输入框：分组名称（窗口标题）
    QT_TXT_INP_RENAME_GROUP,  // 输入框：修改分组名称（标题标签）
    QT_TXT_MSG_DEL_GROUP,     // 确认框：删除分组 %s（组内 %d 个图标一并移除，含 %s/%d 占位）
    QT_TXT_GRP_DEFAULT,       // 无分组配置时的缺省分组名（常用）
    QT_TXT_MSG_DEL_FAIL,     // 删除文件失败（回收站被拒/被占用）2026.10.29
    QT_TXT_WR_CLOSE,         // 窗口列表右键：关闭 2026.10.30
    QT_TXT_WR_RUN,           // 窗口列表右键：运行（新实例）2026.10.30
    QT_TXT_WR_COLLAPSE,      // 窗口列表右键：折叠（同 exe 多实例合一）2026.10.30
    QT_TXT_WR_EXPAND,        // 窗口列表右键：展开 2026.10.30
    QT_TXT_MSG_ICON_MOVE_FAIL, // 重排落盘：N 个文件被占用未完成（内容不丢失可重试）2026.10.31
    QT_TXT_SYS_NET_SETTINGS,   // 系统区无线网槽右键：打开网络设置 2026.10.31
    QT_TXT_SYS_SND_SETTINGS,   // 系统区扬声器槽右键：打开声音设置 2026.10.31
    QT_TXT_SYS_VOL_MIXER,      // 系统区扬声器槽右键：打开音量合成器 2026.10.31
    QT_TXT_WDAY_SUN,           // 星期文本：周日（SYSTEMTIME.wDayOfWeek 0=周日，枚举序即偏移）2026.10.31
    QT_TXT_WDAY_MON,           // 星期一
    QT_TXT_WDAY_TUE,           // 星期二
    QT_TXT_WDAY_WED,           // 星期三
    QT_TXT_WDAY_THU,           // 星期四
    QT_TXT_WDAY_FRI,           // 星期五
    QT_TXT_WDAY_SAT,           // 星期六
    QT_TXT_WLAN_NONE,          // 无线网热点列表：未发现无线网络 2026.10.31
    QT_TXT_WLAN_SVC_OFF,       // 无线网热点列表：无线服务未启用 2026.10.31
    QT_TXT_WLAN_CONNECTED,     // 无线网热点列表：已连接标记 2026.10.31
    QT_TXT_WLAN_MORE,          // 无线网热点列表：+ 还有 %d 个网络（截断提示）2026.10.31
    QT_TXT_WLAN_PSK_TITLE,     // 无线网连接：网络安全密钥输入标签 2026.10.31
    QT_TXT_WLAN_PSK_EMPTY,     // 无线网连接：密钥为空提示 2026.10.31
    QT_TXT_SYS_DATE_SETTINGS,  // 系统区时钟右键：调整日期和时间 2026.11.01
    QT_TXT_SYS_TIMEZONE,       // 系统区时钟右键：更改时区 2026.11.01
    QT_TXT_CAL_TODAY,          // 月历浮窗底栏：今天 2026.11.01
    QT_TXT_CAL_WDAY_SUN,       // 月历列头：日（一字符，SUN..SAT 与 wDayOfWeek 序一致）2026.11.01
    QT_TXT_CAL_WDAY_MON,       // 月历列头：一
    QT_TXT_CAL_WDAY_TUE,       // 月历列头：二
    QT_TXT_CAL_WDAY_WED,       // 月历列头：三
    QT_TXT_CAL_WDAY_THU,       // 月历列头：四
    QT_TXT_CAL_WDAY_FRI,       // 月历列头：五
    QT_TXT_CAL_WDAY_SAT,       // 月历列头：六
    QT_TXT_WR_OPENLOC,         // 窗口列表右键：打开程序所在位置 2026.11.02
    QT_TXT_WR_COPYPATH,        // 窗口列表右键：复制路径 2026.11.02
    // ---- 开始按钮+开始菜单（v1.0.93）2026.11.02 ----
    QT_TXT_SM_SEARCH_HINT,     // 搜索框占位文案
    QT_TXT_SM_EMPTY,           // 程序区空态文案（搜索无命中/最近为空）
    QT_TXT_SM_CONTROL_PANEL,   // 常用区：控制面板
    QT_TXT_SM_SETTINGS,        // 常用区：设置
    QT_TXT_SM_LOGOFF,          // 常用区：注销
    QT_TXT_SM_SHUTDOWN,        // 常用区：关机
    QT_TXT_SM_LOGOFF_CONFIRM,  // 注销确认框正文
    QT_TXT_SM_SHUTDOWN_CONFIRM,// 关机确认框正文
    QT_TXT_SM_TIP_CONTROL,     // 常用区 tooltip：控制面板说明
    QT_TXT_SM_TIP_SETTINGS,    // 常用区 tooltip：设置说明
    QT_TXT_SM_TIP_LOGOFF,      // 常用区 tooltip：注销说明
    QT_TXT_SM_TIP_SHUTDOWN,    // 常用区 tooltip：关机说明
    QT_TXT_SM_LAUNCH_FAIL,     // 启动失败提示（含 %s 占位）
    QT_TXT_SM_TITLE,           // 快速窗口（开始菜单弹出窗）标题栏文字 2026.11.03
    QT_TXT_MNU_SETTINGS,       // 功能菜单：设置 2026.11.03
    QT_TXT_DLG_SETTINGS,       // 设置窗标题 2026.11.03
    QT_TXT_SET_AUTOSTART,      // 设置窗：开机自动启动（复选框）2026.11.03
    QT_TXT_SET_AUTOSTART_FAIL, // 设置窗：开机启动设置失败提示 2026.11.03
    QT_TXT_SM_MENU_DEL,        // 快速窗口瓦片右键：删除（单条最近历史）2026.11.04
    QT_TXT_SM_MENU_CLEAR,      // 快速窗口瓦片右键：清空（全部最近历史）2026.11.04
    QT_TXT_SM_CLEAR_CONFIRM,   // 快速窗口：清空全部最近历史二次确认正文 2026.11.04
    QT_TXT_COUNT
};
LPCTSTR QtLS(QT_TXT a_eIdx);  // 按当前语言（g_eQtLang）取界面文本，越界兜底中文
class CQtAppCatalog;                              // 数据层单例（StartCatalog.h，开始菜单搜索池/最近程序）2026.11.02
extern CQtAppCatalog g_theCatalog;                // 全局单实例（StartCatalog.cpp 定义；无窗口依赖）
void QtGradientH(CDC* a_pDC, const CRect& a_rc, COLORREF a_cr1, COLORREF a_cr2);   // 水平渐变填充（标题栏/关于窗头部/收缩边条共用）



#ifdef _UNICODE
#if defined _M_IX86
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='x86' publicKeyToken='6595b64144ccf1df' language='*'\"")
#elif defined _M_X64
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='amd64' publicKeyToken='6595b64144ccf1df' language='*'\"")
#else
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif
#endif


