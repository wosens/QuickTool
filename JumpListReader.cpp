// ==================== Jump List「最近打开」读取/上报模块实现 v1.0.150 ====================
// 纯 Win32 实现（不经预编译头，vcxproj 内 Per-File NotUsing），MFC 调用方仅经宽字符串接口交互。
// 调用线程须已 CoInitialize（QuickTool 主线程由 AfxOleInit 初始化，满足）。

#include "JumpListReader.h"

#include <shlobj.h>        // SHAddToRecentDocs/SHARDAPPIDINFO/IShellLink/SHGetKnownFolderPath
#include <propsys.h>       // IPropertyStore
#include <propkey.h>       // PKEY_AppUserModel_ID
#include <shlwapi.h>       // SHCreateMemStream
#include <dwmapi.h>        // DWMWA_CLOAKED（主窗识别剔除伪装窗）
#include <algorithm>       // std::stable_sort

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "user32.lib")

const wchar_t QT_JUMP_SELF_APPID[] = L"Wosens.QuickTool";   // v1.0.150

// ==================== 内部工具 ====================

// ASCII 大写化（与系统对 AppID 串的处理一致；非 ASCII 字符保持原样）
static wchar_t QtJumpUpper(wchar_t a_wch) {
    if (a_wch >= L'a' && a_wch <= L'z') return (wchar_t)(a_wch - L'a' + L'A');
    return a_wch;
}

static std::wstring QtJumpUpperStr(const std::wstring& a_sIn) {
    std::wstring sOut = a_sIn;
    for (size_t i = 0; i < sOut.size(); i++) sOut[i] = QtJumpUpper(sOut[i]);
    return sOut;
}

// 小写比较（前缀/路径匹配用，不依赖 locale）
static int QtJumpLowerCmp(wchar_t a_wch) {
    if (a_wch >= L'A' && a_wch <= L'Z') return (int)(a_wch - L'A' + L'a');
    return (int)a_wch;
}

static BOOL QtJumpIEqual(const wchar_t* a_pwLeft, const wchar_t* a_pwRight, size_t a_nChars) {
    for (size_t i = 0; i < a_nChars; i++) {
        if (QtJumpLowerCmp(a_pwLeft[i]) != QtJumpLowerCmp(a_pwRight[i])) return FALSE;
    }
    return TRUE;
}

// 反射 CRC-64（初值全 F，多项式 0x92C64265D32139A4），输入=大写化 UTF-16LE 字节序
ULONGLONG QtJumpAppIdHash(const std::wstring& a_sId) {
    ULONGLONG hHash = 0xFFFFFFFFFFFFFFFFULL;
    const ULONGLONG hPoly = 0x92C64265D32139A4ULL;
    std::wstring sUpper = QtJumpUpperStr(a_sId);
    const unsigned char* pByte = (const unsigned char*)sUpper.c_str();
    size_t nBytes = sUpper.size() * sizeof(wchar_t);
    for (size_t i = 0; i < nBytes; i++) {
        hHash ^= pByte[i];
        for (int j = 0; j < 8; j++) {
            hHash = (hHash >> 1) ^ ((hHash & 1) ? hPoly : 0ULL);
        }
    }
    return hHash;
}

// ==================== KNOWNFOLDER 路径归一（隐式 AppID 哈希输入） ====================

// 参与归一的已知目录：运行位姿相关（x64 进程 System32/ProgramFiles 语义；x86 进程经
// WOW64 重定向自动指向 SysWOW64/Program Files (x86)，SHGetKnownFolderPath 自洽）
struct QT_KNOWN_FOLDER_MAP { const KNOWNFOLDERID* pfid; };

