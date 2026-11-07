// DlgPathManage.cpp : 实现文件
//

#include "stdafx.h"
#include "QuickTool.h"
#include "DlgPathManage.h"
#include "afxdialogex.h"


// CDlgPathManage 构造函数

IMPLEMENT_DYNAMIC(CDlgPathManage, CDialogEx)

CDlgPathManage::CDlgPathManage(CStringArray* a_pPath, CWnd* pParent /*=NULL*/)
	: CDialogEx(IDD_DLG_PATH_MANAGE, pParent)
{
    m_pPath=a_pPath;

}

CDlgPathManage::~CDlgPathManage()
{
}

void CDlgPathManage::DoDataExchange(CDataExchange* pDX)
{
    CDialogEx::DoDataExchange(pDX);
    DDX_Control(pDX,IDC_LST_PATH,m_lstPath);
}


BEGIN_MESSAGE_MAP(CDlgPathManage, CDialogEx)
    ON_BN_CLICKED(IDOK, &CDlgPathManage::OnBnClickedOk)
    ON_BN_CLICKED(IDC_BTN_DEL, &CDlgPathManage::OnBnClickedBtnDel)
END_MESSAGE_MAP()


// CDlgPathManage 消息处理程序
void CDlgPathManage::OnBnClickedOk()
{
    if(!m_pPath){                                   // 双保险：入口判空兜底，按钮已禁用时正常不可达（FR-2.1 补正）2026.11.06
        CDialogEx::OnOK();
        return;
    }
    m_pPath->RemoveAll();
    for(int i=0;i<m_lstPath.GetCount();i++){
        CString sText;
        m_lstPath.GetText(i,sText);
        m_pPath->Add(sText);
    }

    CDialogEx::OnOK();
}


void CDlgPathManage::OnBnClickedBtnDel()
{
    if(m_lstPath.GetSelCount()>0){
        if(AfxMessageBox(QtLS(QT_TXT_MSG_DEL_PATHS),MB_ICONQUESTION|MB_YESNO)==IDYES){
            for(int i=m_lstPath.GetCount()-1;i>=0;i--){
                if(m_lstPath.GetSel(i)){
                    m_lstPath.DeleteString(i);
                }
            }
        }
    }
}

BOOL CDlgPathManage::OnInitDialog()
{
    CDialogEx::OnInitDialog();

    if(!m_pPath){                                   // 空指针守卫前移至装填前：空则禁用确定/删除按钮，杜绝 NULL 解引用崩溃（FR-2.1 补正）2026.11.06
        GetDlgItem(IDOK)->EnableWindow(FALSE);
        GetDlgItem(IDC_BTN_DEL)->EnableWindow(FALSE);
    }else{
        m_lstPath.ResetContent();
        for(int i=0;i<m_pPath->GetSize();i++){
            m_lstPath.AddString(m_pPath->GetAt(i));
        }
    }
    // 界面文本随全局语言（模板为中文）2026.10.22
    SetWindowText(QtLS(QT_TXT_DLG_PATH_MGR));
    GetDlgItem(IDOK)->SetWindowText(QtLS(QT_TXT_BTN_OK));
    GetDlgItem(IDCANCEL)->SetWindowText(QtLS(QT_TXT_BTN_CANCEL));
    GetDlgItem(IDC_BTN_DEL)->SetWindowText(QtLS(QT_TXT_BTN_DELETE));
    {                                              // 横向滚动范围按最长条目实测宽（原硬编码 255 过窄，WS_HSCROLL 滚不到底）2026.11.06
        CDC* pDC=m_lstPath.GetDC();
        if(pDC){
            CFont* pOldFont=pDC->SelectObject(m_lstPath.GetFont());
            int iMaxExt=0;
            for(int i=0;i<m_lstPath.GetCount();i++){
                CString sText;
                m_lstPath.GetText(i,sText);
                int iExt=pDC->GetTextExtent(sText).cx;
                if(iExt>iMaxExt) iMaxExt=iExt;
            }
            if(pOldFont) pDC->SelectObject(pOldFont);
            m_lstPath.ReleaseDC(pDC);
            ::SendMessage(m_lstPath.GetSafeHwnd(),LB_SETHORIZONTALEXTENT,(WPARAM)(iMaxExt+8),0);
        }
    }

    return TRUE;  // return TRUE unless you set the focus to a control
                  // 异常: OCX 属性页应返回 FALSE
}
