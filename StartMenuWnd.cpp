// StartMenuWnd.cpp：开始菜单弹出窗实现（v1.0.93）2026.11.02
// 头注释与失活规则矩阵/键盘转移表（design §4.2/§4.3）见 StartMenuWnd.h。

#include "stdafx.h"
#include "StartMenuWnd.h"
#include "SysAreaWnd.h"
#include "StartCatalog.h"

// ==================== 布局常量（逻辑像素 @100% 基准，LPx() 换算）====================
#define QT_SMMENU_DEF_W       480    // 缺省宽（C-4 决议）
#define QT_SMMENU_DEF_H       560    // 缺省高
#define QT_SMMENU_MIN_W       360    // 最小宽（拉伸钳制）
#define QT_SMMENU_MIN_H       420    // 最小高
#define QT_SMMENU_TOP_H        44    // 顶带高（内嵌搜索框 32 居中）
#define QT_SMMENU_CAP_H        30    // 自绘标题条高（v1.0.101 borderless，范式=主对话框 QT_CAPTION_H）
#define QT_SMMENU_CMM_H        64    // 常用区高
#define QT_SMMENU_TILE_W       68    // 瓦片宽
#define QT_SMMENU_TILE_H       60    // 瓦片高（24pt 图标 32px + 11pt 名称）
#define QT_SMMENU_LIST_ROW_H   34    // 搜索列表模式行高（v1.0.103：搜索期临时列表显示程序名）
#define QT_SMMENU_LIST_ICON_PT 16    // 搜索列表行图标基准（16pt=21px@100%，行高 34 内垂直居中）
#define QT_SMMENU_SB_W          6    // 搜索列表滚动条宽（轨道贴程序区右缘，v1.0.104）
#define QT_SMMENU_SB_THUMB_MIN 24    // 滚动条滑块最小高（逻辑 px，短列表也可抓）v1.0.104
#define QT_SM_CTX_DEL         2001   // 瓦片右键菜单命令：删除单条历史
#define QT_SM_CTX_CLEAR       2002   // 瓦片右键菜单命令：清空全部历史
#define QT_SM_CTX_OPENLOC     2003   // 搜索列表右键菜单命令：打开目标所在位置 v1.0.206
#define QT_SM_CTX_COPYPATH    2004   // 搜索列表右键菜单命令：复制路径 v1.0.206
#define QT_SMMENU_GRID_PAD      8    // 网格左右留白
#define QT_SMMENU_MARGIN       12    // 顶带左右边距
#define QT_SMMENU_ICON_PT      24    // 瓦片图标基准（点制：24pt=32px@100%/40px@125%/48px@150%，AC-2 口径）

// ==================== 主题配色（QtStartMenuColors，内联三目先例口径）====================
struct QT_SM_COLORS {
    COLORREF crBk, crBkAlt, crText, crTextDim, crBorder, crHover, crSel, crSelBorder,
             crAccent, crEditBk, crSep;
};

static const QT_SM_COLORS& QtSmColors(){
    static QT_SM_COLORS s_col;
    if(g_eQtTheme==QT_THEME_DARK){
        s_col.crBk       =RGB(43,46,58);    // 与系统区带底同源
        s_col.crBkAlt    =RGB(37,40,50);
        s_col.crText     =RGB(222,226,234);
        s_col.crTextDim  =RGB(139,145,160);
        s_col.crBorder   =RGB(70,76,92);
        s_col.crHover    =RGB(58,63,80);
        s_col.crSel      =RGB(52,84,130);
        s_col.crSelBorder=RGB(80,140,220);
        s_col.crAccent   =RGB(76,150,255);
        s_col.crEditBk   =RGB(32,35,45);
        s_col.crSep      =RGB(62,67,82);
    }else{
        s_col.crBk       =RGB(249,249,251);
        s_col.crBkAlt    =RGB(240,242,246);
        s_col.crText     =RGB(28,30,36);
        s_col.crTextDim  =RGB(130,136,150);
        s_col.crBorder   =RGB(200,204,214);
        s_col.crHover    =RGB(228,236,246);
        s_col.crSel      =RGB(216,234,252);
        s_col.crSelBorder=RGB(0,120,215);
        s_col.crAccent   =RGB(0,120,215);
        s_col.crEditBk   =RGB(255,255,255);
        s_col.crSep      =RGB(220,224,232);
    }
    return s_col;
}

// ==================== CSearchEdit ====================

BEGIN_MESSAGE_MAP(CSearchEdit, CEdit)
    ON_WM_KEYDOWN()
    ON_WM_PAINT()
    ON_WM_SETFOCUS()
    ON_WM_KILLFOCUS()
    // 验证阶段修复（2026.11.03）：EN_CHANGE 用 REFLECT_EX 并返回 FALSE 放行父窗——
    // 原 REFLECT 版会把通知整体吃掉，CStartMenuWnd::OnEditChange（实时过滤 FR-B3）永不触发
    ON_CONTROL_REFLECT_EX(EN_CHANGE, OnChange)
END_MESSAGE_MAP()

CSearchEdit::CSearchEdit(){
    m_pMenuWnd=NULL;
}

CSearchEdit::~CSearchEdit(){
}

// ↑/↓/Enter/Esc 转发属主（键盘状态机入口，§4.3）；其余按键走编辑框默认行为
void CSearchEdit::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags){
    if((nChar==VK_UP || nChar==VK_DOWN || nChar==VK_RETURN || nChar==VK_ESCAPE) && m_pMenuWnd){
        CStartMenuWnd* pMenu=(CStartMenuWnd*)m_pMenuWnd;
        pMenu->OnEditKeyDown(nChar);
        return;
    }
    Default();
}