static BOOL QtJumpNormalizePath(const std::wstring& a_sPath, std::vector<std::wstring>& a_aOut) {
    a_aOut.clear();
    std::wstring sUpper = QtJumpUpperStr(a_sPath);
    a_aOut.push_back(sUpper);                        // 候选 1：字面全路径大写
    const KNOWNFOLDERID aFids[] = {
        FOLDERID_System, FOLDERID_SystemX86, FOLDERID_Windows,
        FOLDERID_ProgramFiles, FOLDERID_ProgramFilesX86,
        FOLDERID_ProgramFilesCommon, FOLDERID_ProgramFilesCommonX86,
        FOLDERID_Profile, FOLDERID_LocalAppData, FOLDERID_RoamingAppData,
        FOLDERID_LocalAppDataLow
    };
    wchar_t szGuid[64] = {0};
    for (int i = 0; i < (int)(sizeof(aFids) / sizeof(aFids[0])); i++) {
        PWSTR pwszFolder = NULL;
        if (FAILED(::SHGetKnownFolderPath(aFids[i], 0, NULL, &pwszFolder)) || !pwszFolder) continue;
        std::wstring sFolder = pwszFolder;
        ::CoTaskMemFree(pwszFolder);
        size_t nLen = sFolder.size();
        if (nLen == 0 || a_sPath.size() <= nLen) continue;
        if (!QtJumpIEqual(a_sPath.c_str(), sFolder.c_str(), nLen)) continue;
        wchar_t wchNext = a_sPath[nLen];
        if (wchNext != L'\\' && wchNext != L'/') continue;   // 仅整段前缀命中（防 Program Files 命中 Program Files (x86)）
        if (::StringFromGUID2(aFids[i], szGuid, 64) <= 0) continue;
        std::wstring sNorm = szGuid;                 // StringFromGUID2 输出形如 {1AC14E77-02E7-...} 大写
        sNorm += L"\\" + a_sPath.substr(nLen + 1);
        sNorm = QtJumpUpperStr(sNorm);
        BOOL bDup = FALSE;
        for (size_t j = 0; j < a_aOut.size(); j++) {
            if (a_aOut[j] == sNorm) { bDup = TRUE; break; }
        }
        if (!bDup) a_aOut.push_back(sNorm);          // 候选 2+：{GUID}\剩余路径 大写
    }
    return TRUE;
}

// ==================== 跳表文件定位与读取 ====================

// AppID 哈希 → Recent 目录落盘文件全路径（a_bAuto=自动目的地，否则自定义目的地）
static BOOL QtJumpDestFilePath(ULONGLONG a_hHash, BOOL a_bAuto, std::wstring& a_rsPath) {
    wchar_t szAppData[MAX_PATH] = {0};
    if (::GetEnvironmentVariableW(L"APPDATA", szAppData, MAX_PATH) <= 0) return FALSE;
    wchar_t szName[MAX_PATH * 2] = {0};                  // 全路径远超 MAX_PATH 不可截断（80 定长曾致静默找不到文件）
    _snwprintf_s(szName, MAX_PATH * 2, _TRUNCATE, L"%s\\Microsoft\\Windows\\Recent\\%sDestinations\\%016I64x.%sDestinations-ms",
        szAppData, a_bAuto ? L"Automatic" : L"Custom", a_hHash, a_bAuto ? L"automatic" : L"custom");
    a_rsPath = szName;
    return TRUE;
}

