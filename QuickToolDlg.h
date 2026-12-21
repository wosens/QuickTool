
// QuickToolDlg.h : 头文件
//

#pragma once
#include "afxcmn.h"
#include <afxole.h>
#include "TrayIcon.h"
#include "CAutoStick.h"
#include "EdgeBarWnd.h"
#include "SysAreaWnd.h"
#include "JumpListReader.h"    // QT_JUMP_ITEM：窗口列表右键「打开」子菜单与列表窗共用采集结果 2026.11.26


class CQuickToolDlg;
class CMyWndListCtrl;                                   // 任务栏式窗口列表（树下方）2026.10.27

#define ICON_PANEL_DEF_WIDTH    76              // 图标区缺省宽度（16x16 图标一排多个）2026.10.20
#define ICON_PANEL_MIN_WIDTH    42              // 图标区最小宽度 2026.10.20
#define ICON_SPLITTER_WIDTH     3               // 分隔条宽度（像素）2026.10.20
#define ICON_DIR_NAME           _T("Icons\\")   // 图标快捷方式存放目录（exe 同目录）2026.10.20
#define QT_GROUP_BAR_H          16              // 图标区分组条高度（名称显示+上下拖动改组高度）2026.10.26
#define QT_GROUP_MIN_H          24              // 分组图标列表最小高度（一行图标）2026.10.26
#define QT_GROUP_DEF_H          96              // 分组缺省高度（未保存记录且非末组时用）2026.10.26
#define QT_LAYOUT_MAX_GRP       64              // 布局归一化单次参与分组上限（防御异常配置；超出部分整组隐藏）2026.11.03
#define QT_TREE_DUMMY_TEXT      _T("...")      // 树惰性加载占位子节点文本（不入 m_aAllPath，展开时删换真实子项，v1.0.74）2026.10.29

class CMyTreeCtrl:public CTreeCtrl{
public:
    CMyTreeCtrl();
    void SetOwner(CQuickToolDlg* a_pOwner);
    afx_msg virtual void OnDropFiles(HDROP hDropInfo);
protected:
    CQuickToolDlg* m_pOwner;

    // 内部拖放
    BOOL        m_bDragging;
    HTREEITEM   m_hDragItem;
    HTREEITEM   m_hDropTarget;
    CPoint      m_pntDragPoint;     // 拖动过程中的最近鼠标客户区坐标
    int         m_iScrollDir;       // 边缘自动滚动方向：0 不滚 / -1 向上 / 1 向下 2026.8.27
    BOOL        m_bDropOnIcons;     // 拖动悬停在图标区上（放下加入高频区）2026.10.26
    int         m_iDropGroup;       // 拖动悬停的目标分组索引（-1 无效）2026.10.26

    afx_msg void OnTvnBegindrag(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnTvnItemExpanding(NMHDR* pNMHDR, LRESULT* pResult);   // 惰性加载：展开前占位换真实子项 2026.10.29
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnTimer(UINT_PTR nIDEvent);
    afx_msg void OnNMCustomdraw(NMHDR* pNMHDR, LRESULT* pResult);   // 暗主题文字/底色自绘 2026.10.22
    afx_msg void OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu); // v1.0.169 右键菜单 owner=本控件：「最近打开」懒填充（对齐 CMyIconListCtrl v1.0.160 实机已验证形态）
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);                            // 暗主题背景 2026.10.22
    void UpdateDropTarget(CPoint point);        // 更新拖放目标检测与高亮
    void EndDrag(BOOL bDrop);
    HICON CreateTreeDragIcon(HTREEITEM a_hItem,CPoint a_pntPress,CPoint& a_rpntHot); // 自建拖影像：节点 16x16 图标（QtDragGhost 拖影窗显示）+真实抓取热点 2026.11.09

    DECLARE_MESSAGE_MAP()
};

// OLE拖放目标 - 拖动文件到文件夹时高亮显示
class CMyIconDropTarget;                                // 前置声明 2026.10.20

// 图标显示区（大图标列表）2026.10.20
class CMyIconListCtrl : public CListCtrl {
public:
    CMyIconListCtrl();
    void SetOwner(CQuickToolDlg* a_pOwner);
    void SetGroupIdx(int a_iIdx);                      // 所属分组索引（跨组拖放/回调带组）2026.10.26
    void SetHoverItem(int a_iItem);                     // 更新悬停项并重绘 2026.10.20
    void ResetHover();                                  // 清除悬停状态（重建列表后调用）2026.10.20
    void ApplyTinyFont();                               // 应用 1pt 极小字体压缩标签命中区 2026.10.20
    void ApplyTipFont();                                // Tooltip 放大到 11pt 并限宽换行 2026.10.20
    void InitIconTip();                                 // 创建自管 tracking tooltip（替换 comctl 内建悬停管线）2026.10.23
    void ForceTipHide();                                // 外部收口：撤计时+隐藏 tooltip 并清待显态（贴边收缩统一收口，popup owner=主窗不随列表销毁）2026.11.17
    void DestroyTipWindow();                            // 隐藏+销毁自管 tooltip 窗并复位句柄（分组重建防孤儿窗泄漏/复活）2026.11.17
    int  IconHitTest(CPoint a_pnt);                     // 按图标矩形精确命中（避开空标签区）2026.10.20
protected:
    void ShowIconTip(int a_iItem);                      // 程序化显示指定项 tooltip（TTM_TRACKACTIVATE 直显）2026.10.23
    void HideIconTip();                                 // 隐藏 tooltip 2026.10.23
    HICON ExtractDragIcon(int a_iItem);                 // 自建拖影像：被拖项 16x16 图标（QtDragGhost 拖影窗显示，真实抓取热点）2026.11.09
    void DragTrackPoint(CPoint a_pntClient);            // 拖动跟踪：图像贴光标+更新落点（消息/看护共用）2026.10.27
    void FinishDrag(BOOL a_bDrop, CPoint a_pntClient);  // 拖动收尾统一入口（含拖放落点，幂等）2026.10.27
    CQuickToolDlg*  m_pOwner;
    int             m_iGroupIdx;                        // 所属分组索引（-1 未设置）2026.10.26
    BOOL            m_bDragging;                        // 内部拖动排序进行中
    BOOL            m_bDragCaptureLost;                 // 拖动中捕获被夺（看护定时器接管驱动）2026.10.27
    BOOL            m_bDragEverLost;                    // 本次拖动曾失捕（粘性：抬起消息被别窗吃掉时看护就地收尾的依据）2026.10.27
    int             m_iDragItem;                        // 被拖动项索引
    int             m_iDropIndex;                       // 悬停目标项索引（-1 无效）
    CPoint          m_pntDragPoint;                     // 按下时的鼠标客户区坐标
    int             m_iHoverItem;                       // 鼠标悬停项索引（-1 无）2026.10.20
    BOOL            m_bHoverTracked;                    // 是否已注册 WM_MOUSELEAVE 跟踪 2026.10.20
    CFont           m_ftTiny;                           // 1pt 极小字体：压缩空标签命中区，防点击串行 2026.10.20

