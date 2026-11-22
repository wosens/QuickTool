#include "stdafx.h"
#include "EdgeBarWnd.h"

// ==================== 贴边收缩边条窗口 2026.10.21 ====================

#define QT_EDGEBAR_W    6       // 边条宽（更纤细 2026.10.21）
#define QT_EDGE_HOT     6       // 唤出热区外扩像素

// 跨文件取证日志（实现在 QuickToolDlg.cpp，紧随 QtPunchLog：旗标/文件句柄/时间戳格式
// 共用，exe 旁 QTL_log.flag 才启用、缺省零开销）2026.11.04
void QtEdgeBarLog(LPCTSTR a_szFmt,...);

// v1.0.107 遮挡方取证/对抗压制助手（实现在 QuickToolDlg.cpp，stdafx.h 声明）：
// FindCovering=z 上方第一个构成遮挡外来窗；LogCoverOffender=身份行；SuppressCover=压底
HWND QtFindCoveringWnd(HWND a_hSelf,int a_iMinW,int a_iMinH);
void QtLogCoverOffender(LPCTSTR a_szTag,HWND a_hOff,HWND a_hSelf);
BOOL QtSuppressCoverWnd(HWND a_hSelf,HWND a_hOff,LPCTSTR a_szTag);

static DWORD g_dwEdgeSuppressTick=0;              // 边条对抗压制限频基准（300ms，同主窗收紧档）2026.11.04

BEGIN_MESSAGE_MAP(CEdgeBarWnd, CWnd)
    ON_WM_PAINT()
    ON_WM_MOUSEMOVE()
END_MESSAGE_MAP()

CEdgeBarWnd::CEdgeBarWnd(){
    m_iScreenHeight=0;
    m_bLeft=FALSE;
    m_iCoverStreak=0;
}

CEdgeBarWnd::~CEdgeBarWnd(){
}

// 创建边条窗口（置顶、工具窗、无任务栏；默认贴右缘，具体位置由 AlignToWindow 按主窗口对齐）
BOOL CEdgeBarWnd::CreateEdgeBar(CWnd* a_pOwner, int a_iScreenHeight, int a_iBarHeight){
    m_iScreenHeight=a_iScreenHeight;
    int iBarH=a_iBarHeight;
    if(iBarH<60) iBarH=120;                     // 异常兜底
    int iTop=(m_iScreenHeight-iBarH)/2;
    if(iTop<0) iTop=0;
    BOOL bOk=CreateEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,_T("STATIC"),_T("QTEdgeBar"),
        WS_POPUP,GetScreenWidth()-QT_EDGEBAR_W,iTop,QT_EDGEBAR_W,iBarH,
        a_pOwner?a_pOwner->GetSafeHwnd():NULL,NULL);
    if(bOk) ShowWindow(SW_SHOWNOACTIVATE);
    return bOk;
}

// 收缩时把边条与主窗口对齐 2026.10.22：
// 贴哪侧随主窗口（贴左缘→边条贴左缘，贴右缘→贴右缘），
// 高度=主窗口高、top=主窗口 top，保证把手与主窗口位置一一对应
void CEdgeBarWnd::AlignToWindow(CWnd* a_pOwner){
    if(!GetSafeHwnd() || !a_pOwner || !a_pOwner->GetSafeHwnd()) return;
    CRect rcWin;
    a_pOwner->GetWindowRect(&rcWin);
    int iScreenWidth=GetScreenWidth();
    int iScreenHeight=GetScreenHeight();
    // 主窗口左右缘哪个更贴近屏幕边缘就贴哪侧（容差 8 像素，与贴边判定一致）；
    // 两缘都不贴时保持原侧（此时主窗口不会收缩）——原实现无条件 m_bLeft=bNearLeft，
    // 与注释不符且默认归右，改为真保持原侧，iX 随实际侧别（FR-4.2）2026.11.06
    BOOL bNearLeft =(rcWin.left<=8);
    BOOL bNearRight=(rcWin.right>=iScreenWidth-8);
    if(bNearLeft) m_bLeft=TRUE;
    else if(bNearRight) m_bLeft=FALSE;
    int iX;
    if(m_bLeft){
        iX=0;                                   // 左缘：边条紧贴左缘，热区向屏幕内
    }else{
        iX=iScreenWidth-QT_EDGEBAR_W;           // 右缘：紧贴右缘
    }
    int iY=rcWin.top;
    if(iY<0) iY=0;
    int iH=rcWin.Height();
    if(iH<10) iH=10;
    if(iY>iScreenHeight-iH) iY=iScreenHeight-iH;    // 纵向夹取统一以条高 iH（原误用宽度常量 QT_EDGEBAR_W 的死夹取已删，FR-4.3）2026.11.06
    SetWindowPos(NULL,iX,iY,QT_EDGEBAR_W,iH,SWP_NOZORDER|SWP_NOACTIVATE);
}

