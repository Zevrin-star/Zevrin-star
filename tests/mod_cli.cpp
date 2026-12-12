// RockBox Launcher｜岩匣启动器 —— 模组中心命令行自测工具
// 用法：
//   mod_cli search <关键词> <mod|modpack> [游戏版本] [加载器]
//   mod_cli install <项目ID> <实例名> [游戏版本] [加载器]
//   mod_cli pack <项目ID> <实例名> [游戏版本]
#include "../src/modrinth.h"
#include "../src/core.h"
#include "../src/mc_install.h"

#include <cstdio>
#include <string>
#include <vector>

static std::string g_log;
static void Ln(const std::string& s) { g_log += s; g_log += "\r\n"; }
static std::string N(const std::wstring& w) { return rb::WideToUtf8(w); }

#ifdef _WIN32
static std::string ToUtf8(const std::wstring& w) { return rb::WideToUtf8(w); }
#endif

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(65001);
    std::wstring mode = argc > 1 ? argv[1] : L"search";
    std::wstring err;

    if (mode == L"search") {
        std::wstring q = argc > 2 ? argv[2] : L"sodium";
        std::wstring type = argc > 3 ? argv[3] : L"mod";
        std::wstring ver = argc > 4 ? argv[4] : L"";
        std::wstring loader = argc > 5 ? argv[5] : L"";

        Ln("[1] API base = " + N(rb::ModApiBase()));
        std::vector<rb::ModHit> hits;
        if (!rb::SearchProjects(q, type, ver, loader, 20, hits, err)) {
            Ln("[ERR] search failed: " + N(err));
            rb::WriteFileUtf8(L"mod_cli_out.txt", g_log);
            return 1;
        }
        Ln("[2] hits = " + std::to_string(hits.size()));
        for (size_t i = 0; i < hits.size(); ++i) {
            Ln("  " + std::to_string(i + 1) + ". " + N(hits[i].title) + "  (" +
               N(hits[i].slug) + ")  id=" + N(hits[i].id) + "  dl=" +
               std::to_string(hits[i].downloads) + "  " + N(hits[i].versionsText));
        }
        if (hits.empty()) return 1;

        // 顺手验证"挑版本文件"
        rb::ModFile f;
        if (rb::PickProjectFile(hits[0].id, ver, loader, type == L"modpack", f, err))
            Ln("[3] file = " + N(f.filename) + "  sha1=" + N(f.sha1) +
               "  size=" + std::to_string(f.size) + "  ver=" + N(f.versionName) +
               "  loaders=" + N(f.loaders));
        else
            Ln("[3] pick failed: " + N(err));
        rb::WriteFileUtf8(L"mod_cli_out.txt", g_log);
        return hits.empty() ? 1 : 0;
    }

    if (mode == L"install") {
        std::wstring pid = argc > 2 ? argv[2] : L"";
        std::wstring inst = argc > 3 ? argv[3] : L"模组测试";
        std::wstring ver = argc > 4 ? argv[4] : L"1.21.4";
        std::wstring loader = argc > 5 ? argv[5] : L"fabric";
        rb::ModFile f;
        if (!rb::PickProjectFile(pid, ver, loader, false, f, err)) {
            Ln("pick failed: " + N(err));
            rb::WriteFileUtf8(L"mod_cli_out.txt", g_log);
            return 1;
        }
        Ln("download " + N(f.filename) + " ...");
        if (!rb::InstallModToInstance(inst, f, err)) {
            Ln("install failed: " + N(err));
            rb::WriteFileUtf8(L"mod_cli_out.txt", g_log);
            return 1;
        }
        Ln("done: instance " + N(inst) + " / mods / " + N(f.filename));
        rb::WriteFileUtf8(L"mod_cli_out.txt", g_log);
        return 0;
    }

    if (mode == L"pack") {
        std::wstring pid = argc > 2 ? argv[2] : L"";
        std::wstring inst = argc > 3 ? argv[3] : L"整合包测试";
        std::wstring ver = argc > 4 ? argv[4] : L"";
        rb::ModFile f;
        if (!rb::PickProjectFile(pid, ver, L"", true, f, err)) {
            Ln("pick pack failed: " + N(err));
            rb::WriteFileUtf8(L"mod_cli_out.txt", g_log);
            return 1;
        }
        Ln("mrpack " + N(f.filename) + " (" + std::to_string(f.size) + " bytes)");
        std::wstring outV, outL;
        auto prog = [](int p, const std::wstring& note) {
            Ln("  " + std::to_string(p) + "% " + N(note));
        };
        if (!rb::InstallModpack(inst, f, prog, outV, outL, err)) {
            Ln("pack failed: " + N(err));
            rb::WriteFileUtf8(L"mod_cli_out.txt", g_log);
            return 1;
        }
        Ln("done: instance " + N(inst) + " (" + N(outV) + " / " + N(outL) + ")");
        rb::WriteFileUtf8(L"mod_cli_out.txt", g_log);
        return 0;
    }

    Ln("unknown command");
    rb::WriteFileUtf8(L"mod_cli_out.txt", g_log);
    return 1;
}
