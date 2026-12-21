// SchedMgrDlg.cpp：日程管理窗+删除三选一窗（v1.0.178 任务8335b546）。头注释见 SchedMgrDlg.h。

#include "stdafx.h"
#include "SchedMgrDlg.h"

// ---- 布局常量（96dpi 像素，经 S() 缩放）----
#define QT_SM_W          860     // 缺省客户区宽
#define QT_SM_H          520     // 缺省客户区高
#define QT_SM_MIN_W      640
#define QT_SM_MIN_H      360
#define QT_SM_PAD         10
#define QT_SM_ROW1_Y      12
#define QT_SM_ROW2_Y      44
#define QT_SM_LIST_Y      78
#define QT_SM_BTN_W       72
#define QT_SM_BTN_H       26

// ==================== 内存对话框模板写入器（与 ScheduleDlg.cpp 的 CQtSdTmpl 同源副本）====================
class CQtSmTmpl
{
public:
    CQtSmTmpl(DWORD a_dwStyle,int a_iCX,int a_iCY,WORD a_wPt,LPCTSTR a_szFace){
        m_by.SetSize(0,512);
        DLGTEMPLATE hdr;
        ZeroMemory(&hdr,sizeof(hdr));
        hdr.style=a_dwStyle;
        hdr.dwExtendedStyle=0;
        hdr.cdit=0;
        hdr.x=0; hdr.y=0;
        hdr.cx=(short)a_iCX; hdr.cy=(short)a_iCY;
        Put(&hdr,sizeof(hdr));
        PutWord(0);                                         // 菜单：无
        PutWord(0);                                         // 类：默认
        PutString(_T(""));                                  // 标题：OnInitDialog 按语言设
        PutWord(a_wPt);                                     // DS_SETFONT：点数
        PutWord(FW_NORMAL);
        PutByte(FALSE);                                     // 斜体
        PutByte(DEFAULT_CHARSET);
        PutString(a_szFace);
    }
    void AddItem(DWORD a_dwStyle,int a_iX,int a_iY,int a_iCX,int a_iCY,WORD a_wId,WORD a_wClassAtom,LPCTSTR a_szText){
        Align();
        DLGITEMTEMPLATE it;
        ZeroMemory(&it,sizeof(it));
        it.style=a_dwStyle|WS_CHILD|WS_VISIBLE;
        it.dwExtendedStyle=0;
        it.x=(short)a_iX; it.y=(short)a_iY; it.cx=(short)a_iCX; it.cy=(short)a_iCY;
        it.id=a_wId;
        Put(&it,sizeof(it));
        PutWord(0xFFFF); PutWord(a_wClassAtom);            // 系统类原子（0x80 BUTTON 等）
        PutString(a_szText);
        PutWord(0);                                         // 创建数据：无
        Template()->cdit++;
    }
    DLGTEMPLATE* Template(){ return (DLGTEMPLATE*)m_by.GetData(); }
    int Size() const { return (int)m_by.GetSize(); }
private:
    void Align(){ while(m_by.GetSize()%4) m_by.Add(0); }
    void Put(LPCVOID a_p,int a_iLen){
        int iOld=(int)m_by.GetSize();
        m_by.SetSize(iOld+a_iLen);
        memcpy(m_by.GetData()+iOld,a_p,a_iLen);
    }
    void PutWord(WORD a_w){ Put(&a_w,sizeof(a_w)); }
    void PutByte(BYTE a_by){ Put(&a_by,sizeof(a_by)); }
    void PutString(LPCTSTR a_sz){
        LPCTSTR sz=(a_sz)?a_sz:_T("");
        Put(sz,((int)_tcslen(sz)+1)*sizeof(TCHAR));
    }
    CByteArray m_by;
};

// ==================== 控件 ID（11001~11180 为编辑窗占用，此处用 11300+ 段）====================
#define IDC_SM_TYPE       11300   // 类型下拉
#define IDC_SM_FROM       11301   // 开始日期 DTP
#define IDC_SM_TO         11302   // 结束日期 DTP
#define IDC_SM_BTN_FIRST  11310   // 范围按钮 8（11310..11317）
#define IDC_SM_LIST       11320   // 日程列表
#define IDC_SDEL_FIRST    11340   // 三选一单选 3（11340..11342）

HWND CQtSchedMgrDlg::s_hMgrOpen=NULL;                  // v1.0.180 需求1：单窗口存活期句柄
BEGIN_MESSAGE_MAP(CQtSchedMgrDlg, CDialog)
    ON_WM_SIZE()
    ON_WM_DESTROY()
    ON_WM_CTLCOLOR()
    ON_CONTROL_RANGE(BN_CLICKED, IDC_SM_BTN_FIRST, IDC_SM_BTN_FIRST+7, OnRangeBtn)
    ON_CBN_SELCHANGE(IDC_SM_TYPE, OnTypeChange)
    ON_NOTIFY(DTN_DATETIMECHANGE, IDC_SM_FROM, OnDtpChange)
    ON_NOTIFY(DTN_DATETIMECHANGE, IDC_SM_TO, OnDtpChange)
    ON_NOTIFY(LVN_COLUMNCLICK, IDC_SM_LIST, OnColumnClick)
    ON_NOTIFY(NM_DBLCLK, IDC_SM_LIST, OnDblclkList)   // v1.0.180 需求3：双击行=编辑
    ON_WM_CONTEXTMENU()
END_MESSAGE_MAP()

