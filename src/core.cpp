// RockBox Launcher｜岩匣启动器 —— 核心模块实现
#include "core.h"

#include <algorithm>
#include <cstdio>

namespace rb {

// ============================================================
// 路径
// ============================================================
std::wstring ExeDir() {
    static std::wstring cached;
    if (!cached.empty()) return cached;

    wchar_t buf[1024];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    if (n == 0) {
        cached = L".";
        return cached;
    }
    std::wstring p(buf, n);
    size_t s = p.find_last_of(L"\\/");
    cached = (s == std::wstring::npos) ? L"." : p.substr(0, s);
    return cached;
}

std::wstring Join(const std::wstring& a, const std::wstring& b) {
    if (b.empty()) return a;
    // 绝对路径直接返回
    if (b.size() >= 2 && b[1] == L':') return b;
    if (b[0] == L'\\' || b[0] == L'/') return b;

    std::wstring r = a;
    if (!r.empty() && (r.back() == L'\\' || r.back() == L'/')) r.pop_back();
    r += L'\\';
    r += b;
    return r;
}

std::wstring FileNameOf(const std::wstring& path) {
    size_t s = path.find_last_of(L"\\/");
    return (s == std::wstring::npos) ? path : path.substr(s + 1);
}

std::wstring DataDir()      { return Join(ExeDir(), L"rb-data"); }
std::wstring InstancesDir() { return Join(DataDir(), L"instances"); }
std::wstring VersionsDir()  { return Join(DataDir(), L"versions"); }
std::wstring CacheDir()     { return Join(DataDir(), L"cache"); }

bool DirExists(const std::wstring& path) {
    if (path.empty()) return false;
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}

bool FileExists(const std::wstring& path) {
    if (path.empty()) return false;
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

bool EnsureDir(const std::wstring& dir) {
    if (dir.empty()) return false;
    if (DirExists(dir)) return true;

    std::wstring parent = dir;
    size_t s = parent.find_last_of(L"\\/");
    if (s != std::wstring::npos) {
        std::wstring up = parent.substr(0, s);
        // "C:" 这类根路径不再向上
        if (up.size() >= 2 && up.back() != L':') EnsureDir(up);
    }
    CreateDirectoryW(dir.c_str(), nullptr);
    return DirExists(dir);
}

// ============================================================
// 编码
// ============================================================
std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (len <= 0) return std::wstring();
    std::wstring out((size_t)len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], len);
    return out;
}

std::string WideToUtf8(const std::wstring& s) {
    if (s.empty()) return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return std::string();
    std::string out((size_t)len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], len, nullptr, nullptr);
    return out;
}

// ============================================================
// 文本文件读写（UTF-8，自带 BOM 时跳过）
// ============================================================
bool ReadFileUtf8(const std::wstring& path, std::string& out) {
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart > (LONGLONG)64 * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize((size_t)size.QuadPart);
    DWORD read = 0;
    if (!out.empty() &&
        !ReadFile(h, &out[0], (DWORD)out.size(), &read, nullptr)) {
        CloseHandle(h);
        out.clear();
        return false;
    }
    out.resize(read);
    CloseHandle(h);

    if (out.size() >= 3 && (unsigned char)out[0] == 0xEF &&
        (unsigned char)out[1] == 0xBB && (unsigned char)out[2] == 0xBF)
        out.erase(0, 3);
    return true;
}

bool WriteFileUtf8(const std::wstring& path, const std::string& text) {
    // 只有真带目录分隔符时才建父目录；原先没判断，纯文件名会被建成一个同名目录
    size_t sep = path.find_last_of(L"\\/");
    if (sep != std::wstring::npos && sep > 0)
        EnsureDir(path.substr(0, sep));
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    // UTF-8 BOM：让 Windows 记事本也能正确识别中文
    const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
    DWORD written = 0;
    WriteFile(h, bom, 3, &written, nullptr);
    if (!text.empty())
        WriteFile(h, text.data(), (DWORD)text.size(), &written, nullptr);
    CloseHandle(h);
    return true;
}

// ============================================================
// 极简 ini
// ============================================================
static std::wstring TrimW(const std::wstring& s) {
    size_t b = s.find_first_not_of(L" \t\r\n");
    if (b == std::wstring::npos) return L"";
    size_t e = s.find_last_not_of(L" \t\r\n");
    return s.substr(b, e - b + 1);
}