// 空文本灰色占位（FR-B3 搜索提示；EM_SETCUEBANNER 无 comctl6 保证故自绘）
// v1.0.103 残迹根因修复：占位改在 EM_GETRECT 格式矩形内绘制（与原生文本行完全同位）——
// 原先按全客户区 DT_VCENTER 定位与原生重绘带垂直错位，点击后原生只重绘文本行带，
// 带外下半截占位残留在其上
void CSearchEdit::OnPaint(){
    Default();                                     // 编辑框原生绘制（含背景/边框/文本/光标）
    if(GetWindowTextLength()>0) return;
    CString sHint=QtLS(QT_TXT_SM_SEARCH_HINT);
    if(sHint.IsEmpty()) return;
    CRect rc;
    SendMessage(EM_GETRECT,0,(LPARAM)&rc);         // 编辑框格式矩形（原生文本行所在带）
    CDC* pDC=GetDC();
    if(pDC){
        int iDc=pDC->SaveDC();
        pDC->SetBkMode(TRANSPARENT);
        pDC->SetTextColor((g_eQtTheme==QT_THEME_DARK)?RGB(139,145,160):RGB(140,145,158));
        CFont* pFt=GetFont();
        if(pFt) pDC->SelectObject(pFt);
        pDC->DrawText(sHint,&rc,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        pDC->RestoreDC(iDc);
        ReleaseDC(pDC);
    }
}

// 聚焦/失焦整幅重绘兜底：占位与原生文本行同位后，点击/切走时局部擦写不再留残迹
void CSearchEdit::OnSetFocus(CWnd* pOldWnd){
    Default();                                     // 原生处理（建光标）
    Invalidate(FALSE);
}

void CSearchEdit::OnKillFocus(CWnd* pNewWnd){
    Default();                                     // 原生处理（销光标）
    Invalidate(FALSE);
}

// 文本空↔非空切换：重画以显示/隐藏占位；返回 FALSE=通知继续送父窗（OnEditChange→Refilter）
BOOL CSearchEdit::OnChange(){
    Invalidate(FALSE);
    return FALSE;   // 验证阶段修复：REFLECT_EX 语义，勿改 TRUE（会重新吃掉父窗路由）
}

// ==================== CStartMenuWnd ====================

BEGIN_MESSAGE_MAP(CStartMenuWnd, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_CONTEXTMENU()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_MOUSEWHEEL()
    ON_WM_KEYDOWN()
    ON_WM_CHAR()
    ON_WM_ACTIVATE()
    ON_WM_KILLFOCUS()
    ON_WM_SYSCOMMAND()
    ON_WM_NCCALCSIZE()
    ON_WM_NCHITTEST()
    ON_WM_GETMINMAXINFO()
    ON_WM_SIZE()
    ON_WM_MOVE()
    ON_WM_TIMER()
    ON_WM_DESTROY()
    ON_WM_CTLCOLOR()
    ON_CONTROL(EN_CHANGE, QT_SMMENU_IDC_SEARCH, OnEditChange)
END_MESSAGE_MAP()

CStartMenuWnd::CStartMenuWnd(){
    m_pOwner=NULL;
    m_hMainWnd=NULL;
    m_hFgPrev=NULL;
    m_iDpi=96;
    ZeroMemory(&m_tiTip,sizeof(m_tiTip));
    m_szTipText[0]=_T('\0');
    m_bTipShown=FALSE;
    m_iTipPendIdx=-1;
    m_bTipPendPin=FALSE;
    m_eZone=QT_SM_Z_SEARCH;
    m_iSel=0;
    m_iSelCommon=0;
    m_iScrollRow=0;
    m_iCols=1;
    m_bSearchLayout=FALSE;
    m_iHoverList=-1;
    m_iHoverCommon=-1;
    m_bCloseHover=FALSE;
    m_bRectDirty=FALSE;
    m_bModalGuard=FALSE;
    m_bScrollDrag=FALSE;                // 滚动条滑块拖动态 v1.0.104
    m_iScrollDragOff=0;                 // 拖动抓取点偏移 v1.0.104
}

CStartMenuWnd::~CStartMenuWnd(){
    // CBrush/CFont 析构自清；窗口已走 OnDestroy 收口（不在此做窗口操作）
}

// 窗体类注册（CS_DROPSHADOW 阴影；GetClassInfo 守卫防重复注册）
static BOOL QtSmRegisterWndClass(){
    WNDCLASS wc={0};
    if(::GetClassInfo(AfxGetInstanceHandle(),QT_SMMENU_CLASS,&wc)) return TRUE;
    wc.style=CS_DROPSHADOW|CS_SAVEBITS;
    wc.lpfnWndProc=::DefWindowProc;                // MFC CreateEx 挂 AfxWndProc 子类化
    wc.hInstance=AfxGetInstanceHandle();
    wc.hCursor=::LoadCursor(NULL,IDC_ARROW);
    wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);    // 实际 OnEraseBkgnd/OnPaint 全覆写
    wc.lpszClassName=QT_SMMENU_CLASS;
    return ::RegisterClass(&wc)!=0;
}

// 标题栏随暗主题（DWMWA_USE_IMMERSIVE_DARK_MODE：19044=19，新系统=20，动态绑定失败无害）
// v1.0.98：恢复标准标题栏后亮暗主题观感统一 2026.11.03
void QtSmApplyDarkCaption(HWND a_hWnd){
    typedef HRESULT (WINAPI *FnDwmSetWA)(HWND,DWORD,LPCVOID,DWORD);
    static FnDwmSetWA pFn=NULL;
    if(!pFn) pFn=(FnDwmSetWA)::GetProcAddress(::GetModuleHandle(_T("dwmapi.dll")),"DwmSetWindowAttribute");
    if(!pFn || !a_hWnd) return;
    BOOL bDark=(g_eQtTheme==QT_THEME_DARK)?TRUE:FALSE;
    if(FAILED(pFn(a_hWnd,19,&bDark,sizeof(bDark))))   // Win10 19044 生效档
        pFn(a_hWnd,20,&bDark,sizeof(bDark));          // Win11/新 SDK 生效档（失败仅无深色标题）
}

// 单例创建（v1.0.94 由 Create 拆出）：仅首次建窗（窗体+搜索框+tooltip 一次建好），之后
// 开/关只是 Show/Hide 复用——消除高频开关的窗口反复销毁重建与每次重新抢前台
BOOL CStartMenuWnd::EnsureCreated(CSysAreaWnd* a_pOwner, CRect a_rcSlot){
    if(GetSafeHwnd()!=NULL){ m_rcSlot=a_rcSlot; return TRUE; }   // 已建：直接复用
    CWnd* pMain=a_pOwner->GetOwner();              // 主窗（无 owner 回退 parent，VS2015 语义）
    if(!pMain || !pMain->GetSafeHwnd()) return FALSE;
    m_hMainWnd=pMain->GetSafeHwnd();
    CClientDC dc(pMain);
    m_iDpi=dc.GetDeviceCaps(LOGPIXELSY);
    // 窗体矩形：持久化优先（异常值弃用），缺省=底贴区带顶/左对齐槽左
    CRect rcWnd;
    if(!LoadRect(rcWnd)) rcWnd=CalcDefaultRect(a_rcSlot);
    if(!QtSmRegisterWndClass()) return FALSE;
    // 11pt 界面字体（NFR-2，惰性一次）
    if(!m_ftUi.GetSafeHandle()){
        NONCLIENTMETRICS ncm={0};
        ncm.cbSize=sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
        LOGFONT lf=ncm.lfMessageFont;
        lf.lfHeight=-Pt(11);
        m_ftUi.CreateFontIndirect(&lf);
    }
    m_brEditBk.CreateSolidBrush(QtSmColors().crEditBk);
    // v1.0.101 borderless（范式=主对话框）：去 WS_CAPTION|WS_SYSMENU，仅留 WS_THICKFRAME 供
    // 缩放循环；WM_NCCALCSIZE 吞边框（客户区=窗口矩形）后 DWM 右/下半透明玻璃边彻底消失——
    // v1.0.98「恢复标准标题栏」方案经 DWMWA_EXTENDED_FRAME_BOUNDS 实测无效（玻璃边仍在，
    // 2026.11.04 基线 GWR/EFB=648/632 宽差 16px）。标题条/× 由客户区自绘（DrawCaptionBar），
    // 拖动/拉伸由 OnNcHitTest 手工路由
    if(!CreateEx(WS_EX_TOOLWINDOW,QT_SMMENU_CLASS,QtLS(QT_TXT_SM_TITLE),
        WS_POPUP|WS_THICKFRAME|WS_CLIPCHILDREN,rcWnd,pMain,0)) return FALSE;
    QtSmApplyDarkCaption(m_hWnd);
    // 搜索框（无边框；边框由 OnPaint 在顶带画）
    CRect rcEdit=m_rcTopBand;
    m_editSearch.Create(WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,rcEdit,this,QT_SMMENU_IDC_SEARCH);
    m_editSearch.SetMenuWnd(this);
    m_editSearch.SetFont(&m_ftUi);
    RecalcLayout();
    // tooltip（tracking 直显；固定缓冲防悬空指针——CMyIconListCtrl 2026.10.28 转储教训）
    if(m_tip.Create(this,TTS_ALWAYSTIP|TTS_NOPREFIX)){
        ZeroMemory(&m_tiTip,sizeof(m_tiTip));
        m_tiTip.cbSize=sizeof(m_tiTip);
        m_tiTip.uFlags=TTF_ABSOLUTE|TTF_TRACK|TTF_TRANSPARENT;
        m_tiTip.hwnd=m_hWnd;
        m_tiTip.uId=1;
        m_tiTip.lpszText=m_szTipText;
        m_tip.SendMessage(TTM_ADDTOOL,0,(LPARAM)&m_tiTip);
        m_tip.SetMaxTipWidth(360);
        m_tip.Activate(TRUE);
    }
    return TRUE;
}

// 复用弹出（v1.0.94 单例化）：重新定位→刷新 DPI/主题资源→复位状态→记前台→显示抢焦点
// →焦点入搜索框→数据刷新（与原 Create 弹出链等价）2026.11.03
void CStartMenuWnd::Open(CRect a_rcSlot){
    if(GetSafeHwnd()==NULL) return;
    m_rcSlot=a_rcSlot;
    SetWindowText(QtLS(QT_TXT_SM_TITLE));          // 单例复用期语言/主题可能已切换：标题即时换词 2026.11.03
    QtSmApplyDarkCaption(m_hWnd);
    CClientDC dc(this);
    int iDpiNew=dc.GetDeviceCaps(LOGPIXELSY);
    if(iDpiNew!=m_iDpi){                          // 单例生命周期长于单次弹出：DPI 变化重建字体
        m_iDpi=iDpiNew;
        if(m_ftUi.GetSafeHandle()) m_ftUi.DeleteObject();
        NONCLIENTMETRICS ncm={0};
        ncm.cbSize=sizeof(ncm);
        SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
        LOGFONT lf=ncm.lfMessageFont;
        lf.lfHeight=-Pt(11);
        m_ftUi.CreateFontIndirect(&lf);
        if(m_editSearch.GetSafeHwnd()) m_editSearch.SetFont(&m_ftUi);
    }
    m_brEditBk.DeleteObject();                    // 主题可能在收起期切换：每次弹出重取底色
    m_brEditBk.CreateSolidBrush(QtSmColors().crEditBk);
    // 位置/尺寸：持久化优先（异常值弃用），缺省=底贴区带顶/左对齐槽左（主窗可能已移动）
    CRect rcWnd;
    if(!LoadRect(rcWnd)) rcWnd=CalcDefaultRect(a_rcSlot);
    SetWindowPos(NULL,rcWnd.left,rcWnd.top,rcWnd.Width(),rcWnd.Height(),
        SWP_NOACTIVATE|SWP_NOZORDER);
    m_bSearchLayout=FALSE;                        // 每次弹出复位瓦片布局（SetWindowText 不触发 EN_CHANGE，Refilter 不跑）
    RecalcLayout();
    // 状态复位（等价全新弹出）：搜索清空（EN_CHANGE 走 Refilter 缺省视图）+选中/滚动/悬停归零
    if(m_editSearch.GetSafeHwnd()) m_editSearch.SetWindowText(_T(""));
    m_iSel=0;
    m_iSelCommon=0;
    m_iScrollRow=0;
    m_iHoverList=-1;
    m_iHoverCommon=-1;
    m_bCloseHover=FALSE;                          // × 悬停态随弹出复位（隐藏期不保证 MOUSELEAVE，验证 Agent 提出补）
    m_eZone=QT_SM_Z_SEARCH;
    m_bModalGuard=FALSE;
    // 激活链（FR-B2/AC-7）：先记前台→显示激活抢前台→焦点入搜索框，再做数据接线
    //（首开池构建元数据耗时不再延迟弹窗；预建计时器正常情况下已提前就绪）
    m_hFgPrev=::GetForegroundWindow();
    ShowWindow(SW_SHOWNORMAL);
    SetForegroundWindow();
    m_editSearch.SetFocus();
    // 数据接线：池（TTL 缓存）→缺省视图（Recent 时间倒序，v3 M2 定案）
    // v1.0.200：池从未建过（启动预建未及完成/被跳过）不再同步 EnsureIndex 全量建池
    // （数百条 .lnk 解链秒级，杀软/冷盘 20s+，是首开慢的根因）——改起后台线程重建，
    // 窗口即显列表暂空，建毕主窗 OnCatalogRebuilt 首填分支换池并现场 Refilter 填充；
    // 异步在建中（预建已起）同样即显空窗等通知；线程起不来（资源枯竭/主窗失效）才
    // 回退同步建池保底（首开有数据，慢总比空强）
    if(!g_theCatalog.IsIndexReady() && !g_theCatalog.IsBuildingAsync()){
        HWND hMain=(m_hMainWnd && ::IsWindow(m_hMainWnd))?m_hMainWnd:NULL;
        if(hMain && g_theCatalog.BeginRebuildAsync(hMain)){
            QtEdgeBarLog(_T("SM-OPEN firstfill async kick=1 (empty view until rebuilt)"));   // 取证（QTL_log.flag 门控）v1.0.200
            m_aView.RemoveAll();                    // 池未建→空视图（选区/滚动已在上方归零）
            Invalidate(FALSE);
            return;                                 // 建毕通知走主窗换池+现场刷新，此处不再接线
        }
        QtEdgeBarLog(_T("SM-OPEN firstfill async kick=0 fallback sync"));                     // 取证（QTL_log.flag 门控）v1.0.200
    }
    g_theCatalog.EnsureIndex(FALSE);
    g_theCatalog.DefaultView(m_aView);
    Invalidate(FALSE);
}

// 池重建后现场刷新（v1.0.200）：首开触发的后台建池完成时窗口正开着——保留当前搜索词
// 重取视图（空=DefaultView 缺省；非空=Query 过滤），选区/滚动随 Refilter 归零；Refilter
// 只失效程序区，常用区/顶带靠整窗 Invalidate 补（PIN 绘制每拍现取 PinIndex，无缓存失效）
void CStartMenuWnd::RefreshData(){
    if(!IsOpen()) return;
    CString sText;
    if(m_editSearch.GetSafeHwnd()) m_editSearch.GetWindowText(sText);
    QtEdgeBarLog(_T("SM-REFRESH text='%s'"),(LPCTSTR)sText);   // 取证（QTL_log.flag 门控）v1.0.200
    Refilter(sText);
    Invalidate(FALSE);
}

// 统一收起（幂等）：tooltip/计时收口→焦点归还→SaveRect→SW_HIDE（v1.0.94 单例化：窗体
// 保留复用不再销毁；真正销毁只在进程收尾 DestroyMenuWindow）2026.11.03
void CStartMenuWnd::CloseMenu(){
    if(GetSafeHwnd()==NULL || !IsWindowVisible()) return;   // 未建/未开：幂等返回
    if(m_bScrollDrag){                              // 滑块拖动中收窗（Esc/失活/×）：系统随 SW_HIDE 强制撤捕获但标志残留——不清则下次开窗后无按键的移动即触发 stale 拖动（独立审查 v1.0.104 抓获）
        m_bScrollDrag=FALSE;
        if(GetCapture()==this) ReleaseCapture();
    }
    HideTip();
    KillTimer(QT_SMMENU_TIP_TIMER);
    HWND hFocus=::GetFocus();
    BOOL bFocusInMenu=FALSE;
    if(hFocus){
        for(HWND hWalk=hFocus;hWalk;hWalk=::GetParent(hWalk)){
            if(hWalk==m_hWnd){ bFocusInMenu=TRUE; break; }
        }
    }
    // 焦点归还（§4.2⑦）：焦点在菜单树内且前前台窗有效（非自身）→还前台
    if(bFocusInMenu && m_hFgPrev && ::IsWindow(m_hFgPrev) && m_hFgPrev!=m_hWnd)
        ::SetForegroundWindow(m_hFgPrev);
    if(m_bRectDirty) SaveRect();                  // 收起即落盘（原 OnDestroy 职责上移）
    ShowWindow(SW_HIDE);
}

// 进程收尾单点销毁（v1.0.94 单例化配套）：属主析构链调用——对象仍存活、派生类消息映射
// 可达时走 OnDestroy（落盘/图标清理）；~CWnd 自动销毁链上派生类消息映射已不可达 2026.11.03
void CStartMenuWnd::DestroyMenuWindow(){
    if(GetSafeHwnd()==NULL) return;
    if(IsWindowVisible()) CloseMenu();            // 开着：先走一遍焦点归还+落盘收口
    DestroyWindow();
}

// ==================== 布局 ====================

// 三段矩形+自绘标题条+列数+编辑框摆位+滚动钳制（OnSize/创建共用）
void CStartMenuWnd::RecalcLayout(){
    CRect rc;
    GetClientRect(&rc);
    m_rcCaption=CRect(rc.left,rc.top,rc.right,rc.top+LPx(QT_SMMENU_CAP_H));   // v1.0.101 borderless 自绘标题条
    m_rcTopBand=CRect(rc.left,m_rcCaption.bottom,rc.right,m_rcCaption.bottom+LPx(QT_SMMENU_TOP_H));
    m_rcCommon=CRect(rc.left,rc.bottom-LPx(QT_SMMENU_CMM_H),rc.right,rc.bottom);
    m_rcList=CRect(rc.left,m_rcTopBand.bottom,rc.right,m_rcCommon.top);
    int iAvail=m_rcList.Width()-LPx(QT_SMMENU_GRID_PAD)*2;
    m_iCols=(m_bSearchLayout)?1:(iAvail/LPx(QT_SMMENU_TILE_W));   // 搜索列表模式单列整行 2026.11.04
    if(m_iCols<1) m_iCols=1;
    if(m_editSearch.GetSafeHwnd()){
        CRect rcEdit(rc.left+LPx(QT_SMMENU_MARGIN),m_rcTopBand.top+LPx(6),
                     rc.right-LPx(QT_SMMENU_MARGIN),m_rcTopBand.bottom-LPx(6));
        m_editSearch.MoveWindow(rcEdit);
    }
    // 滚动钳制（列数变化后可视行数变化）
    int iRows=(int)m_aView.GetSize()/m_iCols+(((int)m_aView.GetSize()%m_iCols)>0?1:0);
    int iMaxScroll=iRows-VisibleRows();
    if(iMaxScroll<0) iMaxScroll=0;
    if(m_iScrollRow>iMaxScroll) m_iScrollRow=iMaxScroll;
    if(m_iScrollRow<0) m_iScrollRow=0;
}

CRect CStartMenuWnd::ListTileRect(int a_iIdx) const {
    int iRow=a_iIdx/m_iCols, iCol=a_iIdx%m_iCols;
    if(m_bSearchLayout){                          // 列表模式：整行宽（图标+程序名）2026.11.04
        CRect rc(m_rcList.left+LPx(QT_SMMENU_GRID_PAD),
                 m_rcList.top+LPx(QT_SMMENU_GRID_PAD)+(iRow-m_iScrollRow)*LPx(QT_SMMENU_LIST_ROW_H),
                 0,0);
        // v1.0.104：滚动条显示时行右缘让出条宽，程序名不被轨道压住
        rc.right=m_rcList.right-LPx(QT_SMMENU_GRID_PAD)
            -((ScrollBarRect().IsRectEmpty())?0:LPx(QT_SMMENU_SB_W));
        rc.bottom=rc.top+LPx(QT_SMMENU_LIST_ROW_H);
        return rc;
    }
    CRect rc(m_rcList.left+LPx(QT_SMMENU_GRID_PAD)+iCol*LPx(QT_SMMENU_TILE_W),
             m_rcList.top+LPx(QT_SMMENU_GRID_PAD)+(iRow-m_iScrollRow)*LPx(QT_SMMENU_TILE_H),
             0,0);
    rc.right=rc.left+LPx(QT_SMMENU_TILE_W);
    rc.bottom=rc.top+LPx(QT_SMMENU_TILE_H);
    return rc;
}

CRect CStartMenuWnd::CommonTileRect(int a_iPin) const {
    CRect rc(m_rcCommon.left+LPx(QT_SMMENU_GRID_PAD)+a_iPin*LPx(QT_SMMENU_TILE_W),
             m_rcCommon.top+LPx(2),
             0,0);
    rc.right=rc.left+LPx(QT_SMMENU_TILE_W);
    rc.bottom=rc.top+LPx(QT_SMMENU_TILE_H);
    return rc;
}

int CStartMenuWnd::HitListTile(CPoint a_pnt) const {
    if((int)m_aView.GetSize()<=0) return -1;
    CRect rcSb=ScrollBarRect();
    if(!rcSb.IsRectEmpty() && rcSb.PtInRect(a_pnt)) return -1;   // 滚动条区不命中瓦片（悬停/右键一致）v1.0.104
    int iRowH=LPx(m_bSearchLayout?QT_SMMENU_LIST_ROW_H:QT_SMMENU_TILE_H);
    if(a_pnt.y<m_rcList.top+LPx(QT_SMMENU_GRID_PAD)) return -1;
    int iRow=(a_pnt.y-m_rcList.top-LPx(QT_SMMENU_GRID_PAD))/iRowH;
    if(iRow<0 || iRow>=VisibleRows()) return -1;
    if(m_bSearchLayout){                          // 列表模式：整行命中无列 2026.11.04
        if(a_pnt.x<m_rcList.left || a_pnt.x>=m_rcList.right) return -1;
        int iIdx=(iRow+m_iScrollRow)*m_iCols;     // 视口行+滚动偏移=绝对下标（与瓦片分支同式；漏加则滚动后点击/悬停/右键全错位——独立审查 v1.0.104 抓获）
        if(iIdx<0 || iIdx>=(int)m_aView.GetSize()) return -1;
        return iIdx;
    }
    int iCol=(a_pnt.x-m_rcList.left-LPx(QT_SMMENU_GRID_PAD))/LPx(QT_SMMENU_TILE_W);
    int iOff=(a_pnt.x-m_rcList.left-LPx(QT_SMMENU_GRID_PAD))%LPx(QT_SMMENU_TILE_W);
    if(iCol<0 || iCol>=m_iCols || iOff<0) return -1;
    int iIdx=(iRow+m_iScrollRow)*m_iCols+iCol;
    if(iIdx<0 || iIdx>=(int)m_aView.GetSize()) return -1;
    return iIdx;
}

int CStartMenuWnd::HitCommonTile(CPoint a_pnt) const {
    for(int iPin=0;iPin<4;iPin++){
        if(CommonTileRect(iPin).PtInRect(a_pnt)) return iPin;
    }
    return -1;
}

int CStartMenuWnd::VisibleRows() const {
    int iH=m_rcList.Height()-LPx(QT_SMMENU_GRID_PAD)*2;
    int iRowH=LPx(m_bSearchLayout?QT_SMMENU_LIST_ROW_H:QT_SMMENU_TILE_H);
    int iRows=iH/iRowH;
    return (iRows<1)?1:iRows;
}

// 选中项滚入视野（键盘跟随）
void CStartMenuWnd::EnsureVisible(int a_iIdx){
    if(m_iCols<1) m_iCols=1;
    int iRow=a_iIdx/m_iCols;
    if(iRow<m_iScrollRow) m_iScrollRow=iRow;
    else if(iRow>=m_iScrollRow+VisibleRows()) m_iScrollRow=iRow-VisibleRows()+1;
    if(m_iScrollRow<0) m_iScrollRow=0;
}

// 滚动行数上限（v1.0.104）：总行数-可视行数，不足一屏记 0（滚动条不显示）
int CStartMenuWnd::ListScrollMax() const {
    int iCount=(int)m_aView.GetSize();
    if(iCount<=0 || m_iCols<1) return 0;
    int iRows=iCount/m_iCols+((iCount%m_iCols)>0?1:0);
    int iMax=iRows-VisibleRows();
    return (iMax<0)?0:iMax;
}

// 滚动条轨道矩形（v1.0.104）：仅搜索列表模式且行数超一屏时贴程序区右缘整高；空矩形=不显示
CRect CStartMenuWnd::ScrollBarRect() const {
    if(!m_bSearchLayout || ListScrollMax()<=0) return CRect(0,0,0,0);
    return CRect(m_rcList.right-LPx(QT_SMMENU_SB_W),m_rcList.top,
                 m_rcList.right,m_rcList.bottom);
}

// 滚动条滑块矩形（v1.0.104）：高=轨道*可视/总行（最小 QT_SMMENU_SB_THUMB_MIN），
// 顶=滚动进度线性映射，几何与 OnPaint/命中/拖动共用同一份
CRect CStartMenuWnd::ScrollThumbRect() const {
    CRect rcTrack=ScrollBarRect();
    if(rcTrack.IsRectEmpty()) return rcTrack;
    int iCount=(int)m_aView.GetSize();
    int iVis=VisibleRows();
    int iTrackH=rcTrack.Height()-LPx(2);              // 上下各留 1px
    int iThumbH=MulDiv(iTrackH,iVis,iCount);
    if(iThumbH<LPx(QT_SMMENU_SB_THUMB_MIN)) iThumbH=LPx(QT_SMMENU_SB_THUMB_MIN);
    if(iThumbH>iTrackH) iThumbH=iTrackH;
    int iSpan=iTrackH-iThumbH;
    int iThumbY=rcTrack.top+LPx(1)+((iSpan>0)?MulDiv(iSpan,m_iScrollRow,ListScrollMax()):0);
    return CRect(rcTrack.left+LPx(1),iThumbY,rcTrack.right-LPx(1),iThumbY+iThumbH);
}

// 滑块顶客户 y→滚动行号（v1.0.104 拖动映射）：滑块行程线性反演，钳制交给 ScrollToRow
int CStartMenuWnd::RowFromThumbPos(int a_iYThumbTop) const {
    CRect rcTrack=ScrollBarRect();
    if(rcTrack.IsRectEmpty()) return m_iScrollRow;
    int iThumbH=ScrollThumbRect().Height();
    int iSpan=rcTrack.Height()-LPx(2)-iThumbH;
    if(iSpan<=0) return 0;
    return MulDiv(a_iYThumbTop-rcTrack.top-LPx(1),ListScrollMax(),iSpan);
}

// 钳制设滚动首行（v1.0.104）：变化才重绘程序区（滚动条轨道在 m_rcList 内一并刷新）
void CStartMenuWnd::ScrollToRow(int a_iRow){
    int iMax=ListScrollMax();
    if(a_iRow<0) a_iRow=0;
    if(a_iRow>iMax) a_iRow=iMax;
    if(a_iRow!=m_iScrollRow){
        m_iScrollRow=a_iRow;
        InvalidateRect(m_rcList,FALSE);
    }
}

// ==================== 视图/键盘状态机 ====================

// 实时过滤（FR-B3/AC-9）：空=恢复缺省（Recent 倒序）；非空=大小写不敏感子串+临时切列表布局
//（v1.0.103：搜索期列表模式显示程序名，清空搜索恢复瓦片网格）
void CStartMenuWnd::Refilter(const CString& a_sText){
    CString sText=a_sText;
    sText.Trim(_T(" \t"));
    m_bSearchLayout=!sText.IsEmpty();
    if(m_bScrollDrag){                            // 视图重建使滑块几何失效：拖动即中止 v1.0.104
        m_bScrollDrag=FALSE;
        if(GetCapture()==this) ReleaseCapture();
    }
    if(sText.IsEmpty()) g_theCatalog.DefaultView(m_aView);
    else g_theCatalog.Query(sText,m_aView);
    m_iSel=0;
    m_iScrollRow=0;
    RecalcLayout();                               // m_iCols=1（列表模式）+滚动钳制
    InvalidateRect(m_rcList,FALSE);
}

// 区切换：Z_SEARCH=焦点入编辑框；LIST/COMMON=焦点回窗体（窗体收 OnKeyDown/OnChar）
void CStartMenuWnd::EnterZone(QT_SM_ZONE a_eZone){
    m_eZone=a_eZone;
    if(a_eZone==QT_SM_Z_SEARCH){
        if(m_editSearch.GetSafeHwnd()) m_editSearch.SetFocus();
    }else{
        SetFocus();
    }
    Invalidate(FALSE);
}

// 搜索框键盘入口（CSearchEdit 转发：↑↓Enter/Esc）
void CStartMenuWnd::OnEditKeyDown(UINT a_nChar){
    if(a_nChar==VK_ESCAPE){ CloseMenu(); return; }
    if(a_nChar==VK_UP){                                     // →常用区第 1 项（AC-13a）
        m_iSelCommon=0;
        EnterZone(QT_SM_Z_COMMON);
        return;
    }
    if(a_nChar==VK_DOWN){                                   // →程序区首项；空列表同向跳过直达常用区（v1 M-2）
        if((int)m_aView.GetSize()>0){
            m_iSel=0;
            EnsureVisible(0);
            EnterZone(QT_SM_Z_LIST);
        }else{
            m_iSelCommon=0;
            EnterZone(QT_SM_Z_COMMON);
        }
        return;
    }
    if(a_nChar==VK_RETURN){
        if((int)m_aView.GetSize()>0){                       // 搜索框 Enter=激活程序区首项（C-12；空列表无操作）
            m_iSel=0;
            ActivateSelected();
        }
        return;
    }
}

// 垂直循环导航（§4.3 转移表逐行；空列表同向跳过 v1 M-2）
void CStartMenuWnd::NavigateVert(int a_iDir){
    int iCount=(int)m_aView.GetSize();
    if(m_eZone==QT_SM_Z_SEARCH){
        if(a_iDir>0){
            if(iCount>0){ m_iSel=0; EnsureVisible(0); EnterZone(QT_SM_Z_LIST); }
            else { m_iSelCommon=0; EnterZone(QT_SM_Z_COMMON); }
        }else{
            m_iSelCommon=0;
            EnterZone(QT_SM_Z_COMMON);
        }
        return;
    }
    if(m_eZone==QT_SM_Z_LIST){
        if(a_iDir>0){
            int iNew=m_iSel+m_iCols;
            if(iNew>=iCount){ m_iSelCommon=0; EnterZone(QT_SM_Z_COMMON); }   // 末排→常用区（AC-13e）
            else { m_iSel=iNew; EnsureVisible(m_iSel); Invalidate(FALSE); }
        }else{
            int iNew=m_iSel-m_iCols;
            if(iNew<0) EnterZone(QT_SM_Z_SEARCH);                            // 首排→搜索框（AC-13c）
            else { m_iSel=iNew; EnsureVisible(m_iSel); Invalidate(FALSE); }
        }
        return;
    }
    // QT_SM_Z_COMMON
    if(a_iDir>0){ EnterZone(QT_SM_Z_SEARCH); return; }                       // ↓→搜索框（AC-13g）
    if(iCount>0){ m_iSel=iCount-1; EnsureVisible(m_iSel); EnterZone(QT_SM_Z_LIST); }   // ↑→程序区最后一项（AC-13f）
    else EnterZone(QT_SM_Z_SEARCH);                                          // 空列表同向跳过（v1 M-2）
}

// 行内 ←/→：边界停住不回绕（C-12）；列表模式单列无横向导航 2026.11.04
void CStartMenuWnd::NavigateHorz(int a_iDir){
    if(m_eZone==QT_SM_Z_LIST){
        if(m_bSearchLayout) return;
        int iNew=m_iSel+a_iDir;
        if(iNew<0) iNew=0;
        if(iNew>=(int)m_aView.GetSize()) iNew=(int)m_aView.GetSize()-1;
        if(iNew!=m_iSel){ m_iSel=iNew; EnsureVisible(m_iSel); Invalidate(FALSE); }
    }else if(m_eZone==QT_SM_Z_COMMON){
        int iNew=m_iSelCommon+a_iDir;
        if(iNew<0) iNew=0;
        if(iNew>3) iNew=3;
        if(iNew!=m_iSelCommon){ m_iSelCommon=iNew; Invalidate(FALSE); }
    }
}

// Enter：按当前区激活（搜索框=程序区首项）
void CStartMenuWnd::ActivateSelected(){
    if(m_eZone==QT_SM_Z_SEARCH){
        if((int)m_aView.GetSize()>0) ActivateIndex(0);
        return;
    }
    if(m_eZone==QT_SM_Z_LIST){
        if(m_iSel>=0 && m_iSel<(int)m_aView.GetSize()) ActivateIndex(m_iSel);
        return;
    }
    ActivatePin(m_iSelCommon);
}

// LIST/COMMON 持焦键盘（§4.3 转移表；可打印字符经 OnChar 回搜索框）
void CStartMenuWnd::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags){
    switch(nChar){
    case VK_UP:    NavigateVert(-1); return;
    case VK_DOWN:  NavigateVert(1); return;
    case VK_LEFT:  NavigateHorz(-1); return;
    case VK_RIGHT: NavigateHorz(1); return;
    case VK_RETURN: ActivateSelected(); return;
    case VK_ESCAPE: CloseMenu(); return;
    default:
        CWnd::OnKeyDown(nChar,nRepCnt,nFlags);
        return;
    }
}

