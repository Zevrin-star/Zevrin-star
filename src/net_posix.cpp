// RockBox Launcher｜岩匣启动器 —— 网络模块（POSIX / libcurl 实现）
#if !defined(_WIN32)

#include "net.h"
#include "core.h"
#include "pal.h"

#include <curl/curl.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <chrono>

namespace rb {
namespace fs = std::filesystem;

static const char* kAgent = "RockBoxLauncher/0.1 (portable; libcurl)";

// ---------------- 代理（仅读环境变量） ----------------
static std::string DetectProxy() {
    const char* keys[] = {"HTTPS_PROXY", "https_proxy", "HTTP_PROXY",
                          "http_proxy", "ALL_PROXY", "all_proxy"};
    for (const char* k : keys) {
        const char* v = std::getenv(k);
        if (v && *v) return std::string(v);
    }
    return "";
}

// ---------------- 写回调 ----------------
struct MemCtx { std::string* body; };
static size_t OnMem(void* ptr, size_t size, size_t nmemb, void* ud) {
    size_t n = size * nmemb;
    auto* ctx = (MemCtx*)ud;
    if (ctx->body->size() > 128 * 1024 * 1024) return 0;
    ctx->body->append((const char*)ptr, n);
    return n;
}

struct FileCtx { FILE* f; };
static size_t OnFile(void* ptr, size_t size, size_t nmemb, void* ud) {
    return fwrite(ptr, size, nmemb, ((FileCtx*)ud)->f);
}

// ---------------- 错误文案 ----------------
static std::wstring CurlErrText(CURLcode c) {
    switch (c) {
    case CURLE_COULDNT_RESOLVE_HOST:
        return L"域名解析失败：请检查网络连接，或系统代理是否可用";
    case CURLE_COULDNT_CONNECT:
        return L"无法连接到服务器：可能被网络/防火墙拦截";
    case CURLE_OPERATION_TIMEDOUT:
        return L"请求超时：网络较慢，或被代理拖慢";
    case CURLE_SSL_CACERT:
    case CURLE_SSL_CONNECT_ERROR:
        return L"HTTPS 证书校验失败：系统时间不对或证书链异常";
    case CURLE_RECV_ERROR:
    case CURLE_SEND_ERROR:
        return L"连接被中断：请重试";
    default: {
        wchar_t b[160];
        swprintf(b, 160, L"网络请求失败（curl 错误码 %d）", (int)c);
        return b;
    }
    }
}

static CURL* MakeHandle(const std::wstring& url, const std::string& proxy,
                        long connectMs, long totalMs) {
    CURL* h = curl_easy_init();
    if (!h) return nullptr;
    std::string u = WideToUtf8(url);
    curl_easy_setopt(h, CURLOPT_URL, u.c_str());
    curl_easy_setopt(h, CURLOPT_USERAGENT, kAgent);
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT_MS, connectMs);
    curl_easy_setopt(h, CURLOPT_TIMEOUT_MS, totalMs);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    if (!proxy.empty()) curl_easy_setopt(h, CURLOPT_PROXY, proxy.c_str());
    return h;
}

// ---------------- 内存 GET 核心 ----------------
static bool HttpGetCore(const std::wstring& url, std::string& body, std::wstring& err,
                        bool useProxy, long connectMs, long totalMs) {
    body.clear();
    err.clear();
    std::string proxy = DetectProxy();
    if (!useProxy) proxy.clear();

    CURL* h = MakeHandle(url, proxy, connectMs, totalMs);
    if (!h) { err = L"初始化 HTTP 失败"; return false; }

    MemCtx ctx{&body};
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, OnMem);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &ctx);

    CURLcode rc = curl_easy_perform(h);
    long status = 0;
    curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);

    bool ok = false;
    if (rc != CURLE_OK) {
        err = CurlErrText(rc);
    } else if (status != 200 && status != 206) {
        wchar_t b[256];
        swprintf(b, 256, L"服务器返回 HTTP %ld", status);
        err = b;
    } else {
        ok = !body.empty();
    }
    curl_easy_cleanup(h);
    return ok;
}

