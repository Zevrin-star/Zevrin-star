// RockBox Launcher —— Qt 6 Widgets 主窗口实现
#include "main_window.h"

#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMetaObject>
#include <QPalette>
#include <QProgressBar>
#include <QPushButton>
#include <QStatusBar>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <mutex>
#include <algorithm>

#include "auth.h"
#include "core.h"
#include "i18n.h"
#include "mc_install.h"
#include "mc_launch.h"
#include "mod_loader.h"
#include "modrinth.h"
#include "net.h"

namespace RockBox {
namespace {

QString toQ(const std::wstring& w) { return QString::fromStdString(rb::WideToUtf8(w)); }

// 下载量显示：过万按“万”，过千按 k，其余原样
QString fmtDownloads(long long n) {
    if (n >= 10000) return QString::number(n / 10000) + QStringLiteral("万");
    if (n >= 1000)  return QString::number(n / 1000) + QStringLiteral("k");
    return QString::number(n);
}

// 对应旧版 ResolveManifest：auto 逐个短预算探测，其余直接取对应源
bool resolveManifest(const std::wstring& mirrorId, std::string& body,
                     std::wstring& err, std::wstring& usedName,
                     std::wstring& usedBase) {
    if (mirrorId == L"auto") {
        std::vector<rb::Mirror> cand;
        for (const rb::Mirror& m : rb::Mirrors())
            if (m.id && std::wstring(m.id) != L"auto") cand.push_back(m);

        for (const rb::Mirror& m : cand) {
            std::string b;
            std::wstring e;
            if (rb::HttpGetQuick(rb::Utf8ToWide(m.manifestUrl), b, e)) {
                body.swap(b);
                usedName = m.name;
                usedBase = m.base ? rb::Utf8ToWide(m.base) : L"";
                err.clear();
                return true;
            }
        }
        err = rb::Ts(L"所有来源都连不上，请检查网络或代理。");
        return false;
    }

    const rb::Mirror& m = rb::MirrorById(mirrorId);
    if (!m.manifestUrl)
        return resolveManifest(L"auto", body, err, usedName, usedBase);
    bool ok = rb::HttpGet(rb::Utf8ToWide(m.manifestUrl), body, err);
    if (ok) {
        usedName = m.name;
        usedBase = m.base ? rb::Utf8ToWide(m.base) : L"";
    }
    return ok;
}

} // namespace

// ============================================================
// Worker
// ============================================================

Worker::Worker(NetState* st, QObject* parent) : QObject(parent), st_(st) {}

void Worker::fetchManifest(const QString& mirrorId) {
    std::string body;
    std::wstring err, usedName, usedBase;
    bool ok = resolveManifest(mirrorId.toStdWString(), body, err, usedName, usedBase);

    std::vector<rb::VersionEntry> versions;
    if (ok) rb::ParseVersionManifest(body, versions);

    std::lock_guard<std::mutex> lk(st_->mtx);
    st_->ok = ok;
    st_->err = err;
    st_->body.swap(body);
    st_->usedName = usedName;
    st_->usedBase = usedBase;
    st_->versions.swap(versions);
    emit manifestReady();
}

void Worker::searchMods(const QString& query, const QString& type,
                        const QString& ver, const QString& loader) {
    std::vector<rb::ModHit> hits;
    std::wstring err;
    bool ok = rb::SearchProjects(query.toStdWString(), type.toStdWString(),
                                 ver.toStdWString(), loader.toStdWString(),
                                 30, hits, err);
    std::lock_guard<std::mutex> lk(st_->mtx);
    st_->ok = ok;
    st_->err = err;
    st_->hits.swap(hits);
    emit searchReady();
}

void Worker::installVersion(const QString& versionId, int loaderIdx,
                            const QString& javaExe) {
    if (rb::GetMirrorBase().empty())
        rb::SetMirrorBase(L"https://bmclapi.bangbang93.com");

    rb::InstallOptions opt;
    opt.useMirror = !rb::GetMirrorBase().empty();
    opt.verifyHash = true;

    rb::InstallReport rep;
    std::wstring err;
    auto cb = [this](int pct, const std::wstring& note) {
        emit progress(pct, toQ(note));
    };

    std::wstring vid = versionId.toStdWString();
    bool ok = rb::InstallVersion(vid, opt, cb, rep, err);
    std::wstring finalId = vid;
    std::wstring je = javaExe.toStdWString();

    if (ok && loaderIdx == 1)
        ok = rb::InstallFabric(vid, L"", cb, finalId, err);
    else if (ok && loaderIdx == 2)
        ok = rb::InstallForge(vid, L"", je, cb, finalId, err);
    else if (ok && loaderIdx == 3)
        ok = rb::InstallNeoForge(vid, L"", je, cb, finalId, err);
    else if (ok && loaderIdx == 4)
        ok = rb::InstallQuilt(vid, L"", je, cb, finalId, err);

    std::lock_guard<std::mutex> lk(st_->mtx);
    st_->ok = ok;
    st_->err = err;
    st_->rep = rep;
    st_->finalId = finalId;
    emit versionReady();
}

void Worker::installMod(int kind, const QString& projectId,
                        const QString& inst, const QString& ver,
                        const QString& loader, const QString& subDir) {
    std::wstring pid = projectId.toStdWString();
    std::wstring vi  = ver.toStdWString();
    std::wstring ld  = loader.toStdWString();
    std::wstring instName = inst.toStdWString();
    std::wstring dir = subDir.toStdWString();

    rb::ModFile f;
    std::wstring err, detail;
    auto cb = [this](int pct, const std::wstring& note) {
        emit progress(pct, toQ(note));
    };

    bool ok = false;
    if (kind == 1) {
        ok = rb::PickProjectFile(pid, vi, ld, false, f, err);
        if (ok) {
            detail = f.filename;
            ok = rb::InstallFileToInstance(instName, f, dir, err);
        }
    } else {
        ok = rb::PickProjectFile(pid, vi, ld, true, f, err);
        if (ok) {
            detail = f.filename;
            std::wstring pv, pl;
            ok = rb::InstallModpack(instName, f, cb, pv, pl, err);
            if (ok && !pv.empty())
                detail = L"已建实例「" + instName + L"」：" + pv + L" / " +
                         (pl.empty() ? L"Vanilla" : pl);
        }
    }
    if (!ok && err.empty()) err = rb::Ts(L"未知错误");

    std::lock_guard<std::mutex> lk(st_->mtx);
    st_->ok = ok;
    st_->err = err;
    st_->kind = kind;
    st_->detail = detail;
    st_->inst = instName;
    st_->subDir = dir;
    emit modReady();
}

void Worker::addOffline(const QString& name) {
    rb::Account acc;
    std::wstring err;
    bool ok = rb::MakeOfflineAccount(name.toStdWString(), acc, err);
    if (ok) {
        acc.id = rb::NewAccountId();
        ok = rb::AddAccount(acc, err);
    }
    std::lock_guard<std::mutex> lk(st_->mtx);
    st_->ok = ok;
    st_->err = err;
    st_->acc = acc;
    emit offlineReady();
}

void Worker::skinLogin(const QString& server, const QString& user, const QString& pass) {
    rb::AuthResult r = rb::AuthlibLogin(server.toStdWString(),
                                        user.toStdWString(), pass.toStdWString());
    rb::Account acc = r.account;
    std::wstring err = r.errorMsg;
    std::wstring note;
    bool ok = r.ok;

    if (ok) {
        acc.id = rb::NewAccountId();
        acc.type = rb::AccountType::Authlib;
        acc.authserver = server.toStdWString();
        std::wstring site;
        if (rb::AuthlibFetchServerName(server.toStdWString(), site) && !site.empty())
            note = site;
        acc.note = note;
        std::wstring addErr;
        ok = rb::AddAccount(acc, addErr);
        if (!ok) err = addErr;
    }

    std::lock_guard<std::mutex> lk(st_->mtx);
    st_->ok = ok;
    st_->err = err;
    st_->acc = acc;
    st_->note = note;
    emit skinReady();
}

void Worker::msLogin(const QString& clientId) {
    rb::Account acc;
    std::wstring err;
    auto onCode = [this](const rb::MsDeviceCode& dc) {
        emit msCodeReady(toQ(dc.verificationUri), toQ(dc.userCode));
    };
    bool ok = rb::MicrosoftLogin(clientId.toStdWString(), onCode, nullptr, acc, err);
    if (ok) {
        acc.id = rb::NewAccountId();
        std::wstring addErr;
        ok = rb::AddAccount(acc, addErr);
        if (!ok) err = addErr;
    }
    std::lock_guard<std::mutex> lk(st_->mtx);
    st_->ok = ok;
    st_->err = err;
    st_->acc = acc;
    emit msReady();
}

// ============================================================
// MainWindow
// ============================================================

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    cfg_ = new rb::Config();
    cfg_->Load();
    rb::SetLang(cfg_->lang == L"en" ? rb::Lang::En : rb::Lang::Zh);

