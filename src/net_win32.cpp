#ifdef _WIN32
// RockBox Launcher｜岩匣启动器 —— 网络模块实现
#include "net.h"
#include "core.h"

#include <winhttp.h>
#include <ctype.h>
#include <cstdio>

namespace rb {

static const wchar_t* kAgent = L"RockBoxLauncher/0.1 (portable; WinHTTP)";

struct UrlParts {
    std::wstring scheme;  // http / https
    std::wstring host;
    std::wstring path;    // 含 query
    WORD port = 0;
    bool secure = false;
};

// ---------------- 代理 ----------------
// 国内用户大量用 Clash / v2ray 之类，开了系统代理或设了环境变量。
// WinHTTP 默认不读 IE 的代理设置，这里主动跟随：环境变量优先，其次注册表。
static std::wstring TrimP(const std::wstring& s) {
    size_t b = s.find_first_not_of(L" \t\r\n");
    if (b == std::wstring::npos) return L"";
    size_t e = s.find_last_not_of(L" \t\r\n");
    return s.substr(b, e - b + 1);
}

struct ProxyCfg {
    bool valid = false;
    std::wstring server;
    std::wstring user;
    std::wstring pass;
};

static std::wstring GetEnvStr(const wchar_t* name) {
    wchar_t buf[1024];
    DWORD n = GetEnvironmentVariableW(name, buf, (DWORD)1024);
    if (n == 0 || n >= 1024) return L"";
    return std::wstring(buf, n);
}

static std::wstring WideFromRegString(HKEY key, const wchar_t* name) {
    wchar_t buf[1024];
    DWORD type = 0, len = sizeof(buf);
    if (RegQueryValueExW(key, name, nullptr, &type, (LPBYTE)buf, &len) != ERROR_SUCCESS)
        return L"";
    if (type != REG_SZ && type != REG_EXPAND_SZ) return L"";
    return std::wstring(buf, len / sizeof(wchar_t));
}

// 把 "http://user:pass@host:8080" / "host:8080" 拆成可用形式
static ProxyCfg ParseProxy(const std::wstring& raw) {
    ProxyCfg c;
    std::wstring s = raw;
    if (s.empty()) return c;

    size_t scheme = s.find(L"://");
    if (scheme != std::wstring::npos) s = s.substr(scheme + 3);
    size_t slash = s.find_first_of(L"/;");
    if (slash != std::wstring::npos) s = s.substr(0, slash);
    s = TrimP(s);
    if (s.empty()) return c;

    size_t at = s.rfind(L'@');
    if (at != std::wstring::npos) {
        std::wstring auth = s.substr(0, at);
        s = s.substr(at + 1);
        size_t colon = auth.find(L':');
        if (colon == std::wstring::npos) {
            c.user = auth;
        } else {
            c.user = auth.substr(0, colon);
            c.pass = auth.substr(colon + 1);
        }
    }
    if (s.empty()) return c;

    c.server = s;
    c.valid = true;
    return c;
}

static ProxyCfg DetectProxy() {
    // 1) 环境变量（curl/大多数工具都认这几个）
    const wchar_t* envs[] = {L"HTTPS_PROXY", L"https_proxy", L"HTTP_PROXY", L"http_proxy", L"ALL_PROXY", L"all_proxy"};
    for (const wchar_t* e : envs) {
        std::wstring v = GetEnvStr(e);
        if (!v.empty()) {
            ProxyCfg c = ParseProxy(v);
            if (c.valid) return c;
        }
    }

    // 2) 系统代理（Internet 选项）
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings",
                      0, KEY_READ, &key) == ERROR_SUCCESS) {
        ProxyCfg c;
        DWORD enable = 0, size = sizeof(enable), type = 0;
        RegQueryValueExW(key, L"ProxyEnable", nullptr, &type, (LPBYTE)&enable, &size);
        if (enable) {
            std::wstring val = WideFromRegString(key, L"ProxyServer");
            // "host:port" 或 "http=h:p;https=h:p"
            if (val.find(L'=') != std::wstring::npos) {
                std::wstring https = L"", http = L"";
                size_t p = 0;
                while (p < val.size()) {
                    size_t semi = val.find(L';', p);
                    std::wstring item = val.substr(p, semi == std::wstring::npos ? std::wstring::npos : semi - p);
                    size_t eq = item.find(L'=');
                    if (eq != std::wstring::npos) {
                        std::wstring k = item.substr(0, eq);
                        std::wstring v = item.substr(eq + 1);
                        if (k == L"https") https = v;
                        else if (k == L"http") http = v;
                    } else if (http.empty()) {
                        http = item;  // 有些写法直接裸地址
                    }
                    if (semi == std::wstring::npos) break;
                    p = semi + 1;
                }
                val = !https.empty() ? https : http;
                if (!val.empty() && val.find(L'=') != std::wstring::npos) val.clear();
            }
            if (!val.empty()) {
                c = ParseProxy(val);
                if (c.valid) {
                    RegCloseKey(key);
                    return c;
                }
            }
        }
        RegCloseKey(key);
    }
    return ProxyCfg();
}

