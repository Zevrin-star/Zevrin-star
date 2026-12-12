// RockBox Launcher｜岩匣启动器 —— 加载器安装（Fabric / Forge）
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

// Fabric：拉官方 meta 的 profile json，落到 rb-data/versions/<合成 id>/
//   loaderVersion 留空则自动选最新稳定版
//   返回写好的版本 id（形如 fabric-loader-0.16.9-1.21.4），launch 时当成普通版本用
bool InstallFabric(const std::wstring& mcVersion, const std::wstring& loaderVersion,
                   const ProgressFn& progress, std::wstring& outVersionId, std::wstring& err);

// Forge：下载官方 installer，用 java 无界面安装到 rb-data 目录（它本身就是 .minecraft 的结构）
//   javaExe 为空则自动找
bool InstallForge(const std::wstring& mcVersion, const std::wstring& forgeVersion,
                  const std::wstring& javaExe, const ProgressFn& progress,
                  std::wstring& outVersionId, std::wstring& err);

// Quilt：下载 quilt-installer，用 java 装进 rb-data（同 Forge 那样跑安装器）
bool InstallQuilt(const std::wstring& mcVersion, const std::wstring& loaderVersion,
                  const std::wstring& javaExe, const ProgressFn& progress,
                  std::wstring& outVersionId, std::wstring& err);

// NeoForge：从 maven.neoforged.net 取适配版本，下载 installer 后 --installClient
bool InstallNeoForge(const std::wstring& mcVersion, const std::wstring& neoforgeVersion,
                     const std::wstring& javaExe, const ProgressFn& progress,
                     std::wstring& outVersionId, std::wstring& err);

// 查 NeoForge 适配版本（版本号形如 21.4.108，对应 Minecraft 1.21.4）
bool GetNeoForgeVersion(const std::wstring& mcVersion, std::wstring& outVersion,
                        std::wstring& err);

// 查 Fabric 可用的 loader 版本（取最新的几个，给 UI 下拉用）
bool ListFabricLoaders(const std::wstring& mcVersion, std::vector<std::wstring>& out,
                       std::wstring& err);

// 查 Forge 推荐版本（从 promotions_slim.json，recommended 优先，其次 latest）
bool GetForgeRecommended(const std::wstring& mcVersion, std::wstring& outVersion,
                         std::wstring& err);

} // namespace rb
