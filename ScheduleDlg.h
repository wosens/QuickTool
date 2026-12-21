#pragma once

// ==================== 日程编辑窗（创建/修改共用，v1.0.174 任务8335b546）====================
// 七区块自上而下固定：① 类型 ② 提醒时间 ③ 重复 ④ 结束重复 ⑤ 提醒设置 ⑥ 闹钟提醒 ⑦ 备注（FR-11）。
// 内存对话框模板（仅确定/取消两钮）+ 运行期动态创建全部控件，不占 .rc/.rc2（固定编码文件零改动）；
// 单选组以 WS_GROUP 分组（BS_AUTORADIOBUTTON 组内自动互斥，结束区三单选连续创建防被二级控件拆组）；「自定义」二级控件按需显示、
// 不可见块不占高（Relayout 按控件实际底边计块高）；字体 11pt（CreatePointFont(110)）；配色随亮/暗主题（OnCtlColor）；
// 布局按 LOGPIXELSY 等比缩放。无标题/名称输入框（A12）。保存校验：多选组为空/结束日期≤起始 → 拒绝。
// v1.0.175：窗位/窗寸持久化 QuickPos.ini [ScheduleDlg]；选「不重复」隐藏结束重复区；提醒设置去「提醒」项（UI 序映射，
// QT_ADV_REMIND 仅作旧数据兼容）；备注下方摘要区实时组句（UpdateSummary）。

#include "ScheduleMgr.h"
#include <afxcmn.h>      // CDateTimeCtrl