static const ProxyCfg& ProxyOnce() {
    static ProxyCfg cfg;
    static bool inited = false;
    if (!inited) {
        cfg = DetectProxy();
        inited = true;
    }
    return cfg;
}

static std::wstring WinHttpErrText(DWORD code);

// 每次尝试的超时预算：择优探测用短预算（卡住的源尽快跳过），
// 正式拉取用宽预算（国内到镜像站首包可能要十几秒）。
struct HttpBudget {
    DWORD resolveMs = 6000;
    DWORD connectMs = 8000;
    DWORD sendMs    = 25000;
    DWORD receiveMs = 45000;
};

// winhttp.dll 是系统组件；用运行时 GetProcAddress 兼容 XP 之后所有版本
// useProxy=false 用于"代理配置存在但连不通"时的直连重试
static HINTERNET OpenSession(bool useProxy = true, const HttpBudget& bud = HttpBudget()) {
    HINTERNET s = WinHttpOpen(kAgent, WINHTTP_ACCESS_TYPE_NO_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return nullptr;

    // 超时必须显式设置：WinHTTP 默认 resolve/connect 无限期等待，
    // 网络不通时会把调用线程（以前就是 UI 线程）挂到「未响应」。
    WinHttpSetTimeouts(s, (int)bud.resolveMs, (int)bud.connectMs,
                       (int)bud.sendMs, (int)bud.receiveMs);

    const ProxyCfg& p = ProxyOnce();
    if (useProxy && p.valid) {
        WINHTTP_PROXY_INFO info{};
        info.dwAccessType = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
        info.lpszProxy = (LPWSTR)p.server.c_str();
        info.lpszProxyBypass = (LPWSTR)L"localhost;127.0.0.1;<local>";
        WinHttpSetOption(s, WINHTTP_OPTION_PROXY, &info, sizeof(info));
        if (!p.user.empty()) {
            WinHttpSetOption(s, WINHTTP_OPTION_PROXY_USERNAME, (LPVOID)p.user.c_str(),
                             (DWORD)(p.user.size() + 1));
        }
        if (!p.pass.empty()) {
            WinHttpSetOption(s, WINHTTP_OPTION_PROXY_PASSWORD, (LPVOID)p.pass.c_str(),
                             (DWORD)(p.pass.size() + 1));
        }
    }
    return s;
}

static bool CrackUrl(const std::wstring& url, UrlParts& out, std::wstring& err) {
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.dwSchemeLength = (DWORD)-1;
    uc.dwHostNameLength = (DWORD)-1;
    uc.dwUrlPathLength = (DWORD)-1;
    uc.dwExtraInfoLength = (DWORD)-1;

    if (!WinHttpCrackUrl(url.c_str(), (DWORD)url.size(), 0, &uc)) {
        err = L"地址格式不正确：" + url;
        return false;
    }
    std::wstring scheme(uc.lpszScheme, uc.dwSchemeLength);
    out.scheme = scheme;
    out.host.assign(uc.lpszHostName, uc.dwHostNameLength);
    out.port = uc.nPort;
    out.secure = (uc.nScheme == INTERNET_SCHEME_HTTPS);

    std::wstring path;
    if (uc.dwUrlPathLength > 0) path.assign(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (uc.dwExtraInfoLength > 0) path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    if (path.empty()) path = L"/";
    out.path = path;
    return true;
}

static HINTERNET SendRequest(HINTERNET hConn, const UrlParts& u,
                             const std::wstring& extraHeaders, std::wstring& err) {
    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", u.path.c_str(), nullptr,
                                        WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES,
                                        u.secure ? WINHTTP_FLAG_SECURE : 0);
    if (!hReq) {
        err = L"创建请求失败";
        return nullptr;
    }

    // WinHTTP 默认不跟随 302（镜像站常用重定向到 CDN），这里显式开启
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));

    if (!WinHttpSendRequest(hReq, extraHeaders.c_str(), (DWORD)-1L,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(hReq, nullptr)) {
        DWORD code = GetLastError();
        err = WinHttpErrText(code);
        WinHttpCloseHandle(hReq);
        return nullptr;
    }
    DWORD status = 0;
    DWORD len = sizeof(status);
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &len,
                        WINHTTP_NO_HEADER_INDEX);
    if (status != 200 && status != 206) {
        wchar_t buf[256];
        swprintf_s(buf, L"服务器返回 HTTP %lu", status);
        err = buf;
        WinHttpCloseHandle(hReq);
        return nullptr;
    }
    return hReq;
}

