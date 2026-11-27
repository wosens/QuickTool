#pragma once

// ==================== 贴边收缩边条窗口 2026.10.21 ====================
// 贴边收缩时主窗口整体隐藏，另建一个独立小窗口贴在屏幕边缘做唤出把手，
// 主窗口不再变形/半透明残留，零干扰；鼠标进入边条热区唤出主窗口。
// v1.0.144 2026.11.24：后台窗口闪任务栏（如微信新消息）时边条加宽一格显示其
// 图标并闪烁，点击图标直接切换到该窗口——主窗弹出（边条隐藏）即整条撤下。

#define QT_EDGEBAR_W       6      // 边条把手本体宽（更纤细 2026.10.21；v1.0.144 闪烁条另加 QT_FLASH_CELL_W）2026.11.24
#define QT_FLASH_MAX       6      // 闪烁任务槽位上限（纵向排列，溢出丢最旧）2026.11.24
#define QT_FLASH_CELL_W    24     // 闪烁图标槽宽（16px 图标+边距）2026.11.24
#define QT_FLASH_CELL_H    24     // 闪烁图标槽高（纵向排列间距）2026.11.24
#define QT_FLASH_BLINK_MS  500    // 闪烁节奏（亮/灭交替）2026.11.24
#define QT_FLASH_TIMER_ID  1      // 边条内闪烁计时器 id（边条无其它计时器）2026.11.24

// 贴边闪烁任务 2026.11.24：hIcon 归目标窗口所有（同 GetWndSmallIcon 约定）不 DestroyIcon
struct QT_FLASH_TASK {
    HWND  hWnd=NULL;            // 闪烁窗口
    HICON hIcon=NULL;           // 其小图标（目标窗口所有）
    DWORD dwTick=0;             // 最近一次 HSHELL_FLASH 时刻（30s 无续期自清）
};

class CEdgeBarWnd : public CWnd
{
public:
    CEdgeBarWnd();
    virtual ~CEdgeBarWnd();

    BOOL CreateEdgeBar(CWnd* a_pOwner, int a_iScreenHeight, int a_iBarHeight); // 创建边条（位置与主窗口对齐，默认贴右缘，主窗口贴左缘时贴左）2026.10.22
    void ShowBar();                                             // 显示边条（主窗口将隐藏），并按主窗口当前位置重新对齐/选边
    void HideBar();                                             // 隐藏边条
    BOOL IsBarVisible() const { return GetSafeHwnd() && IsWindowVisible(); }
    BOOL IsLeftSide() const { return m_bLeft; }                 // 边条当前贴在哪一侧（TRUE=左缘）2026.10.22
    static BOOL IsForegroundFullScreen(HWND a_hExclude);        // 前台是否有独占全屏程序（窗口盖满主屏）2026.10.22
    void EnsureTopmost(BOOL a_bAllow);                          // 永久置顶维护：TOPMOST 丢失即补回；DX 独占全屏时让位 2026.10.22；v1.0.101 补带内顶回（被其它 TOPMOST 窗口压住即重申带内最前）
    BOOL IsCoveredByForeign();                                  // 边条上方是否有其它进程可见窗口遮挡（z 序实测，同主窗 IsCoveredAbove 语义、阈值适配 6px 窄条）2026.11.04
    // 鼠标是否落在边条唤出热区（6px 把手本体向外扩 4 像素；v1.0.144 闪烁条不计入——悬停图标不唤出）
    BOOL HitBar(CPoint a_pntScreen) const;
    void SetFlashTasks(const QT_FLASH_TASK* a_pTasks, int a_iCount);  // 喂闪烁任务清单（主对话框每拍同步；宽度自适应+闪烁计时管理）2026.11.24
    int  HitFlashTask(CPoint a_pntClient) const;                // 客户点→闪烁任务槽位（-1 未命中）2026.11.24

protected:
    afx_msg void OnPaint();
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);      // 闪烁图标点击→主窗 WM_APP+312 激活对应窗口 2026.11.24
    afx_msg void OnTimer(UINT_PTR nIDEvent);                    // 闪烁节奏（QT_FLASH_BLINK_MS 亮灭交替）2026.11.24
    afx_msg LRESULT OnNcHitTest(CPoint point);
    DECLARE_MESSAGE_MAP()

protected:
    int m_iScreenHeight=0;  // 屏幕高度（边条垂直居中）；NSDMI 双保险（构造亦初始化，FR-4.1）2026.11.06
    BOOL m_bLeft=FALSE;     // 边条贴左缘还是右缘（随主窗口贴边侧）2026.10.22；NSDMI 同上
    int m_iCoverStreak=0;   // 带内顶回连续失败拍数（日志取证；边条不出组合拳，仅计数）2026.11.04 v1.0.101；NSDMI 同上
    QT_FLASH_TASK m_aFlash[QT_FLASH_MAX];   // 闪烁任务槽位（主对话框 SyncFlashUI 喂入）2026.11.24
    int m_iFlashCount=0;    // 当前闪烁任务数（0=条宽 6px 常态）2026.11.24
    BOOL m_bBlinkOn=FALSE;  // 闪烁亮相位（TRUE=画图标）2026.11.24
    BOOL m_bBlinkTimer=FALSE;  // 闪烁计时器在跑标记 2026.11.24

    int BarWidth() const { return QT_EDGEBAR_W+(m_iFlashCount>0?QT_FLASH_CELL_W:0); }  // 条宽=6px 把手+有闪烁任务时的图标槽 2026.11.24

public:
    // 收缩时把边条与主窗口对齐：贴主窗口同侧边缘、高度=主窗口高、top=主窗口 top
    void AlignToWindow(CWnd* a_pOwner);
};
