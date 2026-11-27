#pragma once

#include "resource.h"              // IDD_DLG_SETTINGS/IDC_CHK_AUTOSTART/IDC_LBL_SHRINKDELAY/IDC_EDIT_SHRINKDELAY

// ==================== 设置页（v1.0.98）2026.11.03 ====================
// CDlgSettings：功能菜单「设置」弹出（模态）。两项：
// ①「开机自动启动」：勾选=写 HKCU\Software\Microsoft\Windows\CurrentVersion\Run 值 QuickTool="<exe 全路径>"，
//   取消=RegDeleteValue。开机启动是系统标准机制（Run 键），非运行期配置存储——工程
//   「配置不写注册表」红线针对 app 运行配置（config.ini 诸键），本页不引入新配置键：
//   勾选态即注册表真值，每次打开现读，外部增删亦如实反映。
// ②「鼠标离开后自动折叠延时」（v1.0.155）2026.11.27：唤出保持期毫秒数，确定即钳制到
//   [200,10000] 后回写宿主成员并落盘 Config.ini [General] EdgeShrinkDelay，立即生效。

class CDlgSettings : public CDialogEx
{
public:
    CDlgSettings(int* a_piShrinkDelay=NULL, CWnd* a_pParent=NULL);
    enum { IDD = IDD_DLG_SETTINGS };
protected:
    virtual void DoDataExchange(CDataExchange* a_pDX);   // DDX_Check/DDX_Text 控件绑定
    virtual BOOL OnInitDialog();                          // 读 Run 键真值+折叠延时+双语取词
    virtual void OnOK();                                  // 确定执行：Run 值写删+延时钳制回写落盘
    BOOL m_bAutoStart;      // 复选框绑定值（=开机启动是否生效）
    int  m_iShrinkDelay;    // 编辑框绑定值（=鼠标离开后自动折叠延时 ms）2026.11.27
    int* m_piShrinkDelay;   // 宿主（主对话框 m_iEdgeShrinkDelay）回写指针；NULL=仅落盘不回写 2026.11.27
    DECLARE_MESSAGE_MAP()
};
