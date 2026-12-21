<p align="center">
  <img src="docs/img/banner.png" alt="闪现 QuickTool">
</p>

<p align="center">
  <img alt="License" src="https://img.shields.io/badge/License-MIT-blue.svg">
  <img alt="Platform" src="https://img.shields.io/badge/Platform-Windows%2010%20%7C%2011-0078D6.svg">
  <img alt="Language" src="https://img.shields.io/badge/C%2B%2B%20%7C%20MFC-00599C.svg">
  <img alt="Version" src="https://img.shields.io/badge/Version-v1.0.212-8957e5.svg">
  <img alt="Portable" src="https://img.shields.io/badge/%E4%BE%BF%E6%90%BA%E5%BC%8F-%E9%9B%B6%E6%B3%A8%E5%86%8C%E6%AE%8B%E7%95%99-2ea043.svg">
</p>

**QuickTool（产品名「闪现」）** 是一款贴边而生的 Windows 桌面快速启动器：**一个窗口，几乎完整替代任务栏与开始菜单**——目录树 + 图标分组双引擎管理快捷方式，任务栏式窗口列表管理运行中的窗口，底部系统区带收纳托盘镜像 / 音量 / 无线 / 时钟月历与日程提醒，「快速窗口」一次搜索直达全机程序。主窗贴到屏幕边缘即收缩为一条 6 像素把手，鼠标轻碰立刻「闪现」；完全便携，零注册表残留。

> A Windows desktop launcher that docks to your screen edge. Organize shortcuts in a drag-and-drop directory tree and icon groups, manage running windows like a taskbar, mirror the system tray with volume / Wi-Fi / clock flyouts with a lunar calendar and schedule reminders, and search-launch any app from the Quick Window. Fully portable, zero registry footprint.

<p align="center">
  <img src="docs/img/hero.png" alt="快速窗口 + 贴边主窗（暗色主题，实机截图）">
</p>

---

## ✨ 功能特性

### 🚀 快速窗口（搜索启动器）

主窗底部「开始槽」唤出的新开始菜单：搜索框即时过滤桌面程序、UWP 应用、控制面板项与系统设置词条（如「卸载」「蓝牙」「画笔」），↑↓ 选择、回车启动；搜索池覆盖自建快捷方式（树目录全深度 + 树内 .exe/.bat/.cmd/.scf/.url 直启白名单，与目标相同的多个快捷方式自动合并显示名）、开始菜单、UWP、控制面板、设置、最近使用六大数据源并跨源去重；搜索期自动切换整行列表并支持滚动，列表右键可打开目标所在位置 / 复制路径 / 删除单条 / 清空历史；搜索池后台线程构建、空闲期静默重建，首开即显不卡界面；程序区自动记录最近使用的程序（30 条，快速窗口启动与全工程各启动入口统一埋点），底部固定「控制面板 / 设置 / 注销 / 关机」四枚磁贴，磁贴右键可删除单条或清空历史。

<table>
<tr>
<td><img src="docs/img/quick-window.png" alt="快速窗口：最近使用 + 固定磁贴"></td>
<td><img src="docs/img/quick-search.png" alt="快速窗口：搜索过滤"></td>
</tr>
<tr>
<td align="center"><sub>默认视图：最近使用程序 + 四枚固定磁贴</sub></td>
<td align="center"><sub>输入「记事」即时过滤，跨源去重后精确命中</sub></td>
</tr>
</table>

### 🧭 任务栏管理（窗口列表）

目录树下方的运行窗口列表就是你的新任务栏：**单击激活窗口、再点最小化**（不激活本窗）；同一程序多窗口自动折叠成组；右键「最近打开」子菜单直接列出**该进程最近打开的文件**（与任务栏右键应用图标同源的 Jump List 数据，按时间倒序，>20 条收进完整列表窗；图标区与目录树右键同样内置该子菜单）；新窗口按进程名 + 标题双键自动插入合适位置，手动拖动排序后顺序固化不再自动变化（右键「自动排序」随时重置）；拖出列表直接生成快捷方式；另有关闭 / 运行新实例 / 折叠展开 / 打开程序位置 / 复制路径 / 自动排序 / Recent 文档；分隔条可拖动调高，也可一键折叠。

### 📟 系统区带（主窗底部）

