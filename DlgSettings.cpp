// DlgSettings.cpp：设置页实现（v1.0.98）2026.11.03
// 头注释与开机启动决议见 DlgSettings.h。

#include "stdafx.h"
#include "DlgSettings.h"

#define QT_RUN_KEY _T("Software\\Microsoft\\Windows\\CurrentVersion\\Run")   // HKCU 当前用户自启
#define QT_RUN_VAL _T("QuickTool")                                          // 本程序 Run 值名

// Run 键值是否指向本进程 exe（存在但指向旧路径=未对准，按未勾选处理，确定时改写纠正）
static BOOL QtAutoStartOn(){
    BOOL bOn=FALSE;
    HKEY hKey=NULL;
    if(::RegOpenKeyEx(HKEY_CURRENT_USER,QT_RUN_KEY,0,KEY_QUERY_VALUE,&hKey)!=ERROR_SUCCESS) return FALSE;
    DWORD dwType=0,dwCb=0;
    if(::RegQueryValueEx(hKey,QT_RUN_VAL,NULL,&dwType,NULL,&dwCb)==ERROR_SUCCESS
        && (dwType==REG_SZ || dwType==REG_EXPAND_SZ) && dwCb>=sizeof(TCHAR)){
        TCHAR* szVal=new TCHAR[dwCb/sizeof(TCHAR)+1];     // 值长未知：按返回 cb 足量分派
        DWORD dwRead=dwCb;
        if(::RegQueryValueEx(hKey,QT_RUN_VAL,NULL,NULL,(LPBYTE)szVal,&dwRead)==ERROR_SUCCESS){
            szVal[dwRead/sizeof(TCHAR)]=_T('\0');         // 二次查询防无 NUL 结尾
            CString sVal=szVal;
            sVal.Trim(_T(" \""));                          // 去引号/空白（自启值标准带引号防空格路径）
            TCHAR szExe[MAX_PATH];
            DWORD dwLen=::GetModuleFileName(NULL,szExe,MAX_PATH);
            if(dwLen>0 && dwLen<MAX_PATH) bOn=(sVal.CompareNoCase(szExe)==0);
        }
        delete[] szVal;
    }
    ::RegCloseKey(hKey);
    return bOn;
}

BEGIN_MESSAGE_MAP(CDlgSettings, CDialogEx)
END_MESSAGE_MAP()

CDlgSettings::CDlgSettings(CWnd* a_pParent): CDialogEx(IDD,a_pParent){
    m_bAutoStart=FALSE;
}

void CDlgSettings::DoDataExchange(CDataExchange* a_pDX){
    CDialogEx::DoDataExchange(a_pDX);
    DDX_Check(a_pDX,IDC_CHK_AUTOSTART,m_bAutoStart);
}

BOOL CDlgSettings::OnInitDialog(){
    m_bAutoStart=QtAutoStartOn();                 // 基类 OnInitDialog 先做 DDX 装载控件
    CDialogEx::OnInitDialog();
    SetWindowText(QtLS(QT_TXT_DLG_SETTINGS));     // 资源模板保持中文，界面词运行时按语言取
    SetDlgItemText(IDC_CHK_AUTOSTART,QtLS(QT_TXT_SET_AUTOSTART));
    SetDlgItemText(IDOK,QtLS(QT_TXT_BTN_OK));
    SetDlgItemText(IDCANCEL,QtLS(QT_TXT_BTN_CANCEL));
    return TRUE;
}

// 确定=执行（用户要求「点击确认执行」）：勾→写 Run 值（引号包裹防带空格路径被拆参数）；
// 不勾→删 Run 值（本就不在=同视为成功）；任一步失败弹错留窗可重试
void CDlgSettings::OnOK(){
    if(!UpdateData(TRUE)) return;                 // 读复选框进 m_bAutoStart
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
            ::RegDeleteValue(hKey,QT_RUN_VAL);    // ERROR_FILE_NOT_FOUND 亦视为已达成
            bOk=TRUE;
        }
        ::RegCloseKey(hKey);
    }
    if(!bOk){
        ::MessageBox(GetSafeHwnd(),QtLS(QT_TXT_SET_AUTOSTART_FAIL),QtLS(QT_TXT_MSG_ERR_TITLE),MB_OK|MB_ICONERROR);
        return;                                   // 失败不关窗，可重试/取消
    }
    CDialogEx::OnOK();
}
