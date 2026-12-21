// ==================== Jump List「最近打开」读取/上报模块（纯 Win32，无 MFC 依赖）v1.0.158 ====================
// 背景：任务栏右键应用图标看到的「最近/频繁」条目，系统落盘于
//   %APPDATA%\Microsoft\Windows\Recent\AutomaticDestinations\<AppID哈希>.automaticDestinations-ms
//   %APPDATA%\Microsoft\Windows\Recent\CustomDestinations\<AppID哈希>.customDestinations-ms
// 文件名哈希 = 反射 CRC-64（初值 0xFFFFFFFFFFFFFFFF，多项式 0x92C64265D32139A4），
// 输入 = 大写化后的 UTF-16LE 字节串：显式 AppUserModelID 直接取串；无显式 ID 的应用取
// exe 全路径（KNOWNFOLDER 前缀按运行位姿归一成 {GUID} 形式，如 System32→{1AC14E77-...}）。
// 本算法已用本机真实数据校准：{1AC14E77-...}\NOTEPAD.EXE→9b9cdc69c1c24e2b、
// MICROSOFT.INTERNETEXPLORER.DEFAULT→28c8b86deab549a1、VISUALSTUDIO.E51FDB16→b0723c464a63412e。
// 数据格式参考 libyal《Jump lists format》与 plaso automatic_destinations 解析器：
// DestList 流头部 32B + 定长条目（v1=114B/v2v3v4=130B 定长段）+ path_size*2 路径（v2 尾随 4B）。

#pragma once

#include <windows.h>
#include <string>
#include <vector>

// 本程序显式 AppUserModelID（InitInstance 须在任何窗口创建前设置；任务栏分组与
// SHAddToRecentDocs 上报的 Jump List 归属都以它为键）
extern const wchar_t QT_JUMP_SELF_APPID[];

// Jump List 条目
struct QT_JUMP_ITEM {
    std::wstring sPath;       // 显示路径（启动器型自定义条目=参数内工程路径，其余=目标文件/目录完整路径）
    std::wstring sTarget;     // v1.0.158 LNK 目标（启动器型=宿主 exe；普通文档条目与 sPath 相同、自动记录为空）
    std::wstring sArgs;       // v1.0.158 启动参数（启动器型非空时打开=ShellExecute(sTarget, sArgs)，与任务栏点击同语义）
    std::wstring sCategory;   // 来源类别（自动记录=空串；自定义=应用写入的分类名；已知分类=frequent/recent/tasks）
    FILETIME     ftOpen;      // 打开时间（DestList last_modification_time；自定义条目无时间为 0）
    BOOL         bPinned;     // 是否固定（DestList pin_status > 0）
};

// AppUserModelID 串 → 64 位哈希（跳表文件名的小写十六进制）
ULONGLONG QtJumpAppIdHash(const std::wstring& a_sId);

// 由显式 AppID 读自动+自定义跳表条目（自动在前，同源内按打开时间倒序）
BOOL QtJumpReadByAppId(const std::wstring& a_sAppId, std::vector<QT_JUMP_ITEM>& a_aItems);

// 由 exe 全路径读（KNOWNFOLDER 归一产生多候选哈希，逐个探测已存在的跳表文件）
BOOL QtJumpReadByExePath(const std::wstring& a_sExe, std::vector<QT_JUMP_ITEM>& a_aItems);

// v1.0.157 第④级「目录域相关回退」（QtJumpReadByDomain）v1.0.158 已移除：本机实测其采纳了
// 文件管理器类宿主的 1193 条全盘目录条目、与任务栏右键所显示工程条目完全不符；修复自定义
// 跳表解析缺陷后该级已无存在价值，另由下方第③级半目标精确匹配覆盖启动器型宿主。

// v1.0.158 第③级半：目标精确匹配回退——启动器型宿主（MPlatform_QT.exe/AutoCode 插件框架等
// 经 ICustomDestinationList 写入「目标=自身 exe+工程参数」的自定义分类条目）无显式 AppID 可读、
// 路径哈希也无落盘时，扫描 Recent 两目录（修改时间倒序限量+原始字节预筛 exe 全路径串），取
// 「条目 LNK 目标==该 exe」条目最多的落盘文件，返回其全部条目（含其他目标条目）
BOOL QtJumpReadByTargetExe(const std::wstring& a_sExe, std::vector<QT_JUMP_ITEM>& a_aItems);

// 组合入口：优先目标主窗跨进程读显式 AppID（a_hMain 可 NULL），失败回退 exe 路径哈希定位
BOOL QtJumpReadByProcess(HWND a_hMain, const std::wstring& a_sExeFallback, std::vector<QT_JUMP_ITEM>& a_aItems);

// 跨进程读目标主窗显式 AppUserModelID（PKEY_AppUserModel_ID；无显式 ID 返回 FALSE）
BOOL QtJumpGetWindowAppId(HWND a_hWnd, std::wstring& a_rsAppId);

// 经开始菜单/桌面快捷方式反查显式 AppUserModelID（快捷方式目标==exe 时其属性存储里的
// AppUserModel_ID 即任务栏分组/跳表归属键；SetCurrentProcessExplicitAppUserModelID 类
// 应用（如 VS2022）主窗属性读不到，此路兜底）
BOOL QtJumpResolveAppIdByShortcut(const std::wstring& a_sExe, std::wstring& a_rsAppId);

// 取目标进程主窗（可见、无属主、非工具窗、非伪装层；按 z 序取第一个）
HWND QtJumpFindMainWindow(DWORD a_dwPid);

// 本程序打开文档上报：SHAddToRecentDocs(SHARD_APPIDINFO, QT_JUMP_SELF_APPID)
// （exe/.lnk 与不存在的路径静默跳过；系统关闭最近记录跟踪时为无害空操作）
void QtJumpReportSelf(const std::wstring& a_sPath);
