#pragma once

// ==================== 日程管理窗（v1.0.178 任务8335b546，用户需求2/4/5/6）====================
// 工具栏两排：①类型下拉（日程/生日/纪念日/倒数日/全部，缺省全部）+开始/结束日期（缺省当天，
// DTN_DATETIMECHANGE 自动刷新）；②前一天/今天/后一天/本周/上月/本月/下月/全部（改范围+刷新）。
// 下方 CListCtrl 报表 6 列：类型/开始日期/结束日期/触发条件/结束条件/重复次数；
// 表头点击排序（LVN_COLUMNCLICK，再点翻转）；行右键：添加/编辑（弹 CQtScheduleDlg）/删除
// （三选一模态小窗：仅删除本次活动=加例外日、删除此活动和将来的=结束日期提前、删除所有=整条删）。
// 内存对话框模板+运行期动态建控件（不占 .rc）；全窗 11pt；WS_THICKFRAME 可拉伸；
// 位置/大小持久化 QuickPos.ini [SchedMgrDlg]；模态期自身+owner 降 NOTOPMOST（v1.0.176 同款）。

#include "ScheduleMgr.h"
#include "ScheduleDlg.h"
#include <afxcmn.h>

// 列表行（lParam 指向元素，排序只动显示顺序；文件级供排序比较回调用）
struct QT_SM_ROW {
    int         iItem;                                // g_theSched 条目下标
    QT_SCHEDULE s;                                    // 条目快照（排序比较用）
    int         iFirstY,iFirstM,iFirstD;              // 范围内首发生日（开始日期列）
};

class CQtSchedMgrDlg : public CDialog
{
public:
    static HWND s_hMgrOpen;                           // v1.0.180 需求1：管理窗单窗口——存活期句柄（OnInitDialog 置位/OnDestroy 置 NULL）
    explicit CQtSchedMgrDlg(CWnd* a_pParent,int a_iY=0,int a_iM=0,int a_iD=0);   // v1.0.180：缺省起止日期（0=当天；月历「查看日程」传所点日格）
    virtual ~CQtSchedMgrDlg();
protected:
    virtual BOOL OnInitDialog();
    virtual void OnOK();
    afx_msg void OnSize(UINT nType,int cx,int cy);
    afx_msg void OnDestroy();
    afx_msg HBRUSH OnCtlColor(CDC* pDC,CWnd* pWnd,UINT nCtlColor);
    afx_msg void OnRangeBtn(UINT a_nID);              // 八范围按钮
    afx_msg void OnTypeChange();                      // 类型下拉→刷新
    afx_msg void OnDtpChange(NMHDR* a_pNm,LRESULT* a_pRes);   // 起止日期变更→刷新
    afx_msg void OnColumnClick(NMHDR* a_pNm,LRESULT* a_pRes); // 表头排序
    afx_msg void OnContextMenu(CWnd* pWnd,CPoint pos);      // 列表行右键菜单（坐标来自消息参数，可驱动）
    afx_msg void OnDblclkList(NMHDR* a_pNm,LRESULT* a_pRes);   // v1.0.180 需求3：双击行=右键「编辑」同款回填路径
    DECLARE_MESSAGE_MAP()
private:
    void    BuildTemplate();
    void    CreateControls();
    void    RefreshList();                            // QueryItems→填行
    void    ApplyRangeToDtp();                        // m_iFrom/To→两 DTP
    void    LayoutControls(int cx,int cy);            // 工具栏定序+列表铺满剩余区
    BOOL    LoadRect(CRect& a_rc);
    void    SaveRect();
    void    PickColors();
    inline int S(int a_iPx) const { return ::MulDiv(a_iPx,m_iDpi,96); }
    CByteArray              m_byTmpl;
    CList<QT_SM_ROW,QT_SM_ROW&> m_aRows;              // 当前行集（lParam 指向元素）
    CComboBox*              m_pCboType;
    CDateTimeCtrl*          m_pDtpFrom;
    CDateTimeCtrl*          m_pDtpTo;
    CListCtrl*              m_pList;
    CButton*                m_apBtns[8];
    CFont                   m_ft;                     // 11pt
    CBrush                  m_brBk;
    CBrush                  m_brEdit;
    COLORREF                m_crBk,m_crText,m_crEditBk;
    int                     m_iDpi;
    int                     m_iFromY,m_iFromM,m_iFromD;   // 当前范围起
    int                     m_iToY,m_iToM,m_iToD;         // 当前范围止
    int                     m_iSortCol;                    // 排序列（-1=未排=按首发生）
    BOOL                    m_bSortAsc;                    // 升/降序
};

// 删除方式三选一模态小窗（内存模板+三单选+确定/取消；返回 0=取消 1=仅本次 2=此和将来 3=所有）
class CQtSchedDelDlg : public CDialog
{
public:
    explicit CQtSchedDelDlg(CWnd* a_pParent,const CString& a_sWhat);
    int Mode() const { return m_iMode; }              // 1/2/3
protected:
    virtual BOOL OnInitDialog();
    virtual void OnOK();
    afx_msg HBRUSH OnCtlColor(CDC* pDC,CWnd* pWnd,UINT nCtlColor);
    DECLARE_MESSAGE_MAP()
private:
    void BuildTemplate();
    void PickColors();
    CString     m_sWhat;                              // 行摘要（窗口顶部提示）
    int         m_iMode;
    CByteArray  m_byTmpl;
    CFont       m_ft;
    CBrush      m_brBk;
    COLORREF    m_crBk,m_crText;
};
