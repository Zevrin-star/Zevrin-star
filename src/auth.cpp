// RockBox Launcher｜岩匣启动器 —— 账号模块实现
#include "auth.h"
#include "core.h"
#include "net.h"
#include "jsonmini.h"

#include "pal.h"
#ifdef _WIN32
#include <wincrypt.h>
#endif
#include <map>
#include <set>
#include <algorithm>
#include <cwctype>
#include <cstdio>
#include <cctype>
#include <chrono>
#include <thread>

namespace rb {

// ============================================================
// 小工具
// ============================================================
static std::wstring TrimW(const std::wstring& s) {
    size_t b = s.find_first_not_of(L" \t\r\n");
    if (b == std::wstring::npos) return L"";
    size_t e = s.find_last_not_of(L" \t\r\n");
    return s.substr(b, e - b + 1);
}

static std::wstring StripTrailingSlash(std::wstring s) {
    while (!s.empty() && (s.back() == L'/' || s.back() == L'\\')) s.pop_back();
    return s;
}

static bool IEqualsAscii(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
    return true;
}

static std::wstring NumToW(unsigned long long v) {
    wchar_t b[32];
    swprintf(b, (int)sizeof(b)/sizeof(b[0]),L"%llu", v);
    return b;
}

std::wstring AccountTypeText(AccountType t) {
    switch (t) {
    case AccountType::Authlib:   return L"第三方皮肤";
    case AccountType::Microsoft: return L"微软正版";
    default:                     return L"离线";
    }
}

// ============================================================
// 带 [section] 的 ini
// ============================================================
namespace {

struct SectionIni {
    // section 名 → (key → value)；section 名可能为空（文件头部的无段内容）
    std::map<std::wstring, std::map<std::wstring, std::wstring>> sec;
    std::vector<std::wstring> order;  // 保持写回顺序
};

static SectionIni ParseSectionIni(const std::wstring& text) {
    SectionIni ini;
    std::wstring cur;
    ini.order.push_back(cur);

    std::wstring line;
    for (size_t i = 0; i <= text.size(); ++i) {
        wchar_t c = (i < text.size()) ? text[i] : L'\n';
        if (c == L'\r') continue;
        if (c != L'\n') { line.push_back(c); continue; }

        std::wstring t = TrimW(line);
        line.clear();
        if (t.empty() || t[0] == L'#' || t[0] == L';') continue;

        if (t.front() == L'[' && t.back() == L']') {
            cur = TrimW(t.substr(1, t.size() - 2));
            if (ini.sec.find(cur) == ini.sec.end()) ini.order.push_back(cur);
            ini.sec[cur];  // 确保存在
            continue;
        }
        size_t eq = t.find(L'=');
        if (eq == std::wstring::npos) continue;
        ini.sec[cur][TrimW(t.substr(0, eq))] = TrimW(t.substr(eq + 1));
    }
    return ini;
}

static std::wstring BuildSectionIni(const SectionIni& ini) {
    std::wstring out;
    std::set<std::wstring> written;
    for (const std::wstring& name : ini.order) {
        if (!written.insert(name).second) continue;  // 同一段只写一次
        auto it = ini.sec.find(name);
        if (it == ini.sec.end()) continue;
        bool empty = it->second.empty();
        if (name.empty() && empty) continue;
        if (!name.empty()) {
            out += L"[";
            out += name;
            out += L"]\r\n";
        }
        for (const auto& kv : it->second) {
            out += kv.first;
            out += L"=";
            out += kv.second;
            out += L"\r\n";
        }
        out += L"\r\n";
    }
    return out;
}

} // namespace

std::wstring AccountsIniPath() { return Join(DataDir(), L"accounts.ini"); }

std::wstring NewAccountId() {
#ifdef _WIN32
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    return L"acc_" + NumToW((unsigned long long)t.QuadPart);
#else
    auto ms = std::chrono::steady_clock::now().time_since_epoch().count();
    return L"acc_" + NumToW((unsigned long long)ms);
#endif
}

// ============================================================
// 账号读写
// ============================================================
std::vector<Account> LoadAccounts() {
    std::vector<Account> list;
    std::string raw;
    if (!ReadFileUtf8(AccountsIniPath(), raw)) return list;

    SectionIni ini = ParseSectionIni(Utf8ToWide(raw));
    for (const auto& kv : ini.sec) {
        const std::wstring& id = kv.first;
        if (id.size() < 4 || id.compare(0, 4, L"acc_") != 0) continue;  // 跳过 [general]
        const auto& m = kv.second;

        Account a;
        a.id = id;
        auto it = m.find(L"type");
        a.type = AccountType::Offline;
        if (it != m.end()) {
            if (it->second == L"authlib")        a.type = AccountType::Authlib;
            else if (it->second == L"microsoft") a.type = AccountType::Microsoft;
        }
        if ((it = m.find(L"name")) != m.end()) a.name = it->second;
        if ((it = m.find(L"uuid")) != m.end()) a.uuid = it->second;
        if ((it = m.find(L"authserver")) != m.end()) a.authserver = it->second;
        if ((it = m.find(L"accessToken")) != m.end()) a.accessToken = it->second;
        if ((it = m.find(L"clientToken")) != m.end()) a.clientToken = it->second;
        if ((it = m.find(L"refreshToken")) != m.end()) a.refreshToken = it->second;
        if ((it = m.find(L"note")) != m.end()) a.note = it->second;
        list.push_back(a);
    }
    return list;
}

static bool SaveAccountsInternal(const std::vector<Account>& list,
                                const std::wstring& defaultId, std::wstring& err) {
    err.clear();
    if (!EnsureDir(DataDir())) { err = L"无法创建数据目录：" + DataDir(); return false; }

    SectionIni ini;
    ini.order.push_back(L"general");
    ini.sec[L"general"][L"default"] = defaultId;

    for (const Account& a : list) {
        if (a.id.empty()) continue;
        ini.order.push_back(a.id);
        std::map<std::wstring, std::wstring>& m = ini.sec[a.id];
        m[L"type"] = (a.type == AccountType::Authlib)   ? L"authlib"
                   : (a.type == AccountType::Microsoft) ? L"microsoft"
                                                        : L"offline";
        m[L"name"] = a.name;
        m[L"uuid"] = a.uuid;
        m[L"authserver"] = a.authserver;
        m[L"accessToken"] = a.accessToken;
        m[L"clientToken"] = a.clientToken;
        m[L"refreshToken"] = a.refreshToken;
        m[L"note"] = a.note;
    }

    if (!WriteFileUtf8(AccountsIniPath(), WideToUtf8(BuildSectionIni(ini)))) {
        err = L"写入账号文件失败：" + AccountsIniPath();
        return false;
    }
    return true;
}

bool SaveAccounts(const std::vector<Account>& list, std::wstring& err) {
    std::wstring def = DefaultAccountId();
    // 默认账号不在列表里（或被删了）时，自动指回第一个
    bool inList = false;
    for (const Account& a : list) if (a.id == def) inList = true;
    if (!inList) def = list.empty() ? L"" : list[0].id;
    return SaveAccountsInternal(list, def, err);
}

bool AddAccount(const Account& acc, std::wstring& err) {
    err.clear();
    if (acc.id.empty() || acc.name.empty()) { err = L"账号缺少 id 或名字"; return false; }

    std::vector<Account> list = LoadAccounts();
    for (const Account& a : list) {
        if (a.id == acc.id) { err = L"账号 id 重复：" + acc.id; return false; }
    }
    list.push_back(acc);

    // 第一个账号自动设为默认
    std::wstring def = DefaultAccountId();
    if (def.empty()) def = acc.id;
    return SaveAccountsInternal(list, def, err);
}

bool UpdateAccount(const Account& acc, std::wstring& err) {
    err.clear();
    std::vector<Account> list = LoadAccounts();
    for (Account& a : list) {
        if (a.id == acc.id) {
            a = acc;
            std::wstring def = DefaultAccountId();
            if (def.empty()) def = acc.id;
            return SaveAccountsInternal(list, def, err);
        }
    }
    err = L"账号不存在：" + acc.id;
    return false;
}

bool RemoveAccount(const std::wstring& id, std::wstring& err) {
    err.clear();
    std::vector<Account> list = LoadAccounts();
    bool found = false;
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].id == id) { list.erase(list.begin() + (long)i); found = true; break; }
    }
    if (!found) { err = L"账号不存在"; return false; }

    std::wstring def = DefaultAccountId();
    if (def == id || def.empty()) def = list.empty() ? L"" : list[0].id;
    return SaveAccountsInternal(list, def, err);
}

