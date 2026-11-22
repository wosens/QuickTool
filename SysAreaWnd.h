#pragma once

// ==================== 主窗底部系统区带（FR-5）2026.10.30 ====================
// 主窗底部整宽子窗口：左段=系统托盘镜像（跨进程枚举 Shell_TrayWnd→…→ToolbarWindow32，
// 仅 x64 构建），中段=溢出展开钮（向下箭头，转发真实 chevron 按钮）+系统三联
// （电源/无线网/扬声器，2026.10.31 任务4），右段=时钟（两行：上短日期+下时间，2026.10.31
// 任务3；v1.0.90 左键弹月历浮窗/右键直达日期时间设置页）。仿 CEdgeBarWnd 模式（STATIC 类+
// MFC 子类化自绘）；不持久化任何配置（零新增键）；宿主异常时镜像段静默降级留空，时钟照常。

#include "StartMenuWnd.h"     // CStartMenuWnd 开始菜单弹出窗（按值成员；仅前向声明 CSysAreaWnd，无环）；上移至顶部包含区（原夹在命中码宏区后，FR-8.5）2026.11.02/11.06

class CQuickToolDlg;
class CSysAreaWnd;                               // 前向声明（CCalFlyoutWnd 挂属主引用，公共区不依赖 x64）2026.11.01

// 一枚托盘镜像图标（跨进程枚举所得）
// POD 成员 NSDMI 零初始化（构造点另有 ZeroMemory 亦兼容——NSDMI 只是双保险，不改
// 变既有路径行为，FR-8.2）2026.11.06
struct QT_TRAY_ITEM {
    HWND  hOwner=nullptr;       // 回调宿主窗（dwData 解析；NULL=回调缺失走坐标兜底）
    UINT  uID=0;           // 回调 uID
    UINT  uMsg=0;          // 回调注册消息（Shell_NotifyIcon 契约）
    HICON hIconSrc=nullptr;    // 宿主图标句柄值（仅比对用，绝不 DestroyIcon）
    HICON hIconOwn=nullptr;    // CopyIcon 自有拷贝（销毁时 DestroyIcon；可为 NULL）
    RECT  rcBtn={};        // ToolbarWindow32 内按钮矩形（坐标转发兜底用）
};

// 右段特殊槽命中码（HitSpecial 返回值）；五宏改 enum 消除宏污染（使用点标识符不变，
// 可获 switch 完整性检查，FR-8.3）2026.11.06
enum QT_HIT_CODE {
    QT_HIT_NONE     = 0,   // 无
    QT_HIT_CHEVRON  = 1,   // 溢出展开钮（向下箭头）
    QT_HIT_POWER    = 2,   // 电源
    QT_HIT_NETWORK  = 3,   // 无线网
    QT_HIT_VOLUME   = 4,   // 扬声器
    QT_HIT_START    = 5,   // 开始按钮（v1.0.93；位于带最左，命中在 OnLButtonDown 首判不经 HitSpecial）
};

#ifdef _WIN64
// 重复的 CSysAreaWnd 前向声明已删（文件头已有一处，FR-8.4）2026.11.06
struct IAudioEndpointVolume;   // COM 接口前向声明（定义在 mmdeviceapi.h，仅 SysAreaWnd.cpp 引用）

// 一枚可用无线网络（wlanapi 枚举归并后）
struct QT_WLAN_NET {
    CString sSsid;        // SSID（UTF-8 字节按 UTF-8 解读；空=隐藏网络不列出）
    int     iQuality;     // 信号质量 0..100
    BOOL    bSecure;      // 启用安全（锁形标记）
    BOOL    bHasProfile;  // 已有连接档案（点击直连）
    BOOL    bConnected;   // 当前已连接
};

