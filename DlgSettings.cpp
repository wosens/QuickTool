// DlgSettings.cpp：设置页实现（v1.0.98）2026.11.03
// 头注释与开机启动决议见 DlgSettings.h；v1.0.155 增自动折叠延时项 2026.11.27。

#include "stdafx.h"
#include "DlgSettings.h"

#define QT_RUN_KEY _T("Software\\Microsoft\\Windows\\CurrentVersion\\Run")   // HKCU 当前用户自启
#define QT_RUN_VAL _T("QuickTool")                                          // 本程序 Run 值名

// Run 键值是否指向本进程 exe（存在但指向旧路径=未对准，按未勾选处理，确定时改写纠正）
static BOOL QtAutoStartOn(){
    BOOL bOn=FALSE;
    HKEY hKey=NULL;
    if(::RegOpenKeyEx(HKEY_CURRENT_USER,QT_RUN_KEY,0,KEY_QUERY_VALUE,&hKey)!=ERROR_SUCCESS) return FALSE;
    // RegGetValue+RRF_RT_REG_SZ 一步完成展开读回：REG_EXPAND_SZ 值自动展开后按 REG_SZ
    // 返回（旧实现 RegQueryValueEx 原样读不展开，带 %...% 的自启值与 exe 绝对路径永
    // 不相等→勾选态误判）；栈缓冲替代裸 new[]/delete[]，无泄漏路径（FR-2.8/2.9）2026.11.06
    TCHAR szVal[MAX_PATH*2];
    DWORD dwCb=sizeof(szVal);
    if(::RegGetValue(hKey,NULL,QT_RUN_VAL,RRF_RT_REG_SZ,NULL,szVal,&dwCb)==ERROR_SUCCESS
        && dwCb>=sizeof(TCHAR)){
        szVal[dwCb/sizeof(TCHAR)-1]=_T('\0');       // RegGetValue 带回结尾 NUL，越界防御再钉一道
        CString sVal=szVal;
        sVal.Trim(_T(" \""));                          // 去引号/空白（自启值标准带引号防空格路径）
        TCHAR szExe[MAX_PATH];
        DWORD dwLen=::GetModuleFileName(NULL,szExe,MAX_PATH);
        if(dwLen>0 && dwLen<MAX_PATH) bOn=(sVal.CompareNoCase(szExe)==0);
    }
    ::RegCloseKey(hKey);
    return bOn;
}

BEGIN_MESSAGE_MAP(CDlgSettings, CDialogEx)
END_MESSAGE_MAP()

CDlgSettings::CDlgSettings(int* a_piShrinkDelay, CWnd* a_pParent): CDialogEx(IDD,a_pParent){
    m_bAutoStart=FALSE;
    m_piShrinkDelay=a_piShrinkDelay;
    m_iShrinkDelay=QT_EDGE_SHRINK_DEF_MS;
}

void CDlgSettings::DoDataExchange(CDataExchange* a_pDX){
    CDialogEx::DoDataExchange(a_pDX);
    DDX_Check(a_pDX,IDC_CHK_AUTOSTART,m_bAutoStart);
    DDX_Text(a_pDX,IDC_EDIT_SHRINKDELAY,m_iShrinkDelay);   // 折叠延时编辑框（int 绑定）2026.11.27
}

BOOL CDlgSettings::OnInitDialog(){
    m_bAutoStart=QtAutoStartOn();                 // 基类 OnInitDialog 先做 DDX 装载控件
    if(m_piShrinkDelay) m_iShrinkDelay=*m_piShrinkDelay;   // 宿主现值回显（无宿主用缺省）2026.11.27
    CDialogEx::OnInitDialog();
    SetWindowText(QtLS(QT_TXT_DLG_SETTINGS));     // 资源模板保持中文，界面词运行时按语言取
    SetDlgItemText(IDC_CHK_AUTOSTART,QtLS(QT_TXT_SET_AUTOSTART));
    SetDlgItemText(IDC_LBL_SHRINKDELAY,QtLS(QT_TXT_SET_SHRINKDELAY));  // 延时标签双语 2026.11.27
    SetDlgItemText(IDOK,QtLS(QT_TXT_BTN_OK));
    SetDlgItemText(IDCANCEL,QtLS(QT_TXT_BTN_CANCEL));
    return TRUE;
}

// 确定=执行（用户要求「点击确认执行」）：勾→写 Run 值（引号包裹防带空格路径被拆参数）；
// 不勾→删 Run 值（本就不在=同视为成功）；任一步失败弹错留窗可重试。
// 折叠延时（v1.0.155）：钳制到 [QT_EDGE_SHRINK_MIN_MS,QT_EDGE_SHRINK_MAX_MS] 后回写宿主
// （立即生效）并落盘 Config.ini [General] EdgeShrinkDelay；取消不改动 2026.11.27
void CDlgSettings::OnOK(){
    if(!UpdateData(TRUE)) return;                 // 读复选框/编辑框进绑定成员
    if(m_iShrinkDelay<QT_EDGE_SHRINK_MIN_MS) m_iShrinkDelay=QT_EDGE_SHRINK_MIN_MS;
    if(m_iShrinkDelay>QT_EDGE_SHRINK_MAX_MS) m_iShrinkDelay=QT_EDGE_SHRINK_MAX_MS;
    if(m_piShrinkDelay) *m_piShrinkDelay=m_iShrinkDelay;   // 先回写宿主：后面 Run 值失败留窗重试也不丢延时设置
    CIniFile iniFile;
    if(iniFile.Load(GetAppExePath()+_T("Config.ini"))){
        iniFile.SetVarInt(_T("General"),_T("EdgeShrinkDelay"),m_iShrinkDelay);
        iniFile.Save();
    }
    HKEY hKey=NULL;
    BOOL bOk=FALSE;
    if(::RegOpenKeyEx(HKEY_CURRENT_USER,QT_RUN_KEY,0,KEY_SET_VALUE,&hKey)==ERROR_SUCCESS){
        if(m_bAutoStart){
            TCHAR szExe[MAX_PATH];
            DWORD dwLen=::GetModuleFileName(NULL,szExe,MAX_PATH);
            if(dwLen>0 && dwLen<MAX_PATH){
                CString sVal;
                sVal.Format(_T("\"%s\""),szExe);
                bOk=(::RegSetValueEx(hKey,QT_RUN_VAL,0,REG_SZ,
                    (const BYTE*)(LPCTSTR)sVal,(sVal.GetLength()+1)*sizeof(TCHAR))==ERROR_SUCCESS);
            }
        }else{
            // 删 Run 值：仅成功/值本就不在视为达成，其余失败弹错可重试（旧实现忽略
            // 返回值直接置成功，权限/占用类失败被静默吞掉）（FR-2.7）2026.11.06
            LSTATUS lRet=::RegDeleteValue(hKey,QT_RUN_VAL);
            bOk=(lRet==ERROR_SUCCESS || lRet==ERROR_FILE_NOT_FOUND);
        }
        ::RegCloseKey(hKey);
    }
    if(!bOk){
        ::MessageBox(GetSafeHwnd(),QtLS(QT_TXT_SET_AUTOSTART_FAIL),QtLS(QT_TXT_MSG_ERR_TITLE),MB_OK|MB_ICONERROR);
        return;                                   // 失败不关窗，可重试/取消
    }
    CDialogEx::OnOK();
}
