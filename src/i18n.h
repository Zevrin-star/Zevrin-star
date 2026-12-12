// RockBox Launcher｜岩匣启动器 —— 多语言（简体中文 / English）
// 做法：源码里继续写中文原文，用 T() 包一层；切到英文时按原文查表返回译文，
// 查不到就退回原文（不会出现空白或乱码）。
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <string>

namespace rb {

enum class Lang { Zh = 0, En = 1 };

void SetLang(Lang l);
Lang GetLang();
bool IsEnglish();

// 按当前语言翻一段文字；找不到对应条目就原样返回
const wchar_t* T(const wchar_t* zh);
// 给 std::wstring 用的版本（拼字符串时用，比如 L"前缀" + T(...)）
std::wstring Ts(const std::wstring& zh);

} // namespace rb