bool FindAccount(const std::wstring& id, Account& out) {
    std::vector<Account> list = LoadAccounts();
    for (const Account& a : list) {
        if (a.id == id) { out = a; return true; }
    }
    return false;
}

std::wstring DefaultAccountId() {
    std::string raw;
    if (!ReadFileUtf8(AccountsIniPath(), raw)) return L"";
    SectionIni ini = ParseSectionIni(Utf8ToWide(raw));
    auto g = ini.sec.find(L"general");
    if (g == ini.sec.end()) return L"";
    auto it = g->second.find(L"default");
    return (it == g->second.end()) ? L"" : it->second;
}

bool SetDefaultAccountId(const std::wstring& id, std::wstring& err) {
    err.clear();
    std::string raw;
    ReadFileUtf8(AccountsIniPath(), raw);
    SectionIni ini = ParseSectionIni(Utf8ToWide(raw));
    ini.order.push_back(L"general");
    ini.sec[L"general"][L"default"] = id;
    if (!WriteFileUtf8(AccountsIniPath(), WideToUtf8(BuildSectionIni(ini)))) {
        err = L"写入账号文件失败";
        return false;
    }
    return true;
}

bool GetDefaultAccount(Account& out) {
    std::wstring id = DefaultAccountId();
    if (id.empty()) return false;
    if (FindAccount(id, out)) return true;

    // 默认指定的账号没了，退回第一个
    std::vector<Account> list = LoadAccounts();
    if (list.empty()) return false;
    out = list[0];
    return true;
}

// ============================================================
// 加密工具（Windows：系统自带 advapi32 / crypt32；POSIX：PAL → OpenSSL）
// ============================================================
#ifdef _WIN32
static bool HashDataHex(ALG_ID alg, DWORD provType, const void* data, DWORD len,
                        std::string& hex, int digestSize) {
    hex.clear();
    HCRYPTPROV prov = 0;
    if (!CryptAcquireContextW(&prov, nullptr, nullptr, provType, CRYPT_VERIFYCONTEXT))
        return false;

    HCRYPTHASH hash = 0;
    bool ok = false;
    if (CryptCreateHash(prov, alg, 0, 0, &hash)) {
        if (CryptHashData(hash, (const BYTE*)data, len, 0)) {
            BYTE buf[32];
            DWORD outLen = (DWORD)digestSize;
            if (CryptGetHashParam(hash, HP_HASHVAL, buf, &outLen, 0)) {
                char t[8];
                for (int i = 0; i < digestSize; ++i) {
                    std::snprintf(t, sizeof(t), "%02x", buf[i]);
                    hex += t;
                }
                ok = true;
            }
        }
        CryptDestroyHash(hash);
    }
    CryptReleaseContext(prov, 0);
    return ok;
}

