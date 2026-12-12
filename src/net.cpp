// RockBox Launcher｜岩匣启动器 —— 网络模块（跨平台共享部分）
// 平台实现：net_win32.cpp（WinHTTP，仅 Windows）/ net_posix.cpp（libcurl，POSIX）。
#include "net.h"
#include "core.h"

#include <ctype.h>
#include <vector>

namespace rb {

// ============================================================
// 版本清单解析（容错，不引入 JSON 库）—— 平台无关，跨端共享
// ============================================================
static size_t FindKey(const std::string& s, const char* key, size_t start) {
    std::string pat = std::string("\"") + key + "\"";
    size_t p = start;
    while ((p = s.find(pat, p)) != std::string::npos) {
        size_t q = p + pat.size();
        while (q < s.size() && isspace((unsigned char)s[q])) ++q;
        if (q < s.size() && s[q] == ':') return p;
        p += pat.size();
    }
    return std::string::npos;
}

static bool ReadStringValue(const std::string& s, size_t keyPos, size_t& valueEnd,
                            std::string& out) {
    size_t q = s.find(':', keyPos);
    if (q == std::string::npos) return false;
    ++q;
    while (q < s.size() && isspace((unsigned char)s[q])) ++q;
    if (q >= s.size() || s[q] != '"') return false;

    size_t start = q + 1;
    size_t end = start;
    while (end < s.size()) {
        if (s[end] == '\\') { end += 2; continue; }
        if (s[end] == '"') break;
        ++end;
    }
    if (end >= s.size()) return false;
    out = s.substr(start, end - start);
    valueEnd = end + 1;
    return true;
}

bool ParseVersionManifest(const std::string& json, std::vector<VersionEntry>& out) {
    out.clear();
    size_t versionsPos = FindKey(json, "versions", 0);
    if (versionsPos == std::string::npos) return false;

    size_t cursor = versionsPos;
    while (true) {
        size_t idPos = FindKey(json, "id", cursor);
        if (idPos == std::string::npos) break;

        VersionEntry e;
        size_t next = 0;
        std::string v;
        if (!ReadStringValue(json, idPos, next, v)) break;
        e.id = Utf8ToWide(v);

        size_t typePos = FindKey(json, "type", next);
        if (typePos != std::string::npos && typePos - next < 512) {
            std::string t;
            size_t tEnd = 0;
            if (ReadStringValue(json, typePos, tEnd, t))
                e.type = Utf8ToWide(t);
        }

        size_t urlPos = FindKey(json, "url", next);
        size_t scanEnd = next + 2048;
        if (urlPos != std::string::npos && urlPos < scanEnd) {
            std::string ustr;
            size_t uEnd = 0;
            if (ReadStringValue(json, urlPos, uEnd, ustr)) {
                e.url = Utf8ToWide(ustr);
                cursor = uEnd;
            } else {
                cursor = next;
            }
        } else {
            cursor = next;
        }

        if (!e.id.empty()) out.push_back(e);
        if (out.size() > 20000) break;
    }
    return !out.empty();
}

} // namespace rb