// 无线网槽热点列表弹出窗（2026.10.31 任务4）：wlanapi.dll 动态绑定枚举周边热点
//（SSID+四档信号条+安全锁+已连接标记，同名 SSID 归并取最强，>10 行截断），
// 点击行=连接（有档案直连；无档案弹密钥输入→建最小 WPA2PSK 档案→连）。
// 交互骨架仿 CVolFlyoutWnd：WS_POPUP|WS_EX_NOACTIVATE 弹出不抢焦点，外部按下由
// 100ms 轮询收起、属主收缩由 CloseSysPopups 收窗；按值嵌入 CSysAreaWnd，绝不 delete this
class CWlanFlyoutWnd : public CWnd
{
public:
    CWlanFlyoutWnd();
    virtual ~CWlanFlyoutWnd();
    BOOL Create(CSysAreaWnd* a_pOwner, CPoint a_pntAnchor);   // 锚点=无线网槽中心（屏幕坐标），窗体置于其上方
protected:
    afx_msg void OnPaint();                     // 行列自绘：信号条+SSID+已连接标记+锁形（已连接行选择态/悬停行高亮 v1.0.91）
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg int  OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message);  // MA_NOACTIVATE：不抢焦点
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);    // 行点击→连接（经宿主，见 CSysAreaWnd::ConnectWlanNetwork）
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);      // 行悬停高亮（变才重绘；v1.0.91）
    afx_msg void OnMouseLeave();                              // 离窗清悬停（TME_LEAVE 武装，同月历）
    afx_msg void OnTimer(UINT_PTR nIDEvent);    // 100ms 自关闭轮询：外部按钮按下（本窗外）即收
    afx_msg void OnDestroy();                   // 停时器+释放 wlanapi
    DECLARE_MESSAGE_MAP()
private:
    BOOL  EnumNetworks();                       // 枚举可用网络填充 m_aNets（绑定-枚举-释放一次完成；服务不可用→空表+m_bSvcOff）
    void  DrawSignalBars(CDC* a_pDC, CRect a_rc, int a_iQuality, COLORREF a_crLit, COLORREF a_crDim);   // 信号条（5 根柱点亮的根数；柱色由调用侧传入：常态蓝灰/选择态白系）
    void  DrawLockGlyph(CDC* a_pDC, CRect a_rc, COLORREF a_crGlyph);    // 锁形（方体+弧梁，颜色由调用侧传入）
    CSysAreaWnd*          m_pOwner=nullptr;    // NSDMI 双保险（构造亦初始化，FR-8.2）2026.11.06
    CPoint                m_pntAnchor;         // 无线网槽中心（屏幕坐标）：OnTimer 槽内保持区
    CArray<QT_WLAN_NET,QT_WLAN_NET&> m_aNets;  // 热点集合（显示序：已连接优先、信号降序）
    CFont  m_ftFly;                             // 11pt 文本字体
    BOOL   m_bSvcOff;                           // WLAN 服务/接口不可用（空态文案区分）
    int    m_iHoverRow=-1;                      // 悬停行号（-1=无；v1.0.91）；NSDMI 双保险（FR-8.2）2026.11.06
};
#endif // _WIN64

#ifdef _WIN64
// 扬声器槽音量弹出窗（任务2 2026.10.31）：自绘竖向滑块实时调主音量（IAudioEndpointVolume）
// + 百分比读数 + 静音钮。WS_POPUP|WS_EX_NOACTIVATE 弹出（不抢焦点，与主窗 MA_NOACTIVATE
// 语义一致）；外部按下由轮询收起、属主收缩由 CloseSysPopups 收窗；按值嵌入 CSysAreaWnd，
// 自身绝不 delete this。滑块自绘（方向确定：上=增大），不用 CSliderCtrl（竖向滑块的
// 值向存在系统版本差异，自绘免歧义且可随主题着色）
class CVolFlyoutWnd : public CWnd
{
public:
    CVolFlyoutWnd();
    virtual ~CVolFlyoutWnd();
    BOOL Create(CSysAreaWnd* a_pOwner, CPoint a_pntAnchor);   // 锚点=扬声器槽中心（屏幕坐标），窗体置于其上方
protected:
    afx_msg void OnPaint();                     // 主题底+百分比+滑道/滑块+静音字形（覆写式整幅成画）
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg int  OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message);  // MA_NOACTIVATE：不抢焦点
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);    // 静音钮切换 / 滑道按下即拖动
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);      // 拖动调值
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);      // 拖动结束
    afx_msg void OnCaptureChanged(CWnd* pWnd);                // 捕获被夺收尾
    afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);  // 滚轮 ±4
    afx_msg void OnTimer(UINT_PTR nIDEvent);    // 100ms 自关闭轮询：外部按钮按下（本窗外）即收
    afx_msg void OnDestroy();                   // 停时器+释放 COM
    DECLARE_MESSAGE_MAP()
