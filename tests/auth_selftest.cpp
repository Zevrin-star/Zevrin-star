// RockBox Launcher｜账号模块自测（控制台程序）
//   默认只跑离线逻辑，不联网；
//   加 --net 参数才会真的请求 LittleSkin / 下载 authlib-injector。
#include "auth.h"
#include "core.h"
#include "pal.h"
#include "selftest_util.h"

#include <cstdio>
#include <string>
#include <cwctype>
#include <cstring>
#include <filesystem>

static int g_pass = 0;
static int g_fail = 0;
static std::string g_log;

static void LogLine(const std::string& s) { g_log += s; g_log += "\r\n"; }

static void Check(bool cond, const char* name, const std::string& detail = "") {
    if (cond) {
        ++g_pass;
        std::printf("[PASS] %s\n", name);
        LogLine(std::string("[PASS] ") + name);
    } else {
        ++g_fail;
        std::printf("[FAIL] %s\n", name);
        LogLine(std::string("[FAIL] ") + name);
    }
    if (!detail.empty()) LogLine("       " + detail);
}

static std::string U8(const std::wstring& w) { return rb::WideToUtf8(w); }

static bool UuidLooksStandard(const std::wstring& u) {
    if (u.size() != 36) return false;
    for (size_t i = 0; i < u.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (u[i] != L'-') return false;
        } else if (!std::iswxdigit(u[i])) {
            return false;
        }
    }
    if (u[14] != L'3') return false;         // 版本 3
    wchar_t v = (wchar_t)std::tolower((int)u[19]);
    return v == L'8' || v == L'9' || v == L'a' || v == L'b';  // variant 10xx
}

// ---------- 1. 离线 UUID ----------
static void TestOfflineUuid() {
    std::printf("\n== 1. off-line UUID ==\n");
    struct Case { const wchar_t* name; const wchar_t* expect; };
    Case cases[] = {
        {L"Player",        L"a01e3843-e521-3998-958a-f459800e4d11"},
        {L"RockBoxPlayer", L"1dec68a2-1a4d-3bd6-a2a1-68fd86677cce"},
        {L"Steve",         L"5627dd98-e6be-3c21-b8a8-e92344183641"},
        {L"Notch",         L"b50ad385-829d-3141-a216-7e7d7539ba7f"},
    };
    for (const Case& c : cases) {
        std::wstring got = rb::OfflineUuid(c.name);
        Check(got == c.expect, "offline uuid matches reference value",
              U8(std::wstring(c.name) + L" -> " + got));
    }
    for (const Case& c : cases) {
        Check(UuidLooksStandard(rb::OfflineUuid(c.name)), "offline uuid is valid v3 uuid");
        break;
    }
    // 同一个名字必须每次都一样（服务端离线模式就靠这个稳定识别玩家）
    Check(rb::OfflineUuid(L"Player") == rb::OfflineUuid(L"Player"), "offline uuid is stable");
    Check(rb::OfflineUuid(L"A") != rb::OfflineUuid(L"B"), "different names differ");
}

// ---------- 2. 建离线账号 + 参数校验 ----------
static void TestMakeOfflineAccount() {
    std::printf("\n== 2. create off-line account ==\n");
    rb::Account acc;
    std::wstring err;
    bool ok = rb::MakeOfflineAccount(L"RockBoxPlayer", acc, err);
    Check(ok, "create offline account ok");
    if (ok) {
        Check(acc.type == rb::AccountType::Offline, "type is offline");
        Check(acc.uuid == rb::OfflineUuid(L"RockBoxPlayer"), "uuid filled by name");
        Check(!acc.id.empty(), "id generated");
        Check(acc.accessToken.empty(), "offline account has empty token");
    }

    ok = rb::MakeOfflineAccount(L"", acc, err);
    Check(!ok && !err.empty(), "empty name rejected", U8(err));
    ok = rb::MakeOfflineAccount(L"   ", acc, err);
    Check(!ok, "blank name rejected", U8(err));
    ok = rb::MakeOfflineAccount(L"name with space", acc, err);
    Check(!ok, "name with space rejected", U8(err));
    ok = rb::MakeOfflineAccount(L"abcdefghijklmnopq", acc, err);  // 17 个字符
    Check(!ok, "17-char name rejected", U8(err));
    err.clear();
    ok = rb::MakeOfflineAccount(L"abcdefghijklmnop", acc, err);   // 16 个字符
    Check(ok, "16-char name accepted");
}

