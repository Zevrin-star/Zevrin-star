#include "mod_loader.h"
#include "core.h"
#include "mc_install.h"
#include "jsonmini.h"
#include "zipfix.h"
#include "mc_launch.h"

#include <cstdio>
#include <cstdlib>

namespace rb {

// ============================================================
// Fabric
// ============================================================
bool ListFabricLoaders(const std::wstring& mcVersion, std::vector<std::wstring>& out,
                       std::wstring& err) {
    out.clear();
    err.clear();

    std::string body;
    std::wstring url = L"https://meta.fabricmc.net/v2/versions/loader/" + mcVersion;
    if (!HttpGet(url, body, err)) return false;

    json::Value root;
    if (!json::Parse(body, root, nullptr) || !root.IsArray()) {
        err = L"Fabric 返回的版本列表格式不对";
        return false;
    }
    for (const json::Value& item : root.arr) {
        const json::Value* loader = item.Get("loader");
        std::wstring v = loader ? loader->GetW("version") : item.GetW("version");
        if (!v.empty()) out.push_back(v);
    }
    if (out.empty()) { err = L"没有找到适配 " + mcVersion + L" 的 Fabric 版本"; return false; }
    return true;
}

bool InstallFabric(const std::wstring& mcVersion, const std::wstring& loaderVersion,
                   const ProgressFn& progress, std::wstring& outVersionId, std::wstring& err) {
    err.clear();
    outVersionId.clear();

    auto tick = [&](int pct, const std::wstring& note) {
        if (progress) progress(pct, note);
    };

    std::wstring loader = loaderVersion;
    if (loader.empty()) {
        tick(5, L"查询 Fabric 版本…");
        std::vector<std::wstring> list;
        if (!ListFabricLoaders(mcVersion, list, err)) return false;
        loader = list.front();
    }

    tick(20, L"下载 Fabric 配置（loader " + loader + L"）…");
    std::string body;
    std::wstring url = L"https://meta.fabricmc.net/v2/versions/loader/" + mcVersion + L"/" +
                       loader + L"/profile/json";
    std::wstring e;
    if (!HttpGet(url, body, e)) {
        err = L"获取 Fabric 配置失败：" + e;
        return false;
    }

    json::Value root;
    std::wstring jerr;
    if (!json::Parse(body, root, &jerr)) {
        err = L"Fabric 配置不是合法 JSON：" + jerr;
        return false;
    }

    std::wstring id = root.GetW("id");
    if (id.empty()) id = L"fabric-loader-" + loader + L"-" + mcVersion;

    std::wstring dir = VersionDirPath(id);
    if (!EnsureDir(dir)) { err = L"无法创建版本目录"; return false; }

    // 原样保存（Fabric 的 json 里 inheritsFrom 指向原版，启动时会自己合并）
    if (!WriteFileUtf8(Join(dir, id + L".json"), body)) {
        err = L"写入 Fabric 版本文件失败";
        return false;
    }

    tick(100, L"Fabric 安装完成");
    outVersionId = id;
    return true;
}

// ============================================================
// Forge
// ============================================================
bool GetForgeRecommended(const std::wstring& mcVersion, std::wstring& outVersion,
                         std::wstring& err) {
    outVersion.clear();
    err.clear();

    std::string body;
    std::wstring promoErr;
    bool havePromo = false;

    // 1) 官方推荐清单（国内网络有时连不上，失败就退到 maven 元数据）
    if (HttpGet(L"https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json",
                body, promoErr)) {
        json::Value root;
        if (json::Parse(body, root, nullptr)) {
            const json::Value* promo = root.Get("promotions");
            if (promo && promo->IsObject()) {
                std::wstring rec = promo->GetW(WideToUtf8(mcVersion) + "-recommended");
                if (rec.empty()) rec = promo->GetW(WideToUtf8(mcVersion) + "-latest");
                if (!rec.empty()) { outVersion = rec; return true; }
                havePromo = true;
            }
        }
    }

    // 2) maven-metadata.xml：列出所有 Forge 版本，挑 <mc>- 前缀里构建号最大的那个
    std::string xml;
    std::wstring mErr;
    if (!HttpGet(L"https://maven.minecraftforge.net/net/minecraftforge/forge/maven-metadata.xml",
                 xml, mErr)) {
        err = havePromo ? (L"Minecraft " + mcVersion + L" 没有可用的 Forge 版本")
                        : (L"取 Forge 版本列表失败：" + (promoErr.empty() ? mErr : promoErr));
        return false;
    }

    std::string prefix = WideToUtf8(mcVersion) + "-";
    std::vector<std::string> builds;
    size_t p = 0;
    while ((p = xml.find("<version>", p)) != std::string::npos) {
        size_t e = xml.find("</version>", p);
        if (e == std::string::npos) break;
        std::string v = xml.substr(p + 9, e - p - 9);
        p = e + 10;
        if (v.size() > prefix.size() && v.compare(0, prefix.size(), prefix) == 0)
            builds.push_back(v.substr(prefix.size()));
    }
    if (builds.empty()) {
        err = L"Minecraft " + mcVersion + L" 没有可用的 Forge 版本";
        return false;
    }

    auto cmp = [](const std::string& a, const std::string& b) {
        size_t ia = 0, ib = 0;
        while (ia < a.size() || ib < b.size()) {
            size_t ea = a.find('.', ia), eb = b.find('.', ib);
            if (ea == std::string::npos) ea = a.size();
            if (eb == std::string::npos) eb = b.size();
            int na = std::atoi(a.substr(ia, ea - ia).c_str());
            int nb = std::atoi(b.substr(ib, eb - ib).c_str());
            if (na != nb) return na < nb;
            ia = ea + 1; ib = eb + 1;
        }
        return false;
    };
    std::string best = builds.front();
    for (const std::string& b : builds) if (cmp(best, b)) best = b;

    outVersion = Utf8ToWide(best);
    return true;
}

bool InstallForge(const std::wstring& mcVersion, const std::wstring& forgeVersion,
                  const std::wstring& javaExe, const ProgressFn& progress,
                  std::wstring& outVersionId, std::wstring& err) {
    err.clear();
    outVersionId.clear();

    auto tick = [&](int pct, const std::wstring& note) {
        if (progress) progress(pct, note);
    };

    std::wstring forge = forgeVersion;
    if (forge.empty()) {
        tick(5, L"查询 Forge 推荐版本…");
        if (!GetForgeRecommended(mcVersion, forge, err)) return false;
    }

    std::wstring java = FindJava(javaExe);
    if (java.empty()) {
        err = L"Forge 的安装器需要 Java 才能运行。\n请先在「全局设置」里指定 javaw.exe 的路径。";
        return false;
    }

    std::wstring pairId = mcVersion + L"-" + forge;
    std::wstring fileName = L"forge-" + pairId + L"-installer.jar";
    std::wstring installer = Join(CacheDir(), fileName);
    EnsureDir(CacheDir());

    // Forge 的 installer 不大，几 MB
    tick(15, L"下载 Forge 安装器…");
    std::vector<std::wstring> urls = {
        L"https://bmclapi2.bangbang93.com/maven/net/minecraftforge/forge/" + pairId + L"/" + fileName,
        L"https://maven.minecraftforge.net/net/minecraftforge/forge/" + pairId + L"/" + fileName,
    };
    std::wstring lastErr;
    bool got = false;
    for (const std::wstring& u : urls) {
        std::wstring e;
        if (HttpDownload(u, installer, nullptr, e)) { got = true; break; }
        lastErr = e;
    }
    if (!got) { err = L"下载 Forge 安装器失败：" + lastErr; return false; }

    // Forge installer 认为自己在 .minecraft 里工作，而 rb-data 正好是同样的结构
    // （versions/ + libraries/ + assets/），所以直接把工作目录设成 rb-data
    std::wstring profile = Join(DataDir(), L"launcher_profiles.json");
    if (!FileExists(profile)) {
        WriteFileUtf8(profile,
            "{\"profiles\":{},\"selectedProfile\":\"\",\"clientToken\":\"\","
            "\"launcherVersion\":{\"name\":\"RockBox\",\"format\":21}}");
    }

    tick(30, L"运行 Forge 安装器（可能要一两分钟）…");

    std::wstring cmd = QuoteArg(java) + L" -jar " + QuoteArg(installer) + L" --installClient";
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(java.c_str(), buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, DataDir().c_str(), &si, &pi)) {
        err = L"启动 Forge 安装器失败（错误码 " + std::to_wstring(GetLastError()) + L"）";
        return false;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (code != 0) {
        wchar_t b[200];
        swprintf_s(b, L"Forge 安装器返回失败（退出码 %lu）。\n"
                      L"日志一般在 rb-data/logs 或安装器输出的控制台里。", code);
        err = b;
        return false;
    }

    // 装好后 Forge 会在 versions/ 下生成一个 <mc>-forge-<ver> 目录，认一下
    tick(80, L"检查 Forge 安装结果…");
    std::wstring candidate = mcVersion + L"-forge-" + forge;
    if (FileExists(Join(VersionDirPath(candidate), candidate + L".json"))) {
        outVersionId = candidate;
    } else {
        // 名字可能不一样，扫一遍 versions/
        std::wstring pattern = Join(VersionsDir(), L"*");
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                std::wstring name = fd.cFileName;
                if (name.find(L"forge") == std::wstring::npos) continue;
                if (FileExists(Join(VersionDirPath(name), name + L".json"))) outVersionId = name;
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }

    if (outVersionId.empty()) {
        err = L"Forge 安装器跑完了，但没在 rb-data/versions 里找到生成的文件。\n"
              L"可以打开实例目录检查，或者改用 Fabric。";
        return false;
    }
    tick(100, L"Forge 安装完成");
    return true;
}


// ============================================================
// NeoForge / Quilt（都是「下载 installer → 用 java 跑 → 扫 versions/」）
// ============================================================
static bool MavenAllVersions(const std::vector<std::wstring>& urls,
                             std::vector<std::string>& out, std::wstring& err) {
    out.clear();
    std::string xml;
    std::wstring lastErr;
    bool got = false;
    for (const std::wstring& u : urls) {
        std::wstring e;
        if (HttpGet(u, xml, e)) { got = true; break; }
        if (!e.empty()) lastErr = e;
    }
    if (!got) {
        err = lastErr.empty() ? std::wstring(L"网络不通") : lastErr;
        return false;
    }
    size_t p = 0;
    while ((p = xml.find("<version>", p)) != std::string::npos) {
        size_t e = xml.find("</version>", p);
        if (e == std::string::npos) break;
        std::string v = xml.substr(p + 9, e - p - 9);
        p = e + 10;
        if (!v.empty()) out.push_back(v);
    }
    return !out.empty();
}

// 点分版本号比较：a 是否比 b 大
static bool DottedGreater(const std::string& a, const std::string& b) {
    size_t ia = 0, ib = 0;
    while (ia < a.size() || ib < b.size()) {
        size_t ea = a.find('.', ia), eb = b.find('.', ib);
        if (ea == std::string::npos) ea = a.size();
        if (eb == std::string::npos) eb = b.size();
        int na = std::atoi(a.substr(ia, ea - ia).c_str());
        int nb = std::atoi(b.substr(ib, eb - ib).c_str());
        if (na != nb) return na > nb;
        ia = ea + 1; ib = eb + 1;
    }
    return false;
}

// MC 版本 → NeoForge 版本前缀：NeoForge 的号是 <mcMinor>.<mcPatch>.<build>
//   1.21.4 → "21.4."，1.21 → "21.0."，1.20.6 → "20.6."
static std::string NeoForgePrefix(const std::wstring& mcVersion) {
    std::string v = WideToUtf8(mcVersion);
    if (v.size() >= 2 && v[0] == '1' && v[1] == '.') v = v.substr(2);
    if (v.find('.') == std::string::npos) return v + ".0.";
    return v + ".";
}

bool GetNeoForgeVersion(const std::wstring& mcVersion, std::wstring& outVersion,
                        std::wstring& err) {
    outVersion.clear();
    err.clear();

    std::vector<std::string> all;
    std::wstring e;
    if (!MavenAllVersions({L"https://bmclapi2.bangbang93.com/maven/net/neoforged/neoforge/"
                           L"maven-metadata.xml",
                           L"https://maven.neoforged.net/releases/net/neoforged/neoforge/"
                           L"maven-metadata.xml"}, all, e)) {
        err = L"取 NeoForge 版本列表失败：" + (e.empty() ? std::wstring(L"网络不通") : e);
        return false;
    }

    std::string prefix = NeoForgePrefix(mcVersion);
    std::string best;
    for (const std::string& v : all) {
        if (v.size() <= prefix.size()) continue;
        if (v.compare(0, prefix.size(), prefix) != 0) continue;
        if (v.find('-') != std::string::npos || v.find('+') != std::string::npos) continue;
        if (best.empty() || DottedGreater(v, best)) best = v;
    }
    if (best.empty()) {
        err = L"NeoForge 没有适配 Minecraft " + mcVersion + L" 的版本。\n"
              L"（NeoForge 从 1.20.2 起才由 Neoforged 自己发版，更早的版本没有它）";
        return false;
    }
    outVersion = Utf8ToWide(best);
    return true;
}

// 安装器都要求工作目录里有 launcher_profiles.json；rb-data 本身是 .minecraft 的结构
static void EnsureLauncherProfiles() {
    std::wstring profile = Join(DataDir(), L"launcher_profiles.json");
    if (!FileExists(profile)) {
        WriteFileUtf8(profile,
            "{\"profiles\":{},\"selectedProfile\":\"\",\"clientToken\":\"\","
            "\"launcherVersion\":{\"name\":\"RockBox\",\"format\":21}}");
    }
}

static bool RunJavaInstaller(const std::wstring& java, const std::wstring& jar,
                             const std::wstring& args, std::wstring& err) {
    std::wstring cmd = QuoteArg(java) + L" -jar " + QuoteArg(jar) + L" " + args;
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(java.c_str(), buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, DataDir().c_str(), &si, &pi)) {
        err = L"启动安装器失败（错误码 " + std::to_wstring(GetLastError()) + L"）";
        return false;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (code != 0) {
        err = L"安装器返回失败（退出码 " + std::to_wstring(code) + L"）。\n"
              L"多数是 Java 版本不对：1.21 之后需要 Java 21+。";
        return false;
    }
    return true;
}

// 装完后去 versions/ 里认一下刚生成的目录（名字里带关键字）
static std::wstring FindVersionDirByKeyword(const std::wstring& keyword) {
    std::wstring found;
    std::wstring pattern = Join(VersionsDir(), L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return found;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        std::wstring name = fd.cFileName;
        if (name.find(keyword) == std::wstring::npos) continue;
        if (FileExists(Join(VersionDirPath(name), name + L".json"))) found = name;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}


// NeoForge 安装器会把库地址写死在 install_profile.json 里（maven.neoforged.net），
// 国内直连超时；而它自带的重定向下载在部分 CDN 节点上会被 reset。
// 所以先把 install_profile 里每个库用我们自己的下载器拉到 rb-data/libraries，
// 安装器再跑时看到「文件已存在、校验通过」就跳过下载。
static bool PrefetchNeoForgeLibraries(const std::wstring& installerJar,
                                      const std::wstring& mirrorBase,
                                      const ProgressFn& progress,
                                      std::wstring& err) {
    std::string raw;
    std::wstring jarU8err;
    if (!ReadJarEntry(WideToUtf8(installerJar), "install_profile.json", raw, jarU8err)) {
        err = L"读安装器里的 install_profile.json 失败：" + jarU8err;
        return false;
    }
    std::wstring libRoot = Join(DataDir(), L"libraries");
    EnsureDir(libRoot);

    struct Item { std::wstring dst; std::string url; std::string path; };
    std::vector<Item> items;

    // 两条 JSON 都要备：install_profile 是安装时跑的处理器依赖，version 是启动时用的库
    const char* entries[] = {"install_profile.json", "version.json"};
    for (const char* ent : entries) {
        std::string jraw;
        std::wstring rerr;
        if (!ReadJarEntry(WideToUtf8(installerJar), ent, jraw, rerr)) continue;
        json::Value doc;
        std::wstring jerr;
        if (!json::Parse(jraw, doc, &jerr)) continue;
        const json::Value* libs = doc.Get("libraries");
        if (!libs || libs->type != json::Type::Array) continue;
        for (const json::Value& lib : libs->arr) {
            const json::Value* dl = lib.Get("downloads");
            const json::Value* art = dl ? dl->Get("artifact") : nullptr;
            if (!art) continue;
            const json::Value* pv = art->Get("path");
            const json::Value* uv = art->Get("url");
            std::string path = pv ? pv->str : std::string();
            std::string url = uv ? uv->str : std::string();
            if (path.empty() || url.empty()) continue;
            Item it;
            it.path = path;
            it.url = url;
            it.dst = Join(libRoot, Utf8ToWide(path));
            items.push_back(it);
        }
    }
    if (items.empty()) { err = L"安装器里没找到依赖库清单"; return false; }

    size_t total = items.size(), done = 0, fail = 0;
    std::wstring firstErr;
    for (const Item& it : items) {
        ++done;
        if (progress) {
            int pct = (int)(20 + 46 * done / total);
            progress(pct, L"准备 NeoForge 依赖 " + std::to_wstring(done) + L"/" + std::to_wstring(total));
        }
        std::wstring dir = it.dst;
        size_t sep = dir.find_last_of(L"\\/");
        if (sep != std::wstring::npos) EnsureDir(dir.substr(0, sep));

        WIN32_FILE_ATTRIBUTE_DATA fa{};
        if (GetFileAttributesExW(it.dst.c_str(), GetFileExInfoStandard, &fa) &&
            fa.nFileSizeLow > 0) continue;

        std::string u = it.url;
        std::string prefix1 = "https://maven.neoforged.net/releases";
        std::string prefix2 = "https://maven.neoforged.net";
        if (u.rfind(prefix1, 0) == 0) u = WideToUtf8(mirrorBase) + u.substr(prefix1.size());
        else if (u.rfind(prefix2, 0) == 0) u = WideToUtf8(mirrorBase) + u.substr(prefix2.size());

        bool got = false;
        std::wstring lastErr;
        for (int attempt = 0; attempt < 3 && !got; ++attempt) {   // 镜像 CDN 节点偶发断流，重试 3 次
            std::wstring de;
            got = HttpDownload(Utf8ToWide(u), it.dst, nullptr, de);
            lastErr = de;
        }
        if (!got) {
            ++fail;
            if (firstErr.empty()) firstErr = L"下载 " + Utf8ToWide(it.path) + L" 失败：" + lastErr;
        }
    }
    if (fail && done == fail) {
        err = firstErr.empty() ? std::wstring(L"NeoForge 依赖全部下载失败") : firstErr;
        return false;
    }
    return true;
}

bool InstallNeoForge(const std::wstring& mcVersion, const std::wstring& neoforgeVersion,
                     const std::wstring& javaExe, const ProgressFn& progress,
                     std::wstring& outVersionId, std::wstring& err) {
    err.clear();
    outVersionId.clear();

    auto tick = [&](int pct, const std::wstring& note) {
        if (progress) progress(pct, note);
    };

    std::wstring nv = neoforgeVersion;
    if (nv.empty()) {
        tick(5, L"查询 NeoForge 版本…");
        if (!GetNeoForgeVersion(mcVersion, nv, err)) return false;
    }

    std::wstring java = FindJava(javaExe);
    if (java.empty()) {
        err = L"NeoForge 的安装器需要 Java 才能运行。\n"
              L"请先在「全局设置」里指定 javaw.exe 的路径（1.20.2 之后要 Java 21+）。";
        return false;
    }

    std::wstring fileName = L"neoforge-" + nv + L"-installer.jar";
    std::wstring installer = Join(CacheDir(), fileName);
    EnsureDir(CacheDir());

    tick(15, L"下载 NeoForge 安装器（" + nv + L"）…");
    std::vector<std::wstring> urls = {
        L"https://bmclapi2.bangbang93.com/maven/net/neoforged/neoforge/" + nv + L"/" + fileName,
        L"https://maven.neoforged.net/releases/net/neoforged/neoforge/" + nv + L"/" + fileName,
    };
    std::wstring dlErr;
    bool got = false;
    for (const std::wstring& u : urls) {
        std::wstring e;
        if (HttpDownload(u, installer, nullptr, e)) { got = true; break; }
        dlErr = e;
    }
    if (!got) {
        err = L"下载 NeoForge 安装器失败：" + dlErr;
        return false;
    }

    EnsureLauncherProfiles();

    tick(20, L"准备 NeoForge 依赖库…");
    std::wstring prepErr;
    if (!PrefetchNeoForgeLibraries(installer, L"https://bmclapi2.bangbang93.com/maven", progress, prepErr)) {
        err = prepErr;
        return false;
    }

    // 剩下没备到的地址也换成镜像，避免安装器自己去连 maven.neoforged.net
    tick(68, L"给安装器换源…");
    std::wstring patched = Join(CacheDir(), L"neoforge-" + nv + L"-installer-mirror.jar");
    {
        rb::UrlRewrites rw;
        rw.push_back({ "https://maven.neoforged.net/releases", "https://bmclapi2.bangbang93.com/maven" });
        rw.push_back({ "https://maven.neoforged.net", "https://bmclapi2.bangbang93.com/maven" });
        std::wstring pe;
        if (!PatchInstallerJar(WideToUtf8(installer), WideToUtf8(patched), rw, pe)) {
            patched = installer;       // 换源失败就退回原包，至少库已经备好了
            (void)pe;
        }
    }

    tick(72, L"运行 NeoForge 安装器（要一两分钟）…");
    if (!RunJavaInstaller(java, patched, L"--installClient", err)) return false;

    tick(80, L"检查 NeoForge 安装结果…");
    std::wstring found = FindVersionDirByKeyword(L"neoforge");
    if (found.empty()) {
        err = L"NeoForge 安装器跑完了，但没在 rb-data/versions 里找到生成的文件。\n"
              L"可以打开实例目录检查，或改用 Fabric。";
        return false;
    }
    outVersionId = found;
    tick(100, L"NeoForge 安装完成");
    return true;
}

bool InstallQuilt(const std::wstring& mcVersion, const std::wstring& loaderVersion,
                  const std::wstring& javaExe, const ProgressFn& progress,
                  std::wstring& outVersionId, std::wstring& err) {
    err.clear();
    outVersionId.clear();

    auto tick = [&](int pct, const std::wstring& note) {
        if (progress) progress(pct, note);
    };

    std::wstring java = FindJava(javaExe);
    if (java.empty()) {
        err = L"Quilt 的安装器需要 Java 才能运行。\n请先在「全局设置」里指定 javaw.exe 的路径。";
        return false;
    }

    tick(8, L"查询 Quilt 安装器版本…");
    std::vector<std::string> vers;
    std::wstring qErr;
    if (!MavenAllVersions({L"https://maven.quiltmc.org/repository/release/org/quiltmc/"
                           L"quilt-installer/maven-metadata.xml"}, vers, qErr)) {
        err = L"取 Quilt 安装器版本失败：" + (qErr.empty() ? std::wstring(L"网络不通") : qErr);
        return false;
    }
    std::string best;
    for (const std::string& v : vers) {
        if (v.find('-') != std::string::npos || v.find('+') != std::string::npos) continue;
        if (best.empty() || DottedGreater(v, best)) best = v;
    }
    std::wstring iv = Utf8ToWide(best);
    std::wstring fileName = L"quilt-installer-" + iv + L".jar";
    std::wstring installer = Join(CacheDir(), fileName);
    EnsureDir(CacheDir());

    tick(18, L"下载 Quilt 安装器（" + iv + L"）…");
    std::wstring url = L"https://maven.quiltmc.org/repository/release/org/quiltmc/"
                       L"quilt-installer/" + iv + L"/" + fileName;
    std::wstring dlErr;
    if (!HttpDownload(url, installer, nullptr, dlErr)) {
        err = L"下载 Quilt 安装器失败：" + dlErr;
        return false;
    }

    EnsureLauncherProfiles();

    tick(30, L"运行 Quilt 安装器…");
    // 实测：quilt-installer 的加载器版本是位置参数（第三个），没有 --loader-version 这个开关
    std::wstring args = L"install client " + mcVersion;
    if (!loaderVersion.empty()) args += L" " + loaderVersion;
    args += L" \"--install-dir=" + DataDir() + L"\"";
    if (!RunJavaInstaller(java, installer, args, err)) {
        err += L"\n\nQuilt 目前只支持一部分 Minecraft 版本，太新的版本它自己也装不上。";
        return false;
    }

    tick(80, L"检查 Quilt 安装结果…");
    std::wstring found = FindVersionDirByKeyword(L"quilt");
    if (found.empty()) {
        err = L"Quilt 安装器跑完了，但没在 rb-data/versions 里找到生成的文件。";
        return false;
    }
    outVersionId = found;
    tick(100, L"Quilt 安装完成");
    return true;
}

} // namespace rb
