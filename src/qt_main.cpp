// RockBox Launcher —— Qt 6 Widgets 入口（Linux / 桌面跨平台界面层）
// 旧版 Win32 GDI 界面在 ui.cpp（仅 Windows 编译）；本文件是 POSIX 下的 Qt 主程序。
#include <QApplication>
#include <QIcon>

#include "main_window.h"
#include "i18n.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("RockBox Launcher"));

    RockBox::MainWindow window;
    window.show();
    return app.exec();
}