// 可打印字符（LIST/COMMON 持焦时）→回搜索框续输（Win 开始菜单同款）
void CStartMenuWnd::OnChar(UINT nChar, UINT nRepCnt, UINT nFlags){
    if(m_eZone!=QT_SM_Z_SEARCH && nChar>=0x20){
        EnterZone(QT_SM_Z_SEARCH);
        if(m_editSearch.GetSafeHwnd()){
            int iLen=m_editSearch.GetWindowTextLength();
            m_editSearch.SetSel(iLen,iLen);
            m_editSearch.SendMessage(WM_CHAR,nChar,0);
        }
        return;
    }
    CWnd::OnChar(nChar,nRepCnt,nFlags);
}

// ==================== 启动/激活 ====================

// 视图下标激活：模态闸（确认/错误框属本窗，失活规则不当作外部点击收窗）+成功收起（C-10）
void CStartMenuWnd::ActivateIndex(int a_iViewIdx){
    if(a_iViewIdx<0 || a_iViewIdx>=(int)m_aView.GetSize()) return;
    HideTip();
    KillTimer(QT_SMMENU_TIP_TIMER);
    m_bModalGuard=TRUE;
    BOOL bOk=g_theCatalog.Activate(m_aView[a_iViewIdx],GetSafeHwnd());
    m_bModalGuard=FALSE;
    if(bOk) CloseMenu();                            // 启动后自动收起（C-10 决议；失败保持供重试/Esc）
}

