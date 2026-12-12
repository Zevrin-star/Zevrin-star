// RockBox Launcher｜岩匣启动器 —— 极简 JSON 解析（只为读 Mojang 的 version.json）
//   不引第三方库：递归下降，支持 object / array / string(含 \uXXXX) / number / bool / null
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
namespace json {

enum class Type { Null, Bool, Number, String, Array, Object };

struct Value {
    Type type = Type::Null;
    bool b = false;
    double num = 0;
    std::string str;                       // UTF-8
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;  // 保持顺序

    bool IsNull()   const { return type == Type::Null; }
    bool IsBool()   const { return type == Type::Bool; }
    bool IsNumber() const { return type == Type::Number; }
    bool IsString() const { return type == Type::String; }
    bool IsArray()  const { return type == Type::Array; }
    bool IsObject() const { return type == Type::Object; }

    const Value* Get(const std::string& key) const;   // object 取值，找不到返回 nullptr
    const Value* At(size_t i) const;                  // array 取值
    size_t Size() const;

    std::wstring WStr(const std::wstring& def = L"") const;   // 字符串转宽字符
    std::wstring GetW(const std::string& key, const std::wstring& def = L"") const;
    bool GetBool(const std::string& key, bool def = false) const;
    double GetNum(const std::string& key, double def = 0) const;
};

// 解析失败返回 false（err 里是位置说明）
bool Parse(const std::string& text, Value& out, std::wstring* err = nullptr);

} // namespace json
} // namespace rb