CQtSchedMgrDlg::CQtSchedMgrDlg(CWnd* a_pParent,int a_iY,int a_iM,int a_iD) : CDialog()
{
    if(a_iY>0){                                       // v1.0.180 需求2：月历「查看日程」传入所点日格=缺省起止
        m_iFromY=a_iY; m_iFromM=a_iM; m_iFromD=a_iD;
        m_iToY=a_iY;   m_iToM=a_iM;   m_iToD=a_iD;
    }
    m_pParentWnd=a_pParent;
    m_pCboType=NULL;
    m_pDtpFrom=NULL;
    m_pDtpTo=NULL;
    m_pList=NULL;
    for(int i=0;i<8;i++) m_apBtns[i]=NULL;
    m_iDpi=96;
    m_crBk=m_crText=m_crEditBk=RGB(0,0,0);
    m_iSortCol=-1;
    m_bSortAsc=TRUE;
    SYSTEMTIME st;
    ::GetLocalTime(&st);
    if(a_iY<=0){                                      // v1.0.181 修复：仅无传入日格才取当天（原无条件覆盖致需求2预置失效）
        m_iFromY=st.wYear; m_iFromM=st.wMonth; m_iFromD=st.wDay;   // 缺省=当天~当天
        m_iToY=st.wYear;   m_iToM=st.wMonth;   m_iToD=st.wDay;
    }
    NONCLIENTMETRICS ncm;
    ZeroMemory(&ncm,sizeof(ncm));
    ncm.cbSize=sizeof(ncm);
    ::SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
    CQtSmTmpl tmpl(DS_MODALFRAME|DS_SETFONT|WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME,
                   500,320,11,ncm.lfMessageFont.lfFaceName);   // 尺寸OnInitDialog按持久化/缺省定
    m_byTmpl.SetSize(tmpl.Size());
    memcpy(m_byTmpl.GetData(),tmpl.Template(),tmpl.Size());
    m_lpDialogTemplate=(DLGTEMPLATE*)m_byTmpl.GetData();
}

CQtSchedMgrDlg::~CQtSchedMgrDlg(){
    if(m_pCboType) delete m_pCboType;
    if(m_pDtpFrom) delete m_pDtpFrom;
    if(m_pDtpTo) delete m_pDtpTo;
    if(m_pList) delete m_pList;
    for(int i=0;i<8;i++){ if(m_apBtns[i]) delete m_apBtns[i]; }
}

void CQtSchedMgrDlg::PickColors(){
    if(g_eQtTheme==QT_THEME_DARK){
        m_crBk     =RGB(43,46,58);
        m_crText   =RGB(222,226,234);
        m_crEditBk =RGB(32,35,45);
    }else{
        m_crBk     =::GetSysColor(COLOR_BTNFACE);
        m_crText   =::GetSysColor(COLOR_WINDOWTEXT);
        m_crEditBk =::GetSysColor(COLOR_WINDOW);
    }
    m_brBk.DeleteObject();
    m_brEdit.DeleteObject();
    m_brBk.CreateSolidBrush(m_crBk);
    m_brEdit.CreateSolidBrush(m_crEditBk);
}

void CQtSchedMgrDlg::CreateControls(){
    CRect rc(0,0,0,0);
    // 第一排：类型下拉+起止日期
    m_pCboType=new CComboBox();
    m_pCboType->Create(WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,rc,this,IDC_SM_TYPE);
    m_pDtpFrom=new CDateTimeCtrl();
    m_pDtpFrom->Create(WS_CHILD|WS_VISIBLE|WS_TABSTOP|DTS_SHORTDATEFORMAT,rc,this,IDC_SM_FROM);
    m_pDtpTo=new CDateTimeCtrl();
    m_pDtpTo->Create(WS_CHILD|WS_VISIBLE|WS_TABSTOP|DTS_SHORTDATEFORMAT,rc,this,IDC_SM_TO);
    // 第二排：八范围按钮
    static const QT_TXT eBtn[8]={
        QT_TXT_SCHM_ALLRANGE,QT_TXT_SCHM_PREVDAY,QT_TXT_SCHM_TODAY,QT_TXT_SCHM_NEXTDAY,QT_TXT_SCHM_THISWEEK,
        QT_TXT_SCHM_PREVMON,QT_TXT_SCHM_THISMON,QT_TXT_SCHM_NEXTMON};   // 0=全部 1..7 顺序=OnRangeBtn iIdx
    for(int i=0;i<8;i++){
        m_apBtns[i]=new CButton();
        m_apBtns[i]->Create(QtLS(eBtn[i]),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,rc,this,IDC_SM_BTN_FIRST+i);
    }
    // 列表
    m_pList=new CListCtrl();
    m_pList->Create(WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_BORDER|LVS_REPORT|LVS_SHOWSELALWAYS,rc,this,IDC_SM_LIST);
    m_pList->SetExtendedStyle(LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES|LVS_EX_DOUBLEBUFFER);
    // 字体
    CWnd* apAll[]={m_pCboType,m_pDtpFrom,m_pDtpTo,m_pList,m_apBtns[0],m_apBtns[1],m_apBtns[2],m_apBtns[3],
                   m_apBtns[4],m_apBtns[5],m_apBtns[6],m_apBtns[7]};
    for(int k=0;k<12;k++){ if(apAll[k]) apAll[k]->SetFont(&m_ft); }
    // 静态标签
    //（标签由 LayoutControls 直接 Create+Destroy 过重，改用常驻 CStatic 数组）
}