// 整读文件（读失败/超 32MB 拒绝，防异常巨型文件拖垮解析）
static BOOL QtJumpReadWholeFile(const std::wstring& a_sPath, std::vector<unsigned char>& a_aData) {
    a_aData.clear();
    HANDLE hFile = ::CreateFileW(a_sPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return FALSE;
    BOOL bOk = FALSE;
    LARGE_INTEGER liSize = {0};
    if (::GetFileSizeEx(hFile, &liSize) && liSize.QuadPart > 0 && liSize.QuadPart <= 32 * 1024 * 1024) {
        size_t nSize = (size_t)liSize.QuadPart;
        a_aData.resize(nSize);
        DWORD dwRead = 0;
        bOk = ::ReadFile(hFile, &a_aData[0], (DWORD)nSize, &dwRead, NULL) && dwRead == nSize;
    }
    ::CloseHandle(hFile);
    if (!bOk) a_aData.clear();
    return bOk;
}

// 内存中一段 LNK（SHELTLINK）取目标路径（IShellLink + IPersistStream；COM 已初始化前提）
static BOOL QtJumpLnkTargetFromBytes(const unsigned char* a_pData, unsigned int a_uLen, std::wstring& a_rsTarget) {
    a_rsTarget.clear();
    if (!a_pData || a_uLen < 0x4C) return FALSE;
    IShellLinkW* psl = NULL;
    if (FAILED(::CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&psl))) || !psl) return FALSE;
    BOOL bOk = FALSE;
    IPersistStream* pps = NULL;
    if (SUCCEEDED(psl->QueryInterface(IID_PPV_ARGS(&pps))) && pps) {
        IStream* pstm = ::SHCreateMemStream(a_pData, a_uLen);
        if (pstm) {
            if (SUCCEEDED(pps->Load(pstm))) {
                wchar_t szPath[MAX_PATH * 2] = {0};
                if (SUCCEEDED(psl->GetPath(szPath, MAX_PATH * 2, NULL, 0)) && szPath[0]) {
                    a_rsTarget = szPath;
                    bOk = TRUE;
                } else {
                    PIDLIST_ABSOLUTE pidl = NULL;        // 无本地路径串的 LNK 回退 IDList 解析
                    if (SUCCEEDED(psl->GetIDList(&pidl)) && pidl) {
                        if (::SHGetPathFromIDListW(pidl, szPath) && szPath[0]) {
                            a_rsTarget = szPath;
                            bOk = TRUE;
                        }
                        ::ILFree(pidl);
                    }
                }
            }
            pstm->Release();
        }
        pps->Release();
    }
    psl->Release();
    return bOk && !a_rsTarget.empty();
}