static bool Sha256FileHex(const std::wstring& path, std::string& hex) {
    hex.clear();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;

    HCRYPTPROV prov = 0;
    if (!CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
        CloseHandle(f);
        return false;
    }
    HCRYPTHASH hash = 0;
    bool ok = false;
    if (CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash)) {
        BYTE buf[65536];
        DWORD read = 0;
        bool hashed = true;
        while (ReadFile(f, buf, sizeof(buf), &read, nullptr) && read > 0) {
            if (!CryptHashData(hash, buf, read, 0)) { hashed = false; break; }
        }
        if (hashed) {
            BYTE digest[32];
            DWORD len = 32;
            if (CryptGetHashParam(hash, HP_HASHVAL, digest, &len, 0)) {
                char t[8];
                for (int i = 0; i < 32; ++i) {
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
static bool Sha256FileHex(const std::wstring& path, std::string& hex) {
    return pal::Sha256FileHex(path, hex);
}
#endif

static bool Md5DataHex(const std::string& data, std::string& hex) {
#ifdef _WIN32
    return HashDataHex(CALG_MD5, PROV_RSA_FULL, data.data(), (DWORD)data.size(), hex, 16);
#else
    return pal::Md5Hex(data, hex);
#endif
}

// ============================================================
// 离线 UUID
//   Java: UUID.nameUUIDFromBytes(("OfflinePlayer:" + name).getBytes(UTF_8))
//   → MD5，然后 version=3、variant=IETF(10)
// ============================================================
std::wstring OfflineUuid(const std::wstring& playerName) {
    std::string src = "OfflinePlayer:";
    src += WideToUtf8(playerName);

    std::string hex;
    if (!Md5DataHex(src, hex))
        return L"";

    // byte6 高 4 位 = 3（版本）；对应 hex 第 13 个字符
    hex[12] = '3';
    // byte8 高 2 位 = 10（variant）；对应 hex 第 17 个字符的高 2 位
    int nib = (int)(std::isalpha((unsigned char)hex[16])
                        ? (std::tolower((unsigned char)hex[16]) - 'a' + 10)
                        : (hex[16] - '0'));
    nib = (nib & 0x3) | 0x8;
    hex[16] = "0123456789abcdef"[nib];

    std::wstring out;
    for (size_t i = 0; i < 32; ++i) {
        if (i == 8 || i == 12 || i == 16 || i == 20) out.push_back(L'-');
        out.push_back((wchar_t)hex[i]);
    }
    return out;
}

bool MakeOfflineAccount(const std::wstring& name, Account& out, std::wstring& err) {
    err.clear();
    std::wstring n = TrimW(name);
    if (n.empty()) { err = L"玩家名不能为空"; return false; }
    if (n.size() > 16) { err = L"玩家名太长（最多 16 个字符）"; return false; }
    if (n.find(L' ') != std::wstring::npos || n.find(L'"') != std::wstring::npos) {
        err = L"玩家名不能包含空格或引号";
        return false;
    }

    out = Account();
    out.id = NewAccountId();
    out.type = AccountType::Offline;
    out.name = n;
    out.uuid = OfflineUuid(n);
    out.authserver.clear();
    out.accessToken.clear();
    out.clientToken.clear();
    out.note = L"离线账号";
    if (out.uuid.empty()) { err = L"生成离线 UUID 失败"; return false; }
    return true;
}

// ============================================================
// JSON 取值（只做"按键取值"，够解析 Yggdrasil 响应）
// ============================================================
static size_t JsonFindKey(const std::string& s, const char* key, size_t start, size_t limit) {
    if (start >= s.size()) return std::string::npos;
    if (limit > s.size()) limit = s.size();

    std::string pat = std::string("\"") + key + "\"";
    size_t p = start;
    while (true) {
        p = s.find(pat, p);
        if (p == std::string::npos || p >= limit) return std::string::npos;
        size_t q = p + pat.size();
        while (q < s.size() && std::isspace((unsigned char)s[q])) ++q;
        if (q < s.size() && s[q] == ':') return p;
        p += pat.size();
    }
}

static bool JsonReadStringAt(const std::string& s, size_t keyPos, size_t limit, std::string& out) {
    out.clear();
    size_t q = s.find(':', keyPos);
    if (q == std::string::npos || q >= limit) return false;
    ++q;
    while (q < s.size() && std::isspace((unsigned char)s[q])) ++q;
    if (q >= s.size() || s[q] != '"') return false;

    size_t i = q + 1;
    while (i < s.size() && i < limit) {
        if (s[i] == '\\') { i += 2; continue; }
        if (s[i] == '"') break;
        ++i;
    }
    if (i >= s.size() || i >= limit) return false;
    out = s.substr(q + 1, i - q - 1);
    return true;
}

static bool JsonGetString(const std::string& s, const char* key, size_t start, size_t limit,
                          std::wstring& out) {
    out.clear();
    size_t p = JsonFindKey(s, key, start, limit);
    if (p == std::string::npos) return false;
    std::string v;
    if (!JsonReadStringAt(s, p, limit, v)) return false;
    out = Utf8ToWide(v);
    return true;
}

// 32 位 hex（可能带横线）→ 标准 8-4-4-4-12
static std::wstring NormalizeUuid(const std::wstring& raw) {
    std::wstring hex;
    for (wchar_t c : raw) {
        if (std::iswxdigit(c)) hex.push_back((wchar_t)std::tolower((int)c));
        if (hex.size() == 32) break;
    }
    if (hex.size() != 32) return raw;  // 不是标准 32 位就原样返回，交给上层报错
    std::wstring out;
    for (size_t i = 0; i < 32; ++i) {
        if (i == 8 || i == 12 || i == 16 || i == 20) out.push_back(L'-');
        out.push_back(hex[i]);
    }
    return out;
}

// ============================================================
// Yggdrasil 协议
// ============================================================
std::wstring LittleSkinApiRoot() { return L"https://littleskin.cn/api/yggdrasil"; }

static std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b";  break;
        case '\f': out += "\\f";  break;
        case '\n': out += "\\n";  break;
        case '\r': out += "\\r";  break;
        case '\t': out += "\\t";  break;
        default:
            if (c < 0x20) {
                char b[8];
                std::snprintf(b, sizeof(b), "\\u%04x", c);
                out += b;
            } else {
                out.push_back((char)c);
            }
        }
    }
    return out;
}

static std::wstring RandomHex(int bytes) {
#ifdef _WIN32
    BYTE buf[32];
    if (bytes > 32) bytes = 32;
    HCRYPTPROV prov = 0;
    if (!CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
        return L"0000000000000000";
    CryptGenRandom(prov, (DWORD)bytes, buf);
    CryptReleaseContext(prov, 0);

    std::string hex;
    char t[8];
    for (int i = 0; i < bytes; ++i) {
        std::snprintf(t, sizeof(t), "%02x", buf[i]);
        hex += t;
    }
    return Utf8ToWide(hex);
#else
    return Utf8ToWide(pal::RandomHex(bytes > 32 ? 32 : bytes));
#endif
}

bool AuthlibParseLoginResponse(const std::string& json, Account& out,
                               std::wstring& errorCode, std::wstring& errorMsg) {
    errorCode.clear();
    errorMsg.clear();

    std::wstring token, ct, uname, uuid;
    JsonGetString(json, "accessToken", 0, json.size(), token);
    JsonGetString(json, "clientToken", 0, json.size(), ct);

    // selectedProfile 里的 id / name 才是这个账号真正要用的
    size_t sp = JsonFindKey(json, "selectedProfile", 0, json.size());
    if (sp != std::string::npos) {
        size_t limit = sp + 2048;
        std::wstring pid, pname;
        JsonGetString(json, "id", sp, limit, pid);
        JsonGetString(json, "name", sp, limit, pname);
        uuid = NormalizeUuid(pid);
        uname = pname;
    }

    if (token.empty() || uuid.empty() || uname.empty()) {
        // 失败响应：{"error":"...","errorMessage":"..."}
        std::wstring code, msg;
        JsonGetString(json, "error", 0, json.size(), code);
        JsonGetString(json, "errorMessage", 0, json.size(), msg);
        errorCode = code;
        errorMsg = msg;
        return false;
    }

    out.accessToken = token;
    out.clientToken = ct.empty() ? out.clientToken : ct;
    out.name = uname;
    out.uuid = uuid;
    return true;
}

bool AuthlibParseMetaServerName(const std::string& json, std::wstring& serverName) {
    serverName.clear();
    size_t meta = JsonFindKey(json, "meta", 0, json.size());
    if (meta == std::string::npos) return false;
    return JsonGetString(json, "serverName", meta, meta + 4096, serverName);
}

AuthResult AuthlibLogin(const std::wstring& apiRoot, const std::wstring& username,
                        const std::wstring& password) {
    AuthResult r;
    std::wstring root = StripTrailingSlash(apiRoot);
    if (root.empty()) { r.errorMsg = L"接口地址为空"; return r; }
    if (TrimW(username).empty() || password.empty()) {
        r.errorMsg = L"用户名和密码不能为空";
        return r;
    }

    std::wstring clientToken = RandomHex(8);  // 一次生成，请求体与本地保存都用它
    std::string body =
        std::string("{\"agent\":{\"name\":\"Minecraft\",\"version\":1},\"username\":\"") +
        JsonEscape(WideToUtf8(username)) + "\",\"password\":\"" +
        JsonEscape(WideToUtf8(password)) + "\",\"clientToken\":\"" +
        JsonEscape(WideToUtf8(clientToken)) + "\",\"requestUser\":false}";

    std::string resp;
    std::wstring err;
    if (!HttpRequest(L"POST", root + L"/authserver/authenticate", body, L"application/json",
                     resp, r.status, err)) {
        r.errorMsg = err;
        return r;
    }

    Account acc;
    acc.clientToken = clientToken;
    if (AuthlibParseLoginResponse(resp, acc, r.errorCode, r.errorMsg)) {
        acc.type = AccountType::Authlib;
        acc.authserver = root;
        acc.note = L"Youggdrasil 账号";
        r.account = acc;
        r.ok = true;
        return r;
    }

    // 翻译成用户能看懂的话
    std::wstring serverMsg = r.errorMsg;
    if (r.errorCode == L"ForbiddenOperationException") {
        r.errorMsg = L"用户名或密码错误，或该账号不存在。\n"
                     L"（有的皮肤站要求先用邮箱登录，或需要先验证邮箱）";
    } else if (r.errorCode == L"IllegalArgumentException") {
        r.errorMsg = L"用户名或密码格式不合法（不能为空）";
    } else {
        switch (r.status) {
        case 429:
            r.errorMsg = L"请求过于频繁，请稍后再试";
            break;
        case 400:
            r.errorMsg = L"请求参数有误" + (serverMsg.empty() ? L"" : L"：" + serverMsg);
            break;
        default:
            if (serverMsg.empty()) {
                wchar_t b[128];
                swprintf(b, (int)sizeof(b)/sizeof(b[0]),L"登录失败（HTTP %d），请稍后再试", r.status);
                r.errorMsg = b;
            } else {
                r.errorMsg = serverMsg;
            }
        }
    }
    return r;
}

AuthResult AuthlibRefresh(Account acc) {
    AuthResult r;
    if (acc.authserver.empty() || acc.accessToken.empty()) {
        r.errorMsg = L"没有可用的登录令牌，请重新登录";
        return r;
    }

    std::string body = std::string("{\"accessToken\":\"") +
                       JsonEscape(WideToUtf8(acc.accessToken)) + "\",\"clientToken\":\"" +
                       JsonEscape(WideToUtf8(acc.clientToken)) + "\",\"requestUser\":false}";

    std::string resp;
    std::wstring err;
    if (!HttpRequest(L"POST", StripTrailingSlash(acc.authserver) + L"/authserver/refresh", body,
                     L"application/json", resp, r.status, err)) {
        r.errorMsg = err;
        return r;
    }

    Account fresh = acc;
    if (AuthlibParseLoginResponse(resp, fresh, r.errorCode, r.errorMsg)) {
        fresh.type = AccountType::Authlib;
        fresh.authserver = acc.authserver;
        fresh.id = acc.id;
        fresh.note = acc.note;
        r.account = fresh;
        r.ok = true;
        return r;
    }

    if (r.errorCode == L"ForbiddenOperationException" || r.status == 403) {
        r.errorMsg = L"登录状态已过期，请重新输入账号密码登录";
    } else if (r.errorMsg.empty()) {
        wchar_t b[128];
        swprintf(b, (int)sizeof(b)/sizeof(b[0]),L"令牌续期失败（HTTP %d）", r.status);
        r.errorMsg = b;
    }
    return r;
}

bool AuthlibValidate(const Account& acc, int* status) {
    if (status) *status = 0;
    if (acc.authserver.empty() || acc.accessToken.empty()) return false;

    std::string body = std::string("{\"accessToken\":\"") +
                       JsonEscape(WideToUtf8(acc.accessToken)) + "\",\"clientToken\":\"" +
                       JsonEscape(WideToUtf8(acc.clientToken)) + "\"}";
    std::string resp;
    std::wstring err;
    int st = 0;
    if (!HttpRequest(L"POST", StripTrailingSlash(acc.authserver) + L"/authserver/validate",
                     body, L"application/json", resp, st, err)) {
        return false;
    }
    if (status) *status = st;
    return st == 204;
}

bool AuthlibInvalidate(Account& acc) {
    if (acc.authserver.empty() || acc.accessToken.empty()) return true;

    std::string body = std::string("{\"accessToken\":\"") +
                       JsonEscape(WideToUtf8(acc.accessToken)) + "\",\"clientToken\":\"" +
                       JsonEscape(WideToUtf8(acc.clientToken)) + "\"}";
    std::string resp;
    std::wstring err;
    int st = 0;
    bool sent = HttpRequest(L"POST", StripTrailingSlash(acc.authserver) + L"/authserver/invalidate",
                            body, L"application/json", resp, st, err);
    acc.accessToken.clear();  // 本地令牌一律作废，避免残留
    return sent && (st == 204 || st == 200);
}

bool AuthlibFetchServerName(const std::wstring& apiRoot, std::wstring& serverName) {
    serverName.clear();
    std::string resp;
    std::wstring err;
    if (!HttpGet(StripTrailingSlash(apiRoot), resp, err)) return false;
    return AuthlibParseMetaServerName(resp, serverName);
}

// ============================================================
// authlib-injector
// ============================================================
std::wstring AuthLibDir() { return Join(DataDir(), L"lib"); }
std::wstring AuthlibInjectorJarPath() { return Join(AuthLibDir(), L"authlib-injector.jar"); }

static std::wstring InjectorMetaPath() {
    return Join(AuthLibDir(), L"authlib-injector.version");
}

std::wstring AuthlibInjectorVersion() {
    std::string raw;
    if (!ReadFileUtf8(InjectorMetaPath(), raw)) return L"";
    // 文件内容格式："1.2.8 <sha256>"
    std::wstring text = Utf8ToWide(raw);
    size_t sp = text.find(L' ');
    return TrimW(text.substr(0, sp == std::wstring::npos ? text.size() : sp));
}

bool EnsureAuthlibInjector(bool forceUpdate, std::wstring& err) {
    err.clear();
    if (!EnsureDir(AuthLibDir())) {
        err = L"无法创建目录：" + AuthLibDir();
        return false;
    }

    std::wstring jar = AuthlibInjectorJarPath();
    std::wstring metaPath = InjectorMetaPath();

    // 本地版本 + 哈希，先做快速校验（文件被破坏也能发现）
    std::wstring localVer, localSha;
    {
        std::string raw;
        if (ReadFileUtf8(metaPath, raw)) {
            std::wstring text = Utf8ToWide(raw);
            size_t sp = text.find(L' ');
            localVer = TrimW(text.substr(0, sp));
            if (sp != std::wstring::npos) localSha = TrimW(text.substr(sp + 1));
        }
    }

    if (!forceUpdate && FileExists(jar) && !localSha.empty()) {
        std::string actual;
        if (Sha256FileHex(jar, actual) && IEqualsAscii(actual, WideToUtf8(localSha)))
            return true;  // 本地就是完整的一份，不联网
    }

    // 拉清单（BMCLAPI 优先，官方兜底）
    const wchar_t* kManifests[] = {
        L"https://bmclapi2.bangbang93.com/mirrors/authlib-injector/artifact/latest.json",
        L"https://authlib-injector.yushi.moe/artifact/latest.json",
    };
    std::string json;
    std::wstring lastErr;
    bool got = false;
    for (const wchar_t* url : kManifests) {
        if (HttpGet(url, json, lastErr)) { got = true; break; }
    }
    if (!got) {
        err = L"获取 authlib-injector 版本信息失败：" + lastErr;
        return false;
    }

    std::wstring dlUrl, version, sha;
    if (!JsonGetString(json, "download_url", 0, json.size(), dlUrl)) {
        err = L"authlib-injector 清单里没有 download_url";
        return false;
    }
    JsonGetString(json, "version", 0, json.size(), version);
    JsonGetString(json, "sha256", 0, json.size(), sha);

    if (!forceUpdate && version == localVer && FileExists(jar)) {
        std::string actual;
        if (Sha256FileHex(jar, actual) && IEqualsAscii(actual, WideToUtf8(localSha)))
            return true;
    }

    std::wstring dlErr;
    if (!HttpDownload(dlUrl, jar, nullptr, dlErr)) {
        err = L"下载 authlib-injector 失败：" + dlErr;
        return false;
    }

    if (!sha.empty()) {
        std::string actual;
        if (!Sha256FileHex(jar, actual) || !IEqualsAscii(actual, WideToUtf8(sha))) {
            pal::RemoveFile(jar);
            err = L"authlib-injector 哈希校验失败（文件可能损坏或被篡改），已删除";
            return false;
        }
    }

    WriteFileUtf8(metaPath, WideToUtf8(version + L" " + sha));
    return true;
}

std::wstring BuildJavaAgentArg(const Account& acc) {
    if (acc.type != AccountType::Authlib) return L"";
    if (acc.authserver.empty()) return L"";
    if (!FileExists(AuthlibInjectorJarPath())) return L"";
    return L"-javaagent:\"" + AuthlibInjectorJarPath() + L"\"=" + StripTrailingSlash(acc.authserver);
}

// ============================================================
// 启动参数
// ============================================================
AuthLaunchArgs BuildAuthLaunchArgs(const Account& acc) {
    AuthLaunchArgs a;

    if ((acc.type == AccountType::Authlib || acc.type == AccountType::Microsoft) &&
        !acc.accessToken.empty()) {
        std::wstring agent;
        if (acc.type == AccountType::Authlib) agent = BuildJavaAgentArg(acc);
        if (!agent.empty()) {
            a.jvm.push_back(agent);
            a.jvm.push_back(L"-Dauthlibinjector.side=client");
        }
        a.game.push_back(L"--username");
        a.game.push_back(acc.name);
        a.game.push_back(L"--uuid");
        a.game.push_back(acc.uuid);
        a.game.push_back(L"--accessToken");
        a.game.push_back(acc.accessToken);
        a.game.push_back(L"--userType");
        a.game.push_back(L"mojang");
        a.game.push_back(L"--userProperties");
        a.game.push_back(L"{}");
        return a;
    }

    // 离线（含"登录过但令牌失效"的第三方账号，会退回离线身份）
    std::wstring uuid = acc.uuid.empty() ? OfflineUuid(acc.name) : acc.uuid;
    a.game.push_back(L"--username");
    a.game.push_back(acc.name);
    a.game.push_back(L"--uuid");
    a.game.push_back(uuid);
    a.game.push_back(L"--accessToken");
    a.game.push_back(L"0");
    a.game.push_back(L"--userType");
    a.game.push_back(L"legacy");
    a.game.push_back(L"--userProperties");
    a.game.push_back(L"{}");
    return a;
}

// ============================================================
// 微软正版登录（OAuth 2.0 设备码流程）
// ============================================================
static const wchar_t* kMsOauthBase = L"https://login.microsoftonline.com/consumers/oauth2/v2.0/";
static const wchar_t* kMsXblUser   = L"https://user.auth.xboxlive.com/user/authenticate";
static const wchar_t* kMsXstsUrl   = L"https://xsts.auth.xboxlive.com/xsts/authorize";
static const wchar_t* kMcLoginUrl  = L"https://api.minecraftservices.com/authentication/login_with_xbox";
static const wchar_t* kMcProfileUrl= L"https://api.minecraftservices.com/minecraft/profile";

static std::string FormEncode(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back((char)c);
        } else {
            char buf[8];
            snprintf(buf, sizeof(buf), "%%%02X", c);
            out += buf;
        }
    }
    return out;
}

