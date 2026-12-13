// RockBox Launcher —— PAL 的 Windows 实现（Win32 / wincrypt）
// 与 pal_posix.cpp 实现同一套 pal.h 接口；业务模块只调 PAL，不直接碰系统 API。
#ifdef _WIN32

#include "pal.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace rb {
namespace pal {
namespace fs = std::filesystem;

// ---------------- 编码 ----------------
std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
    return out;
}

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(),
                                nullptr, nullptr, nullptr, nullptr);
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(),
                        out.data(), n, nullptr, nullptr);
    return out;
}

// ---------------- 环境变量 ----------------
std::wstring GetEnv(const wchar_t* name) {
    DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return std::wstring();
    std::wstring v(n - 1, L'\0');
    GetEnvironmentVariableW(name, v.data(), n);
    return v;
}

bool SetEnv(const wchar_t* name, const wchar_t* value) {
    return SetEnvironmentVariableW(name, value) != 0;
}

// ---------------- 路径辅助 ----------------
static fs::path ToP(const std::wstring& w) { return fs::path(WideToUtf8(w)); }
static std::wstring FromP(const fs::path& p) { return Utf8ToWide(p.string()); }

std::wstring ExeDir() {
    wchar_t buf[1024];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    if (n == 0) return L".";
    fs::path p(buf, n);
    return FromP(p.parent_path());
}

std::wstring DataDir() {
    std::wstring ov = GetEnv(L"ROCKBOX_DATA_DIR");
    if (!ov.empty()) return ov;
    return Join(ExeDir(), L"rb-data");
}

bool EnsureDir(const std::wstring& path) {
    std::error_code ec;
    fs::create_directories(ToP(path), ec);
    return !ec;
}

bool DirExists(const std::wstring& path) {
    std::error_code ec;
    return fs::is_directory(ToP(path), ec);
}

bool FileExists(const std::wstring& path) {
    std::error_code ec;
    return fs::is_regular_file(ToP(path), ec);
}

std::wstring Join(const std::wstring& a, const std::wstring& b) {
    fs::path p(a.empty() ? fs::path() : fs::path(WideToUtf8(a)));
    p /= WideToUtf8(b);
    return FromP(p);
}

std::wstring FileNameOf(const std::wstring& path) {
    return FromP(ToP(path).filename());
}

std::vector<std::wstring> ListEntries(const std::wstring& dir, bool dirsOnly) {
    std::vector<std::wstring> out;
    std::error_code ec;
    fs::directory_iterator it(ToP(dir), ec), end;
    if (ec) return out;
    for (; it != end; it.increment(ec)) {
        if (ec) break;
        fs::path p = it->path();
        if (dirsOnly && !fs::is_directory(p, ec)) continue;
        out.push_back(FromP(p));
    }
    return out;
}

bool CopyFile(const std::wstring& src, const std::wstring& dst) {
    std::error_code ec;
    fs::copy_file(ToP(src), ToP(dst), fs::copy_options::overwrite_existing, ec);
    return !ec;
}

bool RemoveTree(const std::wstring& path) {
    std::error_code ec;
    fs::remove_all(ToP(path), ec);
    return !ec;
}

bool RemoveFile(const std::wstring& path) {
    std::error_code ec;
    fs::remove(ToP(path), ec);
    return !ec;
}

