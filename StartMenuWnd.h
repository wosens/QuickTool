#pragma once

// ==================== 开始菜单弹出窗（v1.0.93）2026.11.02 ====================
// CStartMenuWnd：三段式（顶部搜索框/中部程序瓦片网格/底部常用区）可激活弹窗。
// 与既有三个 NOACTIVATE Flyout 的关键差异（R1，本工程首例可激活弹窗）全部收敛在
// 自身内部：焦点获取/归还、失活收起规则矩阵（design §4.2）、确认框模态闸。
// 生命周期仿 CCalFlyoutWnd（按值成员，开=Create/收=CloseMenu→DestroyWindow）。
// 样式：WS_POPUP|WS_THICKFRAME|WS_CLIPCHILDREN + WS_EX_TOOLWINDOW + 自注册类
// CS_DROPSHADOW；owner=主对话框（owned 恒在属主上，EnsureMainTopmost 压顶回不盖）。
// v1.0.101 borderless（范式=主对话框）：WM_NCCALCSIZE 吞边框（客户区=窗口矩形），DWM
// 右/下半透明玻璃边彻底消失——v1.0.98「恢复 WS_CAPTION 标题栏」方案经
// DWMWA_EXTENDED_FRAME_BOUNDS 实测无效（GWR/EFB 差 8px，玻璃边仍在）；客户区顶部 30
// 逻辑px 自绘标题条（标题「快速窗口」双语 + × 悬停红，收起不销毁单例），拖动/拉伸经
// OnNcHitTest 手工路由（四边/角 6px 热区）。
// 持久化：QuickPos.ini [StartMenu]（Left/Top/Width/Height，CIniFile 保节回写）。
// 生命周期单例复用（v1.0.94 2026.11.03）：开=EnsureCreated+Open（仅首次建窗，之后只重新
// 定位/复位/Show），收=CloseMenu→SW_HIDE（tooltip/焦点归还/SaveRect 仍单点收口）；窗口
// 真正销毁只在进程收尾由属主析构链 DestroyMenuWindow——消除高频开关的窗口反复销毁重建
// 与每次重新抢前台（高频重建是第三方前台激活握手的干扰源）

class CSysAreaWnd;
class CStartMenuWnd;

// 搜索框子类：拦 ↑/↓/Esc/Enter 转发属主（键盘状态机入口）；空文本灰色占位文案
// WM_PAINT 后叠加自绘（不依赖 comctl6 的 EM_SETCUEBANNER——工程 rc/vcxproj 无
// Common-Controls v6 manifest 保证，设计预防成立）
class CSearchEdit : public CEdit
{
public:
    CSearchEdit();
    virtual ~CSearchEdit();
    void SetMenuWnd(CWnd* a_pWnd) { m_pMenuWnd=a_pWnd; }    // 键盘转发目标（CStartMenuWnd）
protected:
    afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);   // ↑↓Enter/Esc 拦截转发，其余默认
    afx_msg void OnPaint();          // 空文本灰色占位叠加（Default 先画编辑内容）
    afx_msg BOOL OnChange();        // EN_CHANGE 反射（EX）：重画占位+返回 FALSE 放行父窗（验证阶段修复）
    afx_msg void OnSetFocus(CWnd* pOldWnd);   // 聚焦整幅重绘（占位残迹兜底）2026.11.04
    afx_msg void OnKillFocus(CWnd* pNewWnd);  // 失焦整幅重绘（占位/文本切换残迹兜底）2026.11.04
    DECLARE_MESSAGE_MAP()
private:
    CWnd* m_pMenuWnd;
};

// 键盘导航区（FR-B8 + C-12 决议；转移表见 design §4.3）
enum QT_SM_ZONE {
    QT_SM_Z_SEARCH = 0,   // 搜索框持焦（焦点=编辑框）
    QT_SM_Z_LIST    = 1,  // 程序区持焦（焦点=菜单窗体，窗体 OnKeyDown）
    QT_SM_Z_COMMON  = 2   // 常用区持焦（同上）
};