static std::wstring MsErrorText(const json::Value& v, const std::wstring& fallback) {
    std::wstring desc = v.GetW("error_description");
    std::wstring code = v.GetW("error");
    if (!desc.empty()) return desc;
    if (!code.empty()) return code;
    return fallback;
}

static std::wstring HttpCodeText(int status) {
    wchar_t b[32];
    swprintf(b, (int)sizeof(b)/sizeof(b[0]),L"（HTTP %d）", status);
    return b;
}

// 32 位无横线 UUID → 带横线的标准格式
static std::wstring DashedUuid(const std::wstring& raw) {
    std::wstring id;
    for (wchar_t c : raw) if (iswxdigit(c)) id.push_back((wchar_t)towlower(c));
    if (id.size() != 32) return raw;
    return id.substr(0, 8) + L"-" + id.substr(8, 4) + L"-" + id.substr(12, 4) + L"-" +
           id.substr(16, 4) + L"-" + id.substr(20, 12);
}

bool MsStartDeviceCode(const std::wstring& clientId, MsDeviceCode& out, std::wstring& err) {
    out = MsDeviceCode();
    err.clear();
    if (clientId.empty()) {
        err = L"还没有填微软登录的 client ID。\n\n请到「全局设置」填一个属于你自己的 Azure 应用 "
              L"client ID（免费注册，约 5 分钟），再回来点「微软登录」。";
        return false;
    }

    std::string body = "client_id=" + FormEncode(WideToUtf8(clientId)) +
                       "&scope=" + FormEncode("XboxLive.signin offline_access");

    std::string resp;
    int status = 0;
    if (!HttpRequestHeaders(L"POST", std::wstring(kMsOauthBase) + L"devicecode",
                            body, L"application/x-www-form-urlencoded", L"",
                            resp, status, err))
        return false;

    json::Value v;
    bool parsed = json::Parse(resp, v) && v.IsObject();
    if (status != 200) {
        err = (parsed ? MsErrorText(v, L"微软拒绝了设备码申请")
                      : L"微软拒绝了设备码申请") + HttpCodeText(status);
        return false;
    }
    if (!parsed) { err = L"微软返回的设备码内容无法解析"; return false; }

    out.deviceCode      = v.GetW("device_code");
    out.userCode        = v.GetW("user_code");
    out.verificationUri = v.GetW("verification_uri");
    if (out.verificationUri.empty()) out.verificationUri = L"https://www.microsoft.com/link";
    int exp = (int)v.GetNum("expires_in", 900);
    int itv = (int)v.GetNum("interval", 5);
    out.expiresIn = exp > 0 ? exp : 900;
    out.interval  = itv > 0 ? itv : 5;

    if (out.deviceCode.empty() || out.userCode.empty()) {
        err = L"微软返回的设备码不完整";
        return false;
    }
    return true;
}

