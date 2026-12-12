// RockBox Launcher｜岩匣启动器 —— 网络模块（断点续传 + 进度回调）
#pragma once
#ifdef _WIN32
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <functional>
#include <string>
#include <vector>

namespace rb {

using ProgressFn = std::function<void(int percent, const std::wstring& note)>;

// 简单 GET，内容读进内存（用于版本清单等小文件）
bool HttpGet(const std::wstring& url, std::string& body, std::wstring& err);

// 短预算 GET（单次尝试约 10~15 秒就放弃），给"多来源择优"探测用
bool HttpGetQuick(const std::wstring& url, std::string& body, std::wstring& err,
                  unsigned long* elapsedMs = nullptr);

// 下载到文件：支持断点续传（.part 临时文件 + Range 请求），完成后改名
bool HttpDownload(const std::wstring& url, const std::wstring& dest,
                  const ProgressFn& progress, std::wstring& err);

// 通用请求（主要给账号模块的 Yggdrasil API 用）
//   method      L"GET" / L"POST"
//   body        UTF-8 请求体，GET 时传空串
//   contentType 例如 L"application/json"
// 返回 true 表示"传输层成功"（服务器返回 4xx/5xx 也算成功，状态码在 status 里）
// 返回 false 才是网络/协议错误，错误说明在 err
bool HttpRequest(const std::wstring& method, const std::wstring& url,
                 const std::string& body, const std::wstring& contentType,
                 std::string& respBody, int& status, std::wstring& err);

// 同上，但允许额外请求头（微软登录要 Authorization: Bearer ...）
//   extraHeaders 形如 L"Authorization: Bearer xxx\r\n"
bool HttpRequestHeaders(const std::wstring& method, const std::wstring& url,
                        const std::string& body, const std::wstring& contentType,
                        const std::wstring& extraHeaders,
                        std::string& respBody, int& status, std::wstring& err);

// ---------------- 版本清单 ----------------
struct VersionEntry {
    std::wstring id;    // 版本号，例如 1.21.4 / 26.3
    std::wstring type;  // release / snapshot / old_beta ...
    std::wstring url;   // 官方清单里的 version.json 地址
};

// 容错解析 version_manifest_v2.json（不需要完整的 JSON 库）
bool ParseVersionManifest(const std::string& json, std::vector<VersionEntry>& out);

} // namespace rb