static bool HttpGetCore(const std::wstring& url, std::string& body, std::wstring& err,
                        bool useProxy, const HttpBudget& bud = HttpBudget()) {
    body.clear();
    err.clear();

    UrlParts u;
    if (!CrackUrl(url, u, err)) return false;

    HINTERNET session = OpenSession(useProxy, bud);
    if (!session) { err = L"初始化 WinHTTP 失败"; return false; }

    HINTERNET conn = WinHttpConnect(session, u.host.c_str(), u.port, 0);
    if (!conn) {
        err = L"连接服务器失败：" + u.host;
        WinHttpCloseHandle(session);
        return false;
    }
    HINTERNET req = SendRequest(conn, u, L"", err);
    if (!req) {
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return false;
    }

    std::string buf;
    bool ok = true;
    while (true) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) { err = L"读取数据失败"; ok = false; break; }
        if (avail == 0) break;

        std::vector<char> chunk(avail);
        DWORD read = 0;
        if (!WinHttpReadData(req, chunk.data(), avail, &read)) { err = L"读取数据失败"; ok = false; break; }
        if (read == 0) break;
        buf.append(chunk.data(), read);
        if (buf.size() > (size_t)128 * 1024 * 1024) { err = L"响应内容过大"; ok = false; break; }
    }
    body = buf;

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return ok && err.empty() && !body.empty();
}

// 先按系统代理试一次；若配置了代理却连不通（Clash 关了、端口变了），直连再试一次。
// 这样既跟随系统代理，又不会因为一个失效的代理把功能整体卡死。
bool HttpGet(const std::wstring& url, std::string& body, std::wstring& err) {
    if (HttpGetCore(url, body, err, true)) return true;
    if (!ProxyOnce().valid) return false;

    std::string direct;
    std::wstring directErr;
    if (HttpGetCore(url, direct, directErr, false)) {
        body = direct;
        err.clear();
        return true;
    }
    err += L"\n（已尝试直连，仍然失败）";
    return false;
}

