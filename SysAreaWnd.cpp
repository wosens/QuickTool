#include "stdafx.h"
#include "SysAreaWnd.h"
#include "QuickToolDlg.h"
#include "QtLunar.h"        // 农历/节气/历史事件静态表与 QtCalDayTipText（日格 Tooltip 数据源，v1.0.172）
#include "ScheduleMgr.h"     // 日程数据层 g_theSched（月历日格右键菜单/编辑窗，v1.0.174）
#include "ScheduleDlg.h"     // 日程编辑窗 CQtScheduleDlg（v1.0.174）
#include "SchedMgrDlg.h"     // 日程管理窗 CQtSchedMgrDlg/删除三选一窗（v1.0.178）

// ==================== 主窗底部系统区带（FR-5）2026.10.30 ====================
// 左段：系统托盘镜像（跨进程只读 explorer 的 ToolbarWindow32，x64 专属）；
// 右段：溢出展开钮（向下箭头）+系统三联（电源/无线网/扬声器，任务4 2026.10.31）+两行时钟
//（任务3；v1.0.90 左键弹月历浮窗/右键直达日期时间设置页）。

#define QT_SYSAREA_ICON_W      18    // 镜像图标位间距（16px 图标+2px 间隔）
#define QT_SYSAREA_ICON_X0     6     // 镜像段起始 x
#define QT_SYSAREA_ICON_RSV    90    // 右段时钟最小预留宽（两行实测宽者+16，动态量取；镜像带超带宽截断省略，Q9）
#define QT_SYSAREA_EDGE_PX     6     // 底部缩放放行带（HTTRANSPARENT→主窗底边 HTBOTTOM，FR-5.7）
#define QT_SYSAREA_SWEEP_MS    300   // 单次 Sweep 跨进程封送时间预算（防 explorer 挂起时逐消息 500ms 超时累积拖死 UI 线程）
#define QT_TRAY_ELEVATE_BEATS  5    // 托盘消息 UIPI 连拒 Sweep 次数阈值（OnHostTick 每 5 拍一次 Sweep ≈1s，5 次 ≈5s）2026.11.09
static int s_iTrayDeniedBeats = 0;   // 托盘消息 UIPI 连拒拍计数（枚举通即归零）2026.11.09
#ifndef NIN_SELECT
#define NIN_SELECT (WM_USER+0)   // NOTIFYICON_VERSION_4 选择事件（shellapi.h 已定义则空操作）v1.0.184
#endif
#define QT_VOLFLY_W            56    // 音量弹出窗宽（px，任务2）
#define QT_VOLFLY_H           168    // 音量弹出窗高（px，任务2）
#define QT_VOLFLY_POLL_MS     100    // 音量弹出窗自关闭轮询周期（外部按下即收，任务2）
#define QT_VOLFLY_TIMER        1     // 音量弹出窗轮询定时器 id（窗内局部号段）
#define QT_WLANFLY_W          280    // 热点列表弹出窗宽（px，任务4）
#define QT_WLANFLY_ROW_H       28    // 热点行高（信号条+SSID 一行）
#define QT_WLANFLY_MAX_ROWS    10    // 热点最多显示行数（余者截断提示行）
#define QT_WLANFLY_PAD          6    // 列表上下留白（px）
#define QT_WLANFLY_POLL_MS    100    // 热点列表自关闭轮询周期（与音量窗同口径，任务4）
#define QT_WLANFLY_TIMER        2    // 轮询定时器 id（窗内局部号段，避开音量窗的 1）
#define QT_CALFLY_W            340   // 月历浮窗宽（左右 12px 留白+7×44 日格；v1.0.182 32→44 双行化）
#define QT_CALFLY_H            496   // 月历浮窗高（头部 36+星期列头 24+6×44 日格+底栏 36）
#define QT_CALFLY_CELL          44   // 单枚日格边长 px（v1.0.182 双行化 32→44；宽=12*2+7×44=332<340 留右衬）
#define QT_CALFLY_POLL_MS      100   // 月历自关闭轮询周期（与音量/热点窗同口径）
#define QT_CALFLY_TIMER          3   // 轮询定时器 id（窗内局部号段，避开音量 1/热点 2）
#define QT_CALFLY_TIP_DELAY_MS 400   // 日格 Tooltip 悬停显示延迟（v1.0.172）
#define QT_CALFLY_TIP_TIMER      4   // 日格 Tooltip 延迟定时器 id（窗内局部号段，避开 1/2/3）
#define QT_CALFLY_TIP_MAX_W     320   // 日格 Tooltip 最大文本宽（px，超出按词换行）
#define QT_SYSAREA_TIP_TIMER     11   // 开始槽 Tooltip 悬停延迟定时器 id（v1.0.193；本窗自身无其它定时器，与子窗 1/2/3/4 按 HWND 分域不冲突）
#define QT_SYSAREA_TRAYTIP_TIMER 12   // 托盘图标 Tooltip 悬停延迟定时器 id（v1.0.199；同上号段顺延，与开始槽互斥——光标同一时刻只在一处）
#define QT_SYSAREA_OVFYIELD_TIMER 13   // 折叠托盘面板现身即让位快轮询定时器 id（v1.0.203；同上号段顺延）
#define QT_SYSAREA_OVFYIELD_POLL_MS 15 // 轮询周期：面板一可见即沉主窗到其下，不等 200ms 维护拍（点击到面板现身期间可能跨拍）
#define QT_SYSAREA_OVFYIELD_MAX_MS 800 // chevron 转发后面板迟迟不现身（断链/UIPI 拒/本次点击为收起）即停轮询
#define QT_SYSAREA_TIP_DELAY_MS 400   // 开始槽/托盘图标 Tooltip 悬停稳定延迟（与月历日格 400ms 同口径）
#define QT_SYSAREA_HOVER_PX    20    // 槽图标悬停底边长（px：16px 图标外扩 2px 居中，位间距 18 内不压邻位图标）v1.0.197
#define QT_TRAY_ROW_GAP          2   // 两行镜像带行距（px：上行 16px 图标底→下行图标顶）v1.0.198
#define QT_TRAY_BOTTOM_BAND      6   // 底部放行带高（px：OnNcHitTest 底 6px=HTTRANSPARENT 放行主窗 HTBOTTOM 缩放；两行块须容在其上）v1.0.198

#ifdef _WIN64
#include <mmdeviceapi.h>      // IMMDeviceEnumerator 枚举缺省音频端点（任务2；COM 已由 AfxOleInit）
#include <endpointvolume.h>   // IAudioEndpointVolume 主音量控制（任务2；8.1 SDK 中独立于 mmdeviceapi）
#include <wlanapi.h>          // WLAN 可用网络枚举/档案/连接（任务4；仅类型——函数经 wlanapi.dll 动态绑定，免静态链接依赖）
#include "resource.h"         // IDD_DLG_INPUT_BOX（DlgInputBox.h 的 CInputBox 基类构造所需）
#include "DlgInputBox.h"      // CInputBox 密钥输入（任务4：连接无档案加密热点）
#endif

// 系统区底色（随主题，同树/图标区控件底色：亮=系统白，暗=深灰蓝）。色值须与
// QuickToolDlg.cpp 的 g_aQtColors 暗主题 crCtrlBk 同步调整（该表为所在编译单元
// static 无法跨单元引用，以字面值+注释锚定）；OnEraseBkgnd/OnPaint 两处同源取色
static COLORREF QtSysAreaBkColor(){
    return (g_eQtTheme==QT_THEME_DARK)?RGB(43,46,58):RGB(255,255,255);
}

// 模板字形色（随主题）：Win10 系统托盘三联（电源/网络/音量）为纯白模板图标（深色
// 任务栏上设计），亮主题区带上需重着色为深灰才可见（暗主题区带保持浅色）。与
// OnPaint 溢出箭头同色系 2026.10.31
static COLORREF QtSysAreaGlyphColor(){
    return (g_eQtTheme==QT_THEME_DARK)?RGB(200,205,218):RGB(70,74,86);
}

// 槽位悬停底色（随主题，v1.0.197）：托盘镜像/溢出钮/系统三联/时钟悬停高亮共用。色值与
// DrawStartGlyph 开始槽 Hover 底同值（开始槽三态为既有代码不并线）——两处同步调整
static COLORREF QtSysAreaHoverColor(){
    return (g_eQtTheme==QT_THEME_DARK)?RGB(58,63,80):RGB(229,236,245);
}

