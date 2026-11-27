#pragma once

// ==================== 开始菜单数据层（v1.0.93）2026.11.02 ====================
// CQtAppCatalog：最近程序埋点/持久化 + 搜索池枚举/缓存/合并 + 条目/图标缓存。
// 数据源决议（design §0）：C-1=QuickTool 自身启动埋点、容量 30 条；C-2=全量池
//（开始菜单目录 .lnk ∪ 控制面板命名空间 ∪ Recent 中不在前两者的 exe）；
// C-3=控制面板 shell 命名空间；C-6=注销/关机先弹确认框。全部决议隔离在本类内部，
// UI 层零依赖（无窗口依赖，构造于静态初始化）。
// v1.0.98 搜索对齐 Windows：池并入 shell:AppsFolder 应用枚举（UWP/系统应用，「计算器」
// 「记事本」可搜可启，解析名直启）与系统设置词条静态表（ms-settings:/CPL 别名深链，中英
// 关键词命中——输入「删除」出删除临时文件/更改或删除程序等）；ms-settings: 启动经
// explorer.exe 中继（提权进程直激 ms- URI 被系统静默拦截，2026.10.31 实测先例）。
// v1.0.147 池并入软件内快捷方式（Icons\ 分组目录+树目录列表 [PathN]）：用户自建快捷方式
// 是「搜得到」的第一梯队（序号 lnk 以目标 exe 名检索，文件名/描述/口语别名多键可搜）；
// 开始菜单 .lnk 显示名改用 shell 本地化名（desktop.ini 定名，Accessories\Paint.lnk→
// 「画图」），目标 exe 名入关键词保英文可搜。
// 持久化：Config.ini [RecentApps] 节（AppN=时间戳|次数|路径，整节重建回写先例=
// [WndList]）；QuickPos.ini [StartMenu] 属 CStartMenuWnd（StartMenuWnd.cpp）。
// 图标：惰性提取缓存（上限 QT_SM_ICON_CACHE_MAX），FreeIcons 全量 DestroyIcon。

// 条目类型（合并去重后的池内身份）
enum QT_APP_KIND {
    QT_APP_RECENT   = 0,   // 最近记录补池的 exe（不在开始菜单/CPL 中）
    QT_APP_STARTMENU= 1,   // 开始菜单目录 .lnk（用户+公共，递归）
    QT_APP_CPL      = 2,   // 控制面板命名空间项（::{21EC2020-…} 枚举）
    QT_APP_PIN      = 3,   // 常用区固定项（sPath 为伪指令/系统入口）
    QT_APP_UWP      = 4,   // 应用（shell:AppsFolder 枚举：UWP+系统应用，sPath=解析名）2026.11.03
    QT_APP_SETTINGS = 5,   // 系统设置词条（ms-settings:/控制面板别名/管理单元，静态表）2026.11.03
    QT_APP_OWN      = 6,   // 软件内快捷方式（Icons\ 分组目录+树目录列表 [PathN]）v1.0.147
};

// 一枚池条目
struct QT_APP_ITEM {
    CString sName;         // 显示名（.lnk 去扩展名 / CPL 显示名 / exe 文件名 / 固定项词条）
    CString sDesc;         // 说明（.lnk 描述 / IQueryInfo tip；可空）
    CString sPath;         // 启动对象：exe 或 .lnk 全路径 | ::{GUID} 解析名 | ms-settings: | control.exe | qt:logoff/qt:shutdown 伪指令
    CString sArgs;         // 启动参数（.lnk GetArguments；可空）
    CString sWorkDir;      // 工作目录（可空）
    CString sKey;          // 去重键（规范化小写：目标路径 / CPL 解析名 / 伪指令）
    CString sKeys;         // 搜索关键词（空格分隔预小写：设置词条/UWP 解析名；空=仅按名称匹配）2026.11.03
    FILETIME ftLast;       // 最近启动时间（0=从未；来自 Recent 记录）
    int     iLaunchCnt;    // 累计启动次数
    BYTE    byKind;        // QT_APP_KIND
    HICON   hIcon;         // 惰性缓存图标（NULL=未提取；FreeIcons 统一销毁，绝不重复销毁）；
                            // 浅拷贝共享句柄：所有权归 m_aPool 池内条目，拷贝件不得 DestroyIcon（CArray 需拷贝语义，禁拷贝不可行，FR-7.3）2026.11.06

    QT_APP_ITEM(){
        ZeroMemory(&ftLast,sizeof(ftLast));
        iLaunchCnt=0;
        byKind=QT_APP_RECENT;
        hIcon=NULL;
    }
};

// 一条最近启动记录（独立于池：池重建不清空最近历史）
struct QT_RECENT_REC {
    CString   sKey;        // 规范化小写 exe 全路径（去重键）
    CString   sPath;       // 原始大小写路径（落盘/启动显示用）
    FILETIME  ftLast;      // 最近启动时间
    int       iCount;      // 累计次数

    QT_RECENT_REC(){
        ZeroMemory(&ftLast,sizeof(ftLast));
        iCount=0;
    }
};

class CQtAppCatalog {
public:
    CQtAppCatalog();

