// ScheduleMgr.cpp：月历日程数据层+触发+闹钟+提醒窗（v1.0.174 任务8335b546）。
// 默认口径见 ScheduleMgr.h 头注释。纯 MFC，Win32/x64 公共区；时间统一用「本地墙钟 100ns 值」
//（SystemTimeToFileTime 作用于本地字段，不随 DST 平移，日程 9:00 恒为 9:00）。

#include "stdafx.h"
#include "ScheduleMgr.h"
#include <mmsystem.h>

#pragma comment(lib,"winmm.lib")   // MCI 闹钟播放

// ==================== 日历辅助 ====================

// 绝对日（1970-01-01=0；Howard Hinnant days_from_civil，公历）
long long QtSchedAbsDay(int a_iY,int a_iM,int a_iD){
    a_iY-=(a_iM<=2)?1:0;
    const long long llEra=((a_iY>=0)?a_iY:(a_iY-399))/400;
    const unsigned int uYoe=(unsigned int)(a_iY-llEra*400);
    const unsigned int uDoy=(unsigned int)((153*(a_iM+((a_iM>2)?-3:9))+2)/5)+(unsigned int)a_iD-1;
    const unsigned int uDoe=uYoe*365+uYoe/4-uYoe/100+uDoy;
    return llEra*146097+(long long)uDoe-719468;
}

// 绝对日→公历年月日
void QtSchedCivilFromAbs(long long a_llAbs,int* a_piY,int* a_piM,int* a_piD){
    a_llAbs+=719468;
    const long long llEra=((a_llAbs>=0)?a_llAbs:(a_llAbs-146096))/146097;
    const unsigned int uDoe=(unsigned int)(a_llAbs-llEra*146097);
    const unsigned int uYoe=(uDoe-uDoe/1460+uDoe/36524-uDoe/146096)/365;
    const long long llY=(long long)uYoe+llEra*400;
    const unsigned int uDoy=uDoe-(365*uYoe+uYoe/4-uYoe/100);
    const unsigned int uMp=(5*uDoy+2)/153;
    const unsigned int uD=uDoy-(153*uMp+2)/5+1;
    const unsigned int uM=uMp+((uMp<10)?3:(unsigned int)-9);
    if(a_piY) *a_piY=(int)(llY+((uM<=2)?1:0));
    if(a_piM) *a_piM=(int)uM;
    if(a_piD) *a_piD=(int)uD;
}

// 绝对日→星期（0=周日；1970-01-01 为周四）
int QtSchedDowOfAbs(long long a_llAbs){
    int iDow=(int)((a_llAbs%7)+4);
    iDow%=7;
    if(iDow<0) iDow+=7;
    return iDow;
}

BOOL QtSchedIsValidDate(int a_iY,int a_iM,int a_iD){
    if(a_iY<1601 || a_iY>9999 || a_iM<1 || a_iM>12 || a_iD<1) return FALSE;
    return (a_iD<=QtSchedDaysInMonth(a_iY,a_iM))?TRUE:FALSE;
}

int QtSchedDaysInMonth(int a_iY,int a_iM){
    static const int aDays[12]={31,28,31,30,31,30,31,31,30,31,30,31};
    if(a_iM<1 || a_iM>12) return 0;
    if(a_iM==2 && ((a_iY%4==0 && a_iY%100!=0)||a_iY%400==0)) return 29;
    return aDays[a_iM-1];
}

int QtSchedDayOfWeek(int a_iY,int a_iM,int a_iD){
    return QtSchedDowOfAbs(QtSchedAbsDay(a_iY,a_iM,a_iD));
}

void QtSchedNow(int* a_piY,int* a_piM,int* a_piD,int* a_piH,int* a_piMi){
    SYSTEMTIME st;
    ::GetLocalTime(&st);
    if(a_piY) *a_piY=st.wYear;
    if(a_piM) *a_piM=st.wMonth;
    if(a_piD) *a_piD=st.wDay;
    if(a_piH) *a_piH=st.wHour;
    if(a_piMi) *a_piMi=st.wMinute;
}

ULONGLONG QtSchedPack(int a_iY,int a_iM,int a_iD,int a_iH,int a_iMi){
    if(!QtSchedIsValidDate(a_iY,a_iM,a_iD)) return 0;
    if(a_iH<0 || a_iH>23 || a_iMi<0 || a_iMi>59) return 0;
    SYSTEMTIME st;
    ZeroMemory(&st,sizeof(st));
    st.wYear=(WORD)a_iY; st.wMonth=(WORD)a_iM; st.wDay=(WORD)a_iD;
    st.wHour=(WORD)a_iH; st.wMinute=(WORD)a_iMi;
    FILETIME ft;
    if(!::SystemTimeToFileTime(&st,&ft)) return 0;
    ULONGLONG ull=0;
    memcpy(&ull,&ft,sizeof(ull));
    return ull;
}

void QtSchedUnpack(ULONGLONG a_ull,int* a_piY,int* a_piM,int* a_piD,int* a_piH,int* a_piMi){
    if(a_piY) *a_piY=0;
    if(a_piM) *a_piM=0;
    if(a_piD) *a_piD=0;
    if(a_piH) *a_piH=0;
    if(a_piMi) *a_piMi=0;
    if(a_ull==0) return;
    FILETIME ft;
    memcpy(&ft,&a_ull,sizeof(ft));
    SYSTEMTIME st;
    ZeroMemory(&st,sizeof(st));
    if(!::FileTimeToSystemTime(&ft,&st)) return;
    if(a_piY) *a_piY=st.wYear;
    if(a_piM) *a_piM=st.wMonth;
    if(a_piD) *a_piD=st.wDay;
    if(a_piH) *a_piH=st.wHour;
    if(a_piMi) *a_piMi=st.wMinute;
}

ULONGLONG QtSchedNowPack(){
    int iY=0,iM=0,iD=0,iH=0,iMi=0;
    QtSchedNow(&iY,&iM,&iD,&iH,&iMi);
    return QtSchedPack(iY,iM,iD,iH,iMi);
}

