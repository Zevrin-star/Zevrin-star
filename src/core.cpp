// RockBox Launcher｜岩匣启动器 —— 核心模块实现
// 平台原语走 PAL（pal.h），本文件只保留业务逻辑（ini / 配置 / 镜像 / 实例）。
#include "core.h"
#include "pal.h"

#include <algorithm>
#include <cstdio>

namespace rb {

// ============================================================
// 路径
// ============================================================
std::wstring ExeDir()       { return pal::ExeDir(); }
std::wstring Join(const std::wstring& a, const std::wstring& b) { return pal::Join(a, b); }
std::wstring FileNameOf(const std::wstring& path) { return pal::FileNameOf(path); }

std::wstring DataDir()      { return pal::DataDir(); }
std::wstring InstancesDir() { return Join(DataDir(), L"instances"); }
std::wstring VersionsDir()  { return Join(DataDir(), L"versions"); }
std::wstring CacheDir()     { return Join(DataDir(), L"cache"); }

bool DirExists(const std::wstring& path)  { return pal::DirExists(path); }
bool FileExists(const std::wstring& path) { return pal::FileExists(path); }
bool EnsureDir(const std::wstring& dir)   { return pal::EnsureDir(dir); }

// ============================================================
// 编码
// ============================================================
std::wstring Utf8ToWide(const std::string& s)  { return pal::Utf8ToWide(s); }
std::string  WideToUtf8(const std::wstring& s) { return pal::WideToUtf8(s); }

// ============================================================
// 文本文件读写（UTF-8，自带 BOM 时跳过；写入时补 BOM）
// ============================================================
bool ReadFileUtf8(const std::wstring& path, std::string& out) {
    if (!pal::ReadFileUtf8(path, out)) return false;
    if (out.size() >= 3 && (unsigned char)out[0] == 0xEF &&
        (unsigned char)out[1] == 0xBB && (unsigned char)out[2] == 0xBF)
        out.erase(0, 3);
    return true;
}

bool WriteFileUtf8(const std::wstring& path, const std::string& text) {
    size_t sep = path.find_last_of(L"\\/");
    if (sep != std::wstring::npos && sep > 0)
        EnsureDir(path.substr(0, sep));
    std::string body;
    body.append("\xEF\xBB\xBF", 3);
    body.append(text);
    return pal::WriteFileUtf8(path, body);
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
    for (const std::wstring& full : pal::ListEntries(InstancesDir(), true)) {
        std::wstring n = FileNameOf(full);
        if (n == L"." || n == L"..") continue;
        Instance inst;
        ReadInstance(n, inst);
        if (inst.name.empty()) inst.name = n;
        out.push_back(inst);
    }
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

bool DeleteInstance(const std::wstring& name, std::wstring& err) {
    std::wstring safe;
    if (!SanitizeName(name, safe, err)) return false;
    std::wstring dir = InstanceDir(safe);
    if (!DirExists(dir)) { err = L"实例不存在"; return false; }
    if (!pal::RemoveTree(dir)) { err = L"删除目录失败：" + dir; return false; }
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

    if (!pal::CopyTree(srcDir, dstDir)) { err = L"复制实例失败"; return false; }

    Instance inst;
    inst.name = b;
    inst.version = IniGet(InstanceIni(b), L"version", L"");
    inst.loader = IniGet(InstanceIni(b), L"loader", L"Vanilla");
    inst.launch = IniGet(InstanceIni(b), L"launch", L"");
    WriteInstance(inst);
    return true;
}

} // namespace rb