class CQtScheduleDlg : public CDialog
{
public:
    // a_sInit：新建态=缺省（调用方已填所点日格日期+当前时刻，A2）；修改态=原条目全字段（FR-6 原样回填）
    CQtScheduleDlg(const QT_SCHEDULE& a_sInit, BOOL a_bEdit, CWnd* a_pParent);
    virtual ~CQtScheduleDlg();                              // 回收 new 出的控件对象
    const QT_SCHEDULE& Result() const { return m_sData; }   // DoModal 返回 IDOK 后取结果
protected:
    virtual BOOL OnInitDialog();
    virtual void OnOK();
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
    afx_msg void OnRadioGroup(UINT a_nID);                   // 任一单选点击→二级控件可见性/布局刷新
    afx_msg void OnDtpChange(NMHDR* a_pNm,LRESULT* a_pRes);   // 日期/时间/结束日期变更→摘要刷新 v1.0.175
    afx_msg void OnEditChange();                              // 数值输入变更→摘要刷新 v1.0.175
    afx_msg void OnAlarmClick();                              // 闹钟勾选→摘要刷新 v1.0.175
    afx_msg void OnCheckChange(UINT a_nID);                  // 类型/周几/几号/月份→摘要刷新 v1.0.176
    afx_msg void OnDestroy();                                 // 关闭存窗位/窗寸 v1.0.175；还原 owner 置顶 v1.0.176
    DECLARE_MESSAGE_MAP()
private:
    enum { QT_SD_BLK_TYPE=0, QT_SD_BLK_TIME, QT_SD_BLK_REPEAT, QT_SD_BLK_FREQ, QT_SD_BLK_SUB,
           QT_SD_BLK_END, QT_SD_BLK_ADV, QT_SD_BLK_ALARM, QT_SD_BLK_NOTE, QT_SD_BLK_SUM, QT_SD_BLK_BTN, QT_SD_BLK_COUNT };
    enum { QT_SD_N_CUSTOM=0x01, QT_SD_N_FR_DAY=0x02, QT_SD_N_FR_WEEK=0x04, QT_SD_N_FR_MONTH=0x08,
           QT_SD_N_FR_YEAR=0x10, QT_SD_N_END_DATE=0x20, QT_SD_N_END_COUNT=0x40, QT_SD_N_ADV_CUSTOM=0x80,
           QT_SD_N_RP_NOTNONE=0x100 };   // 「不重复」时隐藏结束重复区（v1.0.175 需求3）
    struct QT_SD_CTRL {                                    // 动态控件登记（块/行/像素位/可见条件）
        CWnd* pWnd;
        int   iBlock;
        int   iRow;
        int   iX, iW, iH;
        DWORD dwNeed;                                      // 为 0=常显；否则 CurrentNeed 须包含全部位
    };
    CButton*         AddRadio(int a_id, LPCTSTR a_szText, int a_iBlock, int a_iRow, int a_iX, int a_iW, DWORD a_dwNeed, BOOL a_bGroup, BOOL a_bCheck);
    CButton*         AddCheck(int a_id, LPCTSTR a_szText, int a_iBlock, int a_iRow, int a_iX, int a_iW, DWORD a_dwNeed, BOOL a_bCheck);
    CStatic*         AddLabel(LPCTSTR a_szText, int a_iBlock, int a_iRow, int a_iX, int a_iW, DWORD a_dwNeed);
    CEdit*           AddEdit(int a_id, int a_iBlock, int a_iRow, int a_iX, int a_iW, int a_iH, DWORD a_dwStyle, int a_iLimit, DWORD a_dwNeed);
    CDateTimeCtrl*   AddDatePicker(int a_id, int a_iBlock, int a_iRow, int a_iX, DWORD a_dwStyle, DWORD a_dwNeed);
    void    Register(CWnd* a_pWnd, int a_iBlock, int a_iRow, int a_iX, int a_iW, int a_iH, DWORD a_dwNeed);
    int     S(int a_iPx) const { return ::MulDiv(a_iPx,m_iDpi,96); }   // 96dpi 像素→当前 dpi
    void    BuildTemplate();              // 内存对话框模板（DS_SETFONT 11pt，确定/取消两钮）
    void    CreateControls();             // 动态创建七区块控件
    DWORD   CurrentNeed() const;          // 依单选状态计算二级控件可见位
    void    Relayout();                   // 按块/行重排（不可见块不占高、块高按控件实际底边）并改窗高
    void    ApplyData();                  // m_sData→控件
    void    Collect();                    // 控件→m_sData（含钳制）
    BOOL    Validate();                   // 保存校验（失败弹框，不关闭）
    void    UpdateSummary();              // 摘要区实时组句（v1.0.175 需求6）
    CString SumWeekdayList(DWORD a_dwMask) const;      // 勾选位掩码→「周X、周Y」
    CString SumNumberList(int a_idFirst,int a_iCount,BOOL a_bDay) const;   // 勾选数字→「N 日 / N 月」列表
    BOOL    LoadRect(CRect& a_rc);        // QuickPos.ini [ScheduleDlg] 读取（离屏/越界弃用）v1.0.175
    void    SaveRect();                   // QuickPos.ini [ScheduleDlg] 写回（保节回写）v1.0.175
    int     CheckedIndex(int a_idFirst, int a_iCount) const;
    void    CheckRadio(int a_idFirst, int a_iCount, int a_iSel);
    DWORD   MaskFromChecks(int a_idFirst, int a_iCount) const;
    void    ChecksFromMask(int a_idFirst, int a_iCount, DWORD a_dwMask);
    int     EditInt(int a_id, int a_iMin, int a_iMax) const;
    void    SetEditInt(int a_id, int a_iVal);
    void    SetDtp(CDateTimeCtrl* a_pDtp, int a_iY, int a_iM, int a_iD, int a_iH, int a_iMi);
    BOOL    GetDtp(CDateTimeCtrl* a_pDtp, int* a_piY, int* a_piM, int* a_piD, int* a_piH, int* a_piMi);
    void    PickColors();
    QT_SCHEDULE             m_sData;                      // 回填源/结果
    BOOL                    m_bEdit;                      // 修改态（标题「修改日程」）
    CByteArray              m_byTmpl;                     // 内存模板（m_lpDialogTemplate 指向其缓冲）
    CArray<QT_SD_CTRL,QT_SD_CTRL&> m_aCtl;                // 全部动态控件（含模板两钮）
    CArray<CWnd*,CWnd*>     m_aOwn;                       // new 出的控件对象（析构 delete）
    CButton                 m_btnOK;                      // 模板钮（SubclassDlgItem 永久附着）
    CButton                 m_btnCancel;
    CDateTimeCtrl*          m_pDtpDate;
    CDateTimeCtrl*          m_pDtpTime;
    CDateTimeCtrl*          m_pDtpEnd;
    CButton*                m_pChkAlarm;
    CEdit*                  m_pEdtNote;
    CEdit*                  m_pEdtSummary;                // 摘要只读多行（v1.0.175）
    int                     m_iW;                         // 客户区宽（持久化恢复，缺省 QT_SD_W）v1.0.175
    BOOL                    m_bOwnerWasTopmost;           // owner 原置顶态（模态期降层、关闭还原）v1.0.176
    BOOL                    m_bEndTouched;                // 用户手改过结束日期→停止自动同步提醒日期 v1.0.177
    BOOL                    m_bEndSyncing;                // 程序同步中（防 DTN 重入误置 touched）v1.0.177
    CFont                   m_ft;                         // 11pt
    CBrush                  m_brBk;                       // 对话框/静态/单选/复选底刷
    CBrush                  m_brEdit;                     // 编辑框底刷（暗）
    COLORREF                m_crBk, m_crText, m_crEditBk;
    int                     m_iDpi;                       // LOGPIXELSY（布局缩放）
};