#define QT_SMMENU_CLASS       _T("QTStartMenuWnd")   // 自注册窗口类（CS_DROPSHADOW）
#define QT_SMMENU_IDC_SEARCH  1001                   // 搜索框子控件 ID
#define QT_SMMENU_TIP_TIMER   1                      // Tooltip 稳定计时（窗内局部号段）
#define QT_SMMENU_TIP_DELAY   400                    // Tooltip 延时（ms）

class CStartMenuWnd : public CWnd
{
public:
    CStartMenuWnd();
    virtual ~CStartMenuWnd();

    BOOL EnsureCreated(CSysAreaWnd* a_pOwner, CRect a_rcSlot);   // 单例创建（仅首次；rcSlot=开始槽屏幕矩形，缺省定位锚）2026.11.03
    void Open(CRect a_rcSlot);              // 复用弹出：重新定位→复位状态→记前台→显示抢焦点→刷新数据 2026.11.03
    BOOL IsOpen() const { return GetSafeHwnd()!=NULL && ::IsWindowVisible(GetSafeHwnd()); }   // 开=窗体可见（单例收起后隐藏句柄仍在）2026.11.03
    void RefreshData();                     // 池重建后现场刷新：当前搜索词重过滤+整窗重绘（OnCatalogRebuilt 首填分支调，v1.0.200）
    void CloseMenu();                       // 统一收起：tooltip/焦点归还→SaveRect→SW_HIDE（幂等；窗体保留复用）2026.11.03
    void DestroyMenuWindow();               // 进程收尾单点销毁（属主析构链调用，OnDestroy 落盘/清理在对象存活期走派生类消息映射）2026.11.03
    // ---- 键盘状态机（CSearchEdit 转发与窗体 OnKeyDown 共用）----
    void NavigateVert(int a_iDir);          // ±1：三区循环（含空列表同向跳过，v1 M-2 修正）
    void NavigateHorz(int a_iDir);          // ±1：行内 ←/→（边界停住不回绕，C-12）
    void ActivateSelected();                // Enter：搜索框=程序区首项（空列表无操作）
    void OnEditKeyDown(UINT a_nChar);       // 搜索框键盘入口（↑↓Enter/Esc）
protected:
    afx_msg void OnPaint();                 // 三段整幅双缓冲自绘
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);    // 瓦片/PIN/滚动条命中→激活/拖动（C-10 成功收起）
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);      // 滚动条滑块拖动收尾（ReleaseCapture）v1.0.104
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);      // 悬停高亮（变才重绘）+tooltip 计时
    afx_msg void OnMouseLeave();            // 离窗清悬停+tooltip
    afx_msg void OnContextMenu(CWnd* pWnd, CPoint point);   // 瓦片右键：删除/清空最近历史（清空先二次确认）2026.11.04
    afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);   // 逐行滚动（C-11，不画滚动条）
    afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);    // LIST/COMMON 持焦键盘
    afx_msg void OnChar(UINT nChar, UINT nRepCnt, UINT nFlags);       // 可打印字符→回搜索框续输
    afx_msg void OnActivate(UINT nState, CWnd* pWndOther, BOOL bMinimized);   // 失活收起规则矩阵（§4.2 R1 核心）
    afx_msg void OnKillFocus(CWnd* pNewWnd);                       // 兜底：焦点去向非菜单树非主窗→关
    afx_msg void OnSysCommand(UINT nID, LPARAM lParam);            // 系统命令兜底：SC_CLOSE→收起不销毁单例（自绘 × 走 OnLButtonDown）
    afx_msg void OnNcCalcSize(BOOL bHandleCalc, NCCALCSIZE_PARAMS* lpncsp);   // borderless：吞 NC 边框（客户区=窗口矩形，消 DWM 玻璃边）2026.11.04
    afx_msg LRESULT OnNcHitTest(CPoint point);                     // borderless 手工路由：边/角 6px=HT* 缩放；标题条=HTCAPTION；×=HTCLIENT
    afx_msg void OnGetMinMaxInfo(MINMAXINFO* lpMMI);               // 最小尺寸钳制（WS_THICKFRAME 拉伸）
    afx_msg void OnSize(UINT nType, int cx, int cy);               // 重算三段矩形+整幅失效
    afx_msg void OnMove(int x, int y);                             // 位置改动置脏（持久化）
    afx_msg void OnTimer(UINT_PTR nIDEvent);                       // Tooltip 稳定计时
    afx_msg void OnDestroy();                                      // SaveRect（脏检查单点收口）+FreeIcons+清理
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);   // 搜索框底色随主题
    afx_msg void OnEditChange();                                   // EN_CHANGE→Refilter（FR-B3 实时）
    DECLARE_MESSAGE_MAP()
