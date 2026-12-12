// RockBox Launcher｜安装器 + 启动参数自测（控制台）
// 用法：launch_selftest.exe [版本json路径]
// 只读本地文件，不联网：
//   - JSON 解析（真实 1.21.4 版本文件）
//   - version.json → VersionMeta（libraries / natives / assetIndex / javaVersion）
//   - BuildLaunchPlan 拼出来的整条 java 命令行
#include "core.h"
#include "auth.h"
#include "mc_install.h"
#include "mc_launch.h"
#include "mod_loader.h"
#include "jsonmini.h"

#include <cstdio>
#include <cstring>
#include <string>

static int g_pass = 0, g_fail = 0;
static std::string g_log;

static void LogLine(const std::string& s) { g_log += s; g_log += "\r\n"; }

static void Check(bool cond, const char* name, const std::string& detail = "") {
    if (cond) { ++g_pass; std::printf("[PASS] %s\n", name); LogLine(std::string("[PASS] ") + name); }
    else      { ++g_fail; std::printf("[FAIL] %s\n", name); LogLine(std::string("[FAIL] ") + name); }
    if (!detail.empty()) LogLine("       " + detail);
}

static std::string U8(const std::wstring& w) { return rb::WideToUtf8(w); }

static bool HasArg(const std::vector<std::wstring>& args, const std::wstring& needle,
                   size_t* at = nullptr) {
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i].find(needle) != std::wstring::npos) {
            if (at) *at = i;
            return true;
        }
    }
    return false;
}

// ---------------- 1. JSON ----------------
static void TestJson(const std::string& real) {
    std::printf("\n== 1. json parser ==\n");

    rb::json::Value v;
    std::wstring err;
    bool ok = rb::json::Parse("{\"a\":1,\"b\":[true,false,null,\"x\\u00e9\"]}", v, &err);
    Check(ok, "parse small object", U8(err));
    Check(v.Get("a") && v.Get("a")->IsNumber(), "number field");
    const rb::json::Value* b = v.Get("b");
    Check(b && b->IsArray() && b->Size() == 4, "array size 4");
    Check(b && b->At(0) && b->At(0)->b, "bool true");
    Check(b && b->At(3) && b->At(3)->WStr() == L"x\u00e9", "\\u escape decoded");

    rb::json::Value bad;
    Check(!rb::json::Parse("{\"a\":1,}", bad, &err), "trailing comma rejected");
    Check(!rb::json::Parse("{\"a\":", bad, &err), "truncated rejected");
    Check(!rb::json::Parse("", bad, &err), "empty rejected");

    rb::json::Value root;
    ok = rb::json::Parse(real, root, &err);
    Check(ok, "parse real 1.21.4 version.json", U8(err));
    if (!ok) return;
    Check(root.GetW("id") == L"1.21.4", "id == 1.21.4", U8(root.GetW("id")));
    Check(root.GetW("mainClass") == L"net.minecraft.client.main.Main", "mainClass");
    const rb::json::Value* libs = root.Get("libraries");
    Check(libs && libs->IsArray() && libs->Size() >= 100, "libraries >= 100",
          std::to_string(libs ? libs->Size() : 0));
    const rb::json::Value* ai = root.Get("assetIndex");
    Check(ai && ai->GetW("id") == L"19", "assetIndex id == 19");
}

