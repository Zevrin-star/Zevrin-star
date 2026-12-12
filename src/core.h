// RockBox Launcher｜岩匣启动器 —— 核心模块（文件系统 / 配置 / 实例管理）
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

namespace rb {

// ---------------- 路径工具 ----------------
std::wstring ExeDir();        // exe 所在目录（便携模式根目录）
std::wstring DataDir();       // <exe>/rb-data
std::wstring InstancesDir();  // <exe>/rb-data/instances
std::wstring VersionsDir();   // <exe>/rb-data/versions
std::wstring CacheDir();      // <exe>/rb-data/cache

bool EnsureDir(const std::wstring& dir);
bool DirExists(const std::wstring& path);
bool FileExists(const std::wstring& path);
std::wstring Join(const std::wstring& a, const std::wstring& b);
std::wstring FileNameOf(const std::wstring& path);

std::wstring Utf8ToWide(const std::string& s);
std::string WideToUtf8(const std::wstring& s);

bool ReadFileUtf8(const std::wstring& path, std::string& out);
bool WriteFileUtf8(const std::wstring& path, const std::string& text);

// ---------------- 极简 ini（key=value，UTF-8） ----------------
std::wstring IniGet(const std::wstring& path, const std::wstring& key,
                    const std::wstring& def = L"");
bool IniSet(const std::wstring& path, const std::wstring& key, const std::wstring& value);

// ---------------- 全局配置 ----------------
struct Config {
    std::wstring mirrorId = L"auto";
    std::wstring sourceBase;   // 上次实测可用的资源基址（空 = 官方源）
    std::wstring jvmArgs  = L"-Xmx2G -Xms1G -XX:+UseG1GC";
    std::wstring javaPath;
    std::wstring lastInstance;
    std::wstring msClientId;   // 微软登录用的 Azure 应用 client ID（用户自己填）
    std::wstring theme = L"light";   // light / dark
    std::wstring noticeOpen = L"0"; // 首页放行提示卡是否展开：1 展开 / 0 折叠
    std::wstring lang = L"zh";       // 界面语言：zh 简体中文 / en English

    void Load();
    void Save() const;
};

// ---------------- 镜像源 ----------------
struct Mirror {
    const wchar_t* id;           // 内部标识
    const wchar_t* name;         // 显示名
    const char*    manifestUrl;  // 版本清单地址，nullptr 表示运行时择优
    const char*    base;         // 资源改写基址，nullptr 表示按清单原地址下（官方源）
};

const std::vector<Mirror>& Mirrors();
const Mirror& MirrorById(const std::wstring& id);

// ---------------- 实例 ----------------
struct Instance {
    std::wstring name;     // 实例名（= 目录名）
    std::wstring version;  // 记录的游戏版本，例如 1.21.4 / 26.3
    std::wstring loader;   // Vanilla / Fabric / Forge / Quilt
    std::wstring launch;   // 自定义启动命令行（可选）
};

std::wstring InstanceDir(const std::wstring& name);
std::wstring InstanceIni(const std::wstring& name);

std::vector<Instance> ListInstances();
bool ReadInstance(const std::wstring& name, Instance& out);
bool WriteInstance(const Instance& inst);

bool CreateInstance(const std::wstring& name, const std::wstring& version,
                    const std::wstring& loader, std::wstring& err);
bool CloneInstance(const std::wstring& src, const std::wstring& dst, std::wstring& err);
bool DeleteInstance(const std::wstring& name, std::wstring& err);

// 校验并规范化实例名；不合法时通过 err 返回原因
bool SanitizeName(const std::wstring& raw, std::wstring& out, std::wstring& err);

} // namespace rb