private:
    CStartMenuWnd(const CStartMenuWnd&);            // 禁拷贝（含窗口资源）
    CStartMenuWnd& operator=(const CStartMenuWnd&);

    // ---- 布局/换算 ----
    int  LPx(int a_px) const { return MulDiv(a_px,m_iDpi,96); }    // 逻辑像素（@100% 基准）→当前 DPI
    int  Pt(int a_pt) const { return MulDiv(a_pt,m_iDpi,72); }     // 点制→像素（图标 24pt=32px@100%，AC-2 口径）
    void RecalcLayout();                     // 三段矩形+列数+编辑框摆位+滚动钳制
    CRect ListTileRect(int a_iIdx) const;    // 视图下标→瓦片矩形
    CRect CommonTileRect(int a_iPin) const;  // 常用区序号(0..3)→瓦片矩形
    int  HitListTile(CPoint a_pnt) const;    // 客户点→视图下标（-1=无）
    int  HitCommonTile(CPoint a_pnt) const;  // 客户点→常用区序号（-1=无）
    int  VisibleRows() const;                // 程序区可视行数
    void EnsureVisible(int a_iIdx);          // 选中项滚入视野（键盘跟随）
    int  ListScrollMax() const;              // 滚动行数上限（总行数-可视行数，<0 记 0）v1.0.104
    CRect ScrollBarRect() const;             // 滚动条轨道矩形（程序区右缘；空矩形=不显示）v1.0.104
    CRect ScrollThumbRect() const;           // 滚动条滑块矩形（轨道空则空矩形）v1.0.104
    int  RowFromThumbPos(int a_iYThumbTop) const;   // 滑块顶客户 y→滚动行号（拖动映射）v1.0.104
    void ScrollToRow(int a_iRow);            // 钳制设滚动首行+程序区局部重绘 v1.0.104
    CRect GetSmCaptionRect() const;          // 标题条矩形（客户区顶部 30 逻辑px，v1.0.101 borderless）
    CRect GetSmCloseRect() const;            // 标题条 × 钮矩形（客户坐标）
    // ---- 视图/交互 ----
    void Refilter(const CString& a_sText);   // 空=恢复缺省（Recent 倒序）；非空=Query 过滤重排+切列表布局
    void RefreshView();                      // 删除/清空历史后刷新当前视图（空搜索=DefaultView，非空=Refilter）2026.11.04
    void EnterZone(QT_SM_ZONE a_eZone);      // 区切换（含焦点转移）
    void ActivateIndex(int a_iViewIdx);      // 视图下标激活（模态闸+成功收起 C-10）
    void ActivatePin(int a_iPin);            // 常用区激活
    // ---- Tooltip ----
    void ShowTip(int a_iIdx, BOOL a_bPin);   // 稳定到点直显（名称\r\n说明\r\n路径）
    void HideTip();
    // ---- 持久化 ----
    CRect CalcDefaultRect(CRect a_rcSlot) const;   // 底贴区带顶/左对齐槽左+工作区夹取
    BOOL  LoadRect(CRect& a_rc);                   // QuickPos.ini [StartMenu]（异常值弃用）
    void  SaveRect();                              // 脏检查写回（CIniFile 保节）
    // ---- 绘制 ----
    void DrawTile(CDC* a_pDC, const CRect& a_rc, HICON a_hIcon, LPCTSTR a_lpszName,
                  BOOL a_bHover, BOOL a_bSel);     // 单枚瓦片（图标+名称+两态底）
    void DrawListRow(CDC* a_pDC, const CRect& a_rc, HICON a_hIcon, LPCTSTR a_lpszName,
                     BOOL a_bHover, BOOL a_bSel);  // 搜索列表行（图标+名称左排+整行两态底）2026.11.04
    void DrawPinGlyph(CDC* a_pDC, int a_iPin, const CRect& a_rc, COLORREF a_cr);   // 常用区字形自绘
    void DrawCaptionBar(CDC* a_pDC);         // 标题条自绘（底/分隔线/标题/×两态，v1.0.101 borderless）

    CSysAreaWnd* m_pOwner;                    // 属主（系统区带）
    HWND    m_hMainWnd;                       // 主窗句柄（失活矩阵判据）
    HWND    m_hFgPrev;                        // 弹出前前台窗（关闭归还，§4.2⑦）
    int     m_iDpi;                           // 主屏 LOGPIXELSY（Create 时取一次）
    CFont   m_ftUi;                           // 11pt 界面字体（NFR-2）
    CBrush  m_brEditBk;                       // 搜索框底色刷（OnCtlColor）
    CSearchEdit m_editSearch;                 // 搜索框子类
    CToolTipCtrl m_tip;                       // tracking tooltip（TTM_TRACK* 程序化直显）
    TOOLINFO m_tiTip;                         // tool 登记（固定缓冲防悬空指针，先例 CMyIconListCtrl）
    TCHAR   m_szTipText[512];                 // tooltip 固定文本缓冲
    BOOL    m_bTipShown;
    int     m_iTipPendIdx;                    // 待显条目（视图下标或 PIN 序号）
    BOOL    m_bTipPendPin;
    // ---- 状态 ----
    QT_SM_ZONE m_eZone;                       // 键盘导航当前区
    int     m_iSel;                           // 程序区选中（m_aView 下标）
    int     m_iSelCommon;                     // 常用区选中（0..3）
    int     m_iScrollRow;                     // 滚动首行
    int     m_iCols;                          // 程序区列数（随宽度；搜索列表模式=1）
    BOOL    m_bSearchLayout;                  // 搜索期列表布局（TRUE=程序区单列整行列表显示程序名）2026.11.04
    CArray<int,int> m_aView;                  // 当前显示的池下标集（缺省=Recent；搜索=Query 结果）
    int     m_iHoverList;                     // 悬停瓦片（视图下标；-1=无）
    int     m_iHoverCommon;                   // 悬停 PIN（-1=无）
    BOOL    m_bCloseHover;                    // 标题条 × 悬停态（红底白叉，v1.0.101 borderless）
    BOOL    m_bRectDirty;                     // 位置/尺寸已改动未落盘
    BOOL    m_bModalGuard;                    // 确认/错误框模态期（失活规则不当作外部点击收窗）
    BOOL    m_bScrollDrag;                    // 滚动条滑块拖动中（SetCapture 跟手）v1.0.104
    int     m_iScrollDragOff;                 // 拖动抓取点相对滑块顶的偏移（客户 px）v1.0.104
    CRect   m_rcSlot;                         // 开始槽屏幕矩形（缺省定位锚）
    CRect   m_rcCaption, m_rcTopBand, m_rcList, m_rcCommon;   // 标题条+三段客户矩形（v1.0.101 加标题条）
};
