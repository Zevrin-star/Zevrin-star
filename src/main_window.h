// RockBox Launcher —— Qt 6 Widgets 主窗口
// 三个页签：实例 / 下载中心 / 设置。
// 网络与安装都放到后台线程（Worker）跑，主线程只负责填界面；结果写进共享状态，
// 通过信号通知主线程读取，避免在跨线程信号里注册自定义 metatype。
#pragma once
#include <QMainWindow>
#include <mutex>
#include <string>
#include <vector>

class QThread;
class QWidget;
class QComboBox;
class QListWidget;
class QPushButton;
class QLabel;
class QLineEdit;
class QProgressBar;
class QTabWidget;

#include "core.h"
#include "net.h"
#include "modrinth.h"
#include "mc_install.h"
#include "auth.h"

namespace RockBox {

// 后台线程与主线程之间共享的结果（写都在 Worker 线程，读在主线程）
struct NetState {
    std::mutex mtx;

    bool ok = false;
    std::wstring err;

    // 版本清单
    std::string body;
    std::wstring usedName;
    std::wstring usedBase;
    std::vector<rb::VersionEntry> versions;

    // Modrinth 搜索
    std::vector<rb::ModHit> hits;

    // 版本安装结果
    rb::InstallReport rep;
    std::wstring finalId;

    // 模组 / 整合包安装结果
    int kind = 0;               // 1 文件(模组/资源包/光影)  2 整合包
    std::wstring detail;
    std::wstring inst;
    std::wstring subDir;

    // 账号登录结果
    rb::Account acc;
    std::wstring note;
};

class Worker : public QObject {
    Q_OBJECT
public:
    explicit Worker(NetState* st, QObject* parent = nullptr);

public slots:
    void fetchManifest(const QString& mirrorId);
    void searchMods(const QString& query, const QString& type,
                    const QString& ver, const QString& loader);
    void installVersion(const QString& versionId, int loaderIdx, const QString& javaExe);
    void installMod(int kind, const QString& projectId, const QString& inst,
                    const QString& ver, const QString& loader,
                    const QString& subDir);
    void addOffline(const QString& name);
    void skinLogin(const QString& server, const QString& user, const QString& pass);
    void msLogin(const QString& clientId);

signals:
    void manifestReady();
    void searchReady();
    void versionReady();
    void modReady();
    void offlineReady();
    void skinReady();
    void msCodeReady(const QString& uri, const QString& code);
    void msReady();
    void progress(int pct, const QString& note);

private:
    NetState* st_;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void refreshInstances();
    void launchSelected();
    void onCategoryChanged(int idx);
    void onFetchVersions();
    void onSearch();
    void onInstall();
    void onNewInstance();
    void onSaveSettings();
    void onBrowseJava();
    void onMirrorChanged(int idx);
    void refreshAccounts();
    void onNewOffline();
    void onSkinLogin();
    void onSetDefaultAccount();
    void onDeleteAccount();
    void onMsLogin();

    // 后台线程完成回调
    void onManifestReady();
    void onSearchReady();
    void onVersionReady();
    void onModReady();
    void onOfflineReady();
    void onSkinReady();
    void onMsCodeReady(const QString& uri, const QString& code);
    void onMsReady();

private:
    void buildUi();
    void buildInstancesPage();
    void buildDownloadPage();
    void buildSettingsPage();
    void buildAccountPage();
    void refreshInstanceCombo();
    QString instanceText(const rb::Instance& inst) const;
    QString selectedAccountId() const;
    QString loaderIdAt(int idx) const;   // 模组搜索用的 Modrinth 加载器 id
    void applyTheme(const QString& theme);
    QString themeStyleSheet(const QString& theme) const;

    rb::Config* cfg_ = nullptr;
    NetState    state_;

    QThread* workerThread_ = nullptr;
    Worker*  worker_      = nullptr;
    QTabWidget* tabs_    = nullptr;

    // 实例页
    QListWidget* instanceList_ = nullptr;
    QPushButton* btnRefresh_   = nullptr;
    QPushButton* btnLaunch_    = nullptr;
    QPushButton* btnNewInst_  = nullptr;
    QLabel*      statusLabel_ = nullptr;

    // 下载中心
    QComboBox*   dlCategory_  = nullptr;
    QComboBox*   mirrorBox_    = nullptr;
    QComboBox*   instCombo_   = nullptr;
    QComboBox*   loaderBox_   = nullptr;
    QLineEdit*   searchBox_   = nullptr;
    QLineEdit*   verBox_      = nullptr;
    QListWidget* resultList_  = nullptr;
    QPushButton* btnSearch_   = nullptr;
    QPushButton* btnInstall_  = nullptr;
    QProgressBar* progress_   = nullptr;
    QLabel*      dlStatus_    = nullptr;

    // 账号页
    QListWidget* accountList_ = nullptr;
    QPushButton* btnOff_      = nullptr;
    QPushButton* btnSkin_      = nullptr;
    QPushButton* btnDefault_   = nullptr;
    QPushButton* btnDel_       = nullptr;
    QPushButton* btnMs_       = nullptr;
    QLabel*      accStatus_    = nullptr;
    bool         msBusy_       = false;

    // 设置页
    QLineEdit* javaEdit_   = nullptr;
    QLineEdit* jvmEdit_    = nullptr;
    QComboBox* langBox_    = nullptr;
    QComboBox* themeBox_   = nullptr;
    QLineEdit* msClientEdit_ = nullptr;
};

} // namespace RockBox