void CStartMenuWnd::ActivatePin(int a_iPin){
    if(a_iPin<0 || a_iPin>3) return;
    HideTip();
    KillTimer(QT_SMMENU_TIP_TIMER);
    int iPool=g_theCatalog.PinIndex(a_iPin);
    if(iPool<0) return;
    m_bModalGuard=TRUE;
    BOOL bOk=g_theCatalog.Activate(iPool,GetSafeHwnd());
    m_bModalGuard=FALSE;
    if(bOk) CloseMenu();
}

// ==================== 鼠标 ====================

void CStartMenuWnd::OnLButtonDown(UINT nFlags, CPoint point){
    UNREFERENCED_PARAMETER(nFlags);
    HideTip();
    KillTimer(QT_SMMENU_TIP_TIMER);
    if(GetSmCloseRect().PtInRect(point)){ CloseMenu(); return; }   // 自绘标题 ×（v1.0.101 borderless，NCHITTEST 已让路 HTCLIENT）
    {   // 滚动条（v1.0.104，先于瓦片命中）：抓滑块=SetCapture 拖动；点轨道=整页翻动（标准滚动条行为）
        CRect rcSb=ScrollBarRect();
        if(!rcSb.IsRectEmpty() && rcSb.PtInRect(point)){
            CRect rcThumb=ScrollThumbRect();
            if(rcThumb.PtInRect(point)){
                m_bScrollDrag=TRUE;
                m_iScrollDragOff=point.y-rcThumb.top;
                SetCapture();
                ScrollToRow(RowFromThumbPos(point.y-m_iScrollDragOff));
            }else{
                ScrollToRow(m_iScrollRow+((point.y>rcThumb.bottom)?VisibleRows():-VisibleRows()));
            }
            return;
        }
    }
    int iHit=HitListTile(point);
    if(iHit>=0){ ActivateIndex(iHit); return; }     // 点击启动（FR-B10/AC-11）
    int iPin=HitCommonTile(point);
    if(iPin>=0){ ActivatePin(iPin); return; }
    // 其余区域（标题条 HTCAPTION 拖动/搜索框子窗）不在此处理
}

