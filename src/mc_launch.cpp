#include "mc_launch.h"
#include "mc_install.h"
#include "jsonmini.h"
#include "pal.h"

#include <map>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <filesystem>

namespace rb {
namespace fs = std::filesystem;

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <cstdlib>
#endif

// ============================================================
// 命令行工具
// ============================================================
std::wstring QuoteArg(const std::wstring& s) {
    if (s.empty()) return L"\"\"";
    bool need = false;
    for (wchar_t c : s) {
        if (c == L' ' || c == L'\t' || c == L'"') { need = true; break; }
    }
    if (!need) return s;

    std::wstring out = L"\"";
    size_t backslashes = 0;
    for (wchar_t c : s) {
        if (c == L'\\') { ++backslashes; continue; }
        if (c == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
            backslashes = 0;
            continue;
        }
        out.append(backslashes, L'\\');
        backslashes = 0;
        out.push_back(c);
    }
    out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}

std::vector<std::wstring> SplitArgs(const std::wstring& line) {
    std::vector<std::wstring> out;
    std::wstring cur;
    bool inQuote = false;
    for (size_t i = 0; i < line.size(); ++i) {
        wchar_t c = line[i];
        if (c == L'"') { inQuote = !inQuote; continue; }
        if ((c == L' ' || c == L'\t') && !inQuote) {
            if (!cur.empty()) { out.push_back(cur); cur.clear(); }
            continue;
        }
        cur.push_back(c);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// ---------------- 找 Java ----------------
#ifdef _WIN32
std::wstring FindJava(const std::wstring& configured) {
    if (!configured.empty() && FileExists(configured)) return configured;

    const wchar_t* names[] = {L"javaw.exe", L"java.exe"};
    for (const wchar_t* n : names) {
        wchar_t found[MAX_PATH] = {0};
        if (SearchPathW(nullptr, n, nullptr, MAX_PATH, found, nullptr)) return found;
    }
    std::vector<std::wstring> found;
    const wchar_t* roots[] = {
        L"C:\\Program Files\\Java",
        L"C:\\Program Files (x86)\\Java",
        L"C:\\Program Files\\BellSoft",
        L"C:\\Program Files\\Eclipse Adoptium",
        L"C:\\Program Files\\Eclipse Foundation",
        L"C:\\Program Files\\Microsoft",
        L"C:\\Program Files\\Amazon Corretto",
        L"C:\\Program Files\\Zulu",
        L"C:\\Program Files\\Semeru",
        L"C:\\Program Files\\Common Files\\Oracle\\Java",
    };
    for (const wchar_t* root : roots) {
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW((std::wstring(root) + L"\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (fd.cFileName[0] == L'.') continue;
            std::wstring cand = std::wstring(root) + L"\\" + fd.cFileName + L"\\bin\\javaw.exe";
            if (FileExists(cand)) found.push_back(cand);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!found.empty()) {
        std::sort(found.begin(), found.end());
        return found.back();
    }
    return L"";
}
#else
static std::wstring FindInPath(const std::string& exe) {
    const char* path = std::getenv("PATH");
    if (!path) return L"";
    std::string sp = path;
    size_t p = 0;
    while (p < sp.size()) {
        size_t colon = sp.find(':', p);
        std::string dir = sp.substr(p, colon == std::string::npos ? std::string::npos : colon - p);
        if (!dir.empty()) {
            std::string cand = dir + "/" + exe;
            if (pal::FileExists(Utf8ToWide(cand))) return Utf8ToWide(cand);
        }
        if (colon == std::string::npos) break;
        p = colon + 1;
    }
    return L"";
}

std::wstring FindJava(const std::wstring& configured) {
    if (!configured.empty() && FileExists(configured)) return configured;

    // 1) PATH 里的 java / javaw
    for (const char* exe : {"java", "javaw"}) {
        std::wstring f = FindInPath(exe);
        if (!f.empty()) return f;
    }

    // 2) 常见 Linux JVM 安装目录
    const char* roots[] = {
        "/usr/lib/jvm", "/usr/java", "/opt", "/usr/lib64/jvm"
    };
    std::vector<std::wstring> found;
    for (const char* root : roots) {
        std::error_code ec;
        if (!fs::is_directory(root, ec)) continue;
        for (const auto& entry : fs::directory_iterator(root, ec)) {
            std::string cand = entry.path().string() + "/bin/java";
            struct stat st;
            if (stat(cand.c_str(), &st) == 0 && S_ISREG(st.st_mode))
                found.push_back(Utf8ToWide(cand));
        }
    }
    if (!found.empty()) {
        std::sort(found.begin(), found.end());
        return found.back();
    }
    return L"";
}
#endif

// ============================================================
// 规则（和安装器一致）
// ============================================================
static bool RuleMatches(const json::Value& rule) {
    const json::Value* os = rule.Get("os");
    if (os) {
        std::wstring name = os->GetW("name");
        if (!name.empty() && name != L"windows") return false;
        std::wstring arch = os->GetW("arch");
        if (!arch.empty() && arch != L"x86_64" && arch != L"amd64") return false;
    }
    const json::Value* feats = rule.Get("features");
    if (feats && feats->IsObject()) {
        for (const auto& kv : feats->obj)
            if (kv.second.IsBool() && kv.second.b) return false;
    }
    return true;
}

static bool RulesAllow(const json::Value* rules) {
    if (!rules || !rules->IsArray() || rules->arr.empty()) return true;
    bool allow = false;
    for (const json::Value& r : rules->arr) {
        if (!RuleMatches(r)) continue;
        allow = (r.GetW("action") == L"allow");
    }
    return allow;
}

// ============================================================
// 参数列表 → 字符串列表（处理对象形式的 {rules,value}）
// ============================================================
static void CollectArgs(const json::Value& list, std::vector<std::wstring>& out) {
    if (!list.IsArray()) return;
    for (const json::Value& item : list.arr) {
        if (item.IsString()) {
            out.push_back(item.WStr());
            continue;
        }
        if (!item.IsObject()) continue;
        if (!RulesAllow(item.Get("rules"))) continue;
        const json::Value* v = item.Get("value");
        if (!v) continue;
        if (v->IsString()) {
            out.push_back(v->WStr());
        } else if (v->IsArray()) {
            for (const json::Value& s : v->arr) if (s.IsString()) out.push_back(s.WStr());
        }
    }
}

// ============================================================
// 占位符替换
// ============================================================
static std::wstring Subst(const std::wstring& in, const std::map<std::wstring, std::wstring>& vars) {
    std::wstring out;
    size_t i = 0;
    while (i < in.size()) {
        if (in[i] == L'$' && i + 1 < in.size() && in[i + 1] == L'{') {
            size_t end = in.find(L'}', i + 2);
            if (end != std::wstring::npos) {
                std::wstring key = in.substr(i + 2, end - i - 2);
                auto it = vars.find(key);
                if (it != vars.end()) {
                    out += it->second;
                    i = end + 1;
                    continue;
                }
            }
        }
        out.push_back(in[i]);
        ++i;
    }
    return out;
}

// ============================================================
// 拼装
// ============================================================
bool BuildLaunchPlan(const std::wstring& versionId, const std::wstring& instanceName,
                     const Account& acc, const Config& cfg,
                     LaunchPlan& out, std::wstring& err) {
    err.clear();
    out = LaunchPlan();
    out.versionId = versionId;
    out.workingDir = InstanceDir(instanceName);

    if (!IsVersionInstalled(versionId)) {
        err = L"版本 " + versionId + L" 还没装好。\n先到「下载中心」选中它并点「安装」。";
        return false;
    }

    VersionMeta meta;
    if (!LoadVersionMeta(versionId, meta, err)) return false;

    std::wstring java = FindJava(cfg.javaPath);
    if (java.empty()) {
#ifdef _WIN32
        err = L"没找到 Java。\n请在「全局设置」里指定 javaw.exe 的路径（Java 17 或 21 最稳）。";
#else
        err = L"没找到 Java。\n请安装 JRE/JDK 17 或 21，或在「全局设置」里指定 java 路径。";
#endif
        return false;
    }
    out.javaExe = java;

    std::wstring versionDir = VersionDirPath(versionId);
    std::wstring jarOwner = meta.jarVersion.empty() ? versionId : meta.jarVersion;
    std::wstring jarDir = VersionDirPath(jarOwner);
    std::wstring clientJar = Join(jarDir, jarOwner + L".jar");

    std::wstring natives = NativesDir(versionId);
    if (!DirExists(natives) || meta.jarVersion.empty() == false) {
        if (!DirExists(natives) && DirExists(NativesDir(jarOwner)))
            natives = NativesDir(jarOwner);
    }
    std::wstring assetsRoot = AssetsDir();
    std::wstring assetsIndex = meta.assetIndex.empty()
        ? (meta.assetsLegacy.empty() ? L"legacy" : meta.assetsLegacy)
        : meta.assetIndex;

    // classpath 分隔符：Windows 用 ;，POSIX 用 :
    const wchar_t cpSep =
#ifdef _WIN32
        L';';
#else
        L':';
#endif

    // NeoForge 的客户端由安装器产出的 srg.jar（production client provider）提供，
    // 原版 versions/<mc>/<mc>.jar 不该再进类路径：否则 ModLauncher 11 会把它当成
    // 第二个自动模块（纯数字版本文件名按数字段推导成 _<mc>._<mc>._<mc>），与显式
    // minecraft 模块在 net.minecraft.obfuscate 包上冲突，启动抛 ResolutionException。
    // 判定依据：NeoForge 引导类为 cpw.mods.bootstraplauncher.BootstrapLauncher；
    // Forge(ForgeBootstrap) / Fabric(KnotClient) / 原版(Main) 仍保留 client.jar。
    bool neoForge = meta.mainClass.find(L"bootstraplauncher") != std::wstring::npos;

    std::wstring classpath;
    if (!neoForge) classpath = clientJar;
    for (const LibraryFile& lib : meta.libs) {
        if (lib.native) continue;
        std::wstring p = Join(LibrariesDir(), lib.path);
        if (!classpath.empty()) classpath += cpSep;
        classpath += p;
    }

    AuthLaunchArgs auth = BuildAuthLaunchArgs(acc);

    std::map<std::wstring, std::wstring> vars;
    vars[L"auth_player_name"]  = acc.name;
    vars[L"auth_uuid"]         = acc.uuid;
    vars[L"auth_access_token"] = acc.type == AccountType::Authlib && !acc.accessToken.empty()
                                     ? acc.accessToken : L"0";
    vars[L"auth_session"]      = vars[L"auth_access_token"];
    vars[L"user_type"]         = (acc.type == AccountType::Authlib && !acc.accessToken.empty())
                                     ? L"mojang" : L"legacy";
    vars[L"user_properties"]   = L"{}";
    vars[L"clientid"]          = L"";
    vars[L"auth_xuid"]         = L"";
    vars[L"version_name"]      = meta.id.empty() ? versionId : meta.id;
    vars[L"version_type"]      = meta.type.empty() ? L"release" : meta.type;
    vars[L"game_directory"]    = out.workingDir;
    vars[L"assets_root"]       = assetsRoot;
    vars[L"assets_index_name"] = assetsIndex;
    vars[L"natives_directory"] = natives;
    vars[L"classpath"]         = classpath;
    vars[L"launcher_name"]     = L"RockBoxLauncher";
    vars[L"launcher_version"]  = L"0.2.2";
    vars[L"library_directory"] = LibrariesDir();
    vars[L"classpath_separator"] = cpSep;

    std::vector<std::wstring> jvm;
    for (const std::wstring& a : auth.jvm) jvm.push_back(a);
    for (const std::wstring& a : SplitArgs(cfg.jvmArgs)) jvm.push_back(a);

    std::vector<std::wstring> jsonJvm;
    for (const json::Value& root : meta.argRoots) {
        const json::Value* args = root.Get("arguments");
        const json::Value* j = args ? args->Get("jvm") : nullptr;
        if (j && j->IsArray()) {
            std::vector<std::wstring> tmp;
            CollectArgs(*j, tmp);
            for (const std::wstring& t : tmp) jsonJvm.push_back(t);
        }
    }
    if (jsonJvm.empty()) {
        jsonJvm.push_back(L"-Djava.library.path=${natives_directory}");
        jsonJvm.push_back(L"-cp");
        jsonJvm.push_back(L"${classpath}");
    }
    for (const std::wstring& a : jsonJvm) jvm.push_back(Subst(a, vars));

    if (!meta.loggingArgument.empty() && !meta.loggingFileId.empty()) {
        std::wstring cfgFile = Join(Join(AssetsDir(), L"log_configs"), meta.loggingFileId);
        if (FileExists(cfgFile)) {
            std::wstring arg = meta.loggingArgument;
            size_t p = arg.find(L"${path}");
            if (p != std::wstring::npos) arg.replace(p, 7, cfgFile);
            jvm.insert(jvm.begin() + (int)auth.jvm.size(), arg);
        }
    }

    std::vector<std::wstring> game;
    bool gotGameArgs = false;
    for (const json::Value& root : meta.argRoots) {
        const json::Value* args = root.Get("arguments");
        const json::Value* g = args ? args->Get("game") : nullptr;
        if (g && g->IsArray()) {
            std::vector<std::wstring> tmp;
            CollectArgs(*g, tmp);
            if (!tmp.empty()) {
                for (const std::wstring& a : tmp) game.push_back(a);
                gotGameArgs = true;
            }
            continue;
        }
        std::wstring legacy = root.GetW("minecraftArguments");
        if (!legacy.empty()) {
            for (const std::wstring& a : SplitArgs(legacy)) game.push_back(a);
            gotGameArgs = true;
            break;
        }
    }
    if (!gotGameArgs) {
        for (const std::wstring& a : auth.game) game.push_back(a);
    }

    std::vector<std::wstring> gameFinal;
    for (const std::wstring& a : game) gameFinal.push_back(Subst(a, vars));

    out.args = jvm;
    for (const std::wstring& a : gameFinal) out.args.push_back(a);
    out.args.insert(out.args.begin() + (int)jvm.size(),
                    meta.mainClass.empty() ? L"net.minecraft.client.main.Main" : meta.mainClass);

    for (std::wstring& a : out.args) {
        if (a.size() >= 2 && a.front() == L'"' && a.back() == L'"') continue;
        a = QuoteArg(a);
    }
    return true;
}

std::wstring DefaultGameLogPath() {
    return Join(Join(DataDir(), L"logs"), L"game.log");
}

// ============================================================
// 日志尾部
// ============================================================
#ifdef _WIN32
static std::wstring ReadLogTail(const std::wstring& path, size_t maxBytes) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return L"";

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size)) { CloseHandle(h); return L""; }
    long long len = size.QuadPart;
    long long start = (len > (long long)maxBytes) ? len - (long long)maxBytes : 0;

    LARGE_INTEGER off{};
    off.QuadPart = start;
    SetFilePointerEx(h, off, nullptr, FILE_BEGIN);

    std::string data;
    data.resize((size_t)(len - start));
    DWORD got = 0;
    if (data.size()) ReadFile(h, data.data(), (DWORD)data.size(), &got, nullptr);
    data.resize(got);
    CloseHandle(h);
    return Utf8ToWide(data);
}
#else
static std::wstring ReadLogTail(const std::wstring& path, size_t maxBytes) {
    std::ifstream f(WideToUtf8(path), std::ios::binary | std::ios::ate);
    if (!f) return L"";
    long long len = (long long)f.tellg();
    long long start = (len > (long long)maxBytes) ? len - (long long)maxBytes : 0;
    f.seekg(start);
    std::string data;
    char buf[4096];
    while (f) {
        f.read(buf, sizeof(buf));
        data.append(buf, (size_t)f.gcount());
    }
    return Utf8ToWide(data);
}
#endif

// ============================================================
// 拉起进程
// ============================================================
#ifdef _WIN32
bool LaunchGameLogged(const LaunchPlan& plan, const std::wstring& logPath,
                      std::wstring& err, unsigned long waitMs, ProcHandle* outProcess) {
    err.clear();
    if (!EnsureDir(plan.workingDir)) {
        err = L"无法创建实例目录：" + plan.workingDir;
        return false;
    }
    size_t slash = logPath.find_last_of(L'\\');
    if (slash != std::wstring::npos) EnsureDir(logPath.substr(0, slash));

    std::wstring cmd = QuoteArg(plan.javaExe);
    for (const std::wstring& a : plan.args) cmd += L" " + a;

    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');

    HANDLE hLog = CreateFileW(logPath.c_str(), GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hLog == INVALID_HANDLE_VALUE) {
        err = L"无法创建日志文件：" + logPath;
        return false;
    }

    std::string head = "=== RockBox 启动 ===\r\n";
    head += "java: " + WideToUtf8(plan.javaExe) + "\r\n";
    head += "命令行: " + WideToUtf8(cmd) + "\r\n\r\n";
    DWORD wrote = 0;
    WriteFile(hLog, head.data(), (DWORD)head.size(), &wrote, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hLog;
    si.hStdError = hLog;
    si.hStdInput = nullptr;

    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(plan.javaExe.c_str(), buf.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW, nullptr, plan.workingDir.c_str(), &si, &pi)) {
        DWORD e = GetLastError();
        CloseHandle(hLog);
        wchar_t b[256];
        swprintf(b, 256, L"启动失败（错误码 %lu）", e);
        err = b;
        return false;
    }
    CloseHandle(hLog);
    CloseHandle(pi.hThread);

    if (waitMs) {
        DWORD w = WaitForSingleObject(pi.hProcess, waitMs);
        if (w == WAIT_OBJECT_0) {
            DWORD code = 0;
            GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hProcess);
            std::wstring tail = ReadLogTail(logPath, 6000);
            wchar_t head2[512];
            swprintf(head2, 512, L"游戏进程刚启动就退出了（退出码 %lu）。\n\n日志：", code);
            err = head2 + logPath + L"\n\n" + tail;
            return false;
        }
    }

    if (outProcess) *outProcess = pi.hProcess;
    else CloseHandle(pi.hProcess);
    return true;
}
#else
static std::string UnquoteArg(const std::wstring& w) {
    std::string s = WideToUtf8(w);
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        std::string inner = s.substr(1, s.size() - 2);
        std::string out;
        for (size_t i = 0; i < inner.size(); ++i) {
            if (inner[i] == '\\' && i + 1 < inner.size()) out.push_back(inner[++i]);
            else out.push_back(inner[i]);
        }
        return out;
    }
    return s;
}