// AutomaticDestinations：复合文档 DestList 流解析（v1/v2/v3/v4 布局，含边界防御）
static BOOL QtJumpParseAutoDest(const std::wstring& a_sFile, std::vector<QT_JUMP_ITEM>& a_aItems) {
    IStorage* pStg = NULL;
    HRESULT hr = ::StgOpenStorage(a_sFile.c_str(), NULL, STGM_READ | STGM_SHARE_DENY_WRITE, NULL, 0, &pStg);
    if (FAILED(hr) || !pStg) return FALSE;
    BOOL bOk = FALSE;
    IStream* pstm = NULL;
    hr = pStg->OpenStream(L"DestList", NULL, STGM_READ | STGM_SHARE_EXCLUSIVE, 0, &pstm);
    if (SUCCEEDED(hr) && pstm) {
        STATSTG stg = {0};
        LARGE_INTEGER liZero = {0};
        if (SUCCEEDED(pstm->Stat(&stg, STATFLAG_NONAME)) && stg.cbSize.QuadPart >= 32 && stg.cbSize.QuadPart <= 64 * 1024 * 1024) {
            std::vector<unsigned char> aData((size_t)stg.cbSize.QuadPart);
            if (SUCCEEDED(pstm->Seek(liZero, STREAM_SEEK_SET, NULL)) &&
                SUCCEEDED(pstm->Read(&aData[0], (ULONG)aData.size(), NULL))) {
                const unsigned char* p = &aData[0];
                unsigned int uSize = (unsigned int)aData.size();
                unsigned int uVer = *(const unsigned int*)(p);
                unsigned int uCnt = *(const unsigned int*)(p + 4);
                if ((uVer >= 1 && uVer <= 4) && uCnt <= 4096) {
                    unsigned int uFixed = (uVer == 1) ? 114 : 130;   // 定长段（v2 起多 16B 未知段）
                    unsigned int uOff = 32;
                    bOk = TRUE;                                      // 头合法即视为解析成立（空列表也成立）
                    for (unsigned int k = 0; k < uCnt && uOff + uFixed + 2 <= uSize; k++) {
                        const unsigned char* pEntry = p + uOff;
                        unsigned int uPathUnits = *(const unsigned short*)(pEntry + uFixed - 2);
                        if (uPathUnits > 1024) break;                // 异常条目防越界，宁缺勿崩
                        if (uOff + uFixed + uPathUnits * 2 + (uVer == 1 ? 0 : 4) > uSize) break;
                        QT_JUMP_ITEM it;
                        ULONGLONG ft64 = *(const ULONGLONG*)(pEntry + 100);
                        it.ftOpen.dwLowDateTime = (DWORD)(ft64 & 0xFFFFFFFFULL);
                        it.ftOpen.dwHighDateTime = (DWORD)(ft64 >> 32);
                        int iPin = *(const int*)(pEntry + 108);
                        it.bPinned = (iPin > 0) ? TRUE : FALSE;
                        const wchar_t* pwsz = (const wchar_t*)(pEntry + uFixed);
                        unsigned int uEnd = uPathUnits;
                        while (uEnd > 0 && pwsz[uEnd - 1] == L'\0') uEnd--;   // 去尾零
                        it.sPath.assign(pwsz, uEnd);
                        if (!it.sPath.empty()) a_aItems.push_back(it);
                        uOff += uFixed + uPathUnits * 2 + (uVer == 1 ? 0 : 4);
                    }
                }
            }
        }
        pstm->Release();
    }
    // DestList 缺失/残缺回退：逐编号流按 LNK 解析（保证老系统/异形文件仍有产出）
    if (!bOk) {
        IEnumSTATSTG* pEnum = NULL;
        if (SUCCEEDED(pStg->EnumElements(0, NULL, 0, &pEnum)) && pEnum) {
            STATSTG rgEl[1] = {0};
            ULONG uFetched = 0;
            while (pEnum->Next(1, rgEl, &uFetched) == S_OK && uFetched == 1) {
                bool bHexName = true;
                if (rgEl[0].pwcsName && wcslen(rgEl[0].pwcsName) <= 8) {
                    for (const wchar_t* q = rgEl[0].pwcsName; *q; q++) {
                        if (!((*q >= L'0' && *q <= L'9') || (*q >= L'a' && *q <= L'f'))) { bHexName = false; break; }
                    }
                } else {
                    bHexName = false;
                }
                if (bHexName && rgEl[0].cbSize.QuadPart > 0x4C && rgEl[0].cbSize.QuadPart <= 1024 * 1024) {
                    IStream* pLnk = NULL;
                    if (SUCCEEDED(pStg->OpenStream(rgEl[0].pwcsName, NULL, STGM_READ | STGM_SHARE_EXCLUSIVE, 0, &pLnk)) && pLnk) {
                        std::vector<unsigned char> aLnk((size_t)rgEl[0].cbSize.QuadPart);
                        LARGE_INTEGER liZero = {0};
                        ULONG uGot = 0;
                        if (SUCCEEDED(pLnk->Seek(liZero, STREAM_SEEK_SET, NULL)) && SUCCEEDED(pLnk->Read(&aLnk[0], (ULONG)aLnk.size(), &uGot)) && uGot == aLnk.size()) {
                            QT_JUMP_ITEM it;
                            it.ftOpen = rgEl[0].mtime;           // 编号流修改时间≈打开时间
                            if (QtJumpLnkTargetFromBytes(&aLnk[0], (unsigned int)aLnk.size(), it.sPath)) a_aItems.push_back(it);
                        }
                        pLnk->Release();
                    }
                }
                if (rgEl[0].pwcsName) ::CoTaskMemFree(rgEl[0].pwcsName);
                ZeroMemory(&rgEl[0], sizeof(rgEl[0]));
            }
            pEnum->Release();
            bOk = !a_aItems.empty();
        }
    }
    pStg->Release();
    return bOk;
}