开始槽 + **系统托盘图标实时镜像**（点击行为与真托盘一致，新版 / 老式托盘契约自动分路；图标超单行自动换两行，悬停高亮并显示与系统托盘相同的 Tooltip；权限受限时引导提权重启）+ 溢出钮展开收起图标 + 电源 / 无线网 / 扬声器三联（x64：热点列表直连、音量滑块静音、右键直达系统设置）+ 两行时钟（单击弹月历浮窗，右键直达显示桌面 / 任务管理器 / 日期时间 / 时区设置，并可添加 / 查看日程）。

### 🗓️ 月历日程与提醒

单击时钟弹出当月月历浮窗：日格双行显示公历与农历（闰月 / 生肖干支 / 节气 / 节日自动择优），悬停 Tooltip 详见农历、二十四节气与当天历史事件（1900-2100 离线查表，零联网）；有安排的日期左上角红字计数。日格或时钟右键「添加日程」打开编辑窗，七区块完整建模：类型四选（日程 / 生日 / 纪念日 / 倒数日）、提醒时间、重复规则八种（每天 / 工作日 / 每周 / 周末 / 每月 / 每年 / 自定义每 N 天·周几·几号·月份）、结束条件（永不 / 日期 / 次数）、提醒提前量（准点至提前一周，可自定义天 / 时 / 分）、闹钟、备注，底部实时预览触发摘要。到点右下角弹出置顶提醒窗（错过的提醒不补发），勾选闹钟则循环播放 `sound\alarm.mp3`（可自行替换），关窗或 60 秒自动停止。「查看日程」打开日程管理窗：按类型与起止日期过滤，前一天 / 今天 / 后一天 / 本周 / 本月等范围快跳，表头点击排序，行右键增删改、双击编辑；删除重复日程时三选一——仅删本次 / 此活动和将来 / 所有。

### 🌲 树形分类 + ⚡ 高频图标区，四路拖放互通