    HWND            m_hwndTip;                          // 自绘 tooltip 窗 QTIconTip（v1.0.134 弃 tooltips_class32：实机被窗口管控工具针对「闪都没有闪」）2026.11.13
    TCHAR           m_szTipText[1024];                  // tooltip 文本固定缓冲（TRACKACTIVATE 显示期间 tooltip 直接读本缓冲，CString 重赋值会释放旧串致悬空指针崩溃，改固定缓冲永不过期 2026.10.28）
    int             m_iTipPendingItem;                  // 悬停稳定计时中的项（-1 无）2026.10.23
    BOOL            m_bTipShown;                        // tooltip 当前是否显示 2026.10.23
    CPoint          m_pntLastMouse;                     // 最近一次鼠标客户区坐标（tooltip 定位锚点，-1 表示尚无）2026.10.23
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnCaptureChanged(CWnd* pWnd);          // 拖动中被夺鼠标捕获：立即收尾拖动反馈 2026.10.27
    afx_msg void OnMouseLeave();                        // 鼠标离开清除悬停 2026.10.20
    afx_msg void OnTimer(UINT_PTR nIDEvent);            // 悬停稳定计时显示 tooltip 2026.10.23
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);                // 暗主题底色 2026.10.22
    afx_msg void OnNMCustomdraw(NMHDR* pNMHDR, LRESULT* pResult);   // 悬停高亮自绘 2026.10.20
    afx_msg void OnGetInfoTip(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnRclick(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnDropFiles(HDROP hDropInfo);          // 经典拖放兜底：加到图标区 2026.10.20
    afx_msg UINT OnGetDlgCode();
    afx_msg void OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu); // v1.0.160 右键菜单 owner=本控件：委托主对话框填「最近打开」
    DECLARE_MESSAGE_MAP()
};

// 图标区 OLE 拖放目标 2026.10.20（2026.10.26 起每组一个，带分组索引）
class CMyIconDropTarget : public COleDropTarget {
public:
    CMyIconDropTarget();
    void SetOwner(CQuickToolDlg* a_pOwner);
    void SetGroupIdx(int a_iIdx);                       // 所属分组索引（放下入组）2026.10.26
    void SetLastGroupMode(BOOL a_bLast);                // 末组模式：命中图标面板空闲区即入末组（v1.0.70）2026.10.29
protected:
    virtual DROPEFFECT OnDragEnter(CWnd* pWnd, COleDataObject* pDataObject, DWORD dwKeyState, CPoint point);
    virtual DROPEFFECT OnDragOver(CWnd* pWnd, COleDataObject* pDataObject, DWORD dwKeyState, CPoint point);
    virtual void OnDragLeave(CWnd* pWnd);
    virtual BOOL OnDrop(CWnd* pWnd, COleDataObject* pDataObject, DROPEFFECT dropEffect, CPoint point);
private:
    CQuickToolDlg* m_pOwner;
    int            m_iGroupIdx;                         // 所属分组索引（-1 未设置）2026.10.26
    BOOL           m_bLastGroup;                        // 末组模式（面板空闲区拖入用）2026.10.29
};

// 任务栏式窗口列表（树控件下方）2026.10.27：枚举当前系统全部可见顶层窗口（过滤与任务栏
// 一致），逐行显示"窗口图标+窗口标题"；当前激活窗口呈选中态；单击条目激活对应窗口、
// 再点已激活窗口则最小化（完全模拟任务栏点击逻辑）；与树之间为可上下拖动的竖向分隔条，
// 高度持久化 Config.ini [General] WndListHeight
// 显示行描述（FR-3 折叠态派生）2026.10.30：显示行 → 代表窗口/窗口组；行 lParam 恒存
// hRep（组行=组首成员、单窗行=自身）；显示行（含组行）永远由 ApplyCollapseState 从
// 窗口粒度数据派生，m_aOrder/[WndList] 持久化恒窗口粒度（Q6 缺省）
struct QT_WND_ROW {
    HWND hRep=NULL;     // 代表 hwnd：组行=组首成员（m_aOrder 中最靠前者）；单窗口行=自身；NSDMI 默认初始化（FR-6.11）2026.11.06
    BOOL bGroup=FALSE;  // TRUE=折叠组行；NSDMI 同上
};