    workerThread_ = new QThread(this);
    worker_ = new Worker(&state_);
    worker_->moveToThread(workerThread_);
    connect(workerThread_, &QThread::finished, worker_, &QObject::deleteLater);

    connect(worker_, &Worker::manifestReady, this, &MainWindow::onManifestReady);
    connect(worker_, &Worker::searchReady, this, &MainWindow::onSearchReady);
    connect(worker_, &Worker::versionReady, this, &MainWindow::onVersionReady);
    connect(worker_, &Worker::modReady, this, &MainWindow::onModReady);
    connect(worker_, &Worker::offlineReady, this, &MainWindow::onOfflineReady);
    connect(worker_, &Worker::skinReady, this, &MainWindow::onSkinReady);
    connect(worker_, &Worker::msCodeReady, this, &MainWindow::onMsCodeReady);
    connect(worker_, &Worker::msReady, this, &MainWindow::onMsReady);
    connect(worker_, &Worker::progress, this, [this](int p, const QString& n) {
        if (progress_) progress_->setValue(p);
        if (dlStatus_) dlStatus_->setText(n);
    });
    workerThread_->start();

    buildUi();
    refreshInstances();
    refreshInstanceCombo();
    refreshAccounts();
    applyTheme(toQ(cfg_->theme));

    setWindowTitle(QStringLiteral("RockBox Launcher · 岩匣启动器"));
    resize(1000, 640);
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    central->setObjectName(QStringLiteral("central"));
    setCentralWidget(central);
    auto* root = new QVBoxLayout(central);

    tabs_ = new QTabWidget(this);
    root->addWidget(tabs_);

    buildInstancesPage();
    buildDownloadPage();
    buildAccountPage();
    buildSettingsPage();

    statusBar()->showMessage(QStringLiteral("RockBox 已就绪"));
}

void MainWindow::buildInstancesPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    instanceList_ = new QListWidget(this);
    layout->addWidget(instanceList_);

    auto* bar = new QHBoxLayout();
    btnRefresh_ = new QPushButton(QStringLiteral("刷新"), this);
    btnNewInst_ = new QPushButton(QStringLiteral("新建实例"), this);
    btnLaunch_  = new QPushButton(QStringLiteral("启动游戏"), this);
    btnLaunch_->setObjectName(QStringLiteral("primary"));
    bar->addWidget(btnRefresh_);
    bar->addWidget(btnNewInst_);
    bar->addStretch();
    bar->addWidget(btnLaunch_);
    layout->addLayout(bar);

    statusLabel_ = new QLabel(QStringLiteral("就绪"), this);
    layout->addWidget(statusLabel_);

    tabs_->addTab(page, QStringLiteral("实例"));

    connect(btnRefresh_, &QPushButton::clicked, this, &MainWindow::refreshInstances);
    connect(btnLaunch_, &QPushButton::clicked, this, &MainWindow::launchSelected);
    connect(btnNewInst_, &QPushButton::clicked, this, &MainWindow::onNewInstance);
}

