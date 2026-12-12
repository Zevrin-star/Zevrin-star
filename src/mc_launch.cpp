#include "mc_launch.h"
#include "mc_install.h"
#include "jsonmini.h"

#include <map>
#include <algorithm>

namespace rb {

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

std::wstring FindJava(const std::wstring& configured) {
    if (!configured.empty() && FileExists(configured)) return configured;

    const wchar_t* names[] = {L"javaw.exe", L"java.exe"};
    for (const wchar_t* n : names) {
        wchar_t found[MAX_PATH] = {0};
        if (SearchPathW(nullptr, n, nullptr, MAX_PATH, found, nullptr)) return found;
    }
    // 扫描常见安装目录：Program Files 下每个厂商目录的子目录里找 bin\javaw.exe
    // （Linux 侧交叉编译用 mingw，这里只用 Win32 API）
    struct Root { const wchar_t* dir; };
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
        std::sort(found.begin(), found.end());   // 名字里带版本号，取字典序最大的那个
        return found.back();
    }
    return L"";
}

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
        err = L"没找到 Java。\n请在「全局设置」里指定 javaw.exe 的路径（Java 17 或 21 最稳）。";
        return false;
    }
    out.javaExe = java;

    std::wstring versionDir = VersionDirPath(versionId);
    // 加载器版本（Fabric/Forge）自己没有 client.jar，用父版本目录里的
    std::wstring jarOwner = meta.jarVersion.empty() ? versionId : meta.jarVersion;
    std::wstring jarDir = VersionDirPath(jarOwner);
    std::wstring clientJar = Join(jarDir, jarOwner + L".jar");

    std::wstring natives = NativesDir(versionId);
    if (!DirExists(natives) || meta.jarVersion.empty() == false) {
        // 加载器版本目录里没有 natives：退回父版本的（原版安装时解压在那里）
        if (!DirExists(natives) && DirExists(NativesDir(jarOwner)))
            natives = NativesDir(jarOwner);
    }
    std::wstring assetsRoot = AssetsDir();
    std::wstring assetsIndex = meta.assetIndex.empty()
        ? (meta.assetsLegacy.empty() ? L"legacy" : meta.assetsLegacy)
        : meta.assetIndex;

    // classpath：客户端 jar + 所有普通库（绝对路径，用 ; 分隔）
    std::wstring classpath = clientJar;
    for (const LibraryFile& lib : meta.libs) {
        if (lib.native) continue;
        std::wstring p = Join(LibrariesDir(), lib.path);
        classpath += L";" + p;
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
    vars[L"classpath_separator"] = L";";

    // ---------- JVM 参数 ----------
    std::vector<std::wstring> jvm;
    // 1) 皮肤站的 javaagent 必须放在 -cp 之前
    for (const std::wstring& a : auth.jvm) jvm.push_back(a);

    // 2) 用户在全局设置里写的内存等参数
    for (const std::wstring& a : SplitArgs(cfg.jvmArgs)) jvm.push_back(a);

    // 3) 版本 json 里的 arguments.jvm（含 -cp）
    // 加载器版本（Fabric）自己会带一小段 jvm 参数（比如 -DFabricMcEmu），
    // 而 -cp / -Djava.library.path 在父版本里，所以要把各层拼起来，不能只取第一层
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
        // 老版本（1.12 及以前）没有 arguments，用固定的一套
        jsonJvm.push_back(L"-Djava.library.path=${natives_directory}");
        jsonJvm.push_back(L"-cp");
        jsonJvm.push_back(L"${classpath}");
    }
    for (const std::wstring& a : jsonJvm) jvm.push_back(Subst(a, vars));

    // 4) log4j 配置（如果有）
    if (!meta.loggingArgument.empty() && !meta.loggingFileId.empty()) {
        std::wstring cfgFile = Join(Join(AssetsDir(), L"log_configs"), meta.loggingFileId);
        if (FileExists(cfgFile)) {
            std::wstring arg = meta.loggingArgument;
            size_t p = arg.find(L"${path}");
            if (p != std::wstring::npos) arg.replace(p, 7, cfgFile);
            jvm.insert(jvm.begin() + (int)auth.jvm.size(), arg);
        }
    }

    // ---------- 游戏参数 ----------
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
        // 极端情况：json 里什么参数都没有，用账号参数兜底
        for (const std::wstring& a : auth.game) game.push_back(a);
    }

    std::vector<std::wstring> gameFinal;
    for (const std::wstring& a : game) gameFinal.push_back(Subst(a, vars));

    // ---------- 组装 ----------
    out.args = jvm;
    for (const std::wstring& a : gameFinal) out.args.push_back(a);
    // mainClass 在 -cp 之后，Mojang 的 jvm 参数里 -cp 是最后一个，所以直接接上
    out.args.insert(out.args.begin() + (int)jvm.size(),
                    meta.mainClass.empty() ? L"net.minecraft.client.main.Main" : meta.mainClass);

    // 统一加引号（已经带引号的不重复加）
    for (std::wstring& a : out.args) {
        if (a.size() >= 2 && a.front() == L'"' && a.back() == L'"') continue;
        a = QuoteArg(a);
    }
    return true;
}

std::wstring DefaultGameLogPath() {
    return Join(Join(DataDir(), L"logs"), L"game.log");
}

// 读日志尾部（UTF-8 文本），拿不到就返回空串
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

bool LaunchGameLogged(const LaunchPlan& plan, const std::wstring& logPath,
                      std::wstring& err, DWORD waitMs, HANDLE* outProcess) {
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
        swprintf_s(b, L"启动失败（错误码 %lu）", e);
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
            swprintf_s(head2, L"游戏进程刚启动就退出了（退出码 %lu）。\n\n日志：", code);
            err = head2 + logPath + L"\n\n" + tail;
            return false;
        }
    }

    if (outProcess) *outProcess = pi.hProcess;
    else CloseHandle(pi.hProcess);
    return true;
}

bool LaunchGame(const LaunchPlan& plan, std::wstring& err, HANDLE* outProcess) {
    return LaunchGameLogged(plan, DefaultGameLogPath(), err, 0, outProcess);
}

} // namespace rb