从资源管理器把 exe / 文件夹 / 快捷方式直接拖进主窗口，自动转换为快捷方式（`.lnk`，自动以目标所在目录填充「起始位置」）并按目录归类；树控件左侧的图标区是常用程序坞——拖入即存到 exe 同目录 `Icons\`（保持原图标、去掉「快捷方式」小箭头），**单击启动并把目标窗口强制置前**（专治「进程在、窗口不弹」）；组内 / 跨组 / 树 ↔ 图标区四处拖放互通（图标拖到树为复制语义，落点名取目标程序文件名），拖条改组高，右键删除 / 改名 / 打开位置 / 复制路径。

### 📌 贴边闪现

主窗贴到屏幕左 / 右缘即收缩为一条 **6 像素「边条把手」**，不占桌面；鼠标靠近把手，主窗无闪烁唤出（临时置前、不抢焦点，点别处自然让开）；前台独占全屏时自动让位、退出全屏自动恢复；后台窗口闪烁时把手亮起图标，点击直达切换。

<p align="center">
  <img src="docs/img/edge-dock.svg" alt="贴边闪现：收缩、唤出、闪烁直达">
</p>

### 🌍 双语 + 亮暗双主题

简体中文 / English 一键切换，亮 / 暗主题即时换肤，全部持久化。全自绘 borderless 界面：自绘渐变标题条、四边四角拖拽缩放、自绘「关于」窗 / 开始菜单 / 托盘区 / 窗口列表，风格统一。

<table>
<tr>
<td><img src="docs/img/main-dark.png" alt="暗色主题主窗"></td>
<td><img src="docs/img/main-light.png" alt="亮色主题主窗"></td>
</tr>
<tr>
<td align="center"><sub>暗色主题（贴右缘常驻）</sub></td>
<td align="center"><sub>亮色主题</sub></td>
</tr>
</table>

### 📦 完全便携

全部运行数据都在 exe 同目录（`Config.ini`、`QuickPos.ini`、`Schedule.ini`、`Icons\*.lnk`、`Help.txt` / `Help_en.txt`），不写 AppData；全程序唯一注册表触点是「设置」页的**开机自启**开关（HKCU Run，可关）；单实例互斥体防双开，二启即激活旧实例自退；低于中等完整性级别时引导提权重启。

## 🚀 使用方法

1. 编译得到 `QuickTool.exe`（见下节），放入任意目录运行，首次运行自动生成默认配置；
2. 标题栏「功能 → 管理目录」添加你关心的文件夹，其内容以目录树展示；或直接从资源管理器把常用程序 / 文件夹拖进主窗（自动建快捷方式归类）；最高频的程序拖到左侧图标区作为一键入口；
3. 把主窗拖到屏幕左 / 右缘试试贴边收缩——鼠标靠近边条即唤出，鼠标离开自动折叠（延时可在设置页调整，默认 500ms）；
4. 底部系统区带当任务栏用：开始槽唤出快速窗口搜索启动程序，托盘镜像 / 音量 / 无线网 / 时钟月历即点即用，时钟或月历日格右键即可安排日程提醒；目录树下方的窗口列表管理运行中的窗口（点击激活 / 再点最小化 / 右键「最近打开」直达该程序最近文件）。

## 🛠️ 从源码构建

| 项 | 说明 |
|---|---|
| IDE | Visual Studio 2015 及以上，打开 `QuickTool.sln`（Win32 = v140 工具集，Release\|x64 = v143，目标平台版本 8.1） |
| 语言 / 框架 | C++ / MFC（Unicode、动态链接 MFC，运行需 Visual C++ 运行库） |
| 输出 | `Execute\QuickTool.exe`（Release 输出目录 = `Execute\`，与便携配置同目录） |
| 命令行 | `msbuild QuickTool.sln /p:Configuration=Release /p:Platform=x64` |

> ⚠️ **外部依赖（clone 后必看）**：本工程引用**不在本仓库内**的 Sun 标准类库（`SunBase.h`、`CIniFile`、`CItemList` 等实用类），`.vcxproj` 以相对路径引用其头文件与源码**直接编入 exe**。直接 clone 编译会报找不到头文件——需先取得该类库放到相同相对位置，或自行修改 `.vcxproj` 中的引用路径。

> 📝 **编码提示**：源码为 GBK 与 UTF-8（BOM）混合编码，资源文件为 UTF-16 LE；修改时请保持各文件原有编码，勿整文件转码。

## 🧩 架构

```mermaid
flowchart TB
    APP["CQuickToolApp<br/>单实例互斥体 · AppUserModelID"] --> DLG["CQuickToolDlg 主对话框（核心）<br/>贴边状态机 · Shell 钩子 · 四路拖放 · 双语双主题"]
    DLG --> TREE["CMyTreeCtrl<br/>目录树（惰性加载 / 节点级差分刷新）"]
    DLG --> ICONS["CMyIconListCtrl 图标分组<br/>Icons 组目录 = 事实源"]
    DLG --> WNDL["CMyWndListCtrl 窗口列表<br/>点击激活 / 多实例折叠"]
    DLG --> SYS["CSysAreaWnd 系统区带<br/>开始槽 · 托盘镜像 · 三联 · 时钟月历"]
    DLG --> EDGE["CEdgeBarWnd 边条把手<br/>WM_APP+301 唤出 · +312 闪烁直达"]
    SYS --> SM["CStartMenuWnd 快速窗口<br/>搜索 / 瓦片 / PIN"]
    SM --> CAT["CQtAppCatalog 程序目录<br/>六源搜索池 · 跨源去重 · RecordLaunch"]
    SYS --> CAL["CCalFlyoutWnd 月历浮窗<br/>公历+农历双行 · 日程红字 · 右键日程"]
    CAL --> SCH["CQtScheduleMgr 日程<br/>Schedule.ini · 提醒窗 / 闹钟 / 管理窗"]
    CAL --> LUN["QtLunar 农历查表<br/>1900-2100 · 节气 · 节日"]
    WNDL --> JMP["JumpListReader<br/>Jump List 最近文件解析 + 自身上报"]
    DLG --> INI["CIniFile 便携配置<br/>Config.ini / QuickPos.ini"]
    style DLG fill:#1f6feb,color:#fff,stroke:#1f6feb
    style SM fill:#238636,color:#fff,stroke:#238636
    style CAT fill:#238636,color:#fff,stroke:#238636
    style CAT fill:#238636,color:#fff,stroke:#238636
    style SCH fill:#d29922,color:#000,stroke:#d29922
    style LUN fill:#8957e5,color:#fff,stroke:#8957e5
    style EDGE fill:#8957e5,color:#fff,stroke:#8957e5
    style JMP fill:#8957e5,color:#fff,stroke:#8957e5