// 提前量→分钟（A6：提醒/开始时均=准点）
int QtSchedAdvMinutes(const QT_SCHEDULE& a_s){
    switch(a_s.iAdvKind){
        case QT_ADV_5M:     return 5;
        case QT_ADV_10M:    return 10;
        case QT_ADV_15M:    return 15;
        case QT_ADV_30M:    return 30;
        case QT_ADV_1H:     return 60;
        case QT_ADV_1D:     return 60*24;
        case QT_ADV_2D:     return 60*24*2;
        case QT_ADV_1W:     return 60*24*7;
        case QT_ADV_CUSTOM: return a_s.iAdvDays*60*24+a_s.iAdvHours*60+a_s.iAdvMins;
        default:            return 0;
    }
}

static const ULONGLONG s_ullMinute=600000000ULL;   // 1 分钟的 100ns 数

// 类型名（随 g_eQtLang；越界兜底「日程」）
LPCTSTR QtSchedTypeName(int a_iType){
    if(a_iType<QT_SCHED_EVENT || a_iType>QT_SCHED_COUNTDOWN) a_iType=QT_SCHED_EVENT;
    return QtLS((QT_TXT)(QT_TXT_SCH_TYPE_EVENT+a_iType));
}

// "2026-12-02" / "09:30"→整数组（分隔符任意非数字；任一缺失/越界返回 FALSE）
static BOOL QtScParseInts(LPCTSTR a_sz,int a_iCount,int* a_aiOut){
    int iGot=0;
    for(int i=0;i<a_iCount;i++) a_aiOut[i]=0;
    while(*a_sz && iGot<a_iCount){
        if(*a_sz>=_T('0') && *a_sz<=_T('9')){
            int iVal=0;
            while(*a_sz>=_T('0') && *a_sz<=_T('9')){
                iVal=iVal*10+(*a_sz-_T('0'));
                if(iVal>99999) iVal=99999;
                a_sz++;
            }
            a_aiOut[iGot++]=iVal;
        }else{
            a_sz++;
        }
    }
    return (iGot==a_iCount)?TRUE:FALSE;
}

// 备注落库编码：换行→字面 \n（ini 行式存储不容换行）
static CString QtScEncodeNote(LPCTSTR a_szNote){
    CString s(a_szNote);
    s.Replace(_T("\r\n"),_T("\\n"));
    s.Replace(_T("\r"),_T("\\n"));
    s.Replace(_T("\n"),_T("\\n"));
    return s;
}

static CString QtScDecodeNote(LPCTSTR a_szStored){
    CString s(a_szStored);
    s.Replace(_T("\\n"),_T("\r\n"));                       // 还原为 CRLF（多行编辑控件换行需要 CRLF；DrawText 亦兼容）
    if(s.GetLength()>QT_SCHED_NOTE_MAX) s=s.Left(QT_SCHED_NOTE_MAX);   // 落库 ≤500（AC-12）
    return s;
}

// ==================== CQtScheduleMgr ====================

CQtScheduleMgr g_theSched;

CQtScheduleMgr::CQtScheduleMgr(){
    m_bLoaded=FALSE;
}

// exe 同目录 Schedule.ini
static CString QtSchedIniPath(){
    TCHAR szExe[MAX_PATH];
    DWORD dwLen=::GetModuleFileName(NULL,szExe,MAX_PATH);
    if(dwLen<=0 || dwLen>=MAX_PATH) return CString(QT_SCHED_FILE);
    LPTSTR lpszSlash=_tcsrchr(szExe,_T('\\'));
    if(!lpszSlash) return CString(QT_SCHED_FILE);
    *(lpszSlash+1)=_T('\0');
    return CString(szExe)+CString(QT_SCHED_FILE);
}

static void QtScWriteInt(LPCTSTR a_szPath,LPCTSTR a_szSec,LPCTSTR a_szKey,int a_iVal){
    CString sVal;
    sVal.Format(_T("%d"),a_iVal);
    ::WritePrivateProfileString(a_szSec,a_szKey,sVal,a_szPath);
}