class CMyWndListCtrl : public CListCtrl {
public:
    friend class CQuickToolDlg;                     // ApplyTheme 同步窗口列表图像列表/视图底色 2026.11.10
    CMyWndListCtrl();
    void SetOwner(CQuickToolDlg* a_pOwner);
    void Init();                                        // 字体/图像列表/单列（Create 成功后调用一次）
    void Refresh();                                     // 重新枚举窗口并同步前台选中态（1s 周期+唤出即刷）
    void HandleShellEvent(UINT a_uCode, HWND a_hWnd);   // Shell 钩子事件（HSHELL_REDRAW/FLASH）：已列窗口图标+标题行级就地刷新（消息驱动免轮询）2026.10.30
    void SetFlashHwnds(HWND* a_pHwnds,int a_iCount);    // 闪烁任务行高亮同步（hwnd 集零变化零流量；变化即重绘）2026.11.24
    void HideRowTip();                                  // 隐藏行 tooltip 并清行号（贴边收缩收口/按下即撤共用）2026.11.17
    void AdjustColumnWidth();                           // 单列宽=客户区宽（布局时调用）
protected:
    static HICON GetWndSmallIcon(HWND a_hWnd);          // 取窗口小图标（WM_GETICON→GCLP→QUERYDRAGICON 兜底）
    void LoadOrder();                                   // 读 Config.ini [WndList] 顺序键（稳定序基准）2026.10.28
    void SaveOrder();                                   // 顺序落盘（拖拽落定/压缩时调用）2026.10.28
    int  OrderRank(HWND a_hWnd);                        // hwnd 的稳定序位次（未登记=追加尾）2026.10.28
    void BeginRowDrag(CPoint a_pnt);                    // 行内拖拽换位启动（捕获式，沿用图标区拖拽模式）2026.10.28
    void ActivateRow(int a_iItem);                      // 行点击激活/最小化（抬起驱动，v1.0.70 缺陷②修复）2026.10.29
    void DragTrackPoint(CPoint a_pntClient);            // 拖拽跟踪（落位指示+滚动；FR-1 拖出态转换）2026.10.28/10.30
    void FinishDrag(BOOL a_bDrop);                      // 拖拽收尾（统一幂等入口）2026.10.28
    HWND    RowHwnd(int a_iRow) const;                  // 显示行 → 代表 hwnd（组行=组首；越界 NULL）2026.10.30
    int     HitNearestRow(CPoint a_pnt);                // 客户点按 y 吸附可见行（行空白段右键兜底，任务5）2026.10.31
    CString WndExeKey(HWND a_hWnd);                     // hwnd→exe 全路径小写（带会话缓存，失败空）2026.10.30
    int  SortedInsertIndex(HWND a_hWnd);                // 新窗双键（进程名→窗口名）排序插入位次（手动序未固化时用）2026.12.01
    void AutoSortByProcessName();                       // 右键自动排序：按进程名升序重排稳定序并落盘 2026.11.25
    void ShowJumpListDlg(HWND a_hRep, const CString& a_sExe, const std::vector<QT_JUMP_ITEM>& a_aJump, BOOL a_bOpenMode);  // 右键「最近打开的文件」列表窗（a_bOpenMode=双击打开；FALSE=定位）2026.11.26
    BOOL JumpCacheValid(const CString& a_sExe);          // Jump List 会话缓存有效性（键=exe，30s）2026.11.26
    void EnsureJumpCollected(HWND a_hRep, const CString& a_sExe);  // Jump List 采集（缓存未命中才执行）2026.11.26
    // v1.0.135 行悬停 tooltip（自绘 QTIconTip 同款窗，同 Rust v2.0.69）2026.11.13
    HWND    m_hwndTipRow;                               // 自绘 tooltip 窗句柄（NULL 未建）
    int     m_iTipRow;                                  // 当前 tooltip 行（-1 无）2026.11.13
    BOOL    m_bTipTracked;                              // TME_LEAVE 武装态 2026.11.13
    CPoint  m_pntTipAnchor;                             // tooltip 锚点（客户坐标）2026.11.13
    afx_msg void OnMouseLeave();                        // 伪 LEAVE 光标复核+行 tooltip 隐藏（v1.0.135）
    BOOL    WndInGroup(HWND a_hWnd, HWND a_hRep);       // hwnd 是否属于 hRep 所在折叠组（同 exe 键）2026.10.30
    void    ActivateWnd(HWND a_hWnd);                   // 激活/最小化共享路径（自 ActivateRow 抽取，实例菜单复用）2026.10.30
    BOOL    IsWndActivated(HWND a_hWnd) const;          // 已激活判定（属主链+前台飘走兜底，Explorer 语义）2026.10.30
    void    UpdateForeHighlight(HWND a_hFore);          // 前台校准（经组员映射：组内切前台高亮带指组行）2026.10.30
    BOOL    IsFlashRow(int a_iRow) const;               // 行是否闪烁任务行（代表 hwnd∈闪烁集）2026.11.24
    void    ApplySelection(int a_iRow);                 // 选中态收口（选中=当前任务行、其余清空；仅变化时发 LVM 防通知流量）2026.10.31
    void    ApplyCollapseState();                       // 显示层派生：按 m_mapCollapsed 从窗口粒度序合成/重建显示行 2026.10.30
    void    TrackInstanceMenu(int a_iRow);              // 组行悬停实例菜单（TPM_RETURNCMD→ActivateWnd）2026.10.30
    void    CollectRecentDocs(const CString& a_sExe, CStringArray& a_aPaths);  // Recent 历史文档扫描（30s 缓存+100ms 预算）2026.10.30
    HICON ExtractWndRowIcon(int a_iRow);                // 拖出行图标：行程序 16x16 图标（QtDragGhost 拖影窗显示）2026.11.09
    void    FinishDragOut();                            // FR-1 拖出收尾：图标区落地/静默中止（零副作用）2026.10.30
    void    KillHover();                                // 清悬停计时（悬停与拖拽互斥）2026.10.30
    CString PidImageName(DWORD a_dwPid);                // pid→进程映像名原始大小写（Toolhelp32 快照带缓存，失败空）2026.10.31
    void    EndSbDrag();                                // 滚动条拇指自绘拖动收尾（统一幂等：清标志+补挂起刷新）2026.10.31
    void    SbDragTrack(CPoint a_pnt);                  // 自绘拖动 y→目标行→相对滚动 2026.10.31
    BOOL    SbThumbRect(CRect& a_rcThumb) const;        // 竖滚动条拇指客户区矩形（自绘拖动命中/映射用）2026.10.31
    CQuickToolDlg* m_pOwner;
    CImageList m_ilWnd;                                 // 16x16 窗口小图标
    BOOL       m_bImgCreated;                           // 图像列表是否已建
    CMap<HWND,HWND,int,int> m_mapImg;                   // hwnd→图像索引缓存（防每次刷新重复取图标/爆列表）
    CMap<HWND,HWND,CString,LPCTSTR> m_mapExe;           // hwnd→映像名小写缓存（折叠分组键，随死窗清理；空键=未解析不生效，每拍重试）2026.10.31
    CPtrArray  m_aFlashHwnds;                           // 当前闪烁窗口 hwnd 集（行绘制比对用，dlg SyncFlashUI 喂入）2026.11.24
    CFont      m_ftList;                                // 11pt 列表字体（界面新代码缺省）
    HWND       m_hLastFore;                             // 上次同步时的前台窗口快照（无变化零流量 2026.10.28）
    int        m_iForeIdx;                              // 前台窗口行索引（选择带纯自绘，零 LVM 状态消息）2026.10.28
    CArray<HWND,HWND> m_aOrder;                         // 稳定序记忆（hwnd 首见位次；新窗双键插入/手动序固化后追加尾、关闭压缩）2026.10.28/12.01
    BOOL       m_bOrderDirty;                           // 顺序有变待落盘 2026.10.28
    BOOL       m_bManualOrder;                          // 用户拖拽调整过顺序=固化（新窗只追加尾，自动逻辑不再动序）[WndList]Manual 持久化 2026.12.01
    BOOL       m_bDragging;                             // 行内拖拽进行中 2026.10.28
    int        m_iDragItem;                             // 被拖行索引 2026.10.28
    int        m_iDropIndex;                            // 悬停落位行索引（-1 无效）2026.10.28
    BOOL       m_bDragMoved;                            // 本次拖拽是否实际移动过（判定单击 vs 拖拽）2026.10.28
    CPoint     m_pntDragStart;                          // 按下点（拖拽启动阈值判定）2026.10.28
    CArray<QT_WND_ROW,QT_WND_ROW&> m_aRow;              // 显示行描述（与列表行一一对应）2026.10.30
    CArray<HWND,HWND> m_aWndsPrev;                      // 上次窗口粒度快照（Refresh 比对基准，恒窗口粒度）2026.10.30
    CStringArray m_aTitlesPrev;                         // 快照对应标题（重建显示行取词）2026.10.30
    CMap<CString,LPCTSTR,BOOL,BOOL> m_mapCollapsed;     // exe 键→折叠态（会话级不落盘，Q5 缺省）2026.10.30
    int        m_iHoverRow;                             // 悬停中的组行索引（-1 无）2026.10.30
    BOOL       m_bInstMenuOpen;                         // 实例菜单模态打开中（定时器转为收起监视）2026.10.30
    BOOL       m_bThumbDrag;                            // 拇指拖动中（FR-4：挂起重建式刷新防回弹）2026.10.30
    BOOL       m_bSbDrag;                               // 拇指自绘拖动中（接管 WM_NCLBUTTONDOWN(HTVSCROLL)，2026.10.31）
    int        m_iSbGrabOff;                            // 自绘拖动按下点相对拇指中心的 y 偏移（2026.10.31）
    BOOL       m_bRefreshPending;                       // 拖动期挂起的刷新（松手补一次）2026.10.30
    DWORD      m_dwThumbTick;                           // 最近一次 SB_THUMBTRACK 时刻（5s 自清基准）2026.10.30
    BOOL       m_bDragOut;                              // FR-1 拖出列表进行中（粘性：置位后本次不回内）2026.10.30
    CString    m_sRecentKey;                            // Recent 缓存键（exe 全路径）2026.10.30
    DWORD      m_dwRecentTick;                          // Recent 缓存时刻（30s）2026.10.30
    CStringArray m_aRecentCache;                        // Recent 缓存结果 2026.10.30
    HWND       m_hJumpRep;                              // 「打开」子菜单懒填充采集上下文：代表窗口 2026.11.26
    CString    m_sJumpExe;                              // 同上：exe 全路径（空=本行不采集）2026.11.26
    HMENU      m_hJumpMenu;                             // v1.0.158「最近打开」子菜单 HMENU（懒填充判据，TrackPopupMenu 返回即清空）2026.11.28
    CString    m_sJumpKey;                              // Jump List 缓存键（exe 全路径）2026.11.26
    DWORD      m_dwJumpTick;                            // Jump List 缓存时刻（30s）2026.11.26
    std::vector<QT_JUMP_ITEM> m_aJumpCache;             // Jump List 缓存结果（读取器输出序=时间倒序）2026.11.26
    CMap<DWORD,DWORD,CString,LPCTSTR> m_mapPidName;     // pid→映像名快照缓存（分组键数据源，1s 失效）2026.10.31
    DWORD      m_dwPidNameTick;                         // 快照构建时刻（>1000ms 重建）2026.10.31
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);      // 记按下点+捕获（拖拽启动判定）2026.10.28
    afx_msg void OnNcLButtonDown(UINT nHitTest, CPoint point);  // 滚动条拇指按下接管自绘拖动（2026.10.31）
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);        // 拖拽跟踪/组行悬停起算 2026.10.28/10.30
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);        // 拖拽落定/单击路径 2026.10.28
    afx_msg void OnCaptureChanged(CWnd* pWnd);                  // 捕获被夺收尾 2026.10.28
    afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);  // FR-4 拇指拖动：置挂起标志+显式交回原生 wndproc 2026.10.30
    afx_msg void OnTimer(UINT_PTR nIDEvent);                    // 组行悬停到点弹实例菜单/菜单开期光标监视 2026.10.30
    afx_msg void OnNMRclick(NMHDR* pNMHDR, LRESULT* pResult);   // FR-2 右键菜单（关闭/运行/折叠+Recent 文档段）2026.10.30
    afx_msg void OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu);  // 「打开」子菜单懒填充（v1.0.152）2026.11.26
    afx_msg int OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message); // 点击不激活本窗（任务栏语义）
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);                // 暗主题底色
    afx_msg void OnNMCustomdraw(NMHDR* pNMHDR, LRESULT* pResult); // 暗主题文字色
    DECLARE_MESSAGE_MAP()
};

