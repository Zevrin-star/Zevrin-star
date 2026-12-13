# RockBox Launcher｜岩匣启动器

> 轻匣纳诸版，国内速下载
> Light box, fast download & isolated instances

用 **C++17 + Win32 API** 写的 Minecraft 第三方启动器原型。
真正的单文件便携：只有约 350 KB，不依赖 .NET / Java / Electron / Qt，双击就能开。

![实例首页](docs/screenshot-home.png)

---

## ✨ 当前已经能用的功能（v0.1）

### 1. 便携（真·单文件）
- 只有一个 `RockBox.exe`，没有任何第三方 DLL（只依赖 Windows 自带的 comctl32 / winhttp / user32 等）
- 所有数据放在 exe 旁边的 `rb-data/`：
  ```
  RockBox.exe
  └── rb-data/
      ├── config.ini       全局配置
      ├── instances/       每个实例一个文件夹
      ├── versions/        版本文件缓存
      └── cache/           下载临时文件
  ```
- 把整个文件夹拷到 U 盘、换电脑，实例和存档一起带走
- 不写注册表、不开机自启、不联网上报；删掉 exe 就等于卸载

### 2. 多实例隔离
- 新建实例自动生成 `mods / config / saves / resourcepacks / shaderpacks / logs` 六个子目录
- 每个实例一套完全独立的目录，模组、存档、配置互不污染
- 支持：新建、复制（整目录递归拷贝）、删除、打开目录、刷新
- 实例名有校验：不能为空、不能含 `\ / : * ? " < > |`、不超过 48 字

### 3. 国内镜像加速
- 内置 BMCLAPI 国内镜像 + Mojang 官方源，可切换
- 真实调用 WinHTTP 拉取**版本清单**（当前 922 个版本，含 26.3 / 26.4-snapshot）
- 下载走 `.part` 临时文件 + `Range` 请求，**支持断点续传**，进度条实时显示 MB
- 自动跟随 302 重定向（镜像站会跳到 CDN）
- 下载目录可 `.part` 续传，失败不会把半个文件当成品

### 4. 其他
- Java 路径、JVM 参数可配置并持久化
- 一键清理缓存
- 界面四页：实例首页 / 下载中心（原版·模组·整合包）/ 全局设置 / 账号
- 自动挑中文字体（微软雅黑 UI → 黑体 → 宋体 → Noto），英文版 Windows 也不会变方块
- 高 DPI 适配，Windows 10/11 原生控件外观（comctl32 v6）

![全局设置](docs/screenshot-settings.png)

---

## 🔑 账号模块（v0.2 第 5 块，代码已完成并自测）

`src/auth.h` + `src/auth.cpp`，约 700 行，仍然只用 Windows 自带库（advapi32 的 MD5 / SHA256 / 随机数），
**没有引入 OpenSSL、没有引第三方 JSON 库**。

### 离线账号
- 玩家名 → UUID 用和 Java 版完全相同的算法：
  `UUID.nameUUIDFromBytes(("OfflinePlayer:" + name).getBytes(UTF_8))`，
  即 MD5 后把 version 改成 3、variant 改成 IETF(10)
- 实测基准值（Java `UUID.nameUUIDFromBytes` 算出来的标准值）逐个对齐：

  | 玩家名 | UUID |
  | --- | --- |
  | Player | `a01e3843-e521-3998-958a-f459800e4d11` |
  | RockBoxPlayer | `1dec68a2-1a4d-3bd6-a2a1-68fd86677cce` |
  | Steve | `5627dd98-e6be-3c21-b8a8-e92344183641` |
  | Notch | `b50ad385-829d-3141-a216-7e7d7539ba7f` |

- 启动参数：`--accessToken 0`、`--userType legacy`
- 名字校验：不能为空、不能带空格/引号、最长 16 字

### LittleSkin（Yggdrasil 协议）
接口根 `https://littleskin.cn/api/yggdrasil`，走标准三件套：

| 动作 | 请求 | 成功判定 |
| --- | --- | --- |
| 登录 | `POST /authserver/authenticate` | 返回 `accessToken` + `selectedProfile.id/name` |
| 续期 | `POST /authserver/refresh` | 同上，保留本地 id / 备注 |
| 校验 | `POST /authserver/validate` | HTTP 204 |
| 登出 | `POST /authserver/invalidate` | HTTP 204，并清掉本地 token |

- 请求体按规范带 `agent: {name:"Minecraft", version:1}`、`clientToken`（一次生成，请求和本地共用）
- UUID 统一成 8-4-4-4-12；服务器返回的 32 位无横线格式会被补上横线
- 错误码翻成人话：`ForbiddenOperationException` → 「用户名或密码错误，或该账号不存在（有的皮肤站要求先用邮箱登录 / 先验证邮箱）」；
  429 → 请求过于频繁；400 → 参数有误（附服务器原文）；5xx → 皮肤站服务器异常
- 实测负向：用不存在的账号登录 → HTTP 403 + `ForbiddenOperationException`，被正确识别
- 实测元数据：`GET /api/yggdrasil` → `meta.serverName = "LittleSkin"`，可用来显示"当前接的是哪个皮肤站"

### authlib-injector 自动下载 + SHA256 校验
- 清单先试 BMCLAPI 国内镜像，失败再用官方 `authlib-injector.yushi.moe`
- 本地缓存在 `rb-data/lib/authlib-injector.jar`，旁边 `authlib-injector.version` 记着 `版本号 + sha256`
- **每次用到都先校验本地 jar 的 sha256**：对得上就不联网；对不上（文件损坏 / 被改）就重新下载
- 实测：清单 `1.2.8` / 349,681 字节 / sha256 `9c7f4343…7b10`，下载后本地算出的哈希与清单**逐字符一致**
- 实测修复：把 jar 截断成 100,000 字节再跑，能自动重新下载回完整 349,681 字节并校验通过
- 哈希不符时直接删文件报错，不会拿半个坏 jar 去启动游戏

### 启动参数拼装
第三方账号（有 token）：
```
jvm : -javaagent:"…\rb-data\lib\authlib-injector.jar"=https://littleskin.cn/api/yggdrasil
      -Dauthlibinjector.side=client
game: --username <名> --uuid <uuid> --accessToken <token> --userType mojang --userProperties {}
```
离线账号：`--accessToken 0` + `--userType legacy`，不加 `-javaagent`。
jar 不存在时**不会**生成 `-javaagent`（避免 JVM 因为找不到 jar 直接崩）。

### 账号文件
`rb-data/accounts.ini`（明文，和 config.ini 一样可手改）：
```ini
[general]
default=acc_123456789

[acc_123456789]
type=authlib
name=LittleSkinUser
uuid=069a79f4-44e9-4726-a5be-fca90e38aaf5
authserver=https://littleskin.cn/api/yggdrasil
accessToken=...
clientToken=...
note=我的皮肤站号
```
- `type` 只有 `offline` / `authlib` 两种
- 默认账号被删掉时，自动指向剩下的第一个
- token 里带引号、反斜杠也不会把 ini 写坏（有转义/按行解析测试）

### 自测程序
`tests/auth_selftest.cpp` → 编出 `auth_selftest.exe`，**离线 58 项 + 联网 10 项，共 68 项全过**：

```bash
auth_selftest.exe          # 只跑离线逻辑，不联网
auth_selftest.exe --net    # 额外真请求 LittleSkin + 真下载 injector
```

覆盖：UUID 基准值、名字校验、账号增删改查与默认账号、真实 403 响应解析、正常响应解析、
元数据解析、空响应/垃圾响应不崩、启动参数下标与内容、injector 参数格式、联网全套。

### 顺带修的网络问题
WinHTTP 默认不读 IE/系统的代理设置，国内用户开 Clash 时容易直接 12007（域名解析失败）。
现在网络层会自己找代理：**环境变量 `HTTPS_PROXY` / `HTTP_PROXY` 优先，其次读系统「Internet 选项」的代理**，
带用户名密码的 `http://user:pass@host:port` 也能用。本机实测就是靠这个从 12007 变成正常访问的。

### 账号页（v0.2 已接进界面）

第四个标签页「账号」：ListView 列出 **玩家名 / 类型 / 认证服务器 / 是否默认**，右侧五个按钮：