BEGIN_MESSAGE_MAP(CSysAreaWnd, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEACTIVATE()
    ON_WM_NCHITTEST()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_LBUTTONDBLCLK()
    ON_WM_RBUTTONDOWN()
    ON_WM_RBUTTONUP()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_TIMER()
END_MESSAGE_MAP()

CSysAreaWnd::CSysAreaWnd(){
    m_pOwner=NULL;
    m_iTick=0;
    m_iRsvW=QT_SYSAREA_ICON_RSV;
    m_bStartHover=FALSE;                 // 开始槽三态（v1.0.93）
    m_bStartPressed=FALSE;
    m_bStartTipShown=FALSE;              // 开始槽 Tooltip（v1.0.193）
    m_bTrayTipShown=FALSE;               // 托盘图标 Tooltip（v1.0.199）
    m_iHover=QT_HIT_NONE;                // 槽位悬停目标码（v1.0.197）
    m_dwOverflowYieldTick=0;            // 溢出钮转发时刻（v1.0.203，公共区：OnTimer 在公共区引用）
    ZeroMemory(&m_tiStart,sizeof(m_tiStart));
    ZeroMemory(m_szStartTip,sizeof(m_szStartTip));
    ZeroMemory(&m_tiTray,sizeof(m_tiTray));    // 托盘图标 Tooltip（v1.0.199）
    ZeroMemory(m_szTrayTip,sizeof(m_szTrayTip));
    m_iDpiSys=96;                        // Create 时按主屏实际值刷新
#ifdef _WIN64
    m_hTrayToolbar=NULL;
    m_hChevron=NULL;
    ZeroMemory(&m_itmPower,sizeof(m_itmPower));
    ZeroMemory(&m_itmNet,sizeof(m_itmNet));
    ZeroMemory(&m_itmVol,sizeof(m_itmVol));
#endif
}

CSysAreaWnd::~CSysAreaWnd(){
    m_wndStartMenu.DestroyMenuWindow();   // 开始菜单单例收尾（v1.0.94）：对象存活期显式销毁，OnDestroy 落盘/清理可走派生类消息映射
#ifdef _WIN64
    ClearTrayItems();      // 自有 CopyIcon 拷贝全路径释放（镜像带+系统三联，NFR-3）
#endif
}

// 创建系统区（STATIC 类+MFC 子类化，消息映射生效；子窗随主窗显隐）。
// 必须 SS_NOTIFY：静态控件默认 wndproc 对无 SS_NOTIFY 窗口的 WM_NCHITTEST 一律返回
// HTTRANSPARENT（整窗点击穿透到主窗），五个鼠标处理器永不触发（迭代 0 评审 critical）
BOOL CSysAreaWnd::Create(CQuickToolDlg* a_pOwner){
    m_pOwner=a_pOwner;
    BOOL bOk=CreateEx(0,_T("STATIC"),_T("QTSysArea"),WS_CHILD|WS_VISIBLE|SS_NOTIFY,
        CRect(0,0,10,10),a_pOwner,0);      // CQuickToolDlg* 即 CWnd*（public 继承）
    if(bOk){
        CClientDC dc(this);               // 主屏 DPI 缓存一次（与主窗 m_iSysAreaH 同口径；开始槽/徽标点制尺寸用）
        m_iDpiSys=dc.GetDeviceCaps(LOGPIXELSY);
        // 开始槽 tracking tooltip（v1.0.193，仿 CStartMenuWnd 先例：tracking 直显+固定缓冲
        // 防悬空指针；TTF_TRANSPARENT 使 tooltip 本身不吃鼠标，悬停态不中断）
        if(m_tipStart.Create(this,TTS_ALWAYSTIP|TTS_NOPREFIX)){
            ZeroMemory(&m_tiStart,sizeof(m_tiStart));
            m_tiStart.cbSize=sizeof(m_tiStart);
            m_tiStart.uFlags=TTF_ABSOLUTE|TTF_TRACK|TTF_TRANSPARENT;
            m_tiStart.hwnd=m_hWnd;
            m_tiStart.uId=1;
            m_tiStart.lpszText=m_szStartTip;
            m_tipStart.SendMessage(TTM_ADDTOOL,0,(LPARAM)&m_tiStart);
            m_tipStart.SetMaxTipWidth(200);
            m_tipStart.Activate(TRUE);
        }
        // 托盘图标 tracking tooltip（v1.0.199，同开始槽先例；独立 tooltip 窗防两处文本互踩；
        // MaxTipWidth 300 容多行提示原文（如网络「SSID⏎Internet 访问」）按 \n 换行）
        if(m_tipTray.Create(this,TTS_ALWAYSTIP|TTS_NOPREFIX)){
            ZeroMemory(&m_tiTray,sizeof(m_tiTray));
            m_tiTray.cbSize=sizeof(m_tiTray);
            m_tiTray.uFlags=TTF_ABSOLUTE|TTF_TRACK|TTF_TRANSPARENT;
            m_tiTray.hwnd=m_hWnd;
            m_tiTray.uId=2;
            m_tiTray.lpszText=m_szTrayTip;
            m_tipTray.SendMessage(TTM_ADDTOOL,0,(LPARAM)&m_tiTray);
            m_tipTray.SetMaxTipWidth(300);
            m_tipTray.Activate(TRUE);
        }
    }
    return bOk;
}

// 点击不激活 QuickTool（任务栏语义，FR-5.3）
int CSysAreaWnd::OnMouseActivate(CWnd*,UINT,UINT){
    return MA_NOACTIVATE;
}

// 底 6px 放行：命中穿透本子窗落回主窗 OnNcHitTest（其底边 6px 返回 HTBOTTOM），
// 系统区不挡主窗下缘缩放热区（FR-5.7）；其余区域显式 HTCLIENT——不委托基类
// （STATIC 无 SS_NOTIFY 时默认处理返回 HTTRANSPARENT，与 SS_NOTIFY 双保险）
LRESULT CSysAreaWnd::OnNcHitTest(CPoint point){
    CRect rc;
    GetWindowRect(&rc);
    if(point.y>=rc.bottom-QT_SYSAREA_EDGE_PX && point.y<=rc.bottom) return HTTRANSPARENT;
    return HTCLIENT;
}

BOOL CSysAreaWnd::OnEraseBkgnd(CDC* pDC){
    CRect rc;
    GetClientRect(&rc);
    pDC->FillSolidRect(rc,QtSysAreaBkColor());
    return TRUE;
}

// 11pt 时钟字体（界面新代码缺省；惰性建一次）
void CSysAreaWnd::EnsureFont(){
    if(m_ftClock.GetSafeHandle()) return;
    NONCLIENTMETRICS ncm={0};
    ncm.cbSize=sizeof(ncm);
    SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
    LOGFONT lf=ncm.lfMessageFont;
    CClientDC dc(this);
    lf.lfHeight=-MulDiv(11,dc.GetDeviceCaps(LOGPIXELSY),72);
    m_ftClock.CreateFontIndirect(&lf);
}

// 主帧喂入（200ms）：每 5 拍（≈1s）——时钟串比对（变才 Invalidate，跨分钟 ≤1s 更新）
// + 托盘全量 Sweep（镜像/三联增删 ≤1s 同步）；仅主窗展开可见时被调（收缩态随主窗隐藏）
// 任务3 2026.10.31：时钟改两行，预留宽按两行宽者量取；v1.0.88 上=短日期、下=星期+时间（星期自日期行挪来）
void CSysAreaWnd::OnHostTick(){
    m_iTick++;
    if(m_iTick<5) return;
    m_iTick=0;
    EnsureFont();
    SYSTEMTIME st;
    ::GetLocalTime(&st);
    TCHAR szDate[64]={0},szTime[64]={0};
    ::GetDateFormatW(LOCALE_USER_DEFAULT,DATE_SHORTDATE,&st,NULL,szDate,64);
    ::GetTimeFormatW(LOCALE_USER_DEFAULT,TIME_NOSECONDS,&st,NULL,szTime,64);
    // v1.0.88：星期挪到时间行前（原 2026.10.31 版拼在日期行前，"星期日 2026/11/1"~120px 顶宽；
    // 挪位后宽者恒为日期行，预留宽回落 90 兜底档，最大程度省横向空间；wDayOfWeek 0=周日，
    // 与 QT_TXT_WDAY_* 枚举序一致即偏移）
    CString sDate=szDate;
    CString sTime=QtLS((QT_TXT)(QT_TXT_WDAY_SUN+st.wDayOfWeek));
    sTime+=_T(" ");
    sTime+=szTime;
    CString sClock=sDate+_T("\n")+sTime;        // 合串仅作变更比对
    if(sClock!=m_sClockLast){
        m_sClockLast=sClock;
        m_sClockDate=sDate;
        m_sClockTime=sTime;
        // 右段时钟预留宽=两行实测宽取宽者+16（右 8px 边距+左 8px 间隙），不足 90 兜底：
        // 两行布局横向只需容纳较宽一行（"2026/10/30" 实测 ~70px，较原单行 100~115px 收窄，
        // 即任务3 省横向空间的目的）；v1.0.88 星期在时间行：宽者恒为日期行，预留宽随之回落
        // （"2026/11/1"~86px+16→不足 90 兜底常生效）；镜像带截断/命中/枚举界线统一读 m_iRsvW（三处同源）
        CClientDC dc(this);
        CFont* pOld=dc.SelectObject(&m_ftClock);
        CRect rcDate(0,0,0,0),rcTime(0,0,0,0);
        dc.DrawText(m_sClockDate,&rcDate,DT_CALCRECT|DT_SINGLELINE);
        dc.DrawText(m_sClockTime,&rcTime,DT_CALCRECT|DT_SINGLELINE);
        if(pOld) dc.SelectObject(pOld);
        int iNeed=(rcDate.Width()>rcTime.Width())?rcDate.Width():rcTime.Width();
        iNeed+=16;
        m_iRsvW=(iNeed>QT_SYSAREA_ICON_RSV)?iNeed:QT_SYSAREA_ICON_RSV;
        Invalidate(FALSE);
    }
    SweepTray();
}

// 主题切换（ApplyTheme 调用）：白模板着色/箭头色随主题，着色拷贝立即失效——只毁拷贝
// 留键，下拍 Sweep 拷贝在场性不一致判"变"→按新主题整组重拷；时钟/底色随 OnPaint 自适应
void CSysAreaWnd::OnThemeChanged(){
#ifdef _WIN64
    for(int i=0;i<(int)m_aTray.GetSize();i++){
        if(m_aTray[i].hIconOwn){ ::DestroyIcon(m_aTray[i].hIconOwn); m_aTray[i].hIconOwn=NULL; }
    }
    if(m_itmPower.hIconOwn){ ::DestroyIcon(m_itmPower.hIconOwn); m_itmPower.hIconOwn=NULL; }
    if(m_itmNet.hIconOwn){ ::DestroyIcon(m_itmNet.hIconOwn); m_itmNet.hIconOwn=NULL; }
    if(m_itmVol.hIconOwn){ ::DestroyIcon(m_itmVol.hIconOwn); m_itmVol.hIconOwn=NULL; }
    Invalidate(FALSE);
#endif
}

void CSysAreaWnd::OnPaint(){
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    // 完整覆写式绘制：先整客户区铺主题底色，再画图标与文字。Invalidate(FALSE) 不触发
    // WM_ERASEBKGND（fErase=FALSE 时 BeginPaint 跳过擦除），若只画图标（掩码透明像素
    // 不落笔）+TRANSPARENT 底文字，时钟分钟跳变/托盘图标移除后的旧像素永不被覆盖→
    // 鬼影逐拍累积（迭代 1 评审 major）。铺底后每次重绘覆写全部像素，显示正确性与
    // 擦除标志彻底解耦；36px 窄带单次成画无闪烁，Invalidate(FALSE) 保留反而正确
    //（避免与 WM_ERASEBKGND 路径双重铺底）
    dc.FillSolidRect(rc,QtSysAreaBkColor());
    // 开始槽三态（v1.0.93：公共区，置于镜像带绘制之前——槽在带最左）
    DrawStartGlyph(&dc,StartSlotRect(),m_bStartHover,m_bStartPressed);
#ifdef _WIN64
    // 布局同源（绘制/命中/枚举三处读 CalcLayout，防点击错位——迭代 0 评审 major 同源论）
    int iCap=0,iChevX=-1,iPowX=-1,iNetX=-1,iVolX=-1;
    CalcLayout(iCap,iChevX,iPowX,iNetX,iVolX);
    int iYIcon=(rc.Height()-16)/2;
    // 左段：托盘镜像图标带（16px、序=枚举序）。v1.0.198：图标数超单行容量且带高容得下
    // →自动分两行（行主序：上行填满转下行，两行块在底部 6px 放行带之上竖直居中）；
    // 两行总容量仍超才截断省略（Q9 沿用）——界线=CalcLayout/TrayRows 同源
    int iRows=TrayRows();
    int iCapRow=TrayRowCapacity();
    int iCount=(int)m_aTray.GetSize();
    int iCapTotal=iRows*iCapRow;
    if(iCount>iCapTotal) iCount=iCapTotal;
    for(int i=0;i<iCount;i++){
        int iX=0,iY=0;
        TrayCellPos(i,iX,iY);                          // 行主序几何同源（v1.0.198 两行）
        if(m_aTray[i].hIconOwn){
            if(m_iHover==QT_HIT_TRAY+i) DrawHoverBg(&dc,TrayCellRect(iX,iY));   // 悬停目标=本位图标：先铺悬停底（v1.0.197）
            ::DrawIconEx(dc.GetSafeHdc(),iX,iY,m_aTray[i].hIconOwn,16,16,0,NULL,DI_NORMAL);
        }
    }
    // 右段系统三联（任务4：在场才画，图标取自真实托盘枚举——状态随系统同步更新）
    if(iPowX>=0 && m_itmPower.hIconOwn){
        if(m_iHover==QT_HIT_POWER) DrawHoverBg(&dc,TrayCellRect(iPowX,iYIcon));     // 悬停底（v1.0.197；v1.0.198 y 参）
        ::DrawIconEx(dc.GetSafeHdc(),iPowX,iYIcon,m_itmPower.hIconOwn,16,16,0,NULL,DI_NORMAL);
    }
    if(iNetX>=0 && m_itmNet.hIconOwn){
        if(m_iHover==QT_HIT_NETWORK) DrawHoverBg(&dc,TrayCellRect(iNetX,iYIcon));
        ::DrawIconEx(dc.GetSafeHdc(),iNetX,iYIcon,m_itmNet.hIconOwn,16,16,0,NULL,DI_NORMAL);
    }
    if(iVolX>=0 && m_itmVol.hIconOwn){
        if(m_iHover==QT_HIT_VOLUME) DrawHoverBg(&dc,TrayCellRect(iVolX,iYIcon));
        ::DrawIconEx(dc.GetSafeHdc(),iVolX,iYIcon,m_itmVol.hIconOwn,16,16,0,NULL,DI_NORMAL);
    }
    // 溢出展开钮：向下箭头（任务4 用户点名向下；实心小三角，色随主题，描边同色即无边痕）
    if(iChevX>=0){
        if(m_iHover==QT_HIT_CHEVRON) DrawHoverBg(&dc,TrayCellRect(iChevX,iYIcon));  // 悬停底（v1.0.197）
        COLORREF crArrow=QtSysAreaGlyphColor();
        CPen penArrow(PS_SOLID,1,crArrow);
        CBrush brArrow(crArrow);
        CPen* pOldPen=dc.SelectObject(&penArrow);
        CBrush* pOldBrush=dc.SelectObject(&brArrow);
        POINT apt[3];
        int iCx=iChevX+8,iCy=rc.Height()/2;
        apt[0].x=iCx-4; apt[0].y=iCy-3;
        apt[1].x=iCx+4; apt[1].y=iCy-3;
        apt[2].x=iCx;   apt[2].y=iCy+3;
        dc.Polygon(apt,3);
        dc.SelectObject(pOldPen);
        dc.SelectObject(pOldBrush);
    }
#endif
    // 右段：两行时钟右对齐（上=短日期、下=星期+时间；文字色随主题；底色已由本函数开头整客户区铺满）。
    // 色值须与 QuickToolDlg.cpp 的 g_aQtColors 暗主题 crTreeText 同步调整（同 QtSysAreaBkColor 注释锚定）
    if(m_sClockLast.IsEmpty()) return;
    if(m_iHover==QT_HIT_CLOCK) DrawHoverBg(&dc,HoverRect(QT_HIT_CLOCK));   // 时钟区悬停底（v1.0.197：时钟区全高圆角条，同开始槽口径）
    CFont* pOld=dc.SelectObject(&m_ftClock);
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor((g_eQtTheme==QT_THEME_DARK)?RGB(222,226,234):RGB(0,0,0));
    CRect rcTop(rc),rcBot(rc);
    rcTop.right-=8;
    rcTop.bottom=rc.top+rc.Height()/2+1;        // 上半行：日期
    rcBot.right-=8;
    rcBot.top=rcTop.bottom;                     // 下半行：星期+时间
    dc.DrawText(m_sClockDate,&rcTop,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    dc.DrawText(m_sClockTime,&rcBot,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    dc.SelectObject(pOld);
}

// ==================== 托盘镜像+系统三联（FR-5.2/5.3+任务4，x64 专属）2026.10.30/10.31 ====================
#ifdef _WIN64

// RAII 远端缓冲（NFR-3 全路径释放）：构造 VirtualAllocEx(MEM_COMMIT,PAGE_READWRITE)，
// 析构 VirtualFreeEx(MEM_RELEASE)；进程句柄由 Sweep 持有（本类不接管关闭）
class CRemoteBuf {
public:
    CRemoteBuf(HANDLE a_hProc,SIZE_T a_cb){
        m_hProc=a_hProc;
        m_pv=::VirtualAllocEx(a_hProc,NULL,a_cb,MEM_COMMIT,PAGE_READWRITE);
    }
    CRemoteBuf(const CRemoteBuf&)=delete;               // 禁拷贝：隐式拷贝会对同一远端地址双重 VirtualFreeEx（迭代 1 评审 minor）
    CRemoteBuf& operator=(const CRemoteBuf&)=delete;
    ~CRemoteBuf(){
        if(m_pv){ ::VirtualFreeEx(m_hProc,m_pv,0,MEM_RELEASE); m_pv=NULL; }
    }
    BOOL   Ok() const { return m_pv!=NULL; }
    LPVOID Ptr() const { return m_pv; }
    BOOL   Read(void* a_pvLocal,SIZE_T a_cb) const {     // 远端缓冲→本地
        SIZE_T cbRead=0;
        return m_pv!=NULL && ::ReadProcessMemory(m_hProc,m_pv,a_pvLocal,a_cb,&cbRead) && cbRead==a_cb;
    }
    BOOL   Write(const void* a_pvLocal,SIZE_T a_cb) const {   // 本地→远端缓冲
        SIZE_T cbWritten=0;
        return m_pv!=NULL && ::WriteProcessMemory(m_hProc,m_pv,a_pvLocal,a_cb,&cbWritten) && cbWritten==a_cb;
    }
private:
    HANDLE m_hProc;
    LPVOID m_pv;
};

// 托盘连拒提权请求（v1.0.127 审查修复）：OpenProcess 拒/UIPI 拒两处「连拒计数→阈值→
// 置提权请求」逻辑原先完全重复仅日志文案不同，提取本文件内 static 辅助统一封装
// （suppressed 闸、计数自增、阈值判断与归零、request 标志判定与日志），两调用点仅传
// 来源文案防后续改动只改一处漂移；g_bTrayElevate* 全局声明在 stdafx.h（删原函数内
// 局部 extern，声明单点维护）
static void QtTrayRaiseElevateRequest(LPCTSTR a_szSrc) {
    if(g_bTrayElevateSuppressed) return;            // 用户曾拒提权 UAC：不再计数不再提示（防日志刷屏）
    if(++s_iTrayDeniedBeats>=QT_TRAY_ELEVATE_BEATS){
        s_iTrayDeniedBeats=0;
        if(!g_bTrayElevateRequest){
            g_bTrayElevateRequest=TRUE;
            QtEdgeBarLog(_T("TRAY-ELEVATE request (%s denied %d sweeps)"),a_szSrc,QT_TRAY_ELEVATE_BEATS);
        }
    }
}

// dwData 块校验式解析（无官方文档，风险 R1）：读回 64B 后按两候选偏移探测，校验
// IsWindow(hOwner) 且 uMsg∈[0x400,0xFFFF]（Shell_NotifyIcon 回调注册消息区）取先通过者；
// 都不过=该图标回调缺失（hOwner 置 NULL 留坐标兜底）。
// 候选偏移（x64）：A=裸块 hWnd@0/uID@8/uMsg@12/hIcon@24（19044 实测主布局）；
// B=NOTIFYICONDATAW 含 cbSize 前缀 hWnd@8/uID@16/uMsg@24/hIcon@32
static BOOL QtParseTrayData(const BYTE* a_pby,HWND& a_rhOwner,UINT& a_ruID,UINT& a_ruMsg,HICON& a_rhIcon,UINT& a_ruVersion){
    struct QT_CAND { int offWnd,offID,offMsg,offIcon; };
    static const QT_CAND aCand[2]={ {0,8,12,24}, {8,16,24,32} };
    for(int c=0;c<2;c++){
        HWND  hWnd=(HWND)*(DWORD_PTR*)(a_pby+aCand[c].offWnd);   // x64 容忍非对齐读
        UINT  uID =*(UINT*)(a_pby+aCand[c].offID);
        UINT  uMsg=*(UINT*)(a_pby+aCand[c].offMsg);
        HICON hIco=(HICON)*(DWORD_PTR*)(a_pby+aCand[c].offIcon);
        if(::IsWindow(hWnd) && uMsg>=0x400 && uMsg<=0xFFFF){
            a_rhOwner=hWnd; a_ruID=uID; a_ruMsg=uMsg; a_rhIcon=hIco;
            a_ruVersion=*(UINT*)(a_pby+aCand[c].offMsg+8);   // uVersion 紧随 uCallbackMessage（本机实测 2026-12-09：tao/老式=0、Qt/explorer=4）
            return TRUE;
        }
    }
    a_rhOwner=NULL; a_ruID=0; a_ruMsg=0; a_rhIcon=NULL; a_ruVersion=0;
    return FALSE;
}

// 托盘条目 Tooltip 跨进程读（v1.0.199）：TBBUTTON.iString=任务栏按钮文本指针（explorer 地址
// 空间），指向系统托盘悬停提示原文——2026-12-10 探针实证逐字同源（微信=「微信」/扬声器=
// 「扬声器: 50%」/电源=「电量充满需要 31 分钟」，dwData 块 +0x238 szTip 为同文副本，取
// iString 免整块二次读）；逐级缩量读（256→64B）防字符串实际分配小于整读时整读被拒。
// a_rszTip 调用方保证 ≥129 字符容量；空文本/指针非法=空串（ShowTrayTip 不弹）
static void QtReadTrayTip(HANDLE a_hProc,DWORD_PTR a_dwStr,TCHAR* a_rszTip){
    a_rszTip[0]=_T('\0');
    if(a_dwStr<=0x10000) return;                     // 0/小值=无文本（防御 LPSTR_TEXTCALLBACK(-1) 亦在此被滤）
    BYTE byBuf[256];
    for(int cb=256;cb>=64;cb-=64){
        SIZE_T cbRead=0;
        if(::ReadProcessMemory(a_hProc,(LPCVOID)a_dwStr,byBuf,cb,&cbRead) && cbRead==(SIZE_T)cb){
            int cch=cb/(int)sizeof(WCHAR);
            const WCHAR* pwsz=(const WCHAR*)byBuf;
            int i=0;
            for(;i<cch && i<128 && pwsz[i];i++) a_rszTip[i]=(TCHAR)pwsz[i];   // Unicode 构建 TCHAR=WCHAR 直拷
            a_rszTip[i]=_T('\0');
            return;
        }
    }
}

// 托盘条目归类（任务4 2026.10.31，19044 实测判据）：
// 0=普通应用（入镜像带）1=电源 2=无线网 3=扬声器（入右段专槽，不再重复出现在镜像带）。
// 判据：电源=宿主类名 SystemTray_Main（类名不本地化）；网络=宿主窗口文本 "Network Flyout"
// （explorer 内嵌的固定英文串，不随显示语言本地化）；扬声器=explorer 自身（与托盘同 pid）
// 托管的 ATL: 宿主且文本空（Network Flyout 同为 ATL 已在前排除；第三方图标 pid 不同被排除）
static int QtClassifyTrayItem(HWND a_hOwner,DWORD a_dwTrayPid){
    if(!a_hOwner || !::IsWindow(a_hOwner)) return 0;
    TCHAR szClass[64]={0};
    ::GetClassName(a_hOwner,szClass,64);
    if(_tcsicmp(szClass,_T("SystemTray_Main"))==0) return QT_HIT_POWER;
    DWORD dwPid=0;
    ::GetWindowThreadProcessId(a_hOwner,&dwPid);
    if(dwPid!=a_dwTrayPid) return 0;                       // 其余两联须 explorer 托管
    TCHAR szText[64]={0};
    ::GetWindowText(a_hOwner,szText,64);
    if(_tcsicmp(szText,_T("Network Flyout"))==0) return QT_HIT_NETWORK;
    if(_tcsnicmp(szClass,_T("ATL:"),4)==0 && szText[0]==_T('\0')) return QT_HIT_VOLUME;
    return 0;
}

// 两托盘条目同源比对（变更检测：三键一致视为未变，图标句柄零抖动）。
// 自有拷贝在场性也须一致（2026.10.31 实测：某拍 CopyIcon 失败→hIconOwn=NULL 落槽后
// 三键一直相同→bSame 永真→槽位永远空画不自愈；键同而拷贝缺失=非同，下拍重拷）。
// szTip 也须一致（v1.0.199：电源/扬声器等动态提示文本变化→集合刷新→Tooltip 跟随更新）
static BOOL QtSameTrayItem(const QT_TRAY_ITEM& a_itmA,const QT_TRAY_ITEM& a_itmB){
    if(a_itmA.hOwner!=a_itmB.hOwner || a_itmA.uID!=a_itmB.uID || a_itmA.hIconSrc!=a_itmB.hIconSrc) return FALSE;
    if(_tcscmp(a_itmA.szTip,a_itmB.szTip)!=0) return FALSE;   // v1.0.199
    return (a_itmA.hIconOwn!=NULL)==(a_itmB.hIconOwn!=NULL);   // 拷贝在场性一致才视为未变
}

// 全白模板图标检测+重着色（2026.10.31 实测：Win10 系统三联为纯白字形，画在亮主题
// 白区带上不可见）：32bpp 彩色面 ≥80% 可见像素近白 → RGB 全替换为主题字形色（alpha
// 保留），CreateIconIndirect 生成新图标；非模板/非 32bpp/解析失败返回 NULL（调用方
// 保留原拷贝）。仅 ≤64x64 小图标（托盘尺寸量级，防异常大图整帧遍历）
static HICON QtTintWhiteIcon(HICON a_hOwn,COLORREF a_crTint){
    if(!a_hOwn) return NULL;
    ICONINFO ii={0};
    if(!::GetIconInfo(a_hOwn,&ii)) return NULL;
    HICON hNew=NULL;
    BITMAP bm={0};
    if(ii.hbmColor && ii.hbmMask
        && ::GetObject(ii.hbmColor,sizeof(bm),&bm)==sizeof(bm)
        && bm.bmBitsPixel==32 && bm.bmWidth>0 && bm.bmHeight>0
        && bm.bmWidth<=64 && bm.bmHeight<=64){
        const int iW=bm.bmWidth,iH=bm.bmHeight,iBytes=iW*iH*4;
        BITMAPINFO bi={0};
        bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=iW; bi.bmiHeader.biHeight=-iH;   // 自上而下
        bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32; bi.bmiHeader.biCompression=BI_RGB;
        BYTE* pby=new BYTE[iBytes];                           // RAII 不可用时以 goto 式收口（本函数单出口）
        HDC hDC=::GetDC(NULL);
        if(pby && hDC && ::GetDIBits(hDC,ii.hbmColor,0,iH,pby,&bi,DIB_RGB_COLORS)==iH){
            int iVis=0,iWhite=0;
            for(int i=0;i<iW*iH;i++){
                BYTE byA=pby[i*4+3];
                if(byA>20){
                    iVis++;
                    if(pby[i*4]>230 && pby[i*4+1]>230 && pby[i*4+2]>230) iWhite++;
                }
            }
            if(iVis>=8 && iWhite*10>=iVis*8){                 // 白模板判据成立才改写
                for(int i=0;i<iW*iH;i++){
                    if(pby[i*4+3]>20){                        // 仅可见像素着色，alpha 原样（边缘抗锯齿保留）
                        pby[i*4]  =GetBValue(a_crTint);
                        pby[i*4+1]=GetGValue(a_crTint);
                        pby[i*4+2]=GetRValue(a_crTint);
                    }
                }
                if(::SetDIBits(hDC,ii.hbmColor,0,iH,pby,&bi,DIB_RGB_COLORS)==iH){
                    ICONINFO iiTint={TRUE,ii.xHotspot,ii.yHotspot,ii.hbmMask,ii.hbmColor};
                    hNew=::CreateIconIndirect(&iiTint);       // 系统拷贝位图，两 hbm 仍归本函数
                }
            }
        }
        if(hDC) ::ReleaseDC(NULL,hDC);
        delete[] pby;
    }
    if(ii.hbmColor) ::DeleteObject(ii.hbmColor);              // GetIconInfo 所有权：两 bitmap 本函数释放
    if(ii.hbmMask) ::DeleteObject(ii.hbmMask);
    return hNew;
}

// 拷贝+按需着色收口：CopyIcon 成功后检测全白模板并重着色（失败保留原拷贝）；
// 镜像带/系统三联四处拷贝点共用同一着色策略
static HICON QtCopyIconTinted(HICON a_hSrc){
    HICON hOwn=::CopyIcon(a_hSrc);
    if(!hOwn) return NULL;
    HICON hTint=QtTintWhiteIcon(hOwn,QtSysAreaGlyphColor());
    if(hTint){
        ::DestroyIcon(hOwn);
        return hTint;
    }
    return hOwn;                                              // 彩色图标（如镜像里的应用图标）原样
}

// 释放全部自有图标拷贝（镜像带+系统三联；绝不 DestroyIcon 宿主句柄 hIconSrc，R10）
void CSysAreaWnd::ClearTrayItems(){
    for(int i=0;i<(int)m_aTray.GetSize();i++){
        if(m_aTray[i].hIconOwn) ::DestroyIcon(m_aTray[i].hIconOwn);
    }
    m_aTray.RemoveAll();
    if(m_itmPower.hIconOwn) ::DestroyIcon(m_itmPower.hIconOwn);
    if(m_itmNet.hIconOwn) ::DestroyIcon(m_itmNet.hIconOwn);
    if(m_itmVol.hIconOwn) ::DestroyIcon(m_itmVol.hIconOwn);
    ZeroMemory(&m_itmPower,sizeof(m_itmPower));
    ZeroMemory(&m_itmNet,sizeof(m_itmNet));
    ZeroMemory(&m_itmVol,sizeof(m_itmVol));
}

// 右段实际槽位数（自右向左：扬声器/无线网/电源/溢出钮，在场才计；时钟另算）
int CSysAreaWnd::SysSlotCount() const {
    int iCnt=0;
    if(m_itmVol.hIconSrc) iCnt++;
    if(m_itmNet.hIconSrc) iCnt++;
    if(m_itmPower.hIconSrc) iCnt++;
    if(m_hChevron && ::IsWindow(m_hChevron)) iCnt++;
    return iCnt;
}

// 布局同源计算（绘制/命中/枚举三处调用，界线一致防点击错位）：
// 自右向左排槽——时钟区[m_iRsvW] | 扬声器 | 无线网 | 电源 | 溢出钮（各 QT_SYSAREA_ICON_W 宽），
// 缺席槽位跳过不占宽；镜像带容量=溢出钮（或首个在场槽）左缘再留 16px 与 X0 间的可用宽。
// 各 a_ri*X 返回槽左缘 x（-1=槽缺席）；末位镜像图标完整可见界线沿用 avail/W+1 公式
void CSysAreaWnd::CalcLayout(int& a_riCap,int& a_riChevX,int& a_riPowX,int& a_riNetX,int& a_riVolX) const {
    CRect rc;
    GetClientRect(&rc);
    a_riChevX=a_riPowX=a_riNetX=a_riVolX=-1;
    int iX=rc.right-m_iRsvW;                          // 时钟区左缘，自此向左排槽
    if(m_itmVol.hIconSrc){ a_riVolX=iX-QT_SYSAREA_ICON_W; iX=a_riVolX; }
    if(m_itmNet.hIconSrc){ a_riNetX=iX-QT_SYSAREA_ICON_W; iX=a_riNetX; }
    if(m_itmPower.hIconSrc){ a_riPowX=iX-QT_SYSAREA_ICON_W; iX=a_riPowX; }
    if(m_hChevron && ::IsWindow(m_hChevron)){ a_riChevX=iX-QT_SYSAREA_ICON_W; iX=a_riChevX; }
    int iAvail=iX-MirrorBandX0()-16;              // 末位图标 16px 完整可见（镜像带左界=开始槽右缘+8，同源）
    a_riCap=(iAvail<0)?0:iAvail/QT_SYSAREA_ICON_W+1;
}

// 镜像带单行容量（v1.0.198：CalcLayout 同源，换行不改行宽——带宽由溢出钮/首个在场槽左界定）
int CSysAreaWnd::TrayRowCapacity() const {
    int iCap=0,iChevX,iPowX,iNetX,iVolX;
    CalcLayout(iCap,iChevX,iPowX,iNetX,iVolX);
    return iCap;
}

// 镜像带行数上限（v1.0.198）：底部 QT_TRAY_BOTTOM_BAND(6px) 放行带之上容得下 2×16+行距2
// =34px → 2 行，否则 1（极小带高回退单行截断，Q9 语义不破）
int CSysAreaWnd::TrayRowMax() const {
    CRect rc;
    GetClientRect(&rc);
    return (rc.Height()-QT_TRAY_BOTTOM_BAND>=2*16+QT_TRAY_ROW_GAP)?2:1;
}

// 镜像带当前行数（v1.0.198）：图标数超单行容量且带高容得下=2（自动换行），否则 1
int CSysAreaWnd::TrayRows() const {
    int iCapRow=TrayRowCapacity();
    if(iCapRow<=0) return 1;                        // 防御：容量 0 不换行（截断语义沿用）
    if((int)m_aTray.GetSize()>iCapRow && TrayRowMax()>=2) return 2;
    return 1;
}

// 镜像带可绘制总容量（绘制/命中/枚举三处同源界线的便捷入口；v1.0.198=行数上限×单行容量）
int CSysAreaWnd::TrayCapacity() const {
    if(GetSafeHwnd()==NULL) return 0;
    return TrayRowMax()*TrayRowCapacity();
}

// 镜像序→图标左上（v1.0.198 两行，行主序：上行填满转下行；绘制/命中/悬停三处同源）。
// 单行=v1.0.197 既有几何（整高竖直居中，回归零扰动）；两行块=2×16+2 在底部 6px 放行带
// 之上竖直居中（行距 2px），OnPaint 的「两行块…竖直居中」注释与本函数同源
void CSysAreaWnd::TrayCellPos(int a_iIdx,int& a_riX,int& a_riY) const {
    CRect rc;
    GetClientRect(&rc);
    int iCapRow=TrayRowCapacity();
    if(iCapRow<1) iCapRow=1;
    int iRow=a_iIdx/iCapRow;
    int iCol=a_iIdx%iCapRow;
    a_riX=MirrorBandX0()+iCol*QT_SYSAREA_ICON_W;
    if(iRow==0 && TrayRows()==1){
        a_riY=(rc.Height()-16)/2;                   // 单行：v1.0.197 几何沿用
        return;
    }
    int iTop=(rc.Height()-QT_TRAY_BOTTOM_BAND-(2*16+QT_TRAY_ROW_GAP))/2;   // 两行块竖直居中
    if(iTop<0) iTop=0;
    a_riY=iTop+iRow*(16+QT_TRAY_ROW_GAP);
}

// 客户点→镜像图标命中序（序=绘制序；两行模式 y 须落在行图标带内，行间 2px 间隙不命中；
// 界线与 TrayCellPos/OnPaint 同源）
int CSysAreaWnd::HitTrayItem(CPoint a_pnt){
    CRect rc;
    GetClientRect(&rc);
    int iX0=MirrorBandX0();                       // 与绘制/容量同源左界（开始槽右缘+8）
    if(a_pnt.x<iX0 || a_pnt.y<0 || a_pnt.y>=rc.Height()) return -1;
    int iCapRow=TrayRowCapacity();
    if(iCapRow<1) return -1;
    int iCol=(a_pnt.x-iX0)/QT_SYSAREA_ICON_W;
    int iOff=(a_pnt.x-iX0)%QT_SYSAREA_ICON_W;
    if(iOff>=16 || iCol<0 || iCol>=iCapRow) return -1;
    int iRow;
    if(TrayRows()==1){
        int iY=(rc.Height()-16)/2;                // 单行图标带（v1.0.197 同界）
        if(a_pnt.y<iY || a_pnt.y>=iY+16) return -1;
        iRow=0;
    }else{
        int iTop=(rc.Height()-QT_TRAY_BOTTOM_BAND-(2*16+QT_TRAY_ROW_GAP))/2;
        if(iTop<0) iTop=0;
        int iRel=a_pnt.y-iTop;
        if(iRel<0 || iRel>=2*16+QT_TRAY_ROW_GAP) return -1;
        iRow=iRel/(16+QT_TRAY_ROW_GAP);
        if(iRow>1 || (iRel%(16+QT_TRAY_ROW_GAP))>=16) return -1;   // 行间 2px 间隙不命中
    }
    int iIdx=iRow*iCapRow+iCol;
    if(iIdx<0 || iIdx>=(int)m_aTray.GetSize() || iIdx>=TrayCapacity()) return -1;
    if(!m_aTray[iIdx].hIconOwn) return -1;   // 未绘制槽位（解析失败/CopyIcon 失败）不可见即不命中不转发——可见才可点（迭代 1 评审 minor）
    return iIdx;
}

// 客户点→右段特殊槽命中码（QT_HIT_*；与 CalcLayout 同源界线；未绘制槽不命中）
int CSysAreaWnd::HitSpecial(CPoint a_pnt){
    CRect rc;
    GetClientRect(&rc);
    if(a_pnt.y<0 || a_pnt.y>=rc.Height()) return QT_HIT_NONE;
    int iCap=0,iChevX,iPowX,iNetX,iVolX;
    CalcLayout(iCap,iChevX,iPowX,iNetX,iVolX);
    if(iVolX>=0 && m_itmVol.hIconOwn && a_pnt.x>=iVolX && a_pnt.x<iVolX+16) return QT_HIT_VOLUME;
    if(iNetX>=0 && m_itmNet.hIconOwn && a_pnt.x>=iNetX && a_pnt.x<iNetX+16) return QT_HIT_NETWORK;
    if(iPowX>=0 && m_itmPower.hIconOwn && a_pnt.x>=iPowX && a_pnt.x<iPowX+16) return QT_HIT_POWER;
    if(iChevX>=0 && a_pnt.x>=iChevX && a_pnt.x<iChevX+16) return QT_HIT_CHEVRON;
    return QT_HIT_NONE;
}

// 槽图标悬停底框（v1.0.197；v1.0.198 增 y 参适配两行）：a_iX/a_iY=图标左上，
// 框=以图标中心为心的 QT_SYSAREA_HOVER_PX 见方；20px 框恰占满「前一枚右缘→后一枚左缘」
// 不压相邻图标（绘制/HoverRect 同源）
CRect CSysAreaWnd::TrayCellRect(int a_iX,int a_iY) const {
    return CRect(a_iX+8-QT_SYSAREA_HOVER_PX/2,a_iY+8-QT_SYSAREA_HOVER_PX/2,
                 a_iX+8+QT_SYSAREA_HOVER_PX/2,a_iY+8+QT_SYSAREA_HOVER_PX/2);
}

// 单条目点击转发（镜像带/系统三联共用，FR-5.3）。全部 PostMessage 不等待。v1.0.188 主路径改合成鼠标消息直发宿主 ToolbarWindow32 按钮
// 矩形中心：explorer 按图标注册契约原生派发，与真托盘点击完全同路——根因=微信（Qt
// 5.15 托盘 Qt51514WxTrayIconMessageWindowClass，兼容双契约解析器）对 v1.0.184 的老式
// 契约+v4 序列双发各触发一次激活（UP 与 NIN_SELECT 同至），主窗 UI 重建重入致
// Weixin.dll 渲染路径空指针写崩溃（三份 crashinfo 转储 0xC0000005 同址实证）；直发
// 回调三元组（老式契约+v4 收尾序列，见下）降为 explorer 断链兜底。v1.0.190：右键改直发
// 双契约收尾事件（老式 RBUTTONUP + v4 WM_CONTEXTMENU，不发原始 DOWN/UP 防双触发，坐标
// =按钮矩形屏坐标）——explorer 原生派发对部分 Chromium 托盘（微信）不可靠致右键无菜单；
// 同时右键后 AllowSetForegroundWindow+SetForegroundWindow 前台让渡（KB135788）保菜单不被本窗遮挡且可正常关闭
void CSysAreaWnd::ForwardItemClick(const QT_TRAY_ITEM& a_itm,UINT a_uMouseMsg,BOOL a_bClickSeq){
    // ① 右键=微信类特例分派 v1.0.192（直发回调任意组合均触发微信菜单创建必崩 Weixin.dll
    //    渲染路径空指针写，8 份转储同址实证；explorer 原生派发历史实证不崩）：微信类（回调窗
    //    类名含 WxTrayIcon 或映像名 Weixin.exe/WeChat.exe）=宿主 ToolbarWindow32 合成鼠标
    //    消息+前台让渡；其他软件=直发双契约收尾事件 v1.0.190（老式 RBUTTONUP（老式程序收此
    //    弹菜单）+v4 WM_CONTEXTMENU 单收尾（v4 程序收此弹菜单），不发原始 v4 DOWN/UP 防双
    //    触发，坐标=按钮矩形中心屏坐标）——两分支均以前台让渡链（KB135788）保菜单不被遮挡
    //    且可正常关闭
    if(a_uMouseMsg==WM_RBUTTONUP && a_itm.hOwner && ::IsWindow(a_itm.hOwner) && a_itm.uMsg){
        // v1.0.192 微信类特例分派：直发回调（老式 RBUTTONUP/v4 CONTEXTMENU 任意组合）均触发
        // 微信自身菜单创建缺陷——Weixin.dll+0xFC0D0 渲染路径空指针写崩溃（184/190/191 三个
        // 版本时代 8 份转储逐字节同址，与让渡机制无关）；而 explorer 原生派发历史实证不崩。
        // 识别=回调窗类名含 WxTrayIcon 或宿主映像名 Weixin.exe/WeChat.exe → 走宿主
        // ToolbarWindow32 合成鼠标消息（v1.0.189 路径）+前台让渡；其他软件维持直发双契约
        BOOL bWx=FALSE;
        {
            TCHAR szCls[96]={0};
            if(::GetClassName(a_itm.hOwner,szCls,96)>0 && _tcsstr(szCls,_T("WxTrayIcon")))
                bWx=TRUE;
            else{
                DWORD dwPid=0;
                ::GetWindowThreadProcessId(a_itm.hOwner,&dwPid);
                HANDLE hP=dwPid?::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,dwPid):NULL;
                if(hP){
                    TCHAR szExe[MAX_PATH]={0}; DWORD dwLen=MAX_PATH;
                    if(::QueryFullProcessImageName(hP,0,szExe,&dwLen)){
                        LPCTSTR pszNm=_tcsrchr(szExe,_T('\\'));
                        pszNm=pszNm?pszNm+1:szExe;
                        if(!_tcsicmp(pszNm,_T("Weixin.exe")) || !_tcsicmp(pszNm,_T("WeChat.exe")))
                            bWx=TRUE;
                    }
                    ::CloseHandle(hP);
                }
            }
        }
        if(bWx){
            BOOL bSent=FALSE;
            if(m_hTrayToolbar && ::IsWindow(m_hTrayToolbar) && !::IsRectEmpty(&a_itm.rcBtn)){
                POINT ptBtn={(a_itm.rcBtn.left+a_itm.rcBtn.right)/2,(a_itm.rcBtn.top+a_itm.rcBtn.bottom)/2};
                ::PostMessage(m_hTrayToolbar,WM_RBUTTONDOWN,0,MAKELPARAM(ptBtn.x,ptBtn.y));
                ::PostMessage(m_hTrayToolbar,WM_RBUTTONUP,0,MAKELPARAM(ptBtn.x,ptBtn.y));
                bSent=TRUE;
            }
            DWORD dwPid2=0;
            ::GetWindowThreadProcessId(a_itm.hOwner,&dwPid2);
            if(dwPid2) ::AllowSetForegroundWindow(dwPid2);
            DWORD dwMine=::GetCurrentThreadId();
            DWORD dwTgt=::GetWindowThreadProcessId(a_itm.hOwner,NULL);
            if(dwTgt && dwTgt!=dwMine)
                ::SetForegroundWindow(a_itm.hOwner);
            QtEdgeBarLog(_T("TRAY-RCLICK wx native sent=%d owner=%p pid=%u"),bSent,(void*)a_itm.hOwner,dwPid2);
            return;
        }
        ::PostMessage(a_itm.hOwner,a_itm.uMsg,a_itm.uID,WM_RBUTTONUP);
        POINT ptCtx={-1,-1};
        if(m_hTrayToolbar && ::IsWindow(m_hTrayToolbar) && !::IsRectEmpty(&a_itm.rcBtn)){
            ptCtx.x=(a_itm.rcBtn.left+a_itm.rcBtn.right)/2;
            ptCtx.y=(a_itm.rcBtn.top+a_itm.rcBtn.bottom)/2;
            ::ClientToScreen(m_hTrayToolbar,&ptCtx);
        }
        else if(!::GetCursorPos(&ptCtx)){ ptCtx.x=-1; ptCtx.y=-1; }
        ::PostMessage(a_itm.hOwner,a_itm.uMsg,MAKEWPARAM(a_itm.uID,WM_CONTEXTMENU),MAKELPARAM((SHORT)ptCtx.x,(SHORT)ptCtx.y));
        // 前台让渡链（KB135788 前台属主）：合成点击未产生 OS 输入事件，目标程序菜单前的
        // SetForegroundWindow 会被前台锁拒绝→菜单坠入非前台带被本窗 TOPMOST 遮挡且永不关闭。
        // v1.0.191 改官方授权链：本窗此刻持前台（用户刚点镜像）→AllowSetForegroundWindow
        // 把前台权授予目标进程（官方 API，真实 shell 转发托盘点击时同款机制）→平直
        // SetForegroundWindow 让渡（前台进程对任意窗口必成功）；弃用 v1.0.190 的
        // AttachThreadInput——跨进程输入队列合并对 Chromium/Qt 类托盘（微信）高危，
        // 用户实测必崩（Weixin.dll 渲染路径空指针写）
        DWORD dwMine=::GetCurrentThreadId();
        DWORD dwPid=0;
        ::GetWindowThreadProcessId(a_itm.hOwner,&dwPid);
        if(dwPid) ::AllowSetForegroundWindow(dwPid);
        DWORD dwTgt=::GetWindowThreadProcessId(a_itm.hOwner,NULL);
        if(dwTgt && dwTgt!=dwMine)
            ::SetForegroundWindow(a_itm.hOwner);
        QtEdgeBarLog(_T("TRAY-RCLICK direct owner=%p"),(void*)a_itm.hOwner);
        return;
    }
    // ② 左键/双击按注册版本分路 v1.0.196：老式契约图标（TRAYDATA uVersion!=4，如 Orange/tao）
    //    explorer 对合成点击不派发（提权探针实证 0/9），改直发老式契约到回调窗（单击=DOWN+UP、
    //    双击=DBLCLK+UP；本机 QuickTool 与目标同为 High IL 不受 UIPI 拦，提权探针实证 Orange 响应）；
    //    v4 图标走 ③ explorer 原生（微信实证正常）
    if(a_uMouseMsg!=WM_RBUTTONUP && a_itm.uVersion!=4 && a_itm.hOwner && ::IsWindow(a_itm.hOwner) && a_itm.uMsg){
        if(a_uMouseMsg==WM_LBUTTONDOWN){
            ::PostMessage(a_itm.hOwner,a_itm.uMsg,a_itm.uID,WM_LBUTTONDOWN);
            if(a_bClickSeq)
                ::PostMessage(a_itm.hOwner,a_itm.uMsg,a_itm.uID,WM_LBUTTONUP);
        }
        else if(a_uMouseMsg==WM_LBUTTONDBLCLK){
            ::PostMessage(a_itm.hOwner,a_itm.uMsg,a_itm.uID,WM_LBUTTONDBLCLK);
            ::PostMessage(a_itm.hOwner,a_itm.uMsg,a_itm.uID,WM_LBUTTONUP);
        }
        return;
    }
    // ③ v4 图标左键/双击=合成鼠标消息直发宿主 ToolbarWindow32（explorer 按图标注册契约原生
    //    派发，与真托盘点击完全同路——v1.0.189 实测微信左键正常弹主窗不崩溃）
    if(m_hTrayToolbar && ::IsWindow(m_hTrayToolbar) && !::IsRectEmpty(&a_itm.rcBtn)){
        POINT ptBtn={(a_itm.rcBtn.left+a_itm.rcBtn.right)/2,(a_itm.rcBtn.top+a_itm.rcBtn.bottom)/2};
        switch(a_uMouseMsg){
            case WM_LBUTTONDOWN:          // 单击=DOWN+UP（a_bClickSeq=TRUE）
                ::PostMessage(m_hTrayToolbar,WM_LBUTTONDOWN,0,MAKELPARAM(ptBtn.x,ptBtn.y));
                if(a_bClickSeq)
                    ::PostMessage(m_hTrayToolbar,WM_LBUTTONUP,0,MAKELPARAM(ptBtn.x,ptBtn.y));
                break;
            case WM_LBUTTONDBLCLK:        // 双击=DOWN+DBLCLK+UP（首轮单击 DOWN+UP 已由 OnLButtonDown 发出，补全真实双击时序）
                ::PostMessage(m_hTrayToolbar,WM_LBUTTONDOWN,0,MAKELPARAM(ptBtn.x,ptBtn.y));
                ::PostMessage(m_hTrayToolbar,WM_LBUTTONDBLCLK,0,MAKELPARAM(ptBtn.x,ptBtn.y));
                ::PostMessage(m_hTrayToolbar,WM_LBUTTONUP,0,MAKELPARAM(ptBtn.x,ptBtn.y));
                break;
            case WM_RBUTTONUP:            // 右键（hOwner 断链时才走此，同直发语义改发给宿主由 explorer 派发）
                ::PostMessage(m_hTrayToolbar,WM_RBUTTONDOWN,0,MAKELPARAM(ptBtn.x,ptBtn.y));
                ::PostMessage(m_hTrayToolbar,WM_RBUTTONUP,0,MAKELPARAM(ptBtn.x,ptBtn.y));
                break;
            default:
                break;                    // 其余消息非托盘点击三元组
        }
        return;
    }
    // ② 兜底：explorer 断链（重启间隙/rcBtn 缺）时直发回调三元组，尽力而为
    if(a_itm.hOwner && ::IsWindow(a_itm.hOwner) && a_itm.uMsg){
        ::PostMessage(a_itm.hOwner,a_itm.uMsg,a_itm.uID,a_uMouseMsg);
        if(a_bClickSeq && a_uMouseMsg==WM_LBUTTONDOWN)
            ::PostMessage(a_itm.hOwner,a_itm.uMsg,a_itm.uID,WM_LBUTTONUP);
        // v4 新契约补发（NOTIFYICON_VERSION_4 软件只认这套，见函数头说明）
        POINT ptCur={-1,-1};
        if(!::GetCursorPos(&ptCur)){ ptCur.x=-1; ptCur.y=-1; }
        LPARAM lParamV4=MAKELPARAM((SHORT)ptCur.x,(SHORT)ptCur.y);
        UINT uEvtTail=0;                  // 序列收尾事件（NIN_SELECT/WM_CONTEXTMENU）
        switch(a_uMouseMsg){
            case WM_LBUTTONDOWN:          // 单击序列 DOWN→UP→NIN_SELECT
                ::PostMessage(a_itm.hOwner,a_itm.uMsg,MAKEWPARAM(a_itm.uID,WM_LBUTTONDOWN),lParamV4);
                ::PostMessage(a_itm.hOwner,a_itm.uMsg,MAKEWPARAM(a_itm.uID,WM_LBUTTONUP),lParamV4);
                uEvtTail=NIN_SELECT;
                break;
            case WM_LBUTTONDBLCLK:        // 双击序列 DBLCLK→UP→NIN_SELECT
                ::PostMessage(a_itm.hOwner,a_itm.uMsg,MAKEWPARAM(a_itm.uID,WM_LBUTTONDBLCLK),lParamV4);
                ::PostMessage(a_itm.hOwner,a_itm.uMsg,MAKEWPARAM(a_itm.uID,WM_LBUTTONUP),lParamV4);
                uEvtTail=NIN_SELECT;
                break;
            case WM_RBUTTONUP:            // 右键序列 DOWN→UP→WM_CONTEXTMENU
                ::PostMessage(a_itm.hOwner,a_itm.uMsg,MAKEWPARAM(a_itm.uID,WM_RBUTTONDOWN),lParamV4);
                ::PostMessage(a_itm.hOwner,a_itm.uMsg,MAKEWPARAM(a_itm.uID,WM_RBUTTONUP),lParamV4);
                uEvtTail=WM_CONTEXTMENU;
                break;
            default:
                return;                   // 其余消息非托盘点击三元组，不发 v4
        }
        ::PostMessage(a_itm.hOwner,a_itm.uMsg,MAKEWPARAM(a_itm.uID,uEvtTail),lParamV4);
        return;
    }
}

// 镜像带点击转发（序=绘制序）
void CSysAreaWnd::ForwardTrayClick(int a_iItem,UINT a_uMouseMsg,BOOL a_bClickSeq){
    if(a_iItem<0 || a_iItem>=(int)m_aTray.GetSize()) return;
    ForwardItemClick(m_aTray[a_iItem],a_uMouseMsg,a_bClickSeq);
}

// 全量枚举系统托盘可见图标（每 Sweep 重找窗口链，不缓存 hwnd：explorer 重启 ≤1 周期
// 自愈，无需 TaskbarCreated 依赖）；全部 TB_* 走 SMTO_ABORTIFHUNG(500ms) 防 explorer
// 挂起拖死（R2），另设整轮 300ms 时间预算防逐消息超时累积。变更比对（镜像带键=
// (hOwner,uID,hIconSrc) 含顺序+三专槽单项三键+溢出钮在场性）无变化零重绘、图标句柄
// 零抖动；有变化整组换新（旧自有拷贝统一 DestroyIcon）。
// 任务4 2026.10.31：电源/无线网/扬声器三类系统图标改入右段专槽（镜像带剔除不重复），
// 溢出展开钮=TrayNotifyWnd 的 Button 子窗（BM_CLICK 转发，在场性变化即重绘）

BOOL CSysAreaWnd::SweepTray(){
    // 窗口链逐级容错（Win11 新结构断链即降级，Q8）
    HWND hTray=::FindWindow(_T("Shell_TrayWnd"),NULL);
    HWND hNotify=hTray?::FindWindowEx(hTray,NULL,_T("TrayNotifyWnd"),NULL):NULL;
    HWND hPager=hNotify?::FindWindowEx(hNotify,NULL,_T("SysPager"),NULL):NULL;
    HWND hToolbar=hPager?::FindWindowEx(hPager,NULL,_T("ToolbarWindow32"),NULL):NULL;
    HWND hChevronNew=hNotify?::FindWindowEx(hNotify,NULL,_T("Button"),NULL):NULL;
    if(!hToolbar){
        m_hTrayToolbar=NULL;                        // 断链：镜像段/三联清空重绘（留空），时钟照常，下拍重试
        m_hChevron=NULL;
        if(m_aTray.GetSize()>0 || m_itmPower.hIconSrc || m_itmNet.hIconSrc || m_itmVol.hIconSrc){
            ClearTrayItems();
            Invalidate(FALSE);
        }
        return FALSE;
    }
    m_hTrayToolbar=hToolbar;                        // 坐标兜底转发用
    m_hChevron=hChevronNew;                         // 溢出钮 BM_CLICK 转发用
    DWORD dwPid=0;
    ::GetWindowThreadProcessId(hToolbar,&dwPid);
    if(dwPid==0 || dwPid==::GetCurrentProcessId()) return FALSE;
    HANDLE hProc=::OpenProcess(PROCESS_VM_OPERATION|PROCESS_VM_READ|PROCESS_VM_WRITE,FALSE,dwPid);
    if(!hProc){
        // 本进程完整性低于托盘宿主（如提权 explorer 顶替任务栏宿主）时 OpenProcess 必然
        // ACCESS_DENIED——与后续消息拒绝同源，同计入连拍触发提权请求 2026.11.09
        DWORD dwGLE=::GetLastError();
        if(dwGLE==ERROR_ACCESS_DENIED) QtTrayRaiseElevateRequest(_T("OpenProcess"));
        return FALSE;
    }
    CArray<QT_TRAY_ITEM,QT_TRAY_ITEM&> aNew;
    QT_TRAY_ITEM itmPowNew,itmNetNew,itmVolNew;
    ZeroMemory(&itmPowNew,sizeof(itmPowNew));       // hIconSrc==NULL=槽缺席
    ZeroMemory(&itmNetNew,sizeof(itmNetNew));
    ZeroMemory(&itmVolNew,sizeof(itmVolNew));
    DWORD dwSweepStart=::GetTickCount();
    DWORD_PTR dwRes=0;
    int iCap=TrayCapacity();                        // 镜像带总容量（v1.0.198 按行数上限×单行容量，自动两行时翻倍；系统三联在场性取上拍快照，下拍自校准）
    ::SetLastError(0);                              // 隔离残留 GLE：下方失败分支凭 gle=5 识别 UIPI 拦截
    BOOL bBtnOk=!!::SendMessageTimeout(hToolbar,TB_BUTTONCOUNT,0,0,SMTO_ABORTIFHUNG,500,&dwRes);
    DWORD dwGLEBtn=::GetLastError();                // 紧随保存：中途日志调用会冲掉 GLE
    if(bBtnOk){
        s_iTrayDeniedBeats=0;                       // 枚举通：清除拒绝连拍计数（宿主回降后自动收敛）
        int iCount=(int)dwRes;
        if(iCount>0 && iCount<=512){                // 防御异常计数；镜像带容量 0 也照枚举（系统三联仍需在场）
            CRemoteBuf bufTbb(hProc,sizeof(TBBUTTON)>sizeof(RECT)?sizeof(TBBUTTON):sizeof(RECT));
            if(bufTbb.Ok()){
                for(int i=0;i<iCount && i<80;i++){  // 80 总闸：主托盘量小（实测≤8），防御异常计数
                    if(::GetTickCount()-dwSweepStart>QT_SYSAREA_SWEEP_MS) break;   // 整轮预算即止（explorer 挂起防拖死）
                    TBBUTTON tbbZero={0};
                    if(!bufTbb.Write(&tbbZero,sizeof(tbbZero))) break;
                    DWORD_PTR dwBtn=0;
                    if(!::SendMessageTimeout(hToolbar,TB_GETBUTTON,i,(LPARAM)bufTbb.Ptr(),SMTO_ABORTIFHUNG,500,&dwBtn)) break;
                    TBBUTTON tbBtn={0};
                    if(!bufTbb.Read(&tbBtn,sizeof(tbBtn))) break;
                    if(tbBtn.fsState & TBSTATE_HIDDEN) continue;    // Q9：仅可见区图标
                    QT_TRAY_ITEM itmTray;
                    ZeroMemory(&itmTray,sizeof(itmTray));
                    QtReadTrayTip(hProc,(DWORD_PTR)tbBtn.iString,itmTray.szTip);   // 悬停提示原文（v1.0.199；系统三联/镜像共用，分类前全量取）
                    HICON hSrc=NULL;
                    BOOL bParsed=FALSE;
                    // dwData→远端读 64B→校验式解析（探测两候选取先通过者）
                    if(tbBtn.dwData){
                        BYTE byData[64]={0};
                        SIZE_T cbRead=0;
                        if(::ReadProcessMemory(hProc,(LPCVOID)tbBtn.dwData,byData,sizeof(byData),&cbRead) && cbRead==sizeof(byData))
                            bParsed=QtParseTrayData(byData,itmTray.hOwner,itmTray.uID,itmTray.uMsg,hSrc,itmTray.uVersion);
                    }
                    // 归类：系统三联入专槽（首见占位；图标解析成功才入槽，失败不占槽防半残），
                    // 普通应用入镜像带（容量满跳过追加但继续扫系统图标——三联不受镜像带宽挤占）
                    int iKind=(bParsed && hSrc)?QtClassifyTrayItem(itmTray.hOwner,dwPid):0;
                    if(iKind==QT_HIT_POWER && !itmPowNew.hIconSrc){
                        // 按钮矩形（坐标兜底转发用）
                        RECT rcZero={0,0,0,0};
                        if(bufTbb.Write(&rcZero,sizeof(rcZero))){
                            DWORD_PTR dwRect=0;
                            if(::SendMessageTimeout(hToolbar,TB_GETRECT,tbBtn.idCommand,(LPARAM)bufTbb.Ptr(),SMTO_ABORTIFHUNG,500,&dwRect))
                                bufTbb.Read(&itmTray.rcBtn,sizeof(itmTray.rcBtn));
                        }
                        itmTray.hIconSrc=hSrc;
                        itmTray.hIconOwn=QtCopyIconTinted(hSrc);
                        itmPowNew=itmTray;
                        continue;
                    }
                    if(iKind==QT_HIT_NETWORK && !itmNetNew.hIconSrc){
                        RECT rcZero={0,0,0,0};
                        if(bufTbb.Write(&rcZero,sizeof(rcZero))){
                            DWORD_PTR dwRect=0;
                            if(::SendMessageTimeout(hToolbar,TB_GETRECT,tbBtn.idCommand,(LPARAM)bufTbb.Ptr(),SMTO_ABORTIFHUNG,500,&dwRect))
                                bufTbb.Read(&itmTray.rcBtn,sizeof(itmTray.rcBtn));
                        }
                        itmTray.hIconSrc=hSrc;
                        itmTray.hIconOwn=QtCopyIconTinted(hSrc);
                        itmNetNew=itmTray;
                        continue;
                    }
                    if(iKind==QT_HIT_VOLUME && !itmVolNew.hIconSrc){
                        RECT rcZero={0,0,0,0};
                        if(bufTbb.Write(&rcZero,sizeof(rcZero))){
                            DWORD_PTR dwRect=0;
                            if(::SendMessageTimeout(hToolbar,TB_GETRECT,tbBtn.idCommand,(LPARAM)bufTbb.Ptr(),SMTO_ABORTIFHUNG,500,&dwRect))
                                bufTbb.Read(&itmTray.rcBtn,sizeof(itmTray.rcBtn));
                        }
                        itmTray.hIconSrc=hSrc;
                        itmTray.hIconOwn=QtCopyIconTinted(hSrc);
                        itmVolNew=itmTray;
                        continue;
                    }
                    // 普通应用：解析成功才有图标（解析失败仍占位不绘制，点击不命中）
                    if(bParsed && hSrc){
                        // v1.0.188：普通项也读按钮矩形（TB_GETRECT 按 idCommand，三专槽同式）——
                        // 点击转发主路径合成鼠标消息直发宿主按钮中心用
                        RECT rcZero={0,0,0,0};
                        if(bufTbb.Write(&rcZero,sizeof(rcZero))){
                            DWORD_PTR dwRect=0;
                            if(::SendMessageTimeout(hToolbar,TB_GETRECT,tbBtn.idCommand,(LPARAM)bufTbb.Ptr(),SMTO_ABORTIFHUNG,500,&dwRect))
                                bufTbb.Read(&itmTray.rcBtn,sizeof(itmTray.rcBtn));
                        }
                        itmTray.hIconSrc=hSrc;              // 宿主句柄值仅存比对用
                        itmTray.hIconOwn=QtCopyIconTinted(hSrc);  // 自有拷贝+白模板按需着色（失败=NULL 仅无图不崩）
                    }
                    if((int)aNew.GetSize()<iCap) aNew.Add(itmTray);
                }
            }
        }
    }
    else if(!bBtnOk && dwGLEBtn==ERROR_ACCESS_DENIED){  // ACCESS_DENIED：托盘宿主（Shell_TrayWnd 宿主 explorer）
        // 完整性级别高于本进程（提权 explorer 顶替了任务栏宿主）——MEDIUM 本进程对
        // 其所有托盘消息被 UIPI 拒绝，镜像/三联/溢出钮全失效（用户报障形态）。连拍
        // 阈值到 → 置提权请求（主对话框 OnTimer 统一执行 runas 重启；用户取消则
        // declined 持久化防每次启动重复弹 UAC）2026.11.09
        QtTrayRaiseElevateRequest(_T("UIPI"));
    }
    ::CloseHandle(hProc);
    // 变更比对：镜像带（键序全比）→三专槽（单项三键）→溢出钮在场性；全一致→零重绘
    // 零句柄抖动（丢弃新拷贝）
    BOOL bSame=((int)m_aTray.GetSize()==(int)aNew.GetSize());
    if(bSame){
        for(int i=0;i<(int)aNew.GetSize();i++){
            if(m_aTray[i].hOwner!=aNew[i].hOwner || m_aTray[i].uID!=aNew[i].uID
                || m_aTray[i].hIconSrc!=aNew[i].hIconSrc){ bSame=FALSE; break; }
            if((m_aTray[i].hIconOwn!=NULL)!=(aNew[i].hIconOwn!=NULL)){ bSame=FALSE; break; }  // 拷贝在场性（防 CopyIcon 偶发失败后死锁空画）
            if(_tcscmp(m_aTray[i].szTip,aNew[i].szTip)!=0){ bSame=FALSE; break; }             // 提示文本变（v1.0.199：电源/扬声器动态文本跟随）
        }
    }
    if(bSame) bSame=QtSameTrayItem(m_itmPower,itmPowNew) && QtSameTrayItem(m_itmNet,itmNetNew) && QtSameTrayItem(m_itmVol,itmVolNew);
    if(bSame) bSame=((m_hChevron!=NULL)==(hChevronNew!=NULL));
    if(bSame){
        for(int i=0;i<(int)aNew.GetSize();i++){
            if(aNew[i].hIconOwn) ::DestroyIcon(aNew[i].hIconOwn);
        }
        if(itmPowNew.hIconOwn) ::DestroyIcon(itmPowNew.hIconOwn);
        if(itmNetNew.hIconOwn) ::DestroyIcon(itmNetNew.hIconOwn);
        if(itmVolNew.hIconOwn) ::DestroyIcon(itmVolNew.hIconOwn);
        return TRUE;
    }
    ClearTrayItems();
    m_aTray.Append(aNew);
    m_itmPower=itmPowNew;
    m_itmNet=itmNetNew;
    m_itmVol=itmVolNew;
    SyncHoverFromCursor();                              // 镜像增删后悬停目标码（序号型）按光标现位重判，防高亮错位到邻位图标（v1.0.197）
    HideTrayTip();                                      // v1.0.199：托盘集合变更，在显提示的条目（序号/文本）可能已换→撤；仍在提示目标上则下拍重计延迟
    ArmTrayTip();
    Invalidate(FALSE);
    return TRUE;
}

// ==================== 无线网/扬声器槽交互 + 折叠托盘收起（任务1/2/4）2026.10.31 ====================

// 折叠托盘溢出窗在场则收起（任务4）：经真实 chevron 按钮收（与弹开同一条 BM_CLICK 路径，
// explorer 自行维护弹/收切换态，对称可靠）；chevron 断链兜底 WM_CLOSE。不在场零动作
void CSysAreaWnd::CloseOverflowIfVisible(){
    HWND hOvf=QtTrayOverflowWnd();                   // v1.0.203 单一事实源（原 FindWindow+可见性直查）
    if(!hOvf) return;
    if(m_hChevron && ::IsWindow(m_hChevron)) ::PostMessage(m_hChevron,BM_CLICK,0,0);
    else ::PostMessage(hOvf,WM_CLOSE,0,0);
}

// ==================== 无线网/扬声器槽交互（任务1/2）2026.10.31 ====================
// 无线网槽单击：弹/收自绘热点列表窗（任务4 2026.10.31 改造，OnLButtonDown→ShowWlanFlyout，
// 实现见下方 CWlanFlyoutWnd 段）。弃用 ms-availablenetworks: 协议直激——提权进程激活
// ms- 类 URI 被系统静默拦截，ShellExperienceHost 挂起后非提权也时发不弹（2026.10.31 实测）；
// 亦弃用转发真托盘图标弹 explorer 原生面板——时序不稳且不可合成测试，自绘列表本机枚举直连可控

// 无线网槽右键菜单（任务1）：打开网络设置（ms-settings:network-status 系统设置页）
void CSysAreaWnd::TrackNetSlotMenu(CPoint a_pntScreen){
    CMenu menu;
    if(!menu.CreatePopupMenu()) return;
    menu.AppendMenu(MF_STRING,1,QtLS(QT_TXT_SYS_NET_SETTINGS));
    if(m_pOwner){ m_pOwner->SetForegroundWindow(); m_pOwner->m_bCtxMenuOpen=TRUE; }   // 前台属主+收缩挂起（与窗口列表菜单同口径）
    int iCmd=menu.TrackPopupMenu(TPM_RETURNCMD|TPM_RIGHTBUTTON,a_pntScreen.x,a_pntScreen.y,this);
    if(m_pOwner) m_pOwner->m_bCtxMenuOpen=FALSE;
    PostMessage(WM_NULL);                                // TrackPopupMenu 收尾惯例
    if(iCmd==1) ::ShellExecute(GetSafeHwnd(),_T("open"),_T("ms-settings:network-status"),NULL,NULL,SW_SHOWNORMAL);
}

// 扬声器槽右键菜单（任务2）：声音设置（ms-settings:sound）+ 音量合成器（sndvol.exe）
void CSysAreaWnd::TrackVolSlotMenu(CPoint a_pntScreen){
    CMenu menu;
    if(!menu.CreatePopupMenu()) return;
    menu.AppendMenu(MF_STRING,1,QtLS(QT_TXT_SYS_SND_SETTINGS));
    menu.AppendMenu(MF_STRING,2,QtLS(QT_TXT_SYS_VOL_MIXER));
    if(m_pOwner){ m_pOwner->SetForegroundWindow(); m_pOwner->m_bCtxMenuOpen=TRUE; }
    int iCmd=menu.TrackPopupMenu(TPM_RETURNCMD|TPM_RIGHTBUTTON,a_pntScreen.x,a_pntScreen.y,this);
    if(m_pOwner) m_pOwner->m_bCtxMenuOpen=FALSE;
    PostMessage(WM_NULL);
    if(iCmd==1) ::ShellExecute(GetSafeHwnd(),_T("open"),_T("ms-settings:sound"),NULL,NULL,SW_SHOWNORMAL);
    else if(iCmd==2){
        TCHAR szSys[MAX_PATH]={0};                       // 系统目录全路径启动（不依赖 PATH 解析顺序）
        ::GetSystemDirectory(szSys,MAX_PATH);
        CString sSndVol=CString(szSys)+_T("\\sndvol.exe");
        ::ShellExecute(GetSafeHwnd(),_T("open"),sSndVol,NULL,NULL,SW_SHOWNORMAL);
    }
}

// 扬声器槽单击：弹/收音量滑块窗（任务2；与溢出箭头一致的点按切换交互）。锚点取扬声器
// 槽图标中心（几何同源 CalcLayout，非实时光标——点击必在槽上，且合成测试可复现）
void CSysAreaWnd::ShowVolumeFlyout(){
    if(m_wndVolFlyout.GetSafeHwnd()){ m_wndVolFlyout.DestroyWindow(); return; }   // 已开：收
    CRect rc;
    GetClientRect(&rc);
    int iCap=0,iChevX,iPowX,iNetX,iVolX;
    CalcLayout(iCap,iChevX,iPowX,iNetX,iVolX);
    if(iVolX<0) return;                                  // 槽缺席（命中已判在场，防御）
    CPoint pntAnchor(iVolX+QT_SYSAREA_ICON_W/2,(rc.Height()-16)/2+8);
    ClientToScreen(&pntAnchor);
    m_wndVolFlyout.Create(this,pntAnchor);               // 失败仅无窗，下拍可重点
}

// ==================== 音量滑块弹出窗（任务2）2026.10.31 ====================
// 自绘竖向滑块（上=100）+百分比+静音钮；IAudioEndpointVolume 实时调主音量；外部按下
// 100ms 轮询收窗（本窗无焦点，无失活通知可用——主窗 MA_NOACTIVATE 语义下的必然选择）

BEGIN_MESSAGE_MAP(CVolFlyoutWnd, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEACTIVATE()
    ON_WM_LBUTTONDOWN()
    ON_WM_MOUSEMOVE()
    ON_WM_LBUTTONUP()
    ON_WM_CAPTURECHANGED()
    ON_WM_MOUSEWHEEL()
    ON_WM_TIMER()
    ON_WM_DESTROY()
END_MESSAGE_MAP()

CVolFlyoutWnd::CVolFlyoutWnd(){
    m_pOwner=NULL;
    m_pAev=NULL;
    m_bComInit=FALSE;
    m_bDrag=FALSE;
    m_bMuted=FALSE;
    m_iVol=0;
}

CVolFlyoutWnd::~CVolFlyoutWnd(){
    if(m_pAev){ m_pAev->Release(); m_pAev=NULL; }        // 与 OnDestroy 双路幂等（NULL 守卫）
    if(m_bComInit){ ::CoUninitialize(); m_bComInit=FALSE; }
}

// 弹出窗体：锚点上方、水平居中对槽；越工作区边界左右收纳。TOPMOST 跟随主窗展开态置顶
// 层级（主窗展开期本就是 TOPMOST）；TOOLWINDOW 不进任务栏；NOACTIVATE 不抢焦点
BOOL CVolFlyoutWnd::Create(CSysAreaWnd* a_pOwner,CPoint a_pntAnchor){
    m_pOwner=a_pOwner;
    m_pntAnchor=a_pntAnchor;                             // 槽中心（屏幕坐标）：OnTimer 保持区用（槽内按下≠外部按压，2026.10.31）
    CRect rcFly(a_pntAnchor.x-QT_VOLFLY_W/2,a_pntAnchor.y-QT_VOLFLY_H,
                a_pntAnchor.x+QT_VOLFLY_W/2,a_pntAnchor.y);
    HMONITOR hMon=::MonitorFromPoint(a_pntAnchor,MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi={sizeof(mi)};
    if(::GetMonitorInfo(hMon,&mi)){
        if(rcFly.left<mi.rcWork.left) rcFly.OffsetRect(mi.rcWork.left-rcFly.left,0);
        if(rcFly.right>mi.rcWork.right) rcFly.OffsetRect(mi.rcWork.right-rcFly.right,0);
        if(rcFly.top<mi.rcWork.top) rcFly.OffsetRect(0,mi.rcWork.top-rcFly.top);   // 槽贴屏顶的极端防御
    }
    if(!CreateEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,_T("STATIC"),_T("QTVolFlyout"),
        WS_POPUP|WS_BORDER|SS_NOTIFY,rcFly,a_pOwner,0)) return FALSE;
    ShowWindow(SW_SHOWNOACTIVATE);                         // CreateEx 建后默认隐藏（无 WS_VISIBLE），NOACTIVATE 显示不抢焦点
    // 11pt 读数字体（界面新代码缺省；惰性建一次）
    if(!m_ftFly.GetSafeHandle()){
        NONCLIENTMETRICS ncm={0};
        ncm.cbSize=sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
        LOGFONT lf=ncm.lfMessageFont;
        CClientDC dc(this);
        lf.lfHeight=-MulDiv(11,dc.GetDeviceCaps(LOGPIXELSY),72);
        m_ftFly.CreateFontIndirect(&lf);
    }
    if(SetupAudio()) ReadVolume();
    Invalidate(FALSE);
    SetTimer(QT_VOLFLY_TIMER,QT_VOLFLY_POLL_MS,NULL);
    return TRUE;
}

// 端点接管（任务2）：CoInitialize 引用计数配对（线程 STA 已由 AfxOleInit，S_FALSE 亦成功且
// 需配对 CoUninitialize）→ 枚举缺省渲染端点 → Activate 取音量控制接口。任一步失败=滑块
// 只读 0（仍可开窗，不掉链）
BOOL CVolFlyoutWnd::SetupAudio(){
    m_bComInit=SUCCEEDED(::CoInitialize(NULL));
    if(!m_bComInit) return FALSE;
    IMMDeviceEnumerator* pEnum=NULL;
    if(FAILED(::CoCreateInstance(__uuidof(MMDeviceEnumerator),NULL,CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator),(void**)&pEnum)) || !pEnum) return FALSE;
    IMMDevice* pDev=NULL;
    if(FAILED(pEnum->GetDefaultAudioEndpoint(eRender,eConsole,&pDev)) || !pDev){   // 无音频设备（远程会话等）
        pEnum->Release();
        return FALSE;
    }
    BOOL bOk=SUCCEEDED(pDev->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,NULL,(void**)&m_pAev)) && m_pAev!=NULL;
    pDev->Release();
    pEnum->Release();
    return bOk;
}

void CVolFlyoutWnd::ReadVolume(){
    if(!m_pAev){ m_iVol=0; m_bMuted=FALSE; return; }
    float fVol=0.0f;
    if(SUCCEEDED(m_pAev->GetMasterVolumeLevelScalar(&fVol))) m_iVol=(int)(fVol*100.0f+0.5f);
    BOOL bMute=FALSE;
    if(SUCCEEDED(m_pAev->GetMute(&bMute))) m_bMuted=bMute;
    if(m_iVol<0) m_iVol=0;
    if(m_iVol>100) m_iVol=100;
}

// 滑道热区：宽 24px 竖带（视觉滑道+拇指命中余量），上端 34px 留给读数、下端 36px 留给静音钮
CRect CVolFlyoutWnd::TrackRect() const {
    CRect rc;
    GetClientRect(&rc);                                  // CWnd::GetClientRect 为 const
    return CRect(rc.left+(rc.Width()-24)/2,rc.top+34,rc.left+(rc.Width()+24)/2,rc.bottom-36);
}

CRect CVolFlyoutWnd::MuteRect() const {
    CRect rc;
    GetClientRect(&rc);
    return CRect(rc.left,rc.bottom-36,rc.right,rc.bottom-6);
}

void CVolFlyoutWnd::ApplyVolumeFromY(int a_iY){
    CRect rcTrack=TrackRect();
    int iY=a_iY;
    if(iY<rcTrack.top) iY=rcTrack.top;
    if(iY>rcTrack.bottom) iY=rcTrack.bottom;
    int iVol=(rcTrack.bottom-iY)*100/rcTrack.Height();   // 上=100（拖上即增大，与系统音量面板同向）
    if(iVol==m_iVol) return;
    SetVolume(iVol);
}

void CVolFlyoutWnd::SetVolume(int a_iVol){
    if(a_iVol<0) a_iVol=0;
    if(a_iVol>100) a_iVol=100;
    m_iVol=a_iVol;
    if(m_pAev) m_pAev->SetMasterVolumeLevelScalar((float)m_iVol/100.0f,NULL);
    Invalidate(FALSE);
}

void CVolFlyoutWnd::ToggleMute(){
    if(!m_pAev) return;
    BOOL bMute=FALSE;
    if(SUCCEEDED(m_pAev->GetMute(&bMute))){
        m_pAev->SetMute(!bMute,NULL);
        m_bMuted=!bMute;
        Invalidate(FALSE);
    }
}

int CVolFlyoutWnd::OnMouseActivate(CWnd*,UINT,UINT){
    return MA_NOACTIVATE;                                // 弹出窗不抢焦点（任务栏语义）
}

BOOL CVolFlyoutWnd::OnEraseBkgnd(CDC* pDC){
    CRect rc;
    GetClientRect(&rc);
    pDC->FillSolidRect(rc,QtSysAreaBkColor());           // 底色与系统区带同源
    return TRUE;
}

void CVolFlyoutWnd::OnPaint(){
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    dc.FillSolidRect(rc,QtSysAreaBkColor());             // 覆写式整幅成画（无擦除依赖，同系统区带）
    const COLORREF crGlyph=QtSysAreaGlyphColor();
    const COLORREF crAccent=RGB(0,120,215);              // Win10 强调色（滑块已填充段/拇指）
    const COLORREF crTrack=(g_eQtTheme==QT_THEME_DARK)?RGB(96,102,118):RGB(205,209,216);
    // 读数（百分比，静音态数值照显）
    CFont* pOld=dc.SelectObject(&m_ftFly);
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor((g_eQtTheme==QT_THEME_DARK)?RGB(222,226,234):RGB(0,0,0));
    CString sPct;
    sPct.Format(_T("%d"),m_iVol);
    CRect rcTxt(rc.left,rc.top+6,rc.right,rc.top+30);
    dc.DrawText(sPct,&rcTxt,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    dc.SelectObject(pOld);
    // 滑道：中轴 4px 视觉道（热区 24px），已调段=强调色、余段=灰
    CRect rcTrack=TrackRect();
    int iCx=(rcTrack.left+rcTrack.right)/2;
    int iTxtY=rcTrack.bottom-(rcTrack.Height()*m_iVol/100);
    if(iTxtY<rcTrack.top) iTxtY=rcTrack.top;
    if(iTxtY>rcTrack.bottom) iTxtY=rcTrack.bottom;
    CRect rcFill(iCx-2,iTxtY,iCx+2,rcTrack.bottom);
    CRect rcRest(iCx-2,rcTrack.top,iCx+2,rcTrack.bottom);
    dc.FillSolidRect(rcRest,crTrack);
    dc.FillSolidRect(rcFill,crAccent);
    // 拇指：10x20 圆角块（强调色描边填充）
    CRect rcThumb(iCx-5,iTxtY-10,iCx+5,iTxtY+10);
    if(rcThumb.top<rcTrack.top-2) rcThumb.OffsetRect(0,rcTrack.top-2-rcThumb.top);
    if(rcThumb.bottom>rcTrack.bottom+2) rcThumb.OffsetRect(0,rcTrack.bottom+2-rcThumb.bottom);
    CPen penThumb(PS_SOLID,1,crAccent);
    CBrush brThumb(crAccent);
    CPen* pOldPen=dc.SelectObject(&penThumb);
    CBrush* pOldBrush=dc.SelectObject(&brThumb);
    dc.RoundRect(rcThumb,CPoint(3,3));
    dc.SelectObject(pOldPen);
    dc.SelectObject(pOldBrush);
    // 静音钮（悬停无高亮——无焦点窗口，简单直击即可）
    DrawSpeakerGlyph(&dc,m_bMuted);
}

// 喇叭字形（自绘，无资源依赖）：方腔+锥体多边形，未静音=两道声波弧，静音=红叉
void CVolFlyoutWnd::DrawSpeakerGlyph(CDC* a_pDC,BOOL a_bMuted){
    CRect rcBtn=MuteRect();
    int iCx=rcBtn.CenterPoint().x,iCy=rcBtn.CenterPoint().y;
    COLORREF crGlyph=QtSysAreaGlyphColor();
    CPen penGlyph(PS_SOLID,1,crGlyph);
    CPen* pOldPen=a_pDC->SelectObject(&penGlyph);
    CBrush brGlyph(crGlyph);
    CBrush* pOldBrush=a_pDC->SelectObject(&brGlyph);
    POINT apt[6]={ {iCx-9,iCy-3},{iCx-4,iCy-3},{iCx+1,iCy-9},{iCx+1,iCy+9},{iCx-4,iCy+3},{iCx-9,iCy+3} };
    a_pDC->Polygon(apt,6);
    a_pDC->SelectObject(pOldBrush);
    if(a_bMuted){
        CPen penX(PS_SOLID,2,RGB(196,43,28));            // 静音红叉（两笔）
        a_pDC->SelectObject(&penX);
        a_pDC->MoveTo(iCx+4,iCy-5);
        a_pDC->LineTo(iCx+11,iCy+5);
        a_pDC->MoveTo(iCx+11,iCy-5);
        a_pDC->LineTo(iCx+4,iCy+5);
    }else{
        a_pDC->Arc(iCx+3,iCy-6,iCx+9,iCy+6, iCx+6,iCy-6, iCx+6,iCy+6);   // 内声波
        a_pDC->Arc(iCx+7,iCy-10,iCx+15,iCy+10, iCx+11,iCy-10, iCx+11,iCy+10);   // 外声波
    }
    a_pDC->SelectObject(pOldPen);
}

void CVolFlyoutWnd::OnLButtonDown(UINT nFlags,CPoint point){
    if(MuteRect().PtInRect(point)){ ToggleMute(); return; }
    CRect rcTrack=TrackRect();
    if(point.x>=rcTrack.left-4 && point.x<=rcTrack.right+4 && point.y>=rcTrack.top-12 && point.y<=rcTrack.bottom+12){
        m_bDrag=TRUE;                                    // 滑道按下即拖（点哪跳哪，同系统音量面板）
        SetCapture();
        ApplyVolumeFromY(point.y);
    }
}

void CVolFlyoutWnd::OnMouseMove(UINT nFlags,CPoint point){
    if(!m_bDrag) return;
    ApplyVolumeFromY(point.y);
}

void CVolFlyoutWnd::OnLButtonUp(UINT nFlags,CPoint point){
    if(!m_bDrag) return;
    m_bDrag=FALSE;
    ReleaseCapture();
}

void CVolFlyoutWnd::OnCaptureChanged(CWnd* pWnd){
    m_bDrag=FALSE;                                       // 捕获被夺（系统弹菜单等）：拖动即止，不复位
    CWnd::OnCaptureChanged(pWnd);
}

BOOL CVolFlyoutWnd::OnMouseWheel(UINT nFlags,short zDelta,CPoint pt){
    SetVolume(m_iVol+((zDelta>0)?4:-4));                 // 每格 ±4（系统音量面板量级）
    return TRUE;
}

// 自关闭轮询：本窗为 NOACTIVATE 弹出，外部点击不会给自己发失活通知——按物理键态+点位
// 判定：任意鼠标键按下且实光标本窗外 → 收。窗内交互（拖动/静音）光标必在窗内不受扰
void CVolFlyoutWnd::OnTimer(UINT_PTR nIDEvent){
    if(nIDEvent!=QT_VOLFLY_TIMER){ CWnd::OnTimer(nIDEvent); return; }
    CPoint pnt;
    ::GetCursorPos(&pnt);
    CRect rc;
    GetWindowRect(&rc);
    // 扬声器槽中心±12/±24 也算保持区：槽位左键是弹/收 toggle（本窗已开则收），若按"外部
    // 按压即收"先收掉，紧随其后的 OnLButtonDown 会把它当"未开"重新弹起——真实点击
    // 物理键按下被 GetAsyncKeyState 捕获，toggle 永远变"闪烁重开"（2026.10.31 实测修复）
    CRect rcSlotKeep(m_pntAnchor.x-12,m_pntAnchor.y-24,m_pntAnchor.x+12,m_pntAnchor.y+24);
    if(!rc.PtInRect(pnt) && !rcSlotKeep.PtInRect(pnt) &&
        ((::GetAsyncKeyState(VK_LBUTTON)&0x8000)||(::GetAsyncKeyState(VK_RBUTTON)&0x8000))){
        DestroyWindow();                                 // 外部按下即收（该点击本身已正常落达目标窗口）
        return;
    }
}

void CVolFlyoutWnd::OnDestroy(){
    CWnd::OnDestroy();
    KillTimer(QT_VOLFLY_TIMER);
    if(m_pAev){ m_pAev->Release(); m_pAev=NULL; }        // 与析构双路幂等
    if(m_bComInit){ ::CoUninitialize(); m_bComInit=FALSE; }
}

// ==================== 无线网热点列表弹出窗（任务4）2026.10.31 ====================
// 自绘热点列表（SSID+四档信号条+安全锁+已连接标记）：wlanapi 枚举周边热点，行点击=连接
//（有档案直连；无档案加密网弹密钥输入→落最小 WPA2PSK 档案→连）。交互骨架同 CVolFlyoutWnd：
// NOACTIVATE 弹出不抢焦点，外部按下 100ms 轮询收窗。取代旧"转发真托盘 WLAN 图标弹 explorer
// 原生面板"路径（原路径时序不稳且不可合成测试，OnLButtonDown 已改调 ShowWlanFlyout）

// ---- wlanapi 动态绑定 RAII 袋：构造=LoadLibrary+7 函数指针+开句柄，析构=关句柄+FreeLibrary。
// bOk()=全链就绪（dll 缺失/服务停开句柄失败皆 FALSE，调用方走空态或静默返回）。枚举窗与
// 连接路径各自栈上短持，开窗期不常驻 WLAN 服务句柄 ----
struct QWLAN_API {
    HMODULE hMod;
    HANDLE  hClient;
    DWORD (WINAPI* pfnOpenHandle)(DWORD,PVOID,PDWORD,PHANDLE);
    VOID  (WINAPI* pfnCloseHandle)(HANDLE,PVOID);
    DWORD (WINAPI* pfnEnumInterfaces)(HANDLE,PVOID,PWLAN_INTERFACE_INFO_LIST*);
    DWORD (WINAPI* pfnGetNetworkList)(HANDLE,const GUID*,DWORD,PVOID,PWLAN_AVAILABLE_NETWORK_LIST*);
    DWORD (WINAPI* pfnSetProfile)(HANDLE,const GUID*,DWORD,LPCWSTR,LPCWSTR,BOOL,PVOID,PDWORD);   // 8.1 SDK 实参序：bOverwrite 在 pReserved 前
    DWORD (WINAPI* pfnConnect)(HANDLE,const GUID*,const WLAN_CONNECTION_PARAMETERS*,PVOID);
    VOID  (WINAPI* pfnFreeMemory)(PVOID);
    QWLAN_API(){
        hMod=NULL; hClient=NULL;
        pfnOpenHandle=NULL; pfnCloseHandle=NULL; pfnEnumInterfaces=NULL;
        pfnGetNetworkList=NULL; pfnSetProfile=NULL; pfnConnect=NULL; pfnFreeMemory=NULL;
        hMod=::LoadLibrary(_T("wlanapi.dll"));
        if(!hMod) return;
        *(FARPROC*)&pfnOpenHandle  =::GetProcAddress(hMod,"WlanOpenHandle");
        *(FARPROC*)&pfnCloseHandle =::GetProcAddress(hMod,"WlanCloseHandle");
        *(FARPROC*)&pfnEnumInterfaces=::GetProcAddress(hMod,"WlanEnumInterfaces");
        *(FARPROC*)&pfnGetNetworkList=::GetProcAddress(hMod,"WlanGetAvailableNetworkList");
        *(FARPROC*)&pfnSetProfile  =::GetProcAddress(hMod,"WlanSetProfile");
        *(FARPROC*)&pfnConnect     =::GetProcAddress(hMod,"WlanConnect");
        *(FARPROC*)&pfnFreeMemory  =::GetProcAddress(hMod,"WlanFreeMemory");
        if(!pfnOpenHandle||!pfnCloseHandle||!pfnEnumInterfaces||!pfnGetNetworkList||
           !pfnSetProfile||!pfnConnect||!pfnFreeMemory) return;
        DWORD dwNegotiated=0;
        if((*pfnOpenHandle)(2,NULL,&dwNegotiated,&hClient)!=ERROR_SUCCESS) hClient=NULL;   // 服务停→bOk()=FALSE
    }
    ~QWLAN_API(){
        if(hClient && pfnCloseHandle){ (*pfnCloseHandle)(hClient,NULL); hClient=NULL; }
        if(hMod){ ::FreeLibrary(hMod); hMod=NULL; }
    }
    BOOL bOk() const { return hClient!=NULL && pfnEnumInterfaces!=NULL; }
    // 首个 WLAN 接口 GUID（无接口 FALSE——无无线网卡等）
    BOOL FirstInterface(GUID& a_rGuid){
        if(!bOk()) return FALSE;
        PWLAN_INTERFACE_INFO_LIST pList=NULL;
        if((*pfnEnumInterfaces)(hClient,NULL,&pList)!=ERROR_SUCCESS || !pList) return FALSE;
        BOOL bFound=FALSE;
        if(pList->dwNumberOfItems>0){ a_rGuid=pList->InterfaceInfo[0].InterfaceGuid; bFound=TRUE; }
        if(pfnFreeMemory) pfnFreeMemory(pList);
        return bFound;
    }
};

// SSID 字节串→CString（按 UTF-8 解读；长度越界防御——DOT11_SSID 上限 32 字节）
static CString QtSsidToString(const DOT11_SSID& a_rSsid){
    if(a_rSsid.uSSIDLength==0 || a_rSsid.uSSIDLength>32) return CString();
    CStringA saTmp((LPCSTR)a_rSsid.ucSSID,a_rSsid.uSSIDLength);
    int cch=::MultiByteToWideChar(CP_UTF8,0,saTmp,saTmp.GetLength(),NULL,0);
    if(cch<=0) return CString();
    CString sRet;
    LPTSTR pszBuf=sRet.GetBuffer(cch);
    ::MultiByteToWideChar(CP_UTF8,0,saTmp,saTmp.GetLength(),pszBuf,cch);
    sRet.ReleaseBuffer(cch);
    return sRet;
}

// XML 五字符转义（& < > " '）
static CString QtXmlEscape(const CString& a_s){
    CString sRet;
    for(int i=0;i<a_s.GetLength();i++){
        switch(a_s[i]){
        case _T('&'):  sRet+=_T("&amp;");  break;
        case _T('<'):  sRet+=_T("&lt;");   break;
        case _T('>'):  sRet+=_T("&gt;");   break;
        case _T('\"'): sRet+=_T("&quot;"); break;
        case _T('\''): sRet+=_T("&apos;"); break;
        default:       sRet+=a_s[i];
        }
    }
    return sRet;
}

// SSID→档案名（亦 XML <name>）：纯 ASCII 可显字符→原文（XML 转义）；其余→UTF-8 字节十六
// 进制串（Windows 对非 ASCII SSID 档案名的规范形态，hex 名免 XML/保留字符歧义）
static CString QtSsidToProfileName(const CString& a_sSsid){
    BOOL bAscii=TRUE;
    for(int i=0;i<a_sSsid.GetLength();i++){
        if(a_sSsid[i]<0x20 || a_sSsid[i]>0x7E){ bAscii=FALSE; break; }
    }
    if(bAscii) return QtXmlEscape(a_sSsid);
    CStringA saUtf8;
    int cb=::WideCharToMultiByte(CP_UTF8,0,a_sSsid,a_sSsid.GetLength(),NULL,0,NULL,NULL);
    if(cb<=0) return _T("QtNet");                         // 编码失败兜底名（几乎不可达）
    LPSTR psz=saUtf8.GetBuffer(cb);
    ::WideCharToMultiByte(CP_UTF8,0,a_sSsid,a_sSsid.GetLength(),psz,cb,NULL,NULL);
    saUtf8.ReleaseBuffer(cb);
    CString sHex;
    for(int i=0;i<saUtf8.GetLength();i++) sHex.AppendFormat(_T("%02X"),(BYTE)saUtf8.GetAt(i));
    return sHex;
}

// 最小连接档案 XML（任务4）：WPA2PSK/AES/passPhrase 或开放网络。SSID 双写 hex+文本两形
//（hex 形为真连接目标，文本形供系统 UI 显示）；connectionMode=manual 不自动重连
static CString QtBuildWlanProfileXml(const CString& a_sSsid,BOOL a_bSecure,const CString& a_sKey){
    CStringA saUtf8;                                      // SSID 原 UTF-8 字节（hex <SSID> 用）
    int cb=::WideCharToMultiByte(CP_UTF8,0,a_sSsid,a_sSsid.GetLength(),NULL,0,NULL,NULL);
    if(cb>0){
        LPSTR psz=saUtf8.GetBuffer(cb);
        ::WideCharToMultiByte(CP_UTF8,0,a_sSsid,a_sSsid.GetLength(),psz,cb,NULL,NULL);
        saUtf8.ReleaseBuffer(cb);
    }
    CString sHex;
    for(int i=0;i<saUtf8.GetLength();i++) sHex.AppendFormat(_T("%02X"),(BYTE)saUtf8.GetAt(i));
    CString sName=QtSsidToProfileName(a_sSsid);
    CString sXml;
    if(a_bSecure){
        sXml.Format(_T("<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">")
            _T("<name>%s</name><SSIDConfig><SSID><hex>%s</hex><name>%s</name></SSID></SSIDConfig>")
            _T("<connectionType>ESS</connectionType><connectionMode>manual</connectionMode><MSM><security>")
            _T("<authEncryption><authentication>WPA2PSK</authentication><encryption>AES</encryption><useOneX>false</useOneX></authEncryption>")
            _T("<sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>%s</keyMaterial></sharedKey>")
            _T("</security></MSM></WLANProfile>"),
            (LPCTSTR)sName,(LPCTSTR)sHex,(LPCTSTR)QtXmlEscape(a_sSsid),(LPCTSTR)QtXmlEscape(a_sKey));
    }else{
        sXml.Format(_T("<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">")
            _T("<name>%s</name><SSIDConfig><SSID><hex>%s</hex><name>%s</name></SSID></SSIDConfig>")
            _T("<connectionType>ESS</connectionType><connectionMode>manual</connectionMode><MSM><security>")
            _T("<authEncryption><authentication>open</authentication><encryption>none</encryption><useOneX>false</useOneX></authEncryption>")
            _T("</security></MSM></WLANProfile>"),
            (LPCTSTR)sName,(LPCTSTR)sHex,(LPCTSTR)QtXmlEscape(a_sSsid));
    }
    return sXml;
}

BEGIN_MESSAGE_MAP(CWlanFlyoutWnd, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEACTIVATE()
    ON_WM_LBUTTONDOWN()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_TIMER()
    ON_WM_DESTROY()
END_MESSAGE_MAP()

CWlanFlyoutWnd::CWlanFlyoutWnd(){
    m_pOwner=NULL;
    m_bSvcOff=TRUE;
    m_iHoverRow=-1;
}

CWlanFlyoutWnd::~CWlanFlyoutWnd(){
    // wlanapi 绑定为枚举期栈上短持（EnumNetworks 内自释放），窗体无外链资源可漏
}

// 弹出窗体：锚点上方、水平居中对槽、越工作区收纳（同音量窗）。行数由先行的 EnumNetworks
// 定（空态固定高 96），>10 行加截断提示带
BOOL CWlanFlyoutWnd::Create(CSysAreaWnd* a_pOwner,CPoint a_pntAnchor){
    m_pOwner=a_pOwner;
    m_pntAnchor=a_pntAnchor;                             // 槽中心（屏幕坐标）：OnTimer 保持区用
    EnumNetworks();
    int iRows=(int)m_aNets.GetCount();
    BOOL bMore=(iRows>QT_WLANFLY_MAX_ROWS);
    if(iRows>QT_WLANFLY_MAX_ROWS) iRows=QT_WLANFLY_MAX_ROWS;
    int iH=QT_WLANFLY_PAD*2+iRows*QT_WLANFLY_ROW_H;
    if(iRows==0) iH=96;                                  // 空态：居中一行文案的固定高
    if(bMore) iH+=20;                                    // 截断提示带（+ 还有 N 个网络）
    CRect rcFly(a_pntAnchor.x-QT_WLANFLY_W/2,a_pntAnchor.y-iH,
                a_pntAnchor.x+QT_WLANFLY_W/2,a_pntAnchor.y);
    HMONITOR hMon=::MonitorFromPoint(a_pntAnchor,MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi={sizeof(mi)};
    if(::GetMonitorInfo(hMon,&mi)){
        if(rcFly.left<mi.rcWork.left) rcFly.OffsetRect(mi.rcWork.left-rcFly.left,0);
        if(rcFly.right>mi.rcWork.right) rcFly.OffsetRect(mi.rcWork.right-rcFly.right,0);
        if(rcFly.top<mi.rcWork.top) rcFly.OffsetRect(0,mi.rcWork.top-rcFly.top);   // 槽贴屏顶的极端防御
    }
    if(!CreateEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,_T("STATIC"),_T("QTWlanFlyout"),
        WS_POPUP|WS_BORDER|SS_NOTIFY,rcFly,a_pOwner,0)) return FALSE;
    ShowWindow(SW_SHOWNOACTIVATE);
    // 11pt 文本字体（界面新代码缺省；惰性建一次）
    if(!m_ftFly.GetSafeHandle()){
        NONCLIENTMETRICS ncm={0};
        ncm.cbSize=sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
        LOGFONT lf=ncm.lfMessageFont;
        CClientDC dc(this);
        lf.lfHeight=-MulDiv(11,dc.GetDeviceCaps(LOGPIXELSY),72);
        m_ftFly.CreateFontIndirect(&lf);
    }
    Invalidate(FALSE);
    SetTimer(QT_WLANFLY_TIMER,QT_WLANFLY_POLL_MS,NULL);
    return TRUE;
}

// 枚举周边热点（任务4）：跨进程无、纯本机 wlanapi。过滤 ad-hoc/不可连/隐藏（空 SSID），
// 同名 SSID 归并取最强（BSS 多播下同名多行），显示序=已连接置顶+信号降序
BOOL CWlanFlyoutWnd::EnumNetworks(){
    m_aNets.RemoveAll();
    m_bSvcOff=TRUE;                                      // 服务/接口不可用文案缺省，枚举成功才翻
    QWLAN_API api;
    GUID guidIf;
    if(!api.bOk() || !api.FirstInterface(guidIf)) return FALSE;
    PWLAN_AVAILABLE_NETWORK_LIST pList=NULL;
    if((*api.pfnGetNetworkList)(api.hClient,&guidIf,0,NULL,&pList)!=ERROR_SUCCESS || !pList) return FALSE;
    m_bSvcOff=FALSE;                                     // 服务在但无网络：走"未发现"空态
    for(DWORD dw=0;dw<pList->dwNumberOfItems;dw++){
        const WLAN_AVAILABLE_NETWORK& rNet=pList->Network[dw];
        if(rNet.dot11BssType==dot11_BSS_type_independent) continue;   // ad-hoc 不列
        if(!rNet.bNetworkConnectable) continue;                       // 系统判不可连
        CString sSsid=QtSsidToString(rNet.dot11Ssid);
        if(sSsid.IsEmpty()) continue;                                 // 隐藏网络（无 SSID）不列
        QT_WLAN_NET net;
        net.sSsid=sSsid;
        net.iQuality=(int)rNet.wlanSignalQuality;         // 8.1 SDK 字段名（新版文档作 uSignalQuality）
        net.bSecure=rNet.bSecurityEnabled;
        net.bHasProfile=(rNet.strProfileName[0]!=0)||(rNet.dwFlags&WLAN_AVAILABLE_NETWORK_HAS_PROFILE);
        net.bConnected=(rNet.dwFlags&WLAN_AVAILABLE_NETWORK_CONNECTED);
        int iFound=-1;                                   // 同名 SSID 归并：取信号最强，连接态取或
        for(int i=0;i<m_aNets.GetCount();i++){
            if(m_aNets[i].sSsid==sSsid){ iFound=i; break; }
        }
        if(iFound>=0){
            if(net.iQuality>m_aNets[iFound].iQuality) m_aNets[iFound]=net;
            else if(net.bConnected) m_aNets[iFound].bConnected=TRUE;
            continue;
        }
        m_aNets.Add(net);
    }
    (*api.pfnFreeMemory)(pList);
    // 显示序：已连接置顶，其余信号降序（选择排序，n≤数十）
    for(int i=0;i<m_aNets.GetCount()-1;i++){
        int iBest=i;
        for(int j=i+1;j<m_aNets.GetCount();j++){
            int iRankJ=(m_aNets[j].bConnected?1000:0)+m_aNets[j].iQuality;
            int iRankB=(m_aNets[iBest].bConnected?1000:0)+m_aNets[iBest].iQuality;
            if(iRankJ>iRankB) iBest=j;
        }
        if(iBest!=i){
            QT_WLAN_NET netTmp=m_aNets[i];
            m_aNets[i]=m_aNets[iBest];
            m_aNets[iBest]=netTmp;
        }
    }
    return TRUE;
}

int CWlanFlyoutWnd::OnMouseActivate(CWnd*,UINT,UINT){
    return MA_NOACTIVATE;                                // 弹出窗不抢焦点（任务栏语义）
}

BOOL CWlanFlyoutWnd::OnEraseBkgnd(CDC* pDC){
    CRect rc;
    GetClientRect(&rc);
    pDC->FillSolidRect(rc,QtSysAreaBkColor());           // 底色与系统区带同源
    return TRUE;
}

void CWlanFlyoutWnd::OnPaint(){
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    dc.FillSolidRect(rc,QtSysAreaBkColor());             // 覆写式整幅成画（同音量窗）
    const COLORREF crText=(g_eQtTheme==QT_THEME_DARK)?RGB(222,226,234):RGB(0,0,0);
    const COLORREF crDim=(g_eQtTheme==QT_THEME_DARK)?RGB(150,156,172):RGB(130,135,148);
    const COLORREF crAccent=RGB(0,120,215);              // Win10 强调色（已连接选择态整行/常态点亮信号柱）
    const COLORREF crHover=(g_eQtTheme==QT_THEME_DARK)?RGB(58,64,82):RGB(238,242,248);    // 行悬停底（v1.0.91；原已连接淡底色转任）
    const COLORREF crBarDim=(g_eQtTheme==QT_THEME_DARK)?RGB(96,102,118):RGB(205,209,216);  // 常态熄灭信号柱
    CFont* pOld=dc.SelectObject(&m_ftFly);
    dc.SetBkMode(TRANSPARENT);
    int iShown=(int)m_aNets.GetCount();
    BOOL bMore=(iShown>QT_WLANFLY_MAX_ROWS);
    if(iShown>QT_WLANFLY_MAX_ROWS) iShown=QT_WLANFLY_MAX_ROWS;
    if(iShown==0){                                       // 空态：服务不可用/未发现无线网络
        dc.SetTextColor(crDim);
        CString sEmpty=QtLS(m_bSvcOff?QT_TXT_WLAN_SVC_OFF:QT_TXT_WLAN_NONE);
        CRect rcTxt=rc;
        dc.DrawText(sEmpty,&rcTxt,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        dc.SelectObject(pOld);
        return;
    }
    for(int i=0;i<iShown;i++){
        const QT_WLAN_NET& rNet=m_aNets[i];
        int iY=QT_WLANFLY_PAD+i*QT_WLANFLY_ROW_H;
        if(rNet.bConnected){                               // 已连接=选择态（v1.0.91）：强调色整行+白字系；悬停换亮一档
            dc.FillSolidRect(0,iY,rc.Width(),QT_WLANFLY_ROW_H,
                (i==m_iHoverRow)?RGB(27,143,255):crAccent);
            DrawSignalBars(&dc,CRect(10,iY+6,26,iY+22),rNet.iQuality,RGB(255,255,255),RGB(128,170,230));
            dc.SetTextColor(RGB(255,255,255));
        }else{
            if(i==m_iHoverRow) dc.FillSolidRect(0,iY,rc.Width(),QT_WLANFLY_ROW_H,crHover);
            DrawSignalBars(&dc,CRect(10,iY+6,26,iY+22),rNet.iQuality,RGB(0,120,215),crBarDim);
            dc.SetTextColor(crText);
        }
        CRect rcSsid(32,iY,rc.right-92,iY+QT_WLANFLY_ROW_H);   // 右侧留位：已连接标记+锁形
        dc.DrawText(rNet.sSsid,&rcSsid,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
        if(rNet.bConnected){
            CRect rcConn(rc.right-88,iY,rc.right-24,iY+QT_WLANFLY_ROW_H);
            dc.DrawText(QtLS(QT_TXT_WLAN_CONNECTED),&rcConn,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
        }
        if(rNet.bSecure) DrawLockGlyph(&dc,CRect(rc.right-20,iY+7,rc.right-6,iY+21),
            rNet.bConnected?RGB(255,255,255):QtSysAreaGlyphColor());
    }
    if(bMore){                                           // 截断提示带（不可点击）
        dc.SetTextColor(crDim);
        CString sMore;
        sMore.Format(QtLS(QT_TXT_WLAN_MORE),(int)m_aNets.GetCount()-QT_WLANFLY_MAX_ROWS);
        CRect rcMore(10,QT_WLANFLY_PAD+iShown*QT_WLANFLY_ROW_H,rc.right-10,QT_WLANFLY_PAD+iShown*QT_WLANFLY_ROW_H+20);
        dc.DrawText(sMore,&rcMore,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    }
    dc.SelectObject(pOld);
}

// 信号条：5 根柱（宽 2 间隔 1，高 4..16 递增），点亮根数=质量五档（(q+19)/20 向上取整档）。
// 点亮/熄灭柱色由调用侧传入（v1.0.91）：常态=强调色+主题灰，已连接选择态=白+浅蓝
void CWlanFlyoutWnd::DrawSignalBars(CDC* a_pDC,CRect a_rc,int a_iQuality,COLORREF a_crLit,COLORREF a_crDim){
    int iLit=(a_iQuality+19)/20;
    if(iLit>5) iLit=5;
    for(int i=0;i<5;i++){
        int iH=4+i*3;
        a_pDC->FillSolidRect(a_rc.left+i*3,a_rc.bottom-iH,2,iH,(i<iLit)?a_crLit:a_crDim);
    }
}

// 锁形（自绘，无资源依赖）：方体 Rectangle+空刷描边，Arc 画上半弧梁；颜色由调用侧传入（v1.0.91）
void CWlanFlyoutWnd::DrawLockGlyph(CDC* a_pDC,CRect a_rc,COLORREF a_crGlyph){
    CPen penGlyph(PS_SOLID,1,a_crGlyph);
    CPen* pOldPen=a_pDC->SelectObject(&penGlyph);
    CBrush* pOldBrush=(CBrush*)a_pDC->SelectStockObject(NULL_BRUSH);
    CRect rcBody(a_rc.left+3,a_rc.top+5,a_rc.right-3,a_rc.bottom);
    a_pDC->Rectangle(rcBody);
    a_pDC->Arc(a_rc.left+5,a_rc.top,a_rc.right-5,a_rc.top+12,
               a_rc.left+5,a_rc.top+6,a_rc.right-5,a_rc.top+6);   // 左中点→右中点逆时针=走上弧
    a_pDC->SelectObject(pOldPen);
    a_pDC->SelectObject(pOldBrush);
}

// 行点击=连接：拷贝行数据→毁列表窗→经属主连接（先收窗再连，密钥框/连接不被列表盖住）。
// 已连接行/空态/截断带点击不动作（窗体自会由轮询收）
void CWlanFlyoutWnd::OnLButtonDown(UINT nFlags,CPoint point){
    UNREFERENCED_PARAMETER(nFlags);
    int iShown=(int)m_aNets.GetCount();
    if(iShown>QT_WLANFLY_MAX_ROWS) iShown=QT_WLANFLY_MAX_ROWS;
    int iRow=(point.y-QT_WLANFLY_PAD)/QT_WLANFLY_ROW_H;
    if(iRow<0 || iRow>=iShown) return;
    QT_WLAN_NET net=m_aNets[iRow];
    CSysAreaWnd* pOwner=m_pOwner;
    DestroyWindow();
    if(pOwner && !net.bConnected) pOwner->ConnectWlanNetwork(net.sSsid,net.bSecure,net.bHasProfile);
}

// 行悬停高亮（v1.0.91）：变才重绘；悬停行=列表行（截断带/上下留白不悬停）。TME_LEAVE 每次
// 移动重武装（同月历），离窗由 OnMouseLeave 清
void CWlanFlyoutWnd::OnMouseMove(UINT nFlags,CPoint point){
    UNREFERENCED_PARAMETER(nFlags);
    TRACKMOUSEEVENT tme={0};
    tme.cbSize=sizeof(tme);
    tme.dwFlags=TME_LEAVE;
    tme.hwndTrack=m_hWnd;
    ::TrackMouseEvent(&tme);
    int iRow=-1;
    if(point.y>=QT_WLANFLY_PAD){
        int iTest=(point.y-QT_WLANFLY_PAD)/QT_WLANFLY_ROW_H;
        int iShown=(int)m_aNets.GetCount();
        if(iShown>QT_WLANFLY_MAX_ROWS) iShown=QT_WLANFLY_MAX_ROWS;
        if(iTest<iShown) iRow=iTest;
    }
    if(iRow!=m_iHoverRow){
        m_iHoverRow=iRow;
        Invalidate(FALSE);
    }
}

// 离窗清悬停（NOACTIVATE 窗收不到失活通知，显式 TME_LEAVE 武装，同月历）
void CWlanFlyoutWnd::OnMouseLeave(){
    if(m_iHoverRow!=-1){
        m_iHoverRow=-1;
        Invalidate(FALSE);
    }
}

// 自关闭轮询（同音量窗口径）：任意鼠标键按下且实光标本窗与槽保持区外→收。
// 槽中心±12/±24 保持区：槽位左键是弹/收 toggle，先收会把"收"变"重开"（闪烁，2026.10.31 实测同款）
void CWlanFlyoutWnd::OnTimer(UINT_PTR nIDEvent){
    if(nIDEvent!=QT_WLANFLY_TIMER){ CWnd::OnTimer(nIDEvent); return; }
    CPoint pnt;
    ::GetCursorPos(&pnt);
    CRect rc;
    GetWindowRect(&rc);
    CRect rcSlotKeep(m_pntAnchor.x-12,m_pntAnchor.y-24,m_pntAnchor.x+12,m_pntAnchor.y+24);
    if(!rc.PtInRect(pnt) && !rcSlotKeep.PtInRect(pnt) &&
        ((::GetAsyncKeyState(VK_LBUTTON)&0x8000)||(::GetAsyncKeyState(VK_RBUTTON)&0x8000))){
        DestroyWindow();
        return;
    }
}

void CWlanFlyoutWnd::OnDestroy(){
    CWnd::OnDestroy();
    KillTimer(QT_WLANFLY_TIMER);
}

// 无线网槽单击：弹/收热点列表窗（任务4；与扬声器槽一致的点按切换交互）。锚点取无线网
// 槽图标中心（几何同源 CalcLayout，非实时光标——点击必在槽上，且合成测试可复现）
void CSysAreaWnd::ShowWlanFlyout(){
    if(m_wndWlanFlyout.GetSafeHwnd()){ m_wndWlanFlyout.DestroyWindow(); return; }   // 已开：收
    CRect rc;
    GetClientRect(&rc);
    int iCap=0,iChevX,iPowX,iNetX,iVolX;
    CalcLayout(iCap,iChevX,iPowX,iNetX,iVolX);
    if(iNetX<0) return;                                  // 槽缺席（命中已判在场，防御）
    CPoint pntAnchor(iNetX+QT_SYSAREA_ICON_W/2,(rc.Height()-16)/2+8);
    ClientToScreen(&pntAnchor);
    m_wndWlanFlyout.Create(this,pntAnchor);              // 失败仅无窗，下拍可重点
}

// 热点连接（任务4，列表窗已收后执行）：有档案直连；无档案且加密→CInputBox 收密钥→落最小
// WPA2PSK 档案→连。开放网络无档案也建档案（profile 模式连接需档案名承载 SSID）。档案先按
// 用户域落（WLAN_PROFILE_USER 免提权写全机域），被拒再回退全机域。WLAN 服务此刻掉线属
// 极小概率：静默返回（列表开窗时空态已提示，不二次惊扰）
void CSysAreaWnd::ConnectWlanNetwork(const CString& a_sSsid,BOOL a_bSecure,BOOL a_bHasProfile){
    if(a_sSsid.IsEmpty()) return;
    CString sKey;
    if(!a_bHasProfile && a_bSecure){
        CInputBox dlg(a_sSsid,QtLS(QT_TXT_WLAN_PSK_TITLE),&sKey,m_pOwner);
        if(dlg.DoModal()!=IDOK) return;                  // 取消=放弃连接
        sKey.Trim();
        if(sKey.IsEmpty()){
            AfxMessageBox(QtLS(QT_TXT_WLAN_PSK_EMPTY),MB_OK|MB_ICONINFORMATION);
            return;
        }
    }
    QWLAN_API api;
    GUID guidIf;
    if(!api.bOk() || !api.FirstInterface(guidIf)) return;
    if(!a_bHasProfile){
        CString sXml=QtBuildWlanProfileXml(a_sSsid,a_bSecure,sKey);
        DWORD dwReason=0;
        DWORD dwRc=(*api.pfnSetProfile)(api.hClient,&guidIf,WLAN_PROFILE_USER,sXml,NULL,TRUE,NULL,&dwReason);
        if(dwRc!=ERROR_SUCCESS)
            dwRc=(*api.pfnSetProfile)(api.hClient,&guidIf,0,sXml,NULL,TRUE,NULL,&dwReason);   // 回退全机域
        if(dwRc!=ERROR_SUCCESS) return;                  // 档案落盘失败（密钥错等）：放弃本次
    }
    WLAN_CONNECTION_PARAMETERS wcp;                      // 8.1 SDK 字段名：strProfile/pDot11Ssid/dot11BssType（新版文档异名）
    ZeroMemory(&wcp,sizeof(wcp));
    wcp.wlanConnectionMode=wlan_connection_mode_profile;
    wcp.strProfile=(LPCTSTR)QtSsidToProfileName(a_sSsid);   // 与 XML <name> 同源
    wcp.pDot11Ssid=NULL;                                 // profile 模式：SSID 由档案承载
    wcp.pDesiredBssidList=NULL;
    wcp.dot11BssType=dot11_BSS_type_any;
    wcp.dwFlags=0;
    (*api.pfnConnect)(api.hClient,&guidIf,&wcp,NULL);
}

#endif // _WIN64

// 折叠托盘溢出窗在场探测（任务6 2026.11.03）：该窗属 explorer，与 m_hChevron 链无关，
// 在场期间贴边收缩须豁免——光标移向它必然离开主窗保持区，轮询/LEAVE 收缩先藏主窗会
// 经 CloseSysPopups 把它连带收走（托盘图标点不到=缺陷②）。FindWindow+可见性直查，
// 无实例状态零开销（m_wndSysArea 句柄未建时同样安全），static 供 m_wndSysArea 实例调用。
// 原位于 x64 段内致 Win32 链接 LNK2001，移出至公共区（纯 Win32 实现与位深无关，v1.0.172）
// 原 v1.0.96 为 FindWindow+可见性直查；v1.0.203 改经 QtTrayOverflowWnd 单一事实源（遮挡检测
// 跳过/置顶维护让位/沉窗同源，类名只此一处）
BOOL CSysAreaWnd::IsTrayOverflowOpen(){
    return QtTrayOverflowWnd()!=NULL;
}

// ==================== 时钟区月历浮窗（v1.0.90）2026.11.01 ====================
// 自绘月历（仿 Win10/11 托盘日历审美）：头部‹ 2026年11月 ›+星期列头+6×7 日格（邻月补位
// 暗灰/今日强调色圆角块反白/悬停浅色圆角）+底栏「今天」钮。NOACTIVATE 弹出不抢焦点，
// 外部按下 100ms 轮询收窗（保持区=时钟槽，toggle 语义同扬声器/无线网槽先例）。置于公共区：
// 纯 GDI+SYSTEMTIME 计算，无跨位深依赖，Win32 构建同样可用

// 公历星期（Sakamoto 算法，0=周日；纯整数无年代界限，避免 CTime 3000 年域限制）
static int QtDayOfWeek(int a_iYear,int a_iMonth,int a_iDay){
    static const int aT[12]={0,3,2,5,0,3,5,1,4,6,2,4};
    if(a_iMonth<3) a_iYear--;
    return (a_iYear+a_iYear/4-a_iYear/100+a_iYear/400+aT[a_iMonth-1]+a_iDay)%7;
}

// 月天数（闰年二月 29）
static int QtDaysInMonth(int a_iYear,int a_iMonth){
    static const int aDays[12]={31,28,31,30,31,30,31,31,30,31,30,31};
    if(a_iMonth==2 && ((a_iYear%4==0 && a_iYear%100!=0)||a_iYear%400==0)) return 29;
    return aDays[a_iMonth-1];
}

// ==================== 日格 Tooltip 弹出窗（v1.0.172 2026.12.01）====================

BEGIN_MESSAGE_MAP(CQtCalTipWnd, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEACTIVATE()
    ON_WM_NCHITTEST()
END_MESSAGE_MAP()

CQtCalTipWnd::CQtCalTipWnd(){
    m_hFont=NULL;
}

CQtCalTipWnd::~CQtCalTipWnd(){
    // 常规路径：owner（月历）销毁时系统已连带销毁本窗；此处仅防御性兜底
    if(GetSafeHwnd()) DestroyWindow();
}

int CQtCalTipWnd::OnMouseActivate(CWnd*,UINT,UINT){
    return MA_NOACTIVATE;                                  // 提示窗不抢焦点
}

LRESULT CQtCalTipWnd::OnNcHitTest(CPoint){
    return HTTRANSPARENT;                                  // 点击穿透：鼠标消息归下层月历窗
}

BOOL CQtCalTipWnd::OnEraseBkgnd(CDC* pDC){
    CRect rc;
    GetClientRect(&rc);
    pDC->FillSolidRect(rc,QtSysAreaBkColor());
    return TRUE;
}

void CQtCalTipWnd::HideTip(){
    if(GetSafeHwnd() && IsWindowVisible()) ShowWindow(SW_HIDE);
}

// 量文定尺→建窗（惰性一次）→定位（月历左侧优先，放不下→右侧→上方，均夹取工作区）→显示。
// 度量与 OnPaint 同字体同格式（DT_WORDBREAK|DT_NOPREFIX），尺寸一致不裁字
BOOL CQtCalTipWnd::ShowTip(HWND a_hOwner,HFONT a_hFont,LPCTSTR a_szText,CRect a_rcCell,CRect a_rcFly){
    m_aLines.RemoveAll();
    m_hFont=a_hFont;
    CString sAll(a_szText);
    int iPos=0;
    while(iPos<=sAll.GetLength()){                        // 按 \n 拆段（末尾空段亦保留，防御）
        int iNl=sAll.Find(_T('\n'),iPos);
        if(iNl<0){ m_aLines.Add(sAll.Mid(iPos)); break; }
        m_aLines.Add(sAll.Mid(iPos,iNl-iPos));
        iPos=iNl+1;
    }
    int iTextW=0,iTextH=0;
    CWindowDC dc(NULL);                                    // 屏幕墙度量
    CFont* pOld=NULL;
    if(m_hFont) pOld=dc.SelectObject(CFont::FromHandle(m_hFont));
    for(int i=0;i<m_aLines.GetSize();i++){
        CRect rcMe(0,0,QT_CALFLY_TIP_MAX_W,0);
        dc.DrawText(m_aLines[i],&rcMe,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
        iTextW=max(iTextW,rcMe.Width());
        iTextH+=rcMe.Height();
    }
    if(pOld) dc.SelectObject(pOld);
    const int iW=iTextW+16,iH=iTextH+12;
    if(!GetSafeHwnd()){
        CWnd* pOwner=(a_hOwner && ::IsWindow(a_hOwner))?CWnd::FromHandle(a_hOwner):NULL;
        if(!CreateEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,_T("STATIC"),_T("QTCalTip"),
            WS_POPUP,CRect(0,0,iW,iH),pOwner,0)) return FALSE;
    }
    MONITORINFO mi={sizeof(mi)};
    HMONITOR hMon=::MonitorFromRect(a_rcFly,MONITOR_DEFAULTTONEAREST);
    CRect rcWork(0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN));
    if(::GetMonitorInfo(hMon,&mi)) rcWork=mi.rcWork;
    int iX=a_rcFly.left-4-iW;
    int iY=a_rcCell.top;
    if(iX<rcWork.left) iX=a_rcFly.right+4;                 // 左侧放不下→右侧
    if(iX+iW>rcWork.right){                                // 右侧也放不下→月历上方、右缘对齐
        iX=a_rcFly.right-iW;
        iY=a_rcFly.top-4-iH;
    }
    if(iY+iH>rcWork.bottom) iY=rcWork.bottom-iH;           // 兜底夹取工作区（极端小屏）
    if(iY<rcWork.top) iY=rcWork.top;
    if(iX<rcWork.left) iX=rcWork.left;
    SetWindowPos(&wndTopMost,iX,iY,iW,iH,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    Invalidate(FALSE);
    return TRUE;
}

// 整幅自绘：主题底+1px 细边框+逐段绘制（首行强调色/事件行「·」暗色/其余正文色）
void CQtCalTipWnd::OnPaint(){
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    dc.FillSolidRect(rc,QtSysAreaBkColor());
    const COLORREF crBorder=(g_eQtTheme==QT_THEME_DARK)?RGB(70,76,96):RGB(173,178,190);
    const COLORREF crText=(g_eQtTheme==QT_THEME_DARK)?RGB(222,226,234):RGB(0,0,0);
    const COLORREF crDim=(g_eQtTheme==QT_THEME_DARK)?RGB(150,156,172):RGB(130,135,148);
    const COLORREF crAccent=RGB(0,120,215);                // 与月历今日块同强调色
    CPen penB(PS_SOLID,1,crBorder);
    CPen* pOldPen=dc.SelectObject(&penB);
    CBrush* pOldBrush=(CBrush*)dc.SelectStockObject(NULL_BRUSH);
    dc.Rectangle(&rc);
    dc.SelectObject(pOldPen);
    dc.SelectObject(pOldBrush);
    CFont* pOld=NULL;
    if(m_hFont) pOld=dc.SelectObject(CFont::FromHandle(m_hFont));
    dc.SetBkMode(TRANSPARENT);
    int iY=rc.top+6;
    for(int i=0;i<m_aLines.GetSize();i++){
        const CString& sLine=m_aLines[i];
        // 先量后绘（与 ShowTip 同字体同格式）：DrawText 无 DT_NOCLIP 时裁剪到矩形——零高矩形会把整行裁空
        // （v1.0.173 修「提示窗空白」）；且非 DT_CALCRECT 的 DrawText 不改写矩形，Height() 恒 0 会让各行叠在同一基线
        CRect rcMe(0,0,QT_CALFLY_TIP_MAX_W,0);
        dc.DrawText(sLine,&rcMe,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
        CRect rcLine(rc.left+8,iY,rc.left+8+QT_CALFLY_TIP_MAX_W,iY+rcMe.Height());
        dc.SetTextColor((i==0)?crAccent:((sLine.GetLength()>0 && sLine[0]==_T('·'))?crDim:crText));
        dc.DrawText(sLine,&rcLine,DT_WORDBREAK|DT_NOPREFIX);
        iY+=rcMe.Height();
    }
    dc.SelectObject(pOld);
}

BEGIN_MESSAGE_MAP(CCalFlyoutWnd, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEACTIVATE()
    ON_WM_LBUTTONDOWN()
    ON_WM_RBUTTONUP()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_TIMER()
    ON_WM_DESTROY()
END_MESSAGE_MAP()

CCalFlyoutWnd::CCalFlyoutWnd(){
    m_pOwner=NULL;
    m_rcSlot.SetRectEmpty();
    m_iDispYear=0;
    m_iDispMonth=1;
    m_iHoverDay=-1;
    m_iHoverBtn=0;
    m_iTipCell=-1;
    m_bTipShown=FALSE;
    m_bSchedUiOpen=FALSE;
}

CCalFlyoutWnd::~CCalFlyoutWnd(){
    // 无外链资源：字体随 CFont 析构、定时器随 OnDestroy 停（窗口在场时 ~CWnd 自会 DestroyWindow）
}

// 弹出窗体：置于时钟槽上方——右缘对齐槽右-8（与时钟文字右对齐边距同源）、底贴槽顶，
// 越工作区边界左右/上收纳（同音量/热点窗）。a_rcSlot 兼作 OnTimer 弹/收 toggle 保持区
BOOL CCalFlyoutWnd::Create(CSysAreaWnd* a_pOwner,CRect a_rcSlot){
    m_pOwner=a_pOwner;
    m_rcSlot=a_rcSlot;
    SYSTEMTIME st;
    ::GetLocalTime(&st);
    m_iDispYear=st.wYear;                                  // 打开即当月
    m_iDispMonth=st.wMonth;
    m_iHoverDay=-1;
    m_iHoverBtn=0;
    m_iTipCell=-1;
    m_bTipShown=FALSE;
    CRect rcFly(a_rcSlot.right-8-QT_CALFLY_W,a_rcSlot.top-QT_CALFLY_H,a_rcSlot.right-8,a_rcSlot.top);
    HMONITOR hMon=::MonitorFromPoint(a_rcSlot.CenterPoint(),MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi={sizeof(mi)};
    if(::GetMonitorInfo(hMon,&mi)){
        if(rcFly.left<mi.rcWork.left) rcFly.OffsetRect(mi.rcWork.left-rcFly.left,0);
        if(rcFly.right>mi.rcWork.right) rcFly.OffsetRect(mi.rcWork.right-rcFly.right,0);
        if(rcFly.top<mi.rcWork.top) rcFly.OffsetRect(0,mi.rcWork.top-rcFly.top);   // 槽贴屏顶的极端防御
    }
    if(!CreateEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,_T("STATIC"),_T("QTCalFlyout"),
        WS_POPUP|WS_BORDER|SS_NOTIFY,rcFly,a_pOwner,0)) return FALSE;
    ShowWindow(SW_SHOWNOACTIVATE);
    // 11pt 文本字体（界面新代码缺省；惰性建一次）+ 8pt 红字计数徽标（v1.0.178 需求1）
    if(!m_ftFly.GetSafeHandle()){
        NONCLIENTMETRICS ncm={0};
        ncm.cbSize=sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
        LOGFONT lf=ncm.lfMessageFont;
        CClientDC dc(this);
        lf.lfHeight=-MulDiv(11,dc.GetDeviceCaps(LOGPIXELSY),72);
        m_ftFly.CreateFontIndirect(&lf);
        LOGFONT lfB=lf;
        lfB.lfHeight=-MulDiv(8,dc.GetDeviceCaps(LOGPIXELSY),72);
        m_ftBadge.CreateFontIndirect(&lfB);
        LOGFONT lfL=lf;
        lfL.lfHeight=-MulDiv(75,dc.GetDeviceCaps(LOGPIXELSY),720);   // 7.5pt 农历小字（v1.0.182）
        m_ftLunar.CreateFontIndirect(&lfL);
    }
    Invalidate(FALSE);
    SetTimer(QT_CALFLY_TIMER,QT_CALFLY_POLL_MS,NULL);
    return TRUE;
}

int CCalFlyoutWnd::OnMouseActivate(CWnd*,UINT,UINT){
    return MA_NOACTIVATE;                                  // 弹出窗不抢焦点（任务栏语义）
}

BOOL CCalFlyoutWnd::OnEraseBkgnd(CDC* pDC){
    CRect rc;
    GetClientRect(&rc);
    pDC->FillSolidRect(rc,QtSysAreaBkColor());             // 底色与系统区带同源
    return TRUE;
}

// 翻月钮：悬停浅底圆角方块+两段折线箭头 ‹/›（字形色随主题，悬停点亮强调色）
void CCalFlyoutWnd::DrawNavGlyph(CDC* a_pDC,CRect a_rc,BOOL a_bPrev,BOOL a_bHover){
    const COLORREF crHover=(g_eQtTheme==QT_THEME_DARK)?RGB(58,64,82):RGB(238,242,248);
    if(a_bHover){
        CPen penH(PS_SOLID,1,crHover);
        CBrush brH(crHover);
        CPen* pOldPen=a_pDC->SelectObject(&penH);
        CBrush* pOldBrush=a_pDC->SelectObject(&brH);
        a_pDC->RoundRect(a_rc,CPoint(6,6));
        a_pDC->SelectObject(pOldPen);
        a_pDC->SelectObject(pOldBrush);
    }
    CPen penGlyph(PS_SOLID,2,a_bHover?RGB(0,120,215):QtSysAreaGlyphColor());
    CPen* pOldPen=a_pDC->SelectObject(&penGlyph);
    int iCx=a_rc.CenterPoint().x,iCy=a_rc.CenterPoint().y;
    if(a_bPrev){
        a_pDC->MoveTo(iCx+3,iCy-5);
        a_pDC->LineTo(iCx-3,iCy);
        a_pDC->LineTo(iCx+3,iCy+5);
    }else{
        a_pDC->MoveTo(iCx-3,iCy-5);
        a_pDC->LineTo(iCx+3,iCy);
        a_pDC->LineTo(iCx-3,iCy+5);
    }
    a_pDC->SelectObject(pOldPen);
}

// 月历整幅绘制：内存双缓冲一次成画（头部/星期列头/42 日格/底栏），配色全随主题内联三目
void CCalFlyoutWnd::OnPaint(){
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    CDC dcMem;
    CBitmap bmpMem;
    CDC* pDraw=&dc;                                        // 兼容位图失败退化直绘（248×288 概率极低）
    CBitmap* pbmpOld=NULL;
    if(dcMem.CreateCompatibleDC(&dc) && bmpMem.CreateCompatibleBitmap(&dc,rc.Width(),rc.Height())){
        pbmpOld=dcMem.SelectObject(&bmpMem);
        if(pbmpOld) pDraw=&dcMem;
    }
    const COLORREF crText=(g_eQtTheme==QT_THEME_DARK)?RGB(222,226,234):RGB(0,0,0);
    const COLORREF crDim=(g_eQtTheme==QT_THEME_DARK)?RGB(150,156,172):RGB(130,135,148);
    const COLORREF crAccent=RGB(0,120,215);                // Win10 强调色（今日块/悬停点亮，同音量/热点窗）
    const COLORREF crHover=(g_eQtTheme==QT_THEME_DARK)?RGB(58,64,82):RGB(238,242,248);   // 悬停浅底（同热点已连接行底）
    const COLORREF crSep=(g_eQtTheme==QT_THEME_DARK)?RGB(58,64,82):RGB(233,236,241);     // 底栏细分隔线
    pDraw->FillSolidRect(rc,QtSysAreaBkColor());
    CFont* pOld=pDraw->SelectObject(&m_ftFly);
    pDraw->SetBkMode(TRANSPARENT);
    // 头部：月份图串随语言（zh=yyyy'年'M'月' / en=MMMM yyyy，invariant 保英文月名）
    SYSTEMTIME stDisp={0};
    stDisp.wYear=(WORD)m_iDispYear;
    stDisp.wMonth=(WORD)m_iDispMonth;
    stDisp.wDay=1;
    TCHAR szHead[64]={0};
    ::GetDateFormatW((g_eQtLang==QT_LANG_EN)?LOCALE_INVARIANT:LOCALE_USER_DEFAULT,0,&stDisp,
        (g_eQtLang==QT_LANG_EN)?_T("MMMM yyyy"):_T("yyyy'年'M'月'"),szHead,64);
    pDraw->SetTextColor(crText);
    CRect rcHead(0,4,rc.right,36);
    pDraw->DrawText(szHead,&rcHead,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    DrawNavGlyph(pDraw,NavRect(TRUE),TRUE,(m_iHoverBtn==1));
    DrawNavGlyph(pDraw,NavRect(FALSE),FALSE,(m_iHoverBtn==2));
    // 星期列头（日..六，双语，周日始——与 QT_TXT_WDAY 枚举序一致）
    pDraw->SetTextColor(crDim);
    for(int iCol=0;iCol<7;iCol++){
        CRect rcW(12+iCol*QT_CALFLY_CELL,36,12+(iCol+1)*QT_CALFLY_CELL,60);
        pDraw->DrawText(QtLS((QT_TXT)(QT_TXT_CAL_WDAY_SUN+iCol)),&rcW,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }
    // 6×7 日格：1 号前补上月尾、月末补下月头（暗灰），当月正常色，今日=强调色实心圆角块+反白
    int iLead=QtDayOfWeek(m_iDispYear,m_iDispMonth,1);
    int iDim=QtDaysInMonth(m_iDispYear,m_iDispMonth);
    int iDimPrev=QtDaysInMonth((m_iDispMonth==1)?m_iDispYear-1:m_iDispYear,(m_iDispMonth==1)?12:m_iDispMonth-1);
    SYSTEMTIME stNow;
    ::GetLocalTime(&stNow);
    for(int iCell=0;iCell<42;iCell++){
        int iRow=iCell/7,iCol=iCell%7;
        CRect rcDay(12+iCol*QT_CALFLY_CELL,60+iRow*QT_CALFLY_CELL,12+(iCol+1)*QT_CALFLY_CELL,60+(iRow+1)*QT_CALFLY_CELL);
        int iDay=iCell-iLead+1;
        BOOL bIn=(iDay>=1 && iDay<=iDim);
        if(!bIn) iDay=(iDay<1)?(iDimPrev+iDay):(iDay-iDim);   // 邻月补位：负=上月尾、超=下月头
        BOOL bToday=(bIn && m_iDispYear==(int)stNow.wYear && m_iDispMonth==(int)stNow.wMonth && iDay==(int)stNow.wDay);
        CPen penCell(PS_SOLID,1,bToday?crAccent:crHover);
        CBrush brCell(bToday?crAccent:crHover);
        CPen* pOldPen=pDraw->SelectObject(&penCell);
        CBrush* pOldBrush=pDraw->SelectObject(&brCell);
        if(bToday || (bIn && m_iHoverDay==iCell)){         // 今日块/当月悬停块（圆角 9）
            CRect rcBlock(rcDay.left+2,rcDay.top+2,rcDay.right-2,rcDay.bottom-2);
            pDraw->RoundRect(rcBlock,CPoint(9,9));
            pDraw->SetTextColor(bToday?RGB(255,255,255):crText);
        }else{
            pDraw->SetTextColor(bIn?crText:crDim);
        }
        pDraw->SelectObject(pOldPen);
        pDraw->SelectObject(pOldBrush);
        CString sDay;
        sDay.Format(_T("%d"),iDay);
        // v1.0.182 需求2：日格双行——上行公历大字（格上 60%），下行农历小字（优先级：节气>农历节日>公历节日>农历日；
        // 邻月补位格照绘暗灰不夺目；节气/节日改强调色。单行缺省路径（表外年份/无农历）沿用居中）
        int iLY=0,iLM=0,iLD=0;
        CellToDate(iCell,&iLY,&iLM,&iLD);
        BOOL bLeap=FALSE;
        QT_LUNAR_DATE ld;
        ZeroMemory(&ld,sizeof(ld));
        BOOL bHasLunar=QtLunarLookup(iLY,iLM,iLD,&ld);
        CString sSub;
        int iTerm=QtSolarTermLookup(iLY,iLM,iLD);
        LPCTSTR szFest=QtLunarFestivalName(ld.iMonth,ld.bLeap,ld.iDay,iLM,iLD,iLY);
        COLORREF crSub=(g_eQtTheme==QT_THEME_DARK)?RGB(255,214,90):RGB(200,120,0);   // 节气/节日小字暖色（暗主题金字/亮主题赭黄）
        if(iTerm>=0){                                      // 节气最高优先（用户口径：优先显示节日或节气）
            sSub=QtSolarTermName(iTerm); crSub=crAccent;
        }else if(bHasLunar && szFest[0]){                  // 农历节日（春节/元宵/端午/七夕/中秋/重阳/腊八/除夕）
            sSub=szFest; crSub=crAccent;
        }else if(szFest[0]){                               // 公历节日（元旦/劳动/国庆等）
            sSub=szFest; crSub=crAccent;
        }else if(bHasLunar){                               // 平日=农历日名（初一..三十）
            sSub=QtLunarDayName(ld.iDay);
        }
        if(sSub.IsEmpty()){                                // 表外兜底：单行居中（1601~1900 农历表外年份）
            pDraw->DrawText(sDay,&rcDay,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        }else{
            const int iH=rcDay.Height();
            CRect rcTop(rcDay.left,rcDay.top,rcDay.right,rcDay.top+iH*6/10);
            CRect rcBot(rcDay.left,rcDay.top+iH*6/10,rcDay.right,rcDay.bottom);
            pDraw->DrawText(sDay,&rcTop,DT_CENTER|DT_BOTTOM|DT_SINGLELINE);
            CFont* pOldL=pDraw->SelectObject(&m_ftLunar);
            COLORREF crOldS=pDraw->SetTextColor(bIn?crSub:crDim);
            pDraw->DrawText(sSub,&rcBot,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
            pDraw->SetTextColor(crOldS);
            pDraw->SelectObject(pOldL);
        }
        // v1.0.178 需求1：日格左上角小号红字=该日日程数（当月与邻月补位格均计；今日反白块上仍红色）
        {
            int iCY=0,iCM=0,iCD=0;
            CellToDate(iCell,&iCY,&iCM,&iCD);
            CArray<int,int> aCnt;
            g_theSched.ItemsOnDate(iCY,iCM,iCD,aCnt);
            if(aCnt.GetSize()>0){
                CFont* pOldB=pDraw->SelectObject(&m_ftBadge);
                COLORREF crOld=pDraw->SetTextColor(RGB(200,40,40));
                CString sCnt;
                sCnt.Format(_T("%d"),(int)aCnt.GetSize());
                CRect rcBadge(rcDay.left+1,rcDay.top+2,rcDay.left+22,rcDay.top+16);
                pDraw->DrawText(sCnt,&rcBadge,DT_LEFT|DT_TOP|DT_SINGLELINE|DT_NOPREFIX);
                pDraw->SetTextColor(crOld);
                pDraw->SelectObject(pOldB);
            }
        }
    }
    // 底栏：细分隔线+「今天」钮（悬停浅底圆角+文字点亮强调色）
    pDraw->FillSolidRect(12,QT_CALFLY_H-36,rc.Width()-24,1,crSep);
    CRect rcToday=TodayRect();
    if(m_iHoverBtn==3){
        CPen penH(PS_SOLID,1,crHover);
        CBrush brH(crHover);
        CPen* pOldPen=pDraw->SelectObject(&penH);
        CBrush* pOldBrush=pDraw->SelectObject(&brH);
        pDraw->RoundRect(rcToday,CPoint(8,8));
        pDraw->SelectObject(pOldPen);
        pDraw->SelectObject(pOldBrush);
    }
    pDraw->SetTextColor((m_iHoverBtn==3)?crAccent:crText);
    pDraw->DrawText(QtLS(QT_TXT_CAL_TODAY),&rcToday,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    pDraw->SelectObject(pOld);
    if(pDraw==&dcMem){                                     // 双缓冲回拷
        dc.BitBlt(rc.left,rc.top,rc.Width(),rc.Height(),&dcMem,0,0,SRCCOPY);
        dcMem.SelectObject(pbmpOld);
    }
}

// ‹› 翻月热区（头部两侧 28×28）
CRect CCalFlyoutWnd::NavRect(BOOL a_bPrev) const {
    CRect rc;
    GetClientRect(&rc);
    return a_bPrev?CRect(6,4,34,32):CRect(rc.right-34,4,rc.right-6,32);
}

// 「今天」钮热区（底栏居中 80×26）
CRect CCalFlyoutWnd::TodayRect() const {
    CRect rc;
    GetClientRect(&rc);
    return CRect(rc.right/2-40,QT_CALFLY_H-32,rc.right/2+40,QT_CALFLY_H-6);
}

// 翻月：月进位年；1601..9999 夹取（SYSTEMTIME 有效域，防荒年下翻越界）
void CCalFlyoutWnd::ShiftMonth(int a_iDelta){
    HideDayTip();                                          // 翻月撤旧格提示（旧格已指向别日）
    m_iDispMonth+=a_iDelta;
    if(m_iDispMonth<1){ m_iDispMonth=12; m_iDispYear--; }
    else if(m_iDispMonth>12){ m_iDispMonth=1; m_iDispYear++; }
    if(m_iDispYear<1601){ m_iDispYear=1601; m_iDispMonth=1; }
    else if(m_iDispYear>9999){ m_iDispYear=9999; m_iDispMonth=12; }
    m_iHoverDay=-1;                                        // 翻月后旧悬停格失效
}

// 左键：‹›翻月/「今天」复位；日格点击无操作（系统日历同语义：仅浏览）
void CCalFlyoutWnd::OnLButtonDown(UINT nFlags,CPoint point){
    UNREFERENCED_PARAMETER(nFlags);
    HideDayTip();                                          // 按下即撤提示（弹层不随点击残留）
    if(NavRect(TRUE).PtInRect(point)){ ShiftMonth(-1); Invalidate(FALSE); return; }
    if(NavRect(FALSE).PtInRect(point)){ ShiftMonth(1); Invalidate(FALSE); return; }
    if(TodayRect().PtInRect(point)){
        SYSTEMTIME st;
        ::GetLocalTime(&st);
        m_iDispYear=st.wYear;
        m_iDispMonth=st.wMonth;
        m_iHoverDay=-1;
        Invalidate(FALSE);
        return;
    }
}

// 悬停高亮（变才重绘）：翻月钮/今天钮/当月日格（邻月补位格不悬停——点击无操作即不假可点）
void CCalFlyoutWnd::OnMouseMove(UINT nFlags,CPoint point){
    UNREFERENCED_PARAMETER(nFlags);
    TRACKMOUSEEVENT tme={0};
    tme.cbSize=sizeof(tme);
    tme.dwFlags=TME_LEAVE;
    tme.hwndTrack=m_hWnd;
    ::TrackMouseEvent(&tme);                               // 每次移动重武装（离窗后失效，成本可忽略）
    int iBtn=0;
    if(NavRect(TRUE).PtInRect(point)) iBtn=1;
    else if(NavRect(FALSE).PtInRect(point)) iBtn=2;
    else if(TodayRect().PtInRect(point)) iBtn=3;
    int iDay=-1;
    if(iBtn==0){
        int iCell=CellAtPoint(point);                      // v1.0.183 修复：悬停命中复用 CellAtPoint
        if(iCell>=0){                                      // （v1.0.182 日格 32→44 后此处 /32 残留致高亮格与光标错位）
            int iY=0,iM=0,iD=0;
            CellToDate(iCell,&iY,&iM,&iD);
            if(iY==m_iDispYear && iM==m_iDispMonth) iDay=iCell;   // 当月格才悬停（邻月补位格不高亮，语义同旧 iDayNum 判定）
        }
    }
    // 日格 Tooltip：任一格（含邻月补位格）换格即撤旧提示+重计 400ms 延迟；移出格/移到钮即撤（v1.0.172）
    int iCell=(iBtn==0)?CellAtPoint(point):-1;
    if(iCell!=m_iTipCell){
        KillTimer(QT_CALFLY_TIP_TIMER);
        m_wndTip.HideTip();
        m_bTipShown=FALSE;
        m_iTipCell=iCell;
        if(iCell>=0) SetTimer(QT_CALFLY_TIP_TIMER,QT_CALFLY_TIP_DELAY_MS,NULL);
    }
    if(iBtn!=m_iHoverBtn || iDay!=m_iHoverDay){
        m_iHoverBtn=iBtn;
        m_iHoverDay=iDay;
        Invalidate(FALSE);
    }
}

// 离窗清悬停（NOACTIVATE 窗收不到失活通知，显式 TrackMouseEvent 武装）
void CCalFlyoutWnd::OnMouseLeave(){
    HideDayTip();                                          // 离窗撤提示（停延迟+藏窗）
    if(m_iHoverDay!=-1 || m_iHoverBtn!=0){
        m_iHoverDay=-1;
        m_iHoverBtn=0;
        Invalidate(FALSE);
    }
}

// 自关闭轮询（同音量/热点窗口径）：任意鼠标键按下且实光标本窗与时钟槽保持区外→收。
// 时钟槽整条=保持区：槽位左键是弹/收 toggle，先收会把"收"变"重开"（闪烁，同 2026.10.31 槽位先例）
void CCalFlyoutWnd::OnTimer(UINT_PTR nIDEvent){
    if(nIDEvent==QT_CALFLY_TIP_TIMER){                     // 日格悬停延迟到点：复核光标仍在格内才弹
        KillTimer(nIDEvent);
        if(m_iTipCell<0) return;
        CPoint pntTip;
        ::GetCursorPos(&pntTip);
        ScreenToClient(&pntTip);
        if(CellAtPoint(pntTip)!=m_iTipCell) return;        // 延迟期间已离格（未收 MOUSEMOVE 的兜底）
        ShowDayTip();
        return;
    }
    if(nIDEvent!=QT_CALFLY_TIMER){ CWnd::OnTimer(nIDEvent); return; }
    if(m_bSchedUiOpen) return;                            // 日程菜单/编辑窗在场：挂起自关闭，关闭后恢复（FR-4/FR-24 v1.0.174）
    CPoint pnt;
    ::GetCursorPos(&pnt);
    CRect rc;
    GetWindowRect(&rc);
    if(!rc.PtInRect(pnt) && !m_rcSlot.PtInRect(pnt) &&
        ((::GetAsyncKeyState(VK_LBUTTON)&0x8000)||(::GetAsyncKeyState(VK_RBUTTON)&0x8000))){
        DestroyWindow();
        return;
    }
}

void CCalFlyoutWnd::OnDestroy(){
    KillTimer(QT_CALFLY_TIP_TIMER);
    m_iTipCell=-1;
    m_bTipShown=FALSE;
    if(m_wndTip.GetSafeHwnd()) m_wndTip.DestroyWindow();   // owned 提示窗正常已随本窗先毁，此处仅防御
    CWnd::OnDestroy();
    KillTimer(QT_CALFLY_TIMER);
}

// ---- 日格 Tooltip 辅助（v1.0.172）----

// 客户点→42 格序号（含邻月补位格；网格外 -1）
int CCalFlyoutWnd::CellAtPoint(CPoint a_pnt) const {
    if(a_pnt.x<12 || a_pnt.y<60) return -1;
    int iCol=(a_pnt.x-12)/QT_CALFLY_CELL,iRow=(a_pnt.y-60)/QT_CALFLY_CELL;
    if(iCol<0 || iCol>=7 || iRow<0 || iRow>=6) return -1;
    return iRow*7+iCol;
}

// 格序号→客户矩形（与 OnPaint 日格布局同源：12px 留白+QT_CALFLY_CELL 格）
CRect CCalFlyoutWnd::CellRect(int a_iCell) const {
    int iRow=a_iCell/7,iCol=a_iCell%7;
    return CRect(12+iCol*QT_CALFLY_CELL,60+iRow*QT_CALFLY_CELL,12+(iCol+1)*QT_CALFLY_CELL,60+(iRow+1)*QT_CALFLY_CELL);
}

// 格序号→公历日期（1 号前补上月尾、月末后补下月头，与 OnPaint 同算法）
void CCalFlyoutWnd::CellToDate(int a_iCell,int* a_piYear,int* a_piMonth,int* a_piDay) const {
    int iLead=QtDayOfWeek(m_iDispYear,m_iDispMonth,1);
    int iDay=a_iCell-iLead+1;
    int iYear=m_iDispYear,iMonth=m_iDispMonth;
    if(iDay<1){                                            // 上月尾
        iMonth--;
        if(iMonth<1){ iMonth=12; iYear--; }
        iDay+=QtDaysInMonth(iYear,iMonth);
    }else if(iDay>QtDaysInMonth(iYear,iMonth)){           // 下月头
        iDay-=QtDaysInMonth(iYear,iMonth);
        iMonth++;
        if(iMonth>12){ iMonth=1; iYear++; }
    }
    if(a_piYear) *a_piYear=iYear;
    if(a_piMonth) *a_piMonth=iMonth;
    if(a_piDay) *a_piDay=iDay;
}

// 撤日格提示：停延迟定时器+藏提示窗+清格号（离窗/换格/翻月/今天/按下/销毁统一入口）
void CCalFlyoutWnd::HideDayTip(){
    KillTimer(QT_CALFLY_TIP_TIMER);
    m_wndTip.HideTip();
    m_bTipShown=FALSE;
    m_iTipCell=-1;
}

// 延迟到点：格→日期→QtLunar 拼全文（农历/节气/历史事件，表外段自动省略）→以格顶/月历矩形为锚弹窗
void CCalFlyoutWnd::ShowDayTip(){
    int iYear=0,iMonth=0,iDay=0;
    CellToDate(m_iTipCell,&iYear,&iMonth,&iDay);
    CRect rcCell=CellRect(m_iTipCell);
    ClientToScreen(&rcCell);
    CRect rcFly;
    GetWindowRect(&rcFly);
    m_bTipShown=m_wndTip.ShowTip(m_hWnd,(HFONT)m_ftFly.GetSafeHandle(),QtCalDayTipText(iYear,iMonth,iDay),rcCell,rcFly);
}

// ---- 日格右键日程菜单（v1.0.174 任务8335b546）----

// 当月日格右键：添加/修改/删除日程（FR-1）；邻月补位暗灰格不弹（A1）
void CCalFlyoutWnd::OnRButtonUp(UINT nFlags, CPoint point){
    UNREFERENCED_PARAMETER(nFlags);
    HideDayTip();                                          // 按下即撤提示（弹层不随菜单残留）
    TrackDayMenu(point);
}

// 日程摘要行（子菜单选目标/删除确认用）：HH:MM 类型 备注（换行转空格，截 40 字）
static CString QtCalSchedSummary(const QT_SCHEDULE& a_s){
    CString sNote(a_s.sNote);
    sNote.Replace(_T('\r'),_T(' '));
    sNote.Replace(_T('\n'),_T(' '));
    sNote.Trim();
    if(sNote.GetLength()>40) sNote=sNote.Left(40)+_T("...");
    CString s;
    s.Format(_T("%02d:%02d  %s  %s"),a_s.iHour,a_s.iMinute,QtSchedTypeName(a_s.iType),(LPCTSTR)sNote);
    return s;
}

// 右键菜单→编辑窗/删除：菜单与编辑窗在场期 m_bSchedUiOpen=TRUE 挂起 100ms 自关闭轮询（FR-4/FR-24），
// 属主 m_bCtxMenuOpen=TRUE 挂起贴边收缩（同 TrackClockMenu 口径）；前台属主=主对话框（浮窗为 NOACTIVATE）。
// 当日无日程：修改/删除置灰；当日多条：修改/删除为子菜单逐条选目标（B1 悬置，取此最小合理口径）
void CCalFlyoutWnd::TrackDayMenu(CPoint a_pntClient){
    int iCell=CellAtPoint(a_pntClient);
    if(iCell<0) return;
    int iLead=QtDayOfWeek(m_iDispYear,m_iDispMonth,1);
    int iDayNum=iCell-iLead+1;
    if(iDayNum<1 || iDayNum>QtDaysInMonth(m_iDispYear,m_iDispMonth)) return;   // A1：邻月补位格不弹
    CMenu menu;
    if(!menu.CreatePopupMenu()) return;
    // v1.0.178 需求2/3：仅两项——添加日程/查看日程（「修改日程」改「查看」，「删除日程」移除）
    menu.AppendMenu(MF_STRING,QT_SD_CMD_ADD,QtLS(QT_TXT_SCH_MENU_ADD));
    menu.AppendMenu(MF_STRING,QT_SD_CMD_VIEW,QtLS(QT_TXT_SCH_MENU_VIEW));
    CQuickToolDlg* pHost=(m_pOwner)?m_pOwner->Host():NULL;
    if(pHost){ pHost->SetForegroundWindow(); pHost->m_bCtxMenuOpen=TRUE; }   // 前台属主+收缩挂起（同 TrackClockMenu）
    m_bSchedUiOpen=TRUE;
    CPoint pnt=a_pntClient;
    ClientToScreen(&pnt);
    int iCmd=(int)menu.TrackPopupMenu(TPM_RETURNCMD|TPM_RIGHTBUTTON,pnt.x,pnt.y,this);
    if(iCmd==QT_SD_CMD_ADD){
        QT_SCHEDULE s;
        int iY=0,iM=0,iD=0;
        CellToDate(iCell,&iY,&iM,&iD);
        int iH=0,iMi=0;
        QtSchedNow(NULL,NULL,NULL,&iH,&iMi);
        s.Reset(iY,iM,iD,iH,iMi);                       // FR-5：新建态缺省=所点日格日期+当前时刻（A2）
        CQtScheduleDlg dlg(s,FALSE,pHost);              // owner=主对话框：主窗模态禁用，浮窗不会被 toggle/收缩收走
        if(dlg.DoModal()==IDOK) g_theSched.AddItem(dlg.Result());
    }else if(iCmd==QT_SD_CMD_VIEW){
        int iY=0,iM=0,iD=0;
        CellToDate(iCell,&iY,&iM,&iD);                  // v1.0.180 需求2：管理窗缺省起止=所点日格
        CQtSchedMgrDlg dlg(pHost,iY,iM,iD);             // v1.0.178 需求2：类型全部
        dlg.DoModal();
    }
    m_bSchedUiOpen=FALSE;
    if(pHost) pHost->m_bCtxMenuOpen=FALSE;
    Invalidate(FALSE);                                  // 增删改后刷新日格左上角计数红字（需求1）
    PostMessage(WM_NULL);                                // TrackPopupMenu 收尾惯例
}

// ==================== 时钟区接线（v1.0.90 2026.11.01）====================

// 客户点→时钟区命中：x≥rc.right-m_iRsvW（与时钟绘制右对齐区同源；底 6px 缩放带已在
// OnNcHitTest 放行、消息不达）。三联槽恒在时钟区左侧，无命中重叠
BOOL CSysAreaWnd::HitClock(CPoint a_pnt){
    CRect rc;
    GetClientRect(&rc);
    return (a_pnt.x>=rc.right-m_iRsvW && a_pnt.x<rc.right && a_pnt.y>=0 && a_pnt.y<rc.Height())?TRUE:FALSE;
}

// 时钟区左键：弹/收月历浮窗（toggle，与扬声器/无线网槽一致的点按切换交互）
void CSysAreaWnd::ShowCalFlyout(){
    if(m_wndCalFlyout.GetSafeHwnd()){ m_wndCalFlyout.DestroyWindow(); return; }   // 已开：收
    CRect rc;
    GetClientRect(&rc);
    CRect rcSlot(rc.right-m_iRsvW,rc.top,rc.right,rc.bottom);   // 时钟槽全高条（屏幕坐标：浮窗定位+保持区）
    ClientToScreen(&rcSlot);
    m_wndCalFlyout.Create(this,rcSlot);                         // 失败仅无窗，可重点
}

// 时钟区右键菜单（v1.0.90）：调整日期和时间/更改时区，ms-settings: 直达系统设置页
//（SetForegroundWindow+m_bCtxMenuOpen+TPM_RETURNCMD+WM_NULL，与扬声器槽右键同口径）
// v1.0.184：新增显示桌面/任务管理器两项（仅作用于日期时间区域，其余区域菜单不动）
// v1.0.187：显示桌面/任务管理器置顶，下加分隔线与日期设置/时区分组（命令 ID 不变，仅 AppendMenu 顺序调整）
// v1.0.207：末尾再加分隔线+「添加日程/查看日程」（与月历日格右键同名项同口径：编辑窗缺省=当天+当前时刻、
// 管理窗缺省起止=当天；命令 ID 5/6 避开本菜单 1~4；m_bCtxMenuOpen 复位后移至分发后，日程模态窗在场期收缩挂起维持）
void CSysAreaWnd::TrackClockMenu(CPoint a_pntScreen){
    CMenu menu;
    if(!menu.CreatePopupMenu()) return;
    menu.AppendMenu(MF_STRING,3,QtLS(QT_TXT_SYS_SHOWDESKTOP));
    menu.AppendMenu(MF_STRING,4,QtLS(QT_TXT_SYS_TASKMANAGER));
    menu.AppendMenu(MF_SEPARATOR);                       // 分隔线：常用动作与系统设置分组（v1.0.187）
    menu.AppendMenu(MF_STRING,1,QtLS(QT_TXT_SYS_DATE_SETTINGS));
    menu.AppendMenu(MF_STRING,2,QtLS(QT_TXT_SYS_TIMEZONE));
    menu.AppendMenu(MF_SEPARATOR);                       // 分隔线：系统设置与日程入口分组（v1.0.207）
    menu.AppendMenu(MF_STRING,5,QtLS(QT_TXT_SCH_MENU_ADD));
    menu.AppendMenu(MF_STRING,6,QtLS(QT_TXT_SCH_MENU_VIEW));
    if(m_pOwner){ m_pOwner->SetForegroundWindow(); m_pOwner->m_bCtxMenuOpen=TRUE; }   // 前台属主+收缩挂起（与窗口列表菜单同口径）
    int iCmd=menu.TrackPopupMenu(TPM_RETURNCMD|TPM_RIGHTBUTTON,a_pntScreen.x,a_pntScreen.y,this);
    PostMessage(WM_NULL);                                // TrackPopupMenu 收尾惯例
    if(iCmd==1) ::ShellExecute(GetSafeHwnd(),_T("open"),_T("ms-settings:dateandtime"),NULL,NULL,SW_SHOWNORMAL);
    else if(iCmd==2) ::ShellExecute(GetSafeHwnd(),_T("open"),_T("ms-settings:timezone"),NULL,NULL,SW_SHOWNORMAL);
    else if(iCmd==3){ if(m_pOwner) m_pOwner->LaunchToggleDesktop(); }   // 显示桌面：自实现切换（首点最小化全部普通窗口/再点还原；explorer 管线对本机提权窗口失效见 QuickToolDlg.cpp 7699 注释，CSysAreaWnd 为友元可直调 v1.0.186）
    else if(iCmd==4) ::ShellExecute(GetSafeHwnd(),_T("open"),_T("taskmgr.exe"),NULL,NULL,SW_SHOWNORMAL);
    else if(iCmd==5){                                    // 添加日程：缺省=当天+当前时刻（FR-5 同款，照抄 TrackDayMenu）
        int iY=0,iM=0,iD=0,iH=0,iMi=0;
        QtSchedNow(&iY,&iM,&iD,&iH,&iMi);
        QT_SCHEDULE s; s.Reset(iY,iM,iD,iH,iMi);
        CQtScheduleDlg dlg(s,FALSE,m_pOwner);            // owner=主对话框：主窗模态禁用，浮窗不会被 toggle/收缩收走
        if(dlg.DoModal()==IDOK) g_theSched.AddItem(dlg.Result());
    }else if(iCmd==6){                                   // 查看日程：管理窗缺省起止=当天（0 缺省口径同 v1.0.180）
        CQtSchedMgrDlg dlg(m_pOwner);
        dlg.DoModal();
    }
    if(m_pOwner) m_pOwner->m_bCtxMenuOpen=FALSE;         // 复位后移：日程模态窗在场期收缩挂起维持（同 TrackDayMenu 口径）
}

// 收起系统区全部弹出物：折叠托盘+音量弹出窗+月历浮窗（任务4；月历 v1.0.90）。收缩钩子
//（ShrinkAtEdge）与 QuickTool 任意位置点击（PreTranslateMessage）两条收口路径共用
//（无条件编译：两处调用点在 QuickToolDlg.cpp，x86 构建同样要链接）
void CSysAreaWnd::CloseSysPopups(){
    HideStartTip();                                    // v1.0.193：开始槽 tooltip 撤（主窗收缩期区带隐藏，tooltip 不得残留）
    HideTrayTip();                                     // v1.0.199：托盘图标 tooltip 撤（同上）
    // 日程菜单/编辑窗在场时不收月历（FR-4/FR-24）：编辑窗关闭后轮询恢复，下一次外部按下照常收
    if(m_wndCalFlyout.GetSafeHwnd() && !m_wndCalFlyout.IsSchedUiOpen()) m_wndCalFlyout.DestroyWindow();   // v1.0.90 月历浮窗（公共区，x86 同在）
    if(m_wndStartMenu.GetSafeHwnd()) m_wndStartMenu.CloseMenu();       // v1.0.93 开始菜单（统一走 CloseMenu：SaveRect/焦点归还单点收口；幂等）
#ifdef _WIN64
    CloseOverflowIfVisible();
    if(m_wndVolFlyout.GetSafeHwnd()) m_wndVolFlyout.DestroyWindow();
    if(m_wndWlanFlyout.GetSafeHwnd()) m_wndWlanFlyout.DestroyWindow();
#endif
}

// 本次按下是否豁免收起（任务4）：①按下落在音量/热点弹出窗树（窗体自身）——窗口自外部点击
// 关闭轮询，先经统一收口会把一次点击拆成"收窗+点击穿透"两感；②按下落在溢出箭头槽——
// 箭头 BM_CLICK 自带弹/收切换，先收再转发=收起吞掉弹开；③左键落在扬声器/无线网槽——槽位
// 单击自带弹/收 toggle（ShowVolumeFlyout/ShowWlanFlyout），先收会把"收"变"重开"（右键仍
// 收：槽右键弹设置菜单前应清场）2026.10.31。④月历浮窗树与时钟槽左键同款豁免（v1.0.90，
// 公共区：x86 同样有月历）。其余一律可收
BOOL CSysAreaWnd::IsPopupKeepClick(HWND a_hMsgWnd,UINT a_uMsg,LPARAM a_lParam){
    if(m_wndCalFlyout.GetSafeHwnd()){
        HWND hWalk=a_hMsgWnd;                            // 消息窗→父链上溯至弹出窗本体
        while(hWalk){
            if(hWalk==m_wndCalFlyout.GetSafeHwnd()) return TRUE;
            hWalk=::GetParent(hWalk);
        }
    }
    if(m_wndStartMenu.GetSafeHwnd()){                   // v1.0.93：按下落在开始菜单窗树（编辑框/窗体）豁免（失活规则矩阵自管收口）
        HWND hWalk=a_hMsgWnd;
        while(hWalk){
            if(hWalk==m_wndStartMenu.GetSafeHwnd()) return TRUE;
            hWalk=::GetParent(hWalk);
        }
    }
    if(a_hMsgWnd==GetSafeHwnd() && a_uMsg==WM_LBUTTONDOWN){
        CPoint pnt((short)LOWORD(a_lParam),(short)HIWORD(a_lParam));   // 按下 lParam=客户坐标
        if(PtInStartSlot(pnt)) return TRUE;             // v1.0.93：开始槽左键 toggle 豁免（先收会把"收"变"重开"，同时钟槽先例）
        if(HitClock(pnt)) return TRUE;                   // 时钟左键 toggle 豁免（右键照常清场，同槽位先例）
    }
#ifdef _WIN64
    if(m_wndVolFlyout.GetSafeHwnd()){
        HWND hWalk=a_hMsgWnd;
        while(hWalk){                                  // 消息窗→父链上溯至弹出窗本体
            if(hWalk==m_wndVolFlyout.GetSafeHwnd()) return TRUE;
            hWalk=::GetParent(hWalk);
        }
    }
    if(m_wndWlanFlyout.GetSafeHwnd()){
        HWND hWalk=a_hMsgWnd;
        while(hWalk){
            if(hWalk==m_wndWlanFlyout.GetSafeHwnd()) return TRUE;
            hWalk=::GetParent(hWalk);
        }
    }
    if(a_hMsgWnd==GetSafeHwnd()){
        CPoint pnt((short)LOWORD(a_lParam),(short)HIWORD(a_lParam));   // 按下 lParam=客户坐标
        int iHit=HitSpecial(pnt);
        if(iHit==QT_HIT_CHEVRON) return TRUE;
        if(a_uMsg==WM_LBUTTONDOWN && (iHit==QT_HIT_VOLUME || iHit==QT_HIT_NETWORK)) return TRUE;   // 仅左键豁免（toggle 语义），右键照常清场
    }
#endif
    return FALSE;
}

void CSysAreaWnd::OnLButtonDown(UINT nFlags, CPoint point){
    HideTrayTip();                                 // v1.0.199：按下即撤 tooltip（弹层不随点击残留，真托盘同语义）
    if(PtInStartSlot(point)){                        // v1.0.93 首判：开始槽 toggle 弹/收菜单（置于 HitClock 之前，槽在最左无重叠）
        HideStartTip();                              // v1.0.193：按下即开窗瞬间撤 tooltip
        m_bStartPressed=TRUE;
        InvalidateRect(StartSlotRect(),FALSE);
        ShowStartMenu();
        return;
    }
    if(HitClock(point)){                             // v1.0.93（v3 M1）：先收开始菜单防"菜单孤儿+双弹窗"（时钟槽豁免不以月历开为前提的既有语义不变）
        if(IsStartMenuOpen()) m_wndStartMenu.CloseMenu();
        ShowCalFlyout();
        return;
    }
#ifdef _WIN64
    int iHit=HitSpecial(point);
    if(iHit==QT_HIT_CHEVRON){
        // 溢出展开：BM_CLICK 转发真实 chevron 按钮（内部即 DOWN+UP，与真钮同路径弹出/收起
        // 折叠托盘 NotifyIconOverflowWindow，任务4）
        if(m_hChevron && ::IsWindow(m_hChevron)){
            ::PostMessage(m_hChevron,BM_CLICK,0,0);
            // v1.0.203：面板一现身即把主窗沉到其下（15ms 快轮询，≤800ms 自停）——主窗每 200ms
            // 重申 TOPMOST 会盖住用户刚点开的面板；等维护拍最长 200ms 才让位，肉眼可见一压
            m_dwOverflowYieldTick=::GetTickCount();
            SetTimer(QT_SYSAREA_OVFYIELD_TIMER,QT_SYSAREA_OVFYIELD_POLL_MS,NULL);
        }
        return;
    }
    if(iHit==QT_HIT_POWER){ ForwardItemClick(m_itmPower,WM_LBUTTONDOWN,TRUE); return; }
    if(iHit==QT_HIT_NETWORK){ CloseOverflowIfVisible(); if(IsStartMenuOpen()) m_wndStartMenu.CloseMenu(); ShowWlanFlyout(); return; }   // v1.0.93（v3 M1）：先收开始菜单
    if(iHit==QT_HIT_VOLUME){ CloseOverflowIfVisible(); if(IsStartMenuOpen()) m_wndStartMenu.CloseMenu(); ShowVolumeFlyout(); return; }   // 任务2+同上
#endif
    ForwardTrayClick(HitTrayItem(point),WM_LBUTTONDOWN,TRUE);
}

void CSysAreaWnd::OnLButtonUp(UINT nFlags, CPoint point){
    if(m_bStartPressed){                             // v1.0.93：清除开始槽按下态（toggle 已在 DOWN 完成）
        m_bStartPressed=FALSE;
        InvalidateRect(StartSlotRect(),FALSE);
    }
    // 单击语义已由 DOWN+UP 两连发承载（部分程序补发 UP 会弹两次），此处不再转发
}

void CSysAreaWnd::OnLButtonDblClk(UINT nFlags, CPoint point){
#ifdef _WIN64
    int iHit=HitSpecial(point);
    if(iHit==QT_HIT_POWER){ ForwardItemClick(m_itmPower,WM_LBUTTONDBLCLK,FALSE); return; }
    // 无线网/扬声器：单击路径已弹热点列表/滑块（任务2/4），双击不再重复转发宿主（避免同窗
    // 双语义：先自弹一次再由 explorer 弹一次）
    if(iHit==QT_HIT_NETWORK) return;
    if(iHit==QT_HIT_VOLUME) return;
#endif
    ForwardTrayClick(HitTrayItem(point),WM_LBUTTONDBLCLK,FALSE);
}

void CSysAreaWnd::OnRButtonDown(UINT nFlags, CPoint point){
    HideTrayTip();                                 // v1.0.199：右键按下即撤 tooltip（语义在 UP，DOWN 仅收提示）
    // 右键语义在 UP（与系统托盘一致），DOWN 不转发
}

void CSysAreaWnd::OnRButtonUp(UINT nFlags, CPoint point){
    if(HitClock(point)){ CPoint pntMenu=point; ClientToScreen(&pntMenu); TrackClockMenu(pntMenu); return; }   // v1.0.90：时钟区右键=日期时间设置菜单（统一收口已先清场）
#ifdef _WIN64
    int iHit=HitSpecial(point);
    if(iHit==QT_HIT_POWER){ ForwardItemClick(m_itmPower,WM_RBUTTONUP,FALSE); return; }
    // 任务1/2：无线网/扬声器右键=自有设置菜单（原转发 explorer 的老式菜单改为直达
    // 系统设置页，见 TrackNetSlotMenu/TrackVolSlotMenu）
    if(iHit==QT_HIT_NETWORK){ CPoint pntMenu=point; ClientToScreen(&pntMenu); TrackNetSlotMenu(pntMenu); return; }
    if(iHit==QT_HIT_VOLUME){ CPoint pntMenu=point; ClientToScreen(&pntMenu); TrackVolSlotMenu(pntMenu); return; }
#endif
    ForwardTrayClick(HitTrayItem(point),WM_RBUTTONUP,FALSE);
}

// ==================== 开始按钮槽（v1.0.93 2026.11.02，公共区：x86/x64 都有，C-7）====================

// 槽矩形（布局同源：x=QT_SYSAREA_ICON_X0(6)、宽=MulDiv(40,m_iDpiSys,72) 点制、全高；
// 绘制/命中/镜像带左界三处共用；图标基准 24pt=32px@100% 居中，AC-1/AC-2）
CRect CSysAreaWnd::StartSlotRect() const {
    CRect rc;
    GetClientRect(&rc);
    int iDpi=(m_iDpiSys>0)?m_iDpiSys:96;
    int iW=MulDiv(40,iDpi,72);
    return CRect(QT_SYSAREA_ICON_X0,rc.top,QT_SYSAREA_ICON_X0+iW,rc.bottom);
}

// 客户点→开始槽命中
BOOL CSysAreaWnd::PtInStartSlot(CPoint a_pnt) const {
    return StartSlotRect().PtInRect(a_pnt);
}

// 镜像带左界（x64 三处同源：OnPaint 绘制起点/CalcLayout 容量/HitTrayItem 命中；
// 开始槽右缘+8——设计评审 M-1 单函数收口，仅改一处三处同步）
int CSysAreaWnd::MirrorBandX0() const {
    return StartSlotRect().right+8;
}

// 开始槽左键：开始菜单弹/收（toggle；收走 CloseMenu=SaveRect/焦点归还单点收口，仿 ShowCalFlyout）。
// v1.0.94 单例复用：EnsureCreated 仅首次建窗，此后开/收即 Open/CloseMenu（Show/Hide），
// 不再每次销毁重建窗口 2026.11.03
void CSysAreaWnd::ShowStartMenu(){
    if(m_wndStartMenu.IsOpen()){ m_wndStartMenu.CloseMenu(); return; }   // 已开（可见）：收
    CRect rcSlot=StartSlotRect();
    ClientToScreen(&rcSlot);                         // 屏幕矩形：缺省定位锚
    if(!m_wndStartMenu.EnsureCreated(this,rcSlot)) return;   // 失败仅无窗，可重点
    m_wndStartMenu.Open(rcSlot);
}

// 快速窗口打开期搜索池首建完成：透传现场刷新（v1.0.200 OnCatalogRebuilt 首填分支调；
// 窗未建/未开幂等空操作——池换入后视图仍是空集，不刷新则列表空到下次开窗）
void CSysAreaWnd::RefreshStartMenuData(){
    if(m_wndStartMenu.GetSafeHwnd()==NULL || !m_wndStartMenu.IsOpen()) return;
    m_wndStartMenu.RefreshData();
}

// 品牌蓝四格徽标三态自绘（C-9：亮=深蓝、暗=亮蓝双色对角；Hover 浅底圆角/按下深一档，FR-A4/AC-3）
void CSysAreaWnd::DrawStartGlyph(CDC* a_pDC, CRect a_rc, BOOL a_bHover, BOOL a_bPressed){
    BOOL bDark=(g_eQtTheme==QT_THEME_DARK);
    if(a_bHover || a_bPressed){
        COLORREF crBg=a_bPressed
            ?(bDark?RGB(48,53,68):RGB(212,221,235))
            :(bDark?RGB(58,63,80):RGB(229,236,245));
        CPen penBg(PS_SOLID,1,crBg);
        CBrush brBg(crBg);
        CPen* pOldPen=a_pDC->SelectObject(&penBg);
        CBrush* pOldBrush=a_pDC->SelectObject(&brBg);
        a_pDC->RoundRect(a_rc,CPoint(5,5));
        a_pDC->SelectObject(pOldPen);
        a_pDC->SelectObject(pOldBrush);
    }
    // 四格徽标：24pt 点制图标居中（32px@100%/40px@125%/48px@150%，AC-2 口径）
    int iDpi=(m_iDpiSys>0)?m_iDpiSys:96;
    int iIcon=MulDiv(24,iDpi,72);
    if(iIcon<8) iIcon=8;
    int iX=a_rc.left+(a_rc.Width()-iIcon)/2;
    int iY=a_rc.top+(a_rc.Height()-iIcon)/2;
    COLORREF crA=bDark?RGB(70,150,255):RGB(0,110,205);    // 主蓝
    COLORREF crB=bDark?RGB(120,190,255):RGB(70,160,240);  // 亮蓝（对角双色调）
    int iCell=iIcon/2-1;
    if(iCell<2) iCell=2;
    int iGap=(iIcon-iCell*2>0)?(iIcon-iCell*2):1;
    CRect rcTL(iX,iY,iX+iCell,iY+iCell);
    CRect rcTR(iX+iCell+iGap,iY,iX+iCell*2+iGap,iY+iCell);
    CRect rcBL(iX,iY+iCell+iGap,iX+iCell,iY+iCell*2+iGap);
    CRect rcBR(iX+iCell+iGap,iY+iCell+iGap,iX+iCell*2+iGap,iY+iCell*2+iGap);
    CBrush brA(crA);
    CBrush brB(crB);
    CBrush* pOldBr=a_pDC->SelectObject(&brA);
    a_pDC->FillRect(rcTL,&brA);
    a_pDC->SelectObject(&brB);
    a_pDC->FillRect(rcTR,&brB);
    a_pDC->FillRect(rcBL,&brB);
    a_pDC->SelectObject(&brA);
    a_pDC->FillRect(rcBR,&brA);
    a_pDC->SelectObject(pOldBr);
}

// 悬停三态（FR-A4/AC-3）：变才重绘+TME_LEAVE 武装；v1.0.193 开始槽进入/离开启停 Tooltip 延迟
void CSysAreaWnd::OnMouseMove(UINT nFlags, CPoint point){
    UNREFERENCED_PARAMETER(nFlags);
    TRACKMOUSEEVENT tme={0};
    tme.cbSize=sizeof(tme);
    tme.dwFlags=TME_LEAVE;
    tme.hwndTrack=m_hWnd;
    ::TrackMouseEvent(&tme);                         // 每次移动重武装（离窗后失效，成本可忽略）
    BOOL bHover=PtInStartSlot(point);
    if(bHover!=m_bStartHover){
        m_bStartHover=bHover;
        InvalidateRect(StartSlotRect(),FALSE);       // 变才重绘（无闪烁/残留）
        if(bHover) SetTimer(QT_SYSAREA_TIP_TIMER,QT_SYSAREA_TIP_DELAY_MS,NULL);   // 入槽：起悬停稳定计时（槽内移动不重启，稳定 400ms 即弹）
        else       HideStartTip();                   // 出槽：撤 tooltip+停计时
    }
    UpdateHover(point);                              // 其余槽位悬停高亮（v1.0.197；开始槽内 HoverCode 恒为 QT_HIT_NONE，不与三态交叠）
}

// 离窗：清开始槽悬停/按下态（TME_LEAVE 回执）；并撤 Tooltip（v1.0.193）；清槽位悬停高亮（v1.0.197）；并撤托盘图标 Tooltip（v1.0.199）
void CSysAreaWnd::OnMouseLeave(){
    HideStartTip();
    HideTrayTip();                                     // v1.0.199
    if(m_bStartHover || m_bStartPressed){
        m_bStartHover=FALSE;
        m_bStartPressed=FALSE;
        InvalidateRect(StartSlotRect(),FALSE);
    }
    UpdateHover(CPoint(-1,-1));                      // 清槽位悬停高亮（v1.0.197；客户区外点=无目标，已无悬停则零动作）
}

// ==================== 槽位悬停高亮（v1.0.197 2026.12.09）====================
// 托盘镜像/溢出钮/系统三联/时钟的悬停反馈：目标码复用各点击命中函数（悬停区=可点区，
// 不出现「亮了点不动」），变才局部重绘；开始槽沿用自身 m_bStartHover 三态不在此列

// 客户点→悬停目标码：特殊槽/镜像图标先行（x64），时钟兜底；全不命中=QT_HIT_NONE
int CSysAreaWnd::HoverCode(CPoint a_pnt){
#ifdef _WIN64
    int iHit=HitSpecial(a_pnt);
    if(iHit!=QT_HIT_NONE) return iHit;
    int iItem=HitTrayItem(a_pnt);
    if(iItem>=0) return QT_HIT_TRAY+iItem;
#endif
    return HitClock(a_pnt)?QT_HIT_CLOCK:QT_HIT_NONE;
}

// 悬停目标码→高亮矩形（绘制/局部重绘同源）：时钟=时钟区全高圆角条；图标槽=TrayCellRect
CRect CSysAreaWnd::HoverRect(int a_iCode){
    if(a_iCode==QT_HIT_NONE) return CRect(0,0,0,0);
    CRect rc;
    GetClientRect(&rc);
    if(a_iCode==QT_HIT_CLOCK) return CRect(rc.right-m_iRsvW,rc.top,rc.right,rc.bottom);
#ifdef _WIN64
    if(a_iCode>=QT_HIT_TRAY){                        // 镜像图标：TrayCellPos 行主序几何同源（v1.0.198 两行）
        int iIdx=a_iCode-QT_HIT_TRAY;
        if(iIdx>=(int)m_aTray.GetSize() || iIdx>=TrayCapacity()) return CRect(0,0,0,0);   // 序号已越界（防御：集合变更后旧码残留）
        int iX=0,iY=0;
        TrayCellPos(iIdx,iX,iY);
        return TrayCellRect(iX,iY);
    }
    int iCap=0,iChevX=-1,iPowX=-1,iNetX=-1,iVolX=-1;
    CalcLayout(iCap,iChevX,iPowX,iNetX,iVolX);        // 槽位 x 与绘制/命中同源
    int iX=-1;
    if(a_iCode==QT_HIT_CHEVRON)      iX=iChevX;
    else if(a_iCode==QT_HIT_POWER)   iX=iPowX;
    else if(a_iCode==QT_HIT_NETWORK) iX=iNetX;
    else if(a_iCode==QT_HIT_VOLUME)  iX=iVolX;
    if(iX<0) return CRect(0,0,0,0);                  // 目标槽已缺席（如溢出钮断链）
    return TrayCellRect(iX,(rc.Height()-16)/2);      // 右段槽位单行竖直居中（与 OnPaint iYIcon 同式）
#else
    return CRect(0,0,0,0);                           // Win32 构建：仅时钟有悬停高亮
#endif
}

// 悬停目标码更新：变更才重绘——旧/新高亮矩形各失效一次（OnPaint 覆写式整幅成画，无残留）。
// v1.0.199：换目标即撤旧目标的 Tooltip+停延迟，新目标有提示文本则重起 400ms 稳定延迟
void CSysAreaWnd::UpdateHover(CPoint a_pnt){
    int iHover=HoverCode(a_pnt);
    if(iHover==m_iHover) return;
    CRect rcOld=HoverRect(m_iHover);
    m_iHover=iHover;
    CRect rcNew=HoverRect(m_iHover);
    if(!rcOld.IsRectEmpty()) InvalidateRect(rcOld,FALSE);
    if(!rcNew.IsRectEmpty()) InvalidateRect(rcNew,FALSE);
    HideTrayTip();                                    // v1.0.199：换目标撤旧 tooltip（幂等）
    ArmTrayTip();                                     // v1.0.199：新目标有提示→重计延迟
}

// 按光标现位重算悬停：托盘集合增删后调用（镜像目标码=基值+序号，序号随增删漂移）。
// 本窗不在光标下（离窗/被其它窗盖住/底部缩放放行带 HTTRANSPARENT 被 WindowFromPoint 跳过）
// 一律按无悬停收
void CSysAreaWnd::SyncHoverFromCursor(){
    CPoint pnt(-1,-1);
    ::GetCursorPos(&pnt);
    if(::WindowFromPoint(pnt)!=GetSafeHwnd()){
        UpdateHover(CPoint(-1,-1));
        return;
    }
    ScreenToClient(&pnt);
    UpdateHover(pnt);
}

// 悬停底：主题浅色圆角块（笔刷同色=描边无边痕，画法同 DrawStartGlyph 的 Hover 底）
void CSysAreaWnd::DrawHoverBg(CDC* a_pDC, CRect a_rc){
    COLORREF crBg=QtSysAreaHoverColor();
    CPen penBg(PS_SOLID,1,crBg);
    CBrush brBg(crBg);
    CPen* pOldPen=a_pDC->SelectObject(&penBg);
    CBrush* pOldBrush=a_pDC->SelectObject(&brBg);
    a_pDC->RoundRect(a_rc,CPoint(5,5));
    a_pDC->SelectObject(pOldPen);
    a_pDC->SelectObject(pOldBrush);
}

// 开始槽 Tooltip 延迟到点（v1.0.193）：一次性计时器，到点若仍在槽上才弹
void CSysAreaWnd::OnTimer(UINT_PTR nIDEvent){
    if(nIDEvent==QT_SYSAREA_TIP_TIMER){
        KillTimer(QT_SYSAREA_TIP_TIMER);
        if(m_bStartHover && !m_bStartTipShown) ShowStartTip();
        return;
    }
    if(nIDEvent==QT_SYSAREA_TRAYTIP_TIMER){           // 托盘图标 Tooltip 延迟到点（v1.0.199）
        KillTimer(QT_SYSAREA_TRAYTIP_TIMER);
        if(!m_bTrayTipShown) ShowTrayTip();
        return;
    }
    if(nIDEvent==QT_SYSAREA_OVFYIELD_TIMER){          // v1.0.203 折叠托盘面板现身即让位
        HWND hHost=(m_pOwner)?m_pOwner->GetSafeHwnd():NULL;
        // 面板已现身（本拍沉窗后停）或超时仍未现身（断链/UIPI 拒/本次点击为收起）即停轮询
        if((hHost && QtTrayOverflowWnd()!=NULL) || ::GetTickCount()-m_dwOverflowYieldTick>=QT_SYSAREA_OVFYIELD_MAX_MS)
            KillTimer(QT_SYSAREA_OVFYIELD_TIMER);
        if(hHost) QtYieldToTrayOverflow(hHost,_T("CHEVRON"));   // 面板未现身=无操作
        return;
    }
    CWnd::OnTimer(nIDEvent);
}

// 弹开始槽 tooltip（v1.0.193）：tracking 直显（无悬停判定门槛，与 StartMenu 同款）；
// 文本现取 QtLS 保语言即时；锚=槽上方左对齐（放不下→槽下方→夹屏）
void CSysAreaWnd::ShowStartTip(){
    if(!m_tipStart.GetSafeHwnd() || m_bStartTipShown) return;
    CString sTip=QtLS(QT_TXT_SM_TITLE);              // 「快速窗口/Quick Window」双语现取
    if(sTip.IsEmpty()) return;
    int iCopy=sTip.GetLength();
    if(iCopy>(int)(_countof(m_szStartTip)-1)) iCopy=(int)(_countof(m_szStartTip)-1);
    if(iCopy>0) memcpy(m_szStartTip,(LPCTSTR)sTip,iCopy*sizeof(TCHAR));
    m_szStartTip[iCopy]=_T('\0');
    m_tiStart.lpszText=m_szStartTip;
    m_tipStart.SendMessage(TTM_UPDATETIPTEXT,0,(LPARAM)&m_tiStart);
    CRect rcSlot=StartSlotRect();
    ClientToScreen(&rcSlot);                         // 锚=槽屏幕矩形
    m_tipStart.SendMessage(TTM_TRACKPOSITION,0,MAKELPARAM(rcSlot.left,rcSlot.top-24));   // 先激活再量尺寸（首显前窗体未建，预定位即可）
    m_tipStart.SendMessage(TTM_TRACKACTIVATE,TRUE,(LPARAM)&m_tiStart);
    m_bStartTipShown=TRUE;
    CRect rcTip;
    m_tipStart.GetWindowRect(&rcTip);
    int iX=rcSlot.left;
    int iY=rcSlot.top-rcTip.Height()-6;              // 槽上方 6px
    int iScrnW=::GetSystemMetrics(SM_CXSCREEN);
    int iScrnH=::GetSystemMetrics(SM_CYSCREEN);
    if(iY<4) iY=rcSlot.bottom+6;                     // 上方贴顶→槽下方
    if(iX+rcTip.Width()>iScrnW-4) iX=iScrnW-4-rcTip.Width();
    if(iX<4) iX=4;
    if(iY+rcTip.Height()>iScrnH-4) iY=iScrnH-4-rcTip.Height();
    if(iY<4) iY=4;
    m_tipStart.SendMessage(TTM_TRACKPOSITION,0,MAKELPARAM(iX,iY));
}

// 撤开始槽 tooltip+停悬停延迟（v1.0.193）：离窗/出槽/按下/收口统一入口，幂等
void CSysAreaWnd::HideStartTip(){
    KillTimer(QT_SYSAREA_TIP_TIMER);
    if(!m_tipStart.GetSafeHwnd() || !m_bStartTipShown) return;
    m_tiStart.lpszText=m_szStartTip;
    m_tipStart.SendMessage(TTM_TRACKACTIVATE,FALSE,(LPARAM)&m_tiStart);
    m_bStartTipShown=FALSE;
}

// ==================== 托盘图标 Tooltip（v1.0.199 2026.12.10）====================
// 用户需求：托盘图标像系统托盘一样显示 Tooltip。文本=TBBUTTON.iString 跨进程读（Sweep
// 期入 QT_TRAY_ITEM.szTip，与任务栏悬停提示逐字同源，探针实证 2026-12-10）；显示走
// tracking tooltip 直显（仿开始槽 v1.0.193 先例：TTF_TRACK|TTF_ABSOLUTE+固定缓冲防悬空，
// 400ms 悬停稳定延迟与开始槽/月历日格同口径）；目标=镜像图标/电源/无线网/扬声器
//（溢出钮/时钟非托盘图标不在列）。锚=图标上方居中（放不下→下方→夹屏）

// 现悬停目标是否有 Tooltip → 起 400ms 稳定延迟（换目标/集合变更后统一由 UpdateHover 与
// SweepTray 调用；Win32 构建镜像段编译期禁用，HoverCode 不产这些码，零动作）
void CSysAreaWnd::ArmTrayTip(){
#ifdef _WIN64
    if(m_iHover>=QT_HIT_TRAY || m_iHover==QT_HIT_POWER
        || m_iHover==QT_HIT_NETWORK || m_iHover==QT_HIT_VOLUME)
        SetTimer(QT_SYSAREA_TRAYTIP_TIMER,QT_SYSAREA_TIP_DELAY_MS,NULL);
#endif
}

// 延迟到点弹托盘图标 tooltip：按 m_iHover 现值取条目（m_iHover 每次移动/离窗/集合变更均
// 同步维护=唯一依据，与开始槽 m_bStartHover 同口径，不做光标现位复核——真光标查询会拦下
// 消息级合成的悬停驱动）；szTip 空=宿主未注册提示（Shell_NotifyIcon 无 NIF_TIP）不弹
void CSysAreaWnd::ShowTrayTip(){
    if(!m_tipTray.GetSafeHwnd() || m_bTrayTipShown) return;
#ifdef _WIN64
    const QT_TRAY_ITEM* pItm=NULL;
    if(m_iHover==QT_HIT_POWER)        pItm=&m_itmPower;
    else if(m_iHover==QT_HIT_NETWORK) pItm=&m_itmNet;
    else if(m_iHover==QT_HIT_VOLUME)  pItm=&m_itmVol;
    else if(m_iHover>=QT_HIT_TRAY){
        int iIdx=m_iHover-QT_HIT_TRAY;
        if(iIdx>=(int)m_aTray.GetSize()) return;
        pItm=&m_aTray[iIdx];
    }else return;
    if(!pItm || !pItm->szTip[0]) return;              // 无提示文本：不弹（与真托盘空 tip 同表现）
    int iCopy=(int)_tcslen(pItm->szTip);
    if(iCopy>128) iCopy=128;
    if(iCopy>0) memcpy(m_szTrayTip,pItm->szTip,iCopy*sizeof(TCHAR));
    m_szTrayTip[iCopy]=_T('\0');
    m_tiTray.lpszText=m_szTrayTip;
    m_tipTray.SendMessage(TTM_UPDATETIPTEXT,0,(LPARAM)&m_tiTray);
    CRect rcIcon=HoverRect(m_iHover);                 // 高亮框=锚（图标中心 20px 方块，几何同源）
    ClientToScreen(&rcIcon);
    m_tipTray.SendMessage(TTM_TRACKPOSITION,0,MAKELPARAM(rcIcon.left,rcIcon.top-24));   // 先激活再量尺寸（首显前窗体未建，预定位即可）
    m_tipTray.SendMessage(TTM_TRACKACTIVATE,TRUE,(LPARAM)&m_tiTray);
    m_bTrayTipShown=TRUE;
    CRect rcTip;
    m_tipTray.GetWindowRect(&rcTip);
    int iX=rcIcon.left+(rcIcon.Width()-rcTip.Width())/2;   // 图标上方水平居中
    int iY=rcIcon.top-rcTip.Height()-6;
    int iScrnW=::GetSystemMetrics(SM_CXSCREEN);
    int iScrnH=::GetSystemMetrics(SM_CYSCREEN);
    if(iY<4) iY=rcIcon.bottom+6;                     // 上方贴顶→图标下方
    if(iX+rcTip.Width()>iScrnW-4) iX=iScrnW-4-rcTip.Width();
    if(iX<4) iX=4;
    if(iY+rcTip.Height()>iScrnH-4) iY=iScrnH-4-rcTip.Height();
    if(iY<4) iY=4;
    m_tipTray.SendMessage(TTM_TRACKPOSITION,0,MAKELPARAM(iX,iY));
#endif
}

// 撤托盘图标 tooltip+停悬停延迟（v1.0.199）：离窗/换目标/按下/托盘集合变更/收口统一入口，幂等
void CSysAreaWnd::HideTrayTip(){
    KillTimer(QT_SYSAREA_TRAYTIP_TIMER);
    if(!m_tipTray.GetSafeHwnd() || !m_bTrayTipShown) return;
    m_tiTray.lpszText=m_szTrayTip;
    m_tipTray.SendMessage(TTM_TRACKACTIVATE,FALSE,(LPARAM)&m_tiTray);
    m_bTrayTipShown=FALSE;
}