// 图标区横向分组 2026.10.26：一条分组条（名称+上下拖动改组高度）+ 一块组内图标列表
// 指针成员所有权（FR-6.10）2026.11.06：pList/pImgs/pDrop/hBar 归 CQuickToolDlg——
// CreateGroupCtrl 建/DestroyGroupCtrl 毁一一配对，~CQuickToolDlg 经 ClearIconGroups 兜底全清。
struct QT_ICON_GROUP {
    CString             sName;              // 分组名（分组条显示，超宽自动截断省略号）
    int                 iHeight;            // 保存的列表区高度（<=0=自动：末组铺满剩余/非末组用缺省高）
    int                 iEff;               // 本次布局算得的有效高度（LayoutIconPanel 更新）
    CMyIconListCtrl*    pList;              // 组内图标列表（每组建一个）
    CImageList*         pImgs;              // 组内 16x16 图像列表
    CMyIconDropTarget*  pDrop;              // 组内 OLE 拖放目标
    HWND                hBar;               // 分组条窗口（自绘，右键菜单/双击改名）
    CString             sDir;               // 组目录名（Icons\sDir\，分组归属唯一事实源）2026.10.31
    CStringArray        aLnks;              // 组内 .lnk 路径（有序）
    CUIntArray          aImgs;              // 组内项图像索引（与 aLnks 一一对应）
    QT_ICON_GROUP(){ iHeight=0; iEff=0; pList=NULL; pImgs=NULL; pDrop=NULL; hBar=NULL; }
};

// OLE拖放目标 - 拖动文件到文件夹时高亮显示
class CMyDropTarget : public COleDropTarget
{
public:
    CMyDropTarget();
    void SetOwner(CQuickToolDlg* pOwner);
protected:
    virtual DROPEFFECT OnDragEnter(CWnd* pWnd, COleDataObject* pDataObject, DWORD dwKeyState, CPoint point);
    virtual DROPEFFECT OnDragOver(CWnd* pWnd, COleDataObject* pDataObject, DWORD dwKeyState, CPoint point);
    virtual void OnDragLeave(CWnd* pWnd);
    virtual BOOL OnDrop(CWnd* pWnd, COleDataObject* pDataObject, DROPEFFECT dropEffect, CPoint point);
private:
    DROPEFFECT UpdateHighlight(CWnd* pWnd, CPoint point);
    void ClearHighlight();
    CQuickToolDlg* m_pOwner;
    HTREEITEM m_hHighlight;
};


// CQuickToolDlg 对话框
class CQuickToolDlg : public CDialogEx
{
friend CMyDropTarget;
friend CMyTreeCtrl;                                     // 树内部拖动读图标区矩形/回调加入高频区 2026.10.26
friend CMyIconListCtrl;                                 // 图标区访问内部成员 2026.10.20
friend CMyIconDropTarget;                               // 2026.10.20
friend CMyWndListCtrl;                                  // 窗口列表点击调用 ForceWindowForeground 2026.10.27
friend class CSysAreaWnd;                               // 系统区槽右键菜单读写 m_bCtxMenuOpen 收缩守卫 2026.10.31
friend class CCalFlyoutWnd;                             // 月历日格日程菜单/编辑窗弹出期读写 m_bCtxMenuOpen 收缩守卫 2026.12.02 v1.0.174
protected:                           
    void LoadConfig();
    void SaveConfig();
    HTREEITEM AddTreeNode(HTREEITEM a_hParentNode,CString a_sFileName,CString a_sName,int a_iIcon);
    void LoadFolder(CString a_sPath,HTREEITEM a_hParentNode);
    CString GetFirstPath();

    void AddFileToShort(CString a_sFilePath, CString a_sTargetDir = _T(""));  // 添加一个文件到快捷方式
    CString GetCurrFilePath();                              // 获得当前选择的文件的完整路径 2023.4.25
    CString GetShortcutTargetPath(CString a_sFilePath);     // 获得快捷方式所指向的路径，非快捷方式返回原路径
    void CopyTextToClipboard(const CString& a_sText);       // 复制文本到剪贴板
    void ClearIconList();                                   // 清空图标列表 2024.1.29
    void DealMouseMove();                                   // 处理鼠标移动 2024.1.30
    void RemoveSubtreePaths(HTREEITEM hNode);               // 递归移除子树路径
    void RefreshTree(HTREEITEM hNode = NULL, const CString& sSelectPath = _T("")); // 刷新树（支持节点级；手动全量刷新/改名仍用）
    void RefreshTreeOneLevel(HTREEITEM a_hNode, const CString& a_sSelectPath = _T("")); // 单目录一层同步刷新（拖放链路：子目录展开态与已加载内容全保持，v1.0.89）2026.11.01
    HTREEITEM InsertTreeNodeOneLevel(HTREEITEM a_hParent, const CString& a_sPath, HTREEITEM a_hAfter = NULL); // 单条目插树（差分补插共用，顶层带锚点段内保序，v1.0.89）2026.11.01