| 按钮 | 行为 |
| --- | --- |
| 新建离线账号 | 输入玩家名，按 `OfflinePlayer:<name>` 算标准离线 UUID，写进 `accounts.ini` |
| 微软登录 | OAuth 设备码流程：显示 8 位代码 → 浏览器输码 → 自动换到 Minecraft 令牌（见下节） |
| 登录皮肤站 | 依次填「API 地址（默认 LittleSkin）/ 用户名 / 密码（密码框带掩码）」→ 调 Yggdrasil authenticate → 存令牌 |
| 设为默认 | 改 `[general] default=`，列表里「默认」列立刻变成「是」 |
| 删除账号 | 只删本地记录（不注销皮肤站账号），删完自动重选默认 |

启动流程里已经接上**静默续期**：默认账号是第三方账号时，先 `validate`，返回 204 就直接用；
过期则 `refresh`，成功就写回新令牌；refresh 也失败才弹窗问「要不要用离线身份启动」。

### 微软正版登录（v0.4.0 起，实验性）

微软账号不能像皮肤站那样直接收密码，官方只允许走 **OAuth 2.0 设备码流程**：

```
1) POST /consumers/oauth2/v2.0/devicecode      → 拿到 8 位 user_code（有效期 15 分钟）
2) 用户在 https://www.microsoft.com/link 输码授权
3) 轮询 POST /consumers/oauth2/v2.0/token      → 微软 access_token + refresh_token
4) POST user.auth.xboxlive.com/user/authenticate  → Xbox Live token + uhs
5) POST xsts.auth.xboxlive.com/xsts/authorize     → XSTS token
6) POST api.minecraftservices.com/authentication/login_with_xbox
7) GET  api.minecraftservices.com/minecraft/profile → 正版玩家名 + UUID
```

界面上的操作：

1. 「全局设置」填 **微软 client ID**，点「保存设置」；
   该应用必须在「身份验证」里打开「允许公共客户端流」，否则设备码流程会被拒（`AADSTS700016` / `unauthorized_client`）；
2. 「账号」页点「微软登录」→ 程序自动打开 `microsoft.com/link`，把状态行里的 8 位代码敲进去；
3. 授权完成后程序自动往下走，成功弹出玩家名与 UUID，账号列表里类型显示「微软正版」；
4. 之后每次「启动游戏」前，会用存下来的 `refresh_token` 静默换新令牌；换不动才弹窗问要不要用离线身份启动。

#### client ID 为什么现在基本拿不到（2025–2026 现状）

代码是通的，真正的门槛在「去哪注册这个应用」。三条都被堵住：

| 事实 | 依据 |
| --- | --- |
| 个人微软账号（@outlook / @hotmail 这类）**没有 Entra 租户**，门户里点「新注册」只会弹「在目录外部创建应用程序的功能已被弃用」 | 2025 年起生效；租户 ID 会是系统租户 `f8cdef31-…`（Microsoft Services），无法管理 |
| 建租户要么验信用卡（Azure 免费账户），要么 M365 开发人员计划（近年大量个人开发者被判「不符合」拿不到沙箱），Power Apps 的「创建免费 Entra 账户」流程对个人账号同样报「账户不在租户中」 | 官方问答区 2025–2026 多例同款死路 |
| 就算注册成功，**新应用还要过 Minecraft AppID 审核**（`aka.ms/mce-reviewappid`）才能调 `login_with_xbox`，否则 403；2026 年多个独立启动器提交三次被拒，有一个被 Mojang 直接封 ID | minecraft-launcher-lib 文档 + 官方问答区 |

PCL / HMCL / Prism 之所以开箱即用，是因为它们的 client ID 属于**审核规则之前注册的老应用**，
「在这项变更之前创建的应用继续可用、无需审核」——这是时代差，不是实现方式上的差别。

因此本启动器把微软登录定位为**实验性选项**：手上已有可用 client ID 就填，填了就能登录；
没有就继续用离线账号 / LittleSkin，不影响单机、私服、皮肤。

v0.4.2 起，「全局设置」的 client ID 那一行多了一个「填入公开 ID」按钮：点一下会填入
`c36a9fb6-4f2a-41ff-90bd-ae7cc92031eb`——**Prism Launcher（原 PolyMC）在 2023 年审核规则之前注册的应用 ID**，
它公开写在 Prism 的 `CMakeLists.txt`（`Launcher_MSA_CLIENT_ID`）里，不少第三方启动器也是直接用它，
所以那些「能登录」的启动器多数并不是自己申请成功，而是复用了同一个老应用。这不是你的应用，
哪天它被 Mojang 封掉，所有用它的启动器会一起登录失败；只做成按钮、不做成写死的默认值，就是为了让这件事可见、可换。

代码里的实现要点：

- `rb::MsStartDeviceCode` / `MsPollDeviceToken` / `MsRefreshAccessToken` / `MsExchangeForMinecraft` / `MicrosoftLogin`；
- 账号存储多了 `type=microsoft` 与 `refreshToken=` 两个字段，令牌只落在本地 `rb-data/accounts.ini`；
- 启动参数与皮肤站账号同形（`--userType mojang`），但**不加** authlib-injector，用的是官方皮肤；
- XSTS 常见错码翻成人话：`2148916233`（没开 Xbox 账户）、`2148916235`（地区不支持）、
  `2148916238`（未成年需加入家庭组）、`2148916236/37`（需成人验证）。

### 界面字号（v0.4.3）

界面字体从 `-14`（约 14px）放大到 `-16`（约 16px），仍然用 `Microsoft YaHei UI`，
所有控件走同一个 `g_font`，所以列表、按钮、标签一起变大。

顺手把几处会随字号变窄的硬编码宽度换成按字体实测：

- 标签高度 20 → 22px（16px 字的中文行高约 21px，20px 会压到字脚）；
- 「下载内容：」「镜像源：」标签宽度、内容类型下拉框宽度由 `GetTextExtentPoint32W` 量出来；
- 「全局设置」左侧标签列宽也改成实测（取 `Java 路径` / `微软 client ID` / `JVM 参数` 三者最大值 + 10）。

### v0.4.4：修掉 Xbox Live / XSTS 请求体被拼坏的问题

v0.4.0–v0.4.3 的「微软登录」在拿到微软令牌之后必然失败：`user/auth` 与 `xsts/authorize` 的 JSON
请求体在早前一次改动里被重复粘贴成了非合法 JSON（`Properties` 后面又接了一份 `RpsTicket`/`SiteName`，
`RpsTicket` 值少了收尾引号），两个端点都直接回 400，界面提示却写成「账号没开通 Xbox 账户」，是误导。

现在两处请求体按官方形状重写：

- `{"Properties":{"AuthMethod":"RPS","SiteName":"user.auth.xboxlive.com","RpsTicket":"d=<令牌>"},
  "RelyingParty":"http://auth.xboxlive.com","TokenType":"JWT"}`
- `{"Properties":{"SandboxId":"RETAIL","UserTokens":["<XBL Token>"]},
  "RelyingParty":"rp://api.minecraftservices.com/","TokenType":"JWT"}`

顺带让失败信息把服务器原文带出来（`ShortBody`，截到 300 字），以后 401 说「令牌无效」、400 说「请求格式不对」，
不再一律甩给「去 xbox.com 登录一次」。

### v0.4.5：几处被字号顶掉的小字

v0.4.4 截图上能直接看出来的四处：

- 镜像源下拉放不下「自动择优（官方 → 国内镜像）」，被截成「…国内」——宽度改成按 `rb::Mirrors()` 里最长名字实测；
- 模组页搜索框提示「搜模组 / 整合包，如 sodium、iris」溢出成「…如 sodiu」——提示压短成「搜模组 / 整合包」，框宽固定 190px；
- 模组页那个裸着的 `1.21.4` 认不出是什么——版本框前补了「版本：」标签，跟着字号量宽；
- 实例下拉里的「（还没有实例：请先到「实例首页」新建）」被截断——文案缩成「（还没有实例）」；
- 原版页说明行「会下载 client.jar、libraries、natives 和资源文件（国内镜像加速，带 SHA1 校验）」尾部带省略号——
  去掉括号里那半句，一行放得下；
- 顶部状态行把「命中 30 个项目 · 源：国内镜像」压成「命中 30 个 · 源：国内镜像」，给按钮让出宽度。

### v0.4.6：设备码可以直接复制

微软登录要输入 8 位代码，以前只能照着屏幕手抄。现在：

