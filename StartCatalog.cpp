// StartCatalog.cpp：开始菜单数据层实现（v1.0.93）2026.11.02
// 头注释与全部决议口径见 StartCatalog.h。本文件 UI 零依赖（仅 Shell/GDI/ini）。

#include "stdafx.h"
#include "StartCatalog.h"
#include <commoncontrols.h>   // IImageList/IID_IImageList（SHIL_EXTRALARGE 档取图标）

// ==================== 常量 ====================
#define QT_SM_RECENT_MAX        30      // 最近程序容量上限（C-1 决议）
#define QT_SM_POOL_MAX         1200     // 搜索池条目封顶（v1.0.147 800→1200：池并入软件内快捷方式后本机 677+开始菜单已触 800 顶）
#define QT_SM_INDEX_TTL_MS   60000      // 池缓存 TTL
#define QT_SM_INDEX_BUDGET_MS  500      // 单次重建时间预算（.lnk/CPL 阶段共享）
#define QT_SM_APPS_BUDGET_MS  1000      // AppsFolder 阶段独立预算（.lnk 阶段常吃光共享预算致 0 应用入池）
#define QT_SM_OWN_BUDGET_MS   500       // 软件内快捷方式阶段独立预算（同上先例；自建快捷方式是搜索第一梯队不可饿死）v1.0.147
#define QT_SM_ICON_CACHE_MAX   200      // 图标缓存上限
#define QT_SM_FLUSH_DEBOUNCE_MS 10000   // 主帧落盘防抖
#define QT_SM_LINK_DEPTH          3     // 开始菜单目录递归深度上限
#define QT_SM_DESC_MAX          120     // 说明文案截断长度（Tooltip 素材）

// 常用区固定项（0..3 顺序=控制面板/设置/注销/关机；key 即规范化小写 sPath）
static LPCTSTR const g_aQtSmPin[4]={
    _T("control.exe"),_T("ms-settings:"),_T("qt:logoff"),_T("qt:shutdown")
};

// 全局单实例（stdafx.h extern 声明）
CQtAppCatalog g_theCatalog;

// QTL 取证日志（旗标缺失 QtEdgeBarLog 内部零开销；实现见 QuickToolDlg.cpp，遮挡取证共用）
void QtEdgeBarLog(LPCTSTR a_szFmt,...);

// ==================== 文件内小工具 ====================

// FILETIME→64 位整数（时间比较用）
static ULONGLONG QtFtToUll(const FILETIME& a_ft){
    ULARGE_INTEGER ul;
    ul.HighPart=a_ft.dwHighDateTime;
    ul.LowPart=a_ft.dwLowDateTime;
    return ul.QuadPart;
}

// 路径→显示名（去目录去扩展名；仅文件名部分）
static CString QtNameFromPath(LPCTSTR a_lpszPath){
    CString sName=a_lpszPath;
    int iSlash=sName.ReverseFind(_T('\\'));
    if(iSlash>=0) sName=sName.Mid(iSlash+1);
    int iDot=sName.ReverseFind(_T('.'));
    if(iDot>0) sName=sName.Left(iDot);
    return sName;
}

// 绝对盘符路径判定（x:\…；避免引入 shlwapi 路径 API 依赖面）
static BOOL QtIsAbsPath(LPCTSTR a_lpszPath){
    CString sPath=a_lpszPath;
    return (sPath.GetLength()>=3 && sPath.GetAt(1)==_T(':') && sPath.GetAt(2)==_T('\\'))?TRUE:FALSE;
}

// .lnk 解析（IShellLink+IPersistFile；目标/参数/工作目录/描述一次取全，接口逐级 Release）
static BOOL QtResolveShortcut(LPCTSTR a_lpszLnk,CString& a_rsTarget,CString& a_rsArgs,CString& a_rsWorkDir,CString& a_rsDesc){
    a_rsTarget.Empty(); a_rsArgs.Empty(); a_rsWorkDir.Empty(); a_rsDesc.Empty();
    if(!a_lpszLnk || !*a_lpszLnk) return FALSE;
    IShellLink* pLink=NULL;
    if(FAILED(::CoCreateInstance(CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,IID_IShellLink,(void**)&pLink)) || !pLink) return FALSE;
    IPersistFile* pFile=NULL;
    if(FAILED(pLink->QueryInterface(IID_IPersistFile,(void**)&pFile)) || !pFile){
        pLink->Release();
        return FALSE;
    }
    BOOL bOk=FALSE;
    if(SUCCEEDED(pFile->Load(a_lpszLnk,STGM_READ))){
        TCHAR szBuf[MAX_PATH]={0};
        WIN32_FIND_DATA fd={0};
        if(SUCCEEDED(pLink->GetPath(szBuf,MAX_PATH,&fd,0))) a_rsTarget=szBuf;
        ZeroMemory(szBuf,sizeof(szBuf));
        if(SUCCEEDED(pLink->GetArguments(szBuf,MAX_PATH))) a_rsArgs=szBuf;
        ZeroMemory(szBuf,sizeof(szBuf));
        if(SUCCEEDED(pLink->GetWorkingDirectory(szBuf,MAX_PATH))) a_rsWorkDir=szBuf;
        ZeroMemory(szBuf,sizeof(szBuf));
        if(SUCCEEDED(pLink->GetDescription(szBuf,MAX_PATH))) a_rsDesc=szBuf;
        bOk=TRUE;
    }
    pFile->Release();
    pLink->Release();
    return bOk;
}

// STRRET→CString（三型全处理；WSTR 分支 CoTaskMemFree 收口）
static BOOL QtStrRetToStr(STRRET& a_sr,LPCITEMIDLIST a_pidl,CString& a_rsOut){
    a_rsOut.Empty();
    switch(a_sr.uType){
    case STRRET_WSTR:
        if(a_sr.pOleStr){
            a_rsOut=a_sr.pOleStr;
            ::CoTaskMemFree(a_sr.pOleStr);
            a_sr.pOleStr=NULL;
            return TRUE;
        }
        return FALSE;
    case STRRET_OFFSET:
        if(a_pidl){
            a_rsOut=(LPCTSTR)((LPBYTE)a_pidl+a_sr.uOffset);
            return !a_rsOut.IsEmpty();
        }
        return FALSE;
    case STRRET_CSTR:
        a_rsOut=a_sr.cStr;      // CString(char*) 自动 ANSI→TCHAR 转换
        return !a_rsOut.IsEmpty();
    default:
        return FALSE;
    }
}

// 说明文案收整：取首行并截断（IQueryInfo tip 常多行）
static CString QtTrimDesc(const CString& a_sDesc){
    int iNl=a_sDesc.Find(_T('\n'));
    CString sDesc=(iNl>=0)?a_sDesc.Left(iNl):a_sDesc;
    sDesc.Trim(_T(" \r\n\t"));
    if(sDesc.GetLength()>QT_SM_DESC_MAX) sDesc=sDesc.Left(QT_SM_DESC_MAX);
    return sDesc;
}

// 纯数字序号名判定（001/023…）：软件内快捷方式文件名多为装载序号，无检索语义
//（v1.0.147：序号名条目显示名/检索名改用目标 exe 名，文件名仅入关键词）
static BOOL QtIsSeqName(const CString& a_sName){
    int iLen=a_sName.GetLength();
    if(iLen<=0) return FALSE;
    for(int i=0;i<iLen;i++){
        if(a_sName[i]<_T('0') || a_sName[i]>_T('9')) return FALSE;
    }
    return TRUE;
}

// shell 本地化显示名（v1.0.147）：开始菜单 .lnk 物理文件名多为英文（Accessories\Paint.lnk），
// 中文名由 desktop.ini 定名（Explorer/开始菜单显示「画图」）。取法=SHParseDisplayName→
// SHGFI_PIDL|SHGFI_DISPLAYNAME（内部=父 IShellFolder::GetDisplayNameOf(SHGDN_NORMAL)，与
// 2026.11.24 取证 NameSpace().Items() 实测「画图」同源）；失败回落文件名去扩展名（旧行为）。
// 尾缀 .lnk 防御性剥除（个别 shell 实现带扩展名返回）
static CString QtShellDisplayName(LPCTSTR a_lpszPath){
    LPITEMIDLIST pidl=NULL;
    if(SUCCEEDED(::SHParseDisplayName(a_lpszPath,NULL,&pidl,0,NULL)) && pidl){
        SHFILEINFO sfi;
        ZeroMemory(&sfi,sizeof(sfi));
        if(::SHGetFileInfo((LPCTSTR)pidl,0,&sfi,sizeof(sfi),SHGFI_PIDL|SHGFI_DISPLAYNAME)){
            CString sName=sfi.szDisplayName;
            ::CoTaskMemFree(pidl);
            sName.Trim();
            if(sName.GetLength()>4 && sName.Right(4).CompareNoCase(_T(".lnk"))==0)
                sName=sName.Left(sName.GetLength()-4);
            if(!sName.IsEmpty()) return sName;
        }else{
            ::CoTaskMemFree(pidl);
        }
    }
    return QtNameFromPath(a_lpszPath);
}

