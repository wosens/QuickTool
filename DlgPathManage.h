#pragma once
#include "afxwin.h"


// CDlgPathManage 对话框

class CDlgPathManage : public CDialogEx
{
	DECLARE_DYNAMIC(CDlgPathManage)

public:
	CDlgPathManage(CStringArray* a_pPath,CWnd* pParent = NULL);   // 标准构造函数
	virtual ~CDlgPathManage();

    CStringArray*    m_pPath;   // 非拥有观察指针：宿主路径表，不拷贝不负责释放；空则禁用确定/删除按钮（FR-2.1）2026.11.06


// 对话框数据
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_DLG_PATH_MANAGE };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV 支持

	DECLARE_MESSAGE_MAP()
public:
    afx_msg void OnBnClickedOk();
    afx_msg void OnBnClickedBtnDel();
    virtual BOOL OnInitDialog();
    CListBox m_lstPath;
};