- 拿到设备码的瞬间自动写进剪贴板（`CopyTextW`，`CF_UNICODETEXT`，剪贴板被占时重试 5 次），
  状态行会写「已自动复制到剪贴板，网页里 Ctrl+V 粘贴」；
- 账号页多了一个「复制登录代码」按钮（`ID_BTN_MS_COPY`），拿不到自动复制时点它；
- 代码和浏览器都会在这一步自动给出：`ShellExecute` 打开 `microsoft.com/link`，输完自动继续，不用再点按钮；
- 登录结束（成功或失败）后按钮自己变灰，避免复制到过期的旧代码。

### v0.4.7：资源包 / 光影 / Quilt / NeoForge / 深色主题

**下载中心扩成五态**：左上角「下载内容」下拉现在是
**原版游戏 / 模组 / 整合包 / 资源包 / 光影**，选不同项时这一页的控件跟着换：

| 下载内容 | 搜索用的 project_type | 装到哪个目录 |
|---|---|---|
| 模组 | `mod` | `mods` |
| 整合包 | `modpack` | 走整合包安装流程 |
| 资源包 | `resourcepack` | `resourcepacks` |
| 光影 | `shader` | `shaderpacks` |

- 「加载器」筛选只对模组有效，其余三种自动隐藏，搜索框提示同步变成「搜资源包 / 搜光影」；
- 按钮文案跟着变（「安装资源包到实例」「安装光影到实例」）；
- 顺带修了 Modrinth 的 facets 格式：必须写
  `[["project_type:resourcepack"],["versions:1.21.4"]]`（单层分组），
  以前那种嵌套两层的写法镜像会直接 500。

**加载器多了 Quilt 和 NeoForge**（原版页的加载器下拉现在是 5 项）：

- **Quilt**：`quilt-installer` 的加载器版本是**第三个位置参数**，不是 `--loader-version=`。
  正确形状是 `install client <mc> [<loader-version>] "--install-dir=<dir>"`，
  写错了安装器只会静默失败。实测 1.21.4 → 装出 `quilt-loader-0.30.2-1.21.4`。
- **NeoForge**：官方 maven（`maven.neoforged.net`）在国内基本连不上，
  安装器自带的 `--mirror` **只改界面文案、不改下载地址**（反编译 `SimpleInstaller` 确认过），
  而 bmclapi 的 302 跳转 Java 自带下载器会直接 reset。
  所以现在的做法是：先把 `install_profile.json` + `version.json` 里所有 `downloads.artifact`
  用自己的 HTTP 拉到 `rb-data/libraries/`（失败重试 3 次），
  再把安装器 jar 里的库地址改写成 `bmclapi2` 重新打包（`zipfix.cpp` 自写 inflate/repackage），最后才跑安装器。
  实测 1.21.4 → `neoforge-21.4.161` 装成功。
- NeoForge 从 1.20.2 起才有自己的版本号，更早的 MC 版本界面会直接提示不可用。

**深色主题**（设置页「深色主题」开关，勾上立刻生效，写进 `config.ini` 的 `theme=`）：

- 自己画了标签条（2px 蓝下划线）、ListView 表头、按钮、下拉框条目和复选框；
- 下拉框是自绘的（`CBS_OWNERDRAWFIXED`）：深色下系统会把下拉框文字画成黑色，等于看不见；
  收起状态的箭头区和外框也自己补画；
- 输入框、下拉框挂 `SetWindowTheme(h, L"DarkMode_CFD")`（Win10 1809+ 才认，老系统自动忽略）；
- 页面窗口补了 `WS_CLIPCHILDREN`：父窗口擦背景时不会再把子控件刷掉
  （之前深色下「下载内容」下拉框整个消失就是这个问题）；
- 颜色：底 `#1E1F22`、面板 `#2E3034`、线 `#404349`、正文 `#E8EAED`、次要 `#969CA3`、强调 `#7ABAFF`。

这一版在 Linux + Wine 里逐页截过图验证（实例首页 / 下载中心五态 / 全局设置 / 账号页，深色浅色各一遍），
真实 Windows 上的字体渲染和下拉列表明暗还没验过；Quilt / NeoForge 现已在 Linux 端到端跑通进主菜单。

### v0.5.0：PCL / HMCL 融合的 RBL 视觉语言

目标不是把谁的界面抄一遍，而是让「岩匣」有自己的辨识度：PCL 的大启动按钮 + HMCL 的卡片化排版，配一套只属于 RBL 的石墨灰 + 琥珀配色。

- **配色**：全程序只剩一个强调色（琥珀 `#F0A43C`），深色底色 `#14151A` / 卡片 `#1B1D23`，浅色底 `#EEF0F4` / 卡片纯白。琥珀替代了原来的蓝色，是「岩匣」的记号色。
- **形状**：按钮、页签、卡片统一圆角（按钮 8px、页签胶囊 11px、页面卡片 12px）；按钮从「系统 3D 按钮」改成扁平描边 + 主次两档，主按钮琥珀填充、半粗字。
- **页签**：改成胶囊页签，选中项琥珀描边 + 浅琥珀底；右上角是程序自己的角标「▣ RBL」，人一眼能认出这是 RockBox。
- **启动按钮**：压在首页右下角，46px 高的大按钮（PCL 的位置感），其余五个操作是普通按钮。
- **列表**：去掉系统 `WS_EX_CLIENTEDGE` 的深灰 3D 外框，改用 1px 细描边 + 浅一层表头；表头文字用次要色，竖分隔线只画 1px。
- **输入框 / 下拉框**：下拉条目改成选中琥珀字 + 浅琥珀底，收起态箭头与外框自己画；深色下输入框仍用不透明背景（否则会露白）。
- **主题开关**：自绘复选框，背景从父窗口拷贝，不会在卡片上留一块方疤；点一下即时切换并写 `config.ini`。
- 实现上仍然是纯 Win32 自绘：`RoundBox()`（`RoundRect` + 画笔刷子）、`BtnSub`（悬停跟踪）、`TabSub`、`HeaderSub`、`ListSub`（只重画 1px 非客户区）、`DrawComboItem`，没有引入任何 UI 库。

### v0.5.1：真机截图报告的两个渲染问题

v0.5.0 交付后你贴了两张真机截图：主题开关的文字底下压着一排碎线、账号页列表里有多条竖直虚线。
这两处在 Wine 里都复现不出来，所以在真机上把正在运行的窗口抓下来量了像素才定位到：

- **主题开关的碎线**：自绘复选框为了不在卡片上留方疤，要从父窗口把背景拷过来，
  但 `BitBlt` 的源坐标用的是按钮自己的客户坐标（永远是 0,0），结果每次拷的都是页面左上角那块
  ——那里正好是「Java 路径：」标签，文字边缘压到复选框下面就成了一排碎线。
  修法：先把按钮客户区用 `MapWindowPoints` 换到父窗口客户坐标，再按那个偏移取背景。
- **列表里的竖虚线**：先确认不是网格线——读运行中窗口的扩展样式是 `0x10020`，
  即 `LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER`，`LVS_EX_GRIDLINES` 根本没开。
  实际采样那几条线的颜色是 RGB(235,244,254)，是 Windows 11 的 ListView 自己在列之间画的浅蓝细线
  （系统主题行为，扩展样式关不掉，Win10 和 Wine 都没有）。
  修法：把列表改成完全自绘——`NM_CUSTOMDRAW` 里 `CDDS_PREPAINT` 自己填底、`CDDS_ITEMPREPAINT`
  自己画每一行并返回 `CDRF_SKIPDEFAULT`，系统一个像素都不画，那几条线自然消失；
  顺带把选中行从系统蓝换成 RBL 的琥珀（浅琥珀底 + 琥珀字），三个列表（实例 / 下载 / 账号）统一。

### v0.6.0：版本号升级 + 启动时的更新提示窗（v0.5.12 / v0.5.13 的动效已撤回）

- **版本号**：从 v0.5.14 提到 **v0.6.0**，程序标题栏、更新弹窗、内置更新清单同步改。
- **回滚**：v0.5.12（按钮渐变动效、页签滑动指示条、列表行悬停渐变）和 v0.5.13（按钮按下闪烁修复）
  按你的要求整块撤回，`src/ui.cpp` 已整体还原成 v0.5.11 版本，界面观感、配色、布局与 v0.5.11 一致。