// CustomDestinations：原始顺序格式（头 12B + 分类 + 0xBABFFBAB 尾标；条目=16B CLSID+完整 LNK）
static BOOL QtJumpParseCustomDest(const std::wstring& a_sFile, std::vector<QT_JUMP_ITEM>& a_aItems) {
    std::vector<unsigned char> aData;
    if (!QtJumpReadWholeFile(a_sFile, aData) || aData.size() < 12) return FALSE;
    const unsigned char* p = &aData[0];
    unsigned int uSize = (unsigned int)aData.size();
    unsigned int uOff = 12;
    unsigned int uCats = *(const unsigned int*)(p + 4);
    if (uCats > 256) return FALSE;
    unsigned char aLnkClsid[16] = {0x01, 0x14, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46};
    BOOL bOk = FALSE;
    for (unsigned int c = 0; c < uCats && uOff + 4 <= uSize; c++) {
        unsigned int uType = *(const unsigned int*)(p + uOff);
        uOff += 4;
        std::wstring sCat;
        unsigned int uEntries = 0;
        if (uType == 0) {                                    // 自定义分类：名称+条目
            if (uOff + 2 > uSize) break;
            unsigned short uChars = *(const unsigned short*)(p + uOff);
            uOff += 2;
            if (uOff + uChars * 2 + 4 > uSize) break;
            sCat.assign((const wchar_t*)(p + uOff), uChars);
            uOff += uChars * 2;
            uEntries = *(const unsigned int*)(p + uOff);
            uOff += 4;
        } else if (uType == 1) {                             // 已知分类（1=频繁 2=最近）：仅标识无条目
            if (uOff + 4 > uSize) break;
            unsigned int uId = *(const unsigned int*)(p + uOff);
            uOff += 4;
            sCat = (uId == 1) ? L"frequent" : (uId == 2) ? L"recent" : L"tasks";
            uEntries = 0;
        } else if (uType == 2) {                             // 任务列表：仅条目
            if (uOff + 4 > uSize) break;
            uEntries = *(const unsigned int*)(p + uOff);
            uOff += 4;
        } else {
            break;                                           // 未知类型：结构失配，收手
        }
        if (uEntries > 256) break;
        for (unsigned int k = 0; k < uEntries && uOff + 20 <= uSize; k++) {
            if (memcmp(p + uOff, aLnkClsid, 16) != 0) { uOff = uSize; break; }   // 非 LNK 条目：放弃余下
            uOff += 16;
            // 手工步进 SHELTLINK 定长/变长段求 LNK 结尾（文件内 LNK 尺寸字段不可信）
            unsigned int uBeg = uOff;
            unsigned int uCur = uOff + 0x4C;
            BOOL bWalk = FALSE;
            if (uCur + 4 <= uSize) {
                unsigned int uFlags = *(const unsigned int*)(p + uBeg + 0x14);
                if (uFlags & 0x01) {                         // HasTargetIDList
                    if (uCur + 2 > uSize) { uCur = uSize; }
                    else { uCur += 2 + *(const unsigned short*)(p + uCur); }
                }
                if ((uFlags & 0x02) && uCur + 4 <= uSize) {  // HasLinkInfo
                    uCur += 4 + *(const unsigned int*)(p + uCur);
                }
                static const unsigned int aStrFlags[5] = {0x02, 0x04, 0x08, 0x10, 0x20};   // 名字/相对路径/工作目录/参数/图标
                for (int s = 0; s < 5 && uCur + 2 <= uSize; s++) {
                    if (!(uFlags & aStrFlags[s])) continue;
                    unsigned short uUnits = *(const unsigned short*)(p + uCur);
                    uCur += 2 + uUnits * ((uFlags & 0x80) ? 2 : 1);   //IsUnicode 串宽差
                }
                while (uCur + 4 <= uSize) {                  // 附加数据块序列（0x00000000 终止）
                    unsigned int uBlk = *(const unsigned int*)(p + uCur);
                    if (uBlk < 4) { uCur += 4; break; }
                    uCur += uBlk;
                }
                bWalk = (uCur > uBeg + 0x4C && uCur >= uOff && uCur <= uSize);
            }
            if (bWalk) {
                QT_JUMP_ITEM it;
                it.sCategory = sCat;
                if (QtJumpLnkTargetFromBytes(p + uBeg, uCur - uBeg, it.sPath)) {
                    a_aItems.push_back(it);
                    bOk = TRUE;
                }
            }
            uOff = bWalk ? uCur : uSize;
        }
        if (uOff + 4 > uSize || *(const unsigned int*)(p + uOff) != 0xBABFFBABU) break;   // 尾标失配：止
        uOff += 4;
    }
    return bOk;
}

// ==================== 对外读取入口 ====================

static BOOL QtJumpReadByHash(ULONGLONG a_hHash, std::vector<QT_JUMP_ITEM>& a_aItems) {
    std::vector<QT_JUMP_ITEM> aAuto;
    std::vector<QT_JUMP_ITEM> aCustom;
    std::wstring sFile;
    if (QtJumpDestFilePath(a_hHash, TRUE, sFile) && QtJumpParseAutoDest(sFile, aAuto)) {
        for (size_t i = 0; i < aAuto.size(); i++) a_aItems.push_back(aAuto[i]);
    }
    if (QtJumpDestFilePath(a_hHash, FALSE, sFile) && QtJumpParseCustomDest(sFile, aCustom)) {
        for (size_t i = 0; i < aCustom.size(); i++) a_aItems.push_back(aCustom[i]);
    }
    return !a_aItems.empty();
}

