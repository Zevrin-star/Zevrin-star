# RockBox Launcher
✨ 一款使用 C++ 编写的 Minecraft 启动器，零外部依赖

> 轻量、简洁，专为原版 / Fabric 版本设计

## 📋 功能清单
- ✅ 自定义 Java 运行路径
- ✅ 分配游戏运行内存
- ✅ 读取 & 保存本地配置文件
- ✅ 启动 Minecraft 客户端
- ⏳ 版本下载功能（持续开发中）

## 📂 项目结构
  RockBox-Launcher/
├─ main.cpp        // 程序入口、控制台菜单
├─ config.hpp      // 配置读写模块
├─ launcher.hpp    // 游戏启动模块
└─ config.ini      // 配置文件

## 🛠️ 编译说明
- 标准 C++17，**无第三方库依赖**
- 支持 MinGW / MSVC 编译器
- 编译后直接运行，自动生成 `config.ini`

## 📝 使用方法
1. 运行程序
2. 选择选项：
   - `1`：启动游戏
   - `2`：版本下载（开发中）
   - `3`：修改Java路径、内存大小
   - `4`：退出启动器

## 📦 下载
前往右侧【发行作品】，下载已编译好的 Release 包

## 📜 许可证
MIT License