// ---------- 3. 账号存取 ----------
static void TestAccountStorage() {
    std::printf("\n== 3. account storage ==\n");
    rb::pal::RemoveFile(rb::AccountsIniPath());

    rb::Account a1;
    std::wstring err;
    rb::MakeOfflineAccount(L"Player", a1, err);
    Check(rb::AddAccount(a1, err), "add first account", U8(err));
    Check(rb::DefaultAccountId() == a1.id, "first account becomes default");

    rb::Account a2;
    a2.id = rb::NewAccountId();
    a2.type = rb::AccountType::Authlib;
    a2.name = L"LittleSkinUser";
    a2.uuid = L"0123456789abcdef0123456789abcdef";
    a2.authserver = L"https://littleskin.cn/api/yggdrasil";
    a2.accessToken = L"token with \\ and \" chars";   // 故意放特殊字符，测 ini 转义健壮性
    a2.clientToken = L"client-token-123";
    a2.note = L"测试账号";
    Check(rb::AddAccount(a2, err), "add authlib account", U8(err));

    std::vector<rb::Account> list = rb::LoadAccounts();
    Check(list.size() == 2, "load 2 accounts");

    rb::Account got;
    Check(rb::FindAccount(a2.id, got), "find by id");
    Check(got.accessToken == a2.accessToken, "token survives round-trip",
          U8(got.accessToken));
    Check(got.authserver == a2.authserver, "authserver survives round-trip");

    Check(rb::SetDefaultAccountId(a2.id, err), "set default to second");
    Check(rb::DefaultAccountId() == a2.id, "default id updated");

    rb::Account def;
    Check(rb::GetDefaultAccount(def) && def.id == a2.id, "get default account");

    got.accessToken = L"refreshed-token";
    Check(rb::UpdateAccount(got, err), "update token", U8(err));
    Check(rb::FindAccount(a2.id, got) && got.accessToken == L"refreshed-token",
          "updated token persisted");

    Check(rb::RemoveAccount(a2.id, err), "remove account", U8(err));
    Check(rb::LoadAccounts().size() == 1, "one account left");
    Check(rb::DefaultAccountId() == a1.id, "default falls back to remaining");

    // 文件确实落在 rb-data/accounts.ini
    Check(rb::FileExists(rb::AccountsIniPath()), "accounts.ini created",
          U8(rb::AccountsIniPath()));
}

