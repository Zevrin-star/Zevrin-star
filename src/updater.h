// RockBox Launcher｜岩匣启动器 —— 启动更新提示 + 自替换
//
// 思路：更新说明直接编进 exe（清单 kUpdate），启动时按清单弹提示；
// 点「安装更新」就把清单里的包下载到缓存目录，校验像不像 PE、字节数对不对，
// 再把当前 exe 复制一份到临时目录当"助手"，由助手等本进程退出后替换文件并重启。
// 全程只用 Win32，不引第三方库。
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

namespace rb {

struct UpdateInfo {
    std::wstring version;   // 清单里的版本号，例如 L"v0.5.14"
    std::wstring url;       // 更新包直链；空表示本次构建没配地址
    long long    bytes;     // 期望包大小，0 表示不校验
    std::wstring notes;     // 更新内容（中文），按 \n 分条
    std::wstring notesEn;   // 更新内容（英文）；空则英文界面也用中文
};

// 内置清单（改版本时一起改这里）
const UpdateInfo& BuiltinUpdate();

// 版本号比较：a 比 b 新返回正整数，相同返回 0，更旧返回负数
int CompareVersion(const std::wstring& a, const std::wstring& b);

// 检查文件像不像 PE 可执行文件，顺便取字节数
bool PeInfo(const std::wstring& path, long long* bytesOut);

// 启动自替换助手（把当前 exe 复制到临时目录再带参数拉起）
bool LaunchUpdateHelper(const std::wstring& newExe, std::wstring& err);

// 命令行是不是更新助手模式
bool IsUpdateHelperMode(int argc, wchar_t** argv);

// 更新助手主流程：等父进程退出 → 替换 → 重启
int RunUpdateHelper(int argc, wchar_t** argv);

} // namespace rb
