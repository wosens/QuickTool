#include "stdafx.h"
#include "SysAreaWnd.h"
#include "QuickToolDlg.h"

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
#define QT_CALFLY_W            248   // 月历浮窗宽（左右 12px 留白+7×32 日格，v1.0.90）
#define QT_CALFLY_H            288   // 月历浮窗高（头部 36+星期列头 24+6×32 日格+底栏 36）
#define QT_CALFLY_POLL_MS      100   // 月历自关闭轮询周期（与音量/热点窗同口径）
#define QT_CALFLY_TIMER          3   // 轮询定时器 id（窗内局部号段，避开音量 1/热点 2）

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
END_MESSAGE_MAP()

CSysAreaWnd::CSysAreaWnd(){
    m_pOwner=NULL;
    m_iTick=0;
    m_iRsvW=QT_SYSAREA_ICON_RSV;
    m_bStartHover=FALSE;                 // 开始槽三态（v1.0.93）
    m_bStartPressed=FALSE;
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
    // 左段：托盘镜像图标带（16px、序=枚举序；超带宽截断省略，Q9——界线=CalcLayout 同源）
    int iCount=(int)m_aTray.GetSize();
    if(iCount>iCap) iCount=iCap;
    for(int i=0;i<iCount;i++){
        int iX=MirrorBandX0()+i*QT_SYSAREA_ICON_W;   // 镜像带左界=开始槽右缘+8（三处同源，评审 M-1 收口）
        if(m_aTray[i].hIconOwn)
            ::DrawIconEx(dc.GetSafeHdc(),iX,iYIcon,m_aTray[i].hIconOwn,16,16,0,NULL,DI_NORMAL);
    }
    // 右段系统三联（任务4：在场才画，图标取自真实托盘枚举——状态随系统同步更新）
    if(iPowX>=0 && m_itmPower.hIconOwn)
        ::DrawIconEx(dc.GetSafeHdc(),iPowX,iYIcon,m_itmPower.hIconOwn,16,16,0,NULL,DI_NORMAL);
    if(iNetX>=0 && m_itmNet.hIconOwn)
        ::DrawIconEx(dc.GetSafeHdc(),iNetX,iYIcon,m_itmNet.hIconOwn,16,16,0,NULL,DI_NORMAL);
    if(iVolX>=0 && m_itmVol.hIconOwn)
        ::DrawIconEx(dc.GetSafeHdc(),iVolX,iYIcon,m_itmVol.hIconOwn,16,16,0,NULL,DI_NORMAL);
    // 溢出展开钮：向下箭头（任务4 用户点名向下；实心小三角，色随主题，描边同色即无边痕）
    if(iChevX>=0){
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
static BOOL QtParseTrayData(const BYTE* a_pby,HWND& a_rhOwner,UINT& a_ruID,UINT& a_ruMsg,HICON& a_rhIcon){
    struct QT_CAND { int offWnd,offID,offMsg,offIcon; };
    static const QT_CAND aCand[2]={ {0,8,12,24}, {8,16,24,32} };
    for(int c=0;c<2;c++){
        HWND  hWnd=(HWND)*(DWORD_PTR*)(a_pby+aCand[c].offWnd);   // x64 容忍非对齐读
        UINT  uID =*(UINT*)(a_pby+aCand[c].offID);
        UINT  uMsg=*(UINT*)(a_pby+aCand[c].offMsg);
        HICON hIco=(HICON)*(DWORD_PTR*)(a_pby+aCand[c].offIcon);
        if(::IsWindow(hWnd) && uMsg>=0x400 && uMsg<=0xFFFF){
            a_rhOwner=hWnd; a_ruID=uID; a_ruMsg=uMsg; a_rhIcon=hIco;
            return TRUE;
        }
    }
    a_rhOwner=NULL; a_ruID=0; a_ruMsg=0; a_rhIcon=NULL;
    return FALSE;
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
// 三键一直相同→bSame 永真→槽位永远空画不自愈；键同而拷贝缺失=非同，下拍重拷）
static BOOL QtSameTrayItem(const QT_TRAY_ITEM& a_itmA,const QT_TRAY_ITEM& a_itmB){
    if(a_itmA.hOwner!=a_itmB.hOwner || a_itmA.uID!=a_itmB.uID || a_itmA.hIconSrc!=a_itmB.hIconSrc) return FALSE;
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

// 镜像带可绘制容量（绘制/命中/枚举三处同源界线的便捷入口）
int CSysAreaWnd::TrayCapacity() const {
    if(GetSafeHwnd()==NULL) return 0;
    int iCap=0,iChevX,iPowX,iNetX,iVolX;
    CalcLayout(iCap,iChevX,iPowX,iNetX,iVolX);
    return iCap;
}

// 客户点→镜像图标命中序（序=绘制序；命中判定按 16px 图标带，界线与绘制同源）
int CSysAreaWnd::HitTrayItem(CPoint a_pnt){
    CRect rc;
    GetClientRect(&rc);
    int iX0=MirrorBandX0();                       // 与绘制/容量同源左界（开始槽右缘+8）
    if(a_pnt.x<iX0 || a_pnt.y<0 || a_pnt.y>=rc.Height()) return -1;
    int iIdx=(a_pnt.x-iX0)/QT_SYSAREA_ICON_W;
    int iOff=(a_pnt.x-iX0)%QT_SYSAREA_ICON_W;
    if(iOff>=16 || iIdx<0 || iIdx>=(int)m_aTray.GetSize() || iIdx>=TrayCapacity()) return -1;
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

// 单条目点击转发（镜像带/系统三联共用，FR-5.3）：主路径=回调三元组 PostMessage
//（Shell_NotifyIcon 回调契约 wParam=uID、lParam=鼠标消息；单击=WM_LBUTTONDOWN+
// WM_LBUTTONUP 两连发、双击=DBLCLK、右键=WM_RBUTTONUP）；hOwner 无效/uMsg 缺→按
// rcBtn 中心换算坐标向 ToolbarWindow32 PostMessage 鼠标消息兜底；仍无→忽略本次。
// 全部 PostMessage 不等待
void CSysAreaWnd::ForwardItemClick(const QT_TRAY_ITEM& a_itm,UINT a_uMouseMsg,BOOL a_bClickSeq){
    if(a_itm.hOwner && ::IsWindow(a_itm.hOwner) && a_itm.uMsg){
        ::PostMessage(a_itm.hOwner,a_itm.uMsg,a_itm.uID,a_uMouseMsg);
        if(a_bClickSeq && a_uMouseMsg==WM_LBUTTONDOWN)
            ::PostMessage(a_itm.hOwner,a_itm.uMsg,a_itm.uID,WM_LBUTTONUP);
        return;
    }
    if(m_hTrayToolbar && ::IsWindow(m_hTrayToolbar) && !::IsRectEmpty(&a_itm.rcBtn)){
        POINT ptBtn={(a_itm.rcBtn.left+a_itm.rcBtn.right)/2,(a_itm.rcBtn.top+a_itm.rcBtn.bottom)/2};
        ::PostMessage(m_hTrayToolbar,a_uMouseMsg,0,MAKELPARAM(ptBtn.x,ptBtn.y));
        if(a_bClickSeq && a_uMouseMsg==WM_LBUTTONDOWN)
            ::PostMessage(m_hTrayToolbar,WM_LBUTTONUP,0,MAKELPARAM(ptBtn.x,ptBtn.y));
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
    int iCap=0,iChevX,iPowX,iNetX,iVolX;
    CalcLayout(iCap,iChevX,iPowX,iNetX,iVolX);      // 镜像带容量（系统三联在场性取上拍快照，下拍自校准）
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
                    HICON hSrc=NULL;
                    BOOL bParsed=FALSE;
                    // dwData→远端读 64B→校验式解析（探测两候选取先通过者）
                    if(tbBtn.dwData){
                        BYTE byData[64]={0};
                        SIZE_T cbRead=0;
                        if(::ReadProcessMemory(hProc,(LPCVOID)tbBtn.dwData,byData,sizeof(byData),&cbRead) && cbRead==sizeof(byData))
                            bParsed=QtParseTrayData(byData,itmTray.hOwner,itmTray.uID,itmTray.uMsg,hSrc);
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
    Invalidate(FALSE);
    return TRUE;
}

// ==================== 无线网/扬声器槽交互 + 折叠托盘收起（任务1/2/4）2026.10.31 ====================

// 折叠托盘溢出窗在场则收起（任务4）：经真实 chevron 按钮收（与弹开同一条 BM_CLICK 路径，
// explorer 自行维护弹/收切换态，对称可靠）；chevron 断链兜底 WM_CLOSE。不在场零动作
void CSysAreaWnd::CloseOverflowIfVisible(){
    HWND hOvf=::FindWindow(_T("NotifyIconOverflowWindow"),NULL);
    if(!hOvf || !::IsWindowVisible(hOvf)) return;
    if(m_hChevron && ::IsWindow(m_hChevron)) ::PostMessage(m_hChevron,BM_CLICK,0,0);
    else ::PostMessage(hOvf,WM_CLOSE,0,0);
}

// 折叠托盘溢出窗在场探测（任务6 2026.11.03）：该窗属 explorer，与 m_hChevron 链无关，
// 在场期间贴边收缩须豁免——光标移向它必然离开主窗保持区，轮询/LEAVE 收缩先藏主窗会
// 经 CloseSysPopups 把它连带收走（托盘图标点不到=缺陷②）。FindWindow+可见性直查，
// 无实例状态零开销（m_wndSysArea 句柄未建时同样安全），static 供 m_wndSysArea 实例调用
BOOL CSysAreaWnd::IsTrayOverflowOpen(){
    HWND hOvf=::FindWindow(_T("NotifyIconOverflowWindow"),NULL);
    return (hOvf && ::IsWindowVisible(hOvf))?TRUE:FALSE;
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

BEGIN_MESSAGE_MAP(CCalFlyoutWnd, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEACTIVATE()
    ON_WM_LBUTTONDOWN()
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
        CRect rcW(12+iCol*32,36,12+(iCol+1)*32,60);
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
        CRect rcDay(12+iCol*32,60+iRow*32,12+(iCol+1)*32,60+(iRow+1)*32);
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
        pDraw->DrawText(sDay,&rcDay,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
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
    if(iBtn==0 && point.x>=12 && point.y>=60){
        int iCol=(point.x-12)/32,iRow=(point.y-60)/32;
        if(iCol<7 && iRow<6){
            int iCell=iRow*7+iCol;
            int iDayNum=iCell-QtDayOfWeek(m_iDispYear,m_iDispMonth,1)+1;
            if(iDayNum>=1 && iDayNum<=QtDaysInMonth(m_iDispYear,m_iDispMonth)) iDay=iCell;
        }
    }
    if(iBtn!=m_iHoverBtn || iDay!=m_iHoverDay){
        m_iHoverBtn=iBtn;
        m_iHoverDay=iDay;
        Invalidate(FALSE);
    }
}

// 离窗清悬停（NOACTIVATE 窗收不到失活通知，显式 TrackMouseEvent 武装）
void CCalFlyoutWnd::OnMouseLeave(){
    if(m_iHoverDay!=-1 || m_iHoverBtn!=0){
        m_iHoverDay=-1;
        m_iHoverBtn=0;
        Invalidate(FALSE);
    }
}

// 自关闭轮询（同音量/热点窗口径）：任意鼠标键按下且实光标本窗与时钟槽保持区外→收。
// 时钟槽整条=保持区：槽位左键是弹/收 toggle，先收会把"收"变"重开"（闪烁，同 2026.10.31 槽位先例）
void CCalFlyoutWnd::OnTimer(UINT_PTR nIDEvent){
    if(nIDEvent!=QT_CALFLY_TIMER){ CWnd::OnTimer(nIDEvent); return; }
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
    CWnd::OnDestroy();
    KillTimer(QT_CALFLY_TIMER);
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
void CSysAreaWnd::TrackClockMenu(CPoint a_pntScreen){
    CMenu menu;
    if(!menu.CreatePopupMenu()) return;
    menu.AppendMenu(MF_STRING,1,QtLS(QT_TXT_SYS_DATE_SETTINGS));
    menu.AppendMenu(MF_STRING,2,QtLS(QT_TXT_SYS_TIMEZONE));
    if(m_pOwner){ m_pOwner->SetForegroundWindow(); m_pOwner->m_bCtxMenuOpen=TRUE; }   // 前台属主+收缩挂起（与窗口列表菜单同口径）
    int iCmd=menu.TrackPopupMenu(TPM_RETURNCMD|TPM_RIGHTBUTTON,a_pntScreen.x,a_pntScreen.y,this);
    if(m_pOwner) m_pOwner->m_bCtxMenuOpen=FALSE;
    PostMessage(WM_NULL);                                // TrackPopupMenu 收尾惯例
    if(iCmd==1) ::ShellExecute(GetSafeHwnd(),_T("open"),_T("ms-settings:dateandtime"),NULL,NULL,SW_SHOWNORMAL);
    else if(iCmd==2) ::ShellExecute(GetSafeHwnd(),_T("open"),_T("ms-settings:timezone"),NULL,NULL,SW_SHOWNORMAL);
}

// 收起系统区全部弹出物：折叠托盘+音量弹出窗+月历浮窗（任务4；月历 v1.0.90）。收缩钩子
//（ShrinkAtEdge）与 QuickTool 任意位置点击（PreTranslateMessage）两条收口路径共用
//（无条件编译：两处调用点在 QuickToolDlg.cpp，x86 构建同样要链接）
void CSysAreaWnd::CloseSysPopups(){
    if(m_wndCalFlyout.GetSafeHwnd()) m_wndCalFlyout.DestroyWindow();   // v1.0.90 月历浮窗（公共区，x86 同在）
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
    if(PtInStartSlot(point)){                        // v1.0.93 首判：开始槽 toggle 弹/收菜单（置于 HitClock 之前，槽在最左无重叠）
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
        if(m_hChevron && ::IsWindow(m_hChevron)) ::PostMessage(m_hChevron,BM_CLICK,0,0);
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

// 悬停三态（FR-A4/AC-3）：变才重绘+TME_LEAVE 武装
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
    }
}

// 离窗：清开始槽悬停/按下态（TME_LEAVE 回执）
void CSysAreaWnd::OnMouseLeave(){
    if(m_bStartHover || m_bStartPressed){
        m_bStartHover=FALSE;
        m_bStartPressed=FALSE;
        InvalidateRect(StartSlotRect(),FALSE);
    }
}
