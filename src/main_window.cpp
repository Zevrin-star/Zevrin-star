// RockBox Launcher —— Qt 6 Widgets 主窗口骨架实现
#include "main_window.h"

#include <QWidget>
#include <QTabWidget>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QStatusBar>

#include "core.h"
#include "auth.h"
#include "mc_install.h"
#include "mc_launch.h"
#include "i18n.h"

namespace RockBox {
namespace {

QString toQ(const std::wstring& w) {
    return QString::fromStdString(rb::WideToUtf8(w));
}

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    // 全局配置 + 界面语言
    cfg_ = new rb::Config();
    cfg_->Load();
    rb::SetLang(cfg_->lang == L"en" ? rb::Lang::En : rb::Lang::Zh);

    buildUi();
    refreshInstances();

    setWindowTitle(QStringLiteral("RockBox Launcher · 岩匣启动器"));
    resize(960, 600);
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    setCentralWidget(central);

    auto* root = new QVBoxLayout(central);

    tabs_ = new QTabWidget(this);
    root->addWidget(tabs_);

    // ---------- 实例页 ----------
    auto* pageInstances = new QWidget(this);
    auto* instLayout = new QVBoxLayout(pageInstances);

    instanceList_ = new QListWidget(this);
    instLayout->addWidget(instanceList_);

    auto* bar = new QHBoxLayout();
    btnRefresh_ = new QPushButton(QStringLiteral("刷新"), this);
    btnLaunch_  = new QPushButton(QStringLiteral("启动游戏"), this);
    bar->addWidget(btnRefresh_);
    bar->addStretch();
    bar->addWidget(btnLaunch_);
    instLayout->addLayout(bar);

    statusLabel_ = new QLabel(QStringLiteral("就绪"), this);
    instLayout->addWidget(statusLabel_);

    tabs_->addTab(pageInstances, QStringLiteral("实例"));

    // ---------- 下载 / 模组页（占位，待复刻） ----------
    auto* pageMods = new QLabel(QStringLiteral("模组 / 整合包 / 光影下载 —— 待接入 Modrinth"), this);
    pageMods->setAlignment(Qt::AlignCenter);
    tabs_->addTab(pageMods, QStringLiteral("下载"));

    // ---------- 设置页（占位，待复刻） ----------
    auto* pageSettings = new QLabel(QStringLiteral("全局设置（Java / 镜像源 / 语言 / 主题）—— 待接入"), this);
    pageSettings->setAlignment(Qt::AlignCenter);
    tabs_->addTab(pageSettings, QStringLiteral("设置"));

    connect(btnRefresh_, &QPushButton::clicked, this, &MainWindow::refreshInstances);
    connect(btnLaunch_, &QPushButton::clicked, this, &MainWindow::launchSelected);

    statusBar()->showMessage(QStringLiteral("RockBox 已就绪"));
}

QString MainWindow::instanceText(const rb::Instance& inst) const {
    QString ver = inst.version.empty() ? QStringLiteral("未安装版本") : toQ(inst.version);
    return toQ(inst.name) + QStringLiteral("　·　") + ver +
           QStringLiteral("　·　") + toQ(inst.loader);
}

void MainWindow::refreshInstances() {
    instanceList_->clear();
    std::vector<rb::Instance> insts = rb::ListInstances();
    for (const rb::Instance& inst : insts) {
        auto* item = new QListWidgetItem(instanceText(inst), instanceList_);
        item->setData(Qt::UserRole, toQ(inst.name));
    }
    statusLabel_->setText(QStringLiteral("共 %1 个实例").arg(insts.size()));
}

void MainWindow::launchSelected() {
    QListWidgetItem* item = instanceList_->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("RockBox"),
                                 QStringLiteral("请先在左侧选择一个实例。"));
        return;
    }
    std::wstring instName = item->data(Qt::UserRole).toString().toStdWString();

    rb::Instance inst;
    if (!rb::ReadInstance(instName, inst)) {
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("读不到这个实例的配置。"));
        return;
    }

    // 取默认账号；没有就先建一个离线账号
    rb::Account acc;
    if (!rb::GetDefaultAccount(acc)) {
        std::wstring err;
        if (!rb::MakeOfflineAccount(inst.name, acc, err)) {
            QMessageBox::warning(this, QStringLiteral("RockBox"),
                                 QStringLiteral("创建离线账号失败：") + toQ(err));
            return;
        }
    }

    rb::LaunchPlan plan;
    std::wstring err;
    if (!rb::BuildLaunchPlan(inst.version, inst.name, acc, *cfg_, plan, err)) {
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("组装启动命令失败：") + toQ(err));
        return;
    }

    std::wstring logPath = rb::DefaultGameLogPath();
    if (!rb::LaunchGameLogged(plan, logPath, err)) {
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("启动失败：") + toQ(err));
        return;
    }

    statusLabel_->setText(QStringLiteral("已启动：") + toQ(inst.name));
    statusBar()->showMessage(QStringLiteral("游戏进程已拉起，日志：") + toQ(logPath));
}

} // namespace RockBox