// 读盘：坏值钳合法域/坏行忽略自愈（NFR-9/AC-25）；触发缓存自当前时刻起算=错过的提醒不补（A9）
void CQtScheduleMgr::LoadFile(){
    m_aItems.RemoveAll();
    m_aNextTrig.RemoveAll();
    m_bLoaded=TRUE;
    CString sPath=QtSchedIniPath();
    int iCnt=(int)::GetPrivateProfileInt(_T("Sched"),_T("Count"),0,sPath);
    if(iCnt<0) iCnt=0;
    if(iCnt>QT_SCHED_MAX_ITEMS) iCnt=QT_SCHED_MAX_ITEMS;
    for(int i=0;i<iCnt;i++){
        CString sSec;
        sSec.Format(_T("Item%d"),i);
        // 四项「-1 缺省」：节不存在时 Type/Repeat/End/Adv 均为 -1 → 经钳制后仍以日期坏行为主判据整条丢弃
        QT_SCHEDULE s;
        s.iType     =(int)::GetPrivateProfileInt(sSec,_T("Type"),-1,sPath);
        s.iRepeat   =(int)::GetPrivateProfileInt(sSec,_T("Repeat"),-1,sPath);
        s.iFreq     =(int)::GetPrivateProfileInt(sSec,_T("Freq"),0,sPath);
        s.iEveryN   =(int)::GetPrivateProfileInt(sSec,_T("N"),1,sPath);
        s.dwMask    =(DWORD)::GetPrivateProfileInt(sSec,_T("Mask"),0,sPath);
        s.iEndKind  =(int)::GetPrivateProfileInt(sSec,_T("End"),-1,sPath);
        s.iEndCount =(int)::GetPrivateProfileInt(sSec,_T("Count"),1,sPath);
        s.iAdvKind  =(int)::GetPrivateProfileInt(sSec,_T("Adv"),-1,sPath);
        s.iAdvDays  =(int)::GetPrivateProfileInt(sSec,_T("AdvD"),0,sPath);
        s.iAdvHours =(int)::GetPrivateProfileInt(sSec,_T("AdvH"),0,sPath);
        s.iAdvMins  =(int)::GetPrivateProfileInt(sSec,_T("AdvM"),0,sPath);
        s.bAlarm    =(::GetPrivateProfileInt(sSec,_T("Alarm"),0,sPath)!=0)?TRUE:FALSE;
        s.iSkipCnt  =0;
        {
            TCHAR szSkip[QT_SCHED_MAX_SKIP*9+8];
            ZeroMemory(szSkip,sizeof(szSkip));
            ::GetPrivateProfileString(sSec,_T("Skip"),_T(""),szSkip,QT_SCHED_MAX_SKIP*9+8,sPath);
            LPCTSTR p=szSkip;
            while(*p && s.iSkipCnt<QT_SCHED_MAX_SKIP){
                while(*p==_T(',')||*p==_T(' ')) p++;
                if(!*p) break;
                int iYmd=0;
                while(*p>=_T('0') && *p<=_T('9')){ iYmd=iYmd*10+(*p-_T('0')); p++; }
                if(iYmd>=10101 && iYmd<=99991231) s.aSkip[s.iSkipCnt++]=iYmd;
                else break;                             // 非法段弃余下（自愈）
            }
        }
        TCHAR szDate[32]={0},szTime[16]={0},szEnd[32]={0};
        TCHAR szNote[QT_SCHED_NOTE_MAX*2+2];
        ZeroMemory(szNote,sizeof(szNote));
        ::GetPrivateProfileString(sSec,_T("Date"),_T(""),szDate,32,sPath);
        ::GetPrivateProfileString(sSec,_T("Time"),_T(""),szTime,16,sPath);
        ::GetPrivateProfileString(sSec,_T("EndDate"),_T(""),szEnd,32,sPath);
        ::GetPrivateProfileString(sSec,_T("Note"),_T(""),szNote,QT_SCHED_NOTE_MAX*2+2,sPath);
        int aD[3]={0},aT[2]={0},aE[3]={0};
        if(!QtScParseInts(szDate,3,aD)) continue;                 // 起始日期坏：整条忽略
        QtScParseInts(szTime,2,aT);
        s.iYear=aD[0]; s.iMonth=aD[1]; s.iDay=aD[2];
        s.iHour=aT[0]; s.iMinute=aT[1];
        if(!QtScParseInts(szEnd,3,aE)){ aE[0]=s.iYear; aE[1]=s.iMonth; aE[2]=s.iDay; }
        s.iEndYear=aE[0]; s.iEndMonth=aE[1]; s.iEndDay=aE[2];
        // 钳合法域（坏值回缺省，防脏数据驱动异常）
        if(s.iType<QT_SCHED_EVENT || s.iType>QT_SCHED_COUNTDOWN) s.iType=QT_SCHED_EVENT;
        if(s.iRepeat<QT_RP_NONE || s.iRepeat>QT_RP_CUSTOM) s.iRepeat=QT_RP_NONE;
        if(s.iFreq<QT_FR_DAY || s.iFreq>QT_FR_YEAR) s.iFreq=QT_FR_DAY;
        if(s.iEveryN<1) s.iEveryN=1;
        if(s.iEveryN>999) s.iEveryN=999;
        if(s.iEndKind<QT_END_NEVER || s.iEndKind>QT_END_COUNT) s.iEndKind=QT_END_NEVER;
        if(s.iEndCount<1) s.iEndCount=1;
        if(s.iEndCount>9999) s.iEndCount=9999;
        if(s.iAdvKind<QT_ADV_REMIND || s.iAdvKind>QT_ADV_CUSTOM) s.iAdvKind=QT_ADV_START;
        if(s.iAdvDays<0) s.iAdvDays=0; if(s.iAdvDays>999) s.iAdvDays=999;
        if(s.iAdvHours<0) s.iAdvHours=0; if(s.iAdvHours>999) s.iAdvHours=999;
        if(s.iAdvMins<0) s.iAdvMins=0; if(s.iAdvMins>999) s.iAdvMins=999;
        if(s.iHour<0) s.iHour=0; if(s.iHour>23) s.iHour=23;
        if(s.iMinute<0) s.iMinute=0; if(s.iMinute>59) s.iMinute=59;
        if(!QtSchedIsValidDate(s.iYear,s.iMonth,s.iDay)) continue;
        if(s.iEndKind==QT_END_DATE && !QtSchedIsValidDate(s.iEndYear,s.iEndMonth,s.iEndDay)) s.iEndKind=QT_END_NEVER;
        s.sNote=QtScDecodeNote(szNote);
        m_aItems.Add(s);
        m_aNextTrig.Add((ULONGLONG)0);
    }
    for(int j=0;j<(int)m_aItems.GetSize();j++) RecalcCache(j);
}

