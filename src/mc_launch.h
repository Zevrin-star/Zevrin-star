// RockBox Launcher｜岩匣启动器 —— 启动命令拼装 + 拉起 Java 进程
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
#include "core.h"
#include "auth.h"

#ifdef _WIN32
using ProcHandle = HANDLE;
#else
#include <sys/types.h>
using ProcHandle = pid_t;
#endif

namespace rb {

struct LaunchPlan {
    std::wstring javaExe;                 // 完整路径
    std::vector<std::wstring> args;       // 不含 exe，已按 Windows 规则加引号
    std::wstring workingDir;              // 实例目录
    std::wstring versionId;
};

// 拼出完整的 java 命令行（含 -cp / natives / 账号参数 / authlib-injector）
// instanceName 只用于决定 --gameDir；账号用 acc
bool BuildLaunchPlan(const std::wstring& versionId, const std::wstring& instanceName,
                     const Account& acc, const Config& cfg,
                     LaunchPlan& out, std::wstring& err);

// 真正拉起进程；成功返回 true，outProcess 可拿到进程句柄（调用方负责关）
bool LaunchGame(const LaunchPlan& plan, std::wstring& err, ProcHandle* outProcess = nullptr);

// 带日志版：Java 的 stdout/stderr 全部写进 logPath，
// 并等待 waitMs 毫秒观察是否秒退；秒退则返回 false 且 err 里带退出码和日志尾部
bool LaunchGameLogged(const LaunchPlan& plan, const std::wstring& logPath,
                      std::wstring& err, unsigned long waitMs = 8000,
                      ProcHandle* outProcess = nullptr);

// 默认日志路径：<rb-data>/logs/game.log
std::wstring DefaultGameLogPath();

// 找一个可用的 java（优先 config 里的，其次 PATH 里的 javaw.exe / java.exe）
std::wstring FindJava(const std::wstring& configured);

// 给命令行参数加引号（简单、稳）
std::wstring QuoteArg(const std::wstring& s);

// 把 "a b \"c d\"" 拆成参数列表
std::vector<std::wstring> SplitArgs(const std::wstring& line);

} // namespace rb
