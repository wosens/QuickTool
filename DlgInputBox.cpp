// DlgInputBox.cpp : implementation file
//

#include "stdafx.h"
#include "resource.h"
#include "DlgInputBox.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

/////////////////////////////////////////////////////////////////////////////
// CInputBox dialog


CInputBox::CInputBox(CString ATitle,CString ACaption,CString* AInputData,CWnd* pParent /*=NULL*/)
	: CDialog(CInputBox::IDD, pParent)
{
	//{{AFX_DATA_INIT(CInputBox)
	m_sInputData = _T("");
	//}}AFX_DATA_INIT

    m_sTitle    =ATitle;
    m_sCaption  =ACaption;
    m_pInputData=AInputData;

    ASSERT(m_pInputData!=NULL);              // 调用方须传有效缓冲；空则跳过读写不崩（FR-2.4）2026.11.06
    if(m_pInputData) m_sInputData=*m_pInputData;

    m_bOK   =FALSE;
}


void CInputBox::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
	//{{AFX_DATA_MAP(CInputBox)
	DDX_Text(pDX, IDC_EDT_INPUT_DATA_INP, m_sInputData);
	//}}AFX_DATA_MAP
}


BEGIN_MESSAGE_MAP(CInputBox, CDialog)
	//{{AFX_MSG_MAP(CInputBox)
	//}}AFX_MSG_MAP
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// CInputBox message handlers

BOOL CInputBox::OnInitDialog() 
{
	CDialog::OnInitDialog();

    SetWindowText(m_sCaption);
    GetDlgItem(IDC_LBL_TITLE_INP)->SetWindowText(m_sTitle);
    // 按钮文本随界面语言（模板为中文，英文界面同步替换）2026.10.22
    GetDlgItem(IDOK)->SetWindowText(QtLS(QT_TXT_BTN_OK));
    GetDlgItem(IDCANCEL)->SetWindowText(QtLS(QT_TXT_BTN_CANCEL));
	
	
	return TRUE;  // return TRUE unless you set the focus to a control
	              // EXCEPTION: OCX Property Pages should return FALSE
}

void CInputBox::OnOK() 
{
	m_bOK=TRUE;

    if(!UpdateData(TRUE)) return;               // DDX 校验失败：不写回不关窗（FR-2.5）2026.11.06
    if(m_pInputData) *m_pInputData=m_sInputData;
	
	CDialog::OnOK();
}

void CInputBox::OnCancel() 
{
	// TODO: Add extra cleanup here
	
	CDialog::OnCancel();
}