// 落盘：Win32 Profile API 直写 exe 同目录 Schedule.ini；首次创建写 UTF-16 LE BOM，
// 使后续写入走 Unicode（中文备注无损）；Count 收缩后残节删除（防旧条目复活）
void CQtScheduleMgr::SaveFile(){
    CString sPath=QtSchedIniPath();
    if(::GetFileAttributes(sPath)==INVALID_FILE_ATTRIBUTES){
        HANDLE hFile=::CreateFile(sPath,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        if(hFile!=INVALID_HANDLE_VALUE){
            BYTE byBom[2]={0xFF,0xFE};
            DWORD dwWritten=0;
            ::WriteFile(hFile,byBom,2,&dwWritten,NULL);
            ::CloseHandle(hFile);
        }
    }
    int iCnt=(int)m_aItems.GetSize();
    int iOld=(int)::GetPrivateProfileInt(_T("Sched"),_T("Count"),0,sPath);
    if(iOld<0) iOld=0;
    if(iOld>QT_SCHED_MAX_ITEMS) iOld=QT_SCHED_MAX_ITEMS;
    QtScWriteInt(sPath,_T("Sched"),_T("Count"),iCnt);
    for(int i=0;i<iCnt;i++){
        CString sSec;
        sSec.Format(_T("Item%d"),i);
        const QT_SCHEDULE& s=m_aItems[i];
        QtScWriteInt(sPath,sSec,_T("Type"),s.iType);
        CString sVal;
        sVal.Format(_T("%04d-%02d-%02d"),s.iYear,s.iMonth,s.iDay);
        ::WritePrivateProfileString(sSec,_T("Date"),sVal,sPath);
        sVal.Format(_T("%02d:%02d"),s.iHour,s.iMinute);
        ::WritePrivateProfileString(sSec,_T("Time"),sVal,sPath);
        QtScWriteInt(sPath,sSec,_T("Repeat"),s.iRepeat);
        QtScWriteInt(sPath,sSec,_T("Freq"),s.iFreq);
        QtScWriteInt(sPath,sSec,_T("N"),s.iEveryN);
        sVal.Format(_T("%u"),(unsigned)s.dwMask);
        ::WritePrivateProfileString(sSec,_T("Mask"),sVal,sPath);
        QtScWriteInt(sPath,sSec,_T("End"),s.iEndKind);
        sVal.Format(_T("%04d-%02d-%02d"),s.iEndYear,s.iEndMonth,s.iEndDay);
        ::WritePrivateProfileString(sSec,_T("EndDate"),sVal,sPath);
        QtScWriteInt(sPath,sSec,_T("Count"),s.iEndCount);
        QtScWriteInt(sPath,sSec,_T("Adv"),s.iAdvKind);
        QtScWriteInt(sPath,sSec,_T("AdvD"),s.iAdvDays);
        QtScWriteInt(sPath,sSec,_T("AdvH"),s.iAdvHours);
        QtScWriteInt(sPath,sSec,_T("AdvM"),s.iAdvMins);
        QtScWriteInt(sPath,sSec,_T("Alarm"),(s.bAlarm)?1:0);
        ::WritePrivateProfileString(sSec,_T("Note"),QtScEncodeNote(s.sNote),sPath);
        if(s.iSkipCnt>0){                              // v1.0.178：例外日逗号串
            CString sSkip;
            for(int k=0;k<s.iSkipCnt;k++){
                if(k>0) sSkip+=_T(",");
                CString sOne;
                sOne.Format(_T("%d"),s.aSkip[k]);
                sSkip+=sOne;
            }
            ::WritePrivateProfileString(sSec,_T("Skip"),sSkip,sPath);
        }else{
            ::WritePrivateProfileString(sSec,_T("Skip"),NULL,sPath);   // 清残键
        }
    }
    for(int j=iCnt;j<iOld;j++){
        CString sSec;
        sSec.Format(_T("Item%d"),j);
        ::WritePrivateProfileString(sSec,NULL,NULL,sPath);        // 删残节
    }
}

QT_SCHEDULE* CQtScheduleMgr::Item(int a_iIdx){
    if(a_iIdx<0 || a_iIdx>=(int)m_aItems.GetSize()) return NULL;
    return &m_aItems[a_iIdx];
}

int CQtScheduleMgr::AddItem(const QT_SCHEDULE& a_s){
    m_aItems.Add(a_s);
    m_aNextTrig.Add((ULONGLONG)0);
    int iIdx=(int)m_aItems.GetSize()-1;
    RecalcCache(iIdx);
    SaveFile();
    return iIdx;
}

BOOL CQtScheduleMgr::UpdateItem(int a_iIdx,const QT_SCHEDULE& a_s){
    if(a_iIdx<0 || a_iIdx>=(int)m_aItems.GetSize()) return FALSE;
    m_aItems[a_iIdx]=a_s;
    RecalcCache(a_iIdx);                                    // 旧参数不再触发（FR-32）
    SaveFile();
    return TRUE;
}

BOOL CQtScheduleMgr::DeleteItem(int a_iIdx){
    if(a_iIdx<0 || a_iIdx>=(int)m_aItems.GetSize()) return FALSE;
    m_aItems.RemoveAt(a_iIdx);
    m_aNextTrig.RemoveAt(a_iIdx);
    SaveFile();
    return TRUE;
}

// v1.0.178 需求6：仅删除本次活动（该日不再发生也不计次，其余活动保留）
static BOOL QtScSkipAdd(QT_SCHEDULE& a_s,int a_iY,int a_iM,int a_iD);   // 前向（实现于重复展开核心区）
BOOL CQtScheduleMgr::DeleteOne(int a_iIdx,int a_iY,int a_iM,int a_iD){
    if(a_iIdx<0 || a_iIdx>=(int)m_aItems.GetSize()) return FALSE;
    if(!QtScSkipAdd(m_aItems[a_iIdx],a_iY,a_iM,a_iD)) return FALSE;
    RecalcCache(a_iIdx);
    SaveFile();
    return TRUE;
}

// v1.0.178 需求6：删除此活动和将来的活动（结束日期改为该日前一天；次数制改为已发生次数）
BOOL CQtScheduleMgr::DeleteFrom(int a_iIdx,int a_iY,int a_iM,int a_iD){
    if(a_iIdx<0 || a_iIdx>=(int)m_aItems.GetSize()) return FALSE;
    QT_SCHEDULE& s=m_aItems[a_iIdx];
    if(!QtSchedIsValidDate(a_iY,a_iM,a_iD)) return FALSE;
    long long llDay=QtSchedAbsDay(a_iY,a_iM,a_iD)-1;     // 前一天
    int iY=0,iM=0,iD=0;
    QtSchedCivilFromAbs(llDay,&iY,&iM,&iD);
    long long llStart=QtSchedAbsDay(s.iYear,s.iMonth,s.iDay);
    if(llDay<llStart) llDay=llStart-1;                 // 目标日≤起始→整天不再发生（起始前一日非法则保持原状由上游拒绝）
    if(llDay<QtSchedAbsDay(1,1,1)){
        return DeleteItem(a_iIdx);                     // 极端兑底：等同全删
    }
    QtSchedCivilFromAbs(llDay,&iY,&iM,&iD);
    s.iEndKind=QT_END_DATE;
    s.iEndYear=iY; s.iEndMonth=iM; s.iEndDay=iD;
    RecalcCache(a_iIdx);
    SaveFile();
    return TRUE;
}

// v1.0.178 需求2：类型+日期范围查询——条目展开在 [from,to] 内至少发生一次即入选（按首发生升序）
void CQtScheduleMgr::QueryItems(int a_iType,int a_iFY,int a_iFM,int a_iFD,int a_iTY,int a_iTM,int a_iTD,
                                CArray<int,int>& a_rIdx,CArray<int,int>* a_pFirstYmd) const {
    a_rIdx.RemoveAll();
    if(a_pFirstYmd) a_pFirstYmd->RemoveAll();
    if(!QtSchedIsValidDate(a_iFY,a_iFM,a_iFD) || !QtSchedIsValidDate(a_iTY,a_iTM,a_iTD)) return;
    ULONGLONG ullFrom=QtSchedPack(a_iFY,a_iFM,a_iFD,0,0);
    ULONGLONG ullTo  =QtSchedPack(a_iTY,a_iTM,a_iTD,23,59);
    if(ullFrom==0 || ullTo==0 || ullTo<ullFrom) return;
    CArray<int,int> aIdx;
    CArray<int,int> aYmd;
    for(int i=0;i<(int)m_aItems.GetSize();i++){
        if(a_iType>=0 && m_aItems[i].iType!=a_iType) continue;
        ULONGLONG ullOcc=NextOccurAfter(m_aItems[i],ullFrom-1);
        if(ullOcc==0 || ullOcc>ullTo) continue;
        int iY=0,iM=0,iD=0,iH=0,iMi=0;
        QtSchedUnpack(ullOcc,&iY,&iM,&iD,&iH,&iMi);
        aIdx.Add(i);
        aYmd.Add(iY*10000+iM*100+iD);
    }
    const int iN=(int)aIdx.GetSize();
    for(int a=1;a<iN;a++){                              // 按首发生 ymd 稳定插入排序
        int iKey=aIdx[a],iKeyY=aYmd[a],b=a-1;
        while(b>=0 && aYmd[b]>iKeyY){ aIdx[b+1]=aIdx[b]; aYmd[b+1]=aYmd[b]; b--; }
        aIdx[b+1]=iKey; aYmd[b+1]=iKeyY;
    }
    for(int c=0;c<iN;c++){
        a_rIdx.Add(aIdx[c]);
        if(a_pFirstYmd) a_pFirstYmd->Add(aYmd[c]);
    }
}

// 发生在该公历日的条目下标（按发生时刻升序；每条每日至多一个实例）
void CQtScheduleMgr::ItemsOnDate(int a_iY,int a_iM,int a_iD,CArray<int,int>& a_rIdx) const {
    a_rIdx.RemoveAll();
    ULONGLONG ullBeg=QtSchedPack(a_iY,a_iM,a_iD,0,0);
    ULONGLONG ullEnd=QtSchedPack(a_iY,a_iM,a_iD,23,59);
    if(ullBeg==0 || ullEnd==0) return;
    CArray<int,int> aIdx;
    CArray<int,int> aMin;
    for(int i=0;i<(int)m_aItems.GetSize();i++){
        ULONGLONG ullAfter=ullBeg-1;
        for(int k=0;k<8;k++){
            ULONGLONG ullOcc=NextOccurAfter(m_aItems[i],ullAfter);
            if(ullOcc==0 || ullOcc>ullEnd) break;
            int iY=0,iM=0,iD=0,iH=0,iMi=0;
            QtSchedUnpack(ullOcc,&iY,&iM,&iD,&iH,&iMi);
            aIdx.Add(i);
            aMin.Add(iH*60+iMi);
            ullAfter=ullOcc;
        }
    }
    int iN=(int)aIdx.GetSize();
    for(int a=1;a<iN;a++){                                  // 插入排序（条目极少）
        int iKey=aIdx[a],iKeyMin=aMin[a],b=a-1;
        while(b>=0 && aMin[b]>iKeyMin){ aIdx[b+1]=aIdx[b]; aMin[b+1]=aMin[b]; b--; }
        aIdx[b+1]=iKey; aMin[b+1]=iKeyMin;
    }
    for(int c=0;c<iN;c++) a_rIdx.Add(aIdx[c]);
}

// ==================== 重复展开核心 ====================

// 例外日命中（v1.0.178「仅删除本次活动」；aSkip 升序但容忍乱序全扫，数量≤64）
static BOOL QtScSkipHas(const QT_SCHEDULE& a_s,int a_iY,int a_iM,int a_iD){
    if(a_s.iSkipCnt<=0) return FALSE;
    const int iYmd=a_iY*10000+a_iM*100+a_iD;
    for(int k=0;k<a_s.iSkipCnt;k++){
        if(a_s.aSkip[k]==iYmd) return TRUE;
    }
    return FALSE;
}

// 例外日追加（升序插入去重；满则忽略返回 FALSE）
static BOOL QtScSkipAdd(QT_SCHEDULE& a_s,int a_iY,int a_iM,int a_iD){
    if(a_s.iSkipCnt>=QT_SCHED_MAX_SKIP) return FALSE;
    const int iYmd=a_iY*10000+a_iM*100+a_iD;
    for(int k=0;k<a_s.iSkipCnt;k++){
        if(a_s.aSkip[k]==iYmd) return TRUE;            // 已在例外中
    }
    int iP=a_s.iSkipCnt;
    while(iP>0 && a_s.aSkip[iP-1]>iYmd){ a_s.aSkip[iP]=a_s.aSkip[iP-1]; iP--; }
    a_s.aSkip[iP]=iYmd;
    a_s.iSkipCnt++;
    return TRUE;
}

// 该日是否产出实例（a_llDay≥起始日由调用方保证）
static BOOL QtScHit(const QT_SCHEDULE& a_s,long long a_llDay,long long a_llStart,int a_iDowStart,long long a_llWeekStart,long long a_llMonthIdxStart){
    const int iN=(a_s.iEveryN<1)?1:a_s.iEveryN;
    int iY=0,iM=0,iD=0;
    switch(a_s.iRepeat){
        case QT_RP_NONE:     return (a_llDay==a_llStart)?TRUE:FALSE;
        case QT_RP_DAILY:    return TRUE;
        case QT_RP_WEEKDAYS:{ int iW=QtSchedDowOfAbs(a_llDay); return (iW>=1 && iW<=5)?TRUE:FALSE; }
        case QT_RP_WEEKLY:   return (QtSchedDowOfAbs(a_llDay)==a_iDowStart)?TRUE:FALSE;
        case QT_RP_WEEKEND:{ int iW=QtSchedDowOfAbs(a_llDay); return (iW==0 || iW==6)?TRUE:FALSE; }
        case QT_RP_MONTHLY:
        case QT_RP_YEARLY:
        case QT_RP_CUSTOM:   QtSchedCivilFromAbs(a_llDay,&iY,&iM,&iD); break;
        default:             return FALSE;
    }
    switch(a_s.iRepeat){
        case QT_RP_MONTHLY:  return (iD==a_s.iDay)?TRUE:FALSE;
        case QT_RP_YEARLY:   return (iM==a_s.iMonth && iD==a_s.iDay)?TRUE:FALSE;
        case QT_RP_CUSTOM:
            switch(a_s.iFreq){
                case QT_FR_DAY:   return (((a_llDay-a_llStart)%iN)==0)?TRUE:FALSE;
                case QT_FR_WEEK:{
                    int iW=QtSchedDowOfAbs(a_llDay);
                    if(!((a_s.dwMask>>iW)&1UL)) return FALSE;
                    return ((((a_llDay-a_llWeekStart)/7)%iN)==0)?TRUE:FALSE;
                }
                case QT_FR_MONTH:{
                    if(iD<1 || iD>31 || !((a_s.dwMask>>(iD-1))&1UL)) return FALSE;
                    return ((((long long)iY*12+iM-a_llMonthIdxStart)%iN)==0)?TRUE:FALSE;
                }
                case QT_FR_YEAR:{
                    if(!((a_s.dwMask>>(iM-1))&1UL) || iD!=a_s.iDay) return FALSE;
                    return (((iY-a_s.iYear)%iN)==0)?TRUE:FALSE;
                }
                default: return FALSE;
            }
        default: return FALSE;
    }
}

// >a_ullAfter 的最早发生时刻（无=0）。逐日推进：结束=次数时须自起始日计数，否则自 a_ullAfter 当日起
//（成本与间隔无关）；落空日期（2 月无 30 日等）自然不命中=跳过不顺延（A4）；结束日期当日及以后不发生（A5）
ULONGLONG CQtScheduleMgr::NextOccurAfter(const QT_SCHEDULE& a_s,ULONGLONG a_ullAfter) const {
    if(!QtSchedIsValidDate(a_s.iYear,a_s.iMonth,a_s.iDay)) return 0;
    const long long llStart=QtSchedAbsDay(a_s.iYear,a_s.iMonth,a_s.iDay);
    long long llFrom=llStart;
    if(a_s.iEndKind!=QT_END_COUNT && a_ullAfter>0){
        int iY=0,iM=0,iD=0,iH=0,iMi=0;
        QtSchedUnpack(a_ullAfter,&iY,&iM,&iD,&iH,&iMi);
        long long llAfterDay=QtSchedAbsDay(iY,iM,iD);
        if(llAfterDay>llFrom) llFrom=llAfterDay;
    }
    long long llEndAbs=0;
    BOOL bHasEnd=FALSE;
    if(a_s.iEndKind==QT_END_DATE && QtSchedIsValidDate(a_s.iEndYear,a_s.iEndMonth,a_s.iEndDay)){
        llEndAbs=QtSchedAbsDay(a_s.iEndYear,a_s.iEndMonth,a_s.iEndDay);
        bHasEnd=TRUE;
    }
    const int iDowStart=QtSchedDowOfAbs(llStart);
    const long long llWeekStart=llStart-iDowStart;                       // 起始周周日
    const long long llMonthIdxStart=(long long)a_s.iYear*12+a_s.iMonth;
    const long long llCap=(a_s.iEndKind==QT_END_COUNT)?400000:40000;     // 步进上限（防脏数据死循环）
    int iCount=0;
    for(long long llDay=llFrom;llDay<llFrom+llCap;llDay++){
        int iY=0,iM=0,iD=0;
        QtSchedCivilFromAbs(llDay,&iY,&iM,&iD);
        if(iY>9999) return 0;
        if(bHasEnd && llDay>=llEndAbs) return 0;                         // A5：结束日期当日及以后不再发生
        if(!QtScHit(a_s,llDay,llStart,iDowStart,llWeekStart,llMonthIdxStart)) continue;
        if(QtScSkipHas(a_s,iY,iM,iD)) continue;                        // v1.0.178：例外日不发生也不计次（仅删除本次活动）
        if(a_s.iEndKind==QT_END_COUNT){
            iCount++;
            if(iCount>a_s.iEndCount) return 0;                           // A5：自起始第 1 次起算
        }
        ULONGLONG ullOcc=QtSchedPack(iY,iM,iD,a_s.iHour,a_s.iMinute);
        if(ullOcc==0) continue;
        if(ullOcc>a_ullAfter) return ullOcc;
    }
    return 0;
}

// 触发缓存=最早满足「发生时刻-提前量 > 当前」的触发时刻（错过的不补，A9）
void CQtScheduleMgr::RecalcCache(int a_iIdx){
    if(a_iIdx<0 || a_iIdx>=(int)m_aItems.GetSize()) return;
    const ULONGLONG ullAdv=(ULONGLONG)QtSchedAdvMinutes(m_aItems[a_iIdx])*s_ullMinute;
    ULONGLONG ullNext=NextOccurAfter(m_aItems[a_iIdx],QtSchedNowPack()+ullAdv);
    m_aNextTrig[a_iIdx]=(ullNext>ullAdv)?(ullNext-ullAdv):0;
}

// 主窗 200ms 拍喂入：到点即触发；缓存先于提醒推进（提醒窗创建期不重入）
void CQtScheduleMgr::Tick(){
    if(!m_bLoaded) return;
    ULONGLONG ullNow=QtSchedNowPack();
    int iN=(int)m_aItems.GetSize();
    for(int i=0;i<iN;i++){
        int iGuard=0;
        while(m_aNextTrig[i]>0 && m_aNextTrig[i]<=ullNow && iGuard<16){
            const ULONGLONG ullAdv=(ULONGLONG)QtSchedAdvMinutes(m_aItems[i])*s_ullMinute;
            ULONGLONG ullOccur=m_aNextTrig[i]+ullAdv;
            ULONGLONG ullNext=NextOccurAfter(m_aItems[i],ullOccur);
            m_aNextTrig[i]=(ullNext>ullAdv)?(ullNext-ullAdv):0;
            Fire(m_aItems[i],ullOccur);
            iGuard++;
        }
    }
}

void CQtScheduleMgr::Fire(const QT_SCHEDULE& a_s,ULONGLONG a_ullOccur){
    QtSchedShowReminder(a_s,a_ullOccur);        // 右下角提醒窗（闹钟由提醒窗按 bAlarm 启停）
}

void CQtScheduleMgr::StopAlarm(){
    QtSchedAlarmStop();
}

// ==================== 闹钟（MCI mp3 循环；失败静默 NFR-9）====================

static LPCTSTR const s_szAlarmAlias=_T("QTSchedAlarm");

static CString QtSchedExeDir(){
    TCHAR szExe[MAX_PATH];
    DWORD dwLen=::GetModuleFileName(NULL,szExe,MAX_PATH);
    if(dwLen<=0 || dwLen>=MAX_PATH) return CString();
    LPTSTR lpszSlash=_tcsrchr(szExe,_T('\\'));
    if(!lpszSlash) return CString();
    *(lpszSlash+1)=_T('\0');
    return CString(szExe);
}

void QtSchedAlarmStart(){
    QtSchedAlarmStop();
    CString sFile=QtSchedExeDir()+CString(QT_SCHED_ALARM_MP3);
    if(sFile.IsEmpty()) return;
    if(::GetFileAttributes(sFile)==INVALID_FILE_ATTRIBUTES) return;   // 缺失：静默降级（AC-25）
    CString sCmd;
    sCmd.Format(_T("open \"%s\" type mpegvideo alias %s"),(LPCTSTR)sFile,s_szAlarmAlias);
    if(::mciSendString(sCmd,NULL,0,NULL)!=0) return;                  // 损坏/无解码器：静默
    sCmd.Format(_T("play %s repeat"),s_szAlarmAlias);
    ::mciSendString(sCmd,NULL,0,NULL);
}

void QtSchedAlarmStop(){
    CString sCmd;
    sCmd.Format(_T("close %s"),s_szAlarmAlias);
    ::mciSendString(sCmd,NULL,0,NULL);
}

// ==================== 提醒窗（右下角 TOPMOST）====================

#define QT_SCHED_REMIND_W       340     // 提醒窗宽（px）
#define QT_SCHED_REMIND_PAD      12     // 内边距
#define QT_SCHED_REMIND_LINE     18     // 行高
#define QT_SCHED_REMIND_TIMER     1     // 自关定时器 id

class CQtSchedRemindWnd;
static CQtSchedRemindWnd* s_pRemind=NULL;   // 单例提醒窗（连触多笔时逐笔顶替，避免叠窗刷屏）

class CQtSchedRemindWnd : public CWnd
{
public:
    CQtSchedRemindWnd();
    virtual ~CQtSchedRemindWnd();
    BOOL Create(const QT_SCHEDULE& a_s,ULONGLONG a_ullOccur);   // 成功后对象自管（PostNcDestroy 自删）
protected:
    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg int  OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message);
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnTimer(UINT_PTR nIDEvent);
    afx_msg void OnDestroy();
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
    afx_msg void OnCloseBtn();
    virtual void PostNcDestroy();
    DECLARE_MESSAGE_MAP()
private:
    void CloseSelf();                     // 停闹钟+销毁
    void PickColors();                    // 随主题配色
    CFont       m_ft;                     // 11pt 正文
    CFont       m_ftBold;                 // 11pt 粗体（首行）
    CButton     m_btnClose;               // 关闭钮
    CBrush      m_brBk;                   // 主题底刷
    CString     m_sTitle;                 // 首行：类型+发生时刻（A12）
    CString     m_sNote;                  // 备注正文
    int         m_iNoteH;                 // 备注绘制高（像素）
    COLORREF    m_crBk, m_crText, m_crTextDim, m_crBorder, m_crAccent;
};