// 单次短预算尝试（给"多源择优"用）：某个源卡住时 10-15 秒就放弃换下一个，
// 不让一个坏域名把整次拉取拖到一分钟以上。
bool HttpGetQuick(const std::wstring& url, std::string& body, std::wstring& err, DWORD* elapsedMs) {
    HttpBudget bud;
    bud.resolveMs = 5000;
    bud.connectMs = 6000;
    bud.sendMs    = 10000;
    bud.receiveMs = 12000;

    DWORD t0 = GetTickCount();
    bool ok = HttpGetCore(url, body, err, true, bud);
    if (!ok && ProxyOnce().valid) {
        std::string direct;
        std::wstring directErr;
        if (HttpGetCore(url, direct, directErr, false, bud)) {
            body.swap(direct);
            err.clear();
            ok = true;
        } else {
            err = directErr;
        }
    }
    if (elapsedMs) *elapsedMs = GetTickCount() - t0;
    return ok;
}

bool HttpDownload(const std::wstring& url, const std::wstring& dest,
                  const ProgressFn& progress, std::wstring& err) {
    err.clear();

    UrlParts u;
    if (!CrackUrl(url, u, err)) return false;
    {
        size_t s = dest.find_last_of(L"\\/");
        if (s != std::wstring::npos && !EnsureDir(dest.substr(0, s))) {
            err = L"无法创建下载目录";
            return false;
        }
    }

    std::wstring part = dest + L".part";
    DWORD64 haveSize = 0;
    {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(part.c_str(), GetFileExInfoStandard, &fad)) {
            LARGE_INTEGER li{};
            li.LowPart = fad.nFileSizeLow;
            li.HighPart = (LONG)fad.nFileSizeHigh;
            haveSize = (DWORD64)li.QuadPart;
        }
    }

    HINTERNET session = OpenSession();
    if (!session) { err = L"初始化 WinHTTP 失败"; return false; }
    HINTERNET conn = WinHttpConnect(session, u.host.c_str(), u.port, 0);
    if (!conn) {
        err = L"连接服务器失败：" + u.host;
        WinHttpCloseHandle(session);
        return false;
    }

    std::wstring headers;
    if (haveSize > 0) {
        wchar_t b[128];
        swprintf_s(b, L"Range: bytes=%llu-\r\n", (unsigned long long)haveSize);
        headers = b;
    }
    HINTERNET req = SendRequest(conn, u, headers, err);
    if (!req) {
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return false;
    }

    // 服务器是否支持续传（206 = 部分内容）
    DWORD status = 0;
    DWORD slen = sizeof(status);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &slen, WINHTTP_NO_HEADER_INDEX);
    if (status != 206) haveSize = 0;  // 不支持续传就从头下载

    DWORD64 total = 0;
    {
        DWORD64 cl = 0;
        DWORD clen = sizeof(cl);
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER64,
                                WINHTTP_HEADER_NAME_BY_INDEX, &cl, &clen, WINHTTP_NO_HEADER_INDEX)) {
            total = cl + haveSize;
        }
    }

    HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE,
                           FILE_SHARE_READ, nullptr,
                           haveSize > 0 ? OPEN_ALWAYS : CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        err = L"无法写入文件：" + part;
        WinHttpCloseHandle(req);
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return false;
    }
    if (haveSize > 0) {
        LARGE_INTEGER li{};
        li.QuadPart = (LONGLONG)haveSize;
        SetFilePointerEx(f, li, nullptr, FILE_BEGIN);
    }

    DWORD64 got = haveSize;
    DWORD64 lastReport = 0;
    if (progress) progress(total ? (int)(got * 100 / total) : 0, L"正在连接…");

    while (true) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) { err = L"读取数据失败"; break; }
        if (avail == 0) break;

        std::vector<char> chunk(avail);
        DWORD read = 0;
        if (!WinHttpReadData(req, chunk.data(), avail, &read)) { err = L"读取数据失败"; break; }
        if (read == 0) break;

        DWORD written = 0;
        if (!WriteFile(f, chunk.data(), read, &written, nullptr)) { err = L"写入文件失败"; break; }
        got += read;

        if (progress && (got - lastReport > 256 * 1024 || got == total)) {
            lastReport = got;
            wchar_t note[128];
            if (total > 0)
                swprintf_s(note, L"下载中 %.1f / %.1f MB", got / 1048576.0, total / 1048576.0);
            else
                swprintf_s(note, L"已下载 %.1f MB", got / 1048576.0);
            progress(total ? (int)(got * 100 / total) : 0, std::wstring(note));
        }
    }

    CloseHandle(f);
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);

    if (!err.empty()) {
        // 保留 .part 以便下次续传
        return false;
    }
    if (total > 0 && got != total) {
        err = L"下载不完整（可能是网络中断），已保留临时文件，下次会续传";
        return false;
    }
    if (!MoveFileExW(part.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        err = L"重命名下载文件失败：" + dest;
        return false;
    }
    if (progress) progress(100, L"下载完成");
    return true;
}