void MainWindow::buildDownloadPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    // 第一行：类别 / 镜像 / 目标实例 / 加载器
    auto* row1 = new QHBoxLayout();
    dlCategory_ = new QComboBox(this);
    dlCategory_->addItem(QStringLiteral("原版游戏"));
    dlCategory_->addItem(QStringLiteral("模组"));
    dlCategory_->addItem(QStringLiteral("整合包"));
    dlCategory_->addItem(QStringLiteral("资源包"));
    dlCategory_->addItem(QStringLiteral("光影"));
    dlCategory_->addItem(QStringLiteral("全部类别"));

    mirrorBox_ = new QComboBox(this);
    for (const rb::Mirror& m : rb::Mirrors()) {
        mirrorBox_->addItem(toQ(m.name), toQ(m.id));
        if (cfg_->mirrorId == std::wstring(m.id)) mirrorBox_->setCurrentIndex(mirrorBox_->count() - 1);
    }

    instCombo_ = new QComboBox(this);
    loaderBox_ = new QComboBox(this);
    loaderBox_->addItem(QStringLiteral("不限 / 原版"));
    loaderBox_->addItem(QStringLiteral("Fabric"));
    loaderBox_->addItem(QStringLiteral("Forge"));
    loaderBox_->addItem(QStringLiteral("NeoForge"));
    loaderBox_->addItem(QStringLiteral("Quilt"));

    row1->addWidget(dlCategory_);
    row1->addWidget(mirrorBox_);
    row1->addWidget(instCombo_);
    row1->addWidget(loaderBox_);
    layout->addLayout(row1);

    // 第二行：搜索框 / 版本号 / 搜索 / 安装
    auto* row2 = new QHBoxLayout();
    searchBox_ = new QLineEdit(this);
    searchBox_->setPlaceholderText(QStringLiteral("搜模组 / 整合包 / 光影等"));
    verBox_ = new QLineEdit(this);
    verBox_->setPlaceholderText(QStringLiteral("1.21.4"));
    verBox_->setMaximumWidth(120);
    btnSearch_  = new QPushButton(QStringLiteral("搜索"), this);
    btnInstall_ = new QPushButton(QStringLiteral("安装到实例"), this);
    btnSearch_->setObjectName(QStringLiteral("primary"));
    btnInstall_->setObjectName(QStringLiteral("primary"));
    row2->addWidget(searchBox_);
    row2->addWidget(verBox_);
    row2->addWidget(btnSearch_);
    row2->addWidget(btnInstall_);
    layout->addLayout(row2);

    resultList_ = new QListWidget(this);
    layout->addWidget(resultList_);

    auto* row3 = new QHBoxLayout();
    progress_ = new QProgressBar(this);
    progress_->setRange(0, 100);
    progress_->setValue(0);
    dlStatus_ = new QLabel(QStringLiteral("就绪"), this);
    row3->addWidget(progress_);
    row3->addWidget(dlStatus_, 1);
    layout->addLayout(row3);

    tabs_->addTab(page, QStringLiteral("下载"));

    connect(dlCategory_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &MainWindow::onCategoryChanged);
    connect(mirrorBox_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &MainWindow::onMirrorChanged);
    connect(btnSearch_, &QPushButton::clicked, this, &MainWindow::onSearch);
    connect(btnInstall_, &QPushButton::clicked, this, &MainWindow::onInstall);
}

void MainWindow::buildAccountPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    accountList_ = new QListWidget(this);
    layout->addWidget(accountList_);

    auto* bar = new QHBoxLayout();
    btnOff_    = new QPushButton(QStringLiteral("新建离线账号"), this);
    btnSkin_   = new QPushButton(QStringLiteral("登录皮肤站"), this);
    btnDefault_= new QPushButton(QStringLiteral("设为默认"), this);
    btnDel_    = new QPushButton(QStringLiteral("删除账号"), this);
    btnMs_     = new QPushButton(QStringLiteral("微软登录"), this);
    btnMs_->setObjectName(QStringLiteral("primary"));
    bar->addWidget(btnOff_);
    bar->addWidget(btnSkin_);
    bar->addWidget(btnDefault_);
    bar->addWidget(btnDel_);
    bar->addStretch();
    bar->addWidget(btnMs_);
    layout->addLayout(bar);

    accStatus_ = new QLabel(QStringLiteral("就绪"), this);
    layout->addWidget(accStatus_);

    tabs_->addTab(page, QStringLiteral("账号"));

    connect(btnOff_, &QPushButton::clicked, this, &MainWindow::onNewOffline);
    connect(btnSkin_, &QPushButton::clicked, this, &MainWindow::onSkinLogin);
    connect(btnDefault_, &QPushButton::clicked, this, &MainWindow::onSetDefaultAccount);
    connect(btnDel_, &QPushButton::clicked, this, &MainWindow::onDeleteAccount);
    connect(btnMs_, &QPushButton::clicked, this, &MainWindow::onMsLogin);
}

