// ScheduleDlg.cpp：日程编辑窗（创建/修改共用，v1.0.174 任务8335b546）。头注释见 ScheduleDlg.h。

#include "stdafx.h"
#include "ScheduleDlg.h"

// ---- 布局常量（96dpi 像素，经 S() 按 LOGPIXELSY 等比缩放）----
#define QT_SD_W          590     // 客户区宽
#define QT_SD_PAD         12     // 外边距
#define QT_SD_ROW_H       24     // 行高
#define QT_SD_GAP          8     // 块间距
#define QT_SD_LBL_X        12     // 区块标签 x
#define QT_SD_LBL_W        72     // 区块标签宽
#define QT_SD_CX           90     // 内容起始 x
#define QT_SD_CTL_H        22     // 单选/复选/标签高
#define QT_SD_EDIT_H       24     // 单行编辑框高（22 聚焦时顶边框被客户区看行，v1.0.176 需求4 实测）
#define QT_SD_DTP_H        24     // 日期时间选择器高
#define QT_SD_BTN_W        76     // 确定/取消钮宽
#define QT_SD_BTN_H        26     // 确定/取消钮高

// ==================== 内存对话框模板写入器（DLGTEMPLATE/DLGITEMTEMPLATE 字节级组装）====================
class CQtSdTmpl
{
public:
    CQtSdTmpl(DWORD a_dwStyle, int a_iCX, int a_iCY, WORD a_wPt, LPCTSTR a_szFace){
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
    void AddItem(DWORD a_dwStyle, int a_iX, int a_iY, int a_iCX, int a_iCY, WORD a_wId, WORD a_wClassAtom, LPCTSTR a_szText){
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
    void Put(LPCVOID a_p, int a_iLen){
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

// ==================== CQtScheduleDlg ====================

BEGIN_MESSAGE_MAP(CQtScheduleDlg, CDialog)
    ON_WM_CTLCOLOR()
    ON_WM_DESTROY()
    ON_CONTROL_RANGE(BN_CLICKED, IDC_SD_RP_FIRST, IDC_SD_RP_FIRST+7, OnRadioGroup)
    ON_CONTROL_RANGE(BN_CLICKED, IDC_SD_FREQ_FIRST, IDC_SD_FREQ_FIRST+3, OnRadioGroup)
    ON_CONTROL_RANGE(BN_CLICKED, IDC_SD_END_FIRST, IDC_SD_END_FIRST+2, OnRadioGroup)
    ON_CONTROL_RANGE(BN_CLICKED, IDC_SD_ADV_FIRST, IDC_SD_ADV_FIRST+9, OnRadioGroup)   // 10 项（去「提醒」，v1.0.175 需求4）
    ON_CONTROL_RANGE(BN_CLICKED, IDC_SD_TYPE_FIRST, IDC_SD_TYPE_FIRST+3, OnCheckChange)   // 类型单选→摘要刷新 v1.0.176 需求3
    ON_CONTROL_RANGE(BN_CLICKED, IDC_SD_WD_FIRST, IDC_SD_WD_FIRST+6, OnCheckChange)       // 周几多选→摘要刷新 v1.0.176 需求3
    ON_CONTROL_RANGE(BN_CLICKED, IDC_SD_MD_FIRST, IDC_SD_MD_FIRST+30, OnCheckChange)      // 几号多选→摘要刷新 v1.0.176 需求3
    ON_CONTROL_RANGE(BN_CLICKED, IDC_SD_MO_FIRST, IDC_SD_MO_FIRST+11, OnCheckChange)      // 月份多选→摘要刷新 v1.0.176 需求3
    ON_BN_CLICKED(IDC_SD_ALARM, OnAlarmClick)
    ON_EN_CHANGE(IDC_SD_EVERYN, OnEditChange)
    ON_EN_CHANGE(IDC_SD_ENDCOUNT, OnEditChange)
    ON_EN_CHANGE(IDC_SD_ADVD, OnEditChange)
    ON_EN_CHANGE(IDC_SD_ADVH, OnEditChange)
    ON_EN_CHANGE(IDC_SD_ADVM, OnEditChange)
    ON_NOTIFY(DTN_DATETIMECHANGE, IDC_SD_DTP_DATE, OnDtpChange)
    ON_NOTIFY(DTN_DATETIMECHANGE, IDC_SD_DTP_TIME, OnDtpChange)
    ON_NOTIFY(DTN_DATETIMECHANGE, IDC_SD_DTP_END, OnDtpChange)
END_MESSAGE_MAP()

// 提醒设置 UI 序→QT_ADV 枚举（v1.0.175 需求4：去掉「提醒」项；QT_ADV_REMIND 仅作旧数据兼容，UI 不再出现）
static const int s_aAdvUiEnum[10]={QT_ADV_START,QT_ADV_5M,QT_ADV_10M,QT_ADV_15M,QT_ADV_30M,
                                   QT_ADV_1H,QT_ADV_1D,QT_ADV_2D,QT_ADV_1W,QT_ADV_CUSTOM};
static int QtAdvUiFromEnum(int a_iEnum){
    for(int i=0;i<10;i++){
        if(s_aAdvUiEnum[i]==a_iEnum) return i;
    }
    return 0;   // 旧数据 QT_ADV_REMIND 等未知值→「开始时」
}
static int QtAdvEnumFromUi(int a_iUi){
    return (a_iUi>=0 && a_iUi<10)?s_aAdvUiEnum[a_iUi]:QT_ADV_START;
}

CQtScheduleDlg::CQtScheduleDlg(const QT_SCHEDULE& a_sInit, BOOL a_bEdit, CWnd* a_pParent) : CDialog(){
    m_pParentWnd=a_pParent;                                // owner=主对话框（DoModal 模态禁用主窗；日程菜单路径传入 Host()）
    m_sData=a_sInit;
    m_bEdit=a_bEdit;
    m_pDtpDate=NULL;
    m_pDtpTime=NULL;
    m_pDtpEnd=NULL;
    m_pChkAlarm=NULL;
    m_pEdtNote=NULL;
    m_pEdtSummary=NULL;
    m_iW=QT_SD_W;
    m_bOwnerWasTopmost=FALSE;
    m_bEndTouched=FALSE;                                  // 每次打开重置：提醒日期变更自动同步结束日期 v1.0.177
    m_bEndSyncing=FALSE;
    m_iDpi=96;
    m_crBk=m_crText=m_crEditBk=RGB(0,0,0);
    // 字体名取系统消息字体（与月历/提醒窗同源）；模板 11pt，OnInitDialog 再 CreatePointFont(110) 统一
    NONCLIENTMETRICS ncm;
    ZeroMemory(&ncm,sizeof(ncm));
    ncm.cbSize=sizeof(ncm);
    ::SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
    CQtSdTmpl tmpl(DS_MODALFRAME|DS_SETFONT|WS_POPUP|WS_CAPTION|WS_SYSMENU,400,300,11,ncm.lfMessageFont.lfFaceName);   // 无 WS_MINIMIZEBOX：模态窗不可最小化
    tmpl.AddItem(WS_TABSTOP|BS_DEFPUSHBUTTON,290,280,50,14,IDOK,0x0080,QtLS(QT_TXT_BTN_OK));
    tmpl.AddItem(WS_TABSTOP|BS_PUSHBUTTON,345,280,50,14,IDCANCEL,0x0080,QtLS(QT_TXT_BTN_CANCEL));
    m_byTmpl.SetSize(tmpl.Size());
    memcpy(m_byTmpl.GetData(),tmpl.Template(),tmpl.Size());   // 写入器内部缓冲 → 成员缓冲（DoModal 期间持续有效）
    m_lpDialogTemplate=(DLGTEMPLATE*)m_byTmpl.GetData();
}

CQtScheduleDlg::~CQtScheduleDlg(){
    for(int i=0;i<(int)m_aOwn.GetSize();i++) delete m_aOwn[i];   // 窗体已随 DoModal 结束销毁，此处仅回收 C++ 对象
}

void CQtScheduleDlg::PickColors(){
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

void CQtScheduleDlg::Register(CWnd* a_pWnd, int a_iBlock, int a_iRow, int a_iX, int a_iW, int a_iH, DWORD a_dwNeed){
    QT_SD_CTRL c;
    c.pWnd=a_pWnd; c.iBlock=a_iBlock; c.iRow=a_iRow; c.iX=a_iX; c.iW=a_iW; c.iH=a_iH; c.dwNeed=a_dwNeed;
    m_aCtl.Add(c);
    if(a_pWnd) a_pWnd->SetFont(&m_ft);
}

CButton* CQtScheduleDlg::AddRadio(int a_id, LPCTSTR a_szText, int a_iBlock, int a_iRow, int a_iX, int a_iW, DWORD a_dwNeed, BOOL a_bGroup, BOOL a_bCheck){
    CButton* p=new CButton();
    DWORD dwStyle=WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTORADIOBUTTON|((a_bGroup)?WS_GROUP:0);
    CRect rc(0,0,10,10);
    if(!p->Create(a_szText,dwStyle,rc,this,a_id)){ delete p; return NULL; }
    p->SetCheck((a_bCheck)?BST_CHECKED:BST_UNCHECKED);
    m_aOwn.Add(p);
    Register(p,a_iBlock,a_iRow,a_iX,a_iW,QT_SD_CTL_H,a_dwNeed);
    return p;
}

CButton* CQtScheduleDlg::AddCheck(int a_id, LPCTSTR a_szText, int a_iBlock, int a_iRow, int a_iX, int a_iW, DWORD a_dwNeed, BOOL a_bCheck){
    CButton* p=new CButton();
    CRect rc(0,0,10,10);
    if(!p->Create(a_szText,WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_GROUP|BS_AUTOCHECKBOX,rc,this,a_id)){ delete p; return NULL; }
    p->SetCheck((a_bCheck)?BST_CHECKED:BST_UNCHECKED);
    m_aOwn.Add(p);
    Register(p,a_iBlock,a_iRow,a_iX,a_iW,QT_SD_CTL_H,a_dwNeed);
    return p;
}

CStatic* CQtScheduleDlg::AddLabel(LPCTSTR a_szText, int a_iBlock, int a_iRow, int a_iX, int a_iW, DWORD a_dwNeed){
    CStatic* p=new CStatic();
    CRect rc(0,0,10,10);
    if(!p->Create(a_szText,WS_CHILD|WS_VISIBLE|WS_GROUP|SS_LEFT|SS_CENTERIMAGE,rc,this,0xFFFF)){ delete p; return NULL; }
    m_aOwn.Add(p);
    Register(p,a_iBlock,a_iRow,a_iX,a_iW,QT_SD_CTL_H,a_dwNeed);
    return p;
}

CEdit* CQtScheduleDlg::AddEdit(int a_id, int a_iBlock, int a_iRow, int a_iX, int a_iW, int a_iH, DWORD a_dwStyle, int a_iLimit, DWORD a_dwNeed){
    CEdit* p=new CEdit();
    CRect rc(0,0,10,10);
    if(!p->Create(WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_GROUP|WS_BORDER|ES_LEFT|a_dwStyle,rc,this,a_id)){ delete p; return NULL; }
    p->SetLimitText((UINT)a_iLimit);
    m_aOwn.Add(p);
    Register(p,a_iBlock,a_iRow,a_iX,a_iW,a_iH,a_dwNeed);
    return p;
}

CDateTimeCtrl* CQtScheduleDlg::AddDatePicker(int a_id, int a_iBlock, int a_iRow, int a_iX, DWORD a_dwStyle, DWORD a_dwNeed){
    CDateTimeCtrl* p=new CDateTimeCtrl();
    CRect rc(0,0,10,10);
    if(!p->Create(WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_GROUP|a_dwStyle,rc,this,a_id)){ delete p; return NULL; }
    m_aOwn.Add(p);
    Register(p,a_iBlock,a_iRow,a_iX,126,QT_SD_DTP_H,a_dwNeed);
    return p;
}

// 七区块控件创建（顺序=Tab 序；每个单选组首项与其后首个非单选控件均带 WS_GROUP 分组）
void CQtScheduleDlg::CreateControls(){
    // ① 类型
    AddLabel(QtLS(QT_TXT_SCH_TYPE),QT_SD_BLK_TYPE,0,QT_SD_LBL_X,QT_SD_LBL_W,0);
    static const int aTX[4]={90,170,250,330};
    static const int aTW[4]={80,80,80,96};
    for(int i=0;i<4;i++){
        AddRadio(IDC_SD_TYPE_FIRST+i,QtLS((QT_TXT)(QT_TXT_SCH_TYPE_EVENT+i)),QT_SD_BLK_TYPE,0,aTX[i],aTW[i],0,(i==0)?TRUE:FALSE,(i==QT_SCHED_EVENT)?TRUE:FALSE);
    }
    // ② 提醒时间：日期 + 时间（DTS_UPDOWN 免弹钟面）
    AddLabel(QtLS(QT_TXT_SCH_TIME),QT_SD_BLK_TIME,0,QT_SD_LBL_X,QT_SD_LBL_W,0);
    AddLabel(QtLS(QT_TXT_SCH_TIME_DATE),QT_SD_BLK_TIME,0,QT_SD_CX,36,0);
    m_pDtpDate=AddDatePicker(IDC_SD_DTP_DATE,QT_SD_BLK_TIME,0,128,DTS_SHORTDATEFORMAT,0);
    AddLabel(QtLS(QT_TXT_SCH_TIME_CLOCK),QT_SD_BLK_TIME,0,262,36,0);
    m_pDtpTime=AddDatePicker(IDC_SD_DTP_TIME,QT_SD_BLK_TIME,0,300,DTS_TIMEFORMAT|DTS_UPDOWN,0);
    // ③ 重复（八选一）
    AddLabel(QtLS(QT_TXT_SCH_REPEAT),QT_SD_BLK_REPEAT,0,QT_SD_LBL_X,QT_SD_LBL_W,0);
    static const int aRX[8]={90,154,206,302,354,406,458,510};
    static const int aRW[8]={64,52,96,52,52,52,52,64};
    for(int i=0;i<8;i++){
        AddRadio(IDC_SD_RP_FIRST+i,QtLS((QT_TXT)(QT_TXT_SCH_RP_NONE+i)),QT_SD_BLK_REPEAT,0,aRX[i],aRW[i],0,(i==0)?TRUE:FALSE,(i==QT_RP_NONE)?TRUE:FALSE);
    }
    // ④ 自定义：频率（四选一）+ 第二级
    AddLabel(QtLS(QT_TXT_SCH_FREQ),QT_SD_BLK_FREQ,0,QT_SD_LBL_X,QT_SD_LBL_W,QT_SD_N_CUSTOM);
    static const int aFX[4]={90,140,190,240};
    for(int i=0;i<4;i++){
        AddRadio(IDC_SD_FREQ_FIRST+i,QtLS((QT_TXT)(QT_TXT_SCH_FREQ_DAY+i)),QT_SD_BLK_FREQ,0,aFX[i],48,QT_SD_N_CUSTOM,(i==0)?TRUE:FALSE,(i==QT_FR_DAY)?TRUE:FALSE);
    }
    AddLabel(QtLS(QT_TXT_SCH_EVERY),QT_SD_BLK_FREQ,0,296,24,QT_SD_N_CUSTOM|QT_SD_N_FR_DAY);
    AddEdit(IDC_SD_EVERYN,QT_SD_BLK_FREQ,0,322,48,QT_SD_EDIT_H,ES_NUMBER|ES_AUTOHSCROLL,3,QT_SD_N_CUSTOM|QT_SD_N_FR_DAY);
    AddLabel(QtLS(QT_TXT_SCH_FREQ_DAY),QT_SD_BLK_FREQ,0,376,40,QT_SD_N_CUSTOM|QT_SD_N_FR_DAY);
    for(int i=0;i<7;i++){                                   // 周：周几多选（周日起，与 QT_TXT_WDAY_* 序一致）
        AddCheck(IDC_SD_WD_FIRST+i,QtLS((QT_TXT)(QT_TXT_WDAY_SUN+i)),QT_SD_BLK_SUB,0,QT_SD_CX+i*62,62,QT_SD_N_CUSTOM|QT_SD_N_FR_WEEK,FALSE);
    }
    for(int i=0;i<31;i++){                                  // 月：几号多选（1-31，3 行）
        CString s;
        s.Format(_T("%d"),i+1);
        AddCheck(IDC_SD_MD_FIRST+i,s,QT_SD_BLK_SUB,i/11,QT_SD_CX+(i%11)*40,40,QT_SD_N_CUSTOM|QT_SD_N_FR_MONTH,FALSE);
    }
    for(int i=0;i<12;i++){                                  // 年：月份多选（1-12）
        CString s;
        s.Format(_T("%d"),i+1);
        AddCheck(IDC_SD_MO_FIRST+i,s,QT_SD_BLK_SUB,0,QT_SD_CX+i*40,40,QT_SD_N_CUSTOM|QT_SD_N_FR_YEAR,FALSE);
    }
    // ⑤ 结束重复（三选一 + 结束日期 / 次数）；三单选连续创建防被带 WS_GROUP 的二级控件拆散单选组（v1.0.175 需求5）；
    //    整块挂 QT_SD_N_RP_NOTNONE：选「不重复」时隐藏（需求3）
    AddLabel(QtLS(QT_TXT_SCH_END),QT_SD_BLK_END,0,QT_SD_LBL_X,QT_SD_LBL_W,QT_SD_N_RP_NOTNONE);
    AddRadio(IDC_SD_END_FIRST+0,QtLS(QT_TXT_SCH_END_NEVER),QT_SD_BLK_END,0,QT_SD_CX,84,QT_SD_N_RP_NOTNONE,TRUE,TRUE);
    AddRadio(IDC_SD_END_FIRST+1,QtLS(QT_TXT_SCH_END_DATE),QT_SD_BLK_END,0,174,60,QT_SD_N_RP_NOTNONE,FALSE,FALSE);
    AddRadio(IDC_SD_END_FIRST+2,QtLS(QT_TXT_SCH_END_COUNT),QT_SD_BLK_END,0,366,60,QT_SD_N_RP_NOTNONE,FALSE,FALSE);
    m_pDtpEnd=AddDatePicker(IDC_SD_DTP_END,QT_SD_BLK_END,0,236,DTS_SHORTDATEFORMAT,QT_SD_N_RP_NOTNONE|QT_SD_N_END_DATE);
    AddEdit(IDC_SD_ENDCOUNT,QT_SD_BLK_END,0,428,48,QT_SD_EDIT_H,ES_NUMBER|ES_AUTOHSCROLL,4,QT_SD_N_RP_NOTNONE|QT_SD_N_END_COUNT);
    // ⑥ 提醒设置（十选一，两行同组 5+5；自定义天/小时/分钟）——v1.0.176 需求2：旧版 row0 六项零间隙
    //    （x[i]+w[i]==x[i+1]，11pt「10 分钟前」实测≈78px>76px）横向叠字；重排每项预留文本+radio 圆+余量；
    //    UI 序→枚举映射见 s_aAdvUiEnum（0=开始时…9=自定义）不变
    AddLabel(QtLS(QT_TXT_SCH_ADV),QT_SD_BLK_ADV,0,QT_SD_LBL_X,QT_SD_LBL_W,0);
    static const int aAX0[5]={90,178,272,368,464};
    static const int aAW0[5]={84,90,92,92,92};
    for(int i=0;i<5;i++){
        AddRadio(IDC_SD_ADV_FIRST+i,QtLS((QT_TXT)(QT_TXT_SCH_ADV_START+i)),QT_SD_BLK_ADV,0,aAX0[i],aAW0[i],0,(i==0)?TRUE:FALSE,(i==0)?TRUE:FALSE);
    }
    static const int aAX1[5]={90,178,266,354,442};
    static const int aAW1[5]={84,84,84,84,84};
    for(int i=0;i<5;i++){
        AddRadio(IDC_SD_ADV_FIRST+5+i,QtLS((QT_TXT)(QT_TXT_SCH_ADV_1H+i)),QT_SD_BLK_ADV,1,aAX1[i],aAW1[i],0,FALSE,FALSE);
    }
    AddLabel(QtLS(QT_TXT_SCH_ADV_DAYS),QT_SD_BLK_ADV,2,QT_SD_CX,24,QT_SD_N_ADV_CUSTOM);
    AddEdit(IDC_SD_ADVD,QT_SD_BLK_ADV,2,116,44,QT_SD_EDIT_H,ES_NUMBER|ES_AUTOHSCROLL,3,QT_SD_N_ADV_CUSTOM);
    AddLabel(QtLS(QT_TXT_SCH_ADV_HOURS),QT_SD_BLK_ADV,2,168,30,QT_SD_N_ADV_CUSTOM);
    AddEdit(IDC_SD_ADVH,QT_SD_BLK_ADV,2,200,44,QT_SD_EDIT_H,ES_NUMBER|ES_AUTOHSCROLL,3,QT_SD_N_ADV_CUSTOM);
    AddLabel(QtLS(QT_TXT_SCH_ADV_MINS),QT_SD_BLK_ADV,2,252,30,QT_SD_N_ADV_CUSTOM);
    AddEdit(IDC_SD_ADVM,QT_SD_BLK_ADV,2,284,44,QT_SD_EDIT_H,ES_NUMBER|ES_AUTOHSCROLL,3,QT_SD_N_ADV_CUSTOM);
    // ⑦ 闹钟提醒（开关）
    AddLabel(QtLS(QT_TXT_SCH_ALARM),QT_SD_BLK_ALARM,0,QT_SD_LBL_X,QT_SD_LBL_W,0);
    m_pChkAlarm=AddCheck(IDC_SD_ALARM,QtLS(QT_TXT_SCH_ALARM_ON),QT_SD_BLK_ALARM,0,QT_SD_CX,240,0,FALSE);
    // ⑧ 备注（多行，≤500 字符）；宽度随持久化客户区宽 m_iW
    AddLabel(QtLS(QT_TXT_SCH_NOTE),QT_SD_BLK_NOTE,0,QT_SD_LBL_X,QT_SD_LBL_W,0);
    m_pEdtNote=AddEdit(IDC_SD_NOTE,QT_SD_BLK_NOTE,0,QT_SD_CX,m_iW-QT_SD_CX-QT_SD_PAD,64,WS_VSCROLL|ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN,QT_SCHED_NOTE_MAX,0);
    // ⑨ 摘要提示（v1.0.175 需求6：只读多行，每次修改实时组句；块高按控件实际底边计，见 Relayout）
    //    基础高 72=4 行；UpdateSummary 量文本超 4 行时自动增高（软上限 10 行，软上限外靠滚动）v1.0.177 需求3
    AddLabel(QtLS(QT_TXT_SCH_SUM_LABEL),QT_SD_BLK_SUM,0,QT_SD_LBL_X,QT_SD_LBL_W,0);
    m_pEdtSummary=AddEdit(IDC_SD_SUMMARY,QT_SD_BLK_SUM,0,QT_SD_CX,m_iW-QT_SD_CX-QT_SD_PAD,72,ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL,0,0);
    // 确定/取消（模板钮，登记后随 Relayout 定位）
    Register(&m_btnOK,QT_SD_BLK_BTN,0,m_iW-QT_SD_PAD-QT_SD_BTN_W*2-8,QT_SD_BTN_W,QT_SD_BTN_H,0);
    Register(&m_btnCancel,QT_SD_BLK_BTN,0,m_iW-QT_SD_PAD-QT_SD_BTN_W,QT_SD_BTN_W,QT_SD_BTN_H,0);
}

BOOL CQtScheduleDlg::OnInitDialog(){
    CDialog::OnInitDialog();
    SetWindowText(QtLS((m_bEdit)?QT_TXT_SCH_DLG_EDIT:QT_TXT_SCH_DLG_ADD));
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
    m_btnOK.SubclassDlgItem(IDOK,this);
    m_btnCancel.SubclassDlgItem(IDCANCEL,this);
    m_btnOK.SetFont(&m_ft);
    m_btnCancel.SetFont(&m_ft);
    // v1.0.175 需求1：窗位持久化；v1.0.176 需求1修订：只恢复 Left/Top——窗宽/窗高一律按
    // Relayout 内容计算（旧版恢复保存高度致确定/取消钮下方大片留白）；SaveRect 仍写四键保持 ini 兼容
    CRect rcSaved;
    BOOL bPlaced=LoadRect(rcSaved);
    CreateControls();
    ApplyData();                                            // 含 Relayout（定窗宽高）
    // Tab 序：两钮移到末尾（z 序底=Tab 序尾）
    m_btnCancel.SetWindowPos(&wndBottom,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    m_btnOK.SetWindowPos(&wndBottom,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    UpdateSummary();                                        // 摘要初次填充（需求6）
    if(bPlaced){
        SetWindowPos(NULL,rcSaved.left,rcSaved.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);   // 只恢复位置，宽高随内容 v1.0.176
    }else{
        CenterWindow(GetParent());
    }
    // v1.0.176 需求5/6：owner=主窗（TOPMOST 带）会把 owned 模态窗拖进置顶带——盖住所有普通
    // 窗口、DTP 下拉月历（普通 popup）反被压住。自身与 owner 一并降普通层；主窗置顶自愈
    // 在模态期已被 EnsureMainTopmost 的 !IsWindowEnabled() 短路，不会反压；关闭时还原
    {
        CWnd* pOwner=GetOwner();
        if(!pOwner) pOwner=GetParent();
        if(pOwner && pOwner->GetSafeHwnd()){
            m_bOwnerWasTopmost=(pOwner->GetExStyle()&WS_EX_TOPMOST)!=0;
            if(m_bOwnerWasTopmost) pOwner->SetWindowPos(&wndNoTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        }
        SetWindowPos(&wndNoTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }
    return TRUE;
}

HBRUSH CQtScheduleDlg::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor){
    HBRUSH hBr=CDialog::OnCtlColor(pDC,pWnd,nCtlColor);
    if(g_eQtTheme==QT_THEME_DARK){                          // 暗主题：底/字色随主题，文字可读（NFR-3）
        switch(nCtlColor){                                   // NFR-3：nCtlColor 是 CTLCOLOR_* 值（0..6），非 WM_CTLCOLOR* 消息号
            case CTLCOLOR_DLG:        return (HBRUSH)m_brBk.GetSafeHandle();
            case CTLCOLOR_STATIC:     pDC->SetTextColor(m_crText); pDC->SetBkColor(m_crBk); return (HBRUSH)m_brBk.GetSafeHandle();
            case CTLCOLOR_EDIT:       pDC->SetTextColor(m_crText); pDC->SetBkColor(m_crEditBk); return (HBRUSH)m_brEdit.GetSafeHandle();
            case CTLCOLOR_BTN:        pDC->SetTextColor(m_crText); pDC->SetBkColor(m_crBk); return (HBRUSH)m_brBk.GetSafeHandle();
            default: break;
        }
    }
    return hBr;
}

void CQtScheduleDlg::OnRadioGroup(UINT a_nID){
    UNREFERENCED_PARAMETER(a_nID);
    Relayout();
    UpdateSummary();                                        // 需求6：单选切换→摘要即时刷新
}

void CQtScheduleDlg::OnDtpChange(NMHDR* a_pNm,LRESULT* a_pRes){
    if(a_pRes) *a_pRes=0;
    if(a_pNm && a_pNm->idFrom==IDC_SD_DTP_DATE){           // 提醒日期变更→未手改过结束日期则自动同步 v1.0.177 需求2
        if(!m_bEndTouched && m_pDtpDate && m_pDtpEnd){
            int iY=0,iM=0,iD=0;
            if(GetDtp(m_pDtpDate,&iY,&iM,&iD,NULL,NULL)){
                SYSTEMTIME st;
                ZeroMemory(&st,sizeof(st));
                st.wYear=(WORD)iY; st.wMonth=(WORD)iM; st.wDay=(WORD)iD;
                m_bEndSyncing=TRUE;                         // 同步触发的 DTN 回调不置 m_bEndTouched（本进程内消息，同步重入）
                m_pDtpEnd->SetTime(&st);
                m_bEndSyncing=FALSE;
            }
        }
    }else if(a_pNm && a_pNm->idFrom==IDC_SD_DTP_END){
        if(!m_bEndSyncing) m_bEndTouched=TRUE;              // 用户手改结束日期→此后停止自动同步
    }
    UpdateSummary();                                        // 需求6：日期/时间变更→摘要刷新
}

void CQtScheduleDlg::OnEditChange(){
    UpdateSummary();                                        // 需求6：数值输入变更→摘要刷新
}

void CQtScheduleDlg::OnAlarmClick(){
    UpdateSummary();                                        // 需求6：闹钟勾选→摘要刷新
}

void CQtScheduleDlg::OnCheckChange(UINT a_nID){
    UNREFERENCED_PARAMETER(a_nID);
    UpdateSummary();                                        // v1.0.176 需求3：类型单选/周几/几号/月份多选→摘要刷新
}

void CQtScheduleDlg::OnDestroy(){
    SaveRect();                                             // 需求1：任一关闭路径（确定/取消/[X]）存窗位
    // v1.0.176 需求5/6：还原 owner 置顶态（主窗自愈拍亦会自行拉回，此处即时还原）
    {
        CWnd* pOwner=GetOwner();
        if(!pOwner) pOwner=GetParent();
        if(m_bOwnerWasTopmost && pOwner && pOwner->GetSafeHwnd())
            pOwner->SetWindowPos(&wndTopMost,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }
    CDialog::OnDestroy();
}

int CQtScheduleDlg::CheckedIndex(int a_idFirst, int a_iCount) const {
    for(int i=0;i<a_iCount;i++){
        if(IsDlgButtonChecked(a_idFirst+i)==BST_CHECKED) return i;
    }
    return -1;
}

void CQtScheduleDlg::CheckRadio(int a_idFirst, int a_iCount, int a_iSel){
    if(a_iSel<0 || a_iSel>=a_iCount) a_iSel=0;
    for(int i=0;i<a_iCount;i++) CheckDlgButton(a_idFirst+i,(i==a_iSel)?BST_CHECKED:BST_UNCHECKED);
}

DWORD CQtScheduleDlg::MaskFromChecks(int a_idFirst, int a_iCount) const {
    DWORD dw=0;
    for(int i=0;i<a_iCount;i++){
        if(IsDlgButtonChecked(a_idFirst+i)==BST_CHECKED) dw|=(1UL<<i);
    }
    return dw;
}

void CQtScheduleDlg::ChecksFromMask(int a_idFirst, int a_iCount, DWORD a_dwMask){
    for(int i=0;i<a_iCount;i++) CheckDlgButton(a_idFirst+i,((a_dwMask>>i)&1UL)?BST_CHECKED:BST_UNCHECKED);
}

int CQtScheduleDlg::EditInt(int a_id, int a_iMin, int a_iMax) const {
    CString s;
    GetDlgItemText(a_id,s);
    int iVal=_ttoi(s);
    if(iVal<a_iMin) iVal=a_iMin;
    if(iVal>a_iMax) iVal=a_iMax;
    return iVal;
}

void CQtScheduleDlg::SetEditInt(int a_id, int a_iVal){
    CString s;
    s.Format(_T("%d"),a_iVal);
    SetDlgItemText(a_id,s);
}

void CQtScheduleDlg::SetDtp(CDateTimeCtrl* a_pDtp, int a_iY, int a_iM, int a_iD, int a_iH, int a_iMi){
    if(!a_pDtp) return;
    SYSTEMTIME st;
    ZeroMemory(&st,sizeof(st));
    st.wYear=(WORD)a_iY; st.wMonth=(WORD)a_iM; st.wDay=(WORD)a_iD;
    st.wHour=(WORD)a_iH; st.wMinute=(WORD)a_iMi;
    st.wDayOfWeek=(WORD)QtSchedDayOfWeek(a_iY,a_iM,a_iD);
    a_pDtp->SetTime(&st);
}

BOOL CQtScheduleDlg::GetDtp(CDateTimeCtrl* a_pDtp, int* a_piY, int* a_piM, int* a_piD, int* a_piH, int* a_piMi){
    if(!a_pDtp) return FALSE;
    SYSTEMTIME st;
    ZeroMemory(&st,sizeof(st));
    if(a_pDtp->GetTime(&st)!=GDT_VALID) return FALSE;
    if(a_piY) *a_piY=st.wYear;
    if(a_piM) *a_piM=st.wMonth;
    if(a_piD) *a_piD=st.wDay;
    if(a_piH) *a_piH=st.wHour;
    if(a_piMi) *a_piMi=st.wMinute;
    return TRUE;
}

// 二级控件可见位：自定义→频率；结束→日期/次数；提醒→自定义三数值；重复≠不重复→结束区可见（需求3）
DWORD CQtScheduleDlg::CurrentNeed() const {
    DWORD dw=0;
    if(CheckedIndex(IDC_SD_RP_FIRST,8)!=QT_RP_NONE) dw|=QT_SD_N_RP_NOTNONE;
    if(CheckedIndex(IDC_SD_RP_FIRST,8)==QT_RP_CUSTOM){
        dw|=QT_SD_N_CUSTOM;
        switch(CheckedIndex(IDC_SD_FREQ_FIRST,4)){
            case QT_FR_DAY:   dw|=QT_SD_N_FR_DAY;   break;
            case QT_FR_WEEK:  dw|=QT_SD_N_FR_WEEK;  break;
            case QT_FR_MONTH: dw|=QT_SD_N_FR_MONTH; break;
            case QT_FR_YEAR:  dw|=QT_SD_N_FR_YEAR;  break;
            default: break;
        }
    }
    switch(CheckedIndex(IDC_SD_END_FIRST,3)){
        case QT_END_DATE:  dw|=QT_SD_N_END_DATE;  break;
        case QT_END_COUNT: dw|=QT_SD_N_END_COUNT; break;
        default: break;
    }
    if(CheckedIndex(IDC_SD_ADV_FIRST,10)==9) dw|=QT_SD_N_ADV_CUSTOM;   // UI 序 9=自定义（去「提醒」后 10 项）
    return dw;
}

// 按块顺序累计高度：块内可见控件按行偏移；块高=可见控件实际底边最大值（备注 64/摘要 40 等高控件不再被后续块遮盖，v1.0.175 需求2）；
// 不可见块不占高（自定义未选时窗口紧凑）；宽度随持久化 m_iW（需求1）
void CQtScheduleDlg::Relayout(){
    DWORD dwNeed=CurrentNeed();
    int iY=QT_SD_PAD;
    for(int b=0;b<QT_SD_BLK_COUNT;b++){
        int iBlockH=0;
        for(int i=0;i<(int)m_aCtl.GetSize();i++){
            const QT_SD_CTRL& c=m_aCtl[i];
            if(c.iBlock==b && (c.dwNeed&dwNeed)==c.dwNeed && c.iRow*QT_SD_ROW_H+c.iH>iBlockH) iBlockH=c.iRow*QT_SD_ROW_H+c.iH;
        }
        for(int i=0;i<(int)m_aCtl.GetSize();i++){
            const QT_SD_CTRL& c=m_aCtl[i];
            if(c.iBlock!=b || !c.pWnd) continue;
            BOOL bShow=((c.dwNeed&dwNeed)==c.dwNeed)?TRUE:FALSE;
            c.pWnd->ShowWindow((bShow)?SW_SHOW:SW_HIDE);
            if(bShow) c.pWnd->SetWindowPos(NULL,S(c.iX),iY+S(c.iRow*QT_SD_ROW_H),S(c.iW),S(c.iH),SWP_NOZORDER|SWP_NOACTIVATE);
        }
        if(iBlockH>0) iY+=S(iBlockH)+S(QT_SD_GAP);
    }
    iY+=S(QT_SD_PAD-QT_SD_GAP);                              // 末块已多加一个块间距，补回底边距
    CRect rc(0,0,S(m_iW),iY);
    CalcWindowRect(&rc);
    SetWindowPos(NULL,0,0,rc.Width(),rc.Height(),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    Invalidate(FALSE);
}

void CQtScheduleDlg::ApplyData(){
    CheckRadio(IDC_SD_TYPE_FIRST,4,m_sData.iType);
    SetDtp(m_pDtpDate,m_sData.iYear,m_sData.iMonth,m_sData.iDay,0,0);
    SetDtp(m_pDtpTime,2000,1,1,m_sData.iHour,m_sData.iMinute);
    CheckRadio(IDC_SD_RP_FIRST,8,m_sData.iRepeat);
    CheckRadio(IDC_SD_FREQ_FIRST,4,m_sData.iFreq);
    SetEditInt(IDC_SD_EVERYN,m_sData.iEveryN);
    ChecksFromMask(IDC_SD_WD_FIRST,7,m_sData.dwMask);
    ChecksFromMask(IDC_SD_MD_FIRST,31,m_sData.dwMask);
    ChecksFromMask(IDC_SD_MO_FIRST,12,m_sData.dwMask);
    CheckRadio(IDC_SD_END_FIRST,3,m_sData.iEndKind);
    if(!QtSchedIsValidDate(m_sData.iEndYear,m_sData.iEndMonth,m_sData.iEndDay)){
        m_sData.iEndYear=m_sData.iYear; m_sData.iEndMonth=m_sData.iMonth; m_sData.iEndDay=m_sData.iDay;
    }
    SetDtp(m_pDtpEnd,m_sData.iEndYear,m_sData.iEndMonth,m_sData.iEndDay,0,0);
    SetEditInt(IDC_SD_ENDCOUNT,m_sData.iEndCount);
    CheckRadio(IDC_SD_ADV_FIRST,10,QtAdvUiFromEnum(m_sData.iAdvKind));   // 旧值 QT_ADV_REMIND→UI 序 0（开始时）
    SetEditInt(IDC_SD_ADVD,m_sData.iAdvDays);
    SetEditInt(IDC_SD_ADVH,m_sData.iAdvHours);
    SetEditInt(IDC_SD_ADVM,m_sData.iAdvMins);
    if(m_pChkAlarm) m_pChkAlarm->SetCheck((m_sData.bAlarm)?BST_CHECKED:BST_UNCHECKED);
    if(m_pEdtNote) m_pEdtNote->SetWindowText(m_sData.sNote);
    Relayout();
    UpdateSummary();                                        // 需求6：回填后摘要初次组句
}

void CQtScheduleDlg::Collect(){
    m_sData.iType=CheckedIndex(IDC_SD_TYPE_FIRST,4);
    if(m_sData.iType<0) m_sData.iType=QT_SCHED_EVENT;      // AC-6：零选回退「日程」
    GetDtp(m_pDtpDate,&m_sData.iYear,&m_sData.iMonth,&m_sData.iDay,NULL,NULL);
    GetDtp(m_pDtpTime,NULL,NULL,NULL,&m_sData.iHour,&m_sData.iMinute);
    m_sData.iRepeat=CheckedIndex(IDC_SD_RP_FIRST,8);
    if(m_sData.iRepeat<0) m_sData.iRepeat=QT_RP_NONE;
    m_sData.iFreq=CheckedIndex(IDC_SD_FREQ_FIRST,4);
    if(m_sData.iFreq<0) m_sData.iFreq=QT_FR_DAY;
    m_sData.iEveryN=EditInt(IDC_SD_EVERYN,1,999);            // A3：每 N 天 1~999
    m_sData.dwMask=MaskFromChecks(IDC_SD_WD_FIRST,7)|MaskFromChecks(IDC_SD_MD_FIRST,31)|MaskFromChecks(IDC_SD_MO_FIRST,12);
    m_sData.iEndKind=CheckedIndex(IDC_SD_END_FIRST,3);
    if(m_sData.iEndKind<0) m_sData.iEndKind=QT_END_NEVER;
    if(!GetDtp(m_pDtpEnd,&m_sData.iEndYear,&m_sData.iEndMonth,&m_sData.iEndDay,NULL,NULL)){
        m_sData.iEndYear=m_sData.iYear; m_sData.iEndMonth=m_sData.iMonth; m_sData.iEndDay=m_sData.iDay;
    }
    m_sData.iEndCount=EditInt(IDC_SD_ENDCOUNT,1,9999);
    m_sData.iAdvKind=QtAdvEnumFromUi(CheckedIndex(IDC_SD_ADV_FIRST,10));   // UI 序→枚举（-1/越界→开始时）
    m_sData.iAdvDays=EditInt(IDC_SD_ADVD,0,999);
    m_sData.iAdvHours=EditInt(IDC_SD_ADVH,0,999);
    m_sData.iAdvMins=EditInt(IDC_SD_ADVM,0,999);
    m_sData.bAlarm=(m_pChkAlarm && m_pChkAlarm->GetCheck()==BST_CHECKED)?TRUE:FALSE;
    if(m_pEdtNote) m_pEdtNote->GetWindowText(m_sData.sNote);
    if(m_sData.sNote.GetLength()>QT_SCHED_NOTE_MAX) m_sData.sNote=m_sData.sNote.Left(QT_SCHED_NOTE_MAX);   // 落库 ≤500
}

// 保存校验：多选组空 / 结束日期须晚于起始日期（其余越界值已在 Collect 钳制）
BOOL CQtScheduleDlg::Validate(){
    CString sMsg;
    if(CheckedIndex(IDC_SD_RP_FIRST,8)==QT_RP_CUSTOM){
        switch(CheckedIndex(IDC_SD_FREQ_FIRST,4)){
            case QT_FR_WEEK:  if(MaskFromChecks(IDC_SD_WD_FIRST,7)==0) sMsg=QtLS(QT_TXT_SCH_ERR_MASK_EMPTY); break;
            case QT_FR_MONTH: if(MaskFromChecks(IDC_SD_MD_FIRST,31)==0) sMsg=QtLS(QT_TXT_SCH_ERR_MASK_EMPTY); break;
            case QT_FR_YEAR:  if(MaskFromChecks(IDC_SD_MO_FIRST,12)==0) sMsg=QtLS(QT_TXT_SCH_ERR_MASK_EMPTY); break;
            default: break;
        }
    }
    if(sMsg.IsEmpty() && CheckedIndex(IDC_SD_RP_FIRST,8)!=QT_RP_NONE && CheckedIndex(IDC_SD_END_FIRST,3)==QT_END_DATE){   // 「不重复」不验结束日期（结束区已隐藏，残留旧值不拦截保存）v1.0.177 需求1
        int iSY=0,iSM=0,iSD=0,iEY=0,iEM=0,iED=0;
        if(GetDtp(m_pDtpDate,&iSY,&iSM,&iSD,NULL,NULL) && GetDtp(m_pDtpEnd,&iEY,&iEM,&iED,NULL,NULL)){
            ULONGLONG ullS=QtSchedPack(iSY,iSM,iSD,0,0),ullE=QtSchedPack(iEY,iEM,iED,0,0);
            if(ullS>0 && ullE>0 && ullE<=ullS) sMsg=QtLS(QT_TXT_SCH_ERR_END_BEFORE);   // A5：结束日期当日不再发生→须晚于起始
        }
    }
    if(!sMsg.IsEmpty()){
        AfxMessageBox(sMsg,MB_OK|MB_ICONWARNING);
        return FALSE;
    }
    return TRUE;
}

void CQtScheduleDlg::OnOK(){
    if(!Validate()) return;
    Collect();
    CDialog::OnOK();
}

// ==================== v1.0.175：摘要区实时组句（需求6）与窗位/窗寸持久化（需求1） ====================

// 勾选位掩码→「周X、周Y」（位序=QT_TXT_WDAY_SUN 起，周日起）
CString CQtScheduleDlg::SumWeekdayList(DWORD a_dwMask) const {
    CString s,sSep=QtLS(QT_TXT_SCH_SUM_SEP);
    for(int i=0;i<7;i++){
        if(a_dwMask&(1UL<<i)){
            if(!s.IsEmpty()) s+=sSep;
            s+=QtLS((QT_TXT)(QT_TXT_WDAY_SUN+i));
        }
    }
    return s;
}

// 勾选数字复选→「N 日 / N 月」列表（几号 1-31 / 月份 1-12）
CString CQtScheduleDlg::SumNumberList(int a_idFirst,int a_iCount,BOOL a_bDay) const {
    CString s,sSep=QtLS(QT_TXT_SCH_SUM_SEP);
    for(int i=0;i<a_iCount;i++){
        if(IsDlgButtonChecked(a_idFirst+i)==BST_CHECKED){
            CString sOne;
            if(a_bDay) sOne.Format(QtLS(QT_TXT_SCH_SUM_DAY_FMT),i+1);
            else       sOne.Format(QtLS(QT_TXT_SCH_SUM_MON_FMT),i+1);
            if(!s.IsEmpty()) s+=sSep;
            s+=sOne;
        }
    }
    return s;
}

// 摘要文本：<重复描述>的<HH:MM:SS>，<结束段>，提醒[+闹铃]；「不重复」→完整日期时刻且无结束段。
// 直读控件态（未 Collect 也新鲜）：每天 22:00:00，重复次数 10 次，提醒+闹铃 ／ 每个周末的 10:00:00，直到 2026.12.13 日，提醒
void CQtScheduleDlg::UpdateSummary(){
    if(!m_pEdtSummary) return;
    int iRp=CheckedIndex(IDC_SD_RP_FIRST,8);
    if(iRp<0) iRp=QT_RP_NONE;
    int iY=0,iM=0,iD=0,iH=0,iMi=0;
    GetDtp(m_pDtpDate,&iY,&iM,&iD,NULL,NULL);
    GetDtp(m_pDtpTime,NULL,NULL,NULL,&iH,&iMi);
    CString sTime;
    sTime.Format(_T("%02d:%02d:00"),iH,iMi);
    CString sSep=QtLS(QT_TXT_SCH_SUM_SEP);
    CString sCma=QtLS(QT_TXT_SCH_SUM_COMMA);
    CString sDe =QtLS(QT_TXT_SCH_SUM_DE);
    CString sDay,sMon,sRep;
    sDay.Format(QtLS(QT_TXT_SCH_SUM_DAY_FMT),iD);
    sMon.Format(QtLS(QT_TXT_SCH_SUM_MON_FMT),iM);
    int iFreq=CheckedIndex(IDC_SD_FREQ_FIRST,4);
    if(iFreq<0) iFreq=QT_FR_DAY;
    switch(iRp){
        case QT_RP_DAILY:
            sRep=QtLS(QT_TXT_SCH_RP_DAILY);
            break;
        case QT_RP_WEEKDAYS:                                  // 周一~周五固定列举
            sRep=QtLS(QT_TXT_SCH_SUM_EACH)+SumWeekdayList(0x7E);
            break;
        case QT_RP_WEEKLY:{
            int iWd=QtSchedDayOfWeek(iY,iM,iD);
            sRep=QtLS(QT_TXT_SCH_RP_WEEKLY)+sDe+QtLS((QT_TXT)(QT_TXT_WDAY_SUN+iWd));
            break;
        }
        case QT_RP_WEEKEND:
            sRep=CString(QtLS(QT_TXT_SCH_SUM_EACH))+QtLS(QT_TXT_SCH_RP_WEEKEND);   // LPCTSTR+LPCTSTR 不可直加，先包 CString
            break;
        case QT_RP_MONTHLY:
            sRep=QtLS(QT_TXT_SCH_RP_MONTHLY)+sDe+sDay;
            break;
        case QT_RP_YEARLY:
            sRep=QtLS(QT_TXT_SCH_RP_YEARLY)+sDe+sMon+sDay;
            break;
        case QT_RP_CUSTOM:
            switch(iFreq){
                case QT_FR_DAY:  sRep.Format(QtLS(QT_TXT_SCH_SUM_EVERN_FMT),EditInt(IDC_SD_EVERYN,1,999)); break;
                case QT_FR_WEEK: sRep=QtLS(QT_TXT_SCH_SUM_EACH)+SumWeekdayList(MaskFromChecks(IDC_SD_WD_FIRST,7)); break;
                case QT_FR_MONTH:sRep=QtLS(QT_TXT_SCH_RP_MONTHLY)+sDe+SumNumberList(IDC_SD_MD_FIRST,31,TRUE); break;
                case QT_FR_YEAR: sRep=QtLS(QT_TXT_SCH_RP_YEARLY)+sDe+SumNumberList(IDC_SD_MO_FIRST,12,FALSE); break;
                default: break;
            }
            break;
        default:
            break;
    }
    if(sRep.IsEmpty()) sRep=QtLS(QT_TXT_SCH_RP_CUSTOM);      // 多选空时的过渡文案（保存被 Validate 拦）
    CString s;
    if(iRp==QT_RP_NONE){
        s.Format(QtLS(QT_TXT_SCH_SUM_NONE_FMT),iY,iM,iD,(LPCTSTR)sTime);
    }else{
        s=sRep+sDe+sTime;
        int iEnd=CheckedIndex(IDC_SD_END_FIRST,3);
        if(iEnd<0) iEnd=QT_END_NEVER;
        CString sEnd;
        if(iEnd==QT_END_COUNT){
            sEnd.Format(QtLS(QT_TXT_SCH_SUM_END_CNT_FMT),EditInt(IDC_SD_ENDCOUNT,1,9999));
        }else if(iEnd==QT_END_DATE){
            int iEY=0,iEM=0,iED=0;
            if(!GetDtp(m_pDtpEnd,&iEY,&iEM,&iED,NULL,NULL)){ iEY=iY; iEM=iM; iED=iD; }
            sEnd.Format(QtLS(QT_TXT_SCH_SUM_END_DATE_FMT),iEY,iEM,iED);
        }else{
            sEnd=QtLS(QT_TXT_SCH_SUM_END_NEVER);
        }
        s+=sCma+sEnd;
    }
    s+=sCma+QtLS(QT_TXT_SCH_ADV_REMIND);
    if(m_pChkAlarm && m_pChkAlarm->GetCheck()==BST_CHECKED) s+=QtLS(QT_TXT_SCH_SUM_ALARM);
    m_pEdtSummary->SetWindowText(s);
    // v1.0.177 需求3：摘要基础 4 行（72px），超出按实际行数增高（软上限 10 行，再高靠滚动）；
    // 改登记项 iH 后 Relayout，块高/窗口高度自动跟随（Relayout 不回调 UpdateSummary，无环）
    {
        CDC dc;
        dc.CreateCompatibleDC(NULL);
        CFont* pOld=dc.SelectObject(&m_ft);
        int iLineH=dc.GetTextExtent(_T("文")).cy;
        if(iLineH<8) iLineH=16;
        CRect rcCalc(0,0,S(m_iW-QT_SD_CX-QT_SD_PAD)-8,0);
        dc.DrawText(s,&rcCalc,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
        dc.SelectObject(pOld);
        int iNeed=((rcCalc.Height()+iLineH-1)/iLineH)*iLineH+8;
        int iMax=iLineH*10+8;
        if(iNeed>iMax) iNeed=iMax;
        if(iNeed<72) iNeed=72;
        for(int i=0;i<(int)m_aCtl.GetSize();i++){
            if(m_aCtl[i].pWnd==(CWnd*)m_pEdtSummary){
                if(m_aCtl[i].iH!=iNeed){
                    m_aCtl[i].iH=iNeed;
                    Relayout();
                }
                break;
            }
        }
    }
}

// QuickPos.ini [ScheduleDlg] 读取（尺寸/离屏异常弃用→缺省居中；StartMenuWnd::LoadRect 同式）
BOOL CQtScheduleDlg::LoadRect(CRect& a_rc){
    CIniFile iniFile;
    if(!iniFile.Load(GetAppExePath()+_T("QuickPos.ini"))) return FALSE;
    const int iNone=0x7FFFFFFF;
    int L=iniFile.GetInt(_T("ScheduleDlg"),_T("Left"),iNone);
    int T=iniFile.GetInt(_T("ScheduleDlg"),_T("Top"),iNone);
    int W=iniFile.GetInt(_T("ScheduleDlg"),_T("Width"),iNone);
    int H=iniFile.GetInt(_T("ScheduleDlg"),_T("Height"),iNone);
    if(L==iNone || T==iNone || W==iNone || H==iNone) return FALSE;
    if(W<200 || W>4000) return FALSE;
    if(H<150 || H>4000) return FALSE;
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

// QuickPos.ini [ScheduleDlg] 写回（CIniFile Load-改-Save 保节回写，StartMenuWnd 先例）
void CQtScheduleDlg::SaveRect(){
    CRect rc;
    GetWindowRect(&rc);
    CIniFile iniFile;
    if(!iniFile.Load(GetAppExePath()+_T("QuickPos.ini"))) return;   // 读不到不重写（保节红线）
    iniFile.SetVarInt(_T("ScheduleDlg"),_T("Left"),rc.left);
    iniFile.SetVarInt(_T("ScheduleDlg"),_T("Top"),rc.top);
    iniFile.SetVarInt(_T("ScheduleDlg"),_T("Width"),rc.Width());
    iniFile.SetVarInt(_T("ScheduleDlg"),_T("Height"),rc.Height());
    iniFile.Save();
}
