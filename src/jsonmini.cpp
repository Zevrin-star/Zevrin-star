#include "jsonmini.h"
#include "core.h"

namespace rb {
namespace json {

const Value* Value::Get(const std::string& key) const {
    for (const auto& kv : obj)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

const Value* Value::At(size_t i) const {
    return i < arr.size() ? &arr[i] : nullptr;
}

size_t Value::Size() const {
    if (type == Type::Array) return arr.size();
    if (type == Type::Object) return obj.size();
    return 0;
}

std::wstring Value::WStr(const std::wstring& def) const {
    if (type != Type::String) return def;
    return Utf8ToWide(str);
}

std::wstring Value::GetW(const std::string& key, const std::wstring& def) const {
    const Value* v = Get(key);
    return v ? v->WStr(def) : def;
}

bool Value::GetBool(const std::string& key, bool def) const {
    const Value* v = Get(key);
    return (v && v->type == Type::Bool) ? v->b : def;
}

double Value::GetNum(const std::string& key, double def) const {
    const Value* v = Get(key);
    return (v && v->type == Type::Number) ? v->num : def;
}

// ============================================================
// 解析器
// ============================================================
namespace {

struct Parser {
    const std::string& s;
    size_t i = 0;
    std::wstring err;

    explicit Parser(const std::string& text) : s(text) {}

    void SkipWs() {
        while (i < s.size()) {
            char c = s[i];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { ++i; continue; }
            break;
        }
    }

    bool Fail(const wchar_t* what) {
        wchar_t b[160];
        swprintf(b, 160, L"%s（位置 %zu）", what, i);
        err = b;
        return false;
    }

    static void AppendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) {
            out.push_back((char)cp);
        } else if (cp < 0x800) {
            out.push_back((char)(0xC0 | (cp >> 6)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back((char)(0xE0 | (cp >> 12)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else {
            out.push_back((char)(0xF0 | (cp >> 18)));
            out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        }
    }

    static bool Hex4(const std::string& s, size_t pos, unsigned& out) {
        if (pos + 4 > s.size()) return false;
        out = 0;
        for (size_t k = 0; k < 4; ++k) {
            char c = s[pos + k];
            unsigned d;
            if (c >= '0' && c <= '9') d = (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') d = (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') d = (unsigned)(c - 'A' + 10);
            else return false;
            out = out * 16 + d;
        }
        return true;
    }

    bool ParseString(std::string& out) {
        if (i >= s.size() || s[i] != '"') return Fail(L"期望字符串");
        ++i;
        out.clear();
        while (true) {
            if (i >= s.size()) return Fail(L"字符串没有结束");
            char c = s[i++];
            if (c == '"') return true;
            if (c != '\\') { out.push_back(c); continue; }
            if (i >= s.size()) return Fail(L"转义不完整");
            char e = s[i++];
            switch (e) {
            case '"':  out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/':  out.push_back('/'); break;
            case 'b':  out.push_back('\b'); break;
            case 'f':  out.push_back('\f'); break;
            case 'n':  out.push_back('\n'); break;
            case 'r':  out.push_back('\r'); break;
            case 't':  out.push_back('\t'); break;
            case 'u': {
                unsigned cp = 0;
                if (!Hex4(s, i, cp)) return Fail(L"\\u 后面的十六进制不对");
                i += 4;
                // 代理对
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= s.size() &&
                    s[i] == '\\' && s[i + 1] == 'u') {
                    unsigned lo = 0;
                    if (Hex4(s, i + 2, lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        i += 6;
                    }
                }
                AppendUtf8(out, cp);
                break;
            }
            default:
                return Fail(L"未知的转义字符");
            }
        }
    }

    bool ParseValue(Value& v, int depth) {
        if (depth > 64) return Fail(L"嵌套太深");
        SkipWs();
        if (i >= s.size()) return Fail(L"内容意外结束");

        char c = s[i];
        if (c == '{') {
            v.type = Type::Object;
            ++i;
            SkipWs();
            if (i < s.size() && s[i] == '}') { ++i; return true; }
            while (true) {
                SkipWs();
                std::string key;
                if (!ParseString(key)) return false;
                SkipWs();
                if (i >= s.size() || s[i] != ':') return Fail(L"对象里缺少冒号");
                ++i;
                Value child;
                if (!ParseValue(child, depth + 1)) return false;
                v.obj.emplace_back(key, std::move(child));
                SkipWs();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; return true; }
                return Fail(L"对象里缺少逗号或右花括号");
            }
        }
        if (c == '[') {
            v.type = Type::Array;
            ++i;
            SkipWs();
            if (i < s.size() && s[i] == ']') { ++i; return true; }
            while (true) {
                Value child;
                if (!ParseValue(child, depth + 1)) return false;
                v.arr.push_back(std::move(child));
                SkipWs();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == ']') { ++i; return true; }
                return Fail(L"数组里缺少逗号或右方括号");
            }
        }
        if (c == '"') {
            v.type = Type::String;
            return ParseString(v.str);
        }
        if (c == 't' && s.compare(i, 4, "true") == 0)  { v.type = Type::Bool; v.b = true;  i += 4; return true; }
        if (c == 'f' && s.compare(i, 5, "false") == 0) { v.type = Type::Bool; v.b = false; i += 5; return true; }
        if (c == 'n' && s.compare(i, 4, "null") == 0)  { v.type = Type::Null; i += 4; return true; }

        // 数字
        size_t start = i;
        if (s[i] == '-' || s[i] == '+') ++i;
        bool any = false;
        while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' ||
                                s[i] == 'e' || s[i] == 'E' || s[i] == '-' || s[i] == '+')) {
            ++i;
            any = true;
        }
        if (!any) return Fail(L"看不懂的值");
        v.type = Type::Number;
        v.num = atof(s.substr(start, i - start).c_str());
        return true;
    }
};

} // namespace

bool Parse(const std::string& text, Value& out, std::wstring* err) {
    out = Value();
    if (err) err->clear();
    if (text.empty()) {
        if (err) *err = L"内容为空";
        return false;
    }

    Parser p(text);
    if (!p.ParseValue(out, 0)) {
        if (err) *err = p.err;
        return false;
    }
    // 尾部空白允许，其他内容算错
    p.SkipWs();
    if (p.i != text.size()) {
        if (err) *err = L"JSON 后面还有多余内容";
        return false;
    }
    return true;
}

} // namespace json
} // namespace rb