- **启动更新提示窗**：只有内置清单里确实存在更高版本时，启动才会先弹一个模态小窗，内容是版本号 + 本次更新内容；同版本启动、装完更新之后都不会再被挡一下。
- **随时查看更新说明**：全局设置页按钮行最右边加了「更新说明」，点开就是同一个窗口，
  不再靠"每次启动都拦一下"来告诉你。
- 窗口里两个按钮：
  - 「安装更新」：从内置地址下载新包 → 校验（PE 头 + 字节数）→ 把自身复制到临时目录当"换文件助手"
    → 主程序退出 → 助手等旧进程结束后把下载的包挪到当前 exe 位置 → 重新启动新版本。
    下载/替换期间两个按钮禁用、窗口关不掉；失败会回滚备份并提示原因。
  - 「稍后提醒」：这次先不更新，直接进主界面；如果确实还有更高版本，下次启动还会弹。
- 自更新替换 exe 时旧文件会先改名成 `RockBox.exe.old` 当备份；助手删不掉（文件还被短暂占用）时，
  新进程启动时会再清一次，目录里不会一直留着这个 .old。
- **已经是当前最新版本时**：不摆「安装更新」（没东西可装），只留一个「知道了」按钮，状态行写「已经是最新版本，点「知道了」进入主界面。」，回车也能关掉。
- 多行正文按 Windows 多行 EDIT 的要求写成了 `\r\n`，真机上不会再把每行并成一段。
- 命令行开关 `--no-update-popup` 可以跳过这个弹窗（截图、批量自测用）。
- **分类小图标**：`下载内容` 下拉的五项（原版游戏 / 模组 / 整合包 / 资源包 / 光影）
  各带一个跟 PCL 一个路数的矢量小图标——草方块、齿轮、木箱、画刷、太阳，收起态和展开态都有；
  下载中心搜索结果每一行左侧也按当前类别画同一个图标。
  全部是 `src/ui.cpp` 里 `DrawCatIcon()` 用 GDI 现画的，不打包任何图片/ico，深浅两主题通用，
  也随 125% / 150% 缩放一起放大（DPI 过了 `S()`）。为放得下图标 + 完整选项，
  `下载内容` 组合框宽度加了 24px（96 DPI 基准）。
- **全局设置 →「必备网站」**：设置页按钮行多了个「必备网站」，点开是一张小窗，
  列出 9 个常用站点（我的世界 Wiki 中文、Minecraft 官网、Modrinth、CurseForge、MC 百科、
  Forge / Fabric / OptiFine 官网、LittleSkin 皮肤站），每行显示名字 + 完整网址，
  点名字就用系统默认浏览器打开（ShellExecuteW），鼠标移上去变手型。
  列表在程序里写死、进窗口不联网；小窗自己也画，深浅主题都跟着当前配色走，
  窗口是独立的一个，点开不挡主界面操作。
- 换类别时会把上一类别的搜索结果清空（列表、计数、状态行一起清），
  不会再出现「资源包」模式下还挂着模组列表这种情况。
- **「全部类别」搜索**：`下载内容` 里新增第 6 项「全部类别」（四宫格图标），也是现在打开下载中心的默认项。
  点一次「搜索」就同时搜模组 / 整合包 / 资源包 / 光影四类（Modrinth facets 内层 OR），
  结果混在一个列表里，`项目` 列每一行按它自己的类型画图标（齿轮 / 木箱 / 画刷 / 太阳），
  状态行按类别给出「共 N 个 · 模组 a / 整合包 b / 资源包 c」。
  安装时也按选中那一行的类型走：整合包行自动走「新建实例 + 装 .mrpack」，
  模组行进 `mods/`，资源包进 `resourcepacks/`，光影进 `shaderpacks/`，
  全部类别模式下按钮只留一个「安装到实例」，不再需要先切类别。
- 已知局限：清单是编译时写死进 exe 的，没有一个"内容可随时改"的托管地址（比如 NAS 上的一个文本），
  已安装的旧实例就发现不了更高版本；要做真正的跨版本推送需要先有这样一个地址。

### v0.5.11：实例 zip 导入 / 导出 + 设置页按钮行间距修正

- **导出实例**：实例首页选中一个实例，点「导出实例」选保存位置，整棵目录
  （mods / saves / config / resourcepacks / shaderpacks 等）打成标准 `.zip`，
  不压缩（STORE），资源管理器和其他启动器都能直接打开。
- **导入实例**：点「导入实例」选一个 `.zip`，自动解到 `rb-data/instances` 下；
  支持 STORE 与 DEFLATE 两种压缩方式；归档自带一层根文件夹时自动剥掉；重名自动
  加 `-2`、`-3` 序号；路径做了防穿越校验，CRC32 逐条校验，损坏包会报错而不是硬写。
  归档里没带 `instance.ini` 时补一份最小配置，保证列表能识别。
- 修了 v0.5.10 设置页矮窗下「JVM 参数」输入框和下方按钮行叠在一起的问题：按钮行
  现在按输入框实际高度往下排，不再用固定小间距。
- 打包/解包为自写 zip 读写 + 复用既有 raw inflate，无第三方库；附 `tests/pack_selftest.cpp`
  往返自测（STORE 自打包往返、外部 DEFLATE 包、中文文件名、重名去重均通过）。

### v0.5.10：提示卡状态记忆 + 列表截断悬停提示 + 设置页矮窗自适应

- **提示卡展开/折叠状态写入 `config.ini`**：新增 `noticeOpen` 键，点「展开说明 / 收起」
  时即时保存，下次启动按上次的状态展开；不再每次默认折叠。
- **模组/整合包/资源包/光影列表截断列悬停提示**：第三列「版本 / 加载器」（以及另外两列）
  文字被省略号截断时，悬停在那一格上会弹出完整文字的小提示；没截断就不弹。下载量格式
  收口到同一个 `FormatDownloads()`：≥1 亿显示 `x.xx 亿`，≥1 万显示 `x.x 万`，不足一万
  显示原始数字，阈值和小数位全列表统一。
- **设置页矮窗口不再切最后一行**：三行输入框和按钮行的竖向行距按窗口高度自适应，窗口
  偏矮时压紧行距，把省出的高度让给下面那段长说明；说明文字仍按可用高度在主字体 / 14 / 12
  三档里挑放得下的最小字号。

### v0.5.9：再清掉列表重绘残留的那一下白闪

v0.5.3 已经把整列绘制搬进离屏位图（内存里画完底色和所有行，再一次 `BitBlt` 上屏），
但真机上搜出结果、整列重绘时还是会「白一下」。剩下的闪来自擦背景这一步：

- 列表子类的 `WM_ERASEBKGND` 原先先把整块客户区刷成面板色，再轮到 `CDDS_PREPAINT`
  离屏画行。失效重绘时这一擦就是一帧面板白底，旧行被盖掉、新行还没上屏，看着就是闪。
  现在自绘列表直接在 `WM_ERASEBKGND` 返回 1，不擦背景——正文区每帧都由离屏位图整幅
  重画，没有需要擦的空隙。
- 三个列表填充结束后的 `InvalidateRect(..., TRUE)` 改成 `FALSE`：失效时不再先触发一次
  背景擦除，只排队重绘，避免擦除帧和绘制帧分两次出现。

实例 / 下载 / 账号三个列表共用这条路径；色值、选中色、行高不变。

### v0.5.8：下载中心表头不再要等鼠标悬停才出现

现象：切到模组 / 整合包 / 资源包 / 光影后，列表顶行的「项目 / 下载量 / 版本 / 加载器」
一开始是空的（表头区域透出列表白底），把鼠标挪到列表上触发热追踪，表头标题才刷出来。

根因：表头是 ListView 内部的独立 SysHeader32 子控件。`g_lvMod` 启动时先被隐藏，
等用户切换内容类型才 `ShowWindow` + `MoveWindow` 摆到真实尺寸；这之后 SysHeader32
在 comctl32 v6 下不一定补发 `WM_PAINT`，而我们的表头是在子类 `WM_PAINT` 里全自绘的，
首帧没走到自绘路径，底色和标题就都没画，露出底下列表的白底。鼠标一进列表，表头热追踪
失效某个列项，才顺带触发一次自绘，标题这时才冒出来。

第一轮已做（保留）：

- 新增 `InvalidateListViewHeader()`：取列表的表头子控件强制重绘；在挂表头自绘子类之后、
  下载页布局重设列宽之后、搜索结果回填之后三处调用。