// 滚动条滑块拖动收尾（v1.0.104）：松键即停（SetCapture 由系统随 ReleaseCapture 归还）。
// 失效列表：捕获期悬停态不刷新，拖动始于瓦片上方时其高亮残留——释放即整区重绘清悬停
void CStartMenuWnd::OnLButtonUp(UINT nFlags, CPoint point){
    UNREFERENCED_PARAMETER(nFlags);
    UNREFERENCED_PARAMETER(point);
    if(m_bScrollDrag){
        m_bScrollDrag=FALSE;
        if(GetCapture()==this) ReleaseCapture();
        m_iHoverList=-1;                             // 拖动期悬停态不可信，一并清
        InvalidateRect(m_rcList,FALSE);
    }
}

// ==================== 瓦片右键菜单（v1.0.103：删除/清空最近历史）====================

// ---- v1.0.206 右键「打开目标所在位置/复制路径」共用助手（文件内 static，不外露）----
// 启动对象→可定位本地目标：非绝对路径（::{GUID}/ms-settings:/control.exe/.cpl/qt:*
// 伪指令）返回空串→菜单两项灰显；.lnk 经 IShellLink 解链取目标（解不出/目标空返回
// 空串）。语义同主窗 CQuickToolDlg::GetShortcutTargetPath（此处无法直调，独立实现）
static CString QtSmResolveTarget(const CString& a_sPath){
    CString sPath=a_sPath;
    sPath.Trim();
    if(sPath.GetLength()<3 || sPath.GetAt(1)!=_T(':') || sPath.GetAt(2)!=_T('\\')) return CString();
    if(sPath.Right(4).CompareNoCase(_T(".lnk"))!=0) return sPath;
    IShellLink* pLink=NULL;
    if(FAILED(::CoCreateInstance(CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,IID_IShellLink,(void**)&pLink)) || !pLink)
        return CString();
    IPersistFile* pFile=NULL;
    if(FAILED(pLink->QueryInterface(IID_IPersistFile,(void**)&pFile)) || !pFile){
        pLink->Release();
        return CString();
    }
    CString sTarget;
    if(SUCCEEDED(pFile->Load(sPath,STGM_READ))){
        TCHAR szBuf[MAX_PATH]={0};
        if(SUCCEEDED(pLink->GetPath(szBuf,MAX_PATH,NULL,SLGP_RAWPATH))) sTarget=szBuf;
    }
    pFile->Release();
    pLink->Release();
    return sTarget;
}

// 文本入剪贴板（语义同主窗 CQuickToolDlg::CopyTextToClipboard；全局分配失败/接管
// 失败均 GlobalFree 收口，防泄漏）
static void QtSmCopyTextToClipboard(HWND a_hWnd,const CString& a_sText){
    if(a_sText.IsEmpty()) return;
    if(!::OpenClipboard(a_hWnd)) return;
    ::EmptyClipboard();
    int iCount=a_sText.GetLength()+1;
    HGLOBAL hGlobal=::GlobalAlloc(GMEM_MOVEABLE,iCount*sizeof(TCHAR));
    if(hGlobal!=NULL){
        LPTSTR lpszData=(LPTSTR)::GlobalLock(hGlobal);
        if(lpszData!=NULL){
            _tcscpy_s(lpszData,iCount,(LPCTSTR)a_sText);
            ::GlobalUnlock(hGlobal);
            UINT uFormat=(sizeof(TCHAR)==sizeof(WCHAR))?CF_UNICODETEXT:CF_TEXT;
            if(::SetClipboardData(uFormat,hGlobal)==NULL) ::GlobalFree(hGlobal);   // 系统接管失败时释放
        }else{
            ::GlobalFree(hGlobal);
        }
    }
    ::CloseClipboard();
}

// 删除/清空后刷新当前视图：取搜索框现词走 Refilter（空词=恢复缺省 Recent，非空=保持过滤）
void CStartMenuWnd::RefreshView(){
    CString sText;
    if(m_editSearch.GetSafeHwnd()) m_editSearch.GetWindowText(sText);
    Refilter(sText);
}

// 瓦片右键（瓦片/列表两模式同源 HitListTile）：「删除」删该条最近历史（无历史灰显），
// 「清空」先确认框二次确认再清全部。m_bModalGuard 包菜单/确认框模态期——否则夺焦即触发
// 失活收窗矩阵（模态闸先例=ActivatePin）；TPM_RETURNCMD 同步取选中项（主窗菜单先例）。
// v1.0.115：程序区矩形内无图标空白（空槽/网格空位）也弹菜单——未命中图标时「删除」禁用
// （空键灰显）、「清空」保留；程序区外（搜索框/顶带/PIN/底带）仍不弹
// v1.0.206：新增「打开目标所在位置/复制路径」（与树/窗口列表同名项统一）：未命中条目或
// 目标非本地文件（::{GUID}/ms-settings:/control.exe/.cpl/qt:* 伪指令、.lnk 解链失败或
// 目标不存在）两项灰显；命中本地文件则 explorer /select 定位（目录直开）/复制解析后
// 完整目标路径入剪贴板（与树右键「复制路径」同语义）
void CStartMenuWnd::OnContextMenu(CWnd* pWnd, CPoint point){
    UNREFERENCED_PARAMETER(pWnd);
    if(point.x<0 && point.y<0) return;            // 键盘 Shift+F10 无锚点：不弹
    CPoint pntClient=point;
    ScreenToClient(&pntClient);
    int iIdx=HitListTile(pntClient);
    if(iIdx<0 && !m_rcList.PtInRect(pntClient)) return;   // 程序区外右键：无菜单；区内空白：弹（删除禁用）
    CString sKey;                                 // 空白处/条目已失效=空键：「删除」禁用
    CString sTarget;                              // v1.0.206：可定位本地目标（空=两项灰显）
    if(iIdx>=0){
        QT_APP_ITEM* pItem=g_theCatalog.Item(m_aView[iIdx]);
        if(pItem){ sKey=pItem->sKey; sTarget=QtSmResolveTarget(pItem->sPath); }
    }
    HideTip();
    KillTimer(QT_SMMENU_TIP_TIMER);
    m_bModalGuard=TRUE;
    int iCmd=0;
    {
        CMenu menu;
        if(menu.CreatePopupMenu()){
            menu.AppendMenu(MF_STRING|(sKey.IsEmpty()?MF_GRAYED:(g_theCatalog.HasRecent(sKey)?MF_ENABLED:MF_GRAYED)),
                QT_SM_CTX_DEL,QtLS(QT_TXT_SM_MENU_DEL));
            menu.AppendMenu(MF_STRING|(sTarget.IsEmpty()?MF_GRAYED:MF_ENABLED),
                QT_SM_CTX_OPENLOC,QtLS(QT_TXT_SM_MENU_OPENLOC));   // v1.0.206：与树/窗口列表同名项统一
            menu.AppendMenu(MF_STRING|(sTarget.IsEmpty()?MF_GRAYED:MF_ENABLED),
                QT_SM_CTX_COPYPATH,QtLS(QT_TXT_SM_MENU_COPYPATH));
            menu.AppendMenu(MF_SEPARATOR);
            menu.AppendMenu(MF_STRING,QT_SM_CTX_CLEAR,QtLS(QT_TXT_SM_MENU_CLEAR));
            iCmd=menu.TrackPopupMenu(TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,point.x,point.y,this);
        }
    }
    m_bModalGuard=FALSE;
    if(iCmd==QT_SM_CTX_DEL && !sKey.IsEmpty()){   // 空键双保险：灰显已挡，防键盘/异常路径
        g_theCatalog.DeleteRecent(sKey);
        RefreshView();
    }else if(iCmd==QT_SM_CTX_CLEAR){
        m_bModalGuard=TRUE;
        UINT uRet=MessageBox(QtLS(QT_TXT_SM_CLEAR_CONFIRM),QtAppTitle(),MB_OKCANCEL|MB_ICONWARNING);
        m_bModalGuard=FALSE;
        if(uRet==IDOK){
            g_theCatalog.ClearRecent();
            RefreshView();
        }
    }else if(iCmd==QT_SM_CTX_OPENLOC && !sTarget.IsEmpty()){   // v1.0.206：目录直开/文件 explorer /select 定位选中
        UINT uAttr=::GetFileAttributes(sTarget);
        if(uAttr!=INVALID_FILE_ATTRIBUTES && (uAttr&FILE_ATTRIBUTE_DIRECTORY)){
            ::ShellExecute(GetSafeHwnd(),_T("open"),sTarget,NULL,NULL,SW_SHOWNORMAL);
        }else{
            ::ShellExecute(GetSafeHwnd(),_T("open"),_T("explorer.exe"),_T("/select,")+sTarget,NULL,SW_SHOWNORMAL);
        }
        QtEdgeBarLog(_T("SM-CTX openloc target=%s"),sTarget);   // QTL_log.flag 门控
    }else if(iCmd==QT_SM_CTX_COPYPATH && !sTarget.IsEmpty()){  // v1.0.206：解析后完整目标路径入剪贴板
        QtSmCopyTextToClipboard(GetSafeHwnd(),sTarget);
    }
}

void CStartMenuWnd::OnMouseMove(UINT nFlags, CPoint point){
    UNREFERENCED_PARAMETER(nFlags);
    TRACKMOUSEEVENT tme={0};
    tme.cbSize=sizeof(tme);
    tme.dwFlags=TME_LEAVE;
    tme.hwndTrack=m_hWnd;
    ::TrackMouseEvent(&tme);                        // 每次移动重武装
    if(m_bScrollDrag){                              // 滑块拖动跟手（Capture 在，窗外移动也映射）v1.0.104
        ScrollToRow(RowFromThumbPos(point.y-m_iScrollDragOff));
        return;
    }
    BOOL bHotClose=GetSmCloseRect().PtInRect(point);   // × 悬停两态（红底白叉）
    if(bHotClose!=m_bCloseHover){
        m_bCloseHover=bHotClose;
        InvalidateRect(m_rcCaption,FALSE);
    }
    int iHover=HitListTile(point);
    int iPin=HitCommonTile(point);
    if(iHover!=m_iHoverList || iPin!=m_iHoverCommon){
        m_iHoverList=iHover;
        m_iHoverCommon=iPin;
        InvalidateRect(m_rcList,FALSE);             // 变才重绘
        InvalidateRect(m_rcCommon,FALSE);
        // tooltip：换目标即收，新目标重起稳定计时
        HideTip();
        KillTimer(QT_SMMENU_TIP_TIMER);
        if(iHover>=0 || iPin>=0){
            m_iTipPendIdx=(iHover>=0)?iHover:iPin;
            m_bTipPendPin=(iHover<0);
            SetTimer(QT_SMMENU_TIP_TIMER,QT_SMMENU_TIP_DELAY,NULL);
        }
    }
}

