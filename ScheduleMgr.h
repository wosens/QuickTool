#pragma once

// ==================== 月历日程/提醒（v1.0.174 任务8335b546）====================
// 日程数据层 + 到点触发 + 闹钟 + 提醒窗（纯 MFC，无 .rc 模板依赖，Win32/x64 公共区）。
//  ① QT_SCHEDULE：编辑窗七区块字段容器（类型/提醒时间/重复/结束重复/提醒提前量/闹钟/备注）；
//  ② CQtScheduleMgr（单例 g_theSched）：exe 同目录 Schedule.ini 便携持久化（禁注册表/%AppData%）、
//     重复展开（八规则+自定义四级）×结束条件×提前量→下一触发时刻缓存，主窗 200ms 拍喂 Tick（无忙等）；
//  ③ 闹钟 mp3：exe 同目录 sound\alarm.mp3（MCI mpegvideo repeat 循环；提醒窗关闭即停、60s 兜底自停；
//     缺失/损坏静默降级不崩溃，NFR-9）；
//  ④ 提醒窗：右下角 TOPMOST 小窗（类型+发生时刻+备注+关闭钮）。
// 验收基线口径（intake §8-A，用户确认即固化）：A2 新建缺省=所点日格日期+当前时刻；A3 每 N 天 1~999；
//  A4 落空日期跳过不顺延；A5 次数自起始第 1 次起算、结束日期当日及以后不再发生；A6 提醒/开始时均=准点；
//  A8 循环播放、关窗或 60s 自停、文件名 sound\alarm.mp3；A9 错过的提醒不补。

#include <afxwin.h>

// 日程类型（FR-13 四选一）
enum QT_SCHED_TYPE {
    QT_SCHED_EVENT      = 0,   // 日程
    QT_SCHED_BIRTHDAY   = 1,   // 生日
    QT_SCHED_ANNIV      = 2,   // 纪念日
    QT_SCHED_COUNTDOWN  = 3,   // 倒数日
};

// 重复规则（FR-16 八选一）
enum QT_SCHED_REPEAT {
    QT_RP_NONE     = 0,   // 不重复
    QT_RP_DAILY    = 1,   // 每天
    QT_RP_WEEKDAYS = 2,   // 周一到周五
    QT_RP_WEEKLY   = 3,   // 每周（起始日同星期）
    QT_RP_WEEKEND  = 4,   // 周末
    QT_RP_MONTHLY  = 5,   // 每月（起始日同几号）
    QT_RP_YEARLY   = 6,   // 每年（起始日月日）
    QT_RP_CUSTOM   = 7,   // 自定义（频率+第二级）
};

// 自定义频率（FR-17 四选一）
enum QT_SCHED_FREQ {
    QT_FR_DAY   = 0,   // 天：每 N 天
    QT_FR_WEEK  = 1,   // 周：选周几（多选位掩码）
    QT_FR_MONTH = 2,   // 月：选几号（多选 1-31）
    QT_FR_YEAR  = 3,   // 年：选月份（多选 1-12），几号取起始日
};

// 结束重复（FR-19 三选一）
enum QT_SCHED_END {
    QT_END_NEVER = 0,   // 永不重复
    QT_END_DATE  = 1,   // 时间（结束日期当日及以后不再发生，A5）
    QT_END_COUNT = 2,   // 次数（自起始第 1 次起算，A5）
};

// 提醒提前量（FR-20 十一选一；提醒/开始时均=准点，A6）
enum QT_SCHED_ADV {
    QT_ADV_REMIND = 0,   // 提醒（准点）
    QT_ADV_START  = 1,   // 开始时（准点）
    QT_ADV_5M     = 2,
    QT_ADV_10M    = 3,
    QT_ADV_15M    = 4,
    QT_ADV_30M    = 5,
    QT_ADV_1H     = 6,
    QT_ADV_1D     = 7,
    QT_ADV_2D     = 8,
    QT_ADV_1W     = 9,
    QT_ADV_CUSTOM = 10,  // 自定义（天/时/分）
};

// 一条日程（七区块全集，FR-27 持久化字段覆盖）
#define QT_SCHED_MAX_SKIP      64      // 「仅删除本次活动」例外日上限（v1.0.178；须先于 struct 声明）
struct QT_SCHEDULE {
    int     iYear,iMonth,iDay;      // 提醒时间-日期（重复展开基准）
    int     iHour,iMinute;          // 提醒时间-时刻
    int     iType;                  // QT_SCHED_TYPE
    int     iRepeat;                // QT_SCHED_REPEAT
    int     iFreq;                  // QT_SCHED_FREQ（iRepeat==QT_RP_CUSTOM 有效）
    int     iEveryN;                // 自定义间隔 N（天/周/月/年；1..999；界面仅「天」暴露）
    DWORD   dwMask;                 // 第二级多选位掩码（周：bit(dow)=周日起 0..6；月：bit(日-1)；年：bit(月-1)）
    int     iEndKind;               // QT_SCHED_END
    int     iEndYear,iEndMonth,iEndDay;   // 结束日期（iEndKind==QT_END_DATE）
    int     iEndCount;              // 次数（iEndKind==QT_END_COUNT）
    int     iAdvKind;               // QT_SCHED_ADV
    int     iAdvDays,iAdvHours,iAdvMins;  // 自定义提前量
    BOOL    bAlarm;                 // 闹钟提醒（到点播放 mp3）
    CString sNote;                  // 备注（≤500 Unicode 字符，FR-22）
    int     iSkipCnt;               // 「仅删除本次活动」例外日数（yyyymmdd，v1.0.178）
    int     aSkip[QT_SCHED_MAX_SKIP];   // 例外日（升序存入；展开时跳过）

