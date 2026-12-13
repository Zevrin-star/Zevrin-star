// RockBox Launcher —— 平台抽象层（PAL）
// 业务层只调用本头里的接口，不直接碰 Win32 / POSIX。
// 字符串类型沿用业务层的 std::wstring；各平台在边界处自行转 UTF-8。
#pragma once
#include <string>
#include <vector>
#include <cstdint>

namespace rb {
namespace pal {

// ---------- 编码 ----------
std::wstring Utf8ToWide(const std::string& utf8);
std::string  WideToUtf8(const std::wstring& wide);

// ---------- 环境变量 ----------
std::wstring GetEnv(const wchar_t* name);
bool SetEnv(const wchar_t* name, const wchar_t* value);  // value 为空则删除

// ---------- 路径 / 目录 ----------
std::wstring ExeDir();
std::wstring DataDir();                       // 可写用户数据目录
bool EnsureDir(const std::wstring& path);
bool DirExists(const std::wstring& path);
bool FileExists(const std::wstring& path);
std::wstring Join(const std::wstring& a, const std::wstring& b);
std::wstring FileNameOf(const std::wstring& path);
std::vector<std::wstring> ListEntries(const std::wstring& dir, bool dirsOnly);
bool CopyFile(const std::wstring& src, const std::wstring& dst);
bool RemoveTree(const std::wstring& path);
bool RemoveFile(const std::wstring& path);
bool CopyTree(const std::wstring& src, const std::wstring& dst);

// ---------- 文件读写（UTF-8 文本） ----------
bool ReadFileUtf8(const std::wstring& path, std::string& out);
bool WriteFileUtf8(const std::wstring& path, const std::string& text);

// ---------- 加密 / 随机数 ----------
std::string RandomHex(int bytes);
bool Md5Hex(const std::string& data, std::string& hex);
bool Sha1FileHex(const std::wstring& path, std::string& hex);
bool Sha256FileHex(const std::wstring& path, std::string& hex);

// ---------- 进程 ----------
struct ProcResult {
    bool started = false;
    int exitCode = -1;
    std::string outTail;   // 标准输出尾部（截断）
};
bool RunProcess(const std::vector<std::wstring>& argv,
                const std::wstring& workingDir,
                ProcResult& result, std::wstring& err);

} // namespace pal
} // namespace rb