    // 图标区 2026.10.20（2026.10.26 起支持横向分组：分组条+组内列表，可增删改/拖高度/跨组拖放）
    void InitIconPanel();                                   // 初始化图标区控件与图像列表
    void LayoutIconPanel();                                 // 按保存的宽度摆放图标区/分隔条/树控件（含分组纵向堆叠）
    void LoadIconBar();                                     // 从 Icons 目录与分组配置加载全部图标分组
    int                 GetIconGroupCount();                // 分组数 2026.10.26
    QT_ICON_GROUP*      GetIconGroup(int a_iIdx);           // 取分组（越界返回 NULL）
    int                 GetIconGroupEffHeight(int a_iIdx);  // 分组当前有效高度（布局结果）
    QT_ICON_GROUP*      AppendIconGroup(const CString& a_sName,int a_iHeight,const CString& a_sDir=_T(""));   // 追加分组（建全套控件；a_sDir 空=由组名净化生成并去重）2026.10.31
    void RemoveIconGroup(int a_iIdx);                       // 删除分组（组内 .lnk 一并删除）
    void ClearIconGroups();                                 // 销毁全部分组控件与数据
    void CreateGroupCtrl(QT_ICON_GROUP* a_pGroup,int a_iIdx);   // 建：列表+图像列表+OLE目标+分组条
    void DestroyGroupCtrl(QT_ICON_GROUP* a_pGroup);         // 毁：上述全套
    void ResizeIconGroup(int a_iIdx,int a_iH);              // 拖分组条改组高度（增量向下方分组借/还）
    int  HitIconGroup(CPoint a_pntScreen,BOOL a_bFreeFallback=TRUE); // 屏幕点命中的分组索引（条/列表，面板空闲区兜底入末组），-1 无；a_bFreeFallback=FALSE 关兜底（空闲区判定用）
    BOOL ResolveIconDropTarget(CPoint a_pntScreen,int& a_riGroup,int& a_riIndex); // 屏幕点解析为图标拖放目标（组+组内序）
    BOOL HitIconGroupFreeArea(CWnd* a_pWnd,CPoint a_pntClient);         // 控件客户点是否在图标面板空闲区（末组 OLE 放行用）2026.10.29
    void SetAllGroupTooltips(BOOL a_bActive);               // 拖动期间整体停用/恢复全部分组+树的原生 tooltip（防夺捕获）2026.10.27
    void ShowGroupMenu(int a_iGroup,CPoint a_pntScreen);    // 分组管理右键菜单（添加/重命名/删除）
    void RenameIconGroup(int a_iIdx);                       // 弹输入框重命名分组
    void SaveIconGroups();                                  // 分组定义持久化 Config.ini [IconBar]
    static LRESULT CALLBACK GroupBarProc(HWND a_hWnd,UINT a_uMsg,WPARAM a_wParam,LPARAM a_lParam); // 分组条窗口过程
    LRESULT OnGroupBarNotify(WPARAM a_wParam, LPARAM a_lParam);   // 分组条通知（右键菜单/双击改名；参数 a_ 前缀 FR-6.13）2026.10.26
    void AddIconItem(int a_iGroup,const CString& a_sLnkPath);   // 组内追加一个图标项（无箭头图标）
    BOOL GetShortcutIconLocation(const CString& a_sLnkPath, CString& a_sIconPath, int& a_iIconIndex); // 解析 lnk 图标位置 2026.10.21
    static HICON ExtractOneIcon(const CString& a_sFile, int a_iIconIndex);  // 按索引提取无叠加小图标 2026.10.21
    void RemoveIconItem(int a_iGroup,int a_iIndex,BOOL a_bDeleteFile=TRUE); // 删除一个图标项（含删除 .lnk；a_bDeleteFile=FALSE 仅收列表，文件已另行移动）2026.10.27
    void AddIconFromDrop(CStringArray& a_aFiles,int a_iGroup,int a_iIndex=-1);  // 处理拖到分组的文件（转快捷方式）；a_iIndex=-1 追加、有效值按序插入（FR-1 窗口列表拖出用）2026.10.20/10.30
    CString GetGroupIconDir(int a_iGroup);                  // 组目录全路径（带尾 \，不存在则创建）2026.10.31
    BOOL SafeMoveFile(LPCTSTR a_lpszFrom,LPCTSTR a_lpszTo); // MoveFile 校验+重试 3 次（瞬时占用）2026.10.31
    BOOL QtDeleteToRecycleBin(LPCTSTR a_lpszPath);          // 删除文件/目录到回收站（可恢复，弃永久删）2026.10.31
    int MigrateFlatIcons(CStringArray& a_aDirs,CStringArray& a_aItems); // 旧平铺结构一次性迁入组目录（残留自动重试）2026.10.31
    static CString QtSanitizeDirName(const CString& a_sName); // 组名净化为合法目录名 2026.10.31
    void MoveIconItem(int a_iFromGroup,int a_iFrom,int a_iToGroup,int a_iTo);  // 图标项换位（组内/跨组）
    void SaveIconSort();                                    // 按当前分组顺序重命名 .lnk 持久化（含分组定义）
    void LaunchIcon(int a_iGroup,int a_iIndex);             // 运行图标项指向的程序
    BOOL LaunchExeAndWatch(const CString& a_sLaunch,const CString& a_sMatchExe);  // 启动并看护前台（自 LaunchIcon 抽取）：a_sLaunch=ShellExecute 启动对象（.lnk/exe），a_sMatchExe=pid 匹配用目标 exe（经 .lnk 启动时两者不同，防语义漂移）2026.10.30
    static BOOL ResolveWndExePath(HWND a_hWnd,CString& a_sExe);  // 窗口→进程 exe 全路径（GetWindowThreadProcessId→OpenProcess→QueryFullProcessImageName；失败 FALSE）2026.10.30
    static BOOL CloseWndSafe(HWND a_hWnd);                  // 安全关闭窗口：SendMessageTimeout(WM_CLOSE,SMTO_ABORTIFHUNG,2s)；失败（含 UIPI 拒绝）仅返 FALSE 2026.10.30
    BOOL IsToggleDesktopScf(LPCTSTR a_lpszPath);            // 目标是否"显示桌面".scf（内容 [Taskbar]Command=ToggleDesktop）2026.10.30
    void LaunchToggleDesktop();                             // 自实现显示桌面：首点最小化全部普通窗口、再点还原 2026.10.30
    static HWND FindMainWindowOfPid(DWORD a_dwPid);         // 取进程主可见顶层窗口 2026.10.21
    static void ForceWindowForeground(HWND a_hWnd, BOOL a_bKeepTopmost=FALSE); // 强制目标窗口到前台；a_bKeepTopmost=保持置顶带不回落（唤出主窗用）2026.10.21/10.23
    static UINT CALLBACK LaunchWatchThread(LPVOID a_pParam); // 后台轮询把目标主窗口置前 2026.10.21
    LRESULT OnIconBarLaunch(WPARAM wParam, LPARAM lParam);  // 图标单击启动（延迟消息处理，wParam=组|项）2026.10.20
    LRESULT OnFirstShowRefresh(WPARAM a_wParam, LPARAM a_lParam);   // 首次显示后异步刷新树（避免同步刷拖慢首帧；参数 a_ 前缀 FR-6.13）2026.10.28
    static UINT s_uMsgShellHook;                        // RegisterWindowMessage("SHELLHOOK")：任务栏同源窗口事件消息号 2026.10.30
    LRESULT OnShellHook(WPARAM a_wParam, LPARAM a_lParam);  // Shell 钩子消息：转发窗口列表行级刷新（图标/标题变化）2026.10.30
    CString GetIconDir();                                   // 图标快捷方式目录（exe 同目录 Icons）
    CString GetIconTip(int a_iGroup,int a_iIndex);          // 图标项 Tooltip 文本（原目标信息）
    void SaveIconWidth();                                   // 保存图标区宽度
    BOOL IsStickRight();                                    // 窗口是否吸附在屏幕右缘（决定图标区在左还是在右）
    int GetStickEdge();                                     // 贴边判定：-1=贴左缘 1=贴右缘 0=未贴（收缩/唤出方向用）2026.10.22
    void ShowIconMenu(int a_iGroup,int a_iIndex,CPoint a_pntClient);  // 图标区右键菜单（含分组管理项）
    void EnsureIconJumpCollected();                         // 图标区「最近打开」缓存采集（exe 键 30s）v1.0.159
    void IconJumpInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu); // 「最近打开」子菜单懒填充（图标列表控件 WM_INITMENUPOPUP 委托）v1.0.160
    afx_msg void OnIconJumpMore();                          // 图标区「更多 ...」全量选择窗 v1.0.159
    afx_msg void OnIconJumpItem(UINT a_nID);                // 图标区「最近打开」条目打开 v1.0.159
    void RebuildGroupItems(QT_ICON_GROUP* a_pGroup);        // 按数据数组重建分组列表项 2026.10.26
    static LRESULT CALLBACK IconSplitterProc(HWND a_hWnd, UINT a_uMsg, WPARAM a_wParam, LPARAM a_lParam); // 分隔条窗口过程
    static LRESULT CALLBACK TreeVSplitterProc(HWND a_hWnd,UINT a_uMsg,WPARAM a_wParam,LPARAM a_lParam); // 树↔窗口列表竖分隔条窗口过程 2026.10.27
    void InitWndList();                                     // 创建树下方窗口列表+竖向分隔条 2026.10.27
    void SaveWndListHeight();                               // 窗口列表高度持久化 [General]WndListHeight 2026.10.27
    void ToggleWndListCollapsed();                          // 分隔条箭头点击切换窗口列表折叠态+持久化（折叠=列表藏且刷新冻结）2026.11.22
    int                 m_iIconMouseItem;                   // 图标区右键所在项索引 2026.10.20
    int                 m_iIconMouseGroup;                  // 图标区右键所在分组索引 2026.10.26
    HMENU               m_hIconJumpMenu;                    // 图标区「最近打开」子菜单 HMENU（懒填充判据）v1.0.159
    CString             m_sIconJumpExe;                     // 图标区右键 lnk 解析出的目标 exe（空=本项无子菜单）v1.0.159
    CString             m_sIconJumpKey;                     // 图标区 Jump List 缓存键（exe 全路径）v1.0.159
    DWORD               m_dwIconJumpTick;                   // 图标区 Jump List 缓存时刻（30s）v1.0.159
    std::vector<QT_JUMP_ITEM> m_aIconJumpCache;             // 图标区 Jump List 缓存结果 v1.0.159
    BOOL                m_bIconRight;                       // 图标区当前是否在右侧（镜像布局）2026.10.20
    CPoint              m_pntSplitLast;                     // 分隔条拖动的上一次鼠标屏幕坐标 2026.10.20
    int                 m_iGroupDragIdx;                    // 正在拖动高度的分组索引（-1 无）2026.10.26
    CPoint              m_pntGroupDragStart;                // 分组条拖动起始屏幕坐标 2026.10.26
    int                 m_iGroupDragH0;                     // 分组条拖动起始有效高度 2026.10.26
    CMyWndListCtrl      m_wndList;          // 树下方任务栏式窗口列表 2026.10.27
    HWND                m_hVSplitter;       // 树↔窗口列表竖向分隔条 2026.10.27
    int                 m_iWndListHeight;   // 窗口列表高度（持久化 [General]WndListHeight）2026.10.27
    BOOL                m_bVSplitDrag;      // 竖向分隔条拖动中 2026.10.27
    BOOL                m_bWndListCollapsed;    // 窗口列表折叠态（持久化 [General]WndListCollapsed；折叠=列表与拖动条藏、刷新冻结，仅剩还原把手）2026.11.22
    CRect               m_rcVSplitArrow;        // 分隔条中央箭头命中区（分隔条客户坐标；展开画向下箭头/折叠画向上箭头）2026.11.22
    BOOL                m_bVSplitArrowHover;    // 分隔条箭头悬停中（悬停高亮重绘）2026.11.22
    BOOL                m_bVSplitTrackLeave;    // 分隔条 TME_LEAVE 已武装（防重复 TrackMouseEvent）2026.11.22
    CPoint              m_pntVSplitLast;    // 竖向分隔条拖动的上一次鼠标屏幕坐标 2026.10.27
    int                 m_iWndListTick;     // 窗口列表周期刷新计数（200ms×5≈1s）2026.10.27
    CSysAreaWnd         m_wndSysArea;       // 主窗底部系统区带（托盘镜像+时钟，FR-5）2026.10.30
    int                 m_iSysAreaH;        // 系统区高度（启动按主屏 DPI 算定一次：36 逻辑像素）2026.10.30

