// RockBox Launcher｜岩匣启动器 —— 模组 / 整合包实现（Modrinth v2 API）
#include "modrinth.h"
#include "core.h"
#include "jsonmini.h"
#include "mc_install.h"

#include <cstdio>
#include <winhttp.h>

namespace rb {

static std::string U8(const std::wstring& w) { return WideToUtf8(w); }

static bool Eqi(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'F') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'F') y = (char)(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

// ---------------- URL 编码 ----------------
static std::string UrlEnc(const std::wstring& w) {
    std::string s = WideToUtf8(w);
    std::string out;
    for (unsigned char c : s) {
        const char* keep = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.~";
        if (strchr(keep, (int)c)) out += (char)c;
        else if (c == ' ') out += "%20";
        else {
            char b[4];
            sprintf(b, "%%%02X", c);
            out += b;
        }
    }
    return out;
}

// ---------------- API 基址（镜像优先，失败回落官方） ----------------
std::wstring ModApiBase() {
    static std::wstring cached;
    if (!cached.empty()) return cached;

    struct Cand { const wchar_t* base; const wchar_t* probe; };
    static const Cand kCand[] = {
        { L"https://mod.mcimirror.top/modrinth",
          L"https://mod.mcimirror.top/modrinth/v2/search?query=sodium&limit=1" },
        { L"https://api.modrinth.com",
          L"https://api.modrinth.com/v2/search?query=sodium&limit=1" },
    };
    for (const Cand& c : kCand) {
        std::string body;
        std::wstring err;
        if (HttpGetQuick(c.probe, body, err)) {
            cached = c.base;
            return cached;
        }
    }
    cached = L"https://api.modrinth.com";   // 都不通也先用官方，报错时再提示
    return cached;
}

static bool GetJson(const std::wstring& url, json::Value& out, std::wstring& err) {
    std::string body;
    if (!HttpGet(url, body, err)) return false;
    std::wstring jerr;
    if (!json::Parse(body, out, &jerr)) {
        err = L"返回内容不是合法 JSON（" + jerr + L"）";
        return false;
    }
    return true;
}

static long long GetLongLong(const json::Value& v, const std::string& key) {
    return (long long)v.GetNum(key, 0);
}

// ---------------- 搜索 ----------------
bool SearchProjects(const std::wstring& query, const std::wstring& projectType,
                    const std::wstring& gameVersion, const std::wstring& loader,
                    int limit, std::vector<ModHit>& out, std::wstring& err) {
    out.clear();
    err.clear();

    // projectType 为空 = 四类一起搜（内层数组是 OR 关系）
    std::string facets;
    if (projectType.empty()) {
        facets = "[[\"project_type:mod\",\"project_type:modpack\","
                 "\"project_type:resourcepack\",\"project_type:shader\"]";
    } else {
        facets = "[[\"project_type:" + U8(projectType) + "\"]";
    }
    if (!gameVersion.empty()) facets += ",[\"versions:" + U8(gameVersion) + "\"]";
    if (!loader.empty()) facets += ",[\"categories:" + U8(loader) + "\"]";
    facets += "]";

    std::string url = U8(ModApiBase()) + "/v2/search?limit=" + std::to_string(limit > 0 ? limit : 20);
    if (query.empty()) url += "&index=downloads";
    else url += "&index=relevance&query=" + UrlEnc(query);
    url += "&facets=" + UrlEnc(Utf8ToWide(facets));

    json::Value root;
    if (!GetJson(Utf8ToWide(url), root, err)) return false;

    const json::Value* hits = root.Get("hits");
    if (!hits) { err = L"搜索结果里没有 hits 字段"; return false; }

    for (size_t i = 0; i < hits->Size(); ++i) {
        const json::Value* h = hits->At(i);
        if (!h) continue;
        ModHit m;
        m.id = h->GetW("project_id");
        m.slug = h->GetW("slug");
        m.title = h->GetW("title");
        m.description = h->GetW("description");
        m.projectType = h->GetW("project_type");
        m.downloads = GetLongLong(*h, "downloads");

        // 游戏版本 + 加载器拼成一行方便用户看
        std::wstring vt;
        if (const json::Value* vs = h->Get("versions")) {
            for (size_t k = 0; k < vs->Size() && k < 3; ++k) {
                if (k) vt += L"/";
                vt += vs->At(k)->WStr();
            }
            if (vs->Size() > 3) vt += L"...";
        }
        if (const json::Value* cs = h->Get("categories")) {
            for (size_t k = 0; k < cs->Size() && k < 3; ++k) {
                std::wstring c = cs->At(k)->WStr();
                if (c == L"fabric" || c == L"forge" || c == L"neoforge" ||
                    c == L"quilt" || c == L"datapack" || c == L"adventure") {
                    if (!vt.empty()) vt += L" · ";
                    vt += c;
                }
            }
        }
        m.versionsText = vt;
        out.push_back(m);
    }
    return true;
}

// ---------------- 挑版本文件 ----------------
bool PickProjectFile(const std::wstring& projectId, const std::wstring& gameVersion,
                     const std::wstring& loader, bool preferMrpack,
                     ModFile& out, std::wstring& err) {
    err.clear();

    std::string url = U8(ModApiBase()) + "/v2/project/" + U8(projectId) + "/version?limit=40";
    if (!gameVersion.empty())
        url += "&game_versions=" + UrlEnc(L"[\"" + gameVersion + L"\"]");
    if (!loader.empty())
        url += "&loaders=" + UrlEnc(L"[\"" + loader + L"\"]");

    json::Value arr;
    if (!GetJson(Utf8ToWide(url), arr, err)) return false;
    if (arr.Size() == 0) {
        err = L"没有找到适配该游戏版本 / 加载器的文件。\n可以换一个版本或把筛选留空再试。";
        return false;
    }

    for (size_t i = 0; i < arr.Size(); ++i) {
        const json::Value* v = arr.At(i);
        if (!v) continue;
        const json::Value* files = v->Get("files");
        if (!files || files->Size() == 0) continue;

        // 整合包只认 .mrpack
        if (preferMrpack) {
            bool has = false;
            for (size_t k = 0; k < files->Size(); ++k) {
                std::wstring fn = files->At(k)->GetW("filename");
                if (fn.size() > 7 && fn.compare(fn.size() - 7, 7, L".mrpack") == 0) { has = true; break; }
            }
            if (!has) continue;
        }

        out = ModFile();
        out.versionName = v->GetW("version_number");
        if (out.versionName.empty()) out.versionName = v->GetW("name");

        if (const json::Value* gv = v->Get("game_versions")) {
            for (size_t k = 0; k < gv->Size() && k < 4; ++k) {
                if (k) out.gameVersions += L",";
                out.gameVersions += gv->At(k)->WStr();
            }
        }
        if (const json::Value* ld = v->Get("loaders")) {
            for (size_t k = 0; k < ld->Size() && k < 3; ++k) {
                if (k) out.loaders += L",";
                out.loaders += ld->At(k)->WStr();
            }
        }

        // 优先取 primary 文件，其次第一个；整合包必须是 .mrpack
        const json::Value* pick = files->At(0);
        for (size_t k = 0; k < files->Size(); ++k) {
            const json::Value* f = files->At(k);
            bool isMr = false;
            std::wstring fn = f->GetW("filename");
            if (fn.size() > 7 && fn.compare(fn.size() - 7, 7, L".mrpack") == 0) isMr = true;
            if (preferMrpack && isMr) { pick = f; break; }
            if (f->GetBool("primary", false)) { pick = f; break; }
        }

        out.url = pick->GetW("url");
        out.filename = pick->GetW("filename");
        out.size = GetLongLong(*pick, "size");
        if (const json::Value* hs = pick->Get("hashes")) out.sha1 = hs->GetW("sha1");
        if (out.url.empty()) continue;
        return true;
    }

    err = L"该项目的文件格式不受支持（整合包需要 .mrpack）。";
    return false;
}

// ---------------- 装文件（模组 / 资源包 / 光影） ----------------
bool InstallFileToInstance(const std::wstring& instName, const ModFile& f,
                           const std::wstring& subDir, std::wstring& err) {
    err.clear();
    if (f.url.empty() || f.filename.empty()) { err = L"文件信息不完整"; return false; }

    std::wstring dir = Join(InstanceDir(instName), subDir);
    if (!EnsureDir(dir)) { err = L"无法创建 " + subDir + L" 目录：" + dir; return false; }

    std::wstring dest = Join(dir, f.filename);
    if (FileExists(dest)) {
        if (f.sha1.empty()) return true;
        std::string actual;
        if (Sha1FileHex(dest, actual) && Eqi(actual, WideToUtf8(f.sha1))) return true;
        DeleteFileW(dest.c_str());
    }

    if (!HttpDownload(f.url, dest, nullptr, err)) return false;
    if (!f.sha1.empty()) {
        std::string actual;
        if (!Sha1FileHex(dest, actual) || !Eqi(actual, WideToUtf8(f.sha1))) {
            DeleteFileW(dest.c_str());
            err = L"sha1 校验失败，文件可能没下完整，重试一次。";
            return false;
        }
    }
    return true;
}

bool InstallModToInstance(const std::wstring& instName, const ModFile& f, std::wstring& err) {
    return InstallFileToInstance(instName, f, L"mods", err);
}

// ---------------- 目录工具 ----------------
static void DeleteTree(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    std::wstring pat = Join(dir, L"*");
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring p = Join(dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) DeleteTree(p);
            else DeleteFileW(p.c_str());
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}

static bool CopyTree(const std::wstring& src, const std::wstring& dst) {
    if (!DirExists(src)) return true;   // 没有 overrides 也算成功
    EnsureDir(dst);
    WIN32_FIND_DATAW fd;
    std::wstring pat = Join(src, L"*");
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return true;
    bool ok = true;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring s = Join(src, fd.cFileName);
        std::wstring d = Join(dst, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!CopyTree(s, d)) ok = false;
        } else {
            if (!CopyFileW(s.c_str(), d.c_str(), FALSE)) ok = false;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

// ---------------- 装整合包 ----------------
bool InstallModpack(const std::wstring& instName, const ModFile& mrpack,
                    const ProgressFn& progress, std::wstring& outVersion,
                    std::wstring& outLoader, std::wstring& err) {
    err.clear();
    outVersion.clear();
    outLoader.clear();

    auto tick = [&](int pct, const std::wstring& note) {
        if (progress) progress(pct < 0 ? 0 : (pct > 100 ? 100 : pct), note);
    };

    // 1. 下 .mrpack 到临时目录
    std::wstring tmp = Join(CacheDir(), L"mrpack_" + std::to_wstring(GetTickCount()));
    EnsureDir(tmp);
    std::wstring pack = Join(tmp, L"pack.mrpack");
    tick(4, L"下载整合包…");
    if (!HttpDownload(mrpack.url, pack, nullptr, err)) {
        DeleteTree(tmp);
        return false;
    }

    // 2. 解开
    tick(12, L"解压整合包…");
    std::wstring unpacked = Join(tmp, L"unpacked");
    if (!ExtractZip(pack, unpacked, {}, err)) {
        DeleteTree(tmp);
        return false;
    }

    std::wstring indexPath = Join(unpacked, L"modrinth.index.json");
    if (!FileExists(indexPath)) {
        DeleteTree(tmp);
        err = L"这个整合包没有 modrinth.index.json（不是标准 .mrpack）";
        return false;
    }

    std::string text;
    if (!ReadFileUtf8(indexPath, text)) {
        DeleteTree(tmp);
        err = L"读取 modrinth.index.json 失败";
        return false;
    }
    json::Value idx;
    std::wstring jerr;
    if (!json::Parse(text, idx, &jerr)) {
        DeleteTree(tmp);
        err = L"整合包清单解析失败：" + jerr;
        return false;
    }

    // 3. 依赖：游戏版本 + 加载器
    std::wstring mcVer, loaderTag, loaderLabel;
    if (const json::Value* dep = idx.Get("dependencies")) {
        mcVer = dep->GetW("minecraft");
        if (!dep->GetW("fabric-loader").empty()) { loaderTag = L"fabric"; loaderLabel = L"Fabric"; }
        else if (!dep->GetW("forge").empty())   { loaderTag = L"forge";  loaderLabel = L"Forge"; }
        else if (!dep->GetW("neoforge").empty()){ loaderTag = L"neoforge"; loaderLabel = L"NeoForge"; }
        else if (!dep->GetW("quilt-loader").empty()) { loaderTag = L"quilt"; loaderLabel = L"Quilt"; }
    }
    if (mcVer.empty()) {
        DeleteTree(tmp);
        err = L"整合包没有写游戏版本（dependencies.minecraft 缺失）";
        return false;
    }

    // 4. 建实例
    tick(16, L"创建实例…");
    std::wstring cErr;
    if (!CreateInstance(instName, mcVer, loaderLabel.empty() ? L"Vanilla" : loaderLabel, cErr)) {
        DeleteTree(tmp);
        err = L"创建实例失败：" + cErr;
        return false;
    }
    std::wstring instDir = InstanceDir(instName);

    // 5. 逐个下载 files[]
    const json::Value* files = idx.Get("files");
    int total = files ? (int)files->Size() : 0;
    int done = 0, failed = 0;
    if (files) {
        for (size_t i = 0; i < files->Size(); ++i) {
            const json::Value* f = files->At(i);
            if (!f) continue;
            // 只装运行端需要的（server 文件跳过）
            std::wstring envR = L"required";
            if (const json::Value* env = f->Get("env")) envR = env->GetW("client", L"required");
            if (envR == L"unsupported") { ++done; continue; }

            std::wstring rel = f->GetW("path");   // 例如 mods/xxx.jar
            if (rel.empty()) { ++done; continue; }
            // 防目录穿越：整合包只允许写进实例目录内部
            if (rel.find(L"..") != std::wstring::npos ||
                rel.find(L":") != std::wstring::npos ||
                rel[0] == L'/' || rel[0] == L'\\') {
                ++failed; ++done; continue;
            }

            const json::Value* dl = f->Get("downloads");
            std::wstring url;
            if (dl && dl->Size() > 0) url = dl->At(0)->WStr();
            std::wstring sha1;
            if (const json::Value* hs = f->Get("hashes")) sha1 = hs->GetW("sha1");
            if (url.empty()) { ++failed; ++done; continue; }

            std::wstring dest = Join(instDir, rel);
            size_t slash = dest.find_last_of(L"\\/");
            if (slash != std::wstring::npos) EnsureDir(dest.substr(0, slash));

            std::wstring e;
            bool ok = true;
            if (FileExists(dest) && !sha1.empty()) {
                std::string actual;
                if (Sha1FileHex(dest, actual) && Eqi(actual, WideToUtf8(sha1))) ok = true;
                else { DeleteFileW(dest.c_str()); ok = HttpDownload(url, dest, nullptr, e); }
            } else {
                ok = HttpDownload(url, dest, nullptr, e);
            }
            if (ok && !sha1.empty()) {
                std::string actual;
                if (!Sha1FileHex(dest, actual) || !Eqi(actual, WideToUtf8(sha1))) ok = false;
            }
            if (!ok) ++failed;
            ++done;
            wchar_t note[256];
            swprintf_s(note, L"下载组件 %d/%d（失败 %d）", done, total, failed);
            tick(16 + (total ? done * 74 / total : 0), note);
        }
    }

    // 6. 解开 overrides / client-overrides
    tick(94, L"展开配置覆盖…");
    CopyTree(Join(unpacked, L"overrides"), instDir);
    CopyTree(Join(unpacked, L"client-overrides"), instDir);

    DeleteTree(tmp);
    outVersion = mcVer;
    outLoader = loaderLabel.empty() ? L"Vanilla" : loaderLabel;
    tick(100, L"整合包安装完成");

    if (failed > 0) {
        wchar_t b[160];
        swprintf_s(b, L"%d 个文件下载失败（共 %d），游戏可能缺模组，可重试安装。", failed, total);
        err = b;
        return false;   // 实例已建好，但如实报错，让用户知道要重试
    }
    (void)loaderTag;
    return true;
}

} // namespace rb