void CStartMenuWnd::OnMouseLeave(){
    if(m_bScrollDrag) return;                       // 拖动中不清悬停态（Capture 期 LEAVE 不来，防御）v1.0.104
    HideTip();
    KillTimer(QT_SMMENU_TIP_TIMER);
    if(m_bCloseHover){ m_bCloseHover=FALSE; InvalidateRect(m_rcCaption,FALSE); }   // × 悬停复位
    if(m_iHoverList!=-1 || m_iHoverCommon!=-1){
        m_iHoverList=-1;
        m_iHoverCommon=-1;
        Invalidate(FALSE);
    }
}

// 逐行滚动（C-11；滚动条 v1.0.104 起：搜索列表超一屏自绘显示）
BOOL CStartMenuWnd::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt){
    UNREFERENCED_PARAMETER(nFlags);
    UNREFERENCED_PARAMETER(pt);
    if((int)m_aView.GetSize()<=0) return TRUE;
    int iMaxScroll=ListScrollMax();                 // v1.0.104 统一走共用上限（瓦片网格同式）
    if(iMaxScroll<=0) return TRUE;
    int iNew=m_iScrollRow+((zDelta<0)?1:-1);
    if(iNew<0) iNew=0;
    if(iNew>iMaxScroll) iNew=iMaxScroll;
    if(iNew!=m_iScrollRow){
        m_iScrollRow=iNew;
        InvalidateRect(m_rcList,FALSE);
    }
    return TRUE;
}

// Tooltip 稳定计时到点直显
void CStartMenuWnd::OnTimer(UINT_PTR nIDEvent){
    if(nIDEvent!=QT_SMMENU_TIP_TIMER){ CWnd::OnTimer(nIDEvent); return; }
    KillTimer(QT_SMMENU_TIP_TIMER);
    if(m_iTipPendIdx>=0) ShowTip(m_iTipPendIdx,m_bTipPendPin);
}

// ==================== Tooltip（tracking 直显，固定缓冲）====================

void CStartMenuWnd::ShowTip(int a_iIdx, BOOL a_bPin){
    if(!m_tip.GetSafeHwnd()) return;
    CString sTip;
    if(a_bPin){
        static const QT_TXT aPinTip[4]={QT_TXT_SM_TIP_CONTROL,QT_TXT_SM_TIP_SETTINGS,QT_TXT_SM_TIP_LOGOFF,QT_TXT_SM_SHUTDOWN};
        static const QT_TXT aPinName[4]={QT_TXT_SM_CONTROL_PANEL,QT_TXT_SM_SETTINGS,QT_TXT_SM_LOGOFF,QT_TXT_SM_SHUTDOWN};
        if(a_iIdx<0 || a_iIdx>3) return;
        sTip=Format(_T("%s\r\n%s"),QtLS(aPinName[a_iIdx]),QtLS(aPinTip[a_iIdx]));
    }else{
        if(a_iIdx<0 || a_iIdx>=(int)m_aView.GetSize()) return;
        QT_APP_ITEM* pItem=g_theCatalog.Item(m_aView[a_iIdx]);
        if(!pItem) return;
        if(pItem->sDesc.IsEmpty()) sTip=Format(_T("%s\r\n%s"),(LPCTSTR)pItem->sName,(LPCTSTR)pItem->sPath);
        else sTip=Format(_T("%s\r\n%s\r\n%s"),(LPCTSTR)pItem->sName,(LPCTSTR)pItem->sDesc,(LPCTSTR)pItem->sPath);
    }
    if(sTip.IsEmpty()) return;
    int iCopy=sTip.GetLength();
    if(iCopy>(int)(_countof(m_szTipText)-1)) iCopy=(int)(_countof(m_szTipText)-1);
    if(iCopy>0) memcpy(m_szTipText,(LPCTSTR)sTip,iCopy*sizeof(TCHAR));
    m_szTipText[iCopy]=_T('\0');
    m_tiTip.lpszText=m_szTipText;
    m_tip.SendMessage(TTM_UPDATETIPTEXT,0,(LPARAM)&m_tiTip);
    // 定位：光标右下（贴屏幕缘翻内侧）
    CPoint pnt;
    ::GetCursorPos(&pnt);
    int iScrnW=::GetSystemMetrics(SM_CXSCREEN);
    int iScrnH=::GetSystemMetrics(SM_CYSCREEN);
    int iX=pnt.x+16, iY=pnt.y+20;
    m_tip.SendMessage(TTM_TRACKPOSITION,0,MAKELPARAM(iX,iY));
    m_tip.SendMessage(TTM_TRACKACTIVATE,TRUE,(LPARAM)&m_tiTip);
    m_bTipShown=TRUE;
    CRect rcTip;
    m_tip.GetWindowRect(&rcTip);
    int iFixX=pnt.x+16, iFixY=pnt.y+20;
    if(iFixX+rcTip.Width()>iScrnW-4) iFixX=pnt.x-12-rcTip.Width();
    if(iFixY+rcTip.Height()>iScrnH-4) iFixY=pnt.y-8-rcTip.Height();
    if(iFixX<4) iFixX=4;
    if(iFixY<4) iFixY=4;
    if(iFixX!=rcTip.left || iFixY!=rcTip.top)
        m_tip.SendMessage(TTM_TRACKPOSITION,0,MAKELPARAM(iFixX,iFixY));
}

void CStartMenuWnd::HideTip(){
    if(!m_tip.GetSafeHwnd() || !m_bTipShown) return;
    m_tiTip.lpszText=m_szTipText;
    m_tip.SendMessage(TTM_TRACKACTIVATE,FALSE,(LPARAM)&m_tiTip);
    m_bTipShown=FALSE;
}

// ==================== 绘制 ====================

// 标题条矩形（客户区顶部 30 逻辑px；v1.0.101 borderless 自绘）
CRect CStartMenuWnd::GetSmCaptionRect() const {
    CRect rc;
    GetClientRect(&rc);
    return CRect(rc.left,rc.top,rc.right,LPx(QT_SMMENU_CAP_H));
}

// 标题条 × 钮矩形（客户坐标；右缘内缩 8/宽 26，范式=主对话框 GetCaptionCloseRect）
CRect CStartMenuWnd::GetSmCloseRect() const {
    CRect rcCap=GetSmCaptionRect();
    return CRect(rcCap.right-LPx(34),rcCap.top+LPx(4),rcCap.right-LPx(8),rcCap.bottom-LPx(4));
}