    QT_SCHEDULE(){
        Reset(2000,1,1,9,0);
    }
    // 复位为缺省口径（A11 预选「日程」；提醒=开始时准点；不重复；永不结束；闹钟关）
    void Reset(int a_iY,int a_iM,int a_iD,int a_iH,int a_iMi){
        iYear=a_iY; iMonth=a_iM; iDay=a_iD; iHour=a_iH; iMinute=a_iMi;
        iType=QT_SCHED_EVENT; iRepeat=QT_RP_NONE; iFreq=QT_FR_DAY; iEveryN=1; dwMask=0;
        iEndKind=QT_END_NEVER; iEndYear=a_iY; iEndMonth=a_iM; iEndDay=a_iD; iEndCount=1;
        iAdvKind=QT_ADV_START; iAdvDays=0; iAdvHours=0; iAdvMins=0;
        bAlarm=FALSE; sNote.Empty();
        iSkipCnt=0;
        for(int k=0;k<QT_SCHED_MAX_SKIP;k++) aSkip[k]=0;
    }
};

#define QT_SCHED_NOTE_MAX      500     // 备注字符上限（FR-22）
#define QT_SCHED_FILE          _T("Schedule.ini")          // exe 同目录数据文件（A10 独立 ini）
#define QT_SCHED_ALARM_MP3     _T("sound\\alarm.mp3")      // 闹钟音频（exe 同目录 sound\，A8）
#define QT_SCHED_ALARM_MAX_MS  60000   // 闹钟/提醒窗最长自显时长（60s 兜底自停，A8）
#define QT_SCHED_MAX_ITEMS     5000    // 条目上限（防脏数据 Count 巨值）

// ---- 编辑窗/提醒窗控件 ID（运行期动态建窗，不占 .rc；避开 _APS_NEXT_* 与命令号段）----
#define IDC_SD_CLOSE           11180   // 提醒窗「关闭」钮
#define IDC_SD_TYPE_FIRST      11001   // 类型单选 4（11001..11004）
#define IDC_SD_DTP_DATE        11010   // 提醒时间-日期选择器
#define IDC_SD_DTP_TIME        11011   // 提醒时间-时间选择器
#define IDC_SD_RP_FIRST        11020   // 重复单选 8（11020..11027）
#define IDC_SD_FREQ_FIRST      11030   // 频率单选 4（11030..11033）
#define IDC_SD_EVERYN          11040   // 每 N 天：N 输入
#define IDC_SD_WD_FIRST        11050   // 周几复选 7（11050..11056，周日起）
#define IDC_SD_MD_FIRST        11060   // 几号复选 31（11060..11090）
#define IDC_SD_MO_FIRST        11100   // 月份复选 12（11100..11111）
#define IDC_SD_END_FIRST       11120   // 结束重复单选 3（11120..11122）
#define IDC_SD_DTP_END         11130   // 结束日期选择器
#define IDC_SD_ENDCOUNT        11131   // 重复次数输入
#define IDC_SD_ADV_FIRST       11140   // 提醒设置单选 11（11140..11150）
#define IDC_SD_ADVD            11160   // 自定义提前量：天
#define IDC_SD_ADVH            11161   // 自定义提前量：小时
#define IDC_SD_ADVM            11162   // 自定义提前量：分钟
#define IDC_SD_ALARM           11170   // 闹钟提醒复选
#define IDC_SD_NOTE            11171   // 备注多行输入
#define IDC_SD_SUMMARY         11172   // 摘要只读多行（v1.0.175 需求6）
#define QT_SD_CMD_ADD         1       // 月历日格右键菜单命令：添加日程
#define QT_SD_CMD_EDIT        2       // 修改日程
#define QT_SD_CMD_DEL         3       // 删除日程（v1.0.178 已从日格菜单移除，仅列表右键在用语义）
#define QT_SD_CMD_VIEW        4       // 查看日程（弹日程管理窗，v1.0.178）
#define QT_SD_CMD_PICK      100       // 当日多条时子菜单选目标：100+i=修改第 i 条，200+i=删除第 i 条