// 系统应用口语别名表（v1.0.147）：目标 exe 小写文件名→追加检索关键词。弥合「系统定名 vs
// 口语叫法」检索差——用户搜「画笔」找的实为系统「画图」（mspaint），显示名/文件名/目标名
// 三键均不命中。按需增行保持短小；关键词统一小写入键
struct QT_APP_ALIAS {
    LPCTSTR lpszExe;    // 目标 exe 文件名（小写）
    LPCTSTR lpszKeys;   // 追加关键词（空格分隔，中英混排）
};
static const QT_APP_ALIAS g_aQtAppAlias[]={
    {_T("mspaint.exe"),_T("画笔 画图 paint")},
};

// 目标 exe 命中别名表则追加关键词（a_rsKeys 已小写或调用方随后统一转小写）
static void QtAppendAliasKeys(LPCTSTR a_lpszTarget,CString& a_rsKeys){
    CString sExe=a_lpszTarget;
    int iSlash=sExe.ReverseFind(_T('\\'));
    if(iSlash>=0) sExe=sExe.Mid(iSlash+1);
    sExe.MakeLower();
    for(int i=0;i<(int)(sizeof(g_aQtAppAlias)/sizeof(g_aQtAppAlias[0]));i++){
        if(sExe==g_aQtAppAlias[i].lpszExe){
            if(!a_rsKeys.IsEmpty()) a_rsKeys+=_T(" ");
            a_rsKeys+=g_aQtAppAlias[i].lpszKeys;
            return;
        }
    }
}

// ==================== 系统设置词条表（v1.0.98，对齐 Windows 搜索）2026.11.03 ====================
// 名称/关键词中英双语（关键词空格分隔，入池统一转小写；中英关键词同表混排——任一语言
// 输入均可命中）。sPath：ms-settings:=Activate 经 explorer.exe 中继（提权进程直激 ms-
// URI 被系统静默拦截，2026.10.31 实测先例）；.cpl/.msc=ShellExecute 直开；均 ftLast=0
// 不进缺省视图（Recent 语义保持纯净）。
struct QT_SETTINGS_ENTRY {
    LPCTSTR lpszZh;     // 中文名（Windows 深链标题风格）
    LPCTSTR lpszEn;     // 英文名
    LPCTSTR lpszPath;   // 启动对象（ms-settings: URI / .cpl / .msc）
    LPCTSTR lpszKeys;   // 搜索关键词（中英混排，空格分隔）
};
static const QT_SETTINGS_ENTRY g_aQtSettings[]={
    {_T("显示"),_T("Display"),_T("ms-settings:display"),
        _T("显示 分辨率 亮度 显示器 display resolution brightness monitor screen")},
    {_T("声音"),_T("Sound"),_T("ms-settings:sound"),
        _T("声音 音量 扬声器 麦克风 声卡 sound volume speaker microphone audio")},
    {_T("通知和操作"),_T("Notifications & actions"),_T("ms-settings:notifications"),
        _T("通知 通知栏 提醒 notification toast")},
    {_T("电源和睡眠"),_T("Power & sleep"),_T("ms-settings:powersleep"),
        _T("电源 睡眠 休眠 熄屏 省电 power sleep hibernate battery")},
    {_T("删除临时文件"),_T("Delete temporary files"),_T("ms-settings:storagesense"),
        _T("存储 磁盘 清理 垃圾 空间 临时 storage disk cleanup temporary temp space")},
    {_T("多任务处理"),_T("Multitasking"),_T("ms-settings:multitasking"),
        _T("多任务 分屏 虚拟桌面 贴靠 multitasking snap virtual desktop")},
    {_T("关于"),_T("About"),_T("ms-settings:about"),
        _T("系统信息 设备规格 windows规格 电脑信息 about system device specs pc info")},
    {_T("剪贴板"),_T("Clipboard"),_T("ms-settings:clipboard"),
        _T("剪贴板 历史 clipboard history")},
    {_T("远程桌面"),_T("Remote Desktop"),_T("ms-settings:remotedesktop"),
        _T("远程桌面 远程协助 remote desktop rdp assist")},
    {_T("蓝牙和其他设备"),_T("Bluetooth & devices"),_T("ms-settings:bluetooth"),
        _T("蓝牙 设备 配对 bluetooth devices pair connect")},
    {_T("打印机和扫描仪"),_T("Printers & scanners"),_T("ms-settings:printers"),
        _T("打印机 扫描仪 打印 print printer scanner")},
    {_T("鼠标"),_T("Mouse"),_T("ms-settings:mouse"),
        _T("鼠标 指针 滚轮 mouse pointer cursor wheel touchpad 触摸板")},
    {_T("网络状态"),_T("Network status"),_T("ms-settings:network"),
        _T("网络 连接 以太网 网卡 network ethernet internet adapter connection")},
    {_T("WLAN"),_T("Wi-Fi settings"),_T("ms-settings:network-wifi"),
        _T("wlan wi-fi wifi 无线 热点 热线 wireless")},
    {_T("背景"),_T("Background"),_T("ms-settings:personalization"),
        _T("背景 壁纸 桌面 个性化 background wallpaper desktop personalization")},
    {_T("颜色"),_T("Colors"),_T("ms-settings:colors"),
        _T("颜色 主题 深色 浅色 color theme dark light accent")},
    {_T("锁屏界面"),_T("Lock screen"),_T("ms-settings:lockscreen"),
        _T("锁屏 锁定屏幕 壁纸 lock screen")},
    {_T("任务栏"),_T("Taskbar"),_T("ms-settings:taskbar"),
        _T("任务栏 托盘 通知区 taskbar tray notification")},
    {_T("应用和功能"),_T("Apps & features"),_T("ms-settings:appsfeatures"),
        _T("应用 程序 卸载 移除 apps uninstall programs features remove")},
    {_T("默认应用"),_T("Default apps"),_T("ms-settings:defaultapps"),
        _T("默认 关联 打开方式 default association protocol openwith")},
    {_T("启动应用"),_T("Startup apps"),_T("ms-settings:startupapps"),
        _T("开机启动 启动项 登录项 自启 startup autostart logon")},
    {_T("用户帐户"),_T("User accounts"),_T("ms-settings:otherusers"),
        _T("用户 帐户 账户 添加 删除 管理 家庭 user account add delete manage family")},
    {_T("登录选项"),_T("Sign-in options"),_T("ms-settings:signinoptions"),
        _T("登录 密码 pin 解锁 动态锁 signin password login hello unlock")},
    {_T("日期和时间"),_T("Date & time"),_T("ms-settings:dateandtime"),
        _T("日期 时间 时区 时钟 date time timezone clock calendar")},
    {_T("语言"),_T("Language"),_T("ms-settings:regionlanguage"),
        _T("语言 输入法 键盘 区域 language keyboard input ime region")},
    {_T("轻松使用"),_T("Ease of Access"),_T("ms-settings:easeofaccess"),
        _T("辅助 辅助功能 无障碍 放大镜 讲述人 ease access accessibility narrator magnifier")},
    {_T("隐私"),_T("Privacy"),_T("ms-settings:privacy"),
        _T("隐私 权限 privacy permission")},
    {_T("位置"),_T("Location"),_T("ms-settings:privacy-location"),
        _T("位置 定位 定位服务 location gps")},
    {_T("相机"),_T("Camera"),_T("ms-settings:privacy-camera"),
        _T("相机 摄像头 摄像 camera webcam")},
    {_T("麦克风"),_T("Microphone"),_T("ms-settings:privacy-microphone"),
        _T("麦克风 话筒 microphone mic")},
    {_T("Windows 更新"),_T("Windows Update"),_T("ms-settings:windowsupdate"),
        _T("更新 补丁 升级 windows update patch upgrade")},
    {_T("Windows 安全中心"),_T("Windows Security"),_T("ms-settings:windowsdefender"),
        _T("安全 防病毒 杀毒 防火墙 defender security virus firewall protect")},
    {_T("备份"),_T("Backup"),_T("ms-settings:backup"),
        _T("备份 文件历史 还原 backup history restore")},
    {_T("恢复"),_T("Recovery"),_T("ms-settings:recovery"),
        _T("恢复 重置 重装 recovery reset reinstall")},
    {_T("激活"),_T("Activation"),_T("ms-settings:activation"),
        _T("激活 许可 授权 activation license product key")},
    {_T("更改或删除程序"),_T("Change or remove programs"),_T("appwiz.cpl"),
        _T("卸载 更改 删除 程序 uninstall change remove program appwiz 控制面板 control")},
    {_T("添加或删除程序"),_T("Add or remove programs"),_T("appwiz.cpl"),
        _T("添加 删除 安装 程序 add remove install program appwiz 控制面板 control")},
    {_T("Internet 选项"),_T("Internet Options"),_T("inetcpl.cpl"),
        _T("cookie 浏览 历史 删除 临时 internet options browser 浏览器 inetcpl")},
    {_T("服务"),_T("Services"),_T("services.msc"),
        _T("服务 管理 services manage")},
    {_T("设备管理器"),_T("Device Manager"),_T("devmgmt.msc"),
        _T("设备管理器 驱动 硬件 device manager driver hardware")},
};