MsPollResult MsPollDeviceToken(const std::wstring& clientId,
                               const std::wstring& deviceCode,
                               std::wstring& msAccessToken,
                               std::wstring& msRefreshToken,
                               std::wstring& err) {
    msAccessToken.clear();
    msRefreshToken.clear();
    err.clear();

    std::string body =
        "grant_type=" + FormEncode("urn:ietf:params:oauth:grant-type:device_code") +
        "&client_id=" + FormEncode(WideToUtf8(clientId)) +
        "&device_code=" + FormEncode(WideToUtf8(deviceCode));

    std::string resp;
    int status = 0;
    if (!HttpRequestHeaders(L"POST", std::wstring(kMsOauthBase) + L"token",
                            body, L"application/x-www-form-urlencoded", L"",
                            resp, status, err))
        return MsPollResult::Failed;

    json::Value v;
    if (!json::Parse(resp, v) || !v.IsObject()) {
        err = L"授权接口返回了无法解析的内容" + HttpCodeText(status);
        return MsPollResult::Failed;
    }

    if (status == 200) {
        msAccessToken  = v.GetW("access_token");
        msRefreshToken = v.GetW("refresh_token");
        if (msAccessToken.empty()) {
            err = L"微软没有返回 access_token";
            return MsPollResult::Failed;
        }
        return MsPollResult::Success;
    }

    std::wstring code = v.GetW("error");
    if (code == L"authorization_pending") return MsPollResult::Pending;
    if (code == L"slow_down")            return MsPollResult::SlowDown;
    if (code == L"authorization_declined" || code == L"access_denied")
        return MsPollResult::Declined;
    if (code == L"expired_token" || code == L"code_expired")
        return MsPollResult::Expired;

    err = MsErrorText(v, L"授权失败") + HttpCodeText(status);
    return MsPollResult::Failed;
}