private:
    BOOL  SetupAudio();                         // CoInitialize（配对计数）→枚举缺省端点→IAudioEndpointVolume
    void  ReadVolume();                         // 端点→m_iVol/m_bMuted（开窗时一次）
    void  ApplyVolumeFromY(int a_iY);           // 客户 y→音量（上=100）→端点+重绘
    void  SetVolume(int a_iVol);                // 定值→端点+重绘（滚轮用）
    void  ToggleMute();
    CRect TrackRect() const;                    // 滑道热区（含滑块活动带）
    CRect MuteRect() const;                     // 静音钮区
    void  DrawSpeakerGlyph(CDC* a_pDC, BOOL a_bMuted);  // 自绘喇叭+声波/红叉（无图标资源依赖）
    CSysAreaWnd*          m_pOwner=nullptr;    // NSDMI 双保险（FR-8.2）2026.11.06
    CPoint                m_pntAnchor;         // 扬声器槽中心（屏幕坐标）：OnTimer 外部按压判定的槽内保持区（2026.10.31）
    IAudioEndpointVolume* m_pAev;               // 主音量端点（开窗期持有，OnDestroy/析构释放）
    CFont  m_ftFly;                             // 11pt 读数字体
    BOOL   m_bComInit;                          // 本窗 CoInitialize 成功（S_FALSE 亦计——析构配对）
    BOOL   m_bDrag;                             // 滑块拖动中
    BOOL   m_bMuted;
    int    m_iVol;                              // 0..100
};
#endif // _WIN64

// 时钟区月历弹出窗（v1.0.90 2026.11.01）：左键时钟弹当月月历，仿 Win10/11 托盘日历审美
// 整幅双缓冲自绘——头部‹ 2026年11月 ›（翻月热区悬停高亮）、星期列头（日..六，双语）、
// 6×7 日格（当月正常色/邻月补位暗灰/今日=强调色圆角块+反白/悬停浅色圆角高亮）、底栏
// 「今天」钮跳回当月。亮/暗主题配色内联三目（同文件口径）。交互骨架仿 CVolFlyoutWnd：
// WS_POPUP|WS_EX_NOACTIVATE 弹出不抢焦点，外部按下 100ms 轮询收起（保持区=时钟槽，
// toggle 语义同扬声器槽先例）、属主收缩由 CloseSysPopups 收窗；按值嵌入 CSysAreaWnd，
// 绝不 delete this。置于公共区：月历无跨位深依赖，Win32 构建同样可用
class CCalFlyoutWnd : public CWnd
{
public:
    CCalFlyoutWnd();
    virtual ~CCalFlyoutWnd();
    BOOL Create(CSysAreaWnd* a_pOwner, CRect a_rcSlot);   // a_rcSlot=时钟槽屏幕矩形：右缘对齐槽右-8、底贴槽顶；OnTimer 保持区
protected:
    afx_msg void OnPaint();                     // 月历整幅双缓冲自绘（头部/列头/日格/底栏）
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg int  OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message);  // MA_NOACTIVATE：不抢焦点
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);    // ‹›翻月（进位年）/「今天」复位；日格点击无操作（系统日历同语义）
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);      // 悬停高亮（翻月钮/今天钮/当月日格），变才重绘
    afx_msg void OnMouseLeave();                // 离窗清悬停（无焦点窗收不到失活，显式 TrackMouseEvent）
    afx_msg void OnTimer(UINT_PTR nIDEvent);    // 100ms 自关闭轮询：外部按钮按下（本窗与时钟槽外）即收
    afx_msg void OnDestroy();                   // 停时器
    DECLARE_MESSAGE_MAP()