- 表头子类补 `WM_SHOWWINDOW`：收到显示消息时主动失效一次。
- 自绘兜底：`Header_GetItemRect` 拿不到有效矩形（布局还没落定）时按总宽均分各列，
  不再直接 `continue` 跳过该列标题。
- 列表自绘 `CDDS_PREPAINT` 的整块铺底/BitBlt 改为只覆盖表头以下的正文区，表头区域
  完全交给表头子控件自己画。

第一轮之后真机仍复现，第二轮补的是「表头尺寸/位置晚一拍才落定」这条时序：

- 表头子类新增 `WM_SIZE` / `WM_WINDOWPOSCHANGED` 处理：列表 `MoveWindow`、改列宽把
  表头摆到真实尺寸之后，表头自身尺寸/位置一变就整行失效重画，不再等下一次热追踪。
- `InvalidateListViewHeader()` 改用 `RedrawWindow(RDW_INVALIDATE | RDW_UPDATENOW |
  RDW_ALLCHILDREN)`，替代原先的 `InvalidateRect + UpdateWindow`。
- 切内容类型后挂一个 120ms 一次性定时器，把三个列表的表头再补刷一次，兜住表头布局
  异步落定、首帧失效区域还是旧尺寸的情况。

取证：真机两张截图对比，空表头一行采样为纯白 `RGB(255,255,255)`（即列表 `CLR_PANEL`），
没有我们表头底 `T_Elev()=RGB(247,248,251)` 的痕迹，说明首帧自绘压根没执行；悬停后才出现标题。

### v0.5.7：修掉提示卡悬停时的那一下闪

两个毛病叠在一起，看着就是「鼠标一放上去整块闪一下」：

1. **光标自己在打架**。`WM_MOUSEMOVE` 里手动 `SetCursor(IDC_HAND)`，可窗口没处理 `WM_SETCURSOR`，
   系统随后又用窗口类的箭头光标覆盖一次，两者交替 → 光标在箭头 / 手型之间跳。
   现在光标只在 `WM_SETCURSOR` 里定（按位置返回手型或箭头并 `return TRUE`），`WM_MOUSEMOVE` 不再碰光标。
2. **整卡重绘**。原来的悬停高亮是 `InvalidateRect(h, nullptr)`，等于把整块提示卡连同十几行文字重画一遍，
   而且是「先 FillRect 铺底色、再一行行写字」的单缓冲画法，展开态文字多，这一下就是肉眼可见的白闪。
   现在：整卡绘制抽成 `NoticePaint()`，`WM_PAINT` 先画进内存位图再 `BitBlt`，只贴 `ps.rcPaint` 那一块；
   悬停只失效胶囊那一小块（外扩 2px），其余区域一个像素都不重画。

验收方式不是「看着不闪了」，而是抓帧比像素：展开态把鼠标从空白移到「收起」上，两帧差异包围盒只有
`(83,521)-(237,558)`，正好是胶囊矩形；移开后再抓一帧，与最初那帧逐像素完全一致（diff 为空）。
折叠态同理，差异只在 `(83,178)-(237,215)`。

### v0.5.6：提示卡默认折叠，只露一行标题 + 「展开说明」

四条方案摊在首页顶上确实太占地方，列表被压得只剩一半。改成默认折叠：打开程序只看得到
「打不开？按顺序试（前三条所有 Windows 通用，最后一条是 Win11 专属）」这一行，下面跟一个
「展开说明 ▾」的胶囊按钮；点一下才铺开四条，按钮变成「收起 ▴」，点回去列表恢复原来的高度。

- 按钮是自己画的（圆角胶囊 + 右侧小三角，展开时三角朝上），悬停变手型光标、底色转琥珀浅色，
  跟着卡片同一个窗口走，没有额外控件，也不会在深色主题里露出系统按钮的灰底。
- 卡片高度由 `NoticeHeight()` 统一算：先用 `NoticeMetrics()` 量标题和正文的实际像素高，
  折叠态 = 标题 + 按钮，展开态 = 标题 + 正文 + 按钮；`LayoutHome()` 和 `NoticeProc` 都用这一份，
  所以折叠/展开、深色/浅色、窄窗口换行都不会切字。
- 展开后卡片变高，右边那列按钮原来会被挤出窗口底边（实测第二排「刷新列表」叠在一起、
  大按钮只剩一半）。`LayoutHome()` 现在按「到启动按钮为止还剩多少高」自适应按钮行高和行距：
  够就保持 32/8，不够先压到 30/4，再不够按剩余高度均分，启动按钮永远完整露在底部。

### v0.5.5：放行指引补齐成四条（先试的排在前面，Win11 那条往后）

之前只写了「Win11 智能应用控制」一条，问题是一般情况根本轮不到它——多数人碰到的只是
「文件带了「来自互联网」标记」或 SmartScreen 弹一次蓝框。这版把更简单的三条补到前面，
卡片变成四段，标题改成「打不开？按顺序试（前三条所有 Windows 通用，最后一条是 Win11 专属）」：

1. **【方案 1 · 先试这个，不关安全】** 右键 exe →「属性」→「常规」最底部有「解除锁定 / 取消阻止」
   就勾上 → 应用 → 确定；没有这个勾选框说明不是标记问题。弹蓝色「Windows 已保护你的电脑」时
   点「更多信息」→「仍要运行」（单次放行）。
2. **【方案 2 · 添加 Defender 排除项（开发调试推荐）】** 安全中心 → 病毒和威胁防护 → 管理设置 →
   排除项 → 添加或删除排除项 → 添加「文件」选中 RockBox.exe，或直接排除整个文件夹。
3. **【方案 3 · PowerShell 清掉「来自互联网」标记】** 管理员终端执行
   `Unblock-File -Path "D:\RockBox\RockBox.exe"`（换成真实路径）。
4. **【独属于 Win11 的解决方案 · 智能应用控制（SAC）】** 比 SmartScreen 更严、点「更多信息」也没有
   放行选项。安全中心 →「应用和浏览器控制」→「智能应用控制设置」改成「关闭」→ 重启电脑。

实现上：卡片正文改成「一行一块」，以「【」开头的行按小节标题画（琥珀、加粗），其余按正文画；
量高度和真正绘制走同一个函数 `NoticeBody()`，所以卡片高度永远等于实际排版，不会切字。
字号给了正文 12、小节标题 14，四段加起来比原来那一段高，但仍留得下实例列表和右下角的启动按钮。

顺手修了两个跟这次改动无关的旧问题：`LayoutAll()` 里页面尺寸没有夹在标签控件客户区内，
导致页面比窗口高约 10～20px，右下角「启动游戏」按钮的下沿一直被窗口边缘切掉（v0.5.4 截图里就有，
只是当时不明显）；下载中心底部「待机」那行贴边，`listH` 的底部预留从 74 改成 88。

### v0.5.4：实例首页顶部加上「Win11 智能应用控制」提示

Win11 新版的智能应用控制（SAC）比 SmartScreen 更严：没签名的 exe 直接拦，点「更多信息」里也没有
「仍要运行」，人容易以为程序坏了。这版把放行办法平铺写在界面里——**实例首页最上面一块琥珀色卡片**，
程序一打开就能看到：

- 标题点明「会直接拦掉未签名的 RockBox.exe，没有『仍要运行』」；
- 正文给路径：Win 搜索「Windows 安全中心」→「应用和浏览器控制」→「智能应用控制设置」，
  把「智能应用控制」改成「关闭」，然后重启电脑；
- 卡片是自己画的（新窗口类 `RockBoxNotice`，左侧三道琥珀色条 + 圆角描边），深浅色主题自动换色；
- 高度按文字实际排几行算（`DT_CALCRECT`），下面的实例列表和右侧按钮列整体下移让位；
- 一开始放的是全局设置页顶部，实测那块会把设置页最长的「微软登录」说明挤出可视区（后三行被切），
  所以挪到入口页；设置页布局保持原样。

### v0.5.3：修掉模组 / 整合包 / 资源包 / 光影列表的「忽闪」

你反馈下载中心切到模组、整合包、光影之后，那个列表「像卡了一样，忽闪忽闪的」。

原因在三个列表共用的自绘回调 `OnListCustomDraw`：`CDDS_PREPAINT` 里先用 `FillRect` 把整块客户区刷成
底色，再让控件逐行回调、在屏幕 DC 上把字画上去。搜索结果一多，这中间就存在一帧「底已经刷白、字还没画」
的画面——屏幕上看到的就是白一下、字才出来，反复重绘就变成持续的闪。