// ---- 日历/时刻辅助（ScheduleDlg.cpp 复用；时间为「本地墙钟」100ns 值，即 SystemTimeToFileTime(本地字段)）----
BOOL       QtSchedIsValidDate(int a_iY,int a_iM,int a_iD);
long long  QtSchedAbsDay(int a_iY,int a_iM,int a_iD);              // 公历→绝对日（v1.0.178 管理窗公开）
void       QtSchedCivilFromAbs(long long a_llAbs,int* a_piY,int* a_piM,int* a_piD);   // 绝对日→公历（公开）
int        QtSchedDowOfAbs(long long a_llAbs);                     // 绝对日→星期 0=周日（公开）
int        QtSchedDaysInMonth(int a_iY,int a_iM);
int        QtSchedDayOfWeek(int a_iY,int a_iM,int a_iD);      // 0=周日..6=周六
void       QtSchedNow(int* a_piY,int* a_piM,int* a_piD,int* a_piH,int* a_piMi);
ULONGLONG  QtSchedPack(int a_iY,int a_iM,int a_iD,int a_iH,int a_iMi);   // 年月日时分→本地 100ns（无效 0）
void       QtSchedUnpack(ULONGLONG a_ull,int* a_piY,int* a_piM,int* a_piD,int* a_piH,int* a_piMi);
ULONGLONG  QtSchedNowPack();                                    // 当前本地墙钟 100ns
int        QtSchedAdvMinutes(const QT_SCHEDULE& a_s);           // 提前量→分钟（提醒/开始时=0，A6）
LPCTSTR    QtSchedTypeName(int a_iType);                        // 类型名（双语，随 g_eQtLang）

// 日程管理器（全局单例 g_theSched；无窗口依赖）
class CQtScheduleMgr
{
public:
    CQtScheduleMgr();

    // ---- 数据/持久化 ----
    void LoadFile();                                    // 读 Schedule.ini（坏行忽略自愈 NFR-9；错过的提醒不补 A9）
    void SaveFile();                                    // 全量重建 [Sched]/[Item*] 落盘（UTF-16 BOM ini，中文备注无损）
    int  Count() const { return (int)m_aItems.GetSize(); }
    QT_SCHEDULE* Item(int a_iIdx);                      // 取条目（越界 NULL）
    int  AddItem(const QT_SCHEDULE& a_s);               // 追加（返回下标；重算触发缓存并落盘）
    BOOL UpdateItem(int a_iIdx,const QT_SCHEDULE& a_s); // 修改（旧参数不再触发，FR-32）
    BOOL DeleteItem(int a_iIdx);                        // 删除（该日程不再触发，FR-32）
    BOOL DeleteOne(int a_iIdx,int a_iY,int a_iM,int a_iD);   // 仅删除本次活动：加例外日（该日不再发生，v1.0.178）
    BOOL DeleteFrom(int a_iIdx,int a_iY,int a_iM,int a_iD);  // 删除此活动和将来：结束日期改为该日前一天（v1.0.178）
    void ItemsOnDate(int a_iY,int a_iM,int a_iD,CArray<int,int>& a_rIdx) const;   // 发生在该日的条目下标（按发生时刻升序）
    // 范围查询（v1.0.178 日程管理窗）：iType=-1 全部；返回命中条目下标+范围内首发生日（按首发生升序）
    void QueryItems(int a_iType,int a_iFY,int a_iFM,int a_iFD,int a_iTY,int a_iTM,int a_iTD,
                    CArray<int,int>& a_rIdx,CArray<int,int>* a_pFirstYmd) const;

    // ---- 触发（主窗 200ms 拍喂入）----
    void Tick();                                        // 到点检查：触发时刻≤当前即提醒（每条每拍一次 O(1) 比较，NFR-7）
    void StopAlarm();                                   // 停闹钟（退出兜底）

private:
    CQtScheduleMgr(const CQtScheduleMgr&);
    CQtScheduleMgr& operator=(const CQtScheduleMgr&);

    ULONGLONG NextOccurAfter(const QT_SCHEDULE& a_s,ULONGLONG a_ullAfter) const;   // >a_ullAfter 的最早发生时刻（无=0）
    void Fire(const QT_SCHEDULE& a_s,ULONGLONG a_ullOccur);   // 提醒（右下角提醒窗+按需闹钟）
    void RecalcCache(int a_iIdx);                       // 重算单条下一触发时刻缓存

    CArray<QT_SCHEDULE,const QT_SCHEDULE&> m_aItems;   // 全部日程
    CArray<ULONGLONG,ULONGLONG> m_aNextTrig;    // 各条下一触发时刻（=发生时刻-提前量；0=无）
    BOOL   m_bLoaded;                           // 已读盘（防 Tick 先于 Load 空跑）
};

extern CQtScheduleMgr g_theSched;                // 全局单实例（ScheduleMgr.cpp 定义）

// 闹钟播放/停止（提醒窗与 manager 共用；失败静默，NFR-9）
void QtSchedAlarmStart();
void QtSchedAlarmStop();

// 提醒窗（右下角 TOPMOST 小窗：类型+发生时刻+备注+关闭钮；点击窗体/关闭钮/60s 自关并停闹钟）
void QtSchedShowReminder(const QT_SCHEDULE& a_s,ULONGLONG a_ullOccur);
