// instance_pack.h —— 实例目录的 zip 导入 / 导出（纯本地文件操作，无第三方库）
// 导出：整棵实例目录按 STORE（不压缩）打成标准 zip，资源管理器 / 其他启动器可直接打开。
// 导入：解析 zip 中央目录，支持 STORE 与 DEFLATE；自动剥掉归档里可能带的一层根文件夹，
//       落地到 rb-data/instances 下，重名自动加序号。
#pragma once
#include <string>

namespace rb {

// 把 srcDir 整个目录（含 mods/saves/config 等子目录）打包到 zipPath。
bool ZipExportInstance(const std::wstring& srcDir, const std::wstring& zipPath,
                       std::wstring& err);

// 把 zipPath 解到实例目录下；outName 返回落地后的实例名（已去重）。
bool ZipImportInstance(const std::wstring& zipPath, std::wstring& outName,
                       std::wstring& err);

} // namespace rb
