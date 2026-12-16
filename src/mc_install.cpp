#include "mc_install.h"
#include "core.h"
#include "pal.h"

#include <cstdio>
#include <atomic>
#include <thread>
#include <chrono>
#include <filesystem>

namespace rb {
namespace fs = std::filesystem;

#ifdef _WIN32
#include <wincrypt.h>
#include <shellapi.h>
#endif

// ============================================================
// 路径
// ============================================================
std::wstring VersionDirPath(const std::wstring& id) { return Join(VersionsDir(), id); }
std::wstring LibrariesDir() { return Join(DataDir(), L"libraries"); }
std::wstring AssetsDir()   { return Join(DataDir(), L"assets"); }
std::wstring NativesDir(const std::wstring& id) { return Join(VersionDirPath(id), L"natives"); }

static std::wstring VersionJsonPath(const std::wstring& id) {
    return Join(VersionDirPath(id), id + L".json");
}

// ============================================================
// 镜像改写
// ============================================================
static std::wstring g_mirrorBase;   // 空 = 官方地址，不改写

void SetMirrorBase(const std::wstring& base) { g_mirrorBase = base; }
std::wstring GetMirrorBase() { return g_mirrorBase; }

std::wstring MirrorUrl(const std::wstring& url) {
    if (g_mirrorBase.empty()) return url;   // 官方源：原样使用

    struct Pair { const wchar_t* from; const wchar_t* suffix; };
    static const Pair kMap[] = {
        {L"https://libraries.minecraft.net",          L"/maven"},
        {L"https://maven.fabricmc.net",               L"/maven"},
        {L"https://piston-meta.mojang.com",           L""},
        {L"https://piston-data.mojang.com",            L""},
        {L"https://launchermeta.mojang.com",          L""},
        {L"https://launcher.mojang.com",              L""},
        {L"https://resources.download.minecraft.net", L"/assets"},
    };
    std::wstring out = url;
    for (const Pair& p : kMap) {
        size_t at = out.find(p.from);
        if (at != std::wstring::npos)
            out.replace(at, wcslen(p.from), g_mirrorBase + p.suffix);
    }
    return out;
}

// ============================================================
// SHA1
// ============================================================
#ifdef _WIN32
bool Sha1FileHex(const std::wstring& path, std::string& hex) {
    hex.clear();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;

    HCRYPTPROV prov = 0;
    if (!CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        CloseHandle(f);
        return false;
    }
    HCRYPTHASH hash = 0;
    bool ok = false;
    if (CryptCreateHash(prov, CALG_SHA1, 0, 0, &hash)) {
        BYTE buf[65536];
        DWORD read = 0;
        bool hashed = true;
        while (ReadFile(f, buf, sizeof(buf), &read, nullptr) && read > 0) {
            if (!CryptHashData(hash, buf, read, 0)) { hashed = false; break; }
        }
        if (hashed) {
            BYTE digest[20];
            DWORD len = 20;
            if (CryptGetHashParam(hash, HP_HASHVAL, digest, &len, 0)) {
                char t[8];
                for (int i = 0; i < 20; ++i) {
                    std::snprintf(t, sizeof(t), "%02x", digest[i]);
                    hex += t;
                }
                ok = true;
            }
        }
        CryptDestroyHash(hash);
    }
    CryptReleaseContext(prov, 0);
    CloseHandle(f);
    return ok;
}
#else
bool Sha1FileHex(const std::wstring& path, std::string& hex) {
    return pal::Sha1FileHex(path, hex);
}
#endif

static bool IEqualsAscii(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

// 把解压出来的文件全部摊平到根目录：jar 里的 dll 通常在 windows/x64/ 这类子目录下，
// 而 JVM 的 java.library.path 只会扫一层，埋在子目录里就加载不到
#ifdef _WIN32
static void FlattenDir(const std::wstring& root, const std::wstring& dir) {
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;

    std::vector<std::wstring> subdirs;
    std::vector<std::wstring> files;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (fd.cFileName[0] != L'.') subdirs.push_back(dir + L"\\" + fd.cFileName);
        } else {
            files.push_back(dir + L"\\" + fd.cFileName);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);

    for (const std::wstring& f : files) {
        std::wstring dst = root + L"\\" + FileNameOf(f);
        if (_wcsicmp(f.c_str(), dst.c_str()) == 0) continue;
        MoveFileExW(f.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    for (const std::wstring& d : subdirs) {
        FlattenDir(root, d);
        RemoveDirectoryW(d.c_str());
    }
}
#else
static void FlattenDir(const std::wstring& root, const std::wstring& dir) {
    std::error_code ec;
    fs::directory_iterator it(fs::path(WideToUtf8(dir)), ec), end;
    if (ec) return;
    std::vector<fs::path> files, dirs;
    for (; it != end; it.increment(ec)) {
        if (ec) break;
        if (fs::is_directory(it->path(), ec)) dirs.push_back(it->path());
        else files.push_back(it->path());
    }
    for (const auto& f : files) {
        fs::path dst = fs::path(WideToUtf8(root)) / f.filename();
        std::error_code e2;
        fs::rename(f, dst, e2);
    }
    for (const auto& d : dirs) {
        FlattenDir(root, Utf8ToWide(d.string()));
        fs::remove(d, ec);
    }
}
#endif

// ============================================================
// 资源对象并发下载（4039 个对象串行要半小时，开 8 条线程压到几分钟）
// ============================================================
struct AssetJob {
    std::wstring prefix;
    std::wstring hash;
    std::wstring dest;
};

struct AssetPool {
    const std::vector<AssetJob>* jobs;
    bool useMirror;
    std::atomic<long> next;
    std::atomic<long> okCount;
    std::atomic<long> badCount;
    AssetPool() : jobs(nullptr), useMirror(false), next(-1), okCount(0), badCount(0) {}
};

static void AssetWorkerProc(AssetPool* p) {
    const long n = (long)p->jobs->size();
    while (true) {
        long i = p->next.fetch_add(1);
        if (i >= n) break;
        const AssetJob& job = (*p->jobs)[(size_t)i];
        std::wstring url = L"https://resources.download.minecraft.net/" + job.prefix +
                           L"/" + job.hash;
        if (p->useMirror) url = MirrorUrl(url);
        std::wstring e;
        if (HttpDownload(url, job.dest, nullptr, e)) p->okCount.fetch_add(1);
        else p->badCount.fetch_add(1);
    }
}

// ============================================================
// 解压（用 Windows 10 起自带的 tar.exe，bsdtar 能直接吃 zip）
// ============================================================
bool ExtractZip(const std::wstring& zip, const std::wstring& destDir,
                const std::vector<std::wstring>& excludes, std::wstring& err) {
    err.clear();
    if (!EnsureDir(destDir)) { err = L"无法创建解压目录：" + destDir; return false; }

#ifdef _WIN32
    // 优先用 Win10+ 自带的 tar.exe（bsdtar 直接吃 zip）
    std::wstring cmd;
    wchar_t toolPath[MAX_PATH] = {0};
    if (SearchPathW(nullptr, L"tar.exe", nullptr, MAX_PATH, toolPath, nullptr)) {
        cmd = L"\"" + std::wstring(toolPath) + L"\" -xf \"" + zip + L"\" -C \"" +
              destDir + L"\"";
    } else if (SearchPathW(nullptr, L"powershell.exe", nullptr, MAX_PATH, toolPath, nullptr)) {
        cmd = L"\"" + std::wstring(toolPath) + L"\" -NoProfile -NonInteractive -Command "
              L"\"Expand-Archive -LiteralPath '" + zip + L"' -DestinationPath '" + destDir +
              L"' -Force\"";
    } else {
        err = L"系统里既没有 tar.exe 也没有 powershell.exe，无法解压 natives";
        return false;
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &si, &pi)) {
        err = L"调用解压失败（错误码 " + std::to_wstring(GetLastError()) + L"）";
        return false;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (code != 0) {
        wchar_t b[128];
        swprintf(b, 128, L"解压失败（退出码 %lu）", code);
        err = b;
        return false;
    }
#else
    pal::ProcResult res;
    std::vector<std::wstring> argv = {L"unzip", L"-o", L"-q", zip, L"-d", destDir};
    if (!pal::RunProcess(argv, L"", res, err) || res.exitCode != 0) {
        std::vector<std::wstring> argv2 = {L"tar", L"-xf", zip, L"-C", destDir};
        if (!pal::RunProcess(argv2, L"", res, err) || res.exitCode != 0) {
            err = L"解压失败（unzip / tar 退出码 " +
                  std::to_wstring((unsigned long long)res.exitCode) + L"）";
            return false;
        }
    }
#endif

    // 按排除前缀删掉不需要的东西（比如 META-INF）
    for (const std::wstring& ex : excludes) {
        std::wstring prefix = ex;
        if (!prefix.empty() && (prefix.back() == L'/' || prefix.back() == L'\\'))
            prefix.pop_back();
        std::wstring target = Join(destDir, prefix);
        if (DirExists(target)) pal::RemoveTree(target);
    }
    return true;
}

// ============================================================
// 规则 / 解析
// ============================================================
const std::wstring& CurrentOs() {
#ifdef _WIN32
    static const std::wstring os = L"windows";
#elif defined(__APPLE__)
    // Mojang 版本清单里 macOS 的 os.name 是 "osx"（不是 "macos"）
    static const std::wstring os = L"osx";
#else
    static const std::wstring os = L"linux";
#endif
    return os;
}

const std::wstring& CurrentArch() {
#if defined(__x86_64__) || defined(_M_X64)
    static const std::wstring a = L"x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64) || defined(__arm64__)
    static const std::wstring a = L"aarch64";
#else
    static const std::wstring a = L"x86";
#endif
    return a;
}

// 当前平台对应的原生库 classifier：
//   Windows → natives-windows，Linux → natives-linux，
//   macOS → natives-macos（Apple Silicon 上官方包里还有 natives-macos-arm64）
static const std::wstring& NativeClassifier() {
    static const std::wstring cls = [] {
        const std::wstring& os = CurrentOs();
        if (os == L"windows") return std::wstring(L"natives-windows");
        if (os == L"osx")
            return CurrentArch() == L"aarch64" ? std::wstring(L"natives-macos-arm64")
                                               : std::wstring(L"natives-macos");
        return std::wstring(L"natives-linux");
    }();
    return cls;
}

bool ArchMatch(const std::wstring& ruleArch) {
    if (ruleArch.empty()) return true;
    const std::wstring& cur = CurrentArch();
    if (ruleArch == cur) return true;
    // 兼容 64 位别名：amd64 <-> x86_64
    if ((ruleArch == L"amd64" || ruleArch == L"x86_64") &&
        (cur == L"amd64" || cur == L"x86_64")) return true;
    // 兼容 ARM 别名：arm64 <-> aarch64（Mojang 对 Apple Silicon 写的是 arm64）
    if ((ruleArch == L"arm64" || ruleArch == L"aarch64") &&
        (cur == L"arm64" || cur == L"aarch64")) return true;
    return false;
}

// classifier（如 linux-aarch_64 / linux-x86_64 / windows-arm64）里带架构标识时，
// 与当前架构不符则判为异构包，不进 classpath。
static bool ClassifierArchMismatch(const std::wstring& cls) {
    if (cls.empty()) return false;
    bool arm = cls.find(L"aarch") != std::wstring::npos ||
               cls.find(L"arm64") != std::wstring::npos ||
               cls.find(L"arm-v7") != std::wstring::npos;
    bool x64 = cls.find(L"x86_64") != std::wstring::npos ||
               cls.find(L"amd64") != std::wstring::npos;
    bool armP = CurrentArch() == L"aarch64";
    if (arm && !armP) return true;
    if (x64 && armP) return true;
    return false;
}

static bool RuleMatches(const json::Value& rule) {
    const json::Value* os = rule.Get("os");
    if (os) {
        std::wstring name = os->GetW("name");
        if (!name.empty() && name != CurrentOs()) return false;
        if (!ArchMatch(os->GetW("arch"))) return false;
    }
    const json::Value* feats = rule.Get("features");
    if (feats && feats->IsObject()) {
        // 任何被要求"开启"的特性我们都不提供（demo / quickPlay / custom resolution），
        // 所以这种规则一律不匹配
        for (const auto& kv : feats->obj) {
            if (kv.second.IsBool() && kv.second.b) return false;
        }
    }
    return true;
}

static bool RulesAllow(const json::Value* rules) {
    if (!rules || !rules->IsArray() || rules->arr.empty()) return true;
    bool allow = false;   // Mojang 的语义：有 rules 时默认拒绝
    for (const json::Value& r : rules->arr) {
        std::wstring action = r.GetW("action");
        if (!RuleMatches(r)) continue;
        allow = (action == L"allow");
    }
    return allow;
}

// 取 maven 坐标的 group:artifact（去掉版本与 classifier），用于跨版本同名库去重
static std::wstring MavenGA(const std::wstring& coord) {
    size_t c1 = coord.find(L':');
    if (c1 == std::wstring::npos) return coord;
    std::wstring g = coord.substr(0, c1);
    size_t c2 = coord.find(L':', c1 + 1);
    std::wstring a = (c2 == std::wstring::npos) ? coord.substr(c1 + 1)
                                                 : coord.substr(c1 + 1, c2 - c1 - 1);
    return g + L":" + a;
}

// group:artifact:version[:classifier] → classifier（无则空串）
static std::wstring MavenClassifier(const std::wstring& coord) {
    std::vector<std::wstring> parts;
    std::wstring cur;
    for (wchar_t c : coord) {
        if (c == L':') { parts.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    parts.push_back(cur);
    return parts.size() >= 4 ? parts[3] : L"";
}

// group:artifact:version[:classifier] → 相对 libraries 的路径
std::wstring MavenPath(const std::wstring& name) {
    std::vector<std::wstring> parts;
    std::wstring cur;
    for (wchar_t c : name) {
        if (c == L':') { parts.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    parts.push_back(cur);
    if (parts.size() < 3) return L"";

    std::wstring group = parts[0];
    std::wstring artifact = parts[1];
    std::wstring version = parts[2];
    std::wstring classifier = parts.size() >= 4 ? parts[3] : L"";

#ifdef _WIN32
    const wchar_t sep = L'\\';
#else
    const wchar_t sep = L'/';
#endif
    for (wchar_t& c : group) if (c == L'.') c = sep;

    std::wstring file = artifact + L"-" + version;
    if (!classifier.empty()) file += L"-" + classifier;
    file += L".jar";

    return group + sep + artifact + sep + version + sep + file;
}

// maven 仓库根 + 相对路径拼下载地址（URL 里统一用正斜杠，去掉重复的斜杠）
static std::wstring JoinMavenUrl(const std::wstring& repo, const std::wstring& rel) {
    std::wstring r = repo;
    while (!r.empty() && (r.back() == L'/' || r.back() == L'\\')) r.pop_back();
    std::wstring p = rel;
    while (!p.empty() && (p.front() == L'/' || p.front() == L'\\')) p.erase(p.begin());
    for (wchar_t& c : p) if (c == L'\\') c = L'/';
    return r + L"/" + p;
}

static unsigned long long GetFileSize(const std::wstring& path) {
    std::error_code ec;
    auto sz = fs::file_size(fs::path(WideToUtf8(path)), ec);
    return ec ? 0 : (unsigned long long)sz;
}

static bool ParseOneLibrary(const json::Value& v, std::vector<LibraryFile>& out) {
    std::wstring name = v.GetW("name");
    if (name.empty()) return true;

    const json::Value* dl = v.Get("downloads");

    // maven 坐标 group:artifact:version[:classifier][@ext]
    std::vector<std::wstring> parts;
    {
        std::wstring n = name;
        size_t at = n.find(L'@');
        if (at != std::wstring::npos) n = n.substr(0, at);
        size_t p = 0;
        while (true) {
            size_t q = n.find(L':', p);
            if (q == std::wstring::npos) { parts.push_back(n.substr(p)); break; }
            parts.push_back(n.substr(p, q - p));
            p = q + 1;
        }
    }
    // 1.19 以后 natives 不再走老式 "natives"+"classifiers"，
    // 而是直接列成 org.lwjgl:lwjgl:3.3.3:natives-<os> 这样的普通库项
    // 只认当前平台的原生库；其他平台（windows-arm64 / x86 / macos / 另一 OS）
    // 一律跳过，否则会把错架构的原生文件混进同一个 natives 目录，JVM 加载时直接崩
    bool nativeCls = (parts.size() >= 4 && parts[3] == NativeClassifier());
    // 其他平台的 natives 包：既不解压也不放进 classpath（下了白占地方）
    bool otherNativePack = (parts.size() >= 4 && parts[3].compare(0, 8, L"natives-") == 0);
    if (otherNativePack && !nativeCls) return true;

    // 同 OS 多架构的 classifier（linux-aarch_64 / linux-x86_64 等）：异构包直接跳过
    std::wstring cls = parts.size() >= 4 ? parts[3] : L"";
    if (ClassifierArchMismatch(cls)) return true;

    LibraryFile art;
    art.name = name;
    const json::Value* a = dl ? dl->Get("artifact") : nullptr;
    if (a) {
        art.url  = a->GetW("url");
        art.sha1 = a->GetW("sha1");
        art.size = (unsigned long long)a->GetNum("size", 0);
        art.path = a->GetW("path");
    }
    // Fabric / Forge profile 常见写法：没有 downloads 段，仓库根写在顶层 "url"，
    // 坐标写在 "name" 上；sha1/size 也可能在顶层。
    const json::Value* repoV = v.Get("url");
    std::wstring repo = repoV ? repoV->WStr() : L"";
    if (art.path.empty()) art.path = MavenPath(name);
    if (art.sha1.empty()) art.sha1 = v.GetW("sha1");
    if (art.size == 0) art.size = (unsigned long long)v.GetNum("size", 0);
    if (art.url.empty() && !repo.empty()) art.url = JoinMavenUrl(repo, art.path);

    if (nativeCls) {
        if (!art.url.empty()) {
            art.native = true;                 // 解压 dll，不进 classpath
            art.excludes.push_back(L"META-INF");
            const json::Value* ex = v.Get("extract");
            const json::Value* list = ex ? ex->Get("exclude") : nullptr;
            if (list && list->IsArray())
                for (const json::Value& e : list->arr) art.excludes.push_back(e.WStr());
            out.push_back(art);
        }
        return true;
    }

    // path 非空就入库：Forge 等加载器的 client 包由安装器本地提供，profile 里 url 留空，
    // 这类库不需要重新下载，只在 classpath 里引用本地文件；下载阶段会按本地是否已存在跳过。
    if (!art.path.empty()) out.push_back(art);

    // ---- 老式 natives jar（1.12 及之前：natives.windows + classifiers）----
    const json::Value* natives = v.Get("natives");
    const json::Value* classifiers = dl ? dl->Get("classifiers") : nullptr;
    if (natives && classifiers) {
        std::wstring key = natives->GetW(WideToUtf8(CurrentOs()));
        size_t p = key.find(L"${arch}");
        if (p != std::wstring::npos) key.replace(p, 7, CurrentArch() == L"x86" ? L"32" : L"64");

        const json::Value* c = classifiers->Get(WideToUtf8(key));
        if (c) {
            LibraryFile nat;
            nat.name = name;
            nat.native = true;
            nat.path  = c->GetW("path");
            nat.url   = c->GetW("url");
            nat.sha1  = c->GetW("sha1");
            nat.size  = (unsigned long long)c->GetNum("size", 0);
            nat.excludes.push_back(L"META-INF");
            const json::Value* ex = v.Get("extract");
            const json::Value* list = ex ? ex->Get("exclude") : nullptr;
            if (list && list->IsArray())
                for (const json::Value& e : list->arr) nat.excludes.push_back(e.WStr());
            out.push_back(nat);
        }
    }
    return true;
}

static bool ParseVersionJson(const json::Value& root, VersionMeta& m, std::wstring& err) {
    err.clear();
    m.id = root.GetW("id");
    m.type = root.GetW("type");
    m.mainClass = root.GetW("mainClass");
    m.inheritsFrom = root.GetW("inheritsFrom");

    const json::Value* ai = root.Get("assetIndex");
    if (ai) {
        m.assetIndex = ai->GetW("id");
        m.assetIndexUrl = ai->GetW("url");
    }
    m.assetsLegacy = root.GetW("assets");

    const json::Value* dl = root.Get("downloads");
    const json::Value* client = dl ? dl->Get("client") : nullptr;
    if (client) {
        m.clientUrl  = client->GetW("url");
        m.clientSha1 = client->GetW("sha1");
        m.clientSize = (unsigned long long)client->GetNum("size", 0);
    }

    const json::Value* jv = root.Get("javaVersion");
    if (jv) m.javaMajor = (int)jv->GetNum("majorVersion", 8);

    const json::Value* log = root.Get("logging");
    const json::Value* logClient = log ? log->Get("client") : nullptr;
    if (logClient) {
        const json::Value* file = logClient->Get("file");
        if (file) {
            m.loggingFileId   = file->GetW("id");
            m.loggingFileUrl  = file->GetW("url");
            m.loggingFileSha1 = file->GetW("sha1");
        }
        m.loggingArgument = logClient->GetW("argument");
    }

    const json::Value* libs = root.Get("libraries");
    if (libs && libs->IsArray()) {
        for (const json::Value& lib : libs->arr) {
            if (!RulesAllow(lib.Get("rules"))) continue;
            ParseOneLibrary(lib, m.libs);
        }
    }
    return true;
}

bool LoadVersionMeta(const std::wstring& versionId, VersionMeta& out, std::wstring& err) {
    err.clear();
    out = VersionMeta();

    std::string raw;
    if (!ReadFileUtf8(VersionJsonPath(versionId), raw)) {
        err = L"找不到版本信息文件：" + VersionJsonPath(versionId) +
              L"\n请先在「下载中心」安装这个版本。";
        return false;
    }

    json::Value root;
    std::wstring jerr;
    if (!json::Parse(raw, root, &jerr)) {
        err = L"版本信息不是合法 JSON：" + jerr;
        return false;
    }

    VersionMeta local;
    if (!ParseVersionJson(root, local, err)) return false;
    if (local.id.empty()) local.id = versionId;

    out = local;

    // 单个 json 内部也可能把同一坐标原样列两遍（Forge profile 会在两个段重复出现
    // asm / guava / JarJarFileSystems 等）。按完整坐标 g:a:version[:classifier] 去重，
    // 保留先出现的一条；不同 classifier（如 forge 的 universal / client）坐标不同，照常保留。
    {
        std::vector<LibraryFile> dedup;
        std::vector<std::wstring> seen;
        for (const LibraryFile& lib : out.libs) {
            bool dup = false;
            for (const std::wstring& s : seen) if (s == lib.name) { dup = true; break; }
            if (!dup) { seen.push_back(lib.name); dedup.push_back(lib); }
        }
        out.libs.swap(dedup);
    }

    out.argRoots.clear();
    out.argRoots.push_back(root);   // 自己在前，父版本在后

    if (!local.inheritsFrom.empty()) {
        VersionMeta parent;
        if (!LoadVersionMeta(local.inheritsFrom, parent, err)) {
            err = L"加载父版本 " + local.inheritsFrom + L" 失败：" + err;
            return false;
        }
        // 库：自己的优先，父版本补齐。同名 group:artifact 视为同一条库，
        // 加载器（自己）的版本覆盖父版本——否则像 asm 9.6 / asm 9.10.1 这种
        // 跨版本同名包会同时进 classpath，被 Fabric Loader 判为重复 ASM 拒绝启动。
        // 判重必须同时比对 classifier：普通库与同 GA 的 natives-linux 原生库坐标不同，
        // 不能互相覆盖，否则原生库被去重丢掉、启动时找不到 .so。
        for (const LibraryFile& pl : parent.libs) {
            std::wstring plGa = MavenGA(pl.name);
            std::wstring plCls = MavenClassifier(pl.name);
            bool dup = false;
            for (const LibraryFile& ml : out.libs)
                if (MavenGA(ml.name) == plGa && MavenClassifier(ml.name) == plCls) { dup = true; break; }
            if (!dup) out.libs.push_back(pl);
        }
        if (out.mainClass.empty()) out.mainClass = parent.mainClass;
        if (out.assetIndex.empty()) {
            out.assetIndex = parent.assetIndex;
            out.assetIndexUrl = parent.assetIndexUrl;
            out.assetsLegacy = parent.assetsLegacy;
        }
        if (out.clientUrl.empty() && !parent.clientUrl.empty()) {
            out.clientUrl = parent.clientUrl;
            out.clientSha1 = parent.clientSha1;
            out.clientSize = parent.clientSize;
            // jar 在父版本目录里（父版本也可能是加载器，递归往上找）
            out.jarVersion = parent.jarVersion.empty() ? local.inheritsFrom : parent.jarVersion;
        }
        if (out.javaMajor == 8) out.javaMajor = parent.javaMajor;
        for (const json::Value& r : parent.argRoots) out.argRoots.push_back(r);
    }
    return true;
}

bool EnsureVersionJson(const std::wstring& versionId, bool useMirror, std::wstring& err) {
    err.clear();
    if (FileExists(VersionJsonPath(versionId))) return true;
    if (!EnsureDir(VersionDirPath(versionId))) {
        err = L"无法创建版本目录";
        return false;
    }

    // BMCLAPI 有全部版本的 json，官方清单里也有，但按 id 直接拿只有镜像站方便
    std::wstring url = L"https://bmclapi2.bangbang93.com/version/" + versionId + L"/" +
                       versionId + L".json";
    (void)useMirror;
    bool ok = HttpDownload(url, VersionJsonPath(versionId), nullptr, err);
    if (!ok) err = L"下载版本信息失败：" + err;
    return ok;
}

bool IsVersionInstalled(const std::wstring& versionId) {
    VersionMeta meta;
    std::wstring err;
    if (!LoadVersionMeta(versionId, meta, err)) return false;

    std::wstring owner = meta.jarVersion.empty() ? versionId : meta.jarVersion;
    std::wstring jar = Join(VersionDirPath(owner), owner + L".jar");
    return FileExists(jar);
}

// ============================================================
// 单个文件下载（镜像优先，官方兜底，可校验 sha1）
// ============================================================
static bool FetchFile(const std::wstring& url, const std::wstring& dest,
                      const std::wstring& sha1, bool verify, bool useMirror,
                      InstallReport& report, std::wstring& err) {
    err.clear();
    if (url.empty()) {
        err = L"缺少下载地址：" + FileNameOf(dest);
        return false;
    }
    if (FileExists(dest)) {
        if (!verify || sha1.empty()) {
            ++report.skipped;
            return true;
        }
        std::string actual;
        if (Sha1FileHex(dest, actual) && IEqualsAscii(actual, WideToUtf8(sha1))) {
            ++report.skipped;
            return true;
        }
        // 校验不过就删掉重下
        pal::RemoveFile(dest);
    }

    std::vector<std::wstring> candidates;
    if (useMirror) {
        std::wstring m = MirrorUrl(url);
        if (m != url) candidates.push_back(m);
    }
    candidates.push_back(url);

    std::wstring lastErr;
    for (const std::wstring& u : candidates) {
        std::wstring e;
        if (!HttpDownload(u, dest, nullptr, e)) { lastErr = e; continue; }
        if (verify && !sha1.empty()) {
            std::string actual;
            if (!Sha1FileHex(dest, actual) || !IEqualsAscii(actual, WideToUtf8(sha1))) {
                pal::RemoveFile(dest);
                lastErr = L"sha1 校验失败：" + FileNameOf(dest);
                continue;
            }
        }
        ++report.downloaded;
        report.bytes += GetFileSize(dest);
        return true;
    }
    err = lastErr.empty() ? L"下载失败：" + FileNameOf(dest) : lastErr;
    return false;
}

// ============================================================
// 安装
// ============================================================
bool InstallVersion(const std::wstring& versionId, const InstallOptions& opt,
                    const ProgressFn& progress, InstallReport& report, std::wstring& err) {
    err.clear();
    report = InstallReport();

    if (!EnsureVersionJson(versionId, opt.useMirror, err)) return false;

    VersionMeta meta;
    if (!LoadVersionMeta(versionId, meta, err)) return false;

    if (!EnsureDir(VersionDirPath(versionId)) || !EnsureDir(LibrariesDir()) ||
        !EnsureDir(AssetsDir()) || !EnsureDir(NativesDir(versionId))) {
        err = L"无法创建数据目录";
        return false;
    }

    auto tick = [&](int pct, const std::wstring& note) {
        if (progress) progress(pct < 0 ? 0 : (pct > 100 ? 100 : pct), note);
    };

    // ---------- 1. client.jar ----------
    tick(2, L"准备安装 " + versionId);
    std::wstring jarPath = Join(VersionDirPath(versionId), versionId + L".jar");
    if (!meta.clientUrl.empty()) {
        tick(5, L"下载客户端主文件…");
        if (!FetchFile(meta.clientUrl, jarPath, meta.clientSha1, opt.verifyHash,
                       opt.useMirror, report, err)) {
            err = L"客户端 jar 下载失败：" + err;
            return false;
        }
    }

    // ---------- 2. libraries ----------
    size_t libCount = meta.libs.size();
    size_t doneLibs = 0;
    for (const LibraryFile& lib : meta.libs) {
        if (lib.native) continue;
        std::wstring dest = Join(LibrariesDir(), lib.path);
        EnsureDir(dest.substr(0, dest.find_last_of(L"\\/")));
        if (lib.url.empty()) {
            // 安装器本地提供的库（如 Forge client.jar）：profile 不写下载地址，
            // 本地已落盘就直接进 classpath；缺失且无地址则记失败跳过。
            if (FileExists(dest) && GetFileSize(dest) > 0) { ++report.skipped; continue; }
            ++report.failed; continue;
        }
        if (!FetchFile(lib.url, dest, lib.sha1, opt.verifyHash, opt.useMirror, report, err)) {
            // 单个库失败不致命（有些老版本的库地址已经 404），记下来继续
            ++report.failed;
            continue;
        }
        ++doneLibs;
        tick(5 + (int)(doneLibs * 25 / (libCount ? libCount : 1)), L"库文件 " + lib.name);
    }

    // ---------- 3. natives ----------
    size_t nativeCount = 0;
    for (const LibraryFile& lib : meta.libs) if (lib.native) ++nativeCount;
    if (nativeCount > 0) {
        tick(32, L"下载并解压 natives…");
        for (const LibraryFile& lib : meta.libs) {
            if (!lib.native) continue;
            std::wstring jarN = Join(LibrariesDir(), lib.path);
            EnsureDir(jarN.substr(0, jarN.find_last_of(L"\\/")));
            if (!FetchFile(lib.url, jarN, lib.sha1, opt.verifyHash, opt.useMirror, report, err)) {
                ++report.failed;
                continue;
            }
            std::wstring e;
            std::wstring ndir = NativesDir(versionId);
            if (!ExtractZip(jarN, ndir, lib.excludes, e)) {
                err = e;   // natives 解不出来就真的起不来，直接失败
                return false;
            }
            FlattenDir(ndir, ndir);   // dll 全部摊到一层
        }
    }

    // ---------- 4. logging 配置（log4j 漏洞修复用的配置文件）----------
    if (!meta.loggingFileUrl.empty()) {
        std::wstring cfgDir = Join(AssetsDir(), L"log_configs");
        EnsureDir(cfgDir);
        std::wstring dest = Join(cfgDir, meta.loggingFileId.empty() ? L"client.xml" : meta.loggingFileId);
        FetchFile(meta.loggingFileUrl, dest, meta.loggingFileSha1, true, opt.useMirror, report, err);
    }

    // ---------- 5. assets ----------
    if (!opt.skipAssets && !meta.assetIndex.empty()) {
        std::wstring idxDir = Join(AssetsDir(), L"indexes");
        EnsureDir(idxDir);
        std::wstring idxPath = Join(idxDir, meta.assetIndex + L".json");
        if (!FileExists(idxPath)) {
            std::wstring idxUrl = meta.assetIndexUrl;   // 版本 json 里带官方地址，镜像会按镜像基址改写
            std::wstring e;
            if (!FetchFile(idxUrl, idxPath, L"", false, opt.useMirror, report, e)) {
                err = L"资源索引下载失败：" + e;
                return false;
            }
        }

        std::string raw;
        json::Value idx;
        if (ReadFileUtf8(idxPath, raw) && json::Parse(raw, idx, nullptr)) {
            const json::Value* objs = idx.Get("objects");
            if (objs && objs->IsObject()) {
                size_t total = objs->obj.size();
                std::vector<AssetJob> jobs;
                jobs.reserve(total);
                size_t skipped = 0;
                for (const auto& kv : objs->obj) {
                    std::wstring hash = kv.second.GetW("hash");
                    unsigned long long size = (unsigned long long)kv.second.GetNum("size", 0);
                    if (hash.size() < 2) continue;

                    std::wstring prefix = hash.substr(0, 2);
                    std::wstring dest = Join(Join(Join(AssetsDir(), L"objects"), prefix), hash);
                    if (FileExists(dest) && (size == 0 || GetFileSize(dest) == size)) {
                        ++skipped;
                        continue;
                    }
                    EnsureDir(Join(Join(AssetsDir(), L"objects"), prefix));
                    AssetJob j;
                    j.prefix = prefix;
                    j.hash = hash;
                    j.dest = dest;
                    jobs.push_back(j);
                }
                report.skipped += skipped;

                size_t done = skipped;
                size_t failAssets = 0;
                AssetPool pool;
                pool.jobs = &jobs;
                pool.useMirror = opt.useMirror;

                std::vector<std::thread> workers;
                const int wantWorkers = 8;
                for (int i = 0; i < wantWorkers && (size_t)i < jobs.size(); ++i)
                    workers.emplace_back(AssetWorkerProc, &pool);
                if (workers.empty() && !jobs.empty()) {   // 开不出线程就退回串行
                    AssetWorkerProc(&pool);
                }

                while (pool.okCount.load() + pool.badCount.load() < (long)jobs.size()) {
                    done = skipped + (size_t)pool.okCount.load() + (size_t)pool.badCount.load();
                    int pct = 40 + (int)(done * 58 / (total ? total : 1));
                    wchar_t note[160];
                    swprintf(note, 160, L"资源文件 %zu / %zu", done, total);
                    tick(pct, note);
                    std::this_thread::sleep_for(std::chrono::milliseconds(300));
                }
                for (auto& t : workers) if (t.joinable()) t.join();

                report.downloaded += (int)pool.okCount;
                report.bytes += 0;   // 体积另行统计，避免锁竞争
                failAssets = (size_t)pool.badCount;
                if (failAssets > 0) {
                    report.failed += (int)failAssets;
                }
            }
        }
    }

    // ---------- 6. 安装标记 ----------
    unsigned long long nowMs = (unsigned long long)
        std::chrono::steady_clock::now().time_since_epoch().count();
    std::wstring marker = L"version=" + versionId + L"\r\n" +
                          L"time=" + std::to_wstring(nowMs) + L"\r\n";
    WriteFileUtf8(Join(VersionDirPath(versionId), L".installed"), WideToUtf8(marker));

    tick(100, L"安装完成");
    return true;
}

} // namespace rb