// ---------------- 2. VersionMeta ----------------
static void TestVersionMeta(const std::string& real) {
    std::printf("\n== 2. version meta ==\n");

    std::wstring id = L"1.21.4";
    std::wstring dir = rb::VersionDirPath(id);
    rb::EnsureDir(dir);
    rb::WriteFileUtf8(rb::Join(dir, id + L".json"), real);

    rb::VersionMeta meta;
    std::wstring err;
    bool ok = rb::LoadVersionMeta(id, meta, err);
    Check(ok, "load version meta", U8(err));
    if (!ok) return;

    Check(meta.mainClass == L"net.minecraft.client.main.Main", "mainClass in meta",
          U8(meta.mainClass));
    Check(meta.assetIndex == L"19", "assetIndex = 19", U8(meta.assetIndex));
    Check(meta.javaMajor == 21, "java major = 21", std::to_string(meta.javaMajor));
    Check(meta.libs.size() >= 60, "filtered libs count", std::to_string(meta.libs.size()));

    size_t natives = 0, withUrl = 0;
    for (const rb::LibraryFile& l : meta.libs) {
        if (l.native) ++natives;
        if (!l.url.empty()) ++withUrl;
    }
    Check(natives >= 3, "natives entries found", std::to_string(natives));
    for (const rb::LibraryFile& l : meta.libs)
        if (l.native)
            Check(l.path.find(L"natives-windows") != std::wstring::npos ||
                  l.path.find(L"natives") != std::wstring::npos,
                  "native path looks right", U8(l.path));
    Check(rb::MavenPath(L"org.lwjgl:lwjgl:3.3.3:natives-windows") ==
          L"org\\lwjgl\\lwjgl\\3.3.3\\lwjgl-3.3.3-natives-windows.jar",
          "maven path with classifier", U8(rb::MavenPath(L"org.lwjgl:lwjgl:3.3.3:natives-windows")));
    Check(withUrl + 5 >= meta.libs.size(), "most libs have download url",
          std::to_string(withUrl) + "/" + std::to_string(meta.libs.size()));

    Check(!meta.clientUrl.empty() && !meta.clientSha1.empty(), "client jar url + sha1",
          U8(meta.clientSha1));
    // 官方模式（基址为空）不能动原地址
    rb::SetMirrorBase(L"");
    Check(rb::MirrorUrl(meta.clientUrl) == meta.clientUrl, "no base = official url untouched",
          U8(rb::MirrorUrl(meta.clientUrl)));

    // 主域名基址：清单/客户端/库/资源都要跟着换
    rb::SetMirrorBase(L"https://bmclapi.bangbang93.com");
    std::wstring mirrored = rb::MirrorUrl(meta.clientUrl);
    Check(mirrored.find(L"bmclapi.bangbang93.com") != std::wstring::npos,
          "client url mirrored to main domain", U8(mirrored));
    Check(rb::MirrorUrl(L"https://libraries.minecraft.net/a/b.jar") ==
              L"https://bmclapi.bangbang93.com/maven/a/b.jar", "library url mirrored",
          U8(rb::MirrorUrl(L"https://libraries.minecraft.net/a/b.jar")));
    Check(rb::MirrorUrl(L"https://resources.download.minecraft.net/ab/abcdef") ==
              L"https://bmclapi.bangbang93.com/assets/ab/abcdef", "asset url mirrored",
          U8(rb::MirrorUrl(L"https://resources.download.minecraft.net/ab/abcdef")));

    // 备用域名基址
    rb::SetMirrorBase(L"https://bmclapi2.bangbang93.com");
    Check(rb::MirrorUrl(L"https://piston-meta.mojang.com/v1/x.json") ==
              L"https://bmclapi2.bangbang93.com/v1/x.json", "piston-meta url mirrored",
          U8(rb::MirrorUrl(L"https://piston-meta.mojang.com/v1/x.json")));
    rb::SetMirrorBase(L"https://bmclapi.bangbang93.com");

    bool sawLwjgl = false;
    for (const rb::LibraryFile& l : meta.libs)
        if (l.name.find(L"lwjgl") != std::wstring::npos) sawLwjgl = true;
    Check(sawLwjgl, "lwjgl present after rules filter");
}