这版把整块绘制搬进离屏位图：

- `CDDS_PREPAINT` 里先 `CreateCompatibleDC` + `CreateCompatibleBitmap`，在内存里把底色和每一行
  （含选中行的琥珀底）全部画完，最后只做一次 `BitBlt` 上屏，然后返回 `CDRF_SKIPDEFAULT`；
- 中间态只存在于内存里，屏幕上永远是一张完整的画面，滚动、刷新搜索结果都不再有白闪；
- 三个列表（实例 / 下载 / 账号）共用这条路径，一起受益；色值、选中色、行高与之前完全一致。

### v0.5.2：按系统 DPI 放大整个界面

你说「想更大一些」。原因不是字号定小了，而是程序在清单里声明了 `perMonitorV2` 且所有坐标都按物理像素
写死——系统把窗口按 100% 渲染，于是在你 150% 的屏上就比 PCL / HMCL 那种被系统整体放大过的界面小一号。

这版按 DPI 真正做了一遍缩放：

- 启动时用 `GetDeviceCaps(LOGPIXELSY)` 量出系统 DPI，存进 `g_dpi`，再统一用 `S(v) = MulDiv(v, g_dpi, 96)` 换算；
- 字号、控件高度、间距、圆角、复选框方框、页签胶囊、下拉行高、列表内缩、窗口初始与最小尺寸全部过一遍 `S()`；
  96 DPI 下每个数都是原来的值，所以 100% 的机器上画面与 v0.5.1 完全一致，150% 下才是等比放大 1.5 倍；
- 设置页那段最长的说明文字会按可用高度量一遍（`DrawTextW` + `DT_CALCRECT`），放不下自动降一档字号
  （16 → 14 → 12），保证在放大后、以及把窗口拉矮时最后几行不被切掉；
- 页签改成按文字实际宽高撑胶囊，并给页签项加了左右内边距：原来项宽几乎贴着字，胶囊不管怎么算都会贴边。
- 页签项高度改成固定 `S(40)`：默认项高只贴着字，胶囊无论怎么算都会顶到页签条的上下沿，只有把项高撑起来，胶囊上下才有留白。
- 程序图标换成界面右上角那个琥珀方块 + 白 R：`tools/make_icon.py` 按角标的圆角比例（4/18）和同一个 `#F0A43C` 重画 1024 源图，
  再缩成 16/24/32/48/64/128/256 七档 ico。标题栏、任务栏、Explorer 里都是这个方块，不再和界面里的记号对不上。

实测（Wine 里把注册表 `LogPixels` 分别设 96 与 144）：96 DPI 下除页签比 v0.5.1 略宽（内边距加大）以外画面一致，
144 DPI 下整窗 1440×930、字 24px、按钮 48 高，四个页面都完整无裁切；真机 150% 下整窗 1462×986，同样是四个页面都干净。

### 这块还没验证的
- 真实微软账号的端到端登录（我没有你的 client ID，也没有可用账号，只验证了端点可达与错误返回；
  用假 client ID 打 `devicecode` 返回 `AADSTS700038 unauthorized_client`，与预期一致）；
- 令牌续期在真机上的实际刷新（代码路径与登录共用同一套交换函数）。

### 这块还没接的
- 密码不会保存在任何地方，每次登录皮肤站都要输入（令牌会存）

---

## 🧩 模组 / 整合包下载（v0.3.2：并入下载中心）

v0.3.0 曾把它做成第 5 个独立标签页；v0.3.2 按用户要求**合并进「下载中心」**，改成页面左上角一个
「下载内容」下拉：**原版游戏 / 模组 / 整合包**。选哪一项，这一页就换成对应的控件和按钮，
不再需要来回切标签。

数据来自 **Modrinth 开放 API**（不需要 API key，条款也宽松）；
国内默认走镜像 `https://mod.mcimirror.top/modrinth`，失败自动回落官方 `https://api.modrinth.com`。

| 能力 | 做法 |
|---|---|
| 搜索 | `/v2/search`，facets 拼 `project_type`、`versions`、`categories`；中文标题正常显示 |
| 挑文件 | `/v2/project/<id>/version`（**注意是单数 version**，复数 `/versions` 恒 404） |
| 装模组 | 下载到 `instances/<实例>/mods/<文件名>`，SHA1 校验通过才留下；已存在且一致直接跳过 |
| 装整合包 | 下载 `.mrpack` → 解 `modrinth.index.json` → 按依赖定 MC 版本与加载器 → 建实例 → 逐条拉 `files[]`（跳过 `env.client=unsupported`）→ 展开 `overrides` 与 `client-overrides` |

界面上的用法：

1. 「下载中心」→「下载内容」选 **原版游戏**：镜像源 + 拉取版本列表 + 安装此版本（老流程不变）；
2. 「下载内容」选 **模组**：填关键词（如 `sodium`、`iris`）、MC 版本、加载器 →「搜索」→ 选中一条
   → 在「实例」下拉选目标实例 →「安装模组到实例」；
3. 「下载内容」选 **整合包**：同样搜索 → 选中 →「安装为整合包」，填一个新实例名
   → 自动建实例、下全部文件并解开配置。

搜索和下载都在后台线程跑，界面不会卡；进度条与状态行会实时刷新。

### 这块验证到哪一步
已验证（真机 Windows 11 实测）：
- 搜索 20/20 命中，镜像基址命中 `mod.mcmirror.top`；
- 真实下载 Sodium 到 `instances/测试实例/mods/sodium-fabric-0.6.2+mc1.21.4.jar`，
  1,288,943 字节，与接口返回的 size 一致，SHA1 校验通过；
- 整合包 Fabulously Optimized 端到端：31/31 文件 0 失败，28 个模组 22.2 MB，
  24 个配置文件展开成功，`instance.ini` 写成 `1.21.4 / Fabric`。

还没验证的：
- v0.3.2 合并后的三态布局在真机上的截图（编译层面已零警告通过）；
- 资源包 / 光影（Modrinth 的 `project_type` 里也有 `resourcepack` / `shader`，这次没做）。

---

## 🎮 怎么装一个版本并玩起来（v0.2 流程）

1. 「下载中心」→ 选镜像（默认 BMCLAPI）→ **拉取版本列表**
2. 在列表里点一个版本（例如 `1.21.4`）→ 选下面的加载器：**原版 / Fabric / Forge** → **安装此版本**
   - 进度条会依次显示：下载 client.jar → 下载 libraries（约 60-70 个）→ 下载并解压 natives → 下载资源索引和资源对象
   - 每个文件都带 **SHA1 校验**，已存在且校验通过的直接跳过（所以断了再点一次就是续传）
   - 镜像地址优先，官方地址兜底；`libraries.minecraft.net` / `piston-*` / `resources.download.minecraft.net` 都会被改写到 BMCLAPI
   - `version.json` 里的 `rules` 会按 `os.name=windows`、`arch=x86_64` 过滤，`features` 为 true 的一律不要（和官方面向普通玩家的结果一致）
3. 装 Fabric 时会在 `rb-data/versions/` 下再写一个 `fabric-loader-<loader>-<mc>` 的版本，
   它自己不带 jar，靠 `inheritsFrom` 合并父版本；启动器会自动认出「jar 住在父版本目录里」
4. 「实例首页」→ **新建实例**，游戏版本填上一步安装完弹窗里给出的版本 id（Fabric 就填 `fabric-loader-...` 那一串）
5. 选中实例 → **启动游戏**

启动时拼出来的命令行结构（`mc_launch.cpp`）：

```
javaw.exe  [皮肤站 -javaagent（第三方账号才有）]  用户 JVM 参数(-Xmx2G …)
           [版本 json 的 arguments.jvm（含 -cp）]  [log4j 配置]
           mainClass  [版本 json 的 arguments.game，占位符全部替换]
```

支持的占位符：`auth_player_name / auth_uuid / auth_access_token / user_type / user_properties /
version_name / version_type / game_directory / assets_root / assets_index_name /
natives_directory / classpath / launcher_name / launcher_version / library_directory / classpath_separator`。
加载器版本的 `arguments.jvm` 和父版本的是**拼接**关系（Fabric 只带一小段 `-DFabricMcEmu`，`-cp` 在父版本里）。