bool MsRefreshAccessToken(const std::wstring& clientId,
                          const std::wstring& refreshToken,
                          std::wstring& msAccessToken,
                          std::wstring& msRefreshToken,
                          std::wstring& err) {
    msAccessToken.clear();
    msRefreshToken.clear();
    err.clear();
    if (clientId.empty() || refreshToken.empty()) {
        err = L"缺少 client ID 或 refresh_token";
        return false;
    }

    std::string body = "grant_type=refresh_token"
                       "&client_id=" + FormEncode(WideToUtf8(clientId)) +
                       "&refresh_token=" + FormEncode(WideToUtf8(refreshToken));

    std::string resp;
    int status = 0;
    if (!HttpRequestHeaders(L"POST", std::wstring(kMsOauthBase) + L"token",
                            body, L"application/x-www-form-urlencoded", L"",
                            resp, status, err))
        return false;

    json::Value v;
    if (status != 200 || !json::Parse(resp, v) || !v.IsObject()) {
        json::Value iv;
        err = (json::Parse(resp, iv) ? MsErrorText(iv, L"续期失败") : L"续期失败") +
              HttpCodeText(status);
        return false;
    }
    msAccessToken  = v.GetW("access_token");
    msRefreshToken = v.GetW("refresh_token");
    if (msRefreshToken.empty()) msRefreshToken = refreshToken;   // 有些情况不返回新 refresh
    if (msAccessToken.empty()) { err = L"续期没有拿到 access_token"; return false; }
    return true;
}