private:
    void  ShiftMonth(int a_iDelta);             // ‹› 翻月（月进位年，1601..9999 夹取）
    void  DrawNavGlyph(CDC* a_pDC, CRect a_rc, BOOL a_bPrev, BOOL a_bHover);   // ‹/› 翻月钮（悬停浅底圆角+折线箭头）
    CRect NavRect(BOOL a_bPrev) const;          // ‹/› 翻月热区
    CRect TodayRect() const;                    // 「今天」钮热区
    CSysAreaWnd* m_pOwner;
    CRect  m_rcSlot;                            // 时钟槽屏幕矩形：OnTimer 弹/收 toggle 保持区（2026.11.01）
    int    m_iDispYear;                         // 显示月历年
    int    m_iDispMonth;                        // 显示月历月 1..12
    int    m_iHoverDay;                         // 悬停日格序 0..41（-1=无）
    int    m_iHoverBtn;                         // 悬停钮 0=无 1=‹ 2=› 3=今天
    CFont  m_ftFly;                             // 11pt 文本字体
};

class CSysAreaWnd : public CWnd
{
    friend class CWlanFlyoutWnd;   // 行点击回调私有入口 ConnectWlanNetwork（任务4）
public:
    CSysAreaWnd();
    virtual ~CSysAreaWnd();

    BOOL Create(CQuickToolDlg* a_pOwner);   // 创建系统区（WS_CHILD|WS_VISIBLE|SS_NOTIFY，位置由 LayoutIconPanel 摆放）
    void OnHostTick();                      // 200ms 主帧喂入：每 5 拍（1s）时钟比对+托盘 Sweep（仅主窗展开可见时被调）
    void OnThemeChanged();                  // 主题切换：毁着色拷贝留键（下拍 Sweep 按新主题重拷）2026.10.31
    void CloseSysPopups();                  // 收起系统区全部弹出物：月历浮窗+开始菜单+折叠托盘溢出窗+音量弹出窗（收缩钩子/任意点击收口共用；月历 v1.0.90；开始菜单 v1.0.93）
    BOOL IsPopupKeepClick(HWND a_hMsgWnd, UINT a_uMsg, LPARAM a_lParam);   // 本次按下是否豁免收起：月历浮窗树/时钟槽左键（v1.0.90 toggle 语义）、溢出箭头槽（BM_CLICK 自带弹/收切换，先收会吞掉弹开）/音量窗本体（自有关闭逻辑）/扬声器槽左键（toggle 自带收语义，先收变重开）——任务4；开始菜单窗树/开始槽左键同款豁免 v1.0.93
    // ---- 开始按钮槽（v1.0.93 2026.11.02，公共区：x86/x64 都有，C-7）----
    CRect StartSlotRect() const;            // 布局同源：槽矩形（x=QT_SYSAREA_ICON_X0、宽=MulDiv(40,m_iDpiSys,72) 点制、全高；绘制/命中/容量三处共用）
    void  ShowStartMenu();                  // toggle：已开则收（CloseMenu 走落盘/焦点归还收口），否则 EnsureCreated+Open（v1.0.94 单例复用）2026.11.03
    BOOL  IsStartMenuOpen() const { return m_wndStartMenu.IsOpen(); }   // 主窗贴边收缩闸查询（m_bCtxMenuOpen 同位短路用）
    HWND  StartMenuSafeHwnd() const { return m_wndStartMenu.GetSafeHwnd(); }  // v1.0.109 IME 让位闸第二受害窗：主窗重申带顶会把 owned 弹出窗一并拖到输入法窗之上，z 链判定须对弹出窗矩形单独跑（QuickToolDlg.cpp QtImeHoldAbove）
    static BOOL IsTrayOverflowOpen();      // 折叠托盘溢出窗（NotifyIconOverflowWindow）在场探测：FindWindow+可见性直查、无实例状态——主窗贴边收缩守卫豁免用（移向该窗必出保持区，先收缩会经 CloseSysPopups 把它连带收走）2026.11.03
protected:
    afx_msg void OnPaint();                 // 左段图标带（16px、枚举序、超带宽截断）+溢出钮+系统三联+右段两行时钟右对齐
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);    // 底色随主题
    afx_msg int  OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message);  // MA_NOACTIVATE：点击不激活 QuickTool（消息若未达本子窗，由 CQuickToolDlg::OnMouseActivate 光标判据兜底）
    afx_msg LRESULT OnNcHitTest(CPoint point);   // 底 6px→HTTRANSPARENT：放行主窗底边 HTBOTTOM 缩放（FR-5.7）；其余显式 HTCLIENT 收鼠标（STATIC 无 SS_NOTIFY 默认整窗穿透，与 SS_NOTIFY 双保险）
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);    // 首判开始槽（toggle 弹/收菜单 v1.0.93）；时钟区左键弹/收月历（v1.0.90）；镜像/系统三联单击转发（DOWN+UP 两连发）；溢出钮 BM_CLICK
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnLButtonDblClk(UINT nFlags, CPoint point);  // 镜像/系统三联双击转发
    afx_msg void OnRButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnRButtonUp(UINT nFlags, CPoint point);      // 时钟区右键弹日期时间设置菜单（v1.0.90）；镜像/系统三联右键转发（系统托盘右键语义在 UP）
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);      // 开始槽 Hover 三态（变才重绘+TME_LEAVE，FR-A4/AC-3）v1.0.93
    afx_msg void OnMouseLeave();                              // 离窗清开始槽悬停/按下态 v1.0.93
    DECLARE_MESSAGE_MAP()
