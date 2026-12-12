// 命令行安装器：复用 GUI 的同一套安装代码，把进度和失败原因打到控制台
// 用法：install_cli.exe [版本号]        默认 1.21.4
// 数据目录跟随 exe 所在目录（便携模式），与 GUI 共用同一个 rb-data
#include "../src/mc_install.h"
#include "../src/core.h"

#include <cstdio>
#include <string>
#include <cstdlib>

static std::string U8(const std::wstring& w) {
    if (w.empty()) return "";
    int need = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), need, nullptr, nullptr);
    return s;
}

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);

    std::wstring ver = L"1.21.4";
    if (argc > 1) ver.assign(argv[1], argv[1] + strlen(argv[1]));

    printf("data dir = %s\n", U8(rb::DataDir()).c_str());
    printf("version  = %s\n", U8(ver).c_str());

    rb::Config cfg;
    cfg.Load();
    const char* ov = getenv("RB_OFFICIAL");
    bool official = ov && std::string(ov) == "1";
    rb::SetMirrorBase(official ? L"" : (cfg.sourceBase.empty() ? L"https://bmclapi.bangbang93.com" : cfg.sourceBase));
    printf("mirror   = %s\n\n", U8(rb::GetMirrorBase()).c_str());

    rb::InstallOptions opt;
    opt.useMirror = !official && !rb::GetMirrorBase().empty();
    opt.verifyHash = true;
    opt.skipAssets = false;

    int lastPct = -1;
    auto progress = [&](int pct, const std::wstring& note) {
        if (pct == lastPct) return;
        lastPct = pct;
        printf("[%3d%%] %s\n", pct, U8(note).c_str());
        fflush(stdout);
    };

    rb::InstallReport rep;
    std::wstring err;
    bool ok = rb::InstallVersion(ver, opt, progress, rep, err);

    printf("\nok=%s downloaded=%d skipped=%d failed=%d bytes=%llu\n",
           ok ? "true" : "false", rep.downloaded, rep.skipped, rep.failed,
           (unsigned long long)rep.bytes);
    if (!err.empty()) printf("err=%s\n", U8(err).c_str());
    return ok ? 0 : 1;
}
