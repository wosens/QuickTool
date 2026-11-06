# QuickTool Project Coding Rules

## GUI / 窗口测试纪律（2026-11-01 用户指令：测试窗口不得裸弹用户桌面）

- **自建测试夹具（多实例分组/停靠/贴边类，如 TGrp.exe）窗口创建后必须立即自隐藏**：
  `ShowWindow(SW_HIDE)`，或 `SetWindowPos` 移到离屏坐标 + `WS_EX_TOOLWINDOW`，
  或 `SetLayeredWindowAttributes(alpha=1)`——夹具验证的是枚举/分组逻辑，
  不需要肉眼可见的窗口。
- **禁止依赖运行方沙箱兑底**：AutoCode 沙箱在实例升级/重启间隙存在收纳盲区
  （2026-11-01 00:19 TGrp×4 实测裸弹）；夹具自隐藏是唯一可靠手段。
- 若必须验证可见窗口行为（贴边唤出/TOPMOST 抢占），先在回复中告知用户将要
  弹窗及预计时长，测试完立即关闭；或经 AutoCode `sandbox launch` 拉起收纳。
- 截图验证用离屏截图（PrintWindow/BitBlt），不要把窗口显示出来再截屏。

## Naming Conventions (Hungarian Notation + CamelCase)

- **Local variables**: Type prefix (lowercase) + PascalCase
  - `int iAge`, `string sName`, `bool bEnabled`, `float fScore`, `double dValue`
  - `HWND hWnd`, `DWORD dwFlags`, `LPCTSTR lpszText`, `BYTE byData`
- **Global variables**: `g_` prefix + Hungarian prefix
  - `int g_iInstanceCount`, `string g_sAppName`
- **Class member variables**: `m_` prefix + Hungarian prefix
  - `int m_iAge`, `string m_sName`
- **Function parameters**: `a_` prefix + Hungarian prefix
  - `int a_iCount`, `string a_sFileName`
- **Static member variables**: `s_` prefix + Hungarian prefix
  - `int s_iRefCount`, `string s_sClassName`
- **Arrays**: `a` prefix (lowercase) + PascalCase
  - `vector<int> aItemList`, `int aAge[10]`
- **Class names**: `C` prefix + PascalCase
  - `class CQuickToolDlg`, `class CMyDocument`

## Format

- **Brace style (K&R)**: Opening brace on the same line as the control statement
  ```cpp
  if (condition) {
      DoSomething();
  } else {
      DoOther();
  }

  void CMyClass::MyMethod() {
      // body
  }
  ```