// 前台是否有独占全屏程序 2026.10.22：前台窗口矩形完全覆盖主屏且不是桌面/排除窗口
// （DX 独占全屏时系统不合成普通窗口，边条需让出 TOPMOST，退出全屏后由周期维护恢复）
BOOL CEdgeBarWnd::IsForegroundFullScreen(HWND a_hExclude){
    HWND hFore=::GetForegroundWindow();
    if(!hFore || hFore==a_hExclude) return FALSE;
    if(hFore==GetShellWindow()) return FALSE;                   // 桌面/Shell 不算全屏程序
    // 样式过滤 2026.10.28：带标题栏/最大化样式的前台窗口绝非 DX 独占全屏——最大化普通
    // 窗口矩形(-8,-8,1928,1088)同样盖满主屏，此前纯矩形判据把它误判为独占全屏，
    // OnTimer 每 200ms 摘主窗/边条 TOPMOST，主窗被前台最大化窗口盖住（"鼠标一到主窗
    // 窗口就消失/闪"的直接成因）；DX 独占全屏窗口是无边框 POPUP，无这些样式
    LONG_PTR lStyle=::GetWindowLongPtr(hFore,GWL_STYLE);
    if(lStyle & (WS_CAPTION|WS_MAXIMIZE)) return FALSE;
    CRect rcFore;
    if(!::GetWindowRect(hFore,rcFore)) return FALSE;            // 高权限窗口取不到矩形：保守视为非全屏
    return rcFore.left<=0 && rcFore.top<=0
        && rcFore.right>=GetSystemMetrics(SM_CXSCREEN)
        && rcFore.bottom>=GetSystemMetrics(SM_CYSCREEN);
}

// 边条上方是否有其它进程的可见窗口遮挡 2026.11.04（v1.0.101）：与主窗
// CQuickToolDlg::IsCoveredAbove 同语义。v1.0.107 改为 QtFindCoveringWnd 非空判断
// （单一事实源，遍历/跳过规则与主窗同源，阈值 2x2px 适配 6px 窄条）
BOOL CEdgeBarWnd::IsCoveredByForeign(){
    if(!GetSafeHwnd() || !IsWindowVisible()) return FALSE;
    return QtFindCoveringWnd(m_hWnd,2,2)!=NULL;
}

