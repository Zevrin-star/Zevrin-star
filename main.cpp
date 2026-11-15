// main.cpp —— RockBox Launcher 极简控制台版（零外部依赖）
#include <iostream>
#include <string>
#include "config.hpp"
#include "launcher.hpp"

static void PrintMenu() {
    std::cout << "\n===== RockBox Launcher v1.0.0 =====\n";
    std::cout << "1. 启动 Minecraft\n";
    std::cout << "2. 下载游戏版本\n";
    std::cout << "3. 修改配置\n";
    std::cout << "4. 退出\n";
    std::cout << "===================================\n";
    std::cout << "请输入选项：";
}

int main() {
    Config cfg;
    const std::string cfgFile = "config.ini";

    if (!cfg.Load(cfgFile)) {
        std::cout << "未找到配置文件，已生成默认配置\n";
        cfg.Save(cfgFile);
    }

    int op;
    while (true) {
        PrintMenu();
        if (!(std::cin >> op)) {
            std::cin.clear();
            std::cin.ignore(1024, '\n');
            std::cout << "输入无效，请输入数字\n";
            continue;
        }

        switch (op) {
        case 1:
            std::cout << "正在启动 Minecraft，Java 路径：" << cfg.javaPath << "\n";
            LaunchGame(cfg);
            break;
        case 2:
            DownloadVersion(cfg);
            break;
        case 3: {
            std::cout << "输入新 Java 路径：";
            std::cin.ignore();
            std::getline(std::cin, cfg.javaPath);
            std::cout << "输入内存(MB)：";
            std::cin >> cfg.memory;
            cfg.Save(cfgFile);
            std::cout << "配置已保存\n";
            break;
        }
        case 4:
            std::cout << "RockBox 退出\n";
            return 0;
        default:
            std::cout << "无效选项\n";
        }
    }
    return 0;
}