void CQtSchedMgrDlg::ApplyRangeToDtp(){
    SYSTEMTIME st;
    ZeroMemory(&st,sizeof(st));
    st.wYear=(WORD)m_iFromY; st.wMonth=(WORD)m_iFromM; st.wDay=(WORD)m_iFromD;
    if(m_pDtpFrom) m_pDtpFrom->SetTime(&st);            // 程序设置不发 DTN，无刷新回环
    ZeroMemory(&st,sizeof(st));
    st.wYear=(WORD)m_iToY; st.wMonth=(WORD)m_iToM; st.wDay=(WORD)m_iToD;
    if(m_pDtpTo) m_pDtpTo->SetTime(&st);
}

void CQtSchedMgrDlg::LayoutControls(int cx,int cy){
    if(!m_pCboType) return;
    // 第一排：类型 label+combo+起止 label+DTP（label 用 CStatic 临时量高并存——这里直接成员外局部静态文本窗）
    int y=S(QT_SM_ROW1_Y);
    m_pCboType->SetWindowPos(NULL,S(12),y,S(110),S(200),SWP_NOZORDER|SWP_NOACTIVATE);
    m_pDtpFrom->SetWindowPos(NULL,S(240),y,S(118),S(24),SWP_NOZORDER|SWP_NOACTIVATE);
    m_pDtpTo->SetWindowPos(NULL,S(440),y,S(118),S(24),SWP_NOZORDER|SWP_NOACTIVATE);
    // 第二排：八按钮
    int y2=S(QT_SM_ROW2_Y);
    for(int i=0;i<8;i++){                                // 0=全部..7=下月
        if(m_apBtns[i]) m_apBtns[i]->SetWindowPos(NULL,S(12+i*(QT_SM_BTN_W+6)),y2,S(QT_SM_BTN_W),S(QT_SM_BTN_H),SWP_NOZORDER|SWP_NOACTIVATE);
    }
    // 列表铺满剩余
    if(m_pList) m_pList->SetWindowPos(NULL,S(12),S(QT_SM_LIST_Y),cx-S(24),cy-S(QT_SM_LIST_Y)-S(QT_SM_PAD),SWP_NOZORDER|SWP_NOACTIVATE);
}