bool CopyTree(const std::wstring& src, const std::wstring& dst) {
    std::error_code ec;
    fs::copy(ToP(src), ToP(dst),
             fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    return !ec;
}

// ---------------- 文件读写 ----------------
bool ReadFileUtf8(const std::wstring& path, std::string& out) {
    std::ifstream f(ToP(path), std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool WriteFileUtf8(const std::wstring& path, const std::string& text) {
    std::ofstream f(ToP(path), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(text.data(), (std::streamsize)text.size());
    return f.good();
}

// ---------------- 加密 / 随机数 ----------------
static std::string ToHex(const unsigned char* d, int len) {
    std::string hex;
    hex.reserve(len * 2);
    const char* h = "0123456789abcdef";
    for (int i = 0; i < len; ++i) {
        hex.push_back(h[d[i] >> 4]);
        hex.push_back(h[d[i] & 0x0f]);
    }
    return hex;
}

std::string RandomHex(int bytes) {
    BYTE buf[32];
    if (bytes > 32) bytes = 32;
    HCRYPTPROV prov = 0;
    if (!CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
        return "";
    CryptGenRandom(prov, (DWORD)bytes, buf);
    CryptReleaseContext(prov, 0);
    return ToHex(buf, bytes);
}

bool Md5Hex(const std::string& data, std::string& hex) {
    hex.clear();
    HCRYPTPROV prov = 0;
    if (!CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
        return false;
    HCRYPTHASH hash = 0;
    bool ok = false;
    if (CryptCreateHash(prov, CALG_MD5, 0, 0, &hash)) {
        if (CryptHashData(hash, (const BYTE*)data.data(), (DWORD)data.size(), 0)) {
            BYTE buf[16];
            DWORD len = 16;
            if (CryptGetHashParam(hash, HP_HASHVAL, buf, &len, 0)) {
                hex = ToHex(buf, 16);
                ok = true;
            }
        }
        CryptDestroyHash(hash);
    }
    CryptReleaseContext(prov, 0);
    return ok;
}

static bool DigestFile(const std::wstring& path, ALG_ID alg, DWORD provType,
                       int digestSize, std::string& hex) {
    hex.clear();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;

    HCRYPTPROV prov = 0;
    if (!CryptAcquireContextW(&prov, nullptr, nullptr, provType, CRYPT_VERIFYCONTEXT)) {
        CloseHandle(f);
        return false;
    }
    HCRYPTHASH hash = 0;
    bool ok = false;
    if (CryptCreateHash(prov, alg, 0, 0, &hash)) {
        BYTE buf[65536];
        DWORD read = 0;
        bool hashed = true;
        while (ReadFile(f, buf, sizeof(buf), &read, nullptr) && read > 0) {
            if (!CryptHashData(hash, buf, read, 0)) { hashed = false; break; }
        }
        if (hashed) {
            BYTE digest[32];
            DWORD len = (DWORD)digestSize;
            if (CryptGetHashParam(hash, HP_HASHVAL, digest, &len, 0)) {
                hex = ToHex(digest, digestSize);
                ok = true;
            }
        }
        CryptDestroyHash(hash);
    }
    CryptReleaseContext(prov, 0);
    CloseHandle(f);
    return ok;
}

bool Sha1FileHex(const std::wstring& path, std::string& hex) {
    return DigestFile(path, CALG_SHA1, PROV_RSA_FULL, 20, hex);
}

bool Sha256FileHex(const std::wstring& path, std::string& hex) {
    return DigestFile(path, CALG_SHA_256, PROV_RSA_AES, 32, hex);
}

// ---------------- 进程 ----------------
static std::wstring QuoteWinArg(const std::wstring& a) {
    std::wstring out = L"\"";
    for (wchar_t c : a) {
        if (c == L'"') out += L"\\\"";
        else out.push_back(c);
    }
    out += L"\"";
    return out;
}

bool RunProcess(const std::vector<std::wstring>& argv,
                const std::wstring& workingDir,
                ProcResult& result, std::wstring& err) {
    result = ProcResult();
    if (argv.empty()) { err = L"命令为空"; return false; }

    std::wstring cmdLine;
    for (size_t i = 0; i < argv.size(); ++i) {
        if (i) cmdLine += L" ";
        cmdLine += QuoteWinArg(argv[i]);
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) { err = L"创建管道失败"; return false; }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = nullptr;
    PROCESS_INFORMATION pi{};

    std::wstring exe = WideToUtf8(argv[0]);
    BOOL created = CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, TRUE,
                                 CREATE_NO_WINDOW, nullptr,
                                 workingDir.empty() ? nullptr : workingDir.c_str(),
                                 &si, &pi);
    CloseHandle(wr);
    if (!created) {
        CloseHandle(rd);
        err = L"启动进程失败（错误码 " + std::to_wstring(GetLastError()) + L"）";
        return false;
    }

    std::string tail;
    char buf[4096];
    DWORD r = 0;
    while (ReadFile(rd, buf, sizeof(buf), &r, nullptr) && r > 0) {
        tail.append(buf, (size_t)r);
        if (tail.size() > 16384) tail = tail.substr(tail.size() - 16384);
    }
    CloseHandle(rd);

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    result.started = true;
    result.exitCode = (int)code;
    result.outTail = tail;
    return true;
}

} // namespace pal
} // namespace rb

#endif // _WIN32
