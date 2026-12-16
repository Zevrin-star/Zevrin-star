// RockBox Launcher｜岩匣启动器 —— 版本安装（client.jar / libraries / assets + SHA1）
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
#include <string>
#include <vector>
#include "net.h"
#include "jsonmini.h"

namespace rb {

// 一条 libraries 记录里我们关心的字段
struct LibraryFile {
    std::wstring name;        // group:artifact:version[:classifier]
    std::wstring path;        // 相对 libraries/ 的路径（已是 .jar）
    std::wstring url;
    std::wstring sha1;
    unsigned long long size = 0;

    bool native = false;      // 是否是 natives（需要解压 dll）
    std::vector<std::wstring> excludes;  // 解压时排除的前缀
};

struct VersionMeta {
    std::wstring id;
    std::wstring type;          // release / snapshot
    std::wstring mainClass;
    std::wstring inheritsFrom;  // Fabric 等加载器版本指向父版本

    std::wstring assetIndex;    // 资源索引 id，如 "17"
    std::wstring assetIndexUrl;
    std::wstring assetsLegacy;  // 老版本的 assets 字段（"legacy" / "pre-1.6"）

    std::wstring clientUrl;
    // 客户端 jar 实际住在哪个版本目录（Fabric 这类 inheritsFrom 版本自己没有 jar，
    // 用的是父版本的 jar）——空表示就是自己
    std::wstring jarVersion;
    std::wstring clientSha1;
    unsigned long long clientSize = 0;

    int javaMajor = 8;          // javaVersion.majorVersion，没有就是 8

    std::wstring loggingFileId;     // logging.client.file.id
    std::wstring loggingFileUrl;
    std::wstring loggingFileSha1;
    std::wstring loggingArgument;   // 含 ${path}

    std::vector<LibraryFile> libs;     // 已按 rules 过滤，含 native
    std::vector<json::Value> argRoots; // 启动参数来源：本版本在前，父版本在后
};

// 读 rb-data/versions/<id>/<id>.json 并解析；加载器版本会自动合并父版本
bool LoadVersionMeta(const std::wstring& versionId, VersionMeta& out, std::wstring& err);

// 确保某版本的 json 存在（没有就从镜像/官方拉一份）
bool EnsureVersionJson(const std::wstring& versionId, bool useMirror, std::wstring& err);

struct InstallOptions {
    bool useMirror = true;    // 优先走 BMCLAPI
    bool verifyHash = true;   // 校验 jar 的 sha1
    bool skipAssets = false;  // 只装能启动的最小集合（调试用）
};

struct InstallReport {
    int downloaded = 0;
    int skipped = 0;
    int failed = 0;
    unsigned long long bytes = 0;
};

// 下载 client.jar / libraries / natives / assets，全部落到 rb-data 下
bool InstallVersion(const std::wstring& versionId, const InstallOptions& opt,
                    const ProgressFn& progress, InstallReport& report, std::wstring& err);

// 判断某个版本是否已经装好（client.jar + 关键文件在 + 有 .installed 标记）
bool IsVersionInstalled(const std::wstring& versionId);

std::wstring VersionDirPath(const std::wstring& versionId);
std::wstring LibrariesDir();
std::wstring AssetsDir();
std::wstring NativesDir(const std::wstring& versionId);

// maven 坐标 → 相对路径（group:artifact:version[:classifier] → group/artifact/version/artifact-version[-classifier].jar）
std::wstring MavenPath(const std::wstring& mavenName);

// 工具：sha1 / 解压 / 路径处理
bool Sha1FileHex(const std::wstring& path, std::string& hex);
bool ExtractZip(const std::wstring& zip, const std::wstring& destDir,
                const std::vector<std::wstring>& excludes, std::wstring& err);

// 镜像地址改写（把 mojang 域名换成 BMCLAPI）
// 当前生效的资源改写基址（例如 https://bmclapi.bangbang93.com）。
// 空串 = 不改写，直接用官方地址（Mojang 源 / 择优选中官方源时）。
void SetMirrorBase(const std::wstring& base);
std::wstring GetMirrorBase();

std::wstring MirrorUrl(const std::wstring& url);

// 当前平台在 Mojang 版本清单里的名字（windows / linux / osx）与架构名（x86_64 / aarch64 ...）
const std::wstring& CurrentOs();
const std::wstring& CurrentArch();

// 版本清单 rules 里的 arch 是否匹配本机（amd64 与 x86_64 等价，arm64 与 aarch64 等价）
bool ArchMatch(const std::wstring& ruleArch);

} // namespace rb