bool LaunchGameLogged(const LaunchPlan& plan, const std::wstring& logPath,
                      std::wstring& err, unsigned long waitMs, ProcHandle* outProcess) {
    err.clear();
    if (!EnsureDir(plan.workingDir)) {
        err = L"无法创建实例目录：" + plan.workingDir;
        return false;
    }
    size_t slash = logPath.find_last_of(L"\\/");
    if (slash != std::wstring::npos) EnsureDir(logPath.substr(0, slash));

    // 日志头先写进去
    std::string head = "=== RockBox 启动 ===\n";
    head += "java: " + WideToUtf8(plan.javaExe) + "\n";
    head += "命令行: ";
    for (const std::wstring& a : plan.args) head += WideToUtf8(a) + " ";
    head += "\n\n";
    WriteFileUtf8(logPath, head);

    std::vector<std::string> args;
    args.push_back(WideToUtf8(plan.javaExe));
    for (const std::wstring& a : plan.args) args.push_back(UnquoteArg(a));

    pid_t pid = fork();
    if (pid < 0) {
        err = L"fork 失败，无法启动游戏";
        return false;
    }
    if (pid == 0) {
        { int rc = chdir(WideToUtf8(plan.workingDir).c_str()); (void)rc; }
        int lf = open(WideToUtf8(logPath).c_str(), O_WRONLY | O_APPEND, 0644);
        if (lf >= 0) { dup2(lf, STDOUT_FILENO); dup2(lf, STDERR_FILENO); close(lf); }

        std::vector<char*> cargv;
        for (auto& a : args) cargv.push_back(a.data());
        cargv.push_back(nullptr);
        execvp(cargv[0], cargv.data());
        _exit(127);
    }

    bool exited = false;
    int exitCode = -1;
    if (waitMs) {
        auto t0 = std::chrono::steady_clock::now();
        int st = 0;
        while (true) {
            pid_t r = waitpid(pid, &st, WNOHANG);
            if (r == pid) {
                exited = true;
                exitCode = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
                break;
            }
            auto el = std::chrono::steady_clock::now() - t0;
            if ((unsigned long)std::chrono::duration_cast<std::chrono::milliseconds>(el).count() > waitMs)
                break;
            usleep(100 * 1000);
        }
    }

    if (exited) {
        std::wstring tail = ReadLogTail(logPath, 6000);
        wchar_t head2[512];
        swprintf(head2, 512, L"游戏进程刚启动就退出了（退出码 %d）。\n\n日志：", exitCode);
        err = head2 + logPath + L"\n\n" + tail;
        return false;
    }

    if (outProcess) *outProcess = (ProcHandle)pid;
    return true;
}
#endif

bool LaunchGame(const LaunchPlan& plan, std::wstring& err, ProcHandle* outProcess) {
    return LaunchGameLogged(plan, DefaultGameLogPath(), err, 0, outProcess);
}

} // namespace rb