BOOL QtJumpReadByAppId(const std::wstring& a_sAppId, std::vector<QT_JUMP_ITEM>& a_aItems) {
    a_aItems.clear();
    if (a_sAppId.empty()) return FALSE;
    if (!QtJumpReadByHash(QtJumpAppIdHash(a_sAppId), a_aItems)) return FALSE;
    // 时间倒序（自定义条目无时间天然沉底；稳定排序保持同刻条目原有次序）
    std::stable_sort(a_aItems.begin(), a_aItems.end(),
        [](const QT_JUMP_ITEM& a, const QT_JUMP_ITEM& b) {
            return ::CompareFileTime(&a.ftOpen, &b.ftOpen) > 0;
        });
    return TRUE;
}

BOOL QtJumpReadByExePath(const std::wstring& a_sExe, std::vector<QT_JUMP_ITEM>& a_aItems) {
    a_aItems.clear();
    if (a_sExe.empty()) return FALSE;
    std::vector<std::wstring> aCand;
    QtJumpNormalizePath(a_sExe, aCand);
    for (size_t i = 0; i < aCand.size(); i++) {
        if (QtJumpReadByHash(QtJumpAppIdHash(aCand[i]), a_aItems)) {
            std::stable_sort(a_aItems.begin(), a_aItems.end(),
                [](const QT_JUMP_ITEM& a, const QT_JUMP_ITEM& b) {
                    return ::CompareFileTime(&a.ftOpen, &b.ftOpen) > 0;
                });
            return TRUE;
        }
    }
    return FALSE;
}