void MainWindow::buildSettingsPage() {
    auto* page = new QWidget(this);
    auto* form = new QVBoxLayout(page);

    auto* rowJava = new QHBoxLayout();
    javaEdit_ = new QLineEdit(this);
    javaEdit_->setPlaceholderText(QStringLiteral("留空则自动查找 Java"));
    auto* btnBrowse = new QPushButton(QStringLiteral("浏览…"), this);
    rowJava->addWidget(javaEdit_);
    rowJava->addWidget(btnBrowse);
    form->addWidget(new QLabel(QStringLiteral("Java 路径："), this));
    form->addLayout(rowJava);

    jvmEdit_ = new QLineEdit(this);
    jvmEdit_->setText(toQ(cfg_->jvmArgs));
    form->addWidget(new QLabel(QStringLiteral("JVM 参数："), this));
    form->addWidget(jvmEdit_);

    auto* rowLang = new QHBoxLayout();
    langBox_ = new QComboBox(this);
    langBox_->addItem(QStringLiteral("简体中文"), QStringLiteral("zh"));
    langBox_->addItem(QStringLiteral("English"), QStringLiteral("en"));
    langBox_->setCurrentIndex(cfg_->lang == L"en" ? 1 : 0);
    rowLang->addWidget(langBox_);
    rowLang->addStretch();
    form->addWidget(new QLabel(QStringLiteral("界面语言："), this));
    form->addLayout(rowLang);

    auto* rowTheme = new QHBoxLayout();
    themeBox_ = new QComboBox(this);
    themeBox_->addItem(QStringLiteral("浅色"), QStringLiteral("light"));
    themeBox_->addItem(QStringLiteral("深色"), QStringLiteral("dark"));
    themeBox_->setCurrentIndex(cfg_->theme == L"dark" ? 1 : 0);
    rowTheme->addWidget(themeBox_);
    rowTheme->addStretch();
    form->addWidget(new QLabel(QStringLiteral("主题："), this));
    form->addLayout(rowTheme);

    msClientEdit_ = new QLineEdit(this);
    msClientEdit_->setText(toQ(cfg_->msClientId));
    form->addWidget(new QLabel(QStringLiteral("微软登录 client ID（可选）："), this));
    form->addWidget(msClientEdit_);

    auto* rowSave = new QHBoxLayout();
    rowSave->addStretch();
    auto* btnSave = new QPushButton(QStringLiteral("保存设置"), this);
    rowSave->addWidget(btnSave);
    form->addLayout(rowSave);

    form->addStretch();
    tabs_->addTab(page, QStringLiteral("设置"));

    connect(btnBrowse, &QPushButton::clicked, this, &MainWindow::onBrowseJava);
    connect(btnSave, &QPushButton::clicked, this, &MainWindow::onSaveSettings);
}

// ---------------- 实例页 ----------------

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
    refreshInstanceCombo();
}

void MainWindow::refreshInstanceCombo() {
    if (!instCombo_) return;
    QString keep;
    int sel = instCombo_->currentIndex();
    if (sel >= 0) keep = instCombo_->itemText(sel);

    instCombo_->clear();
    std::vector<rb::Instance> insts = rb::ListInstances();
    if (insts.empty()) {
        instCombo_->addItem(QStringLiteral("（还没有实例）"));
        instCombo_->setItemData(0, QStringLiteral(""));
        return;
    }
    int pick = 0;
    for (int i = 0; i < (int)insts.size(); ++i) {
        const rb::Instance& inst = insts[i];
        QString line = toQ(inst.name);
        if (!inst.version.empty()) line += QStringLiteral("  (") + toQ(inst.version) + QStringLiteral(")");
        instCombo_->addItem(line, toQ(inst.name));
        if (!keep.isEmpty() && line == keep) pick = i;
    }
    instCombo_->setCurrentIndex(pick);
}

void MainWindow::onNewInstance() {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("新建实例"),
                                         QStringLiteral("实例名（例如：原版生存 / 天境模组）："),
                                         QLineEdit::Normal, QString(), &ok);
    if (!ok || name.trimmed().isEmpty()) return;

    std::wstring clean, err;
    if (!rb::SanitizeName(name.trimmed().toStdWString(), clean, err) || clean.empty()) {
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("实例名不可用：") + (err.empty() ? QStringLiteral("不能为空") : toQ(err)));
        return;
    }

    std::wstring createErr;
    if (!rb::CreateInstance(clean, L"", L"Vanilla", createErr)) {
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("创建实例失败：") + toQ(createErr));
        return;
    }
    refreshInstances();
    statusBar()->showMessage(QStringLiteral("已创建实例：") + toQ(clean));
}

void MainWindow::launchSelected() {
    QListWidgetItem* item = instanceList_->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("RockBox"),
                                 QStringLiteral("请先选择一个实例。"));
        return;
    }
    std::wstring instName = item->data(Qt::UserRole).toString().toStdWString();

    rb::Instance inst;
    if (!rb::ReadInstance(instName, inst)) {
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("读不到这个实例的配置。"));
        return;
    }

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

// ---------------- 下载中心 ----------------

void MainWindow::onCategoryChanged(int idx) {
    const char* placeholder =
        idx == 2 ? "搜整合包" : idx == 3 ? "搜资源包"
        : idx == 4 ? "搜光影" : idx == 0 ? "选择要安装的原版版本"
        : "搜模组 / 整合包 / 光影等";
    searchBox_->setPlaceholderText(QString::fromUtf8(placeholder));
    searchBox_->setEnabled(idx != 0);
    verBox_->setEnabled(idx != 0);
    loaderBox_->setEnabled(idx == 0 || idx == 1);
    resultList_->clear();
}

QString MainWindow::loaderIdAt(int idx) const {
    switch (idx) {
    case 1: return QStringLiteral("fabric");
    case 2: return QStringLiteral("forge");
    case 3: return QStringLiteral("neoforge");
    case 4: return QStringLiteral("quilt");
    default: return QString();
    }
}

void MainWindow::onFetchVersions() {
    QString mirrorId = mirrorBox_->currentData().toString();
    QMetaObject::invokeMethod(worker_, "fetchManifest", Qt::QueuedConnection,
                              Q_ARG(QString, mirrorId));
    dlStatus_->setText(QStringLiteral("正在拉取版本清单…"));
}

void MainWindow::onSearch() {
    int cat = dlCategory_->currentIndex();
    if (cat == 0) { onFetchVersions(); return; }

    QString type;
    switch (cat) {
    case 1: type = QStringLiteral("mod"); break;
    case 2: type = QStringLiteral("modpack"); break;
    case 3: type = QStringLiteral("resourcepack"); break;
    case 4: type = QStringLiteral("shader"); break;
    default: type = QString(); break;   // 全部类别
    }
    QString ver = verBox_->text().trimmed();
    QString loader = (cat == 1) ? loaderIdAt(loaderBox_->currentIndex()) : QString();

    QMetaObject::invokeMethod(worker_, "searchMods", Qt::QueuedConnection,
                              Q_ARG(QString, searchBox_->text().trimmed()),
                              Q_ARG(QString, type), Q_ARG(QString, ver),
                              Q_ARG(QString, loader));
    dlStatus_->setText(QStringLiteral("正在搜索…"));
}