private:
    void EnsureFont();                      // 11pt 时钟字体（惰性建一次）
    // ---- 开始按钮槽（v1.0.93，公共区）----
    BOOL PtInStartSlot(CPoint a_pnt) const; // 客户点是否落在开始槽（布局同源 StartSlotRect）
    void DrawStartGlyph(CDC* a_pDC, CRect a_rc, BOOL a_bHover, BOOL a_bPressed);   // 品牌蓝四格徽标三态自绘（C-9）
    int  MirrorBandX0() const;              // 镜像带左界（x64：开始槽右缘+8；绘制/容量/命中三处同源，评审 M-1 收口）
    BOOL m_bStartHover;                     // 开始槽悬停态
    BOOL m_bStartPressed;                   // 开始槽按下态
    int  m_iDpiSys;                         // 主屏 LOGPIXELSY（Create 时缓存一次，与主窗 m_iSysAreaH 同口径）
    CStartMenuWnd m_wndStartMenu;           // 开始菜单弹出窗（按值成员单例复用：开=EnsureCreated+Open/收=CloseMenu→SW_HIDE；析构链 DestroyMenuWindow 单点销毁）2026.11.03
    // ---- 时钟区交互（v1.0.90 2026.11.01，公共区：x86 同样有月历）----
    BOOL HitClock(CPoint a_pnt);            // 客户点是否落在时钟区（x>=rc.right-m_iRsvW，与时钟绘制右对齐区同源）
    void ShowCalFlyout();                   // 时钟区左键：月历浮窗弹/收（已开则收，toggle）
    void TrackClockMenu(CPoint a_pntScreen);// 时钟区右键：调整日期和时间/更改时区（ms-settings 直达设置页）
    CCalFlyoutWnd m_wndCalFlyout;           // 月历浮窗（按值成员，开=Create/收=DestroyWindow）
