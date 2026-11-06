#pragma once

#include "resource.h"              // IDD_DLG_SETTINGS/IDC_CHK_AUTOSTART

// ==================== 设置页（v1.0.98）2026.11.03 ====================
// CDlgSettings：功能菜单「设置」弹出（模态）。当前仅「开机自动启动」一项：
// 勾选=写 HKCU\Software\Microsoft\Windows\CurrentVersion\Run 值 QuickTool="<exe 全路径>"，
// 取消=RegDeleteValue。开机启动是系统标准机制（Run 键），非运行期配置存储——工程
// 「配置不写注册表」红线针对 app 运行配置（config.ini 诸键），本页不引入新配置键：
// 勾选态即注册表真值，每次打开现读，外部增删亦如实反映。

class CDlgSettings : public CDialogEx
{
public:
    CDlgSettings(CWnd* a_pParent=NULL);
    enum { IDD = IDD_DLG_SETTINGS };
protected:
    virtual void DoDataExchange(CDataExchange* a_pDX);   // DDX_Check 复选框绑定
    virtual BOOL OnInitDialog();                          // 读 Run 键真值+双语取词
    virtual void OnOK();                                  // 确定执行：勾=写/不勾=删 Run 值
    BOOL m_bAutoStart;      // 复选框绑定值（=开机启动是否生效）
    DECLARE_MESSAGE_MAP()
};