// 标题条自绘（v1.0.101 borderless；范式=主对话框 DrawCaptionBar）：底色/分隔线/左置标题/右置×
//（× 悬停红底白叉 RGB(226,74,74)，常态主题淡色叉，与瓦片同款主题色源）
void CStartMenuWnd::DrawCaptionBar(CDC* a_pDC){
    const QT_SM_COLORS& col=QtSmColors();
    a_pDC->FillSolidRect(m_rcCaption,col.crBkAlt);
    a_pDC->FillSolidRect(CRect(m_rcCaption.left,m_rcCaption.bottom-1,m_rcCaption.right,m_rcCaption.bottom),col.crSep);
    CRect rcTxt(m_rcCaption.left+LPx(12),m_rcCaption.top,m_rcCaption.left+LPx(240),m_rcCaption.bottom);
    a_pDC->SetTextColor(col.crText);
    a_pDC->DrawText(QtLS(QT_TXT_SM_TITLE),&rcTxt,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    CRect rcClose=GetSmCloseRect();
    if(m_bCloseHover){
        CPen pen(PS_SOLID,1,RGB(226,74,74));
        CBrush br(RGB(226,74,74));
        CPen* pOldPen=a_pDC->SelectObject(&pen);
        CBrush* pOldBr=a_pDC->SelectObject(&br);
        a_pDC->RoundRect(rcClose,CPoint(LPx(5),LPx(5)));
        a_pDC->SelectObject(pOldBr);
        a_pDC->SelectObject(pOldPen);
        a_pDC->SetTextColor(RGB(255,255,255));
    }else{
        a_pDC->SetTextColor(col.crTextDim);
    }
    a_pDC->DrawText(_T("✕"),&rcClose,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
}

BOOL CStartMenuWnd::OnEraseBkgnd(CDC* pDC){
    CRect rc;
    GetClientRect(&rc);
    pDC->FillSolidRect(rc,QtSmColors().crBk);
    return TRUE;
}

// 单枚瓦片：两态底（悬停/选中圆角）+图标+单行省略名
void CStartMenuWnd::DrawTile(CDC* a_pDC, const CRect& a_rc, HICON a_hIcon, LPCTSTR a_lpszName,
                             BOOL a_bHover, BOOL a_bSel){
    const QT_SM_COLORS& col=QtSmColors();
    CRect rcBlock=a_rc;
    rcBlock.InflateRect(-1,-1);
    if(a_bSel || a_bHover){
        CPen pen(PS_SOLID,1,a_bSel?col.crSelBorder:col.crHover);
        CBrush br(a_bSel?col.crSel:col.crHover);
        CPen* pOldPen=a_pDC->SelectObject(&pen);
        CBrush* pOldBrush=a_pDC->SelectObject(&br);
        a_pDC->RoundRect(rcBlock,CPoint(6,6));
        a_pDC->SelectObject(pOldPen);
        a_pDC->SelectObject(pOldBrush);
    }
    int iIcon=Pt(QT_SMMENU_ICON_PT);
    if(a_hIcon){
        int iX=a_rc.left+(a_rc.Width()-iIcon)/2;
        int iY=a_rc.top+LPx(6);
        ::DrawIconEx(a_pDC->GetSafeHdc(),iX,iY,a_hIcon,iIcon,iIcon,0,NULL,DI_NORMAL);
    }
    CRect rcTxt(a_rc.left+LPx(2),a_rc.bottom-LPx(22),a_rc.right-LPx(2),a_rc.bottom-LPx(2));
    a_pDC->SetBkMode(TRANSPARENT);
    a_pDC->SetTextColor(col.crText);
    a_pDC->DrawText(a_lpszName,&rcTxt,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
}

// 搜索列表模式行（v1.0.103）：图标左排+名称左排垂直居中单行省略+整行两态底（配色沿用瓦片）
void CStartMenuWnd::DrawListRow(CDC* a_pDC, const CRect& a_rc, HICON a_hIcon, LPCTSTR a_lpszName,
                                BOOL a_bHover, BOOL a_bSel){
    const QT_SM_COLORS& col=QtSmColors();
    CRect rcBlock=a_rc;
    rcBlock.InflateRect(-1,-1);
    if(a_bSel || a_bHover){
        CPen pen(PS_SOLID,1,a_bSel?col.crSelBorder:col.crHover);
        CBrush br(a_bSel?col.crSel:col.crHover);
        CPen* pOldPen=a_pDC->SelectObject(&pen);
        CBrush* pOldBrush=a_pDC->SelectObject(&br);
        a_pDC->RoundRect(rcBlock,CPoint(4,4));
        a_pDC->SelectObject(pOldPen);
        a_pDC->SelectObject(pOldBrush);
    }
    int iIcon=Pt(QT_SMMENU_LIST_ICON_PT);
    if(a_hIcon){
        int iX=a_rc.left+LPx(10);
        int iY=a_rc.top+(a_rc.Height()-iIcon)/2;
        ::DrawIconEx(a_pDC->GetSafeHdc(),iX,iY,a_hIcon,iIcon,iIcon,0,NULL,DI_NORMAL);
    }
    CRect rcTxt(a_rc.left+iIcon+LPx(18),a_rc.top,a_rc.right-LPx(8),a_rc.bottom);
    a_pDC->SetBkMode(TRANSPARENT);
    a_pDC->SetTextColor(col.crText);
    a_pDC->DrawText(a_lpszName,&rcTxt,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
}

// 常用区字形自绘（主题强调色、与开始徽标同风格——零资源依赖、DPI 无损）
void CStartMenuWnd::DrawPinGlyph(CDC* a_pDC, int a_iPin, const CRect& a_rc, COLORREF a_cr){
    int iCx=a_rc.CenterPoint().x, iCy=a_rc.top+LPx(6)+Pt(QT_SMMENU_ICON_PT)/2;
    int iR=Pt(9);                                   // 字形半径（9pt≈12px@100%）
    int iPenW=Pt(2);
    if(iPenW<1) iPenW=1;
    CPen pen(PS_SOLID,iPenW,a_cr);
    CPen* pOldPen=a_pDC->SelectObject(&pen);
    CBrush br(a_cr);
    CBrush* pOldBrush=a_pDC->SelectObject(&br);
    switch(a_iPin){
    case 0:                                         // 控制面板：2×2 面板格
        {
            int iCell=iR*2/3;
            CRect rc1(iCx-iCell-1,iCy-iCell-1,iCx-1,iCy-1);
            CRect rc2(iCx+1,iCy-iCell-1,iCx+iCell+1,iCy-1);
            CRect rc3(iCx-iCell-1,iCy+1,iCx-1,iCy+iCell+1);
            CRect rc4(iCx+1,iCy+1,iCx+iCell+1,iCy+iCell+1);
            a_pDC->FillSolidRect(rc1,a_cr);
            a_pDC->FillSolidRect(rc2,a_cr);
            a_pDC->FillSolidRect(rc3,a_cr);
            a_pDC->FillSolidRect(rc4,a_cr);
        }
        break;
    case 1:                                         // 设置：齿轮（外圈+八齿+背景色中孔）
        {
            a_pDC->Ellipse(iCx-iR,iCy-iR,iCx+iR,iCy+iR);
            for(int i=0;i<8;i++){
                double fAng=i*3.14159265/4.0;
                int iX1=iCx+(int)(cos(fAng)*iR*0.7);
                int iY1=iCy+(int)(sin(fAng)*iR*0.7);
                int iX2=iCx+(int)(cos(fAng)*iR*1.3);
                int iY2=iCy+(int)(sin(fAng)*iR*1.3);
                a_pDC->MoveTo(iX1,iY1);
                a_pDC->LineTo(iX2,iY2);
            }
            CBrush brBk(QtSmColors().crBk);
            a_pDC->SelectObject(&brBk);
            int iHole=iR/3;
            a_pDC->Ellipse(iCx-iHole,iCy-iHole,iCx+iHole,iCy+iHole);
            a_pDC->SelectObject(&br);              // 归位强调色刷
        }
        break;
    case 2:                                         // 注销：人形+右向箭头
        {
            int iHead=iR/2;
            a_pDC->Ellipse(iCx-iR-iHead,iCy-iR,iCx-iR+iHead,iCy-iR+iHead*2);
            POINT apt[3]={ {iCx-iR-iHead-2,iCy+iR+2},{iCx-iR+iHead+2,iCy+iR+2},{iCx-iR,iCy-1} };   // 肩形三角
            a_pDC->Polygon(apt,3);
            int iAx=iCx+2;                          // 箭头
            a_pDC->MoveTo(iAx,iCy);
            a_pDC->LineTo(iAx+iR,iCy);
            a_pDC->MoveTo(iAx+iR-3,iCy-3);
            a_pDC->LineTo(iAx+iR,iCy);
            a_pDC->LineTo(iAx+iR-3,iCy+3);
        }
        break;
    case 3:                                         // 关机：电源符（顶部缺口圆+竖杠）
        {
            a_pDC->MoveTo(iCx,iCy-iR-2);
            a_pDC->LineTo(iCx,iCy-iR/2);
            a_pDC->Arc(iCx-iR,iCy-iR,iCx+iR,iCy+iR, iCx+iR/2,iCy-iR, iCx-iR/2,iCy-iR);   // 顶部留缺口
        }
        break;
    default:
        break;
    }
    a_pDC->SelectObject(pOldBrush);
    a_pDC->SelectObject(pOldPen);
}

void CStartMenuWnd::OnPaint(){
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    const QT_SM_COLORS& col=QtSmColors();
    // 双缓冲整幅
    CDC dcMem;
    dcMem.CreateCompatibleDC(&dc);
    CBitmap bmpMem;
    bmpMem.CreateCompatibleBitmap(&dc,rc.Width(),rc.Height());
    CBitmap* pbmpOld=dcMem.SelectObject(&bmpMem);
    dcMem.FillSolidRect(rc,col.crBk);
    CFont* pOldFt=dcMem.SelectObject(&m_ftUi);
    dcMem.SetBkMode(TRANSPARENT);
    // ---- 自绘标题条（v1.0.101 borderless）：底色+分隔线+标题+× ----
    DrawCaptionBar(&dcMem);
    // ---- 顶带：底色+搜索框描边 ----
    dcMem.FillSolidRect(m_rcTopBand,col.crBkAlt);
    if(m_editSearch.GetSafeHwnd()){
        CRect rcEdit;
        m_editSearch.GetWindowRect(&rcEdit);
        ScreenToClient(&rcEdit);
        CPen pen(PS_SOLID,1,col.crBorder);
        CPen* pOldPen=dcMem.SelectObject(&pen);
        CGdiObject* pOldBr=dcMem.SelectStockObject(NULL_BRUSH);   // 只描边：Rectangle 缺省 WHITE_BRUSH 会填充 rcEdit 内部
        dcMem.Rectangle(&rcEdit);
        if(pOldBr) dcMem.SelectObject(pOldBr);
        dcMem.SelectObject(pOldPen);
    }
    // ---- 中部程序瓦片网格 ----
    int iCount=(int)m_aView.GetSize();
    if(iCount<=0){
        dcMem.SetTextColor(col.crTextDim);
        dcMem.DrawText(QtLS(QT_TXT_SM_EMPTY),&m_rcList,DT_CENTER|DT_VCENTER|DT_SINGLELINE);   // 空态（AC-9/C-11）
    }else{
        int iIconPx=Pt(m_bSearchLayout?QT_SMMENU_LIST_ICON_PT:QT_SMMENU_ICON_PT);
        int iFirst=m_iScrollRow*m_iCols;
        int iLast=iFirst+VisibleRows()*m_iCols;
        if(iLast>iCount) iLast=iCount;
        for(int i=iFirst;i<iLast;i++){
            CRect rcTile=ListTileRect(i);
            QT_APP_ITEM* pItem=g_theCatalog.Item(m_aView[i]);
            if(!pItem) continue;
            HICON hIcon=g_theCatalog.ItemIcon(m_aView[i],iIconPx);
            if(m_bSearchLayout){                  // 搜索期列表行（v1.0.103）
                DrawListRow(&dcMem,rcTile,hIcon,pItem->sName,
                    (m_iHoverList==i),(m_eZone==QT_SM_Z_LIST && m_iSel==i));
            }else{
                DrawTile(&dcMem,rcTile,hIcon,pItem->sName,
                    (m_iHoverList==i),(m_eZone==QT_SM_Z_LIST && m_iSel==i));
            }
        }
    }
    // ---- 搜索列表模式滚动条（v1.0.104）：超一屏时程序区右缘轨道+滑块（抓取/拖动见 OnLButtonDown/OnMouseMove）----
    {
        CRect rcSb=ScrollBarRect();
        if(!rcSb.IsRectEmpty()){
            dcMem.FillSolidRect(rcSb,col.crBkAlt);                                          // 轨道=顶带底色
            dcMem.FillSolidRect(CRect(rcSb.left,rcSb.top,rcSb.left+1,rcSb.bottom),col.crSep);   // 左缘 1px 分隔
            dcMem.FillSolidRect(ScrollThumbRect(),col.crAccent);                            // 滑块=强调色
        }
    }
    // ---- 底部常用区：分隔线+四枚 PIN ----
    dcMem.FillSolidRect(CRect(m_rcCommon.left,m_rcCommon.top,m_rcCommon.right,m_rcCommon.top+1),col.crSep);
    static const QT_TXT aPinName[4]={QT_TXT_SM_CONTROL_PANEL,QT_TXT_SM_SETTINGS,QT_TXT_SM_LOGOFF,QT_TXT_SM_SHUTDOWN};
    for(int iPin=0;iPin<4;iPin++){
        CRect rcTile=CommonTileRect(iPin);
        DrawTile(&dcMem,rcTile,NULL,QtLS(aPinName[iPin]),
            (m_iHoverCommon==iPin),(m_eZone==QT_SM_Z_COMMON && m_iSelCommon==iPin));
        DrawPinGlyph(&dcMem,iPin,rcTile,col.crAccent);
    }
    // ---- 外框 1px 主题描边 ----
    // v1.0.96 根因修复：Rectangle=当前笔画边+当前刷填充，dcMem 此前从未选刷（默认
    // WHITE_BRUSH），此处会把整幅位图内部填白，盖掉上文顶带底色/程序瓦片/空态文案/
    // 常用区全部内容——表现为「弹出只有搜索框」。改选 NULL_BRUSH 只描边不填充。
    {
        CPen pen(PS_SOLID,1,col.crBorder);
        CPen* pOldPen=dcMem.SelectObject(&pen);
        CGdiObject* pOldBr=dcMem.SelectStockObject(NULL_BRUSH);
        dcMem.Rectangle(rc.left,rc.top,rc.right,rc.bottom);
        if(pOldBr) dcMem.SelectObject(pOldBr);
        dcMem.SelectObject(pOldPen);
    }
    dcMem.SelectObject(pOldFt);
    dc.BitBlt(rc.left,rc.top,rc.Width(),rc.Height(),&dcMem,0,0,SRCCOPY);
    dcMem.SelectObject(pbmpOld);
}

// ==================== 焦点/失活规则（R1 核心）====================

// 失活规则矩阵（§4.2）：激活者根=主窗且左键按下（点击致活）→不关（交主窗点击路径收口）；
// 根=主窗但非左键（Alt+Tab/程序化）→关；根=其他/NULL→立即关
void CStartMenuWnd::OnActivate(UINT nState, CWnd* pWndOther, BOOL bMinimized){
    CWnd::OnActivate(nState,pWndOther,bMinimized);
    if(nState!=WA_INACTIVE || m_bModalGuard) return;
    HWND hAct=pWndOther?pWndOther->GetSafeHwnd():NULL;
    HWND hRoot=hAct?(HWND)::GetAncestor(hAct,GA_ROOT):NULL;
    if(hRoot && hRoot==m_hMainWnd){
        if(!(::GetKeyState(VK_LBUTTON)&0x8000)) CloseMenu();
    }else{
        CloseMenu();
    }
}

// 兜底：焦点去向既非菜单树也非主窗树→关
void CStartMenuWnd::OnKillFocus(CWnd* pNewWnd){
    CWnd::OnKillFocus(pNewWnd);
    if(m_bModalGuard || GetSafeHwnd()==NULL) return;
    HWND hNew=pNewWnd?pNewWnd->GetSafeHwnd():NULL;
    if(!hNew) return;
    for(HWND hWalk=hNew;hWalk;hWalk=::GetParent(hWalk)){
        if(hWalk==m_hWnd) return;                   // 菜单树内（编辑框↔窗体）
    }
    for(HWND hWalk=hNew;hWalk;hWalk=::GetParent(hWalk)){
        if(hWalk==m_hMainWnd) return;               // 主窗树（失活矩阵已按左键态处置）
    }
    CloseMenu();
}

// 系统命令收口（SC_CLOSE，含 Alt+F4 类系统路径）：收起不销毁（v1.0.94 单例复用语义）；其余
// 照默认。v1.0.101 borderless 后自绘 × 走 OnLButtonDown，本函数仅兜系统命令路径 2026.11.04
void CStartMenuWnd::OnSysCommand(UINT nID, LPARAM lParam){
    if((nID&0xFFF0)==SC_CLOSE){ CloseMenu(); return; }
    CWnd::OnSysCommand(nID,lParam);
}

// ==================== 非客户区/尺寸 ====================

// v1.0.101 borderless：吞整个 NC 边框（不调基类）→客户区=窗口矩形，WS_THICKFRAME 的 DWM
// 右/下半透明玻璃边随之消失（根因修复；v1.0.98「恢复 WS_CAPTION」实测无效）。范式=主对话框
void CStartMenuWnd::OnNcCalcSize(BOOL bCalcValidRects, NCCALCSIZE_PARAMS* lpncsp){
    UNREFERENCED_PARAMETER(bCalcValidRects);
    UNREFERENCED_PARAMETER(lpncsp);
}

// borderless 手工路由（范式=主对话框 OnNcHitTest）：四边/四角 6px 热区=HT*（DefWindowProc
// WM_NCLBUTTONDOWN 缩放循环）；标题条非×区=HTCAPTION（拖动）、×钮=HTCLIENT（点击走
// WM_LBUTTONDOWN 收起）；其余=HTCLIENT
LRESULT CStartMenuWnd::OnNcHitTest(CPoint point){
    const int iEdge=LPx(6);
    CRect rcWnd;
    GetWindowRect(&rcWnd);
    BOOL bL=(point.x-rcWnd.left)<iEdge;
    BOOL bR=(rcWnd.right-point.x)<=iEdge;
    BOOL bT=(point.y-rcWnd.top)<iEdge;
    BOOL bB=(rcWnd.bottom-point.y)<=iEdge;
    if(bT && bL) return HTTOPLEFT;
    if(bT && bR) return HTTOPRIGHT;
    if(bB && bL) return HTBOTTOMLEFT;
    if(bB && bR) return HTBOTTOMRIGHT;
    if(bL) return HTLEFT;
    if(bR) return HTRIGHT;
    if(bT) return HTTOP;
    if(bB) return HTBOTTOM;
    CRect rcCap=m_rcCaption;
    ClientToScreen(&rcCap);
    if(rcCap.PtInRect(point)){
        CRect rcClose=GetSmCloseRect();
        ClientToScreen(&rcClose);
        if(rcClose.PtInRect(point)) return HTCLIENT;   // ×：按客户点击处理（OnLButtonDown→CloseMenu）
        return HTCAPTION;                              // 其余标题条：拖动
    }
    return HTCLIENT;
}

// 最小尺寸钳制（360×420 逻辑，等价 WM_SIZING 钳制）
void CStartMenuWnd::OnGetMinMaxInfo(MINMAXINFO* lpMMI){
    CWnd::OnGetMinMaxInfo(lpMMI);
    lpMMI->ptMinTrackSize.x=LPx(QT_SMMENU_MIN_W);
    lpMMI->ptMinTrackSize.y=LPx(QT_SMMENU_MIN_H);
}

void CStartMenuWnd::OnSize(UINT nType, int cx, int cy){
    CWnd::OnSize(nType,cx,cy);
    if(cx>0 && cy>0){
        m_bRectDirty=TRUE;
        RecalcLayout();
        Invalidate(FALSE);
    }
}

void CStartMenuWnd::OnMove(int x, int y){
    CWnd::OnMove(x,y);
    m_bRectDirty=TRUE;
}

// 搜索框底色随主题
HBRUSH CStartMenuWnd::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor){
    if(pWnd!=NULL && pWnd->GetSafeHwnd()==m_editSearch.GetSafeHwnd()){
        pDC->SetBkColor(QtSmColors().crEditBk);
        return (HBRUSH)m_brEditBk.GetSafeHandle();
    }
    return CWnd::OnCtlColor(pDC,pWnd,nCtlColor);
}

// EN_CHANGE→实时过滤（FR-B3）
void CStartMenuWnd::OnEditChange(){
    if(!m_editSearch.GetSafeHwnd()) return;
    CString sText;
    m_editSearch.GetWindowText(sText);
    Refilter(sText);
}

// ==================== 生命周期收口 ====================

// 单点收口（v1 M-1）：任何 DestroyWindow 路径（DestroyMenuWindow/系统关）都经此——
// 脏检查落盘+图标全量销毁+tooltip/计时清理（v1.0.94 起 CloseMenu=SW_HIDE 不再进本函数）
void CStartMenuWnd::OnDestroy(){
    CWnd::OnDestroy();
    KillTimer(QT_SMMENU_TIP_TIMER);
    if(m_tip.GetSafeHwnd()) m_tip.DestroyWindow();
    g_theCatalog.FreeIcons();
    if(m_bRectDirty) SaveRect();
    m_bRectDirty=FALSE;
}

// 缺省矩形：底贴开始槽上沿/左对齐槽左+工作区夹取
//（v1.0.101 borderless：客户区=窗口矩形，不再外扩 NC 框高度）
CRect CStartMenuWnd::CalcDefaultRect(CRect a_rcSlot) const {
    int iW=LPx(QT_SMMENU_DEF_W), iH=LPx(QT_SMMENU_DEF_H);
    CRect rc(a_rcSlot.left,a_rcSlot.top-iH,a_rcSlot.left+iW,a_rcSlot.top);
    HMONITOR hMon=::MonitorFromRect(a_rcSlot,MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi={sizeof(mi)};
    if(::GetMonitorInfo(hMon,&mi)){
        if(rc.left<mi.rcWork.left) rc.OffsetRect(mi.rcWork.left-rc.left,0);
        if(rc.right>mi.rcWork.right) rc.OffsetRect(mi.rcWork.right-rc.right,0);
        if(rc.top<mi.rcWork.top) rc.OffsetRect(0,mi.rcWork.top-rc.top);
        if(rc.bottom>mi.rcWork.bottom) rc.OffsetRect(0,mi.rcWork.bottom-rc.bottom);
    }
    return rc;
}

// QuickPos.ini [StartMenu] 读取（尺寸/离屏异常弃用→缺省）
BOOL CStartMenuWnd::LoadRect(CRect& a_rc){
    CIniFile iniFile;
    if(!iniFile.Load(GetAppExePath()+_T("QuickPos.ini"))) return FALSE;
    const int iNone=0x7FFFFFFF;
    int L=iniFile.GetInt(_T("StartMenu"),_T("Left"),iNone);
    int T=iniFile.GetInt(_T("StartMenu"),_T("Top"),iNone);
    int W=iniFile.GetInt(_T("StartMenu"),_T("Width"),iNone);
    int H=iniFile.GetInt(_T("StartMenu"),_T("Height"),iNone);
    if(L==iNone || T==iNone || W==iNone || H==iNone) return FALSE;
    if(W<LPx(QT_SMMENU_MIN_W) || W>LPx(2000)) return FALSE;
    if(H<LPx(QT_SMMENU_MIN_H) || H>LPx(2000)) return FALSE;
    CRect rc(L,T,L+W,T+H);
    HMONITOR hMon=::MonitorFromRect(&rc,MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi={sizeof(mi)};
    if(::GetMonitorInfo(hMon,&mi)){
        RECT rcInt;
        if(!::IntersectRect(&rcInt,&rc,&mi.rcWork)) return FALSE;   // 完全离屏→弃用缺省
        if(rc.left<mi.rcWork.left) rc.OffsetRect(mi.rcWork.left-rc.left,0);
        if(rc.right>mi.rcWork.right) rc.OffsetRect(mi.rcWork.right-rc.right,0);
        if(rc.top<mi.rcWork.top) rc.OffsetRect(0,mi.rcWork.top-rc.top);
        if(rc.bottom>mi.rcWork.bottom) rc.OffsetRect(0,mi.rcWork.bottom-rc.bottom);
    }
    a_rc=rc;
    return TRUE;
}

// QuickPos.ini [StartMenu] 写回（CIniFile Load-改-Save 保节回写，CAutoStick 先例）
void CStartMenuWnd::SaveRect(){
    CRect rc;
    GetWindowRect(&rc);
    CIniFile iniFile;
    if(!iniFile.Load(GetAppExePath()+_T("QuickPos.ini"))) return;   // 读不到不重写（保节红线）
    iniFile.SetVarInt(_T("StartMenu"),_T("Left"),rc.left);
    iniFile.SetVarInt(_T("StartMenu"),_T("Top"),rc.top);
    iniFile.SetVarInt(_T("StartMenu"),_T("Width"),rc.Width());
    iniFile.SetVarInt(_T("StartMenu"),_T("Height"),rc.Height());
    iniFile.Save();
    m_bRectDirty=FALSE;
}