void MainWindow::onInstall() {
    int cat = dlCategory_->currentIndex();

    // 原版游戏：选中版本 → 安装版本（可带加载器）
    if (cat == 0) {
        QListWidgetItem* item = resultList_->currentItem();
        if (!item) {
            QMessageBox::information(this, QStringLiteral("RockBox"),
                                     QStringLiteral("请先在列表里选中一个版本。"));
            return;
        }
        QString versionId = item->data(Qt::UserRole).toString();
        int loaderIdx = loaderBox_->currentIndex();
        QMetaObject::invokeMethod(worker_, "installVersion", Qt::QueuedConnection,
                                  Q_ARG(QString, versionId),
                                  Q_ARG(int, loaderIdx),
                                  Q_ARG(QString, toQ(cfg_->javaPath)));
        dlStatus_->setText(QStringLiteral("开始安装 ") + versionId);
        return;
    }

    // 模组 / 整合包 / 资源包 / 光影
    QListWidgetItem* item = resultList_->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("RockBox"),
                                 QStringLiteral("请先在列表里选中一个项目。"));
        return;
    }
    int hitIdx = item->data(Qt::UserRole).toInt();
    std::wstring projectId;
    std::wstring projectType;
    {
        std::lock_guard<std::mutex> lk(state_.mtx);
        if (hitIdx < 0 || hitIdx >= (int)state_.hits.size()) return;
        projectId = state_.hits[hitIdx].id;
        projectType = state_.hits[hitIdx].projectType;
    }

    int kind = (cat == 2 || projectType == L"modpack") ? 2 : 1;
    QString subDir;
    if (cat == 3 || projectType == L"resourcepack")      subDir = QStringLiteral("resourcepacks");
    else if (cat == 4 || projectType == L"shader")       subDir = QStringLiteral("shaderpacks");
    else                                                   subDir = QStringLiteral("mods");

    QString inst;
    if (kind == 1) {
        inst = instCombo_->currentData().toString();
        if (inst.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("RockBox"),
                QStringLiteral("没有可用的实例。\n\n请先到「实例」页新建实例，或在下载中心装好版本，再回来装模组。"));
            return;
        }
    } else {
        bool ok = false;
        QString def = item->text().section(QStringLiteral("　"), 0, 0);
        if (def.isEmpty()) def = QStringLiteral("新整合包");
        inst = QInputDialog::getText(this, QStringLiteral("安装整合包"),
            QStringLiteral("整合包会新建一个实例，起个名字："), QLineEdit::Normal, def, &ok);
        if (!ok || inst.trimmed().isEmpty()) return;
        std::wstring clean, nameErr;
        if (!rb::SanitizeName(inst.trimmed().toStdWString(), clean, nameErr) || clean.empty()) {
            QMessageBox::warning(this, QStringLiteral("RockBox"),
                                 QStringLiteral("实例名不可用：") + (nameErr.empty() ? QStringLiteral("不能为空") : toQ(nameErr)));
            return;
        }
        inst = toQ(clean);
    }

    QString ver = verBox_->text().trimmed();
    QString loader = (cat == 1) ? loaderIdAt(loaderBox_->currentIndex()) : QString();

    QMetaObject::invokeMethod(worker_, "installMod", Qt::QueuedConnection,
                              Q_ARG(int, kind), Q_ARG(QString, toQ(projectId)),
                              Q_ARG(QString, inst), Q_ARG(QString, ver),
                              Q_ARG(QString, loader), Q_ARG(QString, subDir));
    dlStatus_->setText(kind == 1 ? QStringLiteral("正在安装…")
                                : QStringLiteral("正在安装整合包…"));
}

void MainWindow::onManifestReady() {
    std::lock_guard<std::mutex> lk(state_.mtx);
    if (!state_.ok) {
        dlStatus_->setText(QStringLiteral("拉取失败"));
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("拉取版本清单失败：\n") + toQ(state_.err));
        return;
    }
    rb::SetMirrorBase(state_.usedBase);
    cfg_->sourceBase = state_.usedBase;
    cfg_->Save();

    resultList_->clear();
    size_t limit = state_.versions.size() > 800 ? 800 : state_.versions.size();
    for (size_t i = 0; i < limit; ++i) {
        const rb::VersionEntry& v = state_.versions[i];
        QString line = toQ(v.id);
        if (!v.type.empty()) line += QStringLiteral("   [") + toQ(v.type) + QStringLiteral("]");
        auto* it = new QListWidgetItem(line, resultList_);
        it->setData(Qt::UserRole, toQ(v.id));
    }
    dlStatus_->setText(QStringLiteral("共 %1 个版本，已列出前 %2 个（来源：%3）")
                           .arg(state_.versions.size()).arg(limit).arg(toQ(state_.usedName)));
}

void MainWindow::onSearchReady() {
    std::lock_guard<std::mutex> lk(state_.mtx);
    if (!state_.ok) {
        dlStatus_->setText(QStringLiteral("搜索失败"));
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("搜索失败：\n") + toQ(state_.err));
        return;
    }

    resultList_->clear();
    for (int i = 0; i < (int)state_.hits.size(); ++i) {
        const rb::ModHit& h = state_.hits[i];
        QString line = toQ(h.title) + QStringLiteral("　·　") + fmtDownloads(h.downloads);
        if (!h.versionsText.empty()) line += QStringLiteral("　·　") + toQ(h.versionsText);
        auto* it = new QListWidgetItem(line, resultList_);
        it->setData(Qt::UserRole, i);
    }

    int cm = 0, cp = 0, cr = 0, cs = 0;
    for (const rb::ModHit& h : state_.hits) {
        if (h.projectType == L"modpack") ++cp;
        else if (h.projectType == L"resourcepack") ++cr;
        else if (h.projectType == L"shader") ++cs;
        else ++cm;
    }
    dlStatus_->setText(QStringLiteral("共 %1 个 · 模组 %2 / 整合包 %3 / 资源包 %4 / 光影 %5")
                           .arg(state_.hits.size()).arg(cm).arg(cp).arg(cr).arg(cs));
}