### 这一块哪些验证过、哪些没验证

| 项目 | 状态 |
| --- | --- |
| client.jar 真实下载 + SHA1 | ✅ 实测下载 28,335,587 字节，哈希对上 |
| libraries 真实下载 + SHA1 + 断点跳过 | ✅ 74 个文件，第二次跑全部走「跳过」 |
| natives 下载 | ✅ 下载成功 |
| natives 解压 | ⚠️ **只在 Wine 里失败**（Wine 没有 `tar.exe`/`powershell.exe`）；代码优先 `tar.exe`（Win10+ 自带），老系统退到 PowerShell `Expand-Archive` |
| assets 批量下载 | ⚠️ 自测里用 `skipAssets` 跳过（几百 MB）；代码路径写好但没跑全量 |
| Fabric 安装 + 合并父版本 | ✅ 真实拉 `meta.fabricmc.net` 的 profile json，合并后 classpath 同时含原版 jar 和 fabric 库 |
| Forge 安装 | ✅ Linux 实跑 54.1.6（1.21.4）：安装器落 rb-data，profile 合并父版本，真实启动进主菜单 |
| NeoForge 安装 | ✅ Linux 实跑 21.4.161（1.21.4）：安装器落 rb-data，profile 解析正常；排除原版 client.jar 后真实启动进主菜单 |
| Quilt 安装 | ✅ Linux 实跑 0.30.2（1.21.4）：安装器落 rb-data，profile 合并父版本，真实启动进主菜单（`Quilt Loader 0.30.2 (Modded)`） |
| 启动命令行拼装 | ✅ 自测逐条断言（无残留 `${}`、离线 token=0、javaagent 在 -cp 前、natives 目录、classpath 含原版 jar） |
| 版本列表拉取不卡界面 | ✅ 移到工作线程（`CreateThread` + `PostMessage`），Wine 里拉取中可切页；失败弹提示并恢复按钮 |
| WinHTTP 超时 | ✅ `WinHttpSetTimeouts(6s/8s/25s/45s)`，DNS 或连接卡住不再无限等待 |
| 代理失效回退 | ✅ 先按系统/环境变量代理请求，连不通再直连重试一次 |
| 多来源自动择优 | ✅ 依次短预算探测「官方源 → BMCLAPI 主域名 → 备用域名」，第一个通的作为本次源；真机实测 0.7s / 1.3s / 0.6s，922 个版本解析正常 |
| 源选择持久化 | ✅ 实测可用的基址写入 `config.ini` 的 `sourceBase`，安装阶段直接复用，不再重试坏域名 |
| 真的把 MC 拉起来 | ❌ 本环境没有 Windows JDK + 游戏资源，没做端到端实跑 |

---

## 🔨 自己编译

### 方式 A：MinGW-w64（推荐，能编出单文件静态 exe）
在 MSYS2 里（`pacman -S mingw-w64-x86_64-gcc`）：

```bash
g++ -std=c++17 -municode -mwindows -O2 -static -static-libgcc -static-libstdc++ \
    -Isrc src/ui.cpp src/core.cpp src/net.cpp src/auth.cpp \
    src/jsonmini.cpp src/mc_install.cpp src/mc_launch.cpp src/mod_loader.cpp res/app.rc \
    -o RockBox.exe \
    -lcomctl32 -lwinhttp -lcomdlg32 -lshell32 -luser32 -lgdi32 -lole32 -ladvapi32 -lcrypt32
```
或者直接：

```bash
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build -j
```

### 方式 B：Visual Studio
打开「x64 Native Tools Command Prompt」：

```bat
build_msvc.bat
```

### 方式 C：Linux 交叉编译（我就是这么验证的）

```bash
sudo apt install g++-mingw-w64-x86-64
cmake -S . -B build \
  -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
  -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres
cmake --build build -j
```

---

## 🗂 代码结构

```
rockbox-launcher/
├── src/
│   ├── core.h / core.cpp   路径、UTF-8 编解码、ini 读写、配置、镜像表、实例增删复制
│   ├── net.h  / net.cpp    WinHTTP GET/POST / 断点续传下载 / 代理跟随 / 版本清单容错解析
│   ├── auth.h / auth.cpp   账号模块：离线 UUID、LittleSkin(Yggdrasil)、injector 下载校验、启动参数
│   ├── jsonmini.h/.cpp     递归下降 JSON 解析（object/array/string 含 \uXXXX、number/bool/null，深度上限 64）
│   ├── mc_install.h/.cpp   版本安装：version.json 解析递归合并、rules 过滤、libraries/natives/assets、
│   │                       SHA1 校验、镜像改写、tar/PowerShell 解压、progress 回调
│   ├── mc_launch.h/.cpp    启动命令拼装（全占位符替换）+ FindJava + CreateProcess 新控制台
│   ├── mod_loader.h/.cpp   Fabric（meta 拉 profile json）/ Forge（installer 无界面安装）
│   └── ui.cpp              Win32 界面：四个标签页（实例/下载/设置/账号）、ListView、模态输入框、真实启停
├── tests/
│   ├── auth_selftest.cpp   账号模块自测（58 项离线 + 10 项联网）
│   ├── launch_selftest.cpp 安装/启动自测（90 项，`--net` 才真下载）
│   └── data/1.21.4.json    真实版本文件，当解析样本
├── res/
│   ├── app.rc              把 manifest 和图标编进 exe
│   ├── app.manifest        comctl32 v6 视觉主题 + 高 DPI + 免管理员
│   ├── rockbox.ico         程序图标：琥珀圆角方块 + 白 R（16/24/32/48/64/128/256 多尺寸）
│   └── rockbox-1024.png    图标源图，需要改配色时重新生成
├── tools/
│   └── make_icon.py        图标生成脚本（Pillow 画 1024 再缩成 ico）
├── CMakeLists.txt
├── build_msvc.bat
└── dist/RockBox.exe        已编好的成品
```

代码量约 4300 行，全部中文注释，没有引入任何 JSON / HTTP / GUI 第三方库：
- JSON 用了一个小的容错扫描器（`ParseVersionManifest`），能正确解出 id / type / url
- HTTP 全走 WinHTTP，`WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS` 处理镜像站跳转

---

## ✅ 我做过哪些验证

1. **编译**：`x86_64-w64-mingw32-g++ 10.3` 交叉编译通过，产物 `PE32+ GUI x86-64`
2. **依赖**：`objdump -p` 确认只 import 系统 DLL（COMCTL32 / WINHTTP / USER32 / GDI32 / SHELL32 / comdlg32 / msvcrt / KERNEL32），没有 libstdc++-6.dll
3. **中文**：检查二进制里的 UTF-16LE 字符串，`岩匣启动器 / 实例首页 / 下载中心 / 全局设置` 均正确
4. **真机跑起来**：在 Wine + 虚拟屏里启动，三页 UI、标签切换正常（截图见 docs/）
5. **实例流程**：脚本点「新建实例 → 输入 Test-01 → 输入 26.3」，磁盘上确实生成了
   `rb-data/instances/Test-01/{mods,config,saves,resourcepacks,shaderpacks,logs,instance.ini,README.txt}`，
   `instance.ini` 内容为 `name/version=26.3/loader=Vanilla`
6. **清单解析**：用真实 manifest（922 条）跑同一套算法，版本 id 与 type 与官方 JSON **100% 一致**
7. **下载地址**：`https://bmclapi2.bangbang93.com/version/26.3/26.3.json` 返回 HTTP 200 / 44 KB
8. **账号自测**：`auth_selftest.exe --net` 在 Wine 里跑通 **68/68**，纯离线模式也能单跑
9. **离线 UUID**：四个基准值与 Java 标准算法逐字符一致（见上表）
10. **LittleSkin**：真请求元数据拿到 serverName=LittleSkin；不存在账号登录得到 403 + `ForbiddenOperationException`，且被翻译成中文提示
11. **injector**：真下载 1.2.8（349,681 字节），本地 sha256 与清单完全一致；把 jar 截断后能自动重下修复
12. **主程序没被拖坏**：接上安装/启动/加载器后仍编出单文件 exe（**528 KB**），依赖仍只有系统 DLL
13. **安装/启动自测**：`launch_selftest.exe` 纯离线 **70/70**，`--net` **90/90**
    （含真实下载 client.jar 28 MB、74 个库文件、Fabric profile 安装与合并）
