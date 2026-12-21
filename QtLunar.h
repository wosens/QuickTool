#pragma once
// ==================== 农历/节气/历史事件静态表（v1.0.172 2026.12.01）====================
// 月历浮窗日格 Tooltip 数据源：农历（含闰月/生肖/干支，1900-2100 查表法）、二十四节气
//（日级精度，同脚本导出）、历史事件（内置精选，按"月-日"匹配）。
// 数据由 ~temp/gen_qtlunar.py 用 lunar_python 1.4.9 一次性导出，运行期零依赖、不联网。
// 本头文件依赖 ATL/MFC 基础类型（BOOL/LPCTSTR/CString），须在 stdafx.h 之后包含。

struct QT_LUNAR_DATE {
    int  iYear;      // 农历年（以春节为界；干支/生肖按此年取）
    int  iMonth;     // 农历月 1..12
    BOOL bLeap;      // TRUE=闰月
    int  iDay;       // 农历日 1..30
};

#define QT_LUNAR_YEAR_FIRST  1900    // 农历/节气表起始年（含）
#define QT_LUNAR_YEAR_LAST   2100    // 农历/节气表终止年（含）

BOOL     QtLunarLookup(int a_iYear,int a_iMonth,int a_iDay,QT_LUNAR_DATE* a_pOut);   // 公历→农历；表外（范围外或 1900 春节前）返回 FALSE，a_pOut 不动
CString  QtLunarYearGanZhi(int a_iLunarYear);                  // 年干支（如 丙午）
LPCTSTR  QtLunarYearShengXiao(int a_iLunarYear);               // 年生肖（如 马）
CString  QtLunarMonthName(int a_iMonth,BOOL a_bLeap);          // 月名（正月 / 闰六月）
LPCTSTR  QtLunarDayName(int a_iDay);                           // 日名（初一..三十；越界返回空串）
int      QtSolarTermLookup(int a_iYear,int a_iMonth,int a_iDay);   // 节气序号 0..23（公历年内序：小寒=0 … 冬至=23），非节气日/表外 -1
LPCTSTR  QtSolarTermName(int a_iIdx);                          // 节气名（越界返回空串）
int      QtCalEventCount(int a_iMonth,int a_iDay);             // 当月-日历史事件条数
BOOL     QtCalEventAt(int a_iMonth,int a_iDay,int a_iIndex,CString& a_sOut,int& a_riYear);   // 取第 a_iIndex 条（0 基）；a_riYear=0 表示无年份
CString  QtCalDayTipText(int a_iYear,int a_iMonth,int a_iDay); // 日格 Tooltip 全文（多行，\n 分隔；表外段自动省略）
LPCTSTR  QtLunarFestivalName(int a_iLunarMonth,BOOL a_bLeap,int a_iLunarDay,int a_iSolarMonth,int a_iSolarDay,int a_iSolarYear);   // v1.0.182 日格小字：农历/公历节日名（无则空串；除夕=腊月三十+小月廿九按公历次日反查精确判定）