#ifdef _WIN64
    BOOL SweepTray();                       // 全量枚举系统托盘（成功=宿主链完好）；变更比对后重绘
    void ClearTrayItems();                  // 释放全部自有图标拷贝（镜像带+系统三联）
    void CalcLayout(int& a_riCap,int& a_riChevX,int& a_riPowX,int& a_riNetX,int& a_riVolX) const;  // 布局同源：镜像容量+右段各槽 x（-1=槽缺席）
    int  SysSlotCount() const;              // 右段实际槽位数（溢出钮+在场系统图标）
    int  TrayCapacity() const;              // 镜像带可绘制容量（绘制/命中/枚举三处同源界线）
    int  HitTrayItem(CPoint a_pnt);         // 客户点→镜像图标命中序（序=绘制序；未绘制段不命中）
    int  HitSpecial(CPoint a_pnt);          // 客户点→右段特殊槽命中码（QT_HIT_*）
    void ForwardTrayClick(int a_iItem,UINT a_uMouseMsg,BOOL a_bClickSeq);  // 镜像带点击转发：回调三元组主路径/坐标兜底
    void ForwardItemClick(const QT_TRAY_ITEM& a_itm,UINT a_uMouseMsg,BOOL a_bClickSeq);  // 单条目转发（镜像带/系统三联共用）
#else
    // Win32 构建：跨位深 TB_GETBUTTON 封送不可行，镜像段编译期禁用（时钟照常，R3）
    BOOL SweepTray() { return FALSE; }
    void ClearTrayItems() {}
    int  HitTrayItem(CPoint) { return -1; }
    void ForwardTrayClick(int,UINT,BOOL) {}
#endif
    CQuickToolDlg* m_pOwner;
    CFont   m_ftClock;                      // 11pt 时钟字体
    CString m_sClockLast;                   // 时钟缓存合串（变才 Invalidate，NFR-1；绘制不直接用它）
    CString m_sClockDate;                   // 时钟第一行：短日期 2026.10.31
    CString m_sClockTime;                   // 时钟第二行：时间无秒 2026.10.31
    int     m_iTick;                        // 200ms 计数（5 拍=1s）
    int     m_iRsvW;                        // 右段时钟预留宽（两行取宽者实测宽+边距，≥90 兜底；DT_CALCRECT 动态量取）
#ifdef _WIN64
    CArray<QT_TRAY_ITEM,QT_TRAY_ITEM&> m_aTray;   // 镜像集合（枚举序=绘制序；系统三联已剔除）
    QT_TRAY_ITEM m_itmPower;               // 电源槽（hIconSrc==NULL=本机无电池图标/未找到→不显示）
    QT_TRAY_ITEM m_itmNet;                 // 无线网槽（同上判定缺席）
    QT_TRAY_ITEM m_itmVol;                 // 扬声器槽（同上判定缺席）
    HWND    m_hTrayToolbar;                 // 最近一次 Sweep 的 ToolbarWindow32（坐标兜底转发；断链置空）
    HWND    m_hChevron;                     // 真实溢出展开钮（TrayNotifyWnd 的 Button 子窗；BM_CLICK 转发；断链置空=箭头槽隐藏）
    // ---- 任务1/2/4 2026.10.31：无线网/扬声器槽自有交互 + 折叠托盘收起 ----
    void ShowVolumeFlyout();                // 扬声器槽单击：音量滑块弹出窗（已开则收，任务2）
    void ShowWlanFlyout();                  // 无线网槽单击：热点列表弹出窗（已开则收，2026.10.31 任务4 改造）
    void ConnectWlanNetwork(const CString& a_sSsid, BOOL a_bSecure, BOOL a_bHasProfile);  // 热点连接（无档案→密钥输入→建最小档案→连；弹出窗已收后执行）
    void TrackNetSlotMenu(CPoint a_pntScreen);  // 无线网槽右键：打开网络设置（任务1）
    void TrackVolSlotMenu(CPoint a_pntScreen);  // 扬声器槽右键：声音设置/音量合成器（任务2）
    void CloseOverflowIfVisible();          // 折叠托盘溢出窗在场则经真实 chevron 收起（任务4）
    CVolFlyoutWnd m_wndVolFlyout;           // 音量滑块弹出窗（按值成员，开=Create/收=DestroyWindow）
    CWlanFlyoutWnd m_wndWlanFlyout;         // 热点列表弹出窗（按值成员，同上）2026.10.31
#endif
};