// ---------- 4. 解析真实响应 ----------
static void TestParsing() {
    std::printf("\n== 4. parse real responses ==\n");

    // 真实抓的 LittleSkin 错误响应
    std::string errJson =
        "{\"error\":\"ForbiddenOperationException\","
        "\"errorMessage\":\"\xe7\x94\xa8\xe6\x88\xb7\xe5\x90\x8d\xe6\x88\x96\xe5\xaf\x86"
        "\xe7\xa0\x81\xe9\x94\x99\xe8\xaf\xaf\xe3\x80\x82Incorrect username or password.\"}";

    rb::Account out;
    std::wstring code, msg;
    bool ok = rb::AuthlibParseLoginResponse(errJson, out, code, msg);
    Check(!ok, "error json is not treated as success");
    Check(code == L"ForbiddenOperationException", "error code parsed", U8(code));
    LogLine("       server message: " + U8(msg));

    // 成功响应（按 Yggdrasil 规范构造，id 为不带横线的 32 位）
    std::string okJson =
        "{\"accessToken\":\"tok_abc\",\"clientToken\":\"ct_xyz\","
        "\"availableProfiles\":[{\"id\":\"069a79f444e94726a5befca90e38aaf5\",\"name\":\"jeb_\"}],"
        "\"selectedProfile\":{\"id\":\"069a79f444e94726a5befca90e38aaf5\",\"name\":\"jeb_\"}}";
    out = rb::Account();
    ok = rb::AuthlibParseLoginResponse(okJson, out, code, msg);
    Check(ok, "success json parsed");
    Check(out.accessToken == L"tok_abc", "accessToken parsed");
    Check(out.name == L"jeb_", "profile name parsed");
    Check(out.uuid == L"069a79f4-44e9-4726-a5be-fca90e38aaf5", "uuid dashed correctly",
          U8(out.uuid));

    // 元数据：meta.serverName
    std::string metaJson =
        "{\"meta\":{\"serverName\":\"LittleSkin\",\"implementationName\":\"Yggdrasil Connect\","
        "\"feature.non_email_login\":true},\"skinDomains\":[\"littleskin.cn\"]}";
    std::wstring server;
    Check(rb::AuthlibParseMetaServerName(metaJson, server) && server == L"LittleSkin",
          "meta serverName parsed", U8(server));

    // 空响应 / 垃圾响应不能崩
    ok = rb::AuthlibParseLoginResponse("", out, code, msg);
    Check(!ok, "empty body handled");
    ok = rb::AuthlibParseLoginResponse("not a json at all", out, code, msg);
    Check(!ok, "garbage body handled");
}

// ---------- 5. 启动参数 ----------
static void TestLaunchArgs() {
    std::printf("\n== 5. launch args ==\n");

    rb::Account off;
    std::wstring err;
    rb::MakeOfflineAccount(L"Player", off, err);

    rb::AuthLaunchArgs a1 = rb::BuildAuthLaunchArgs(off);
    Check(a1.jvm.empty(), "offline has no jvm args");
    Check(a1.game.size() == 10, "offline game arg count = 10");
    Check(a1.game[0] == L"--username" && a1.game[1] == L"Player", "offline --username");
    // 顺序: --username name --uuid uuid --accessToken 0 --userType legacy --userProperties {}
    Check(a1.game[4] == L"--accessToken" && a1.game[5] == L"0", "offline token = 0");
    Check(a1.game[8] == L"--userProperties" && a1.game[9] == L"{}", "userProperties = {}");
    Check(a1.game[6] == L"--userType", "offline --userType present");
    Check(a1.game[7] == L"legacy", "offline userType = legacy");

    rb::Account al;
    al.id = L"acc_x";
    al.type = rb::AccountType::Authlib;
    al.name = L"LittleSkinUser";
    al.uuid = L"069a79f4-44e9-4726-a5be-fca90e38aaf5";
    al.authserver = L"https://littleskin.cn/api/yggdrasil";
    al.accessToken = L"tok_abc";

    rb::AuthLaunchArgs a2 = rb::BuildAuthLaunchArgs(al);
    Check(a2.game.size() == 10, "authlib game arg count = 10");
    Check(a2.game[6] == L"--userType" && a2.game[7] == L"mojang", "authlib userType = mojang");
    Check(a2.game[3] == L"069a79f4-44e9-4726-a5be-fca90e38aaf5", "authlib uuid passed");
    Check(a2.game[5] == L"tok_abc", "authlib token passed");
}

