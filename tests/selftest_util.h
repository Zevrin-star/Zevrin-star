// 自测公共工具：把数据目录重定向到临时目录，避免自测写进用户真实数据目录。
#pragma once
#include "pal.h"
#include <filesystem>

namespace rb { namespace selftest {

inline void SetupDataDir() {
    std::filesystem::path tmp =
        std::filesystem::temp_directory_path() / "RockBox-selftest";
    std::error_code ec;
    std::filesystem::create_directories(tmp, ec);
    pal::SetEnv(L"ROCKBOX_DATA_DIR", tmp.wstring().c_str());
}

}} // namespace rb::selftest