static std::vector<std::wstring> SplitLines(const std::wstring& text) {
    std::vector<std::wstring> lines;
    std::wstring cur;
    for (wchar_t c : text) {
        if (c == L'\r') continue;
        if (c == L'\n') {
            lines.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

std::wstring IniGet(const std::wstring& path, const std::wstring& key,
                    const std::wstring& def) {
    std::string raw;
    if (!ReadFileUtf8(path, raw)) return def;

    std::wstring text = Utf8ToWide(raw);
    for (const std::wstring& line : SplitLines(text)) {
        std::wstring t = TrimW(line);
        if (t.empty() || t[0] == L'#' || t[0] == L';') continue;
        size_t eq = t.find(L'=');
        if (eq == std::wstring::npos) continue;
        if (TrimW(t.substr(0, eq)) == key) return TrimW(t.substr(eq + 1));
    }
    return def;
}

bool IniSet(const std::wstring& path, const std::wstring& key, const std::wstring& value) {
    std::string raw;
    ReadFileUtf8(path, raw);
    std::wstring text = Utf8ToWide(raw);
    std::vector<std::wstring> lines = SplitLines(text);

    bool found = false;
    for (std::wstring& line : lines) {
        std::wstring t = TrimW(line);
        if (t.empty() || t[0] == L'#' || t[0] == L';') continue;
        size_t eq = t.find(L'=');
        if (eq == std::wstring::npos) continue;
        if (TrimW(t.substr(0, eq)) == key) {
            line = key + L"=" + value;
            found = true;
            break;
        }
    }
    if (!found) lines.push_back(key + L"=" + value);

    std::wstring outText;
    for (const std::wstring& l : lines) {
        outText += l;
        outText += L"\r\n";
    }
    return WriteFileUtf8(path, WideToUtf8(outText));
}

// ============================================================
// 配置
// ============================================================
static std::wstring ConfigPath() { return Join(DataDir(), L"config.ini"); }

void Config::Load() {
    mirrorId     = IniGet(ConfigPath(), L"mirror", L"auto");
    sourceBase   = IniGet(ConfigPath(), L"sourceBase", L"");
    jvmArgs      = IniGet(ConfigPath(), L"jvmArgs", L"-Xmx2G -Xms1G -XX:+UseG1GC");
    javaPath     = IniGet(ConfigPath(), L"javaPath", L"");
    lastInstance = IniGet(ConfigPath(), L"lastInstance", L"");
    msClientId   = IniGet(ConfigPath(), L"msClientId", L"");
    theme        = IniGet(ConfigPath(), L"theme", L"light");
    noticeOpen   = IniGet(ConfigPath(), L"noticeOpen", L"0");
    lang         = IniGet(ConfigPath(), L"lang", L"zh");
}

void Config::Save() const {
    IniSet(ConfigPath(), L"mirror", mirrorId);
    IniSet(ConfigPath(), L"sourceBase", sourceBase);
    IniSet(ConfigPath(), L"jvmArgs", jvmArgs);
    IniSet(ConfigPath(), L"javaPath", javaPath);
    IniSet(ConfigPath(), L"lastInstance", lastInstance);
    IniSet(ConfigPath(), L"msClientId", msClientId);
    IniSet(ConfigPath(), L"theme", theme);
    IniSet(ConfigPath(), L"noticeOpen", noticeOpen);
    IniSet(ConfigPath(), L"lang", lang);
}

// ============================================================
// 镜像源
// ============================================================
// 顺序即"自动择优"的探测顺序：官方源通常最快，其次主镜像域名，
// 备用域名 bmclapi2 最近经常首包四十多秒才回 302，只作最后兜底。
const std::vector<Mirror>& Mirrors() {
    static const std::vector<Mirror> list = {
        { L"auto",      L"自动择优（官方 → 国内镜像）",
          nullptr, nullptr },
        { L"official",  L"Mojang 官方源",
          "https://launchermeta.mojang.com/mc/game/version_manifest_v2.json",
          nullptr },
        { L"bmclapi",   L"BMCLAPI 国内镜像（主域名）",
          "https://bmclapi.bangbang93.com/mc/game/version_manifest_v2.json",
          "https://bmclapi.bangbang93.com" },
        { L"bmclapi2",  L"BMCLAPI 国内镜像（备用域名）",
          "https://bmclapi2.bangbang93.com/mc/game/version_manifest_v2.json",
          "https://bmclapi2.bangbang93.com" },
    };
    return list;
}

const Mirror& MirrorById(const std::wstring& id) {
    for (const Mirror& m : Mirrors())
        if (id == m.id) return m;
    return Mirrors()[0];
}

// ============================================================
// 实例
// ============================================================
std::wstring InstanceDir(const std::wstring& name) {
    return Join(InstancesDir(), name);
}

std::wstring InstanceIni(const std::wstring& name) {
    return Join(InstanceDir(name), L"instance.ini");
}

bool SanitizeName(const std::wstring& raw, std::wstring& out, std::wstring& err) {
    std::wstring t = TrimW(raw);
    err.clear();
    out.clear();

    if (t.empty()) { err = L"实例名不能为空"; return false; }
    if (t.size() > 48) { err = L"实例名太长（最多 48 个字符）"; return false; }
    if (t == L"." || t == L"..") { err = L"这个名字不能用作文件夹名"; return false; }

    const std::wstring bad = L"\\/:*?\"<>|";
    for (wchar_t c : t) {
        if (bad.find(c) != std::wstring::npos) {
            err = L"实例名不能包含 \\ / : * ? \" < > |";
            return false;
        }
        if (c < 32) { err = L"实例名包含非法字符"; return false; }
    }
    if (t.front() == L'.' || t.back() == L'.' || t.back() == L' ') {
        err = L"实例名不能以点或空格开头/结尾";
        return false;
    }
    out = t;
    return true;
}

bool ReadInstance(const std::wstring& name, Instance& out) {
    std::wstring ini = InstanceIni(name);
    if (!FileExists(ini)) {
        out.name = name;
        return false;
    }
    out.name         = name;
    out.version      = IniGet(ini, L"version", L"");
    out.loader       = IniGet(ini, L"loader", L"Vanilla");
    out.launch       = IniGet(ini, L"launch", L"");
    return true;
}

bool WriteInstance(const Instance& inst) {
    std::wstring ini = InstanceIni(inst.name);
    EnsureDir(InstanceDir(inst.name));
    IniSet(ini, L"name", inst.name);
    IniSet(ini, L"version", inst.version);
    IniSet(ini, L"loader", inst.loader);
    IniSet(ini, L"launch", inst.launch);
    IniSet(ini, L"created", L"(rockbox)");
    return true;
}

std::vector<Instance> ListInstances() {
    std::vector<Instance> out;
    std::wstring pat = Join(InstancesDir(), L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;

    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        Instance inst;
        ReadInstance(n, inst);
        if (inst.name.empty()) inst.name = n;
        out.push_back(inst);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

bool CreateInstance(const std::wstring& name, const std::wstring& version,
                    const std::wstring& loader, std::wstring& err) {
    std::wstring safe;
    if (!SanitizeName(name, safe, err)) return false;

    std::wstring dir = InstanceDir(safe);
    if (DirExists(dir)) {
        err = L"同名实例已存在：" + safe;
        return false;
    }
    if (!EnsureDir(dir)) {
        err = L"创建目录失败（可能是没有写入权限）：" + dir;
        return false;
    }

    const wchar_t* subs[] = {L"mods", L"config", L"saves", L"resourcepacks",
                             L"shaderpacks", L"logs"};
    for (const wchar_t* s : subs) EnsureDir(Join(dir, s));

    Instance inst;
    inst.name = safe;
    inst.version = version;
    inst.loader = loader.empty() ? L"Vanilla" : loader;
    WriteInstance(inst);

    // 实例内放一份说明，方便手动排查
    std::wstring readme = Join(dir, L"README.txt");
    std::wstring txt = L"RockBox Launcher 实例目录\r\n"
                       L"名称：" + safe + L"\r\n"
                       L"版本：" + inst.version + L"\r\n"
                       L"加载器：" + inst.loader + L"\r\n\r\n"
                       L"mods/config/saves/resourcepacks 各实例完全独立，互不影响。\r\n"
                       L"如需自定义启动命令，在 instance.ini 里填写 launch= 一行。\r\n";
    WriteFileUtf8(readme, WideToUtf8(txt));
    return true;
}

static bool RemoveTree(const std::wstring& dir, std::wstring& err) {
    // 先把目录下所有文件/子目录标记为可写并删除（只读属性会导致删除失败）
    std::wstring pat = Join(dir, L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            std::wstring n = fd.cFileName;
            if (n == L"." || n == L"..") continue;
            std::wstring full = Join(dir, n);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!RemoveTree(full, err)) { FindClose(h); return false; }
            } else {
                SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(full.c_str());
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!RemoveDirectoryW(dir.c_str())) {
        err = L"删除目录失败：" + dir;
        return false;
    }
    return true;
}

bool DeleteInstance(const std::wstring& name, std::wstring& err) {
    std::wstring safe;
    if (!SanitizeName(name, safe, err)) return false;
    std::wstring dir = InstanceDir(safe);
    if (!DirExists(dir)) { err = L"实例不存在"; return false; }
    return RemoveTree(dir, err);
}

static bool CopyTree(const std::wstring& src, const std::wstring& dst, std::wstring& err) {
    if (!EnsureDir(dst)) { err = L"创建目录失败：" + dst; return false; }

    std::wstring pat = Join(src, L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return true; // 空目录

    do {
        std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        std::wstring s = Join(src, n);
        std::wstring d = Join(dst, n);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!CopyTree(s, d, err)) { FindClose(h); return false; }
        } else {
            if (!CopyFileW(s.c_str(), d.c_str(), FALSE)) {
                err = L"复制文件失败：" + n;
                FindClose(h);
                return false;
            }
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return true;
}

bool CloneInstance(const std::wstring& src, const std::wstring& dst, std::wstring& err) {
    std::wstring a, b;
    if (!SanitizeName(src, a, err)) return false;
    if (!SanitizeName(dst, b, err)) return false;
    if (b == a) { err = L"新实例名不能和原实例相同"; return false; }

    std::wstring srcDir = InstanceDir(a);
    if (!DirExists(srcDir)) { err = L"源实例不存在"; return false; }

    std::wstring dstDir = InstanceDir(b);
    if (DirExists(dstDir)) { err = L"同名实例已存在：" + b; return false; }

    if (!CopyTree(srcDir, dstDir, err)) return false;

    Instance inst;
    inst.name = b;
    inst.version = IniGet(InstanceIni(b), L"version", L"");
    inst.loader = IniGet(InstanceIni(b), L"loader", L"Vanilla");
    inst.launch = IniGet(InstanceIni(b), L"launch", L"");
    WriteInstance(inst);
    return true;
}

} // namespace rb