void MainWindow::onVersionReady() {
    std::lock_guard<std::mutex> lk(state_.mtx);
    if (!state_.ok) {
        dlStatus_->setText(QStringLiteral("安装失败"));
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("安装失败：\n") + toQ(state_.err));
        return;
    }
    dlStatus_->setText(QStringLiteral("安装完成：%1（下载 %2 个，跳过 %3 个）")
                           .arg(toQ(state_.finalId)).arg(state_.rep.downloaded)
                           .arg(state_.rep.skipped));
    QMessageBox::information(this, QStringLiteral("RockBox"),
        QStringLiteral("版本 ") + toQ(state_.finalId) +
        QStringLiteral(" 装好了。\n\n下载 %1 个文件，跳过 %2 个已存在的。\n\n"
                       "新建实例时把「游戏版本」填成：\n%3\n然后回「实例」页点启动即可。")
            .arg(state_.rep.downloaded).arg(state_.rep.skipped).arg(toQ(state_.finalId)));
}

void MainWindow::onModReady() {
    std::lock_guard<std::mutex> lk(state_.mtx);
    if (!state_.ok) {
        progress_->setValue(0);
        dlStatus_->setText(QStringLiteral("安装失败"));
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("安装失败：\n") + toQ(state_.err));
        return;
    }
    progress_->setValue(100);
    if (state_.kind == 1) {
        QString what = state_.subDir == L"resourcepacks" ? QStringLiteral("资源包")
                     : state_.subDir == L"shaderpacks"  ? QStringLiteral("光影")
                     : QStringLiteral("模组");
        dlStatus_->setText(QStringLiteral("已装入 %1：%2\\%3")
                               .arg(toQ(state_.inst), toQ(state_.subDir), toQ(state_.detail)));
        QMessageBox::information(this, QStringLiteral("RockBox"),
            what + QStringLiteral("已装好：\n") + toQ(state_.inst) +
            QStringLiteral("\\") + toQ(state_.subDir) + QStringLiteral("\\") + toQ(state_.detail) +
            QStringLiteral("\n\n下次在「实例」页启动这个实例时生效。"));
    } else {
        dlStatus_->setText(toQ(state_.detail));
        refreshInstances();
        QMessageBox::information(this, QStringLiteral("RockBox"),
            QStringLiteral("整合包安装完成。\n") + toQ(state_.detail) +
            QStringLiteral("\n\n已创建新实例，回到「实例」页选中它，点「启动游戏」即可。"));
    }
}

// ---------------- 设置页 ----------------

void MainWindow::onBrowseJava() {
    QString filter = QStringLiteral("Java 程序 (java;javaw);;所有文件 (*)");
    QString path = QFileDialog::getOpenFileName(this, QStringLiteral("选择 Java"),
                                                QString(), filter);
    if (!path.isEmpty()) javaEdit_->setText(path);
}

void MainWindow::onMirrorChanged(int idx) {
    if (idx < 0) return;
    QString id = mirrorBox_->itemData(idx).toString();
    cfg_->mirrorId = id.toStdWString();
    rb::SetMirrorBase(id == QStringLiteral("auto") ? cfg_->sourceBase
                                                   : rb::MirrorById(id.toStdWString()).base
                                                     ? rb::Utf8ToWide(rb::MirrorById(id.toStdWString()).base)
                                                     : L"");
    cfg_->Save();
    dlStatus_->setText(QStringLiteral("镜像源已切换，下次拉取生效"));
}

void MainWindow::onSaveSettings() {
    cfg_->javaPath = javaEdit_->text().trimmed().toStdWString();
    cfg_->jvmArgs  = jvmEdit_->text().trimmed().toStdWString();
    cfg_->msClientId = msClientEdit_->text().trimmed().toStdWString();
    cfg_->lang = langBox_->currentData().toString().toStdWString();
    cfg_->theme = themeBox_->currentData().toString().toStdWString();

    rb::SetLang(cfg_->lang == L"en" ? rb::Lang::En : rb::Lang::Zh);
    cfg_->Save();
    applyTheme(toQ(cfg_->theme));

    QMessageBox::information(this, QStringLiteral("RockBox"),
        QStringLiteral("设置已保存到：\n") + toQ(rb::Join(rb::DataDir(), L"config.ini")));
}

// ---------------- 账号页 ----------------

void MainWindow::refreshAccounts() {
    std::vector<rb::Account> list = rb::LoadAccounts();
    std::wstring defId = rb::DefaultAccountId();
    accountList_->clear();
    for (const rb::Account& a : list) {
        QString line = toQ(a.name) + QStringLiteral(" · ") + toQ(rb::AccountTypeText(a.type));
        if (!a.authserver.empty()) line += QStringLiteral(" · ") + toQ(a.authserver);
        if (a.id == defId) line += QStringLiteral(" · ") + QStringLiteral("默认");
        auto* it = new QListWidgetItem(line, accountList_);
        it->setData(Qt::UserRole, toQ(a.id));
    }
    accStatus_->setText(list.empty()
        ? QStringLiteral("还没有账号，先建一个离线账号就能进游戏")
        : QStringLiteral("共 %1 个账号；启动时使用默认账号（标「默认」的那个）").arg(list.size()));
}

QString MainWindow::selectedAccountId() const {
    QListWidgetItem* it = accountList_->currentItem();
    return it ? it->data(Qt::UserRole).toString() : QString();
}

void MainWindow::onNewOffline() {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("新建离线账号"),
        QStringLiteral("玩家名（1-16 个字符，建议英文、数字、下划线）："),
        QLineEdit::Normal, QStringLiteral("Steve"), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    QMetaObject::invokeMethod(worker_, "addOffline", Qt::QueuedConnection,
                              Q_ARG(QString, name.trimmed()));
    accStatus_->setText(QStringLiteral("正在创建离线账号…"));
}

