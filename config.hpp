// config.hpp —— 配置读写（纯 C++ 标准库，INI 文本格式，无任何第三方依赖）
#ifndef CONFIG_HPP
#define CONFIG_HPP

#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>

struct Config {
    std::string javaPath = "java";
    int         memory   = 2048;
    std::string gameDir  = "./.minecraft";

    static std::string Trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }

    bool Load(const std::string& path) {
        std::ifstream f(path);
        if (!f.is_open()) return false;

        std::string line;
        while (std::getline(f, line)) {
            std::string t = Trim(line);
            if (t.empty() || t[0] == '#' || t[0] == ';') continue;

            size_t eq = t.find('=');
            if (eq == std::string::npos) continue;

            std::string key = Trim(t.substr(0, eq));
            std::string val = Trim(t.substr(eq + 1));

            if (key == "javaPath") javaPath = val;
            else if (key == "memory") {
                try { memory = std::stoi(val); } catch (...) { }
            }
            else if (key == "gameDir") gameDir = val;
        }
        return true;
    }

    void Save(const std::string& path) const {
        std::ofstream f(path);
        f << "# RockBox Launcher 配置文件\n";
        f << "javaPath=" << javaPath << "\n";
        f << "memory=" << memory << "\n";
        f << "gameDir=" << gameDir << "\n";
    }
};

#endif