// shell 路径（:: {ms-settings: shell:} 解析名）→pidl→系统映像序号（失败 -1）
// UWP/设置条目无文件路径可 SHGetFileInfo，走 pidl 取系统映像（图标随系统一致）
static int QtSysIconFromShellPath(LPCTSTR a_lpszPath){
    int iIcon=-1;
    IShellFolder* pDesk=NULL;
    if(FAILED(::SHGetDesktopFolder(&pDesk)) || !pDesk) return -1;
    LPITEMIDLIST pidl=NULL;
    ULONG chEaten=0;
    DWORD dwAttr=0;
    if(SUCCEEDED(pDesk->ParseDisplayName(NULL,NULL,(LPOLESTR)a_lpszPath,&chEaten,&pidl,&dwAttr)) && pidl){
        SHFILEINFO sfi;
        ZeroMemory(&sfi,sizeof(sfi));
        if(::SHGetFileInfo((LPCTSTR)pidl,0,&sfi,sizeof(sfi),SHGFI_PIDL|SHGFI_SYSICONINDEX)) iIcon=sfi.iIcon;
        ::CoTaskMemFree(pidl);
    }
    pDesk->Release();
    return iIcon;
}

// 关机特权启用（NFR-7）：AdjustTokenPrivileges 后再验 GetLastError（特权不在令牌=失败）
static BOOL QtEnableShutdownPrivilege(){
    HANDLE hTok=NULL;
    if(!::OpenProcessToken(::GetCurrentProcess(),TOKEN_ADJUST_PRIVILEGES|TOKEN_QUERY,&hTok)) return FALSE;
    TOKEN_PRIVILEGES tp;
    ZeroMemory(&tp,sizeof(tp));
    tp.PrivilegeCount=1;
    BOOL bOk=FALSE;
    if(::LookupPrivilegeValue(NULL,SE_SHUTDOWN_NAME,&tp.Privileges[0].Luid)){
        tp.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED;
        if(::AdjustTokenPrivileges(hTok,FALSE,&tp,0,NULL,NULL))
            bOk=(::GetLastError()==ERROR_SUCCESS);
    }
    ::CloseHandle(hTok);
    return bOk;
}

// ==================== 构造/最近程序 ====================

CQtAppCatalog::CQtAppCatalog(){
    m_bRecentLoaded=FALSE;
    m_bIndexOk=FALSE;
    m_dwIndexTick=0;
    m_bDirty=FALSE;
    m_dwLastFlush=::GetTickCount();
    m_iIconCached=0;
}

void CQtAppCatalog::EnsureRecentLoaded(){
    if(m_bRecentLoaded) return;
    m_bRecentLoaded=TRUE;      // 先置位：LoadRecent 幂等且失败不重试（下轮进程再读）
    LoadRecent();
}

// 读 Config.ini [RecentApps]：AppN=时间戳|次数|路径（N=0..29，序即近远）
void CQtAppCatalog::LoadRecent(){
    m_aRecent.RemoveAll();
    CIniFile iniFile;
    if(!iniFile.Load(GetAppExePath()+_T("Config.ini"))) return;
    for(int i=0;i<QT_SM_RECENT_MAX;i++){
        CString sVal=iniFile.GetStr(_T("RecentApps"),Format(_T("App%d"),i),_T(""));
        if(sVal.IsEmpty()) continue;
        int iBar1=sVal.Find(_T('|'));
        if(iBar1<=0) continue;
        int iBar2=sVal.Find(_T('|'),iBar1+1);
        if(iBar2<=iBar1+1) continue;
        QT_RECENT_REC rec;
        // 时间戳为 64 位（FILETIME）：ULONGLONG 统一解析后拆两段
        ULONGLONG ullTime=_tcstoui64(sVal.Left(iBar1),NULL,10);
        rec.ftLast.dwLowDateTime=(DWORD)(ullTime&0xFFFFFFFFUL);
        rec.ftLast.dwHighDateTime=(DWORD)(ullTime>>32);
        rec.iCount=(int)_ttol(sVal.Mid(iBar1+1,iBar2-iBar1-1));
        rec.sPath=sVal.Mid(iBar2+1);
        if(!QtIsAbsPath(rec.sPath) || rec.sPath.Right(4).CompareNoCase(_T(".exe"))!=0) continue;
        rec.sKey=rec.sPath;
        rec.sKey.MakeLower();
        m_aRecent.Add(rec);
    }
}

// 最近记录落盘：脏标记置位才写；整节重建回写（[WndList] 先例——值含 '[' 时不膨胀不残留）
void CQtAppCatalog::SaveRecent(){
    if(!m_bDirty) return;
    CIniFile iniFile;
    if(!iniFile.Load(GetAppExePath()+_T("Config.ini"))) return;   // 读不到（占用/缺失）宁可下轮再写，绝不整文件重写
    CStringArray* pData=iniFile.GetData();
    if(pData!=NULL){
        int iSec=-1;
        for(int i=0;i<(int)pData->GetSize();i++){
            CString sLine=pData->GetAt(i);
            sLine.TrimLeft();
            if(sLine.CompareNoCase(_T("[RecentApps]"))==0){ iSec=i; break; }
        }
        if(iSec>=0){
            int iEnd=(int)pData->GetSize();
            for(int i=iSec+1;i<(int)pData->GetSize();i++){
                CString sLine=pData->GetAt(i);
                sLine.TrimLeft();
                if(sLine.GetLength()>1 && sLine.GetAt(0)==_T('[') && sLine.GetAt(sLine.GetLength()-1)==_T(']')){
                    iEnd=i;
                    break;
                }
            }
            for(int i=iEnd-1;i>=iSec;i--) pData->RemoveAt(i);   // 倒序剔除
        }
        pData->Add(_T("[RecentApps]"));
        int iCnt=(int)m_aRecent.GetSize();
        for(int i=0;i<iCnt;i++){
            ULONGLONG ullTime=QtFtToUll(m_aRecent[i].ftLast);
            pData->Add(Format(_T("App%d=%I64u|%d|%s"),i,ullTime,m_aRecent[i].iCount,(LPCTSTR)m_aRecent[i].sPath));
        }
        iniFile.Save();
    }
    m_bDirty=FALSE;
    m_dwLastFlush=::GetTickCount();
}

// 主帧防抖入口（200ms 拍频调用零负担）
void CQtAppCatalog::FlushIfDirty(){
    if(!m_bDirty) return;
    DWORD dwNow=::GetTickCount();
    if(dwNow-m_dwLastFlush<QT_SM_FLUSH_DEBOUNCE_MS) return;
    SaveRecent();
}