    // ---- 最近程序（C-1：QuickTool 启动链路埋点）----
    void RecordLaunch(LPCTSTR a_lpszExePath);       // 启动成功埋点（空/非绝对路径/非 .exe 忽略；同路径去重置顶+时间戳/次数；上限淘汰队尾；置脏）
    void LoadRecent();                              // 读 Config.ini [RecentApps]（懒加载幂等）
    void SaveRecent();                              // 脏标记置位才写（整节重建回写，[WndList] 先例）
    void FlushIfDirty();                            // 主帧防抖入口：距上次写盘 ≥10s 且脏才落盘
    int  RecentCount() const { return (int)m_aRecent.GetSize(); }   // 最近记录条数（AC-8 用）；前置条件：不触发懒加载——先调 LoadRecent/EnsureIndex 或任何 HasRecent/DeleteRecent 等入口后计数才准确（FR-7.2 注记）2026.11.06
    BOOL HasRecent(LPCTSTR a_lpszKey);              // 该去重键是否有最近记录（快速窗口右键「删除」灰显判定）2026.11.04
    BOOL DeleteRecent(LPCTSTR a_lpszKey);           // 删除一条最近记录（池内同键 ftLast/次数清零+立即落盘）2026.11.04
    void ClearRecent();                             // 清空全部最近记录（全池 ftLast/次数清零+立即落盘）2026.11.04

    // ---- 搜索池（C-2：全量池）----
    void EnsureIndex(BOOL a_bForce=FALSE);          // 60s TTL 缓存；500ms 预算/800 条封顶重建
    int  DefaultView(CArray<int,int>& a_riOut);     // 缺省视图：池内 ftLast!=0 条目按时间倒序（FR-B4/AC-8/AC-9 口径，v3 M2 定案）
    int  Query(const CString& a_sFilter,CArray<int,int>& a_riOut);   // 非空 filter 全池大小写不敏感子串过滤（sName）；
                                                    // 排序=ftLast 降序→名称升序；跨源同名去重只留一份
                                                    //（自建>PIN>最近>开始菜单>UWP>CPL>设置，v1.0.148）；空串不进 Query（返回 0）
    QT_APP_ITEM* Item(int a_iIdx);                  // 池条目（越界 NULL；重建前有效）
    HICON ItemIcon(int a_iIdx,int a_iPx=32);        // 惰性提取（a_iPx>32 用 SHIL_EXTRALARGE 档；缓存上限 200）
    void FreeIcons();                               // 全量销毁缓存图标（菜单关闭调用）
    int  PinIndex(int a_iPin) const;                // 常用区固定项池下标（0..3；不在场 -1）
    BOOL Activate(int a_iIdx,HWND a_hWndErrOwner);  // 启动分发（见 cpp 头注释）；成功 exe 记埋点
private:
    CQtAppCatalog(const CQtAppCatalog&);            // 禁拷贝（含 GDI 句柄成员）
    CQtAppCatalog& operator=(const CQtAppCatalog&);

    void EnsureRecentLoaded();                      // LoadRecent 懒加载收口
    void SyncRecentToPool();                        // 最近记录时间戳/次数同步到池内同键条目（RecordLoad/EnsureIndex 后）
    int  FindByKey(LPCTSTR a_lpszKey) const;        // 池内按去重键查下标（-1=无）
    void BuildPool();                               // 全量池重建（开始菜单 .lnk 递归+CPL 枚举+Recent 补池+PIN 追加）
    int  AddPoolItem(const QT_APP_ITEM& a_itm);     // 入池（同键去重；返回池下标；池满丢弃返回 -1）
    void EnumStartLinks(const CString& a_sDir,int a_iDepth,DWORD a_dwDeadline,BOOL a_bOwnNames);  // 目录 .lnk 递归（深度≤3；a_bOwnNames=软件内目录：检索键含 .lnk 文件名/描述/别名）v1.0.147
    void EnumCpl(DWORD a_dwDeadline);               // 控制面板命名空间枚举（::(21EC2020…)）
    void EnumAppsFolder(DWORD a_dwDeadline);        // shell:AppsFolder 枚举（UWP/系统应用→解析名直启）2026.11.03
    void EnumSettings();                            // 系统设置词条静态表入池（ms-settings:/CPL 别名）2026.11.03
    void EnumOwnLinks(DWORD a_dwDeadline);          // 软件内快捷方式枚举（Icons\ 分组目录+树目录列表→EnumStartLinks 自名模式）v1.0.147
    void SortIndices(CArray<int,int>& a_raIdx) const;   // 下标集排序：ftLast 降序→名称升序

    CArray<QT_APP_ITEM,QT_APP_ITEM&> m_aPool;       // 合并去重后的全池
    CArray<QT_RECENT_REC,QT_RECENT_REC&> m_aRecent; // 最近启动记录（队首=最近）
    BOOL   m_bRecentLoaded;                         // [RecentApps] 已读盘
    BOOL   m_bIndexOk;                              // 池已构建
    DWORD  m_dwIndexTick;                           // 池构建时刻（TTL 判定）
    BOOL   m_bDirty;                                // 最近记录有未落盘变更
    DWORD  m_dwLastFlush;                           // 上次写盘时刻（10s 防抖）
    int    m_iIconCached;                           // 已缓存图标数（上限闸）
};

extern CQtAppCatalog g_theCatalog;                  // stdafx.h 同句声明（此处再出一次便于本头独立编译）
