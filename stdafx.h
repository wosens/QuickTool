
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


#include <list>             // CListString 直接依赖 std::list，显式包含不再靠传递引入（FR-9.2）2026.11.06
typedef std::list<CString> CListString;   // 基础类型显式 std:: 限定（FR-9.2）2026.11.06

// 贴边唤出保持期=鼠标离开主窗后自动折叠延时（v1.0.155 起设置页可配，Config.ini [General] EdgeShrinkDelay）2026.11.27
#define QT_EDGE_SHRINK_DEF_MS 500      // 缺省：鼠标离开后 500ms 自动折叠（用户需求：原固定 1500ms 太久）
#define QT_EDGE_SHRINK_MIN_MS 200      // 下限：不得低于 200ms 轮询拍/TME 重武装限频，防过短自激振荡
#define QT_EDGE_SHRINK_MAX_MS 10000    // 上限：防误输超大值把折叠等成永不到点


const CString DEF_APPLICATION_TITLE =_T("闪现");      // 软件名中文来源；英文模式经 QtAppTitle() 显示"QuickTool" 2026.10.22
const CString DEF_APPLICATION_VER   =_T("v1.0.213");  // 版本串（详细改版史以 readme.txt 为准，本行不赘述）2026.12.15
CString QtAppTitle();  // 按当前语言返回软件名：英文"QuickTool"/中文"闪现"（主窗标题/标题栏 tooltip/关于窗共用）2026.10.22
BOOL QtThreadInMenuMode();  // 本线程是否处于 TrackPopupMenu 菜单模态（可见 #32768 菜单窗在场检测，v1.0.106 换判据防 GUI_INMENUMODE 残留冻死置顶维护）：模态循环期间 WM_TIMER 照常分发，置顶维护入口据此冻结 z 序操作（实现在 QuickToolDlg.cpp）
BOOL QtDragInProgress();    // v1.0.119 拖放进行期停火判据：跨进程拖放（资源管理器拖文件到树/图标区）期间置顶重申/对抗压制/出拳抢前台/AttachThreadInput 都会打断源进程 DoDragDrop 模态循环致拖放中断（实现在 QuickToolDlg.cpp）
void QtTrayRelaunchElevated(); // v1.0.122 托盘宿主完整性高于本进程（UIPI 拒托盘消息）时提权重启自身：runas 成功则本实例保存退出；用户取消 UAC 则持久化 declined 防重复弹窗（实现在 QuickToolDlg.cpp）
DWORD QtProcessIntegrityLevel(DWORD a_dwPid); // v1.0.123 进程完整性级别（TokenIntegrityLevel；打不开返回 0）（实现在 QuickToolDlg.cpp）
extern BOOL g_bTrayElevateRequest;  // v1.0.122 SysArea 托盘 UIPI 连拒置位 → 主对话框 OnTimer 消费执行提权重启
extern BOOL g_bTrayElevateDeclined; // v1.0.122 用户曾拒绝提权 UAC（持久化 Config.ini [General] TrayElevateDeclined）
extern BOOL g_bTrayElevateSuppressed; // v1.0.122 用户拒绝 UAC 后置位：SweepTray 不再计数不再弹（防日志刷屏）
extern HANDLE g_hSingleInstanceMutex; // v1.0.123 单实例互斥体（InitInstance 创建持有；提权重启发起后主动释放供新实例接管）
HWND QtFindCoveringWnd(HWND a_hSelf,int a_iMinW,int a_iMinH);   // v1.0.107 遮挡方取证：z 序上方第一个构成真实遮挡的他人窗（NULL=无遮挡；跳过规则与遮挡检测同源，相交阈值参数化主窗 8x8/边条 2x2；实现在 QuickToolDlg.cpp）
void QtLogCoverOffender(LPCTSTR a_szTag,HWND a_hOff,HWND a_hSelf); // v1.0.107 遮挡方身份行（类名/标题/pid/映像名/矩形/置顶位，写 QTL_log.txt；实现在 QuickToolDlg.cpp）
BOOL QtSuppressCoverWnd(HWND a_hSelf,HWND a_hOff,LPCTSTR a_szTag); // v1.0.107 对抗压制：遮挡窗 HWND_BOTTOM 压底+带内邻位压下（每步回读 z 序验证；失败记 deny+GetLastError；系统壳面绝不压；实现在 QuickToolDlg.cpp）
BOOL QtImeHoldAbove(HWND a_hSelf,HWND a_hExtra,HWND* a_phVictim=NULL,HWND* a_phIme=NULL); // v1.0.108 输入法让位总闸（v1.0.109 双受害窗，v1.0.111 下方链+沉窗对出参：确认受害窗压着输入法窗时交出句柄；实现在 QuickToolDlg.cpp）
BOOL QtImeSoftHold();   // v1.0.111 软预持：本进程窗持焦（带插入符=文本输入位）且输入法开启（中文）态=候选窗随时到场期，置顶重申全链停火（实现在 QuickToolDlg.cpp）
HWND QtTrayOverflowWnd(void); // v1.0.203 折叠托盘溢出窗（explorer 的 NotifyIconOverflowWindow，TOPMOST 面板）可见句柄，不可见/不在场=NULL：贴边收缩豁免、遮挡检测跳过、主窗/边条置顶维护让位、唤出/溢出钮沉窗的单一事实源（实现在 QuickToolDlg.cpp）
void QtYieldToTrayOverflow(HWND a_hSelf,LPCTSTR a_szTag); // v1.0.203 让位沉窗：a_hSelf 仍在折叠托盘面板上方时沉到其正下（只动自家窗；已在其下/自身隐藏=无操作；实现在 QuickToolDlg.cpp）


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
    QT_TXT_POP_OPEN_SHORTCUT, // 树右键：打开目标所在位置（v1.0.206 统一命名，原「打开快捷键所指向的位置」）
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
    QT_TXT_WR_OPENLOC,         // 窗口列表右键：打开目标所在位置（v1.0.206 统一命名，原「打开程序所在位置」）
    QT_TXT_WR_COPYPATH,        // 窗口列表右键：复制路径 2026.11.02
    QT_TXT_WR_AUTOSORT,        // 窗口列表右键：自动排序（按进程名）2026.11.25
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
    QT_TXT_MSG_ICON_DUP,       // 拖入查重：目标已存在于分组 %s，未重复添加（含 %s 占位）2026.11.17
    QT_TXT_MSG_LOWIL_ASK,      // 启动低完整性（Low）询问：是否提升权限重启 2026.11.17
    QT_TXT_MSG_LOWIL_FAIL,     // 启动低完整性提升失败：告知可能无法写入文件 2026.11.17
    // ---- Jump List 最近打开（v1.0.150；2026.11.26 v1.0.151 修正块位：枚举须与文本表
    // 同序——此前插在 SM 块前而表追加在表尾，索引错位 24 槽致取词串位，经「打开」子菜
    // 单标题暴露（v1.0.150 列表窗文案同源错位一并修复），现统一置于两处末尾 ----
    QT_TXT_JUMP_TITLE,         // 最近打开文件列表窗标题（含 %s 进程名占位）2026.11.26
    QT_TXT_JUMP_COL_PATH,      // 最近打开文件列表：文件列头 2026.11.26
    QT_TXT_JUMP_COL_TIME,      // 最近打开文件列表：打开时间列头 2026.11.26
    QT_TXT_JUMP_COL_SRC,       // 最近打开文件列表：来源列头 2026.11.26
    QT_TXT_JUMP_SRC_AUTO,      // 最近打开文件列表：自动记录来源标签 2026.11.26
    QT_TXT_JUMP_EMPTY,         // 最近打开文件列表：空记录提示 2026.11.26
    QT_TXT_JUMP_TIP,           // 最近打开文件列表：底栏双击操作提示 2026.11.26
    QT_TXT_JUMP_MORE,          // 「打开」子菜单超额首项：更多 ...（>20 条时点击弹全量选择窗）2026.11.26
    QT_TXT_JUMP_TIP_OPEN,      // 最近打开文件选择窗（更多）：底栏双击打开提示 2026.11.26
    QT_TXT_SET_SHRINKDELAY,    // 设置窗：鼠标离开主窗后自动折叠延时标签（毫秒）2026.11.27
    QT_TXT_WR_RECENT_SUB,      // 窗口列表右键：「最近打开」子菜单标题（显示该任务最近打开的文件，「打开」子菜单保持原样）2026.11.28
    QT_TXT_JUMP_EMPTY_SUB,     // v1.0.158 窗口列表右键：「最近打开」子菜单空态置灰提示项 2026.11.28
    QT_TXT_MSG_COPY_FAIL,      // v1.0.165 图标区拖到树文件夹：复制 .lnk 失败提示（复制语义替代移动，原件不删）2026.11.30
    // ---- 月历日程/提醒（v1.0.174 任务8335b546）：枚举与 zh/en 表同步尾插 ----
    QT_TXT_SCH_MENU_ADD,        // 月历日格右键：添加日程
    QT_TXT_SCH_MENU_EDIT,       // 月历日格右键：修改日程
    QT_TXT_SCH_MENU_DEL,        // 月历日格右键：删除日程
    QT_TXT_SCH_DLG_ADD,         // 日程编辑窗标题：新建日程
    QT_TXT_SCH_DLG_EDIT,        // 日程编辑窗标题：修改日程
    QT_TXT_SCH_TYPE,            // 区块：类型
    QT_TXT_SCH_TYPE_EVENT,      // 类型：日程
    QT_TXT_SCH_TYPE_BIRTHDAY,   // 类型：生日
    QT_TXT_SCH_TYPE_ANNIV,      // 类型：纪念日
    QT_TXT_SCH_TYPE_COUNTDOWN,  // 类型：倒数日
    QT_TXT_SCH_TIME,            // 区块：提醒时间
    QT_TXT_SCH_TIME_DATE,       // 提醒时间：日期
    QT_TXT_SCH_TIME_CLOCK,      // 提醒时间：时间
    QT_TXT_SCH_REPEAT,          // 区块：重复
    QT_TXT_SCH_RP_NONE,         // 不重复
    QT_TXT_SCH_RP_DAILY,        // 每天
    QT_TXT_SCH_RP_WEEKDAYS,     // 周一到周五
    QT_TXT_SCH_RP_WEEKLY,       // 每周
    QT_TXT_SCH_RP_WEEKEND,      // 周末
    QT_TXT_SCH_RP_MONTHLY,      // 每月
    QT_TXT_SCH_RP_YEARLY,       // 每年
    QT_TXT_SCH_RP_CUSTOM,       // 自定义
    QT_TXT_SCH_FREQ,            // 区块：频率
    QT_TXT_SCH_FREQ_DAY,        // 频率：天
    QT_TXT_SCH_FREQ_WEEK,       // 频率：周
    QT_TXT_SCH_FREQ_MONTH,      // 频率：月
    QT_TXT_SCH_FREQ_YEAR,       // 频率：年
    QT_TXT_SCH_EVERY,           // 每 N 天：前缀「每」
    QT_TXT_SCH_END,             // 区块：结束重复
    QT_TXT_SCH_END_NEVER,       // 永不重复
    QT_TXT_SCH_END_DATE,        // 时间（结束日期）
    QT_TXT_SCH_END_COUNT,       // 次数
    QT_TXT_SCH_ADV,             // 区块：提醒设置
    QT_TXT_SCH_ADV_REMIND,      // 提醒
    QT_TXT_SCH_ADV_START,       // 开始时
    QT_TXT_SCH_ADV_5M,          // 5 分钟前
    QT_TXT_SCH_ADV_10M,         // 10 分钟前
    QT_TXT_SCH_ADV_15M,         // 15 分钟前
    QT_TXT_SCH_ADV_30M,         // 30 分钟前
    QT_TXT_SCH_ADV_1H,          // 1 小时前
    QT_TXT_SCH_ADV_1D,          // 1 天前
    QT_TXT_SCH_ADV_2D,          // 2 天前
    QT_TXT_SCH_ADV_1W,          // 1 周前
    QT_TXT_SCH_ADV_CUSTOM,      // 自定义
    QT_TXT_SCH_ADV_DAYS,        // 自定义提前量：天
    QT_TXT_SCH_ADV_HOURS,       // 自定义提前量：小时
    QT_TXT_SCH_ADV_MINS,        // 自定义提前量：分钟
    QT_TXT_SCH_ALARM,           // 区块：闹钟提醒
    QT_TXT_SCH_ALARM_ON,        // 到点播放闹铃
    QT_TXT_SCH_NOTE,            // 区块：备注
    QT_TXT_SCH_ERR_MASK_EMPTY,  // 校验：自定义重复请至少勾选一项
    QT_TXT_SCH_ERR_END_BEFORE,  // 校验：结束日期须晚于提醒日期
    QT_TXT_SCH_DEL_CONFIRM,     // 删除日程二次确认（含 %s 占位：类型+时间+备注）
    QT_TXT_SCH_REMIND_CLOSE,    // 提醒窗：关闭
    QT_TXT_SCH_REMIND_HINT,     // 提醒窗：提示行（点击窗口关闭）
    // ---- 日程摘要区（v1.0.175：备注下方实时提示，枚举与 zh/en 表同步尾插）----
    QT_TXT_SCH_SUM_LABEL,       // 摘要区标签：提示
    QT_TXT_SCH_SUM_EACH,        // 每个（周几/周末列举前缀）
    QT_TXT_SCH_SUM_DE,          // 连接词：的 / " at "
    QT_TXT_SCH_SUM_SEP,         // 列表分隔：、
    QT_TXT_SCH_SUM_COMMA,       // 句段分隔：，
    QT_TXT_SCH_SUM_DAY_FMT,     // %d 日
    QT_TXT_SCH_SUM_MON_FMT,     // %d 月
    QT_TXT_SCH_SUM_EVERN_FMT,   // 每 %d 天
    QT_TXT_SCH_SUM_END_CNT_FMT, // 重复次数 %d 次
    QT_TXT_SCH_SUM_END_DATE_FMT,// 直到 %04d.%02d.%02d 日
    QT_TXT_SCH_SUM_END_NEVER,   // 永不结束
    QT_TXT_SCH_SUM_ALARM,       // +闹铃
    QT_TXT_SCH_SUM_NONE_FMT,    // 不重复全日期：%d年%d月%d日 %s
    // ---- 日程管理窗（v1.0.178：枚举与 zh/en 表同步尾插）----
    QT_TXT_SCH_MENU_VIEW,       // 日格右键：查看日程
    QT_TXT_SCHM_TITLE,          // 管理窗标题：日程管理
    QT_TXT_SCHM_ALLTYPE,        // 类型下拉：全部（类型）
    QT_TXT_SCHM_ALLRANGE,       // 范围按钮：全部（日期）
    QT_TXT_SCHM_PREVDAY,        // 前一天
    QT_TXT_SCHM_TODAY,          // 今天（范围按钮）
    QT_TXT_SCHM_NEXTDAY,        // 后一天
    QT_TXT_SCHM_THISWEEK,       // 本周
    QT_TXT_SCHM_PREVMON,        // 上月
    QT_TXT_SCHM_THISMON,        // 本月
    QT_TXT_SCHM_NEXTMON,        // 下月
    QT_TXT_SCHM_COL_START,      // 列头：开始日期
    QT_TXT_SCHM_COL_END,        // 列头：结束日期
    QT_TXT_SCHM_COL_TRIG,       // 列头：触发条件
    QT_TXT_SCHM_COL_ENDC,       // 列头：结束条件
    QT_TXT_SCHM_COL_CNT,        // 列头：重复次数
    QT_TXT_SCHM_MENU_EDIT,      // 列表右键：编辑日程
    QT_TXT_SCHM_DEL_TITLE,      // 删除选择窗标题：删除日程
    QT_TXT_SCHM_DEL_ONE,        // 删除方式：仅删除本次活动
    QT_TXT_SCHM_DEL_FROM,       // 删除方式：删除此活动和将来的活动
    QT_TXT_SCHM_DEL_ALL,        // 删除方式：删除所有活动
    QT_TXT_SCHM_DEL_HINT,       // 删除选择窗提示
    QT_TXT_SYS_SHOWDESKTOP,   // 系统区时钟右键：显示桌面（尾插：枚举须与 zh/en 表同位，2026.12.08）
    QT_TXT_SYS_TASKMANAGER,   // 系统区时钟右键：任务管理器（尾插同上 2026.12.08）
    QT_TXT_ICON_COPY_PATH,    // 图标区右键：复制路径（复制 .lnk 指向的目标文件路径；尾插同上 2026.12.09）
    QT_TXT_SM_MENU_OPENLOC,   // 快速窗口搜索列表右键：打开目标所在位置（尾插同上 2026.12.15）
    QT_TXT_SM_MENU_COPYPATH,  // 快速窗口搜索列表右键：复制路径（尾插同上 2026.12.15）
    QT_TXT_COUNT
};
LPCTSTR QtLS(QT_TXT a_eIdx);  // 按当前语言（g_eQtLang）取界面文本，越界兜底中文
class CQtAppCatalog;                              // 数据层单例（StartCatalog.h，开始菜单搜索池/最近程序）2026.11.02
extern CQtAppCatalog g_theCatalog;                // 全局单实例（StartCatalog.cpp 定义；无窗口依赖）
void QtGradientH(CDC* a_pDC, const CRect& a_rc, COLORREF a_cr1, COLORREF a_cr2);   // 水平渐变填充（标题栏/关于窗头部/收缩边条共用）
void QtEdgeBarLog(LPCTSTR a_szFmt,...);           // 拖影像诊断等共用 QTL 日志（旗标保护，实现在 QuickToolDlg.cpp）



#ifdef _UNICODE
#if defined _M_IX86
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='x86' publicKeyToken='6595b64144ccf1df' language='*'\"")
#elif defined _M_X64
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='amd64' publicKeyToken='6595b64144ccf1df' language='*'\"")
#else
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif
#endif