// ============================================================
// 版本清单解析（容错，不引入 JSON 库）
// ============================================================
static size_t FindKey(const std::string& s, const char* key, size_t start) {
    std::string pat = std::string("\"") + key + "\"";
    size_t p = start;
    while ((p = s.find(pat, p)) != std::string::npos) {
        size_t q = p + pat.size();
        while (q < s.size() && isspace((unsigned char)s[q])) ++q;
        if (q < s.size() && s[q] == ':') return p;
        p += pat.size();
    }
    return std::string::npos;
}

static bool ReadStringValue(const std::string& s, size_t keyPos, size_t& valueEnd,
                            std::string& out) {
    size_t q = s.find(':', keyPos);
    if (q == std::string::npos) return false;
    ++q;
    while (q < s.size() && isspace((unsigned char)s[q])) ++q;
    if (q >= s.size() || s[q] != '"') return false;

    size_t start = q + 1;
    size_t end = start;
    // 处理转义，但版本号/URL 里基本不会出现
    while (end < s.size()) {
        if (s[end] == '\\') { end += 2; continue; }
        if (s[end] == '"') break;
        ++end;
    }
    if (end >= s.size()) return false;
    out = s.substr(start, end - start);
    valueEnd = end + 1;
    return true;
}

bool ParseVersionManifest(const std::string& json, std::vector<VersionEntry>& out) {
    out.clear();
    size_t versionsPos = FindKey(json, "versions", 0);
    if (versionsPos == std::string::npos) return false;

    size_t cursor = versionsPos;
    while (true) {
        size_t idPos = FindKey(json, "id", cursor);
        if (idPos == std::string::npos) break;

        VersionEntry e;
        size_t next = 0;
        std::string v;
        if (!ReadStringValue(json, idPos, next, v)) break;
        e.id = Utf8ToWide(v);

        // type 紧跟在 id 后面
        size_t typePos = FindKey(json, "type", next);
        if (typePos != std::string::npos && typePos - next < 512) {
            std::string t;
            size_t tEnd = 0;
            if (ReadStringValue(json, typePos, tEnd, t))
                e.type = Utf8ToWide(t);
        }

        // url 用于「官方源」直接下载 version.json
        size_t urlPos = FindKey(json, "url", next);
        size_t scanEnd = next + 2048;
        if (urlPos != std::string::npos && urlPos < scanEnd) {
            std::string ustr;
            size_t uEnd = 0;
            if (ReadStringValue(json, urlPos, uEnd, ustr)) {
                e.url = Utf8ToWide(ustr);
                cursor = uEnd;
            } else {
                cursor = next;
            }
        } else {
            cursor = next;
        }

        if (!e.id.empty()) out.push_back(e);
        if (out.size() > 20000) break;
    }
    return !out.empty();
}

