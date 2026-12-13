// 网络层独立小测试：验证"自动择优拉清单"这条链路
// 用法：net_selftest            —— 逐个源用短预算探测，打印能否用与耗时
//      net_selftest <url>      —— 只测这一个地址（宽预算）
#include "../src/net.h"
#include "../src/core.h"
#include "selftest_util.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <chrono>

#ifdef _WIN32
#include <windows.h>
#endif

static std::string U8(const std::wstring& w) { return rb::WideToUtf8(w); }

struct Src { const wchar_t* name; const wchar_t* url; };

int main(int argc, char** argv) {
    rb::selftest::SetupDataDir();
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    if (argc > 1) {
        std::wstring url(argv[1], argv[1] + strlen(argv[1]));
        auto t0 = std::chrono::steady_clock::now();
        std::string body;
        std::wstring err;
        bool ok = rb::HttpGet(url, body, err);
        auto el = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count();
        printf("url = %s\nok = %s\nbytes = %d\nelapsed_ms = %ld\nerr = %s\n",
               U8(url).c_str(), ok ? "true" : "false", (int)body.size(),
               (long)el, U8(err).c_str());
        return ok ? 0 : 1;
    }

    std::vector<Src> srcs = {
        { L"Mojang 官方源",                 L"https://launchermeta.mojang.com/mc/game/version_manifest_v2.json" },
        { L"BMCLAPI 主域名",                L"https://bmclapi.bangbang93.com/mc/game/version_manifest_v2.json" },
        { L"BMCLAPI 备用域名 bmclapi2",     L"https://bmclapi2.bangbang93.com/mc/game/version_manifest_v2.json" },
    };

    size_t chosen = (size_t)-1;
    for (size_t i = 0; i < srcs.size(); ++i) {
        std::string body;
        std::wstring err;
        unsigned long ms = 0;
        bool ok = rb::HttpGetQuick(srcs[i].url, body, err, &ms);
        printf("[%d] %-28s ok=%s bytes=%d ms=%lu%s\n", (int)i, U8(srcs[i].name).c_str(),
               ok ? "true" : "false", (int)body.size(), ms,
               ok ? "" : ("  err=" + U8(err)).c_str());

        if (ok && chosen == (size_t)-1) {
            chosen = i;
            std::vector<rb::VersionEntry> vs;
            bool parsed = rb::ParseVersionManifest(body, vs);
            printf("    -> 选中该源，解析 %s，版本数 %d，latest 示例：", parsed ? "成功" : "失败", (int)vs.size());
            for (size_t k = 0; k < vs.size() && k < 3; ++k) printf("%s ", U8(vs[k].id).c_str());
            printf("\n");
        }
    }

    if (chosen == (size_t)-1) {
        printf("全部源不可用\n");
        return 1;
    }
    printf("final_source = %s\n", U8(srcs[chosen].name).c_str());
    return 0;
}
