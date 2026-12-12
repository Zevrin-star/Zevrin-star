#include "updater.h"
#include "core.h"
#include <stdlib.h>
#include <string>
#include <vector>
#include <fstream>
#include <filesystem>

namespace rb {

// ---------------- 内置更新清单 ----------------
// 每次发版改这里：version / url（发布包直链）/ bytes（包大小）/ notes（更新内容）
static const UpdateInfo kUpdate = {
    L"v0.7.0",
    L"https://zevrin-star.github.io/RockBox-0.7.0.exe",
    873984,
    L"本次更新（v0.7.0）：\n"
    L"· 新增多语言支持：简体中文 / English\n"
    L"· 全局设置页多了「界面语言」下拉，切换后界面立刻重建，不用重启\n"
    L"· 英文模式下标签页、按钮、列表表头、弹窗提示、必备网站清单全部跟着变\n"
    L"· 下载量在英文下按 K / M 显示（中文仍是 万 / 亿）\n"
    L"· 语言选择存在 rb-data\\config.ini 里，下次打开还是上次选的那套\n"
    L"· 说明：少数底层网络/安装报错暂时仍显示中文，后续版本补齐",
    L"What's new in v0.7.0:\n"
    L"\u00b7 Multi-language support: Simplified Chinese / English\n"
    L"\u00b7 A new language picker in Settings; the UI rebuilds right away, no restart needed\n"
    L"\u00b7 In English mode, tabs, buttons, list headers, dialogs and the site list all switch\n"
    L"\u00b7 Download counts use K / M in English (wan / yi in Chinese)\n"
    L"\u00b7 The choice is saved to rb-data\\config.ini and restored on next launch\n"
    L"\u00b7 Note: a few low-level network/install errors still appear in Chinese for now"
};

const UpdateInfo& BuiltinUpdate() { return kUpdate; }

// ---------------- 版本号比较 ----------------
// 只认数字段：v0.5.14 vs v0.5.11 → 14 > 11；长度不同时缺的当 0
int CompareVersion(const std::wstring& a, const std::wstring& b) {
    std::vector<int> va, vb;
    auto parse = [](const std::wstring& s, std::vector<int>& out) {
        int cur = -1;
        for (wchar_t c : s) {
            if (c >= L'0' && c <= L'9') {
                if (cur < 0) cur = 0;
                cur = cur * 10 + (c - L'0');
            } else if (cur >= 0) {
                out.push_back(cur);
                cur = -1;
            }
        }
        if (cur >= 0) out.push_back(cur);
    };
    parse(a, va);
    parse(b, vb);
    size_t n = va.size() > vb.size() ? va.size() : vb.size();
    for (size_t i = 0; i < n; ++i) {
        int x = i < va.size() ? va[i] : 0;
        int y = i < vb.size() ? vb[i] : 0;
        if (x != y) return x > y ? (int)(x - y) : -(int)(y - x);
    }
    return 0;
}

// ---------------- 包体检 ----------------
#ifdef _WIN32
bool PeInfo(const std::wstring& path, long long* bytesOut) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    bool ok = false;
    unsigned char magic[2] = {0, 0};
    DWORD read = 0;
    if (ReadFile(f, magic, 2, &read, nullptr) && read == 2 && magic[0] == 'M' && magic[1] == 'Z') ok = true;
    LARGE_INTEGER sz{};
    if (ok && GetFileSizeEx(f, &sz)) {
        if (sz.QuadPart < 100 * 1024) ok = false;    // 太小了，多半是错误页/HTML
        else if (bytesOut) *bytesOut = sz.QuadPart;
    } else {
        ok = false;
    }
    CloseHandle(f);
    return ok;
}

// ---------------- 自替换 ----------------
bool LaunchUpdateHelper(const std::wstring& newExe, std::wstring& err) {
    wchar_t self[MAX_PATH * 2] = L"";
    if (!GetModuleFileNameW(nullptr, self, (DWORD)(sizeof(self) / sizeof(self[0]))) || !self[0]) {
        err = L"取不到当前程序路径";
        return false;
    }
    wchar_t tmp[MAX_PATH] = L"";
    if (GetTempPathW(MAX_PATH, tmp) == 0) {
        err = L"取不到临时目录";
        return false;
    }
    std::wstring helper = std::wstring(tmp) + L"RockBoxUpd_" +
                          std::to_wstring(GetCurrentProcessId()) + L".exe";
    DeleteFileW(helper.c_str());
    if (!CopyFileW(self, helper.c_str(), FALSE)) {
        err = L"复制更新助手失败（可能被安全软件拦住了）";
        return false;
    }

    std::wstring args = L"\"" + helper + L"\" --apply-update \"" + std::wstring(self) +
                        L"\" \"" + newExe + L"\" " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(helper.c_str(), (LPWSTR)args.c_str(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, nullptr, nullptr, &si, &pi)) {
        err = L"启动更新助手失败";
        DeleteFileW(helper.c_str());
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool IsUpdateHelperMode(int argc, wchar_t** argv) {
    return argc >= 2 && _wcsicmp(argv[1], L"--apply-update") == 0;
}

int RunUpdateHelper(int argc, wchar_t** argv) {
    if (argc < 5) return 2;
    std::wstring target = argv[2];
    std::wstring incoming = argv[3];
    DWORD pid = (DWORD)_wtoi(argv[4]);

    // 等原进程真的退出，文件才可能被换掉
    if (pid) {
        HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
        if (h) {
            WaitForSingleObject(h, 60000);
            CloseHandle(h);
        }
    }

    // 杀软/索引器可能还短暂占着文件，重试一会儿
    std::wstring bak = target + L".old";
    DeleteFileW(bak.c_str());
    bool savedOld = false, placed = false;
    for (int i = 0; i < 240; ++i) {
        if (!savedOld) {
            if (MoveFileExW(target.c_str(), bak.c_str(), MOVEFILE_REPLACE_EXISTING)) savedOld = true;
        }
        if (savedOld) {
            if (MoveFileExW(incoming.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                placed = true;
                break;
            }
        }
        Sleep(250);
    }

    if (!placed) {
        if (savedOld) MoveFileExW(bak.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);
        return 3;
    }

    std::wstring dir = target;
    size_t sp = dir.find_last_of(L"\\/");
    if (sp != std::wstring::npos) dir = dir.substr(0, sp);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(target.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr,
                       dir.empty() ? nullptr : dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    DeleteFileW(bak.c_str());
    return 0;
}
#else
// Linux 等平台：PE 自替换助手不适用，自动更新交给包管理器 / 手动下载
bool PeInfo(const std::wstring& path, long long* bytesOut) {
    std::error_code ec;
    std::filesystem::path p = std::filesystem::path(WideToUtf8(path));
    std::uintmax_t sz = std::filesystem::file_size(p, ec);
    if (ec) return false;
    if (sz < 100 * 1024) return false;    // 太小了，多半是错误页/HTML
    if (bytesOut) *bytesOut = (long long)sz;
    return true;
}

bool LaunchUpdateHelper(const std::wstring&, std::wstring& err) {
    err = L"当前平台暂不支持自动更新，请手动下载新版本";
    return false;
}

bool IsUpdateHelperMode(int, wchar_t**) { return false; }

int RunUpdateHelper(int, wchar_t**) { return 4; }
#endif

} // namespace rb