// 构造
public:
    CQuickToolDlg(CWnd* pParent = NULL);	// 标准构造函数
    virtual ~CQuickToolDlg();
    void HandleDropFiles(HDROP hDropInfo, CString sTargetDir);    // 处理拖放文件 2026.4.7
    HTREEITEM FindTreeItemByPath(CString sPath, HTREEITEM hParent = NULL);
    void MoveShortcutToFolder(CString sSourceFile, CString sTargetDir);  // 移动快捷方式到指定文件夹
    void AddTreeItemToIconBar(CString a_sFilePath,int a_iGroup);  // 树节点拖放到分组：加入高频图标区（复用拖入逻辑）2026.10.26
    BOOL HitTreeFolderDrop(CPoint a_pntScreen,HTREEITEM& a_rhFolder);     // 屏幕点命中树内文件夹节点（图标拖入树的目标探测）2026.10.27
    void SetTreeDropHighlight(HTREEITEM a_hFolder);         // 树拖放目标高亮（TVIS_SELECTED；换目标先清旧，NULL 全清）2026.10.27
    void CopyIconItemToTree(int a_iGroup,int a_iIndex,HTREEITEM a_hFolder); // 图标项复制到树文件夹（复制语义：原件不删；v1.0.167 落点名=目标可执行文件文件名）2026.10.27/11.30

// 对话框数据
#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_QUICKTOOL_DIALOG };
#endif

    protected:
    virtual void DoDataExchange(CDataExchange* pDX);	// DDX/DDV 支持
    LRESULT OnTrayNotification(WPARAM wParam,LPARAM lParam);

    