void MainWindow::onSkinLogin() {
    bool ok = false;
    QString server = QInputDialog::getText(this, QStringLiteral("第三方皮肤站"),
        QStringLiteral("皮肤站 API 地址（LittleSkin 就是下面这个，回车即可）："),
        QLineEdit::Normal, toQ(rb::LittleSkinApiRoot()), &ok);
    if (!ok) return;
    server = server.trimmed().isEmpty() ? toQ(rb::LittleSkinApiRoot()) : server.trimmed();

    QString user = QInputDialog::getText(this, QStringLiteral("登录"),
        QStringLiteral("用户名 / 邮箱："), QLineEdit::Normal, QString(), &ok);
    if (!ok) return;
    QString pass = QInputDialog::getText(this, QStringLiteral("登录"),
        QStringLiteral("密码："), QLineEdit::Normal, QString(), &ok);
    if (!ok) return;

    QMetaObject::invokeMethod(worker_, "skinLogin", Qt::QueuedConnection,
        Q_ARG(QString, server), Q_ARG(QString, user.trimmed()), Q_ARG(QString, pass));
    accStatus_->setText(QStringLiteral("正在向皮肤站登录…"));
}

void MainWindow::onSetDefaultAccount() {
    QString id = selectedAccountId();
    if (id.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("RockBox"),
                                 QStringLiteral("请先在列表里选中一个账号。"));
        return;
    }
    std::wstring err;
    if (!rb::SetDefaultAccountId(id.toStdWString(), err)) {
        QMessageBox::warning(this, QStringLiteral("RockBox"), toQ(err));
        return;
    }
    refreshAccounts();
}

void MainWindow::onDeleteAccount() {
    QString id = selectedAccountId();
    if (id.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("RockBox"),
                                 QStringLiteral("请先在列表里选中一个账号。"));
        return;
    }
    QListWidgetItem* it = accountList_->currentItem();
    QString name = it ? it->text().section(QStringLiteral(" · "), 0, 0) : QString();
    auto ans = QMessageBox::question(this, QStringLiteral("删除账号"),
        QStringLiteral("确定删除账号【") + name + QStringLiteral("】吗？\n\n只删本地记录，不会注销皮肤站上的账号。"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ans != QMessageBox::Yes) return;

    std::wstring err;
    if (!rb::RemoveAccount(id.toStdWString(), err)) {
        QMessageBox::warning(this, QStringLiteral("RockBox"), toQ(err));
        return;
    }
    refreshAccounts();
}

void MainWindow::onMsLogin() {
    if (msBusy_) {
        QMessageBox::information(this, QStringLiteral("RockBox"),
                                 QStringLiteral("微软登录已经在进行中，稍等一下。"));
        return;
    }
    QString clientId = msClientEdit_->text().trimmed();
    if (clientId.isEmpty()) clientId = toQ(cfg_->msClientId);
    if (clientId.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("RockBox"),
            QStringLiteral("还没有填微软登录的 client ID。\n\n可先到「设置」页填入；没有的话用离线账号或皮肤站登录也能正常玩。"));
        tabs_->setCurrentIndex(3);
        return;
    }
    msBusy_ = true;
    accStatus_->setText(QStringLiteral("正在申请微软登录代码…"));
    QMetaObject::invokeMethod(worker_, "msLogin", Qt::QueuedConnection,
                              Q_ARG(QString, clientId));
}

void MainWindow::onOfflineReady() {
    std::lock_guard<std::mutex> lk(state_.mtx);
    if (!state_.ok) {
        accStatus_->setText(QStringLiteral("创建失败"));
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("创建离线账号失败：") + toQ(state_.err));
        return;
    }
    rb::Account acc = state_.acc;
    refreshAccounts();
    accStatus_->setText(QStringLiteral("离线账号已创建：") + toQ(acc.name));
    QMessageBox::information(this, QStringLiteral("RockBox"),
        QStringLiteral("离线账号已创建：\n") + toQ(acc.name) +
        QStringLiteral("\nUUID：") + toQ(acc.uuid) +
        QStringLiteral("\n\n离线 UUID 和单机/离线服务器用的算法一致，联机能对上号。"));
}

void MainWindow::onSkinReady() {
    std::lock_guard<std::mutex> lk(state_.mtx);
    if (!state_.ok) {
        accStatus_->setText(QStringLiteral("登录失败"));
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("登录失败：\n") + toQ(state_.err));
        return;
    }
    rb::Account acc = state_.acc;
    refreshAccounts();
    accStatus_->setText(QStringLiteral("登录成功：") + toQ(acc.name));
    QMessageBox::information(this, QStringLiteral("RockBox"),
        QStringLiteral("登录成功：") + toQ(acc.name) + QStringLiteral("\nUUID：") + toQ(acc.uuid) +
        QStringLiteral("\n皮肤站：") + toQ(state_.note) +
        QStringLiteral("\n\n启动时会自动加 authlib-injector，皮肤和披风会生效。"));
}

void MainWindow::onMsCodeReady(const QString& uri, const QString& code) {
    accStatus_->setText(QStringLiteral("等待微软授权：打开 ") + uri +
                        QStringLiteral(" → 输入代码 ") + code);
    QApplication::clipboard()->setText(code);
    QDesktopServices::openUrl(QUrl(uri));
}

void MainWindow::onMsReady() {
    msBusy_ = false;
    std::lock_guard<std::mutex> lk(state_.mtx);
    if (!state_.ok) {
        accStatus_->setText(QStringLiteral("微软登录失败，可以再点一次「微软登录」"));
        QMessageBox::warning(this, QStringLiteral("RockBox"),
                             QStringLiteral("微软登录失败：\n") + toQ(state_.err));
        return;
    }
    rb::Account acc = state_.acc;
    refreshAccounts();
    QMessageBox::information(this, QStringLiteral("RockBox"),
        QStringLiteral("微软账号登录成功：") + toQ(acc.name) +
        QStringLiteral("\nUUID：") + toQ(acc.uuid) +
        QStringLiteral("\n\n启动时会用正版身份（官方皮肤）；令牌已保存，下次启动自动续期。"));
}