BEGIN_MESSAGE_MAP(CQtSchedRemindWnd, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEACTIVATE()
    ON_WM_LBUTTONDOWN()
    ON_WM_TIMER()
    ON_WM_DESTROY()
    ON_WM_CTLCOLOR()
    ON_BN_CLICKED(IDC_SD_CLOSE, OnCloseBtn)
END_MESSAGE_MAP()

CQtSchedRemindWnd::CQtSchedRemindWnd(){
    m_iNoteH=QT_SCHED_REMIND_LINE;
    m_crBk=m_crText=m_crTextDim=m_crBorder=m_crAccent=RGB(0,0,0);
}

CQtSchedRemindWnd::~CQtSchedRemindWnd(){
    // 常规路径：窗口已销毁（PostNcDestroy 自删前 OnDestroy 已停闹钟）；此处仅防御
    if(GetSafeHwnd()) DestroyWindow();
}

void CQtSchedRemindWnd::PickColors(){
    if(g_eQtTheme==QT_THEME_DARK){
        m_crBk      =RGB(43,46,58);
        m_crText    =RGB(222,226,234);
        m_crTextDim =RGB(139,145,160);
        m_crBorder  =RGB(70,76,92);
        m_crAccent  =RGB(76,150,255);
    }else{
        m_crBk      =RGB(249,250,252);
        m_crText    =RGB(0,0,0);
        m_crTextDim =RGB(130,135,148);
        m_crBorder  =RGB(200,205,215);
        m_crAccent  =RGB(0,120,215);
    }
    if(!m_brBk.GetSafeHandle()) m_brBk.CreateSolidBrush(m_crBk);
}

BOOL CQtSchedRemindWnd::Create(const QT_SCHEDULE& a_s,ULONGLONG a_ullOccur){
    int iY=0,iM=0,iD=0,iH=0,iMi=0;
    QtSchedUnpack(a_ullOccur,&iY,&iM,&iD,&iH,&iMi);
    m_sTitle.Format(_T("%s  %04d-%02d-%02d %02d:%02d"),QtSchedTypeName(a_s.iType),iY,iM,iD,iH,iMi);
    m_sNote=a_s.sNote;
    PickColors();
    // 11pt 字体（界面新代码缺省；字体名取系统消息字体，与月历同源）
    NONCLIENTMETRICS ncm;
    ZeroMemory(&ncm,sizeof(ncm));
    ncm.cbSize=sizeof(ncm);
    ::SystemParametersInfo(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
    CDC dcScr;
    if(!dcScr.CreateDC(_T("DISPLAY"),NULL,NULL,NULL)) return FALSE;
    LOGFONT lf=ncm.lfMessageFont;
    lf.lfHeight=-110;                                    // CreatePointFontIndirect：负值=点数×10（11pt）
    lf.lfWeight=FW_NORMAL;
    m_ft.CreatePointFontIndirect(&lf,&dcScr);
    lf.lfWeight=FW_BOLD;
    m_ftBold.CreatePointFontIndirect(&lf,&dcScr);
    // 备注定尺（最多 6 行；空备注给一行占位）
    const int iTextW=QT_SCHED_REMIND_W-QT_SCHED_REMIND_PAD*2;
    CFont* pOld=dcScr.SelectObject(&m_ft);
    CRect rcMe(0,0,iTextW,0);
    dcScr.DrawText(m_sNote,&rcMe,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
    m_iNoteH=__max(QT_SCHED_REMIND_LINE,__min(rcMe.Height(),QT_SCHED_REMIND_LINE*6));
    dcScr.SelectObject(pOld);
    dcScr.DeleteDC();
    const int iHeight=QT_SCHED_REMIND_PAD+22+6+m_iNoteH+4+18+6+30+QT_SCHED_REMIND_PAD;
    // 右下角（工作区 16px 边距，就近主窗所在显示器）
    CRect rcWork;
    HWND hMain=AfxGetMainWnd()?AfxGetMainWnd()->GetSafeHwnd():NULL;
    HMONITOR hMon=::MonitorFromWindow(hMain,MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    ZeroMemory(&mi,sizeof(mi));
    mi.cbSize=sizeof(mi);
    if(::GetMonitorInfo(hMon,&mi)) rcWork=mi.rcWork;
    else rcWork.SetRect(0,0,::GetSystemMetrics(SM_CXSCREEN),::GetSystemMetrics(SM_CYSCREEN));
    CRect rcFly(rcWork.right-QT_SCHED_REMIND_W-16,rcWork.bottom-iHeight-16,rcWork.right-16,rcWork.bottom-16);
    if(!CreateEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,_T("STATIC"),_T("QTSchedRemind"),
        WS_POPUP|SS_NOTIFY,rcFly,AfxGetMainWnd(),0)) return FALSE;   // SS_NOTIFY：STATIC 默认点击穿透（HTTRANSPARENT），不加则窗体点击关闭失效；owner=主窗，主窗退出随同销毁
    CRect rcBtn(rcFly.Width()-QT_SCHED_REMIND_PAD-72,iHeight-QT_SCHED_REMIND_PAD-26,rcFly.Width()-QT_SCHED_REMIND_PAD,iHeight-QT_SCHED_REMIND_PAD);
    m_btnClose.Create(QtLS(QT_TXT_SCH_REMIND_CLOSE),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,rcBtn,this,IDC_SD_CLOSE);
    m_btnClose.SetFont(&m_ft);
    ShowWindow(SW_SHOWNOACTIVATE);
    SetTimer(QT_SCHED_REMIND_TIMER,QT_SCHED_ALARM_MAX_MS,NULL);     // 60s 兜底自关（A8）
    if(a_s.bAlarm) QtSchedAlarmStart();                              // 循环播放，关窗即停（A8）
    return TRUE;
}

int CQtSchedRemindWnd::OnMouseActivate(CWnd*,UINT,UINT){
    return MA_NOACTIVATE;                                  // 不抢焦点
}

BOOL CQtSchedRemindWnd::OnEraseBkgnd(CDC* pDC){
    CRect rc;
    GetClientRect(&rc);
    pDC->FillSolidRect(rc,m_crBk);
    return TRUE;
}

void CQtSchedRemindWnd::OnPaint(){
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    CPen penB(PS_SOLID,1,m_crBorder);
    CPen* pOldPen=dc.SelectObject(&penB);
    CBrush* pOldBr=(CBrush*)dc.SelectStockObject(NULL_BRUSH);
    dc.Rectangle(rc.left,rc.top,rc.right,rc.bottom);
    dc.SelectObject(pOldBr);
    dc.SelectObject(pOldPen);
    dc.SetBkMode(TRANSPARENT);
    int iY=QT_SCHED_REMIND_PAD;
    CFont* pOld=dc.SelectObject(&m_ftBold);
    dc.SetTextColor(m_crAccent);
    CRect rcT(QT_SCHED_REMIND_PAD,iY,rc.right-QT_SCHED_REMIND_PAD,iY+22);
    dc.DrawText(m_sTitle,&rcT,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    dc.SelectObject(&m_ft);
    dc.SetTextColor(m_crText);
    iY+=22+6;
    CRect rcN(QT_SCHED_REMIND_PAD,iY,rc.right-QT_SCHED_REMIND_PAD,iY+m_iNoteH);
    dc.DrawText(m_sNote,&rcN,DT_LEFT|DT_TOP|DT_WORDBREAK|DT_NOPREFIX|DT_END_ELLIPSIS);
    iY+=m_iNoteH+4;                                        // 提示行（点击窗体任意处关闭）
    dc.SetTextColor(m_crTextDim);
    CRect rcH(QT_SCHED_REMIND_PAD,iY,rc.right-QT_SCHED_REMIND_PAD,iY+18);
    dc.DrawText(QtLS(QT_TXT_SCH_REMIND_HINT),&rcH,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    dc.SelectObject(pOld);
}

HBRUSH CQtSchedRemindWnd::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor){
    HBRUSH hBr=CWnd::OnCtlColor(pDC,pWnd,nCtlColor);
    if(nCtlColor==CTLCOLOR_BTN && pWnd!=NULL && pWnd->GetSafeHwnd()==m_btnClose.GetSafeHwnd()){   // CTLCOLOR_* 值，非 WM_CTLCOLORBTN 消息号
        pDC->SetTextColor(m_crText);
        pDC->SetBkColor(m_crBk);
        return (HBRUSH)m_brBk.GetSafeHandle();
    }
    return hBr;
}

void CQtSchedRemindWnd::OnLButtonDown(UINT, CPoint){
    CloseSelf();                                          // 点击窗体任意处关闭并停闹钟（A8）
}

void CQtSchedRemindWnd::OnCloseBtn(){
    CloseSelf();
}

void CQtSchedRemindWnd::OnTimer(UINT_PTR nIDEvent){
    if(nIDEvent==QT_SCHED_REMIND_TIMER){ CloseSelf(); return; }
    CWnd::OnTimer(nIDEvent);
}

void CQtSchedRemindWnd::OnDestroy(){
    KillTimer(QT_SCHED_REMIND_TIMER);
    QtSchedAlarmStop();                                   // 任何销毁路径均停闹铃
    CWnd::OnDestroy();
}

void CQtSchedRemindWnd::CloseSelf(){
    QtSchedAlarmStop();
    if(GetSafeHwnd()) DestroyWindow();                    // 其后不再触碰成员（PostNcDestroy 已自删）
}

void CQtSchedRemindWnd::PostNcDestroy(){
    if(s_pRemind==this) s_pRemind=NULL;
    delete this;
}

void QtSchedShowReminder(const QT_SCHEDULE& a_s,ULONGLONG a_ullOccur){
    if(s_pRemind){
        if(s_pRemind->GetSafeHwnd()) ::DestroyWindow(s_pRemind->GetSafeHwnd());   // 经 PostNcDestroy 自删
        else { delete s_pRemind; }
        s_pRemind=NULL;
    }
    CQtSchedRemindWnd* pWnd=new CQtSchedRemindWnd();
    s_pRemind=pWnd;
    if(!pWnd->Create(a_s,a_ullOccur)){
        s_pRemind=NULL;
        delete pWnd;                                      // 建窗失败（无 HWND，PostNcDestroy 不触发）
    }
}