// 启动埋点（三条链路调用：LaunchExeAndWatch/树双击/本菜单 Activate）
void CQtAppCatalog::RecordLaunch(LPCTSTR a_lpszExePath){
    if(!a_lpszExePath || !*a_lpszExePath) return;
    CString sPath=a_lpszExePath;
    if(!QtIsAbsPath(sPath)) return;                                   // 非绝对路径忽略
    if(sPath.Right(4).CompareNoCase(_T(".exe"))!=0) return;           // 非 .exe 忽略（文件夹/.scf/脚本天然不记）
    EnsureRecentLoaded();
    CString sKey=sPath;
    sKey.MakeLower();
    SYSTEMTIME st;
    ::GetLocalTime(&st);
    FILETIME ftNow;
    ::SystemTimeToFileTime(&st,&ftNow);
    for(int i=0;i<(int)m_aRecent.GetSize();i++){
        if(m_aRecent[i].sKey==sKey){
            QT_RECENT_REC rec=m_aRecent[i];                            // 同路径：置顶+时间戳+次数
            rec.ftLast=ftNow;
            rec.iCount++;
            m_aRecent.RemoveAt(i);
            m_aRecent.InsertAt(0,rec);
            m_bDirty=TRUE;
            SyncRecentToPool();
            return;
        }
    }
    QT_RECENT_REC recNew;
    recNew.sKey=sKey;
    recNew.sPath=sPath;
    recNew.ftLast=ftNow;
    recNew.iCount=1;
    m_aRecent.InsertAt(0,recNew);
    if((int)m_aRecent.GetSize()>QT_SM_RECENT_MAX) m_aRecent.RemoveAt((int)m_aRecent.GetSize()-1);   // 淘汰队尾
    m_bDirty=TRUE;
    SyncRecentToPool();
}

// 最近记录时间戳/次数→池内同键条目（DefaultView 排序依据）
void CQtAppCatalog::SyncRecentToPool(){
    for(int i=0;i<(int)m_aRecent.GetSize();i++){
        int iPool=FindByKey(m_aRecent[i].sKey);
        if(iPool>=0){
            m_aPool[iPool].ftLast=m_aRecent[i].ftLast;
            m_aPool[iPool].iLaunchCnt=m_aRecent[i].iCount;
        }
    }
}

// 该去重键是否在最近记录中（快速窗口瓦片右键「删除」灰显判定）
BOOL CQtAppCatalog::HasRecent(LPCTSTR a_lpszKey){
    if(!a_lpszKey || !*a_lpszKey) return FALSE;
    EnsureRecentLoaded();
    CString sKey=a_lpszKey;
    sKey.MakeLower();
    for(int i=0;i<(int)m_aRecent.GetSize();i++){
        if(m_aRecent[i].sKey==sKey) return TRUE;
    }
    return FALSE;
}

// 删除一条最近记录（快速窗口瓦片右键）：删 m_aRecent 同键+池内同键 ftLast/iLaunchCnt 清零
//（不清池条目时间戳则 DefaultView 仍按旧值收录，等于没删）+置脏立即落盘（不等 10s 防抖）
BOOL CQtAppCatalog::DeleteRecent(LPCTSTR a_lpszKey){
    if(!a_lpszKey || !*a_lpszKey) return FALSE;
    EnsureRecentLoaded();
    CString sKey=a_lpszKey;
    sKey.MakeLower();
    BOOL bRemoved=FALSE;
    for(int i=(int)m_aRecent.GetSize()-1;i>=0;i--){
        if(m_aRecent[i].sKey==sKey){ m_aRecent.RemoveAt(i); bRemoved=TRUE; }
    }
    if(!bRemoved) return FALSE;
    int iPool=FindByKey(sKey);
    if(iPool>=0){
        ZeroMemory(&m_aPool[iPool].ftLast,sizeof(FILETIME));
        m_aPool[iPool].iLaunchCnt=0;
    }
    m_bDirty=TRUE;
    SaveRecent();
    return TRUE;
}

// 清空全部最近记录（快速窗口瓦片右键「清空」二次确认后）：m_aRecent 全删+全池 ftLast/
// iLaunchCnt 清零+落盘（池条目本体保留——只是不再是「最近」）
void CQtAppCatalog::ClearRecent(){
    EnsureRecentLoaded();
    m_aRecent.RemoveAll();
    for(int i=0;i<(int)m_aPool.GetSize();i++){
        ZeroMemory(&m_aPool[i].ftLast,sizeof(FILETIME));
        m_aPool[i].iLaunchCnt=0;
    }
    m_bDirty=TRUE;
    SaveRecent();
}

// ==================== 搜索池 ====================

int CQtAppCatalog::FindByKey(LPCTSTR a_lpszKey) const {
    for(int i=0;i<(int)m_aPool.GetSize();i++){
        if(m_aPool[i].sKey.CompareNoCase(a_lpszKey)==0) return i;
    }
    return -1;
}

// 入池（同键去重返回既有下标；池满丢弃）
int CQtAppCatalog::AddPoolItem(const QT_APP_ITEM& a_itm){
    int iExist=FindByKey(a_itm.sKey);
    if(iExist>=0) return iExist;
    if((int)m_aPool.GetSize()>=QT_SM_POOL_MAX) return -1;
    QT_APP_ITEM itmCopy=a_itm;      // CArray Add 参数为非常量引用（AFX 模板口径）
    m_aPool.Add(itmCopy);
    return (int)m_aPool.GetSize()-1;
}

// 目录 .lnk 递归枚举（FindFirstFile 全路径 FindClose 还原；深度/预算双闸）。
// a_bOwnNames=FALSE（开始菜单）：显示名取 shell 本地化名（Paint.lnk→「画图」），目标 exe 名
// 入关键词保英文可搜（mspaint），命中口语别名表追加（「画笔」）；=TRUE（软件内 Icons 分组/
// 树目录）：.lnk 文件名即用户认知名（序号名 001 无语义改用目标 exe 名），文件名+目标名+
// shell 本地化名+描述全量入关键词 2026.11.24
void CQtAppCatalog::EnumStartLinks(const CString& a_sDir,int a_iDepth,DWORD a_dwDeadline,BOOL a_bOwnNames){
    if(a_iDepth>QT_SM_LINK_DEPTH || ::GetTickCount()>a_dwDeadline) return;
    CString sFind=a_sDir;
    if(sFind.Right(1)!=_T("\\")) sFind+=_T("\\");
    sFind+=_T("*");
    WIN32_FIND_DATA fd;
    ZeroMemory(&fd,sizeof(fd));
    HANDLE hFind=::FindFirstFile(sFind,&fd);
    if(hFind==INVALID_HANDLE_VALUE) return;
    do{
        if(_tcscmp(fd.cFileName,_T("."))==0 || _tcscmp(fd.cFileName,_T(".."))==0) continue;
        CString sItem=a_sDir;
        if(sItem.Right(1)!=_T("\\")) sItem+=_T("\\");
        sItem+=fd.cFileName;
        if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY){
            EnumStartLinks(sItem,a_iDepth+1,a_dwDeadline,a_bOwnNames);
            continue;
        }
        if(fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM)) continue;
        CString sName=fd.cFileName;
        if(sName.GetLength()<5 || sName.Right(4).CompareNoCase(_T(".lnk"))!=0) continue;
        // 解链：目标为绝对 .exe 则以目标为键/启动对象（保留参数与工作目录）；否则以 .lnk 本身为键
        CString sTarget,sArgs,sWorkDir,sDesc;
        QtResolveShortcut(sItem,sTarget,sArgs,sWorkDir,sDesc);
        QT_APP_ITEM itm;
        itm.sDesc=QtTrimDesc(sDesc);
        CString sLnkName=QtNameFromPath(sItem);         // .lnk 文件名（去目录去扩展名）
        if(QtIsAbsPath(sTarget) && sTarget.Right(4).CompareNoCase(_T(".exe"))==0){
            CString sTgtName=QtNameFromPath(sTarget);
            itm.byKind=a_bOwnNames?QT_APP_OWN:QT_APP_STARTMENU;
            itm.sPath=sTarget;
            itm.sArgs=sArgs;
            itm.sWorkDir=sWorkDir;
            if(a_bOwnNames){
                // 软件内：显示名=.lnk 文件名（序号名改目标 exe 名）；关键词=文件名+目标名+本地化名+描述
                itm.sName=QtIsSeqName(sLnkName)?sTgtName:sLnkName;
                itm.sKeys=sLnkName+_T(" ")+sTgtName+_T(" ")+QtShellDisplayName(sItem);
                if(!itm.sDesc.IsEmpty()) itm.sKeys+=_T(" ")+itm.sDesc;
                itm.sKeys.MakeLower();
            }else{
                // 开始菜单：显示名=本地化名；关键词=目标 exe 名（英文可搜）+别名
                itm.sName=QtShellDisplayName(sItem);
                itm.sKeys=sTgtName;
                itm.sKeys.MakeLower();
            }
            QtAppendAliasKeys(sTarget,itm.sKeys);
            itm.sKey=sTarget;
            itm.sKey.MakeLower();
        }else{
            itm.byKind=a_bOwnNames?QT_APP_OWN:QT_APP_STARTMENU;
            itm.sPath=sItem;            // 目录/文档/UWP 等：直启 .lnk（保留 shell 全语义）
            if(a_bOwnNames){
                itm.sName=sLnkName;     // 文件夹/文档快捷方式：文件名即用户认知名
                if(!itm.sDesc.IsEmpty()){
                    itm.sKeys=itm.sDesc;
                    itm.sKeys.MakeLower();
                }
            }else{
                itm.sName=QtShellDisplayName(sItem);
            }
            itm.sKey=sItem;
            itm.sKey.MakeLower();
        }
        AddPoolItem(itm);
    }while(::FindNextFile(hFind,&fd));
    ::FindClose(hFind);
}