void MainWindow::applyTheme(const QString& theme) {
    bool dark = (theme == QStringLiteral("dark"));

    QString bg, card, elev, line, text, sub, accent, accentText,
            soft, softEdge, hover, pressed;
    if (dark) {
        bg        = QStringLiteral("#14151A");
        card      = QStringLiteral("#1B1D23");
        elev      = QStringLiteral("#23262E");
        line      = QStringLiteral("#31353F");
        text      = QStringLiteral("#E9EAF0");
        sub       = QStringLiteral("#8B93A1");
        accent    = QStringLiteral("#F0A43C");
        accentText= QStringLiteral("#201705");
        soft      = QStringLiteral("#342810");
        softEdge  = QStringLiteral("#604A1E");
        hover     = QStringLiteral("#F7B254");
        pressed   = QStringLiteral("#D38A2A");
    } else {
        bg        = QStringLiteral("#EEF0F4");
        card      = QStringLiteral("#FFFFFF");
        elev      = QStringLiteral("#F7F8FB");
        line      = QStringLiteral("#DBDEE6");
        text      = QStringLiteral("#1B1D23");
        sub       = QStringLiteral("#68707E");
        accent    = QStringLiteral("#F0A43C");
        accentText= QStringLiteral("#FFFFFF");
        soft      = QStringLiteral("#FCEFD8");
        softEdge  = QStringLiteral("#EED6B0");
        hover     = QStringLiteral("#F7B254");
        pressed   = QStringLiteral("#D38A2A");
    }

    QPalette pal;
    pal.setColor(QPalette::Window, QColor(bg));
    pal.setColor(QPalette::WindowText, QColor(text));
    pal.setColor(QPalette::Base, QColor(card));
    pal.setColor(QPalette::AlternateBase, QColor(elev));
    pal.setColor(QPalette::Text, QColor(text));
    pal.setColor(QPalette::Button, QColor(elev));
    pal.setColor(QPalette::ButtonText, QColor(text));
    pal.setColor(QPalette::Highlight, QColor(accent));
    pal.setColor(QPalette::HighlightedText, QColor(accentText));
    QApplication::setPalette(pal);

    QString qss = themeStyleSheet(theme);
    qApp->setStyleSheet(qss);
}

QString MainWindow::themeStyleSheet(const QString& theme) const {
    bool dark = (theme == QStringLiteral("dark"));
    QString bg, card, elev, line, text, sub, accent, accentText,
            soft, softEdge, hover, pressed;
    if (dark) {
        bg = "#14151A"; card = "#1B1D23"; elev = "#23262E"; line = "#31353F";
        text = "#E9EAF0"; sub = "#8B93A1"; accent = "#F0A43C";
        accentText = "#201705"; soft = "#342810"; softEdge = "#604A1E";
        hover = "#F7B254"; pressed = "#D38A2A";
    } else {
        bg = "#EEF0F4"; card = "#FFFFFF"; elev = "#F7F8FB"; line = "#DBDEE6";
        text = "#1B1D23"; sub = "#68707E"; accent = "#F0A43C";
        accentText = "#FFFFFF"; soft = "#FCEFD8"; softEdge = "#EED6B0";
        hover = "#F7B254"; pressed = "#D38A2A";
    }

    return QStringLiteral(R"(
        QWidget { color: %text%; }
        QMainWindow, QWidget#central { background: %bg%; }

        QPushButton {
            background: %elev%;
            color: %text%;
            border: 1px solid %line%;
            border-radius: 8px;
            padding: 6px 14px;
            min-height: 20px;
        }
        QPushButton:hover { background: %hover%; border-color: %accent%; }
        QPushButton:pressed { background: %pressed%; }
        QPushButton#primary {
            background: %accent%;
            color: %accentText%;
            border: 1px solid %accent%;
            font-weight: 600;
        }
        QPushButton#primary:hover { background: %hover%; color: %accentText%; }
        QPushButton#primary:pressed { background: %pressed%; }

        QLineEdit, QComboBox {
            background: %card%;
            color: %text%;
            border: 1px solid %line%;
            border-radius: 8px;
            padding: 5px 8px;
            min-height: 20px;
        }
        QLineEdit:focus, QComboBox:focus { border: 1px solid %accent%; }
        QComboBox::drop-down { border: none; width: 20px; }
        QComboBox QAbstractItemView {
            background: %card%; color: %text%;
            border: 1px solid %line%; border-radius: 8px;
            selection-background-color: %soft%; selection-color: %accent%;
        }

        QListWidget {
            background: %card%;
            color: %text%;
            border: 1px solid %line%;
            border-radius: 10px;
            padding: 4px;
            outline: none;
        }
        QListWidget::item { padding: 7px 8px; border-radius: 8px; }
        QListWidget::item:hover { background: %elev%; }
        QListWidget::item:selected { background: %accent%; color: %accentText%; }

        QTabWidget::pane {
            background: %card%;
            border: 1px solid %line%;
            border-radius: 12px;
            top: -1px;
        }
        QTabBar::tab {
            background: %elev%;
            color: %sub%;
            border: 1px solid %line%;
            border-radius: 11px;
            padding: 6px 16px;
            margin-right: 4px;
        }
        QTabBar::tab:selected {
            background: %soft%;
            color: %accent%;
            border: 1px solid %accent%;
        }

        QProgressBar {
            background: %elev%;
            border: 1px solid %line%;
            border-radius: 6px;
            text-align: center;
            height: 16px;
            color: %text%;
        }
        QProgressBar::chunk { background: %accent%; border-radius: 6px; }

        QLabel#sub { color: %sub%; }
    )")
        .replace("%bg%", bg).replace("%card%", card).replace("%elev%", elev)
        .replace("%line%", line).replace("%text%", text).replace("%sub%", sub)
        .replace("%accent%", accent).replace("%accentText%", accentText)
        .replace("%soft%", soft).replace("%softEdge%", softEdge)
        .replace("%hover%", hover).replace("%pressed%", pressed);
}

} // namespace RockBox
