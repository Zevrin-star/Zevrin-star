// 命令行启动器：复用 GUI 的 BuildLaunchPlan + LaunchGameLogged，把 Java 输出直接打出来
// 用法：launch_cli.exe [版本号=1.21.4] [实例名]
#include "../src/mc_launch.h"
#include "../src/mc_install.h"
#include "../src/core.h"
#include "../src/auth.h"

#include <cstdio>
#include <string>

static std::string U8(const std::wstring& w) {
    if (w.empty()) return "";
    int need = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), need, nullptr, nullptr);
    return s;
}

static std::string ReadAll(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "(读不到日志)";
    std::string data;
    DWORD got = 0;
    char buf[8192];
    while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got > 0)
        data.append(buf, got);
    CloseHandle(h);
    return data;
}

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);

    std::wstring ver = L"1.21.4";
    std::wstring inst = L"默认实例";
    if (argc > 1) ver.assign(argv[1], argv[1] + strlen(argv[1]));
    if (argc > 2) inst.assign(argv[2], argv[2] + strlen(argv[2]));

    printf("data dir = %s\n", U8(rb::DataDir()).c_str());

    rb::Config cfg;
    cfg.Load();
    rb::SetMirrorBase(cfg.sourceBase.empty() ? L"https://bmclapi.bangbang93.com" : cfg.sourceBase);

    rb::Account acc;
    std::wstring err;
    if (!rb::GetDefaultAccount(acc)) rb::MakeOfflineAccount(L"Player", acc, err);
    printf("account  = %s (%s)\n", U8(acc.name).c_str(), U8(rb::AccountTypeText(acc.type)).c_str());

    rb::LaunchPlan plan;
    if (!rb::BuildLaunchPlan(ver, inst, acc, cfg, plan, err)) {
        printf("BUILD_PLAN_FAILED: %s\n", U8(err).c_str());
        return 2;
    }
    printf("java     = %s\n", U8(plan.javaExe).c_str());
    printf("workdir  = %s\n", U8(plan.workingDir).c_str());
    printf("args     = %zu\n", plan.args.size());
    fflush(stdout);

    std::wstring log = rb::DefaultGameLogPath();
    printf("log      = %s\n", U8(log).c_str());
    fflush(stdout);

    HANDLE h = nullptr;
    bool started = rb::LaunchGameLogged(plan, log, err, 10000, &h);
    printf("started  = %s\n", started ? "true" : "false");
    if (!started) {
        printf("ERR:\n%s\n", U8(err).c_str());
    } else {
        DWORD w = WaitForSingleObject(h, 25000);
        DWORD code = 0;
        GetExitCodeProcess(h, &code);
        printf("after 25s: exited=%s exitcode=%lu\n",
               w == WAIT_OBJECT_0 ? "yes" : "no", (unsigned long)code);
    }
    printf("\n=== game.log ===\n%s\n", ReadAll(log).c_str());
    if (h) CloseHandle(h);
    return started ? 0 : 1;
}
