// RockBox Launcher —— Qt 6 Widgets 主窗口骨架
// 阶段：先把窗口、页签、实例列表与启动接线跑起来；下载/模组/设置等页面按旧 Win32
// 界面（ui.cpp）逐页复刻到 Qt 控件 + QSS。
#pragma once
#include <QMainWindow>
#include <vector>

class QTabWidget;
class QListWidget;
class QPushButton;
class QLabel;

namespace rb { struct Instance; struct Config; }

namespace RockBox {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void refreshInstances();
    void launchSelected();

private:
    void buildUi();
    QString instanceText(const rb::Instance& inst) const;

    rb::Config* cfg_ = nullptr;

    QTabWidget*  tabs_ = nullptr;
    QListWidget* instanceList_ = nullptr;
    QPushButton* btnLaunch_ = nullptr;
    QPushButton* btnRefresh_ = nullptr;
    QLabel*      statusLabel_ = nullptr;
};

} // namespace RockBox
