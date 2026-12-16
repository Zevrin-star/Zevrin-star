// RockBox Launcher —— PAL 的 POSIX 实现（Linux / macOS）
#if defined(__linux__) || defined(__APPLE__)

#include "pal.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <sys/wait.h>
#include <limits.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <cstdint>
#endif

#include <openssl/rand.h>
#include <openssl/md5.h>
#include <openssl/sha.h>

#pragma GCC diagnostic ignored "-Wdeprecated-declarations"

namespace rb {
namespace pal {
namespace fs = std::filesystem;

// ---------------- 编码 ----------------
std::wstring Utf8ToWide(const std::string& s) {
    std::wstring out;
    size_t i = 0, n = s.size();
    while (i < n) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp = 0;
        int len = 0;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c >> 5) == 0x6) { cp = c & 0x1f; len = 2; }
        else if ((c >> 4) == 0xe) { cp = c & 0x0f; len = 3; }
        else if ((c >> 3) == 0x1e) { cp = c & 0x07; len = 4; }
        else { ++i; continue; }
        if (i + len > n) break;
        bool ok = true;
        for (int k = 1; k < len; ++k) {
            unsigned char cc = (unsigned char)s[i + k];
            if ((cc & 0xc0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (cc & 0x3f);
        }
        if (ok) { out.push_back((wchar_t)cp); i += len; }
        else { ++i; }
    }
    return out;
}

std::string WideToUtf8(const std::wstring& w) {
    std::string out;
    for (wchar_t wc : w) {
        uint32_t cp = (uint32_t)wc;
        if (cp < 0x80) {
            out.push_back((char)cp);
        } else if (cp < 0x800) {
            out.push_back((char)(0xc0 | (cp >> 6)));
            out.push_back((char)(0x80 | (cp & 0x3f)));
        } else if (cp < 0x10000) {
            out.push_back((char)(0xe0 | (cp >> 12)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back((char)(0x80 | (cp & 0x3f)));
        } else {
            out.push_back((char)(0xf0 | (cp >> 18)));
            out.push_back((char)(0x80 | ((cp >> 12) & 0x3f)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back((char)(0x80 | (cp & 0x3f)));
        }
    }
    return out;
}

// ---------------- 环境变量 ----------------
std::wstring GetEnv(const wchar_t* name) {
    std::string key = WideToUtf8(name);
    const char* v = std::getenv(key.c_str());
    return v ? Utf8ToWide(v) : std::wstring();
}

bool SetEnv(const wchar_t* name, const wchar_t* value) {
    std::string key = WideToUtf8(name);
    if (!value || *value == L'\0') { unsetenv(key.c_str()); return true; }
    return setenv(key.c_str(), WideToUtf8(value).c_str(), 1) == 0;
}

// ---------------- 路径辅助 ----------------
static fs::path ToP(const std::wstring& w) { return fs::path(WideToUtf8(w)); }
static std::wstring FromP(const fs::path& p) { return Utf8ToWide(p.string()); }

std::wstring ExeDir() {
#if defined(__APPLE__)
    // macOS 没有 /proc/self/exe，用 dyld 拿主程序路径；返回值可能含 ..，再 realpath 归一化
    char raw[PATH_MAX];
    uint32_t size = sizeof(raw);
    if (_NSGetExecutablePath(raw, &size) != 0) return L".";
    char resolved[PATH_MAX];
    const char* final = realpath(raw, resolved) ? resolved : raw;
    fs::path p(final);
    return FromP(p.parent_path());
#else
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return L".";
    buf[n] = '\0';
    fs::path p(buf);
    return FromP(p.parent_path());
#endif
}

std::wstring DataDir() {
    const char* override = std::getenv("ROCKBOX_DATA_DIR");
    if (override && *override) return FromP(fs::path(override));
    const char* xdg = std::getenv("XDG_DATA_HOME");
    const char* home = std::getenv("HOME");
#if defined(__APPLE__)
    // macOS 习惯：~/Library/Application Support/RockBox（设了 XDG_DATA_HOME 时仍旧尊重它）
    if (xdg && *xdg) return FromP(fs::path(xdg) / "RockBox");
    if (home && *home)
        return FromP(fs::path(home) / "Library" / "Application Support" / "RockBox");
    return L".";
#else
    fs::path base;
    if (xdg && *xdg) base = fs::path(xdg);
    else if (home && *home) base = fs::path(home) / ".local" / "share";
    else base = fs::path(".");
    return FromP(base / "RockBox");
#endif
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
    std::vector<unsigned char> buf(bytes);
    if (RAND_bytes(buf.data(), bytes) != 1) return "";
    return ToHex(buf.data(), bytes);
}

bool Md5Hex(const std::string& data, std::string& hex) {
    unsigned char digest[MD5_DIGEST_LENGTH];
    MD5((const unsigned char*)data.data(), data.size(), digest);
    hex = ToHex(digest, MD5_DIGEST_LENGTH);
    return true;
}

static bool DigestFile(const std::wstring& path, int alg, std::string& hex) {
    std::ifstream f(ToP(path), std::ios::binary);
    if (!f) return false;
    unsigned char buf[64 * 1024];
    if (alg == 0) { // SHA1
        SHA_CTX ctx; SHA1_Init(&ctx);
        while (f) { f.read((char*)buf, sizeof(buf)); SHA1_Update(&ctx, buf, (size_t)f.gcount()); }
        unsigned char d[SHA_DIGEST_LENGTH]; SHA1_Final(d, &ctx);
        hex = ToHex(d, SHA_DIGEST_LENGTH);
    } else {        // SHA256
        SHA256_CTX ctx; SHA256_Init(&ctx);
        while (f) { f.read((char*)buf, sizeof(buf)); SHA256_Update(&ctx, buf, (size_t)f.gcount()); }
        unsigned char d[SHA256_DIGEST_LENGTH]; SHA256_Final(d, &ctx);
        hex = ToHex(d, SHA256_DIGEST_LENGTH);
    }
    return true;
}

bool Sha1FileHex(const std::wstring& path, std::string& hex) {
    return DigestFile(path, 0, hex);
}

bool Sha256FileHex(const std::wstring& path, std::string& hex) {
    return DigestFile(path, 1, hex);
}

// ---------------- 进程 ----------------
bool RunProcess(const std::vector<std::wstring>& argv,
                const std::wstring& workingDir,
                ProcResult& result, std::wstring& err) {
    result = ProcResult();
    if (argv.empty()) { err = L"命令为空"; return false; }

    std::vector<std::string> args;
    for (const auto& w : argv) args.push_back(WideToUtf8(w));

    int pipefd[2];
    if (pipe(pipefd) != 0) { err = L"创建管道失败"; return false; }

    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]); close(pipefd[1]);
        err = L"fork 失败";
        return false;
    }

    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        if (!workingDir.empty()) { int rc = chdir(WideToUtf8(workingDir).c_str()); (void)rc; }

        std::vector<char*> cargv;
        for (auto& a : args) cargv.push_back(a.data());
        cargv.push_back(nullptr);
        execvp(cargv[0], cargv.data());
        _exit(127);
    }

    close(pipefd[1]);
    std::string tail;
    char buf[4096];
    ssize_t r;
    while ((r = read(pipefd[0], buf, sizeof(buf))) > 0) {
        tail.append(buf, (size_t)r);
        if (tail.size() > 16384) tail = tail.substr(tail.size() - 16384);
    }
    close(pipefd[0]);

    int st = 0;
    waitpid(pid, &st, 0);
    result.started = true;
    result.exitCode = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    result.outTail = tail;
    return true;
}

} // namespace pal
} // namespace rb

#endif // __linux__ || __APPLE__