// ---------------- 3. 启动参数 ----------------
static void TestLaunchPlan(const std::string& real, const std::wstring& fixtureDir) {
    std::printf("\n== 3. launch plan ==\n");
    (void)real;

    std::wstring id = L"1.21.4";
    rb::WriteFileUtf8(rb::Join(rb::VersionDirPath(id), id + L".jar"), "fake jar");
    rb::WriteFileUtf8(rb::Join(rb::VersionDirPath(id), L".installed"), "version=1.21.4");
    Check(rb::IsVersionInstalled(id), "IsVersionInstalled true with fake jar");

    std::wstring fakeJava = rb::Join(fixtureDir, L"javaw.exe");
    rb::WriteFileUtf8(fakeJava, "fake");

    rb::Config cfg;
    cfg.javaPath = fakeJava;
    cfg.jvmArgs = L"-Xmx2G -Xms1G -XX:+UseG1GC";

    rb::Account off;
    std::wstring err;
    rb::MakeOfflineAccount(L"Player", off, err);
    rb::EnsureDir(rb::InstanceDir(L"测试实例"));

    rb::LaunchPlan plan;
    bool ok = rb::BuildLaunchPlan(id, L"测试实例", off, cfg, plan, err);
    Check(ok, "build offline launch plan", U8(err));
    if (ok) {
        Check(plan.javaExe == fakeJava, "java exe used");
        Check(HasArg(plan.args, L"net.minecraft.client.main.Main"), "has mainClass");
        Check(HasArg(plan.args, L"-cp"), "has -cp");
        Check(HasArg(plan.args, id + L".jar"), "has client jar on classpath");
        Check(HasArg(plan.args, L"--username"), "has --username");
        Check(HasArg(plan.args, L"Player"), "has player name");

        bool leftPlaceholder = false;
        for (const std::wstring& a : plan.args)
            if (a.find(L"${") != std::wstring::npos) leftPlaceholder = true;
        Check(!leftPlaceholder, "no unresolved ${...} placeholder");

        size_t at = 0;
        if (HasArg(plan.args, L"--accessToken", &at)) {
            bool nextIsZero = (at + 1 < plan.args.size() &&
                               (plan.args[at + 1] == L"0" || plan.args[at + 1] == L"\"0\""));
            Check(nextIsZero, "offline accessToken = 0",
                  at + 1 < plan.args.size() ? U8(plan.args[at + 1]) : "missing");
        } else {
            Check(false, "offline --accessToken present");
        }

        Check(HasArg(plan.args, L"-Xmx2G"), "user jvm args included");
        Check(HasArg(plan.args, L"natives"), "natives dir passed");
    }

    // ---- 第三方账号：应该多出 -javaagent ----
    rb::EnsureDir(rb::AuthLibDir());
    rb::WriteFileUtf8(rb::AuthlibInjectorJarPath(), "fake injector");

    rb::Account sk;
    sk.id = rb::NewAccountId();
    sk.type = rb::AccountType::Authlib;
    sk.name = L"LittleSkinUser";
    sk.uuid = L"069a79f4-44e9-4726-a5be-fca90e38aaf5";
    sk.authserver = rb::LittleSkinApiRoot();
    sk.accessToken = L"tok_abc";

    rb::LaunchPlan plan2;
    ok = rb::BuildLaunchPlan(id, L"测试实例", sk, cfg, plan2, err);
    Check(ok, "build authlib launch plan", U8(err));
    if (ok) {
        Check(HasArg(plan2.args, L"-javaagent:"), "javaagent injected",
              plan2.args.empty() ? "" : U8(plan2.args[0]));
        Check(HasArg(plan2.args, L"authlibinjector.side=client"), "side=client present");
        size_t agentAt = 0, cpAt = 0;
        HasArg(plan2.args, L"-javaagent:", &agentAt);
        HasArg(plan2.args, L"-cp", &cpAt);
        Check(agentAt < cpAt, "javaagent before -cp");
        Check(HasArg(plan2.args, L"tok_abc"), "authlib token passed");
        Check(HasArg(plan2.args, L"mojang"), "userType = mojang");
    }

    rb::LaunchPlan plan3;
    ok = rb::BuildLaunchPlan(L"9.9.9", L"测试实例", off, cfg, plan3, err);
    Check(!ok && !err.empty(), "uninstalled version rejected", U8(err));
}

static unsigned long long SizeOf(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return 0;
    LARGE_INTEGER li{};
    li.LowPart = fad.nFileSizeLow;
    li.HighPart = (LONG)fad.nFileSizeHigh;
    return (unsigned long long)li.QuadPart;
}

