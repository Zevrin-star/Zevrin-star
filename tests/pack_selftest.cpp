// pack_selftest.cpp —— 实例 zip 导出/导入往返自测（MinGW 控制台，wine 下跑）
#include "core.h"
#include "instance_pack.h"

#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>

static bool WriteText(const std::wstring& path, const std::string& utf8) {
    return rb::WriteFileUtf8(path, utf8);
}

int main() {
    std::wstring base = rb::ExeDir();
    std::wstring src = rb::Join(base, L"src_inst");
    rb::EnsureDir(rb::Join(src, L"mods"));
    rb::EnsureDir(rb::Join(src, L"config"));

    WriteText(rb::Join(src, L"instance.ini"), "version=1.21.4\nloader=Fabric\n");
    WriteText(rb::Join(src, L"mods/alpha.txt"), "hello mods\n");
    WriteText(rb::Join(src, L"config/options.txt"), "存档配置 中文内容\n");

    std::wstring zip = rb::Join(base, L"roundtrip.zip");
    std::wstring err;
    if (!rb::ZipExportInstance(src, zip, err)) {
        wprintf(L"[FAIL] 导出失败：%s\n", err.c_str()); return 1;
    }

    std::wstring out;
    if (!rb::ZipImportInstance(zip, out, err)) {
        wprintf(L"[FAIL] 导入失败：%s\n", err.c_str()); return 1;
    }
    wprintf(L"[INFO] 导入实例名：%s\n", out.c_str());

    std::wstring dst = rb::InstanceDir(out);
    struct Case { const wchar_t* rel; const char* expect; };
    Case cases[] = {
        {L"instance.ini", "version=1.21.4\nloader=Fabric\n"},
        {L"mods/alpha.txt", "hello mods\n"},
        {L"config/options.txt", "存档配置 中文内容\n"},
    };
    int bad = 0;
    for (const auto& c : cases) {
        std::string got;
        if (!rb::ReadFileUtf8(rb::Join(dst, c.rel), got)) {
            wprintf(L"[FAIL] 缺文件：%s\n", c.rel); ++bad; continue;
        }
        if (got != c.expect) {
            wprintf(L"[FAIL] 内容不一致：%s\n", c.rel); ++bad;
        } else {
            wprintf(L"[ OK ] %s\n", c.rel);
        }
    }

    // 同名再导一次，应自动加序号而不是覆盖
    std::wstring out2;
    if (!rb::ZipImportInstance(zip, out2, err)) {
        wprintf(L"[FAIL] 第二次导入失败：%s\n", err.c_str()); ++bad;
    } else if (out2 == out) {
        wprintf(L"[FAIL] 重名没有自动加序号：%s\n", out2.c_str()); ++bad;
    } else {
        wprintf(L"[ OK ] 重名去重：%s\n", out2.c_str());
    }

    if (bad) { wprintf(L"[RESULT] FAIL (%d)\n", bad); return 2; }

    // 再验一个外部工具（Python zipfile，DEFLATE + 自带根目录）打的压缩包
    std::wstring dz = rb::Join(base, L"deflated.zip");
    if (rb::FileExists(dz)) {
        std::wstring out3;
        if (!rb::ZipImportInstance(dz, out3, err)) {
            wprintf(L"[FAIL] DEFLATE 包导入失败：%s\n", err.c_str()); ++bad;
        } else {
            wprintf(L"[ OK ] DEFLATE 导入：%s\n", out3.c_str());
            std::string got;
            std::wstring d3 = rb::InstanceDir(out3);
            if (!rb::ReadFileUtf8(rb::Join(d3, L"mods/b.jar"), got) || got != std::string(100, 'b')) {
                wprintf(L"[FAIL] DEFLATE 条目内容不一致\n"); ++bad;
            } else {
                wprintf(L"[ OK ] DEFLATE 条目解压正确\n");
            }
        }
    }

    if (bad) { wprintf(L"[RESULT] FAIL (%d)\n", bad); return 2; }
    wprintf(L"[RESULT] PASS\n");
    return 0;
}