// 实现
protected:
    HICON m_hIcon;
    CAutoStick      m_asStick;               // 自动贴向屏幕边缘 2024.7.9
    CEdgeBarWnd     m_edgeBar;               // 贴边收缩边条（主窗口隐藏后的唤出把手）2026.10.21
    CArray<QT_FLASH_TASK,QT_FLASH_TASK&> m_aFlashTasks;  // 贴边闪烁任务集（HSHELL_FLASH 收录，激活/超时自清；最前=最新）2026.11.24


    CMyTreeCtrl         m_tvwFolder;
    CMyDropTarget        m_dropTarget;       // OLE拖放目标
    CMyIconDropTarget    m_dropIconPanel;    // 图标区面板级 OLE 目标（空闲区入末组，v1.0.70）2026.10.29
    CTypedPtrArray<CPtrArray, QT_ICON_GROUP*> m_aIconGroups;   // 图标区分组（CTypedPtrArray 替代 CPtrArray void*，类型安全，FR-6.12）2026.10.26/11.06
    CFont               m_ftGroupBar;       // 分组条 11pt 名称字体 2026.10.26
    CRect               m_rcIconPanel;      // 图标区整体矩形（客户区坐标，布局时更新）2026.10.26
    int                 m_iIconPanelFree;   // 图标区堆叠后底部空闲高度（末组/下方组到底后的增高来源）2026.10.26
    HWND                m_hSplitter;        // 可拖动分隔条 2026.10.20
    int                 m_iIconWidth;       // 图标区宽度（像素）2026.10.20
    BOOL                m_bSplitDrag;       // 分隔条拖动中 2026.10.20
    //CImageList          m_imgList;      // 图标列表
    CStringArray        m_aViewPath;    // 需要显示的目录 2022.3.12
    CImageList          m_ilTreeImages;             // 树控件的图标
    bool                m_bStop;
    CListString         m_aAllPath;     // 所有的路径
    CPoint              m_pntOldPoint;  // 鼠标的旧位置
    CTrayIcon           m_tiIcon;       // 托盘图标
    CFont               m_ftCaption;    // 标题栏自绘文字字体 2026.10.21
    int                 m_iCapMenuW;    // 标题栏"功能/帮助"文字钮宽(px)：文本实测宽+12；构造兜底52 2026.10.22
    CToolTipCtrl        m_tipCaption;   // 标题栏 tooltip 2026.10.21
    bool                m_bFirstShow;   // 第一次显示 2024.1.30
    HTREEITEM           m_hRightMouseItem;  // 鼠标右键选择的节点 2024.3.4
    HTREEITEM           m_hTreeDropHi;      // 图标拖动悬停的树文件夹节点（放下目标高亮）2026.10.27
    DWORD               m_dwFrontRetryTick; // 展开期置前组合拳上次执行时刻（600ms 限频防焦点争夺）2026.10.23
    int                 m_iCoverStreak;     // 展开期主窗带内顶回连续失败拍数（≥3 时组合拳限频 600→300ms 收紧）2026.11.04 v1.0.101
    int                 m_iCoverCalm;       // 遮挡压制快拍(timer 5)连续无遮挡拍数（≥10 回收快拍回常态 200ms 拍）v1.0.104
    BOOL                m_bCoverFast;       // 遮挡压制快拍已布防（arm/disarm 日志只记沿）v1.0.104
    BOOL                m_bPoolPrewarm;     // 搜索池空闲维护拍(timer 4)已过首拍（首拍=启动预建，随后转 30s 周期静默重建）v1.0.188
    BOOL                m_bAboutOpen;       // 关于窗模态打开中：门把手/边条唤出链全部挂起（防模态死锁）2026.10.29
    BOOL                m_bDesktopShown;    // 处于"显示桌面"态（再点图标按清单还原被压窗口）2026.10.30
    CArray<HWND,HWND>   m_aShownDesktopHwnds; // 显示桌面时被压下的窗口句柄清单 2026.10.30
    DWORD               m_dwEdgeWakeTick;   // 贴边唤出时刻（保持期不收缩/伪离开忽略/保持期解除遮挡的基准）2026.10.27
    int                 m_iEdgeShrinkDelay; // 唤出保持期=鼠标离开主窗后自动折叠延时 ms（持久化 [General]EdgeShrinkDelay；缺省 500，转设置页可配）2026.11.27
    DWORD               m_dwLastShrinkTick; // 最近一次贴边收缩时刻（防振荡闸：闸期内忽略再唤出）2026.10.28
    int                 m_iLastScreenWidth=0;  // 上拍主屏宽缓存（缩放比/分辨率变化检测；0=未初始化首拍不触发）2026.11.11
    int                 m_iLastScreenHeight=0; // 上拍主屏高缓存（同上）2026.11.11
    DWORD               m_dwLastRebuildTick;// 最近一次图标分组控件重建时刻（限频≥1s 防高频销毁重建）2026.10.28
    DWORD               m_dwTmeRearmTick;   // 上次 TME_LEAVE 重新武装时刻（≥200ms 限频，防伪回执风暴）2026.10.28
    BOOL                m_bCtxMenuOpen;     // 上下文菜单弹出中：贴边收缩判定挂起（菜单光标在窗外=离开保持区，收缩会把菜单属主一并隐藏）2026.10.31


    // 生成的消息映射函数
    virtual BOOL OnInitDialog();
    virtual BOOL PreTranslateMessage(MSG* pMsg);        // 任意鼠标按下收起折叠托盘/音量弹出窗（任务4）2026.10.31
    afx_msg void OnNcPaint();                       // NC 边框绘制（标题栏已并入客户区）
    afx_msg void OnNcCalcSize(BOOL bCalcValidRects, NCCALCSIZE_PARAMS* lpncsp); // 去系统标题栏 2026.10.21
    afx_msg LRESULT OnNcHitTest(CPoint point);      // 自绘标题栏拖动/按钮命中 2026.10.21
    afx_msg int OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message);  // 系统区带点击不激活主窗（FR-5.3 任务栏语义；子窗消息若经 DefWindowProc 上抛至此兜底）2026.10.30
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);  // 标题栏关闭钮点击
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);    // 关闭钮悬停
    afx_msg void OnSysCommand(UINT nID, LPARAM lParam);
    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);    // resize 防闪烁：擦除时即画标题栏渐变 2026.10.21
    afx_msg HCURSOR OnQueryDragIcon();
    // 自绘标题栏 2026.10.21
    CRect GetCaptionRect() const;
    CRect GetCaptionCloseRect() const;
    CRect GetCaptionMenuRect(int a_iIdx) const;     // 功能/帮助/退出 三个文字钮
    void DrawCaptionBar(CDC* pDC);
    void OnCaptionMenu(int a_iIdx);                 // 标题栏菜单项点击（弹菜单/退出）
    void ApplyLanguage(QT_LANG a_eLang);            // 切换界面语言并立即生效（重测按钮宽/tooltip/重绘）2026.10.22
    void ApplyTheme(QT_THEME a_eTheme);             // 切换界面主题并立即生效（整窗+边条换肤）2026.10.22
    void MeasureCapMenuWidth();                     // 量取当前语言菜单钮文本宽（初始化/语言切换）2026.10.22
    void UpdateCaptionTooltip();                    // 标题栏 tooltip 按当前语言换词 2026.10.22
    BOOL    m_bCapCloseHot;         // 关闭钮悬停
    int     m_iCapMenuHot;          // 标题栏菜单项悬停（-1 无）
    DECLARE_MESSAGE_MAP()
