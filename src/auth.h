// RockBox Launcher｜岩匣启动器 —— 账号模块
//   离线账号：本地生成标准离线 UUID，不联网
//   第三方皮肤站（LittleSkin 等）：走 Yggdrasil 协议登录，启动时注入 authlib-injector
#pragma once
#ifdef _WIN32
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <functional>
#include <string>
#include <vector>

namespace rb {

// ============================================================
// 账号数据
// ============================================================
enum class AccountType {
    Offline = 0,    // 离线账号
    Authlib = 1,    // 第三方皮肤站（Yggdrasil / LittleSkin）
    Microsoft = 2,  // 微软正版（OAuth 设备码）
};

struct Account {
    std::wstring id;          // 内部唯一 id，形如 acc_1759xxxx_1
    AccountType  type = AccountType::Offline;
    std::wstring name;        // 玩家名（登录后以服务端返回的为准）
    std::wstring uuid;        // 带横线的 36 位 UUID，小写
    std::wstring authserver;  // 第三方 API 根，如 https://littleskin.cn/api/yggdrasil
    std::wstring accessToken; // Yggdrasil 令牌（离线账号为空）
    std::wstring clientToken; // 客户端令牌，本地生成，用于 refresh/validate
    std::wstring refreshToken;// 微软账号的 refresh_token（离线/皮肤站为空）
    std::wstring note;        // 备注（比如皮肤站名字、登录时间）
};

std::wstring AccountTypeText(AccountType t);  // L"离线" / L"第三方皮肤"
std::wstring NewAccountId();

// ============================================================
// 存储：rb-data/accounts.ini（带 [section] 的 ini）
//   [general]
//   default=acc_xxx
//   [acc_xxx]
//   type=offline|authlib
//   ...
// ============================================================
std::wstring AccountsIniPath();

std::vector<Account> LoadAccounts();
bool SaveAccounts(const std::vector<Account>& list, std::wstring& err);

bool AddAccount(const Account& acc, std::wstring& err);
bool UpdateAccount(const Account& acc, std::wstring& err);
bool RemoveAccount(const std::wstring& id, std::wstring& err);

bool FindAccount(const std::wstring& id, Account& out);
std::wstring DefaultAccountId();
bool SetDefaultAccountId(const std::wstring& id, std::wstring& err);
bool GetDefaultAccount(Account& out);   // 没有默认账号时返回 false

// ============================================================
// 离线账号
// ============================================================
// 按 Java 的 UUID.nameUUIDFromBytes("OfflinePlayer:" + name) 规则算 UUID v3
// 这也是 MC 服务端离线模式使用的同一个算法，所以联机能对上号
std::wstring OfflineUuid(const std::wstring& playerName);

// 生成一个可直接保存的离线账号（name 非法时返回 err）
bool MakeOfflineAccount(const std::wstring& name, Account& out, std::wstring& err);

// ============================================================
// Yggdrasil（第三方皮肤站，如 LittleSkin）
// ============================================================
std::wstring LittleSkinApiRoot();   // https://littleskin.cn/api/yggdrasil

struct AuthResult {
    bool ok = false;          // 业务是否成功
    int  status = 0;          // HTTP 状态码
    std::wstring errorCode;   // 服务端 error 字段，如 ForbiddenOperationException
    std::wstring errorMsg;    // 已翻译成中文的说明，可直接弹给用户
    Account account;          // 成功时填好 name/uuid/token
};

// 账号密码登录
AuthResult AuthlibLogin(const std::wstring& apiRoot,
                        const std::wstring& username,
                        const std::wstring& password);

// 用已有 accessToken 续期（令牌过期时用，避免让用户重新输密码）
AuthResult AuthlibRefresh(Account acc);

// 校验令牌是否仍然有效（204 = 有效）
bool AuthlibValidate(const Account& acc, int* status);

// 让令牌失效（退出登录时调用）
bool AuthlibInvalidate(Account& acc);

// 读服务端名字（LittleSkin → "LittleSkin"），用来在 UI 上确认连的是哪个站
bool AuthlibFetchServerName(const std::wstring& apiRoot, std::wstring& serverName);

// 解析函数单独暴露，便于单测和复用
bool AuthlibParseLoginResponse(const std::string& json, Account& out,
                               std::wstring& errorCode, std::wstring& errorMsg);
bool AuthlibParseMetaServerName(const std::string& json, std::wstring& serverName);

// ============================================================
// 微软正版登录（OAuth 2.0 设备码流程）
//   1) 申请 device_code，UI 显示 8 位代码，用户在 microsoft.com/link 输入
//   2) 轮询 token 端点拿微软 access_token / refresh_token
//   3) Xbox Live(user.auth) → XSTS(xsts.auth)
//   4) Minecraft(login_with_xbox) → profile 拿正版名与 UUID
// client ID 用「全局设置」里用户自己的 Azure 应用，不内置别人的
// ============================================================
struct MsDeviceCode {
    std::wstring deviceCode;        // 轮询用（不要给用户看）
    std::wstring userCode;          // 8 位代码，给用户输入
    std::wstring verificationUri;   // https://www.microsoft.com/link
    int expiresIn = 900;            // 代码有效期（秒）
    int interval  = 5;              // 建议轮询间隔（秒）
};

// 申请设备码；返回 false 是网络/参数错误
bool MsStartDeviceCode(const std::wstring& clientId, MsDeviceCode& out, std::wstring& err);

enum class MsPollResult {
    Pending,    // 用户还没在网页上确认
    SlowDown,   // 轮询太快，服务端要求放慢
    Success,    // 拿到令牌
    Declined,   // 用户拒绝授权
    Expired,    // 代码过期
    Failed,     // 其他错误，说明在 err
};

// 轮询一次；成功时填好微软 access_token 与 refresh_token
MsPollResult MsPollDeviceToken(const std::wstring& clientId,
                               const std::wstring& deviceCode,
                               std::wstring& msAccessToken,
                               std::wstring& msRefreshToken,
                               std::wstring& err);

// 用 refresh_token 换新的微软 access_token（启动前自动续期用）
bool MsRefreshAccessToken(const std::wstring& clientId,
                          const std::wstring& refreshToken,
                          std::wstring& msAccessToken,
                          std::wstring& msRefreshToken,
                          std::wstring& err);

// 微软令牌 → Xbox Live → XSTS → Minecraft，填进 out（name/uuid/accessToken）
bool MsExchangeForMinecraft(const std::wstring& msAccessToken,
                            Account& out, std::wstring& err);

// 完整登录：先拿设备码交给 onCode 展示，再轮询直到成功/失败
//   onCode  在线程里被调用，负责把代码显示到界面上
//   canceled 每轮询前查一下，返回 true 表示用户放弃
bool MicrosoftLogin(const std::wstring& clientId,
                    const std::function<void(const MsDeviceCode&)>& onCode,
                    bool (*canceled)(),
                    Account& out, std::wstring& err);

// 启动前确保微软账号的 Minecraft 令牌是新的（不弹窗，失败只返回 false）
bool MicrosoftEnsureFresh(Account& acc, const std::wstring& clientId, std::wstring& err);

// ============================================================
// authlib-injector
//   第三方皮肤需要它把游戏内的鉴权/皮肤请求重定向到对应皮肤站
//   放在 rb-data/lib/authlib-injector.jar，自动下载 + sha256 校验
// ============================================================
std::wstring AuthLibDir();
std::wstring AuthlibInjectorJarPath();
std::wstring AuthlibInjectorVersion();

// forceUpdate=true 时忽略本地版本强制拉最新
bool EnsureAuthlibInjector(bool forceUpdate, std::wstring& err);

// 生成 -javaagent:"jar"=<apiRoot>；账号不是第三方或 jar 不存在时返回空串
std::wstring BuildJavaAgentArg(const Account& acc);

// ============================================================
// 启动参数
// ============================================================
struct AuthLaunchArgs {
    std::vector<std::wstring> jvm;   // 放在 -cp 之前
    std::vector<std::wstring> game;  // 放在 mainClass 之后
};

// 离线：--accessToken 0 --userType legacy
// 第三方：--accessToken <token> --userType mojang + -javaagent
AuthLaunchArgs BuildAuthLaunchArgs(const Account& acc);

} // namespace rb