BOOL QtJumpGetWindowAppId(HWND a_hWnd, std::wstring& a_rsAppId) {
    a_rsAppId.clear();
    if (!a_hWnd || !::IsWindow(a_hWnd)) return FALSE;
    IPropertyStore* pps = NULL;
    if (FAILED(::SHGetPropertyStoreForWindow(a_hWnd, IID_PPV_ARGS(&pps))) || !pps) return FALSE;
    BOOL bOk = FALSE;
    PROPVARIANT pv;
    ::PropVariantInit(&pv);
    if (SUCCEEDED(pps->GetValue(PKEY_AppUserModel_ID, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) {
        a_rsAppId = pv.pwszVal;
        bOk = !a_rsAppId.empty();
    }
    ::PropVariantClear(&pv);
    pps->Release();
    return bOk;
}

// 主窗枚举回调：可见+无属主+非工具窗；伪装（cloaked）窗降级候选（UWP 宿主常 cloaked）
struct QT_MAINWNDCONTEXT {
    DWORD dwPid;
    HWND  hBest;
    HWND  hCloaked;
};

static BOOL CALLBACK QtJumpMainWndEnumProc(HWND a_hWnd, LPARAM a_lParam) {
    QT_MAINWNDCONTEXT* pCtx = (QT_MAINWNDCONTEXT*)a_lParam;
    DWORD dwPid = 0;
    ::GetWindowThreadProcessId(a_hWnd, &dwPid);
    if (dwPid != pCtx->dwPid) return TRUE;
    if (!::IsWindowVisible(a_hWnd)) return TRUE;
    if (::GetWindow(a_hWnd, GW_OWNER) != NULL) return TRUE;
    if (::GetWindowLongPtrW(a_hWnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    BOOL bCloaked = FALSE;
    unsigned int uCloak = 0;
    if (SUCCEEDED(::DwmGetWindowAttribute(a_hWnd, DWMWA_CLOAKED, &uCloak, sizeof(uCloak))) && uCloak != 0) bCloaked = TRUE;
    if (bCloaked) {
        if (!pCtx->hCloaked) pCtx->hCloaked = a_hWnd;
    } else {
        pCtx->hBest = a_hWnd;
        return FALSE;                                        // z 序第一个真主窗即停
    }
    return TRUE;
}

HWND QtJumpFindMainWindow(DWORD a_dwPid) {
    if (a_dwPid == 0) return NULL;
    QT_MAINWNDCONTEXT ctx;
    ctx.dwPid = a_dwPid;
    ctx.hBest = NULL;
    ctx.hCloaked = NULL;
    ::EnumWindows(QtJumpMainWndEnumProc, (LPARAM)&ctx);
    return ctx.hBest ? ctx.hBest : ctx.hCloaked;
}

// ==================== 快捷方式反查显式 AppID ====================

// 递归枚举目录下 .lnk（含预算封顶，防超大目录树拖垮右键响应）
static void QtJumpCollectLnks(const std::wstring& a_sDir, std::vector<std::wstring>& a_aLnks, int& a_iBudget) {
    if (a_iBudget <= 0) return;
    std::wstring sDir = a_sDir;
    if (!sDir.empty() && sDir.back() != L'\\') sDir += L"\\";
    WIN32_FIND_DATAW wfd;
    HANDLE hFind = ::FindFirstFileW((sDir + L"*").c_str(), &wfd);
    if (hFind == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(wfd.cFileName, L".") == 0 || wcscmp(wfd.cFileName, L"..") == 0) continue;
        if (wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            QtJumpCollectLnks(sDir + wfd.cFileName, a_aLnks, a_iBudget);
        } else {
            size_t nLen = wcslen(wfd.cFileName);
            if (nLen > 4 && _wcsicmp(wfd.cFileName + nLen - 4, L".lnk") == 0) {
                a_aLnks.push_back(sDir + wfd.cFileName);
                a_iBudget--;
            }
        }
        if (a_iBudget <= 0) break;
    } while (::FindNextFileW(hFind, &wfd));
    ::FindClose(hFind);
}

// 快捷方式目标是否即目标 exe（全路径不区分大小写精确比较）
static BOOL QtJumpLnkTargetEquals(const IShellLinkW* a_psl, const std::wstring& a_sExe) {
    IShellLinkW* psl = (IShellLinkW*)a_psl;
    wchar_t szPath[MAX_PATH * 2] = {0};
    if (FAILED(psl->GetPath(szPath, MAX_PATH * 2, NULL, 0)) || !szPath[0]) return FALSE;
    return _wcsicmp(szPath, a_sExe.c_str()) == 0;
}

BOOL QtJumpResolveAppIdByShortcut(const std::wstring& a_sExe, std::wstring& a_rsAppId) {
    a_rsAppId.clear();
    if (a_sExe.empty()) return FALSE;
    // v1.0.152 进程级缓存（含负结果；仅 UI 线程调用免锁）：开始菜单/桌面 .lnk 属性读取是
    // 右键菜单延迟主源（数百 lnk × SHGetPropertyStoreFromParsingName），首扫后跨进程/重复
    // 右键直接命中，不再全量扫描
    static std::vector<std::pair<std::wstring, std::wstring> > s_aAppIdCache;
    for (size_t i = 0; i < s_aAppIdCache.size(); i++) {
        const std::wstring& sKey = s_aAppIdCache[i].first;
        if (sKey.size() == a_sExe.size() && QtJumpIEqual(sKey.c_str(), a_sExe.c_str(), a_sExe.size())) {
            a_rsAppId = s_aAppIdCache[i].second;
            return !a_rsAppId.empty();
        }
    }
    std::wstring sFound;
    wchar_t szAppData[MAX_PATH] = {0};
    PWSTR pwszTmp = NULL;
    std::vector<std::wstring> aRoots;
    if (::GetEnvironmentVariableW(L"APPDATA", szAppData, MAX_PATH) > 0) {
        aRoots.push_back(std::wstring(szAppData) + L"\\Microsoft\\Windows\\Start Menu");
        aRoots.push_back(std::wstring(szAppData) + L"\\Desktop");
    }
    if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_ProgramData, 0, NULL, &pwszTmp))) {
        aRoots.push_back(std::wstring(pwszTmp) + L"\\Microsoft\\Windows\\Start Menu");
        ::CoTaskMemFree(pwszTmp);
    }
    if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_PublicDesktop, 0, NULL, &pwszTmp))) {
        aRoots.push_back(std::wstring(pwszTmp));
        ::CoTaskMemFree(pwszTmp);
    }
    std::vector<std::wstring> aLnks;
    int iBudget = 2000;
    for (size_t i = 0; i < aRoots.size() && iBudget > 0; i++) {
        QtJumpCollectLnks(aRoots[i], aLnks, iBudget);
    }
    // 先批量读属性里的 AppUserModel_ID（多数 lnk 无此属性即跳过），有 ID 才做目标比对
    IShellLinkW* psl = NULL;
    for (size_t i = 0; i < aLnks.size(); i++) {
        IPropertyStore* pps = NULL;
        if (FAILED(::SHGetPropertyStoreFromParsingName(aLnks[i].c_str(), NULL, GPS_DEFAULT, IID_PPV_ARGS(&pps))) || !pps) continue;
        std::wstring sAppId;
        PROPVARIANT pv;
        ::PropVariantInit(&pv);
        if (SUCCEEDED(pps->GetValue(PKEY_AppUserModel_ID, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) {
            sAppId = pv.pwszVal;
        }
        ::PropVariantClear(&pv);
        pps->Release();
        if (sAppId.empty()) continue;
        if (!psl && FAILED(::CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&psl)))) break;
        IPersistFile* ppf = NULL;
        BOOL bMatch = FALSE;
        if (SUCCEEDED(psl->QueryInterface(IID_PPV_ARGS(&ppf))) && ppf) {
            if (SUCCEEDED(ppf->Load(aLnks[i].c_str(), STGM_READ))) {
                bMatch = QtJumpLnkTargetEquals(psl, a_sExe);
            }
            ppf->Release();
        }
        if (bMatch) {
            sFound = sAppId;
            break;
        }
    }
    if (psl) psl->Release();
    s_aAppIdCache.push_back(std::make_pair(a_sExe, sFound));   // 命中与负结果都入缓存
    a_rsAppId = sFound;
    return !a_rsAppId.empty();
}