static std::wstring ShortBody(const std::string& body) {
    if (body.empty()) return L"";
    std::wstring w = Utf8ToWide(body);
    if (w.size() > 300) { w.resize(300); w += L"…"; }
    return L"\n服务器返回：" + w;
}

bool MsExchangeForMinecraft(const std::wstring& msAccessToken,
                            Account& out, std::wstring& err) {
    err.clear();
    if (msAccessToken.empty()) { err = L"缺少微软 access_token"; return false; }

    // ---- Xbox Live User Authenticate ----
    std::string ms = WideToUtf8(msAccessToken);
    std::string xblBody =
        "{\"Properties\":{\"AuthMethod\":\"RPS\","
        "\"SiteName\":\"user.auth.xboxlive.com\","
        "\"RpsTicket\":\"d=" + ms + "\"},"
        "\"RelyingParty\":\"http://auth.xboxlive.com\","
        "\"TokenType\":\"JWT\"}";
    std::string resp;
    int status = 0;
    if (!HttpRequestHeaders(L"POST", kMsXblUser, xblBody, L"application/json", L"",
                            resp, status, err))
        return false;

    json::Value v;
    if (status != 200 || !json::Parse(resp, v)) {
        err = L"Xbox Live 认证失败" + HttpCodeText(status);
        if (status == 401)
            err += L"\n（微软令牌无效或过期：重新登录一次；这类错误不是 Xbox 账户的问题）";
        else if (status == 400)
            err += L"\n（请求被服务器判为格式不对：先确认设置里的 client ID 是 36 位带横线的 GUID）";
        err += ShortBody(resp);
        return false;
    }
    std::wstring xblToken = v.GetW("Token");
    std::wstring uhs;
    {
        const json::Value* dc = v.Get("DisplayClaims");
        if (dc) { const json::Value* xui = dc->Get("xui"); if (xui && xui->At(0)) uhs = xui->At(0)->GetW("uhs"); }
    }
    if (xblToken.empty() || uhs.empty()) { err = L"Xbox Live 认证返回内容缺少 Token/uhs"; return false; }

    // ---- XSTS ----
    std::string xstsBody =
        "{\"Properties\":{\"SandboxId\":\"RETAIL\","
        "\"UserTokens\":[\"" + WideToUtf8(xblToken) + "\"]},"
        "\"RelyingParty\":\"rp://api.minecraftservices.com/\","
        "\"TokenType\":\"JWT\"}";
    resp.clear(); status = 0;
    if (!HttpRequestHeaders(L"POST", kMsXstsUrl, xstsBody, L"application/json", L"",
                            resp, status, err))
        return false;

    json::Value xv;
    bool xparsed = json::Parse(resp, xv);
    if (status != 200 || !xparsed) {
        std::wstring hint = L"XSTS 授权失败" + HttpCodeText(status);
        if (xparsed) {
            const json::Value* claims = xv.Get("XErr");
            long long xerr = claims ? (long long)claims->num : 0;
            if (xerr == 2148916233)
                hint += L"\n这个微软账号还没有 Xbox 账户：请先在 xbox.com 登录一次创建档案。";
            else if (xerr == 2148916235)
                hint += L"\n该账号所在地区不支持 Xbox Live（账号地区被限制）。";
            else if (xerr == 2148916238)
                hint += L"\n这是未成年账号，需要先被家长加入 Microsoft 家庭组。";
            else if (xerr == 2148916236 || xerr == 2148916237)
                hint += L"\n该账号需要先完成成人验证（年龄验证）。";
        }
        err = hint + ShortBody(resp);
        return false;
    }
    std::wstring xstsToken = xv.GetW("Token");
    if (xstsToken.empty()) { err = L"XSTS 没有返回 Token"; return false; }
    {
        const json::Value* dc = xv.Get("DisplayClaims");
        if (dc) { const json::Value* xui = dc->Get("xui"); if (xui && xui->At(0)) {
            std::wstring u = xui->At(0)->GetW("uhs"); if (!u.empty()) uhs = u; } }
    }

    // ---- Minecraft ----
    std::string mcBody = "{\"identityToken\":\"XBL3.0 x=" + WideToUtf8(uhs) + ";" +
                         WideToUtf8(xstsToken) + "\"}";
    resp.clear(); status = 0;
    if (!HttpRequestHeaders(L"POST", kMcLoginUrl, mcBody, L"application/json", L"",
                            resp, status, err))
        return false;

    json::Value mv;
    if (status != 200 || !json::Parse(resp, mv)) {
        err = L"Minecraft 登录失败" + HttpCodeText(status) +
              L"\n（如果一直失败，确认这个微软账号真的买过 Java 版 Minecraft）";
        return false;
    }
    std::wstring mcToken = mv.GetW("access_token");
    if (mcToken.empty()) { err = L"Minecraft 没有返回 access_token"; return false; }

    // ---- Profile（拿正版名 + UUID）----
    std::wstring authHeader = L"Authorization: Bearer " + mcToken + L"\r\n";
    resp.clear(); status = 0;
    if (!HttpRequestHeaders(L"GET", kMcProfileUrl, "", L"", authHeader, resp, status, err))
        return false;

    json::Value pv;
    bool pparsed = json::Parse(resp, pv);
    if (status != 200 || !pparsed || !pv.IsObject()) {
        err = L"这个账号没有 Minecraft Java 版档案" + HttpCodeText(status) +
              L"\n（常见于只有基岩版、或买了但没创建过档案的账号）";
        return false;
    }
    std::wstring name = pv.GetW("name");
    std::wstring id   = pv.GetW("id");
    if (name.empty() || id.empty()) { err = L"档案里没有玩家名或 UUID"; return false; }

    out.type         = AccountType::Microsoft;
    out.name         = name;
    out.uuid         = DashedUuid(id);
    out.accessToken  = mcToken;
    out.authserver   = L"Microsoft";
    out.note         = L"微软正版";
    return true;
}