bool HttpGet(const std::wstring& url, std::string& body, std::wstring& err) {
    if (HttpGetCore(url, body, err, true, 8000, 45000)) return true;
    if (DetectProxy().empty()) return false;

    std::string direct;
    std::wstring directErr;
    if (HttpGetCore(url, direct, directErr, false, 8000, 45000)) {
        body = direct;
        err.clear();
        return true;
    }
    err += L"\n（已尝试直连，仍然失败）";
    return false;
}

bool HttpGetQuick(const std::wstring& url, std::string& body, std::wstring& err,
                  unsigned long* elapsedMs) {
    auto t0 = std::chrono::steady_clock::now();
    bool ok = HttpGetCore(url, body, err, true, 6000, 12000);
    if (!ok && !DetectProxy().empty()) {
        std::string direct;
        std::wstring directErr;
        if (HttpGetCore(url, direct, directErr, false, 6000, 12000)) {
            body.swap(direct);
            err.clear();
            ok = true;
        } else {
            err = directErr;
        }
    }
    auto t1 = std::chrono::steady_clock::now();
    if (elapsedMs)
        *elapsedMs = (unsigned long)std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    return ok;
}

// ---------------- 下载（断点续传 .part） ----------------
struct DlCtx {
    ProgressFn progress;
    uint64_t total = 0;
};

static int XferCb(void* ud, curl_off_t dltotal, curl_off_t dlnow,
                   curl_off_t /*ultotal*/, curl_off_t /*ulnow*/) {
    auto* c = (DlCtx*)ud;
    if (c->progress) {
        uint64_t total = dltotal > 0 ? (uint64_t)dltotal : c->total;
        int pct = total > 0 ? (int)(dlnow * 100 / (curl_off_t)total) : 0;
        wchar_t note[128];
        if (total > 0)
            swprintf(note, 128, L"下载中 %.1f / %.1f MB",
                     (double)dlnow / 1048576.0, (double)total / 1048576.0);
        else
            swprintf(note, 128, L"已下载 %.1f MB", (double)dlnow / 1048576.0);
        c->progress(pct, note);
    }
    return 0;
}

static uint64_t FileSize(const std::wstring& path) {
    std::ifstream f(WideToUtf8(path), std::ios::binary | std::ios::ate);
    if (!f) return 0;
    return (uint64_t)f.tellg();
}

bool HttpDownload(const std::wstring& url, const std::wstring& dest,
                  const ProgressFn& progress, std::wstring& err) {
    err.clear();

    size_t s = dest.find_last_of(L"\\/");
    if (s != std::wstring::npos && !EnsureDir(dest.substr(0, s))) {
        err = L"无法创建下载目录";
        return false;
    }

    std::wstring part = dest + L".part";
    uint64_t haveSize = FileSize(part);

    std::string proxy = DetectProxy();
    CURL* h = MakeHandle(url, proxy, 8000, 45000);
    if (!h) { err = L"初始化 HTTP 失败"; return false; }

    struct curl_slist* headers = nullptr;
    if (haveSize > 0) {
        char r[128];
        snprintf(r, sizeof(r), "Range: bytes=%llu-", (unsigned long long)haveSize);
        headers = curl_slist_append(headers, r);
    }
    if (headers) curl_easy_setopt(h, CURLOPT_HTTPHEADER, headers);

    FILE* f = fopen(WideToUtf8(part).c_str(), haveSize > 0 ? "ab" : "wb");
    if (!f) {
        err = L"无法写入文件：" + part;
        curl_slist_free_all(headers);
        curl_easy_cleanup(h);
        return false;
    }
    FileCtx fc{f};
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, OnFile);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &fc);

    DlCtx dlCtx;
    dlCtx.progress = progress;
    curl_easy_setopt(h, CURLOPT_XFERINFODATA, &dlCtx);
    curl_easy_setopt(h, CURLOPT_XFERINFOFUNCTION, XferCb);
    curl_easy_setopt(h, CURLOPT_NOPROGRESS, 0L);

    CURLcode rc = curl_easy_perform(h);
    long status = 0;
    curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);
    double cl = 0;
    curl_easy_getinfo(h, CURLINFO_CONTENT_LENGTH_DOWNLOAD, &cl);
    fclose(f);

    if (rc != CURLE_OK) {
        err = CurlErrText(rc);
        curl_slist_free_all(headers);
        curl_easy_cleanup(h);
        return false;
    }
    // 状态码必须是 200 / 206；404/403/500 等错误页不能落盘成文件
    if (status != 200 && status != 206) {
        std::error_code ec;
        fs::remove(WideToUtf8(part), ec);
        err = L"HTTP " + std::to_wstring(status) + L" 下载失败";
        curl_slist_free_all(headers);
        curl_easy_cleanup(h);
        return false;
    }
    if (status != 206) haveSize = 0;  // 不支持续传就从头下载
    uint64_t total = (cl > 0) ? (uint64_t)cl + haveSize : 0;
    dlCtx.total = total;
    uint64_t got = FileSize(part);

    curl_slist_free_all(headers);
    curl_easy_cleanup(h);

    if (total > 0 && got != total) {
        err = L"下载不完整（可能是网络中断），已保留临时文件，下次会续传";
        return false;
    }

    std::error_code ec;
    fs::rename(WideToUtf8(part), WideToUtf8(dest), ec);
    if (ec) { err = L"重命名下载文件失败：" + dest; return false; }

    if (progress) progress(100, L"下载完成");
    return true;
}

