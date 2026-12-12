// zipfix.h —— 给安装器 jar 打“换源补丁”（自写 inflate/zip，无第三方依赖）
#pragma once
#include <string>
#include <vector>
#include <utility>

namespace rb {

typedef std::vector<std::pair<std::string, std::string>> UrlRewrites;

// 读 jar 里的 install_profile.json / version.json，把库地址前缀替换成镜像，
// 重新打一个 jar 出来（其余条目原样照抄）。返回 false 时 err 说明原因。
bool PatchInstallerJar(const std::string& srcJar, const std::string& dstJar,
                       const UrlRewrites& rewrites, std::wstring& err);

// 读出 jar 里某一条目的文本内容（UTF-8），用于读 install_profile.json
bool ReadJarEntry(const std::string& jarPath, const std::string& entryName,
                  std::string& outUtf8, std::wstring& err);

// 导出给实例打包/解包复用：CRC32 与 raw inflate
uint32_t ZipCrc32(const unsigned char* p, size_t n);
bool ZipInflate(const std::vector<unsigned char>& in, std::vector<unsigned char>& out);

} // namespace rb
