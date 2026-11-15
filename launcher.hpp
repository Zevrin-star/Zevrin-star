// launcher.hpp —— 启动 / 下载占位模块（纯标准库，无第三方依赖）
#ifndef LAUNCHER_HPP
#define LAUNCHER_HPP

#include <iostream>
#include <string>
#include "config.hpp"

void LaunchGame(const Config& cfg) {
    std::string cmd = cfg.javaPath
        + " -Xmx" + std::to_string(cfg.memory) + "M"
        + " -jar " + cfg.gameDir + "/client.jar";

    std::cout << "执行命令：" << cmd << "\n";
    // system(cmd.c_str());   // 
}

void DownloadVersion(const Config& cfg) {
    std::cout << "版本下载模块（待扩展）\n";
    std::cout << "游戏目录：" << cfg.gameDir << "\n";
}

#endif