BOOL CQtSchedMgrDlg::LoadRect(CRect& a_rc){
    CIniFile iniFile;
    if(!iniFile.Load(GetAppExePath()+_T("QuickPos.ini"))) return FALSE;
    const int iNone=0x7FFFFFFF;
    int L=iniFile.GetInt(_T("SchedMgrDlg"),_T("Left"),iNone);
    int T=iniFile.GetInt(_T("SchedMgrDlg"),_T("Top"),iNone);
    int W=iniFile.GetInt(_T("SchedMgrDlg"),_T("Width"),iNone);
    int H=iniFile.GetInt(_T("SchedMgrDlg"),_T("Height"),iNone);
    if(L==iNone || T==iNone || W==iNone || H==iNone) return FALSE;
    if(W<QT_SM_MIN_W || W>6000) return FALSE;
    if(H<QT_SM_MIN_H || H>6000) return FALSE;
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

void CQtSchedMgrDlg::SaveRect(){
    CRect rc;
    GetWindowRect(&rc);
    CIniFile iniFile;
    if(!iniFile.Load(GetAppExePath()+_T("QuickPos.ini"))) return;   // 读不到不重写（保节红线）
    iniFile.SetVarInt(_T("SchedMgrDlg"),_T("Left"),rc.left);
    iniFile.SetVarInt(_T("SchedMgrDlg"),_T("Top"),rc.top);
    iniFile.SetVarInt(_T("SchedMgrDlg"),_T("Width"),rc.Width());
    iniFile.SetVarInt(_T("SchedMgrDlg"),_T("Height"),rc.Height());
    iniFile.Save();
}

BOOL CQtSchedMgrDlg::OnInitDialog(){
    if(s_hMgrOpen!=NULL && ::IsWindow(s_hMgrOpen)){   // v1.0.180 需求1：管理窗已存活→激活既有窗并取消新建
        ::SetForegroundWindow(s_hMgrOpen);            // v1.0.182 补 IsWindow 双保险（悬垂句柄防误激活）
        EndDialog(IDCANCEL);
        return FALSE;
    }
    CDialog::OnInitDialog();
    SetWindowText(QtLS(QT_TXT_SCHM_TITLE));
    CClientDC dc(this);
    m_iDpi=dc.GetDeviceCaps(LOGPIXELSY);
    if(m_iDpi<48) m_iDpi=96;
    NONCLIENTMETRICS ncm;
    ZeroMemory(&ncm,sizeof(ncm));
    ncm.cbSize=sizeof(ncm);
    ::SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
    m_ft.CreatePointFont(110,ncm.lfMessageFont.lfFaceName,&dc);   // 界面新代码 11pt
    SetFont(&m_ft);
    PickColors();
    CreateControls();
    // 尺寸：持久化恢复或缺省
    CRect rcSaved;
    BOOL bPlaced=LoadRect(rcSaved);
    CRect rcCli(0,0,S(QT_SM_W),S(QT_SM_H));
    CalcWindowRect(&rcCli);
    if(bPlaced){
        CRect rcW(rcSaved.left,rcSaved.top,rcSaved.left+rcSaved.Width(),rcSaved.top+rcSaved.Height());
        SetWindowPos(NULL,rcW.left,rcW.top,rcW.Width(),rcW.Height(),SWP_NOZORDER|SWP_NOACTIVATE);
    }else{
        SetWindowPos(NULL,0,0,rcCli.Width(),rcCli.Height(),SWP_NOZORDER|SWP_NOACTIVATE);
        CenterWindow(GetDesktopWindow());
    }
    LayoutControls(rcSaved.Width()?rcSaved.Width():S(QT_SM_W),0);   // 先按客户宽布局（OnSize 会再纠正）
    CRect rcC;
    GetClientRect(&rcC);
    LayoutControls(rcC.Width(),rcC.Height());
    // 类型下拉：日程/生日/纪念日/倒数日/全部（缺省全部）
    m_pCboType->AddString(QtLS(QT_TXT_SCH_TYPE_EVENT));
    m_pCboType->AddString(QtLS(QT_TXT_SCH_TYPE_BIRTHDAY));
    m_pCboType->AddString(QtLS(QT_TXT_SCH_TYPE_ANNIV));
    m_pCboType->AddString(QtLS(QT_TXT_SCH_TYPE_COUNTDOWN));
    m_pCboType->AddString(QtLS(QT_TXT_SCHM_ALLTYPE));
    m_pCboType->SetCurSel(4);
    ApplyRangeToDtp();
    // 列列头
    m_pList->InsertColumn(0,QtLS(QT_TXT_SCH_TYPE),LVCFMT_LEFT,S(76));
    m_pList->InsertColumn(1,QtLS(QT_TXT_SCHM_COL_START),LVCFMT_LEFT,S(120));
    m_pList->InsertColumn(2,QtLS(QT_TXT_SCHM_COL_END),LVCFMT_LEFT,S(120));
    m_pList->InsertColumn(3,QtLS(QT_TXT_SCHM_COL_TRIG),LVCFMT_LEFT,S(240));
    m_pList->InsertColumn(4,QtLS(QT_TXT_SCHM_COL_ENDC),LVCFMT_LEFT,S(180));
    m_pList->InsertColumn(5,QtLS(QT_TXT_SCHM_COL_CNT),LVCFMT_LEFT,S(90));
    // v1.0.176 同款：模态期自身+owner 降普通层（防 TOPMOST 主窗拖进置顶带）
    {
        CWnd* pOwner=GetOwner();
        if(!pOwner) pOwner=GetParent();
        if(pOwner && pOwner->GetSafeHwnd() && (pOwner->GetExStyle()&WS_EX_TOPMOST))
            pOwner->SetWindowPos(&wndNoTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        SetWindowPos(&wndNoTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }
    RefreshList();
    s_hMgrOpen=GetSafeHwnd();                       // v1.0.180 需求1：登记存活句柄（OnDestroy 清）
    return TRUE;
}

void CQtSchedMgrDlg::OnSize(UINT nType,int cx,int cy){
    CDialog::OnSize(nType,cx,cy);
    if(m_pCboType && nType!=SIZE_MINIMIZED) LayoutControls(cx,cy);
}

void CQtSchedMgrDlg::OnDestroy(){
    s_hMgrOpen=NULL;                                  // v1.0.180 需求1：句柄失效（先清再走基类）
    SaveRect();                                             // 位置+大小持久化（任一关闭路径）
    CDialog::OnDestroy();
}

void CQtSchedMgrDlg::OnOK(){
    CDialog::OnOK();                                        // 仅关闭（数据实时落盘于各操作内）
}

HBRUSH CQtSchedMgrDlg::OnCtlColor(CDC* pDC,CWnd* pWnd,UINT nCtlColor){
    HBRUSH hBr=CDialog::OnCtlColor(pDC,pWnd,nCtlColor);
    if(g_eQtTheme==QT_THEME_DARK){
        switch(nCtlColor){
            case CTLCOLOR_DLG:        return (HBRUSH)m_brBk.GetSafeHandle();
            case CTLCOLOR_STATIC:     pDC->SetTextColor(m_crText); pDC->SetBkColor(m_crBk); return (HBRUSH)m_brBk.GetSafeHandle();
            case CTLCOLOR_EDIT:       pDC->SetTextColor(m_crText); pDC->SetBkColor(m_crEditBk); return (HBRUSH)m_brEdit.GetSafeHandle();
            case CTLCOLOR_LISTBOX:    pDC->SetTextColor(m_crText); pDC->SetBkColor(m_crEditBk); return (HBRUSH)m_brEdit.GetSafeHandle();
            case CTLCOLOR_BTN:        pDC->SetTextColor(m_crText); pDC->SetBkColor(m_crBk); return (HBRUSH)m_brBk.GetSafeHandle();
            default: break;
        }
    }
    return hBr;
}

void CQtSchedMgrDlg::OnTypeChange(){
    RefreshList();
}

void CQtSchedMgrDlg::OnDtpChange(NMHDR* a_pNm,LRESULT* a_pRes){
    if(a_pRes) *a_pRes=0;
    if(!a_pNm || !m_pDtpFrom || !m_pDtpTo) return;
    SYSTEMTIME st;
    ZeroMemory(&st,sizeof(st));
    if(a_pNm->idFrom==IDC_SM_FROM && m_pDtpFrom->GetTime(&st)==GDT_VALID){
        m_iFromY=st.wYear; m_iFromM=st.wMonth; m_iFromD=st.wDay;
    }else if(a_pNm->idFrom==IDC_SM_TO && m_pDtpTo->GetTime(&st)==GDT_VALID){
        m_iToY=st.wYear; m_iToM=st.wMonth; m_iToD=st.wDay;
    }
    RefreshList();
}

// 触发条件列文本（重复规则中文；与编辑窗摘要同语源，独立简化版）
static CString QtSmTriggerText(const QT_SCHEDULE& a_s){
    CString s,sSep=QtLS(QT_TXT_SCH_SUM_SEP);
    switch(a_s.iRepeat){
        case QT_RP_NONE:     return QtLS(QT_TXT_SCH_RP_NONE);
        case QT_RP_DAILY:    return QtLS(QT_TXT_SCH_RP_DAILY);
        case QT_RP_WEEKDAYS: return QtLS(QT_TXT_SCH_RP_WEEKDAYS);
        case QT_RP_WEEKLY:   return QtLS(QT_TXT_SCH_RP_WEEKLY);
        case QT_RP_WEEKEND:  return QtLS(QT_TXT_SCH_RP_WEEKEND);
        case QT_RP_MONTHLY:  return QtLS(QT_TXT_SCH_RP_MONTHLY);
        case QT_RP_YEARLY:   return QtLS(QT_TXT_SCH_RP_YEARLY);
        case QT_RP_CUSTOM:
            switch(a_s.iFreq){
                case QT_FR_DAY:{ s.Format(QtLS(QT_TXT_SCH_SUM_EVERN_FMT),a_s.iEveryN); return s; }
                case QT_FR_WEEK:{
                    for(int i=0;i<7;i++){
                        if((a_s.dwMask>>i)&1UL){
                            if(!s.IsEmpty()) s+=sSep;
                            s+=QtLS((QT_TXT)(QT_TXT_WDAY_SUN+i));
                        }
                    }
                    return s.IsEmpty()?QtLS(QT_TXT_SCH_RP_CUSTOM):s;
                }
                case QT_FR_MONTH:{
                    for(int i=0;i<31;i++){
                        if((a_s.dwMask>>i)&1UL){
                            CString sOne;
                            sOne.Format(QtLS(QT_TXT_SCH_SUM_DAY_FMT),i+1);
                            if(!s.IsEmpty()) s+=sSep;
                            s+=sOne;
                        }
                    }
                    return s.IsEmpty()?QtLS(QT_TXT_SCH_RP_CUSTOM):s;
                }
                case QT_FR_YEAR:{
                    for(int i=0;i<12;i++){
                        if((a_s.dwMask>>i)&1UL){
                            CString sOne;
                            sOne.Format(QtLS(QT_TXT_SCH_SUM_MON_FMT),i+1);
                            if(!s.IsEmpty()) s+=sSep;
                            s+=sOne;
                        }
                    }
                    return s.IsEmpty()?QtLS(QT_TXT_SCH_RP_CUSTOM):s;
                }
                default: return QtLS(QT_TXT_SCH_RP_CUSTOM);
            }
        default: return QtLS(QT_TXT_SCH_RP_CUSTOM);
    }
}

void CQtSchedMgrDlg::RefreshList(){
    if(!m_pList) return;
    m_aRows.RemoveAll();
    m_pList->DeleteAllItems();
    const int iSel=(m_pCboType)?m_pCboType->GetCurSel():4;
    const int iType=(iSel>=0 && iSel<=3)?iSel:-1;         // 4=全部→-1
    CArray<int,int> aIdx;
    CArray<int,int> aYmd;
    g_theSched.QueryItems(iType,m_iFromY,m_iFromM,m_iFromD,m_iToY,m_iToM,m_iToD,aIdx,&aYmd);
    for(int i=0;i<(int)aIdx.GetSize();i++){
        QT_SCHEDULE* p=g_theSched.Item(aIdx[i]);
        if(!p) continue;
        QT_SM_ROW r;
        r.iItem=aIdx[i];
        r.s=*p;
        r.iFirstY=aYmd[i]/10000; r.iFirstM=(aYmd[i]/100)%100; r.iFirstD=aYmd[i]%100;
        m_aRows.AddTail(r);
    }
    POSITION pos=m_aRows.GetHeadPosition();
    int iRow=0;
    while(pos){
        QT_SM_ROW& r=m_aRows.GetNext(pos);
        CString sType=QtSchedTypeName(r.s.iType);
        CString sStart,sEnd,sEndC,sCnt,sTrig;
        sStart.Format(_T("%04d-%02d-%02d %02d:%02d"),r.s.iYear,r.s.iMonth,r.s.iDay,r.s.iHour,r.s.iMinute);
        if(r.s.iEndKind==QT_END_DATE) sEnd.Format(_T("%04d-%02d-%02d"),r.s.iEndYear,r.s.iEndMonth,r.s.iEndDay);
        sTrig=QtSmTriggerText(r.s);
        if(r.s.iEndKind==QT_END_NEVER) sEndC=QtLS(QT_TXT_SCH_SUM_END_NEVER);
        else if(r.s.iEndKind==QT_END_COUNT){ sCnt.Format(_T("%d"),r.s.iEndCount); sEndC=QtLS(QT_TXT_SCH_END_COUNT); }
        else sEndC.Format(QtLS(QT_TXT_SCH_SUM_END_DATE_FMT),r.s.iEndYear,r.s.iEndMonth,r.s.iEndDay);
        int iIns=m_pList->InsertItem(iRow,sType);
        m_pList->SetItemText(iIns,1,sStart);
        m_pList->SetItemText(iIns,2,sEnd);
        m_pList->SetItemText(iIns,3,sTrig);
        m_pList->SetItemText(iIns,4,sEndC);
        m_pList->SetItemText(iIns,5,sCnt);
        m_pList->SetItemData(iIns,(DWORD_PTR)&r);
        iRow++;
    }
    m_iSortCol=-1;                                         // 刷新回缺省序（首发生升序）
}

// 表头排序比较（lParam=QT_SM_ROW*；列 0/3/4 文本序、1/2 日期序、5 数值序）
static int CALLBACK QtSmSortCompare(LPARAM a_l1,LPARAM a_l2,LPARAM a_lSort)
{
    const QT_SM_ROW* p1=(const QT_SM_ROW*)a_l1;
    const QT_SM_ROW* p2=(const QT_SM_ROW*)a_l2;
    const int iCol=(int)(short)LOWORD(a_lSort);
    const BOOL bAsc=(HIWORD(a_lSort)&0xFFFF)?TRUE:FALSE;
    if(!p1 || !p2) return 0;
    int iCmp=0;
    switch(iCol){
        case 0:  iCmp=CString(QtSchedTypeName(p1->s.iType)).CompareNoCase(QtSchedTypeName(p2->s.iType)); break;
        case 1:{ long long a=QtSchedAbsDay(p1->s.iYear,p1->s.iMonth,p1->s.iDay)*10000+p1->s.iHour*60+p1->s.iMinute;
                 long long b=QtSchedAbsDay(p2->s.iYear,p2->s.iMonth,p2->s.iDay)*10000+p2->s.iHour*60+p2->s.iMinute;
                 iCmp=(a<b)?-1:((a>b)?1:0); break; }
        case 2:{ long long a=QtSchedAbsDay(p1->s.iEndYear,p1->s.iEndMonth,p1->s.iEndDay);
                 long long b=QtSchedAbsDay(p2->s.iEndYear,p2->s.iEndMonth,p2->s.iEndDay);
                 iCmp=(a<b)?-1:((a>b)?1:0); break; }
        case 3:  iCmp=QtSmTriggerText(p1->s).CompareNoCase(QtSmTriggerText(p2->s)); break;
        case 4:{ CString a1,a2;
                 if(p1->s.iEndKind==QT_END_NEVER) a1=QtLS(QT_TXT_SCH_SUM_END_NEVER);
                 else if(p1->s.iEndKind==QT_END_COUNT) a1=QtLS(QT_TXT_SCH_END_COUNT);
                 else a1.Format(_T("%04d%02d%02d"),p1->s.iEndYear,p1->s.iEndMonth,p1->s.iEndDay);
                 if(p2->s.iEndKind==QT_END_NEVER) a2=QtLS(QT_TXT_SCH_SUM_END_NEVER);
                 else if(p2->s.iEndKind==QT_END_COUNT) a2=QtLS(QT_TXT_SCH_END_COUNT);
                 else a2.Format(_T("%04d%02d%02d"),p2->s.iEndYear,p2->s.iEndMonth,p2->s.iEndDay);
                 iCmp=a1.CompareNoCase(a2); break; }
        case 5:  iCmp=(p1->s.iEndCount<p2->s.iEndCount)?-1:((p1->s.iEndCount>p2->s.iEndCount)?1:0); break;
        default: break;
    }
    return (bAsc)?iCmp:(-iCmp);
}

void CQtSchedMgrDlg::OnColumnClick(NMHDR* a_pNm,LRESULT* a_pRes){
    if(a_pRes) *a_pRes=0;
    NM_LISTVIEW* pNml=(NM_LISTVIEW*)a_pNm;
    if(!pNml || !m_pList) return;
    const int iCol=pNml->iSubItem;
    if(iCol==m_iSortCol) m_bSortAsc=!m_bSortAsc;
    else{ m_iSortCol=iCol; m_bSortAsc=TRUE; }
    LPARAM lSort=MAKELPARAM((WORD)iCol,(m_bSortAsc)?1:0);
    m_pList->SortItems(QtSmSortCompare,lSort);
    // 排序箭头（修复轮：可感知反馈+可观测锚）——当前列升/降，其余列清
    CHeaderCtrl* pHdr=m_pList->GetHeaderCtrl();
    if(pHdr){
        for(int c=0;c<6;c++){
            HDITEM hdi;
            ZeroMemory(&hdi,sizeof(hdi));
            hdi.mask=HDI_FORMAT;
            pHdr->GetItem(c,&hdi);
            hdi.fmt&=~(HDF_SORTUP|HDF_SORTDOWN);
            if(c==iCol) hdi.fmt|=(m_bSortAsc)?HDF_SORTUP:HDF_SORTDOWN;
            pHdr->SetItem(c,&hdi);
        }
    }
}

void CQtSchedMgrDlg::OnDblclkList(NMHDR* a_pNm,LRESULT* a_pRes){
    // v1.0.180 需求3：双击行=右键「编辑」同款回填路径（NM_DBLCLK HitTest 锚定行）
    *a_pRes=0;
    if(!m_pList) return;
    NMITEMACTIVATE* pNm=(NMITEMACTIVATE*)a_pNm;
    const int iHit=pNm->iItem;
    if(iHit<0) return;                                // 空白双击不动
    QT_SM_ROW* pRow=(QT_SM_ROW*)m_pList->GetItemData(iHit);
    if(!pRow) return;
    QT_SCHEDULE s=pRow->s;
    CQtScheduleDlg dlg(s,TRUE,this);
    if(dlg.DoModal()==IDOK){ g_theSched.UpdateItem(pRow->iItem,dlg.Result()); RefreshList(); }
}

void CQtSchedMgrDlg::OnContextMenu(CWnd* pWnd,CPoint pos){
    if(!m_pList || pWnd!=(CWnd*)m_pList) return;       // 仅列表（wParam=列表句柄；坐标来自消息参数）
    CPoint pntList(pos);
    m_pList->ScreenToClient(&pntList);
    UINT uFlags=0;
    int iHit=m_pList->HitTest(pntList,&uFlags);
    CMenu menu;
    if(!menu.CreatePopupMenu()) return;
    menu.AppendMenu(MF_STRING,1,QtLS(QT_TXT_SCH_MENU_ADD));
    menu.AppendMenu(MF_STRING,2,QtLS(QT_TXT_SCHM_MENU_EDIT));
    menu.AppendMenu((iHit>=0)?MF_STRING:(MF_STRING|MF_GRAYED),3,QtLS(QT_TXT_SCH_MENU_DEL));
    SetForegroundWindow();
    int iCmd=(int)menu.TrackPopupMenu(TPM_RETURNCMD|TPM_RIGHTBUTTON,pos.x,pos.y,this);
    PostMessage(WM_NULL);
    QT_SM_ROW* pRow=(iHit>=0)?(QT_SM_ROW*)m_pList->GetItemData(iHit):NULL;
    // 行摘要（QtCalSchedSummary 为 SysAreaWnd.cpp 私有，此处同式副本）

    if(iCmd==1){                                           // 添加（缺省=当前开始日期+现在时刻）
        QT_SCHEDULE s;
        int iH=0,iMi=0;
        QtSchedNow(NULL,NULL,NULL,&iH,&iMi);
        s.Reset(m_iFromY,m_iFromM,m_iFromD,iH,iMi);
        CQtScheduleDlg dlg(s,FALSE,this);
        if(dlg.DoModal()==IDOK){ g_theSched.AddItem(dlg.Result()); RefreshList(); }
    }else if(iCmd==2 && pRow){                             // 编辑（全部字段回填）
        QT_SCHEDULE s=pRow->s;
        CQtScheduleDlg dlg(s,TRUE,this);
        if(dlg.DoModal()==IDOK){ g_theSched.UpdateItem(pRow->iItem,dlg.Result()); RefreshList(); }
    }else if(iCmd==3 && pRow){                             // 删除：三选一
        {
            CString sNote(pRow->s.sNote);
            sNote.Replace(_T('\r'),_T(' '));
            sNote.Replace(_T('\n'),_T(' '));
            sNote.Trim();
            if(sNote.GetLength()>40) sNote=sNote.Left(40)+_T("...");
            CString sWhat;
            sWhat.Format(_T("%02d:%02d  %s  %s"),pRow->s.iHour,pRow->s.iMinute,QtSchedTypeName(pRow->s.iType),(LPCTSTR)sNote);
            CQtSchedDelDlg dlg(this,sWhat);
            INT_PTR nR=dlg.DoModal();                       // 返回 IDOK/IDCANCEL（修复轮：不可当选项号，v1.0.178 验证轮实锄）
            if(nR==IDOK){
                const int iMode=dlg.Mode();                // 1=仅本次 2=此和将来 3=所有（取消不执行任何删除）
                if(iMode==1)      g_theSched.DeleteOne(pRow->iItem,pRow->iFirstY,pRow->iFirstM,pRow->iFirstD);
                else if(iMode==2) g_theSched.DeleteFrom(pRow->iItem,pRow->iFirstY,pRow->iFirstM,pRow->iFirstD);
                else if(iMode==3) g_theSched.DeleteItem(pRow->iItem);
                RefreshList();
            }
        }
    }
}

void CQtSchedMgrDlg::OnRangeBtn(UINT a_nID){
    const int iIdx=(int)a_nID-IDC_SM_BTN_FIRST;           // 0=全部（末位钮）1=前一天 2=今天 3=后一天 4=本周 5=上月 6=本月 7=下月
    SYSTEMTIME st;
    ::GetLocalTime(&st);
    long long llFrom=QtSchedAbsDay(m_iFromY,m_iFromM,m_iFromD);
    long long llTo=QtSchedAbsDay(m_iToY,m_iToM,m_iToD);
    switch(iIdx){
        case 1: llFrom-=1; llTo-=1; break;                 // 前一天=现范围整体前移
        case 3: llFrom+=1; llTo+=1; break;                 // 后一天
        case 2: llFrom=llTo=QtSchedAbsDay(st.wYear,st.wMonth,st.wDay); break;   // 今天
        case 4:{                                           // 本周=本周一~周日
            long long llToday=QtSchedAbsDay(st.wYear,st.wMonth,st.wDay);
            int iW=QtSchedDowOfAbs(llToday);
            llFrom=llToday-iW+1; llTo=llFrom+6; break; }
        case 5:{                                           // 上月=上月 1 日~月末
            int iY=(st.wMonth==1)?(st.wYear-1):st.wYear;
            int iM=(st.wMonth==1)?12:(st.wMonth-1);
            llFrom=QtSchedAbsDay(iY,iM,1); llTo=llFrom+QtSchedDaysInMonth(iY,iM)-1; break; }
        case 6: llFrom=QtSchedAbsDay(st.wYear,st.wMonth,1); llTo=llFrom+QtSchedDaysInMonth(st.wYear,st.wMonth)-1; break;   // 本月
        case 7:{                                           // 下月
            int iY=(st.wMonth==12)?(st.wYear+1):st.wYear;
            int iM=(st.wMonth==12)?1:(st.wMonth+1);
            llFrom=QtSchedAbsDay(iY,iM,1); llTo=llFrom+QtSchedDaysInMonth(iY,iM)-1; break; }
        case 0: llFrom=QtSchedAbsDay(2000,1,1); llTo=QtSchedAbsDay(2100,12,31); break;   // 全部
        default: break;
    }
    int iY=0,iM=0,iD=0;
    QtSchedCivilFromAbs(llFrom,&iY,&iM,&iD);
    m_iFromY=iY; m_iFromM=iM; m_iFromD=iD;
    QtSchedCivilFromAbs(llTo,&iY,&iM,&iD);
    m_iToY=iY; m_iToM=iM; m_iToD=iD;
    ApplyRangeToDtp();
    RefreshList();
}

// ==================== CQtSchedDelDlg：删除方式三选一（v1.0.178 需求6）====================

BEGIN_MESSAGE_MAP(CQtSchedDelDlg, CDialog)
    ON_WM_CTLCOLOR()
END_MESSAGE_MAP()

CQtSchedDelDlg::CQtSchedDelDlg(CWnd* a_pParent,const CString& a_sWhat) : CDialog()
{
    m_pParentWnd=a_pParent;
    m_sWhat=a_sWhat;
    m_iMode=1;
    m_crBk=m_crText=RGB(0,0,0);
    NONCLIENTMETRICS ncm;
    ZeroMemory(&ncm,sizeof(ncm));
    ncm.cbSize=sizeof(ncm);
    ::SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
    CQtSmTmpl tmpl(DS_MODALFRAME|DS_SETFONT|WS_POPUP|WS_CAPTION|WS_SYSMENU,300,190,11,ncm.lfMessageFont.lfFaceName);
    tmpl.AddItem(WS_TABSTOP|BS_DEFPUSHBUTTON,190,165,50,14,IDOK,0x0080,QtLS(QT_TXT_BTN_OK));
    tmpl.AddItem(WS_TABSTOP|BS_PUSHBUTTON,246,165,50,14,IDCANCEL,0x0080,QtLS(QT_TXT_BTN_CANCEL));
    m_byTmpl.SetSize(tmpl.Size());
    memcpy(m_byTmpl.GetData(),tmpl.Template(),tmpl.Size());
    m_lpDialogTemplate=(DLGTEMPLATE*)m_byTmpl.GetData();
}

void CQtSchedDelDlg::PickColors(){
    if(g_eQtTheme==QT_THEME_DARK){
        m_crBk=RGB(43,46,58); m_crText=RGB(222,226,234);
    }else{
        m_crBk=::GetSysColor(COLOR_BTNFACE); m_crText=::GetSysColor(COLOR_WINDOWTEXT);
    }
    m_brBk.DeleteObject();
    m_brBk.CreateSolidBrush(m_crBk);
}

BOOL CQtSchedDelDlg::OnInitDialog(){
    CDialog::OnInitDialog();
    SetWindowText(QtLS(QT_TXT_SCHM_DEL_TITLE));
    CClientDC dc(this);
    NONCLIENTMETRICS ncm;
    ZeroMemory(&ncm,sizeof(ncm));
    ncm.cbSize=sizeof(ncm);
    ::SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
    m_ft.CreatePointFont(110,ncm.lfMessageFont.lfFaceName,&dc);   // 11pt
    SetFont(&m_ft);
    PickColors();
    // 提示行（行摘要）
    CStatic* pLbl=new CStatic();
    CRect rc0(0,0,10,10);
    pLbl->Create((m_sWhat.IsEmpty())?QtLS(QT_TXT_SCHM_DEL_HINT):m_sWhat,WS_CHILD|WS_VISIBLE|SS_LEFT,rc0,this,0xFFFF);
    pLbl->SetFont(&m_ft);
    pLbl->SetWindowPos(NULL,12,10,276,24,SWP_NOZORDER);
    // 三单选（1=仅本次 2=此和将来 3=所有）
    static const QT_TXT eOpt[3]={QT_TXT_SCHM_DEL_ONE,QT_TXT_SCHM_DEL_FROM,QT_TXT_SCHM_DEL_ALL};
    for(int i=0;i<3;i++){
        CButton* pR=new CButton();
        pR->Create(QtLS(eOpt[i]),WS_CHILD|WS_VISIBLE|WS_TABSTOP|((i==0)?WS_GROUP:0)|BS_AUTORADIOBUTTON,rc0,this,IDC_SDEL_FIRST+i);
        pR->SetFont(&m_ft);
        pR->SetCheck((i==0)?BST_CHECKED:BST_UNCHECKED);
        pR->SetWindowPos(NULL,20,42+i*28,264,22,SWP_NOZORDER);
    }
    // 模板钮字体+subclass 由 MFC 自动；设置字体
    GetDlgItem(IDOK)->SetFont(&m_ft);
    GetDlgItem(IDCANCEL)->SetFont(&m_ft);
    CenterWindow(GetParent());
    return TRUE;
}

void CQtSchedDelDlg::OnOK(){
    for(int i=0;i<3;i++){
        if(IsDlgButtonChecked(IDC_SDEL_FIRST+i)==BST_CHECKED){ m_iMode=i+1; break; }
    }
    CDialog::OnOK();
}

HBRUSH CQtSchedDelDlg::OnCtlColor(CDC* pDC,CWnd* pWnd,UINT nCtlColor){
    HBRUSH hBr=CDialog::OnCtlColor(pDC,pWnd,nCtlColor);
    if(g_eQtTheme==QT_THEME_DARK){
        switch(nCtlColor){
            case CTLCOLOR_DLG:    return (HBRUSH)m_brBk.GetSafeHandle();
            case CTLCOLOR_STATIC: pDC->SetTextColor(m_crText); pDC->SetBkColor(m_crBk); return (HBRUSH)m_brBk.GetSafeHandle();
            case CTLCOLOR_BTN:    pDC->SetTextColor(m_crText); pDC->SetBkColor(m_crBk); return (HBRUSH)m_brBk.GetSafeHandle();
            default: break;
        }
    }
    return hBr;
}