bool MicrosoftLogin(const std::wstring& clientId,
                    const std::function<void(const MsDeviceCode&)>& onCode,
                    bool (*canceled)(),
                    Account& out, std::wstring& err) {
    err.clear();

    MsDeviceCode dc;
    if (!MsStartDeviceCode(clientId, dc, err)) return false;
    if (onCode) onCode(dc);

#ifdef _WIN32
    DWORD started = GetTickCount();
#else
    auto started = std::chrono::steady_clock::now();
#endif
    int interval = dc.interval;
    while (true) {
        if (canceled && canceled()) { err = L"已取消微软登录"; return false; }
#ifdef _WIN32
        bool expired = (int)((GetTickCount() - started) / 1000) > dc.expiresIn;
#else
        long elapsedSec = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - started).count();
        bool expired = elapsedSec > dc.expiresIn;
#endif
        if (expired) {
            err = L"代码已过期（有效期 " + NumToW((unsigned long long)dc.expiresIn) +
                  L" 秒），请重新点「微软登录」拿到新代码。";
            return false;
        }
#ifdef _WIN32
        Sleep((DWORD)interval * 1000);
#else
        std::this_thread::sleep_for(std::chrono::seconds(interval));
#endif

        std::wstring msAccess, msRefresh, e;
        MsPollResult r = MsPollDeviceToken(clientId, dc.deviceCode, msAccess, msRefresh, e);
        if (r == MsPollResult::Pending)  continue;
        if (r == MsPollResult::SlowDown) { interval += 5; continue; }
        if (r == MsPollResult::Declined) { err = L"你在微软页面上取消了授权"; return false; }
        if (r == MsPollResult::Expired)  { err = L"代码已过期，请重新点「微软登录」"; return false; }
        if (r == MsPollResult::Failed)   { err = e; return false; }

        Account acc;
        if (!MsExchangeForMinecraft(msAccess, acc, err)) return false;
        acc.refreshToken = msRefresh;
        out = acc;
        return true;
    }
}

bool MicrosoftEnsureFresh(Account& acc, const std::wstring& clientId, std::wstring& err) {
    err.clear();
    if (acc.type != AccountType::Microsoft) { err = L"不是微软账号"; return false; }
    if (clientId.empty() || acc.refreshToken.empty()) {
        err = L"这个微软账号缺少 client ID 或 refresh_token，请重新登录一次";
        return false;
    }
    std::wstring msAccess, msRefresh;
    if (!MsRefreshAccessToken(clientId, acc.refreshToken, msAccess, msRefresh, err)) return false;

    Account fresh;
    if (!MsExchangeForMinecraft(msAccess, fresh, err)) return false;
    fresh.id = acc.id;
    fresh.refreshToken = msRefresh;
    acc = fresh;
    return true;
}


} // namespace rb