BOOL QtJumpReadByProcess(HWND a_hMain, const std::wstring& a_sExeFallback, std::vector<QT_JUMP_ITEM>& a_aItems) {
    a_aItems.clear();
    std::wstring sAppId;
    if (QtJumpGetWindowAppId(a_hMain, sAppId) && QtJumpReadByAppId(sAppId, a_aItems)) return TRUE;
    if (!a_sExeFallback.empty()) {
        std::wstring sLnkAppId;                              // 显式 AppID 应用（主窗属性读不到）：快捷方式反查
        if (QtJumpResolveAppIdByShortcut(a_sExeFallback, sLnkAppId) && QtJumpReadByAppId(sLnkAppId, a_aItems)) return TRUE;
        if (QtJumpReadByExePath(a_sExeFallback, a_aItems)) return TRUE;   // 隐式 AppID 应用：路径哈希多候选
    }
    if (!sAppId.empty()) return QtJumpReadByAppId(sAppId, a_aItems);   // 窗口 AppID 在但无记录：空结果
    return FALSE;
}

void QtJumpReportSelf(const std::wstring& a_sPath) {
    if (a_sPath.size() < 3) return;
    size_t iDot = a_sPath.find_last_of(L'.');
    if (iDot != std::wstring::npos) {
        std::wstring sExt = QtJumpUpperStr(a_sPath.substr(iDot));
        if (sExt == L".EXE" || sExt == L".LNK") return;      // 只报文档/目录语义，程序与快捷方式本身不上报
    }
    DWORD dwAttr = ::GetFileAttributesW(a_sPath.c_str());
    if (dwAttr == INVALID_FILE_ATTRIBUTES) return;
    IShellItem* psi = NULL;
    if (FAILED(::SHCreateItemFromParsingName(a_sPath.c_str(), NULL, IID_PPV_ARGS(&psi))) || !psi) return;
    SHARDAPPIDINFO sai;
    sai.psi = psi;
    sai.pszAppID = QT_JUMP_SELF_APPID;
    ::SHAddToRecentDocs(SHARD_APPIDINFO, &sai);              // 系统关闭最近记录跟踪时静默无效
    psi->Release();
}