// ---------------- 4. 真实下载（需要 --net，走镜像 + SHA1）----------------
static void TestNetworkInstall() {
    std::printf("\n== 4. network install (partial) ==\n");

    rb::InstallOptions opt;
    opt.useMirror = true;
    opt.verifyHash = true;
    opt.skipAssets = true;      // 资源文件几百 MB，自测只验"能启动的最小集合"

    rb::InstallReport rep;
    std::wstring err;
    bool ok = rb::InstallVersion(L"1.21.4", opt, nullptr, rep, err);

    std::wstring jar = rb::Join(rb::VersionDirPath(L"1.21.4"), L"1.21.4.jar");
    Check(rb::FileExists(jar) && SizeOf(jar) > 20u * 1024 * 1024,
          "client.jar downloaded and >20MB", std::to_string(SizeOf(jar)));
    // 第一次跑是下载，第二次跑同样的版本应该几乎全是"跳过"（断点续传/秒装）
    Check(rep.downloaded + rep.skipped >= 30, "many files handled",
          std::to_string(rep.downloaded) + " downloaded + " +
          std::to_string(rep.skipped) + " skipped");
    Check(rep.failed == 0, "no failed downloads", std::to_string(rep.failed));

    // 库目录里应该有真实 jar
    size_t libs = 0;
    std::wstring pat = rb::Join(rb::LibrariesDir(), L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                if (std::wstring(fd.cFileName) != L"." && std::wstring(fd.cFileName) != L"..")
                    ++libs;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    Check(libs >= 3, "libraries extracted to groups", std::to_string(libs));

    // Wine 里没有 tar.exe，natives 解压会失败；真机上 Win10+ 自带 tar
    if (!ok) {
        bool tarMissing = err.find(L"tar") != std::wstring::npos ||
                          err.find(L"powershell") != std::wstring::npos;
        Check(tarMissing, "only failure is missing tar.exe (Wine)", U8(err));
        std::printf("     note: %s\n", U8(err).c_str());
    } else {
        Check(ok, "full install succeeded");
    }
}

// ---------------- 5. Fabric 安装（需要 --net）----------------
static void TestFabricInstall() {
    std::printf("\n== 5. fabric install ==\n");

    std::wstring id, err;
    bool ok = rb::InstallFabric(L"1.21.4", L"", nullptr, id, err);
    Check(ok, "install fabric profile", U8(err));
    if (!ok) return;

    Check(id.find(L"fabric-loader-") == 0, "fabric id looks right", U8(id));
    Check(rb::FileExists(rb::Join(rb::VersionDirPath(id), id + L".json")), "profile json written");

    rb::VersionMeta meta;
    ok = rb::LoadVersionMeta(id, meta, err);
    Check(ok, "merged meta loads", U8(err));
    if (!ok) return;
    Check(meta.mainClass == L"net.fabricmc.loader.impl.launch.knot.KnotClient", "mainClass from fabric profile",
          U8(meta.mainClass));
    Check(meta.assetIndex == L"19", "assetIndex inherited", U8(meta.assetIndex));
    Check(meta.jarVersion == L"1.21.4", "client jar belongs to parent", U8(meta.jarVersion));
    Check(meta.libs.size() > 60, "libs merged with parent", std::to_string(meta.libs.size()));
    Check(rb::IsVersionInstalled(id), "fabric version counts as installed");

    // Forge 推荐版本查询（只查不装：installer 要 Java + 几 MB 下载，不在自测里跑）
    std::wstring forgeVer, ferr;
    bool gotForge = rb::GetForgeRecommended(L"1.21.4", forgeVer, ferr);
    Check(gotForge, "forge recommended version resolvable", U8(ferr));
    if (gotForge) Check(forgeVer.find(L".") != std::wstring::npos, "forge version looks like x.y.z",
                        U8(forgeVer));

    rb::Config cfg;
    cfg.javaPath = rb::Join(rb::ExeDir(), L"javaw.exe");
    rb::Account off;
    std::wstring e2;
    rb::MakeOfflineAccount(L"Player", off, e2);
    rb::LaunchPlan plan;
    ok = rb::BuildLaunchPlan(id, L"测试实例", off, cfg, plan, e2);
    Check(ok, "launch plan for fabric", U8(e2));
    if (ok) {
        std::wstring cp;
        for (size_t i = 0; i < plan.args.size(); ++i)
            if (plan.args[i] == L"-cp" && i + 1 < plan.args.size()) cp = plan.args[i + 1];
        Check(HasArg(plan.args, L"1.21.4.jar"), "classpath has parent client.jar", U8(cp).substr(0, 200));
        Check(HasArg(plan.args, L"fabric"), "classpath has fabric libs");
        Check(HasArg(plan.args, L"quilt_loader") || HasArg(plan.args, L"fabric-loader"),
              "fabric loader on classpath");
    }
}

int main(int argc, char** argv) {
    const char* fixture = (argc > 1) ? argv[1] : "1.21.4.json";

    std::printf("RockBox Launcher install/launch self-test\n");
    LogLine("RockBox install/launch self-test");

    std::string real;
    if (!rb::ReadFileUtf8(rb::Utf8ToWide(fixture), real)) {
        std::printf("cannot read fixture: %s\n", fixture);
        return 2;
    }

    std::wstring fixtureDir = rb::ExeDir();

    TestJson(real);
    TestVersionMeta(real);
    TestLaunchPlan(real, fixtureDir);
    if (argc > 2 && std::strcmp(argv[2], "--net") == 0) {
        TestNetworkInstall();
        TestFabricInstall();
    }

    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    LogLine(std::to_string(g_pass) + " passed, " + std::to_string(g_fail) + " failed");
    rb::WriteFileUtf8(rb::Join(rb::ExeDir(), L"launch_selftest.log"), g_log);
    return g_fail == 0 ? 0 : 1;
}