// 永久置顶维护 2026.10.22：TOPMOST 被系统/其它窗口操作丢掉时立即补回；
// a_bAllow=FALSE（DX 独占全屏）摘除 TOPMOST 让位全屏，全屏结束后自动恢复。
// 仅在状态与目标不符时才动窗口，供 200ms 周期调用不闪烁
// v1.0.101 2026.11.04 补带内顶回（任务栏式遮挡解除）：TOPMOST 位已亮但带内 z 序被
// 其它进程 TOPMOST 窗口压住（把手被盖表现为「放不上去」）——重申 HWND_TOPMOST 重新
// 插到置顶带最前；不激活不闪烁；DX 让位分支原样（a_bAllow=FALSE 时绝不顶回）
void CEdgeBarWnd::EnsureTopmost(BOOL a_bAllow){
    if(!GetSafeHwnd()) return;
    if(QtThreadInMenuMode()) return;    // 菜单模态期冻结 z 序操作（同主窗 EnsureMainTopmost，v1.0.105）：重申带顶会压住 #32768 菜单窗
    if(QtDragInProgress()) return;      // 拖放进行期同冻结（v1.0.119，同主窗）：拖文件唤出期重申/压制会打断源进程拖放模态循环
    // v1.0.111 输入法让位闸（同主窗）：搜索框输中文期（本进程持焦+输入法开启态/候选窗
    // 在场）边条重申带顶可能盖到被拖到屏缘的候选窗——重申两处停火；下方检测/计败/
    // 取证/压制链照常（遮挡方取证黑名单已挡输入法族窗，不会误压候选窗）
    BOOL bIme=QtImeHoldAbove(m_hWnd,NULL) || QtImeSoftHold();
    BOOL bTop=(GetExStyle()&WS_EX_TOPMOST)!=0;
    if(a_bAllow && !bTop && !bIme) SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    else if(!a_bAllow && bTop){
        SetWindowPos(&wndNoTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        m_iCoverStreak=0;                             // 让位期遮挡计数无意义，复位
    }
    else if(a_bAllow && bTop){
        // v1.0.104 每拍无条件重申 HWND_TOPMOST（同主窗）：不再以遮挡实测为触发条件——
        // IsCoveredByForeign 对无激活工具窗/穿透层有检测盲区，任务栏式每拍直接插回带顶
        // v1.0.111：输入法让位拍跳过重申（下方检测/压制照常）
        if(!bIme) SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        HWND hOff=QtFindCoveringWnd(m_hWnd,2,2);
        if(hOff){
            if(m_iCoverStreak<250) m_iCoverStreak++;  // 防长期累加回绕
            // v1.0.107 同构补齐：遮挡方身份行（streak=3/15）+ 对抗压制（streak≥3 起
            // 300ms 限频——把手被对抗窗持续反压时同样压底，出拳目标=遮挡方）
            if(m_iCoverStreak==3 || m_iCoverStreak==15)
                QtLogCoverOffender(_T("EDGE-TOP"),hOff,m_hWnd);
            if(m_iCoverStreak==3)
                QtEdgeBarLog(_T("EDGE-TOP in-band raise failing streak=3"));
            if(m_iCoverStreak>=3){
                DWORD dwNow=::GetTickCount();
                if(dwNow-g_dwEdgeSuppressTick>=300){
                    g_dwEdgeSuppressTick=dwNow;
                    if(QtSuppressCoverWnd(m_hWnd,hOff,_T("EDGE-TOP")))
                        SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
                }
            }
        }else{
            if(m_iCoverStreak!=0) QtEdgeBarLog(_T("EDGE-TOP in-band raise cleared (streak %d)"),m_iCoverStreak);   // 遮挡解除取证（含首发解除与连败后解除）
            m_iCoverStreak=0;
        }
    }else if(m_iCoverStreak!=0) m_iCoverStreak=0;
}

void CEdgeBarWnd::ShowBar(){
    if(GetSafeHwnd()){
        AlignToWindow(GetOwner());              // 每次显示前按主窗口当前位置对齐（top 一致+自动选边）2026.10.22
        EnsureTopmost(TRUE);                    // 显示时重申置顶，防 TOPMOST 被外部丢掉 2026.10.22
        ShowWindow(SW_SHOWNOACTIVATE);
    }
}

void CEdgeBarWnd::HideBar(){
    if(GetSafeHwnd()) ShowWindow(SW_HIDE);
}

// 鼠标是否进入边条唤出热区（边条矩形外扩 QT_EDGE_HOT）
BOOL CEdgeBarWnd::HitBar(CPoint a_pntScreen) const{
    if(!GetSafeHwnd()) return FALSE;
    CRect rc;
    GetWindowRect(&rc);
    rc.InflateRect(QT_EDGE_HOT,QT_EDGE_HOT);
    return rc.PtInRect(a_pntScreen);
}

// 边条外观：渐变小把手 + 内缘高亮线 + 三个小点（配色随界面主题 g_eQtTheme）2026.10.21/10.22
void CEdgeBarWnd::OnPaint()
{
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    BOOL bDark=(g_eQtTheme==QT_THEME_DARK);
    // 把手渐变（与主窗标题栏同色系，随主题取色）2026.10.22
    QtGradientH(&dc,rc,
        bDark?RGB(0x1f,0x22,0x2e):RGB(0x23,0x2e,0x4a),
        bDark?RGB(0x36,0x3c,0x52):RGB(0x2e,0x51,0x8e));
    // 高亮线画在朝屏幕内侧的一缘（贴右缘时在左边，贴左缘时在右边）2026.10.22
    if(m_bLeft) dc.FillSolidRect(rc.right-1,0,1,rc.Height(),bDark?RGB(120,140,190):RGB(90,140,220));
    else        dc.FillSolidRect(0,0,1,rc.Height(),bDark?RGB(120,140,190):RGB(90,140,220));
    // 三个小点提示可唤出（宽 6px 时点为 2x2，间距 10）
    int iCx=rc.Width()/2;
    int iCy=rc.Height()/2;
    for(int i=-1;i<=1;i++){
        CRect rcDot(iCx-1,iCy+i*10-1,iCx+1,iCy+i*10+1);
        dc.FillSolidRect(rcDot,bDark?RGB(190,200,220):RGB(220,232,250));
    }
}

void CEdgeBarWnd::OnMouseMove(UINT nFlags, CPoint point)
{
    // 鼠标进入边条：立即直接唤出主窗口（事件驱动，不依赖属主 Timer 轮询）2026.10.21
    CWnd* pOwner=GetOwner();
    if(pOwner) pOwner->SendMessage(WM_APP+301,0,0);   // 同步调用主窗口唤出处理
    CWnd::OnMouseMove(nFlags, point);
}