```

## 📁 项目结构

```
QuickTool/
├── QuickTool.sln / QuickTool.vcxproj(.filters)   工程文件
├── QuickTool.cpp / .h                            应用入口 CQuickToolApp（单实例 / AppUserModelID）
├── QuickToolDlg.cpp / .h                         主对话框：树 / 图标区 / 窗口列表 / 拖放 / 关于窗（核心）
├── stdafx.h / .cpp                               预编译头、应用名「闪现」/ 版本常量、双语与主题框架
├── SysAreaWnd.cpp / .h                           底部系统区带 CSysAreaWnd（开始槽 / 托盘镜像 / 三联 / 时钟月历）
├── StartMenuWnd.cpp / .h                         快速窗口弹出窗 CStartMenuWnd（搜索 / 瓦片 / PIN）
├── StartCatalog.cpp / .h                         程序目录数据层 CQtAppCatalog（搜索池 / 最近程序 / 激活分发）
├── JumpListReader.cpp / .h                       Jump List 最近文件读取 + 自身最近文件上报（纯 Win32 独立编译）
├── QtLunar.cpp / .h                              农历 / 二十四节气 / 节日查表（1900-2100，月历数据源）
├── ScheduleMgr.cpp / .h                          日程数据层 CQtScheduleMgr（Schedule.ini · 重复展开 · 到点提醒 + 闹钟）
├── ScheduleDlg.cpp / .h                          日程编辑窗 CQtScheduleDlg（类型 / 重复 / 结束 / 提前量 / 闹钟 / 备注）
├── SchedMgrDlg.cpp / .h                          日程管理窗 CQtSchedMgrDlg（过滤 / 排序 / 增删改 / 删除三选一）
├── EdgeBarWnd.cpp / .h                           贴边收缩边条 CEdgeBarWnd（含闪烁图标条）
├── CAutoStick.cpp / .h                           窗口位置持久化 CAutoStick（QuickPos.ini）
├── DlgSettings.cpp / .h                          设置页（开机自启 / 自动折叠延时）
├── DlgPathManage.cpp / .h                        目录管理对话框
├── DlgInputBox.cpp / .h                          通用输入框
├── TrayIcon.cpp / .h                             托盘图标封装（保留未启用）
├── BrowseForFolder.cpp / .h                      文件夹选择框封装
├── resource.h / QuickTool.rc                     资源 ID 与资源脚本
├── res\ / icon\                                  图标资源（icon\quicktool.ico 为应用图标）
├── docs\img\                                     README 配图（横幅 / 实机截图 / 示意图）
├── readme.txt                                    版本号（首行）+ 完整改动日志
└── readme.md                                     本文件（GitHub 展示页）
```

## ⚙️ 便携配置

配置全部在 exe 同目录，`UTF-8` 文本；可在程序退出后直接编辑（运行中的外部修改会被回写覆盖）：

| 文件 / 节 | 键 | 说明 |
|---|---|---|
| `Config.ini` `[General]` | `Lang` / `Theme` | 界面语言（0 中文 / 1 English）、主题（0 亮 / 1 暗） |
| | `EdgeShrinkDelay` | 贴边唤出后鼠标离开自动折叠延时（毫秒，200~10000，默认 500） |
| | `WndListHeight` / `WndListCollapsed` | 窗口列表高度 / 折叠态 |
| | `[Path1..N]` | 目录树挂载的文件夹列表 |
| `Config.ini` `[IconBar]` | `GroupCount` / `GroupDir*` | 图标分组定义（**图标事实源 = `Icons\组目录\` 下的 `.lnk`**） |
| `Config.ini` `[RecentApps]` | — | 快速窗口「最近使用」程序（30 条，防抖落盘） |
| `Config.ini` `[WndList]` | `Order*` | 窗口列表稳定序（拖拽排序的记忆） |
| `QuickPos.ini` | — | 主窗 / 快速窗口 / 日程编辑窗 / 日程管理窗位置尺寸持久化 |
| `Schedule.ini` | `[Sched]` / `[Item*]` | 月历日程数据（类型 / 重复规则 / 结束条件 / 提前量 / 闹钟 / 备注；UTF-16 BOM，坏行自动忽略自愈） |

## 📜 版本历史

完整改动日志见 [`readme.txt`](readme.txt)（首行为当前版本号，v 主.次.编译）。

## 📄 许可证

[MIT](LICENSE) © wosens