// 控制面板命名空间枚举：::{21EC2020-…} BindToObject→EnumObjects 全项
//（含「设备和打印机」「管理工具」等；C-3 决议=CPL 项，点击打开原生控制面板页）
void CQtAppCatalog::EnumCpl(DWORD a_dwDeadline){
    IShellFolder* pDesk=NULL;
    if(FAILED(::SHGetDesktopFolder(&pDesk)) || !pDesk) return;
    LPITEMIDLIST pidlCpl=NULL;
    ULONG chEaten=0;
    DWORD dwAttr=0;
    if(SUCCEEDED(pDesk->ParseDisplayName(NULL,NULL,(LPOLESTR)_T("::{21EC2020-3AEA-1069-A2DD-08002B30309D}"),&chEaten,&pidlCpl,&dwAttr)) && pidlCpl){
        IShellFolder* pCpl=NULL;
        if(SUCCEEDED(pDesk->BindToObject(pidlCpl,NULL,IID_IShellFolder,(void**)&pCpl)) && pCpl){
            IEnumIDList* pEnum=NULL;
            if(SUCCEEDED(pCpl->EnumObjects(NULL,SHCONTF_NONFOLDERS|SHCONTF_FOLDERS,&pEnum)) && pEnum){
                LPITEMIDLIST pidlItem=NULL;
                ULONG uFetched=0;
                while(pEnum->Next(1,&pidlItem,&uFetched)==S_OK && uFetched==1 && ::GetTickCount()<=a_dwDeadline){
                    STRRET srName={0},srParse={0};
                    CString sName,sParse;
                    if(SUCCEEDED(pCpl->GetDisplayNameOf(pidlItem,SHGDN_NORMAL,&srName)) && QtStrRetToStr(srName,pidlItem,sName)
                        && SUCCEEDED(pCpl->GetDisplayNameOf(pidlItem,SHGDN_FORPARSING,&srParse)) && QtStrRetToStr(srParse,pidlItem,sParse)
                        && !sName.IsEmpty() && !sParse.IsEmpty()){
                        QT_APP_ITEM itm;
                        itm.byKind=QT_APP_CPL;
                        itm.sName=sName;
                        itm.sPath=sParse;      // "::\{…\}\{GUID}" 解析名，ShellExecute 直开
                        itm.sKey=sParse;
                        itm.sKey.MakeLower();
                        // 说明：IQueryInfo（失败留空，显示名兜底）
                        IQueryInfo* pQi=NULL;
                        UINT uUnused=0;
                        LPCITEMIDLIST aPidl[1]={pidlItem};
                        if(SUCCEEDED(pCpl->GetUIObjectOf(NULL,1,aPidl,IID_IQueryInfo,&uUnused,(void**)&pQi)) && pQi){
                            LPWSTR pwszTip=NULL;
                            if(SUCCEEDED(pQi->GetInfoTip(0,&pwszTip)) && pwszTip){
                                itm.sDesc=QtTrimDesc(CString(pwszTip));
                                ::CoTaskMemFree(pwszTip);
                            }
                            pQi->Release();
                        }
                        AddPoolItem(itm);
                    }
                    ::CoTaskMemFree(pidlItem);     // 枚举子 pidl 逐个释放
                    pidlItem=NULL;
                }
                pEnum->Release();
            }
            pCpl->Release();
        }
        ::CoTaskMemFree(pidlCpl);
    }
    pDesk->Release();
}

// 全量池重建（顺序：PIN → 软件内快捷方式 → 开始菜单 → CPL → UWP → 设置词条 → Recent 补池；
// PIN 提到最前：常用区激活依赖池内固定项在场，绝不可被池满截断 2026.11.03；软件内次之：
// 用户自建快捷方式是「搜得到」的第一梯队，同目标与开始菜单去重时自建条目（含 .lnk 文件名/
// 描述/别名多键）优先入池 2026.11.24）
void CQtAppCatalog::BuildPool(){
    // ① 4 条 PIN 固定项（常用区；渲染层直接 QtLS 现取保语言即时，池内这份供搜索命中/激活）
    static const QT_TXT aPinTxt[4]={QT_TXT_SM_CONTROL_PANEL,QT_TXT_SM_SETTINGS,QT_TXT_SM_LOGOFF,QT_TXT_SM_SHUTDOWN};
    for(int iPin=0;iPin<4;iPin++){
        QT_APP_ITEM itm;
        itm.byKind=QT_APP_PIN;
        itm.sPath=g_aQtSmPin[iPin];
        itm.sKey=g_aQtSmPin[iPin];
        itm.sName=QtLS(aPinTxt[iPin]);
        AddPoolItem(itm);
    }
    // ② 软件内快捷方式（Icons\ 分组目录+树目录列表；独立预算）
    EnumOwnLinks(::GetTickCount()+QT_SM_OWN_BUDGET_MS);
    // ③ 开始菜单 .lnk 递归 + ④ 控制面板命名空间（各自独立预算：软件内阶段常吃光共享截止——
    // AppsFolder 同款教训，实测 242 条自建枚举先行后 sm/cpl 阶段 0 条入池 2026.11.25）
    for(int iDir=0;iDir<2;iDir++){
        TCHAR szDir[MAX_PATH]={0};
        if(FAILED(::SHGetFolderPath(NULL,(iDir==0)?CSIDL_PROGRAMS:CSIDL_COMMON_PROGRAMS,NULL,0,szDir))) continue;
        EnumStartLinks(CString(szDir),1,::GetTickCount()+QT_SM_INDEX_BUDGET_MS,FALSE);
    }
    EnumCpl(::GetTickCount()+QT_SM_INDEX_BUDGET_MS);
    // ⑤ 应用（shell:AppsFolder：UWP+系统应用，「计算器」「记事本」等可搜可启）2026.11.03
    // 独立预算：共享 dwDeadline 常被 .lnk 递归吃光，AppsFolder 首轮 Next 即出队→0 应用入池（实测 记事本/计算器 搜不到）
    EnumAppsFolder(::GetTickCount()+QT_SM_APPS_BUDGET_MS);
    // ⑥ 系统设置词条静态表（「删除」类深链，对齐 Windows 搜索）2026.11.03
    EnumSettings();
    // ⑦ Recent 中不在前六者的 exe 补池（盘上已失效不补）；exe 名入关键词+口语别名
    //（Recent 补池无 .lnk 上下文，搜「画笔」须由别名表命中 mspaint）v1.0.147
    for(int i=0;i<(int)m_aRecent.GetSize();i++){
        if((int)m_aPool.GetSize()>=QT_SM_POOL_MAX) break;
        if(FindByKey(m_aRecent[i].sKey)>=0) continue;
        if(::GetFileAttributes(m_aRecent[i].sPath)==INVALID_FILE_ATTRIBUTES) continue;
        QT_APP_ITEM itm;
        itm.byKind=QT_APP_RECENT;
        itm.sPath=m_aRecent[i].sPath;
        itm.sKey=m_aRecent[i].sKey;
        itm.sName=QtNameFromPath(m_aRecent[i].sPath);
        itm.sKeys=itm.sName;
        itm.sKeys.MakeLower();
        QtAppendAliasKeys(m_aRecent[i].sPath,itm.sKeys);
        AddPoolItem(itm);
    }
}