// ---------- 6. authlib-injector 参数 ----------
static void TestInjectorArg() {
    std::printf("\n== 6. authlib-injector args ==\n");

    rb::Account off;
    std::wstring err;
    rb::MakeOfflineAccount(L"Player", off, err);
    Check(rb::BuildJavaAgentArg(off).empty(), "offline needs no injector");

    rb::Account al;
    al.id = L"acc_x";
    al.type = rb::AccountType::Authlib;
    al.name = L"u";
    al.uuid = L"069a79f4-44e9-4726-a5be-fca90e38aaf5";
    al.authserver = L"https://littleskin.cn/api/yggdrasil";
    al.accessToken = L"tok";

    // jar 不存在 → 不给参数（避免 -javaagent 指向不存在的文件导致 JVM 直接崩）
    rb::pal::RemoveFile(rb::AuthlibInjectorJarPath());
    Check(rb::BuildJavaAgentArg(al).empty(), "no arg when jar missing");

    // 放一个假 jar，检查参数格式
    rb::EnsureDir(rb::AuthLibDir());
    std::string dummy = "PK fake jar";
    rb::WriteFileUtf8(rb::AuthlibInjectorJarPath(), dummy);
    std::wstring arg = rb::BuildJavaAgentArg(al);
    std::wstring expect = L"-javaagent:\"" + rb::AuthlibInjectorJarPath() +
                          L"\"=https://littleskin.cn/api/yggdrasil";
    Check(arg == expect, "javaagent arg format", U8(arg));

    rb::AuthLaunchArgs la = rb::BuildAuthLaunchArgs(al);
    Check(!la.jvm.empty() && la.jvm[0] == expect, "javaagent goes into jvm args");
    Check(la.jvm.size() == 2 && la.jvm[1] == L"-Dauthlibinjector.side=client",
          "side=client flag added");

    // 清掉假 jar，别影响真实测试
    rb::pal::RemoveFile(rb::AuthlibInjectorJarPath());
}

// ---------- 7. 联网（可选） ----------
static void TestNetwork() {
    std::printf("\n== 7. live network (LittleSkin) ==\n");

    std::wstring server;
    bool ok = rb::AuthlibFetchServerName(rb::LittleSkinApiRoot(), server);
    Check(ok, "fetch api meta", U8(server));
    if (ok) Check(server == L"LittleSkin", "api root belongs to LittleSkin", U8(server));

    // 故意用不存在的账号，验证：网络通 + 403 + 错误码解析
    rb::AuthResult r = rb::AuthlibLogin(rb::LittleSkinApiRoot(),
                                        L"rockbox_test_nonexistent_0001", L"wrong-password");
    Check(!r.ok, "bogus login fails");
    Check(r.status == 403, "bogus login returns HTTP 403");
    Check(r.errorCode == L"ForbiddenOperationException", "error code is ForbiddenOperationException");
    Check(!r.errorMsg.empty(), "friendly error message produced");
    LogLine("       status=" + std::to_string(r.status) + " msg=" + U8(r.errorMsg));

    // 下载真实的 authlib-injector 并校验 sha256
    std::wstring err;
    bool inj = rb::EnsureAuthlibInjector(false, err);
    Check(inj, "ensure authlib-injector", U8(err));
    if (inj) {
        std::error_code szEc;
        std::uintmax_t sz = std::filesystem::file_size(
            std::filesystem::path(rb::WideToUtf8(rb::AuthlibInjectorJarPath())), szEc);
        Check(!szEc && sz > 100 * 1024, "injector jar size sensible (bytes)",
              std::to_string((unsigned long long)sz));
        Check(!rb::AuthlibInjectorVersion().empty(), "injector version recorded",
              U8(rb::AuthlibInjectorVersion()));

        rb::Account al;
        al.type = rb::AccountType::Authlib;
        al.name = L"u";
        al.authserver = rb::LittleSkinApiRoot();
        al.accessToken = L"tok";
        Check(!rb::BuildJavaAgentArg(al).empty(), "real jar produces javaagent arg");
    }
}

// ============================
int main(int argc, char** argv) {
    rb::selftest::SetupDataDir();
    bool net = false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--net") == 0) net = true;

    std::printf("RockBox Launcher auth module self-test\n");
    if (net) std::printf("mode: with live network\n");

    LogLine("RockBox auth self-test");

    TestOfflineUuid();
    TestMakeOfflineAccount();
    TestAccountStorage();
    TestParsing();
    TestLaunchArgs();
    TestInjectorArg();
    if (net) TestNetwork();

    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    LogLine(std::to_string(g_pass) + " passed, " + std::to_string(g_fail) + " failed");

    // UTF-8 日志，方便在别的系统上看中文
    rb::WriteFileUtf8(rb::Join(rb::ExeDir(), L"auth_selftest.log"), g_log);

    return g_fail == 0 ? 0 : 1;
}