public:
    afx_msg void OnClose();
    afx_msg void OnShowWindow(BOOL bShow,UINT nStatus);
    afx_msg void OnMove(int x,int y);
    afx_msg void OnTimer(UINT_PTR nIDEvent);
    void UpdateEdgeShrink();            // 贴边收缩状态机（隐藏主窗口+边条把手）2026.10.21
    void ShrinkAtEdge();                // 贴边收缩统一收口：还原非置顶→隐藏→显边条→限频重建（记防振荡时刻）2026.10.28
    BOOL IsCursorInEdgeKeepZone();      // 光标实测是否在贴边保持区（200ms 轮询与 WM_MOUSELEAVE 共用判据）2026.10.28
    void ResetIconGroupsHidden();       // 收缩态重建图标分组控件（限频≥1s，防高频销毁重建）2026.10.28
    LRESULT OnEdgeBarNotify(WPARAM a_wParam, LPARAM a_lParam);  // 边条唤出通知（同步；参数 a_ 前缀 FR-6.13）2026.10.21
    LRESULT OnEdgeFlashActivate(WPARAM a_wParam, LPARAM a_lParam);  // 边条闪烁图标点击→激活对应窗口（WM_APP+312；不走唤出链）2026.11.24
    void AddFlashTask(HWND a_hWnd);                     // Shell 钩子 FLASH→收录闪烁任务（任务栏同规则过滤）2026.11.24
    void SyncFlashUI();                                 // 闪烁任务→边条图标条+窗口列表行高亮双面同步（每拍喂，内部零流量判同）2026.11.24
    LRESULT OnSelfPunchTest(WPARAM a_wParam, LPARAM a_lParam);  // 前台拳节流自测钩子（参数 a_ 前缀 FR-6.13）：外部 post WM_APP+310（wParam=次数，缺省 5）以「出拳→还原前台」连击 ForceWindowForeground，供 PUNCH/PUNCH-SKIP 日志取证；QTL_selftest.flag 无则零操作 2026.11.03
    LRESULT OnStartupPrivilegeCheck(WPARAM a_wParam, LPARAM a_lParam);  // 启动期低完整性检测→询问提权重启/告知无法写入（WM_APP+311；参数 a_ 前缀 FR-6.13）：自身 IL 低于 MEDIUM 才提示，拒绝/失败持久化 StartupElevateDeclined 2026.11.17
    LRESULT OnCatalogRebuilt(WPARAM a_wParam, LPARAM a_lParam);  // 搜索池后台重建完成收线换池（QT_WM_CATALOG_REBUILT；参数 a_ 前缀 FR-6.13）：菜单/拖放/快速窗口可见期不换池保持 pending 下拍重试 v1.0.193
    BOOL ExpandAtEdge(int a_iX,int a_iY,int a_iW,int a_iH); // 贴边唤出展开（FALSE=防振荡闸拦下未唤出）：原子显示+TOPMOST→可见补提→激活组合拳→遮挡校验重试（全屏让位）2026.10.23
    void EnsureMainTopmost(BOOL a_bAllow);  // 展开期主窗置顶维护（状态不符才动窗口）2026.10.23
    BOOL IsCoveredAbove();                 // 主窗上方是否有其它进程可见窗口遮挡（唤出校验/维护用，只信实测不信 API 返回值）2026.10.23
    void EdgeLog(LPCTSTR a_szFmt,...);  // 贴边行为取证日志（exe 旁存在 QTL_log.flag 才启用，缺省零开销）2026.10.28
    BOOL TrackMouseLeave();             // 注册主窗口 WM_MOUSELEAVE（≥200ms 限频防伪回执风暴，返回是否已武装）2026.10.21/10.28
    afx_msg void OnMouseLeave();        // 鼠标离窗→收缩 2026.10.21
    afx_msg void OnMenuAddPath();
    afx_msg void OnSize(UINT nType,int cx,int cy);
    afx_msg void OnMoving(UINT fwSide,LPRECT pRect);
    afx_msg void OnExit();
    //afx_msg void OnUpdateUIState(UINT /*nAction*/,UINT /*nUIElement*/);
    afx_msg void OnDestroy();
    afx_msg void OnRefresh();
    afx_msg void OnClickTvwFolder(NMHDR *pNMHDR,LRESULT *pResult);
    afx_msg void OnMenuPathManage();
    afx_msg void OnRclickTvwFolder(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnPopmenuDeleteFile();
    afx_msg void OnPopmenuAdd();
    afx_msg void OnPopmenuAddFolder();
    afx_msg void OnPopmenuCreateFolder();
    afx_msg void OnPopmenu32785();
    afx_msg void OnDropFiles(HDROP hDropInfo);
    afx_msg void OnPopmenuRename();
    afx_msg void OnPopmenuCopyPath();
    afx_msg void OnPopmenuCopyName();
    afx_msg void OnPopmenuOpenFolder();
    afx_msg void OnAbout();
    afx_msg void OnTvnSelchangedTvwFolder(NMHDR* pNMHDR,LRESULT* pResult);
    afx_msg void OnPopmenuOpenFolderWithShortcut();
    afx_msg void OnPopmenuIconDelete();                     // 图标区右键删除 2026.10.20
    afx_msg void OnPopmenuIconOpenFolder();                 // 图标区右键打开目标位置 2026.10.20
    afx_msg void OnPopmenuIconProperty();                   // 图标区右键修改属性（目标/路径/图标）2026.10.21
    afx_msg void OnPopmenuIconCopyPath();                   // 图标区右键复制路径（.lnk 指向的目标文件路径）2026.12.09
    afx_msg void OnPopmenuGrpAdd();                         // 图标区分组右键：添加分组 2026.10.26
    afx_msg void OnPopmenuGrpRename();                      // 图标区分组右键：重命名分组 2026.10.26
    afx_msg void OnPopmenuGrpDelete();                      // 图标区分组右键：删除分组 2026.10.26
    afx_msg void OnMenuLangEnglish();   // 选择语言：English（切换界面语言+持久化）2026.10.22
    afx_msg void OnMenuLangChinese();   // 选择语言：简体中文（切换界面语言+持久化）
    afx_msg void OnMenuThemeLight();    // 选择主题：亮主题（切换界面主题+持久化）
    afx_msg void OnMenuThemeDark();     // 选择主题：暗主题（切换界面主题+持久化）
    afx_msg void OnMenuSettings();      // 功能菜单：设置页（开机自动启动）2026.11.03
    afx_msg void OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu); // v1.0.164 树右键「最近打开」懒填充（弹出 owner=主对话框，委托图标区填充链）
    //afx_msg void OnEnterMenuLoop(BOOL bIsTrackPopupMenu);
    //afx_msg void OnExitMenuLoop(BOOL bIsTrackPopupMenu);
};