// ---------------- 通用请求 ----------------
static std::vector<std::string> SplitHeaderLines(const std::string& text) {
    std::vector<std::string> out;
    size_t p = 0;
    while (p < text.size()) {
        size_t nl = text.find('\n', p);
        std::string line = text.substr(p, nl == std::string::npos ? std::string::npos : nl - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) out.push_back(line);
        p = nl == std::string::npos ? text.size() : nl + 1;
    }
    return out;
}

bool HttpRequestHeaders(const std::wstring& method, const std::wstring& url,
                        const std::string& body, const std::wstring& contentType,
                        const std::wstring& extraHeaders,
                        std::string& respBody, int& status, std::wstring& err) {
    respBody.clear();
    status = 0;
    err.clear();

    std::string proxy = DetectProxy();
    CURL* h = MakeHandle(url, proxy, 10000, 20000);
    if (!h) { err = L"初始化 HTTP 失败"; return false; }

    bool isPost = !method.empty() && (method[0] == L'P' || method[0] == L'p');
    curl_easy_setopt(h, CURLOPT_CUSTOMREQUEST, WideToUtf8(method).c_str());

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Accept: application/json");
    if (!contentType.empty()) {
        std::string ct = "Content-Type: " + WideToUtf8(contentType);
        headers = curl_slist_append(headers, ct.c_str());
    }
    for (const std::string& line : SplitHeaderLines(WideToUtf8(extraHeaders)))
        headers = curl_slist_append(headers, line.c_str());
    if (headers) curl_easy_setopt(h, CURLOPT_HTTPHEADER, headers);

    if (isPost && !body.empty()) {
        curl_easy_setopt(h, CURLOPT_POSTFIELDS, body.data());
        curl_easy_setopt(h, CURLOPT_POSTFIELDSIZE, (long)body.size());
    }

    MemCtx ctx{&respBody};
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, OnMem);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &ctx);

    CURLcode rc = curl_easy_perform(h);
    long st = 0;
    curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &st);
    status = (int)st;

    if (rc != CURLE_OK) err = CurlErrText(rc);

    curl_slist_free_all(headers);
    curl_easy_cleanup(h);
    return err.empty();
}

bool HttpRequest(const std::wstring& method, const std::wstring& url,
                 const std::string& body, const std::wstring& contentType,
                 std::string& respBody, int& status, std::wstring& err) {
    return HttpRequestHeaders(method, url, body, contentType, L"",
                              respBody, status, err);
}

} // namespace rb

#endif // !_WIN32