// 应用（shell:AppsFolder）枚举：IShellFolder::EnumObjects 全项，显示名+解析名
//（UWP=AUMID「包!入口」；经 "shell:AppsFolder\\<解析名>" ShellExecute 直启，本机/提权通吃）。
// 控制面板项（解析名含 ::{21EC2020 已由 EnumCpl 独立枚举）跳过防重复。sKeys=解析名小写，
// 附带英文可搜性（如输入 calculator 命中 windowscalculator 的 AUMID）。2026.11.03
void CQtAppCatalog::EnumAppsFolder(DWORD a_dwDeadline){
    IShellFolder* pDesk=NULL;
    if(FAILED(::SHGetDesktopFolder(&pDesk)) || !pDesk) return;
    LPITEMIDLIST pidlApps=NULL;
    ULONG chEaten=0;
    DWORD dwAttr=0;
    // shell:AppsFolder 直解（2026.11.03）：CLSID 形态 ::{4234d49b-…} 在本机（Win10 21H2）经桌面
    // IShellFolder::ParseDisplayName 与 SHParseDisplayName 均报 E_INVALIDARG（已知文件夹回读
    // DESKTOPABSOLUTEPARSING 却是此形态，shell 怪癖），shell: 协议形态实测可解析；
    // 先走 shell: 形态，失败回退 CLSID 形态兼容其他系统
    BOOL bParsed=FALSE;
    if(SUCCEEDED(::SHParseDisplayName(_T("shell:AppsFolder"),NULL,&pidlApps,0,NULL)) && pidlApps) bParsed=TRUE;
    else if(SUCCEEDED(pDesk->ParseDisplayName(NULL,NULL,(LPOLESTR)_T("::{4234d49b-0245-4df3-b780-3893943456e1}"),&chEaten,&pidlApps,&dwAttr)) && pidlApps) bParsed=TRUE;
    if(bParsed){
        IShellFolder* pApps=NULL;
        if(SUCCEEDED(pDesk->BindToObject(pidlApps,NULL,IID_IShellFolder,(void**)&pApps)) && pApps){
            IEnumIDList* pEnum=NULL;
            if(SUCCEEDED(pApps->EnumObjects(NULL,SHCONTF_NONFOLDERS|SHCONTF_FOLDERS,&pEnum)) && pEnum){
                LPITEMIDLIST pidlItem=NULL;
                ULONG uFetched=0;
                while(pEnum->Next(1,&pidlItem,&uFetched)==S_OK && uFetched==1
                    && ::GetTickCount()<=a_dwDeadline && (int)m_aPool.GetSize()<QT_SM_POOL_MAX){
                    STRRET srName={0},srParse={0};
                    CString sName,sParse;
                    if(SUCCEEDED(pApps->GetDisplayNameOf(pidlItem,SHGDN_NORMAL,&srName)) && QtStrRetToStr(srName,pidlItem,sName)
                        && SUCCEEDED(pApps->GetDisplayNameOf(pidlItem,SHGDN_FORPARSING,&srParse)) && QtStrRetToStr(srParse,pidlItem,sParse)
                        && !sName.IsEmpty() && !sParse.IsEmpty()){
                        // 控制面板命名空间项已由 EnumCpl 枚举：解析名带 ::{21EC2020 前缀者跳过防重复
                        if(sParse.Find(_T("::{21EC2020-3AEA-1069-A2DD-08002B30309D}"))<0){
                            QT_APP_ITEM itm;
                            itm.byKind=QT_APP_UWP;
                            // 解析名不可独立启动的补 shell:AppsFolder\ 前缀（AUMID 场景）；已是
                            // shell:/:: 全形解析名的原样保留
                            CString sExec=sParse;
                            if(sExec.Left(6).CompareNoCase(_T("shell:"))!=0 && sExec.Left(2)!=_T("::"))
                                sExec=_T("shell:AppsFolder\\")+sExec;
                            itm.sName=sName;
                            itm.sPath=sExec;
                            itm.sKey=sExec;
                            itm.sKey.MakeLower();
                            itm.sKeys=sParse;               // 解析名入关键词（英文 AUMID 可搜）
                            itm.sKeys.MakeLower();
                            AddPoolItem(itm);
                        }
                    }
                    ::CoTaskMemFree(pidlItem);     // 枚举子 pidl 逐个释放
                    pidlItem=NULL;
                }
                pEnum->Release();
            }
            pApps->Release();
        }
        ::CoTaskMemFree(pidlApps);
    }
    pDesk->Release();
}

// 系统设置词条静态表入池（byKind=QT_APP_SETTINGS；key=sPath 小写）2026.11.03
void CQtAppCatalog::EnumSettings(){
    for(int i=0;i<(int)(sizeof(g_aQtSettings)/sizeof(g_aQtSettings[0]));i++){
        if((int)m_aPool.GetSize()>=QT_SM_POOL_MAX) return;
        QT_APP_ITEM itm;
        itm.byKind=QT_APP_SETTINGS;
        itm.sName=(g_eQtLang==QT_LANG_EN)?g_aQtSettings[i].lpszEn:g_aQtSettings[i].lpszZh;
        itm.sPath=g_aQtSettings[i].lpszPath;
        itm.sKey=g_aQtSettings[i].lpszPath;
        itm.sKey.MakeLower();
        itm.sKeys=g_aQtSettings[i].lpszKeys;
        itm.sKeys.MakeLower();
        AddPoolItem(itm);
    }
}