14. **图标**：`res/rockbox.ico` 编进 PE 资源（`1 ICON`），窗口按 16/32px 用 `LoadImageW` 取，
    Wine 标题栏与 Explorer 都显示石匣图标；exe 因此从 516 KB 长到 **538 KB**
15. **四页 UI**：Wine 截图确认「实例首页 / 下载中心 / 全局设置 / 账号」正常切换，
    账号页能读出预置的两个账号并正确标出默认（`docs/screenshot-accounts.png`）

---

## 📌 首次使用注意

- **别放在中文/带空格的深层路径？** 其实支持中文路径（全宽字符 API），但路径越短越省事
- 拉版本列表需要联网。若弹出 **WinHTTP 错误码 12007**（域名解析失败）或 **12002**（超时）：
  说明当前网络需要代理。RockBox 会自己跟随系统代理和环境变量（`HTTPS_PROXY` / `HTTP_PROXY`），
   在系统「设置 → 网络和 Internet → 代理」里配好即可，不用额外设置
- 下载的文件在 `rb-data/versions/<版本号>/<版本号>.json`
- 想清空重来：直接删 `rb-data` 文件夹

![网络受限时的错误提示](docs/screenshot-error.png)

---

## 🗺 v0.2 计划

- [x] 完整版本安装：libraries / assets / client.jar 下载 + SHA1 校验（串行队列，可断点续传）
- [x] 启动参数拼装，真正 CreateProcess 拉起 Java
- [x] Fabric 安装器（meta 拉 profile json，验证过）
- [x] Forge 安装器（官方 installer `--installClient <目录>`；Linux 实跑 54.1.6 进主菜单）
- [x] 离线账号（标准 UUID）
- [x] 第三方皮肤站登录（LittleSkin / Yggdrasil 协议）
- [x] authlib-injector 下载 + sha256 校验 + `-javaagent` 参数
- [x] 账号 UI：账号标签页、新建/设为默认/删除、过期静默续期
- [x] 微软账号 OAuth 登录（设备码流程，需自备 client ID，见「实验性」说明）
- [x] 版本列表异步拉取 + WinHTTP 超时 + 代理失效直连回退（v0.2 补丁）
- [x] 镜像源自动择优（官方 / BMCLAPI 主域 / 备用域）+ 选源结果持久化
- [ ] 并发下载队列（现在是串行，259 个资源文件会慢）
- [x] Quilt 加载器
- [ ] 深色主题（自绘控件）
- [ ] 实例导出为 zip / 从 zip 导入整合包

---

## 📄 说明

- 本项目为学习用的开源原型，与 Mojang / Microsoft 无关
- 只加速官方资源的下载分发，不修改游戏本体，不分发游戏文件

---

## 🖥 跨平台移植（Linux · Qt 6 Widgets）

业务逻辑（账号 / 版本安装 / 启动拼装 / 模组 / 实例打包 / 语言）与界面层拆开：
平台相关调用全部走 `src/pal.h` 定义的平台抽象层（PAL），业务模块不直接碰 Win32 / POSIX。

| 层 | Windows | Linux |
| --- | --- | --- |
| 界面 | `src/ui.cpp`（Win32 GDI 自绘） | `src/qt_main.cpp` + `src/main_window.cpp`（Qt 6 Widgets） |
| 网络 | `src/net_win32.cpp`（WinHTTP） | `src/net_posix.cpp`（libcurl，断点续传） |
| PAL | `src/pal_win32.cpp`（wincrypt / CreateProcess） | `src/pal_posix.cpp`（OpenSSL / fork·exec） |
| 共享 | `src/net.cpp`（版本清单解析）、其余业务模块双平台共用 | 同左 |

### Linux 构建依赖

```bash
# Debian / Ubuntu
sudo apt install g++ cmake qt6-base-dev libcurl4-openssl-dev libssl-dev
```

```bash
mkdir build && cd build
cmake ..
make -j4
```

### 自测（控制台，不进 GUI）

```bash
./auth_selftest                 # 离线账号 / 令牌 / 启动参数
./launch_selftest ../tests/data/1.21.4.json   # JSON 解析 / 版本元数据 / 启动命令行
./net_selftest                  # 多源择优 + 清单解析
```

### 打包成 Linux 安装包

```bash
# 一键产出 deb（Release 构建 + 目录树 + dpkg-deb）
./tools/package_linux.sh
# 产物：dist/RockBox_<版本>_<架构>.deb
# 安装：sudo apt install ./dist/RockBox_<版本>_<架构>.deb
# 卸载：sudo apt remove rockbox-launcher
```

deb 依赖系统运行库（`libqt6widgets6 / libqt6gui6 / libqt6core6 / libqt6dbus6 / libcurl4 / libssl3`），
不打包 JRE——运行游戏前需自行安装 **Java 21**（1.21.4 起要求 21）。

> 也可走 `cmake --install .` 直接把二进制、桌面条目、图标装到系统对应目录。
>
> **AppImage 便携单文件**：脚本检测到 `appimagetool` 已安装时，会在 deb 之外额外把 Qt6 运行库、
> 平台/图片格式插件一并打进 `dist/RockBox_<版本>_<架构>.AppImage`（解压即跑，不依赖系统 Qt6）；
> 未安装 `appimagetool` 时自动跳过，只产出 deb。AppImage 同样不打包 JRE，运行游戏仍需自备 Java 21。

> 进度：Linux 核心业务层已编译通过、离线自测全绿；Qt 界面已复刻实例 / 下载中心 / 账号 / 设置四页，
> 深浅两套 QSS 圆角与三态动效对齐旧版。
>
> 已在 Linux（无头软件渲染）端到端实跑验证：
> - 联网安装 1.21.4 客户端 + 库 + 资源，按当前平台选 natives（`.so`，不再混进 Windows `.dll`）；
> - Java 21 拉起客户端，进入主菜单并进入单人世界，地形 / 天空 / HUD / 物品栏正常渲染；
> - Fabric 0.20.1 加载器拉起：按 `group:artifact` 合并去重同名库，Mixin / MixinExtras 注入正常；
>   第三方模组（含嵌套 jar 的 JiJ 附属）经实例 `mods/` 扫描加载，Fabric API 依赖满足后 55 个 mod 进入主菜单。
> - Forge 54.1.6（MC 1.21.4）安装器在 Linux 实跑：profile `1.21.4-forge-54.1.6`，
>   引导库与 client 包进 classpath，真实启动进入主菜单，底部显示 `Forge 54.1.6 (2 mods loaded)`，`Mods` 按钮存在。
> - NeoForge 21.4.161（MC 1.21.4）安装器在 Linux 实跑并进入主菜单，底部显示 `NeoForge 21.4.161 (2 mods)`，
>   `Mods` 按钮存在。注意：NeoForge 的客户端由安装器产出的 srg.jar（production client provider）提供，
>   原版 `versions/<mc>/<mc>.jar` 不能再进类路径——否则 ModLauncher 11 会把它当成第二个自动模块
>   （纯数字版本文件名推导成 `_<mc>._<mc>._<mc>`），与显式 `minecraft` 模块在 `net.minecraft.obfuscate`
>   包上冲突，启动抛 `ResolutionException`。启动器已按 mainClass（`bootstraplauncher`）识别 NeoForge 并排除该 jar。
> - Quilt 0.30.2（MC 1.21.4）安装器在 Linux 实跑并进入主菜单，底部显示 `Quilt Loader 0.30.2 (Modded)`，
>   mainClass 为 `org.quiltmc.loader.impl.launch.knot.KnotClient`。实跑中修掉一个跨版本继承库的去重 bug：
>   父版本的普通库与同 group:artifact 的 `natives-linux` 原生库原本只按 group:artifact 判重，原生库被当成
>   重复项丢弃，natives 目录为空、启动时找不到 `.so`；现按 group:artifact + classifier 双重判重，原生库保留。
> - Linux 打包：deb 目录结构、依赖声明、ldd 无缺失库、offscreen 冒烟通过；AppImage 便携包已实际产出，
>   解压后 offscreen 冒烟存活（无 FUSE 环境以 `--appimage-extract` 方式验证）。
>
> 已知遗留与待办：
> - Windows 原生分支的本轮改动未回编验证；Linux 自动更新机制未接入；
>   第三方模组在世界内的实际玩法（移动 / 破坏放置 / 存档退出重进）未逐项测。