// ============================================================
// 通用请求（POST / GET，带请求体，保留状态码与错误响应体）
// 账号模块要用它读 403 响应里的 error / errorMessage
// ============================================================
static std::wstring WinHttpErrText(DWORD code) {
    switch (code) {
    case ERROR_WINHTTP_NAME_NOT_RESOLVED:      // 12007
        return L"域名解析失败：请检查网络连接，或系统代理是否可用";
    case ERROR_WINHTTP_CANNOT_CONNECT:        // 12029
        return L"无法连接到服务器：可能被网络/防火墙拦截";
    case ERROR_WINHTTP_TIMEOUT:               // 12002
        return L"请求超时：网络较慢，或被代理拖慢";
    case ERROR_WINHTTP_SECURE_FAILURE:        // 12175
        return L"HTTPS 证书校验失败：系统时间不对或证书链异常";
    case ERROR_WINHTTP_CONNECTION_ERROR:      // 12030
        return L"连接被中断：请重试";
    default: {
        wchar_t b[160];
        swprintf_s(b, L"网络请求失败（WinHTTP 错误码 %lu）", code);
        return b;
    }
    }
}

bool HttpRequestHeaders(const std::wstring& method, const std::wstring& url,
                        const std::string& body, const std::wstring& contentType,
                        const std::wstring& extraHeaders,
                        std::string& respBody, int& status, std::wstring& err) {
    respBody.clear();
    status = 0;
    err.clear();

    UrlParts u;
    if (!CrackUrl(url, u, err)) return false;

    HINTERNET session = OpenSession();
    if (!session) { err = L"初始化 WinHTTP 失败"; return false; }
    // 账号接口响应慢的时候别卡死
    WinHttpSetTimeouts(session, 10000, 10000, 20000, 20000);

    HINTERNET conn = WinHttpConnect(session, u.host.c_str(), u.port, 0);
    if (!conn) {
        err = L"连接服务器失败：" + u.host;
        WinHttpCloseHandle(session);
        return false;
    }

    bool isPost = (method.size() && (method[0] == L'P' || method[0] == L'p'));
    HINTERNET req = WinHttpOpenRequest(conn, isPost ? L"POST" : L"GET", u.path.c_str(),
                                       nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES,
                                       u.secure ? WINHTTP_FLAG_SECURE : 0);
    if (!req) {
        err = L"创建请求失败";
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return false;
    }

    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));

    std::wstring headers = L"Accept: application/json\r\n";
    if (!contentType.empty()) headers += L"Content-Type: " + contentType + L"\r\n";
    if (!extraHeaders.empty()) headers += extraHeaders;

    LPVOID bodyPtr = nullptr;
    DWORD bodyLen = 0;
    if (isPost && !body.empty()) {
        bodyPtr = (LPVOID)body.data();
        bodyLen = (DWORD)body.size();
    }

    if (!WinHttpSendRequest(req, headers.c_str(), (DWORD)-1L,
                            bodyPtr, bodyLen, bodyLen, 0) ||
        !WinHttpReceiveResponse(req, nullptr)) {
        err = WinHttpErrText(GetLastError());
        WinHttpCloseHandle(req);
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return false;
    }

    DWORD code = 0;
    DWORD len = sizeof(code);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX);
    status = (int)code;

    std::string buf;
    while (true) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) { err = L"读取响应失败"; break; }
        if (avail == 0) break;
        std::vector<char> chunk(avail);
        DWORD readBytes = 0;
        if (!WinHttpReadData(req, chunk.data(), avail, &readBytes)) { err = L"读取响应失败"; break; }
        if (readBytes == 0) break;
        buf.append(chunk.data(), readBytes);
        if (buf.size() > (size_t)16 * 1024 * 1024) { err = L"响应内容过大"; break; }
    }
    respBody = buf;

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return !err.empty() ? false : true;
}

bool HttpRequest(const std::wstring& method, const std::wstring& url,
                 const std::string& body, const std::wstring& contentType,
                 std::string& respBody, int& status, std::wstring& err) {
    return HttpRequestHeaders(method, url, body, contentType, L"",
                              respBody, status, err);
}

} // namespace rb
#endif