// 软件内快捷方式枚举（QT_APP_OWN，v1.0.147）：①图标区各分组目录=exe 同目录 Icons\ 子目录
// （~ 前缀=备份/恢复目录非展示组跳过；组内 .lnk 文件名序号无语义，检索走目标 exe 名/描述）；
// ②树目录列表=Config.ini 节 [PathN] 键 Path（与主窗 LoadConfig/SaveConfig 同键同式，读不到
// 时兜底 Shortcut\ 与主窗缺省一致）。独立预算：开始菜单/CPL 阶段常吃光共享预算（AppsFolder
// 先例），自建快捷方式是「搜得到」的第一梯队不可饿死
void CQtAppCatalog::EnumOwnLinks(DWORD a_dwDeadline){
    // ① 图标区分组目录（EnumStartLinks 内部再递归 ≤3 层兼容嵌套）
    CString sIconsRoot=GetAppExePath()+_T("Icons\\");
    WIN32_FIND_DATA fd;
    ZeroMemory(&fd,sizeof(fd));
    HANDLE hFind=::FindFirstFile(sIconsRoot+_T("*"),&fd);
    if(hFind!=INVALID_HANDLE_VALUE){
        do{
            if(_tcscmp(fd.cFileName,_T("."))==0 || _tcscmp(fd.cFileName,_T(".."))==0) continue;
            if(!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if(fd.cFileName[0]==_T('~')) continue;      // ~backup/~recover-*：备份恢复目录不入池
            EnumStartLinks(sIconsRoot+fd.cFileName,1,a_dwDeadline,TRUE);
        }while(::FindNextFile(hFind,&fd));
        ::FindClose(hFind);
    }
    // ② 树目录列表（[PathN] Path=…；上限 64 与主窗防御口径一致）
    CStringArray aDirs;
    CIniFile iniFile;
    if(iniFile.Load(GetAppExePath()+_T("Config.ini"))){
        int iCount=iniFile.GetInt(_T("General"),_T("PathCount"),0);
        for(int i=0;i<iCount && i<64;i++){
            CString sPath=iniFile.GetStr(Format(_T("Path%d"),i+1),_T("Path"),_T(""));
            if(!sPath.IsEmpty()) aDirs.Add(sPath);
        }
    }
    if((int)aDirs.GetSize()<=0) aDirs.Add(GetAppExePath()+_T("Shortcut\\"));
    for(int i=0;i<(int)aDirs.GetSize();i++){
        if(::GetTickCount()>a_dwDeadline) break;
        EnumStartLinks(aDirs[i],1,a_dwDeadline,TRUE);
    }
}

void CQtAppCatalog::EnsureIndex(BOOL a_bForce){
    if(!a_bForce && m_bIndexOk && ::GetTickCount()-m_dwIndexTick<QT_SM_INDEX_TTL_MS) return;
    EnsureRecentLoaded();
    FreeIcons();                  // 旧池图标先全量销毁（防重建泄漏）
    m_aPool.RemoveAll();
    BuildPool();
    SyncRecentToPool();           // BuildPool 已按近远同步过 Recent 补池项；统一再拍一遍保一致
    m_bIndexOk=TRUE;
    m_dwIndexTick=::GetTickCount();
#ifdef QT_TEST_MUTEX
    // 测试构建专用：池内容全量转储（QTL_log.flag 存在才落盘；交付构建无此代码路径）v1.0.147
    {
        int iCnt[7]={0};
        for(int i=0;i<(int)m_aPool.GetSize() && i<QT_SM_POOL_MAX;i++) iCnt[m_aPool[i].byKind<7?m_aPool[i].byKind:0]++;
        QtEdgeBarLog(_T("SM-POOL items=%d recent=%d sm=%d cpl=%d pin=%d uwp=%d set=%d own=%d"),
            (int)m_aPool.GetSize(),iCnt[0],iCnt[1],iCnt[2],iCnt[3],iCnt[4],iCnt[5],iCnt[6]);
        for(int i=0;i<(int)m_aPool.GetSize() && i<QT_SM_POOL_MAX;i++)
            QtEdgeBarLog(_T("SM-POOL [%03d] k=%u name=%s keys=%s path=%s"),
                i,m_aPool[i].byKind,(LPCTSTR)m_aPool[i].sName,(LPCTSTR)m_aPool[i].sKeys,(LPCTSTR)m_aPool[i].sPath);
        const LPCTSTR aQtTestQuery[]={_T("画笔"),_T("画图"),_T("photoshop"),_T("飞书")};
        for(int q=0;q<4;q++){
            CArray<int,int> aQIdx;
            int iN=Query(aQtTestQuery[q],aQIdx);
            QtEdgeBarLog(_T("SM-QTEST [%s] hits=%d"),aQtTestQuery[q],iN);
            for(int k=0;k<iN && k<5;k++)
                QtEdgeBarLog(_T("SM-QTEST   -> %s"),(LPCTSTR)m_aPool[aQIdx[k]].sName);
        }
    }
#endif
}

// 下标集排序：ftLast 降序→名称升序（缺省视图与搜索结果同构，FR-B4/B6）
void CQtAppCatalog::SortIndices(CArray<int,int>& a_raIdx) const {
    int n=(int)a_raIdx.GetSize();
    if(n<2) return;
    // 插入排序（视图集 ≤ 池上限 800，稳定且无比较器上下文传递问题）
    for(int i=1;i<n;i++){
        int iVal=a_raIdx[i];
        ULONGLONG ullT=QtFtToUll(m_aPool[iVal].ftLast);
        int j=i-1;
        while(j>=0){
            ULONGLONG ullTj=QtFtToUll(m_aPool[a_raIdx[j]].ftLast);
            BOOL bMove=FALSE;
            if(ullT>ullTj) bMove=TRUE;                                        // 时间晚在前
            else if(ullT==ullTj && m_aPool[iVal].sName.CompareNoCase(m_aPool[a_raIdx[j]].sName)<0) bMove=TRUE;   // 同时间名称升序
            if(!bMove) break;
            a_raIdx[j+1]=a_raIdx[j];
            j--;
        }
        a_raIdx[j+1]=iVal;
    }
}

// 缺省视图：最近程序（池内 ftLast!=0 非 PIN 条目按时间倒序；v3 M2 定案与 Query 拆分）
int CQtAppCatalog::DefaultView(CArray<int,int>& a_riOut){
    a_riOut.RemoveAll();
    EnsureRecentLoaded();
    for(int i=0;i<(int)m_aPool.GetSize();i++){
        if(m_aPool[i].byKind==QT_APP_PIN) continue;
        if(QtFtToUll(m_aPool[i].ftLast)==0) continue;
        a_riOut.Add(i);
    }
    SortIndices(a_riOut);
    return (int)a_riOut.GetSize();
}

// 跨源同名去重保留权排序（v1.0.148）：池级 sKey 去重只管「同目标」（自建/开始菜单 .lnk
// 解链出同一 exe 即并条），管不住「同显示名、不同来源」——开始菜单 .lnk 与 AppsFolder
// UWP 同名应用（Edge/记事本等双形态）、PIN「设置」与 AppsFolder「设置」、自建/开始菜单
// 各自指向同名文档/文件夹快捷方式等，搜索列表双份出现。去重身份=显示名规范化小写；
// 保留权=源优先级（自建>PIN>最近>开始菜单>UWP>CPL>设置词条）→ 同级 ftLast 更新者 →
// 再同池序靠前者（确定性）。PIN 仅搜索命中路径参与去重，常用区四槽由 PinIndex 直取
// 池条目渲染，不受本排序影响
static int QtQueryDedupRank(BYTE a_byKind){
    switch(a_byKind){
    case QT_APP_OWN:       return 0;    // 用户自建快捷方式=「搜得到」第一梯队
    case QT_APP_PIN:       return 1;    // 系统四槽语义（控制面板/设置/注销/关机）
    case QT_APP_RECENT:    return 2;    // 真实启动过
    case QT_APP_STARTMENU: return 3;
    case QT_APP_UWP:       return 4;
    case QT_APP_CPL:       return 5;
    default:               return 6;    // QT_APP_SETTINGS：静态深链表殿后
    }
}

// 搜索过滤（大小写不敏感子串·名称+关键词；空串不进 Query）2026.11.03
// 设置词条/UWP 按 sKeys 关键词命中（「删除」→删除临时文件等深链；calculator→计算器 AUMID）
// v1.0.148 搜索列表跨源同名自动去重（口径见 QtQueryDedupRank 头注）+取证日志
//（QTL_log.flag 存在才落盘，旗标缺失 QtEdgeBarLog 内部零开销）
int CQtAppCatalog::Query(const CString& a_sFilter,CArray<int,int>& a_riOut){
    a_riOut.RemoveAll();
    CString sFilter=a_sFilter;
    sFilter.Trim(_T(" \t"));
    if(sFilter.IsEmpty()) return 0;
    sFilter.MakeLower();
    CArray<int,int> aHit;
    for(int i=0;i<(int)m_aPool.GetSize();i++){
        CString sName=m_aPool[i].sName;
        sName.MakeLower();
        BOOL bHit=(sName.Find(sFilter)>=0);
        if(!bHit && !m_aPool[i].sKeys.IsEmpty() && m_aPool[i].sKeys.Find(sFilter)>=0) bHit=TRUE;
        if(bHit) aHit.Add(i);
    }
    // 跨源同名去重：aKeys/aKeep 平行数组（命中数 ≤ 池上限 1200，线性查身份足够，免哈希依赖）
    CArray<int,int> aKeep;
    CStringArray aKeys;
    for(int k=0;k<(int)aHit.GetSize();k++){
        int i=aHit[k];
        CString sId=m_aPool[i].sName;
        sId.Trim();
        sId.MakeLower();
        int iFound=-1;
        for(int j=0;j<(int)aKeys.GetSize();j++){
            if(aKeys[j]==sId){ iFound=j; break; }
        }
        if(iFound<0){
            aKeys.Add(sId);
            aKeep.Add(i);
            continue;
        }
        int iOld=aKeep[iFound];
        int iRkNew=QtQueryDedupRank(m_aPool[i].byKind);
        int iRkOld=QtQueryDedupRank(m_aPool[iOld].byKind);
        BOOL bTake=FALSE;
        if(iRkNew!=iRkOld) bTake=(iRkNew<iRkOld);              // 源优先级高者留
        else{
            ULONGLONG ullNew=QtFtToUll(m_aPool[i].ftLast);
            ULONGLONG ullOld=QtFtToUll(m_aPool[iOld].ftLast);
            if(ullNew!=ullOld) bTake=(ullNew>ullOld);          // 同级近期用过者留
            else bTake=(i<iOld);                               // 全同保池序靠前（确定性）
        }
        if(bTake) aKeep[iFound]=i;
    }
    for(int k=0;k<(int)aKeep.GetSize();k++) a_riOut.Add(aKeep[k]);
    SortIndices(a_riOut);
    QtEdgeBarLog(_T("SM-QRY [%s] hits=%d keep=%d"),(LPCTSTR)sFilter,(int)aHit.GetSize(),(int)a_riOut.GetSize());
    for(int k=0;k<(int)a_riOut.GetSize() && k<8;k++)
        QtEdgeBarLog(_T("SM-QRY   -> k=%u [%s]"),m_aPool[a_riOut[k]].byKind,(LPCTSTR)m_aPool[a_riOut[k]].sName);
    return (int)a_riOut.GetSize();
}

QT_APP_ITEM* CQtAppCatalog::Item(int a_iIdx){
    if(a_iIdx<0 || a_iIdx>=(int)m_aPool.GetSize()) return NULL;
    return &m_aPool[a_iIdx];
}

// 常用区固定项池下标（0..3；不在场 -1）
int CQtAppCatalog::PinIndex(int a_iPin) const {
    if(a_iPin<0 || a_iPin>3) return -1;
    return FindByKey(g_aQtSmPin[a_iPin]);
}

// 惰性图标提取：SHGFI_SYSICONINDEX 取系统映像序号 → 按目标档取 IImageList GetIcon
//（>32px 用 SHIL_EXTRALARGE=48；DPI 高档不糊，R6）。缓存上限 200，满则不再提取（不泄漏）。
// shell 路径条目（UWP/CPL/ms-settings:）无文件路径可查，走 QtSysIconFromShellPath pidl 解析 2026.11.03
HICON CQtAppCatalog::ItemIcon(int a_iIdx,int a_iPx){
    QT_APP_ITEM* pItem=Item(a_iIdx);
    if(!pItem) return NULL;
    if(pItem->hIcon) return pItem->hIcon;
    if(m_iIconCached>=QT_SM_ICON_CACHE_MAX) return NULL;
    int iSysIdx=-1;
    BOOL bShellPath=(pItem->byKind==QT_APP_UWP
        || pItem->sPath.Left(2)==_T("::")
        || pItem->sPath.Left(11).CompareNoCase(_T("ms-settings:"))==0
        || pItem->sPath.Left(6).CompareNoCase(_T("shell:"))==0);
    if(bShellPath){
        iSysIdx=QtSysIconFromShellPath(pItem->sPath);
    }else{
        SHFILEINFO sfi;
        ZeroMemory(&sfi,sizeof(sfi));
        if(::SHGetFileInfo(pItem->sPath,0,&sfi,sizeof(sfi),SHGFI_SYSICONINDEX)){
            iSysIdx=sfi.iIcon;
        }else{
            ZeroMemory(&sfi,sizeof(sfi));
            if(::SHGetFileInfo(pItem->sPath,FILE_ATTRIBUTE_NORMAL,&sfi,sizeof(sfi),SHGFI_SYSICONINDEX|SHGFI_USEFILEATTRIBUTES))
                iSysIdx=sfi.iIcon;
        }
    }
    if(iSysIdx<0) return NULL;
    HICON hIcon=NULL;
    IImageList* pImgs=NULL;
    if(SUCCEEDED(::SHGetImageList((a_iPx>32)?SHIL_EXTRALARGE:SHIL_LARGE,IID_IImageList,(void**)&pImgs)) && pImgs){
        pImgs->GetIcon(iSysIdx,ILD_TRANSPARENT,&hIcon);
        pImgs->Release();
    }
    if(hIcon){
        pItem->hIcon=hIcon;
        m_iIconCached++;
    }
    return hIcon;
}

// 全量销毁缓存图标（菜单关闭调用；释放即置空防野指针/双重释放）
void CQtAppCatalog::FreeIcons(){
    for(int i=0;i<(int)m_aPool.GetSize();i++){
        if(m_aPool[i].hIcon){
            ::DestroyIcon(m_aPool[i].hIcon);
            m_aPool[i].hIcon=NULL;
        }
    }
    m_iIconCached=0;
}

// ==================== 启动分发 ====================

// Activate：.lnk/exe=ShellExecute（带参数/工作目录）；::{GUID}=解析名直开；
// control.exe/ms-settings:=工程先例直开；qt:logoff/qt:shutdown=双语确认框（C-6）→
// ExitWindowsEx（关机先启用 SeShutdownPrivilege，失败双语错误框不崩，NFR-7）。
// 返回 TRUE=已成功处理（菜单可收起）；FALSE=未启动/用户取消/失败（菜单保持）
BOOL CQtAppCatalog::Activate(int a_iIdx,HWND a_hWndErrOwner){
    QT_APP_ITEM* pItem=Item(a_iIdx);
    if(!pItem) return FALSE;
    if(pItem->sKey==_T("qt:logoff") || pItem->sKey==_T("qt:shutdown")){
        BOOL bShutdown=(pItem->sKey==_T("qt:shutdown"));
        CString sMsg=bShutdown?QtLS(QT_TXT_SM_SHUTDOWN_CONFIRM):QtLS(QT_TXT_SM_LOGOFF_CONFIRM);
        CString sCap=bShutdown?QtLS(QT_TXT_SM_SHUTDOWN):QtLS(QT_TXT_SM_LOGOFF);
        if(::MessageBox(a_hWndErrOwner,sMsg,sCap,MB_OKCANCEL|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDOK)
            return FALSE;                                    // 取消=无动作（AC-12 安全底线）
        BOOL bOk=FALSE;
        if(bShutdown){
            if(!QtEnableShutdownPrivilege()){
                CString sErr;
                sErr.Format(_T("%s (SeShutdownPrivilege Err=%lu)"),(LPCTSTR)sCap,::GetLastError());
                ::MessageBox(a_hWndErrOwner,sErr,QtLS(QT_TXT_MSG_ERR_TITLE),MB_OK|MB_ICONERROR);
                return FALSE;
            }
            bOk=::ExitWindowsEx(EWX_SHUTDOWN|EWX_POWEROFF,0);
        }else{
            bOk=::ExitWindowsEx(EWX_LOGOFF,0);               // 注销无需特权
        }
        if(!bOk){
            CString sErr;
            sErr.Format(_T("%s (Err=%lu)"),(LPCTSTR)sCap,::GetLastError());
            ::MessageBox(a_hWndErrOwner,sErr,QtLS(QT_TXT_MSG_ERR_TITLE),MB_OK|MB_ICONERROR);
            return FALSE;
        }
        return TRUE;
    }
    CString sDir=pItem->sWorkDir;
    // ms-settings: 经 explorer.exe 中继启动：提权进程直激 ms- URI 被系统静默拦截
    //（2026.10.31 无线网槽实测先例）；explorer 以自身完整性代开，提权/普通双免疫 2026.11.03
    if(pItem->sPath.Left(11).CompareNoCase(_T("ms-settings:"))==0){
        HINSTANCE hInstX=::ShellExecute(a_hWndErrOwner,_T("open"),_T("explorer.exe"),
            pItem->sPath,NULL,SW_SHOWNORMAL);
        if((INT_PTR)hInstX<=32){
            CString sMsg;
            sMsg.Format(QtLS(QT_TXT_SM_LAUNCH_FAIL),(LPCTSTR)pItem->sName);
            ::MessageBox(a_hWndErrOwner,sMsg,QtLS(QT_TXT_MSG_ERR_TITLE),MB_OK|MB_ICONERROR);
            return FALSE;
        }
        return TRUE;
    }
    // .cpl 直激在提权进程 ShellExecute 报 31 无关联（2026.11.03 实测 inetcpl.cpl/appwiz.cpl 均 31，
    // 表现=「启动失败：Internet 选项」）：经 control.exe 中继代开，与 ms-settings 经 explorer 中继同策
    if(pItem->sPath.Right(4).CompareNoCase(_T(".cpl"))==0){
        HINSTANCE hInstC=::ShellExecute(a_hWndErrOwner,_T("open"),_T("control.exe"),
            pItem->sPath,NULL,SW_SHOWNORMAL);
        if((INT_PTR)hInstC<=32){
            CString sMsg;
            sMsg.Format(QtLS(QT_TXT_SM_LAUNCH_FAIL),(LPCTSTR)pItem->sName);
            ::MessageBox(a_hWndErrOwner,sMsg,QtLS(QT_TXT_MSG_ERR_TITLE),MB_OK|MB_ICONERROR);
            return FALSE;
        }
        return TRUE;
    }
    HINSTANCE hInst=::ShellExecute(a_hWndErrOwner,_T("open"),pItem->sPath,
        pItem->sArgs.IsEmpty()?NULL:(LPCTSTR)pItem->sArgs,
        sDir.IsEmpty()?NULL:(LPCTSTR)sDir,SW_SHOWNORMAL);
    if((INT_PTR)hInst<=32){
        CString sMsg;
        sMsg.Format(QtLS(QT_TXT_SM_LAUNCH_FAIL),(LPCTSTR)pItem->sName);
        ::MessageBox(a_hWndErrOwner,sMsg,QtLS(QT_TXT_MSG_ERR_TITLE),MB_OK|MB_ICONERROR);
        return FALSE;
    }
    // 成功启动且目标为绝对路径 exe 才记埋点（其余目标由 RecordLaunch 入口过滤）
    if(QtIsAbsPath(pItem->sPath) && pItem->sPath.Right(4).CompareNoCase(_T(".exe"))==0)
        RecordLaunch(pItem->sPath);
    return TRUE;
}
