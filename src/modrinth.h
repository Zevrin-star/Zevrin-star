// RockBox Launcher｜岩匣启动器 —— 模组 / 整合包（Modrinth 开放 API）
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

namespace rb {

// 搜索结果里一条项目
struct ModHit {
    std::wstring id;            // project_id，下载版本时用
    std::wstring slug;
    std::wstring title;
    std::wstring description;
    std::wstring projectType;   // mod / modpack
    long long downloads = 0;
    std::wstring versionsText;  // "1.21.4 · Fabric" 之类，仅供参考
};

// 一个可下载的版本文件
struct ModFile {
    std::wstring url;
    std::wstring filename;
    std::wstring sha1;
    long long size = 0;
    std::wstring versionName;
    std::wstring gameVersions;  // 逗号拼接，仅展示
    std::wstring loaders;       // 逗号拼接
};

// API 基址：国内镜像优先，失败回落官方
std::wstring ModApiBase();

// 搜索项目。projectType: L"mod" / L"modpack"；gameVersion/loader 可留空表示不限
bool SearchProjects(const std::wstring& query, const std::wstring& projectType,
                    const std::wstring& gameVersion, const std::wstring& loader,
                    int limit, std::vector<ModHit>& out, std::wstring& err);

// 在项目里挑一个适配版本的文件（按发布时间倒序，取最新那个匹配的）
bool PickProjectFile(const std::wstring& projectId, const std::wstring& gameVersion,
                     const std::wstring& loader, bool preferMrpack,
                     ModFile& out, std::wstring& err);

// 把单个模组装进实例的 mods/ 目录（sha1 校验，已存在且正确就跳过）
bool InstallModToInstance(const std::wstring& instName, const ModFile& f,
                          std::wstring& err);

// 把单个文件装进实例的任意子目录（mods / resourcepacks / shaderpacks）
bool InstallFileToInstance(const std::wstring& instName, const ModFile& f,
                           const std::wstring& subDir, std::wstring& err);

// 安装整合包（.mrpack）：新建实例 + 下载全部文件 + 解开 overrides
bool InstallModpack(const std::wstring& instName, const ModFile& mrpack,
                    const ProgressFn& progress, std::wstring& outVersion,
                    std::wstring& outLoader, std::wstring& err);

} // namespace rb
