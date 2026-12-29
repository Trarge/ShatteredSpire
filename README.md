# ShatteredSpire（破碎尖塔） · 程序设计范式期末项目

基于 **Cocos2d-x 3.17.2 / C++14** 的卡牌 Roguelike 游戏。玩家选择角色、构筑牌组，穿越三章尖塔；支持单机爬塔，也支持最多 5 名玩家在局域网合作挑战电脑。提交包提供可直接运行的 Windows 和 Android 版本，答辩演示无需编译；仓库同时保留完整源码与可复现的构建流程。

- PC：Windows / Win32（x86 Release）
- 安卓：Debug APK，当前版本 **1.1**（versionCode 2）
- 联机：Node.js WebSocket 中继 + 房主权威结算

## 1. 快速运行

### 1.1 Windows 快速启动

1. 在 Windows 10 或 11 上将整个提交包 ZIP 解压到可写目录，例如 `D:\Games`。请勿直接在压缩包里运行，也不要单独移动 EXE。
2. 打开解压后的文件夹，双击 **ShatteredSpire.exe**。同级的 DLL 和 `Resources` 文件夹需保留原位。
3. 单机选择开始游戏、选择角色，点击地图底部高亮节点进入战斗。单机无需安装 Node.js，也无需启动服务器。

### 1.2 Android 安装与版本

安卓安装包位于提交包的 `Android/ShatteredSpire-1.1-debug.apk`，为 1.1 调试版，适用于支持 armeabi-v7a 的设备。仅支持 64 位应用的手机无法安装此包。

1. 将 APK 复制到手机，用系统文件管理器打开，按系统提示安装并启动 ShatteredSpire。手机不需要复制 Windows DLL 和 Resources。
2. 触摸选牌和选择目标，点击结束回合。联机时手机和电脑连接同一局域网，手机填写中继电脑的局域网地址。
3. 随包 APK 为 2026-12-27 的 1.1（versionCode 2）构建。若演示需要展示源码中的最新调整，建议优先使用随包 Windows 版，或按第 5 节从源码重新构建 Android APK。

## 2. 操作说明

| 场景 | 操作 |
| --- | --- |
| 主菜单 | 鼠标点击按钮；按 `Space` / `Enter` 开始游戏；`Esc` 关闭设置或退出 |
| 地图 | 点击金色高亮节点，沿连线前进；营火可选择回血或升级一张牌 |
| 出牌 | 点击手牌，或按数字键 `1`–`9` 选牌；单体攻击指向敌人查看伤害，点击目标出牌；无目标牌按界面提示打出 |
| 回合 | 查看敌人意图和剩余能量；点击「结束回合」或按空格、Enter；联机按玩家顺序行动 |
| 查看与取消 | 按 `D` 查看牌组；`Esc` 取消选择、关闭面板或打开菜单；设置中可调整显示模式和音量 |
| 战后 | 点击卡牌奖励，从本次胜利固定的三张候选牌中选一张并确认，也可跳过；金币和遗物自动结算 |
| 联机大厅 | 填服务器地址和昵称 → 连接服务器 → 创建 / 加入房间 → 准备 → 房主开始 |

## 3. 玩法内容

### 角色与牌组

| 角色 | 初始生命 | 初始能量 | 初始牌组 |
| --- | --- | --- | --- |
| 铁甲战士 | 80 | 3 | 打击 ×5、防御 ×4、重击 ×1 |
| 静默猎手 | 70 | 3 | 打击 ×5、防御 ×5、毒刃 ×1 |

- 铁甲战士已实现较完整的卡池（75 张：攻击 32、技能 28、能力 15）。
- 静默猎手卡池已补齐：`silent.json` 共 74 张（含初始牌「毒刃」；打击 / 防御与铁甲战士共用），覆盖官方 75 张猎手牌池的攻击 / 技能 / 能力、小刀、中毒、弃牌与延迟生效机制。
- 卡牌支持攻击 / 技能 / 能力 / 状态 / 诅咒，以及升级、消耗、费用修正、状态效果等。
- **联机开局时每位玩家额外获得 1 张「玻璃球」**；单机开局没有这张牌。

### 战斗

- 回合制战斗：每回合 3 点能量，抽 5 张牌，手牌上限 10。
- 牌堆包括抽牌堆、手牌、弃牌堆、消耗堆；回合结束自动弃掉手牌。
- 支持力量、敏捷、易伤、虚弱、中毒等状态和多种遗物触发。
- 有敌人意图显示、出牌伤害预览，以及受击 / 格挡 / 治疗 / 回合等画面与音效反馈。
- 战斗胜利后进入奖励结算；战败进入结算失败画面；击败第三章 Boss 通关。

### 地图与成长

- 三章地图推进：每章路线更长（行数 8 → 9 → 10），列数与分支路线也逐章增加；血量、金币收益和遗物稀有度随章节提升。
- 节点类型：战斗、精英、营火、宝箱、Boss、商店（商店暂未开放）。
- **营火**：每个玩家可以选择回复最大生命的 30% 或永久升级牌组中的一张牌；联机时支持多人分别选择并同步。
- 宝箱获得遗物会弹出遗物图标、名称和效果；地图界面顶部也显示当前遗物栏。
- 目前有 16 件遗物（普通 5、罕见 5、稀有 3、初始 2、Boss 1）。
- 支持单机自动存档 / 继续游戏、固定种子可复现，以及跨章节存档。
- 每章结束进入下一章前需要确认；第三章击败 Boss 后进入通关结算。

### 怪物与遭遇

- 共 17 种敌人：小怪 10、精英 3、Boss 4。
- 敌人在数据中用 `role` 区分 `normal` / `elite` / `boss`，各节点只从对应等级池中选遭遇。
- 26 组人工搭配的遭遇组合：小怪 16 组、精英 6 组、Boss 4 组。
- Boss 分别为：熔岩巨像、腐沼母巢、铁血督军、粘液之王。
- 精英 / Boss 有额外血量倍率；进入新章节后普通、精英、Boss 的血量和金币收益继续按章节成长。
- 联机与单机使用相同的遭遇组合；联机时不会只刷第一只怪，整组敌人都会按玩家人数倍率同时放大生命和伤害。
- 部分小怪会向玩家牌堆塞入负面牌：孢子菇（眩晕，随机插入抽牌堆）、山贼（2 张伤口，加入弃牌堆）、毒蛛（灼烧，加入弃牌堆）、鬼火（疑虑，插入抽牌堆）。敌人行动前会显示「塞入『牌名』」意图。
- 眩晕为虚无状态牌（回合结束消耗）；灼烧在回合结束留在手牌时失去 2 点生命（升级后 4 点）；小刀为本项目生成的 0 费消耗攻击牌（4/6 伤害）。

### 界面、字体与声音

- 全局字体：**Noto Sans SC**（`Resource/fonts/`，SIL OFL 1.1，许可证随附）。
- 4 首循环背景音乐：主菜单、地图、普通战斗、Boss 战斗。
- 10 个音效：按钮 / 地图点击、出牌、敌人受击、玩家受伤、结束回合、胜利、失败、增益、减益、治疗。
- 切换界面时 BGM 会交叉淡入淡出，并按菜单 / 地图 / 战斗 / Boss 调整强弱；同曲目切界面只平滑改变音量。
- 设置界面可调节主音量、音乐、音效（0–100）。
- 应用切后台会暂停音乐，回到前台恢复。
- 已更换自定义游戏图标（Windows ICO 与 Android mipmap）。

## 4. 联机

- 单机同款 3 章进度，最多 **5 名玩家**同时合作，模式为 `COOP_VS_CPU`。
- 架构：客户端连接 Node.js 中继服务器，房主客户端负责战斗权威结算，其余客户端接收状态快照。
- 支持创建 / 加入房间、准备、房主开始、地图节点选择、奖励选牌、营火选择、章节推进、联机奖励同步。
- 支持断线宽限和访客重连（重连凭证保存在本地）。
- 联机开局每人的初始牌组都会加入 1 张玻璃球。

### 启动中继服务器

从仓库运行时，在仓库根目录执行：

```powershell
cd server
npm install
npm start
```

从提交包运行时，在中继电脑上双击 **StartRelay.cmd**，保留窗口。提交包已附带 `ws` 8.23.1，无需现场下载 npm 依赖；也可以在包根目录执行 `node server\src\index.js`。仅需启动一份中继。默认监听：

```text
ws://0.0.0.0:34567
```

### 联机准备与演示

1. 所有电脑使用同一份提交包并接入同一局域网；手机安装提交包中的 Android APK，连接同一局域网。选一台电脑运行中继，其他客户端不需要安装 Node.js。
2. 中继电脑安装 [Node.js](https://nodejs.org/) 24，确认命令行执行 `node -v` 有版本输出。提交包中已附带 `ws` 8.23.1，无需现场下载 npm 依赖。
3. 在中继电脑上双击 **StartRelay.cmd**，保留窗口。服务监听 TCP 34567。也可以在包根目录执行 `node server\src\index.js`。仅需启动一份中继。
4. 中继电脑执行 `ipconfig`，查看当前无线或以太网适配器的 IPv4 地址。如有防火墙提示，仅允许可信专用网络访问。不要使用隔离客户端的访客网络。
5. 各端启动游戏，进入联机大厅，填写不同昵称。中继电脑上的客户端填 `ws://127.0.0.1:34567`。其他电脑填中继的局域网地址，例如 `ws://192.168.1.10:34567`，请替换示例 IP。安卓端填写中继电脑的局域网 IP，不能填 `127.0.0.1`。
6. 全员连接服务器。房主创建房间，队友输入房间码加入。队员准备后由房主开始，选择角色并确认。进入地图后核对两端路线，选择同一节点进入战斗。
7. 演示结束后退出游戏，在中继窗口按 Ctrl+C 停止服务。连接失败时先检查中继窗口、地址、端口与局域网互通。若提示端口占用，检查是否已启动中继。

> 说明：安卓端与电脑端联机互通。

## 5. 开发环境与构建

### 5.1 环境要求

- Windows 10/11
- Visual Studio 2026，安装「使用 C++ 的桌面开发」、Windows SDK
- CMake 3.20+（项目 CMakePresets 使用 Visual Studio 18 2026 生成器）
- Python 3（用于还原 Cocos2d-x 引擎）
- Node.js（仅运行联机服务器时需要）
- Android（可选）：JDK 8、Gradle 4.6、Android Gradle Plugin 3.1.0、Android SDK platform 28 / build-tools 28.0.3、NDK r19c

Cocos2d-x 源码与预编译依赖不进入 Git。Windows 目标固定为 **Win32 / x86**，因为第三方预编译库只有 32 位版本。

### 5.2 本次构建环境

| 项目 | 版本 / 说明 |
| --- | --- |
| 客户端 | Windows，C++14，Win32 / x86 Release |
| 编译工具 | Visual Studio 2026，MSVC 19.52，Windows SDK 10.0.26100.0 |
| 引擎 | Cocos2d-x 3.17.2，预编译依赖 v3-deps-158 |
| 构建工具 | CMake 4.4.0，Python 3.14.10 |
| 安卓 | JDK 8，Gradle 4.6，Android Gradle Plugin 3.1.0，SDK 28，Build Tools 28.0.3，NDK r19c |
| 联机中继 | Node.js 24.12.0，ws 8.23.1 |

### 5.3 首次配置

在仓库根目录还原引擎：

```powershell
python tools\bootstrap-engine.py
```

会生成以下只在本地的目录：

```text
coco2d-x/
├── cocos/
├── external/
└── .engine-version
```

### 5.4 构建 Windows（PC）

推荐使用一键脚本（默认 Release）：

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

常用参数：

```powershell
.\build.ps1 -Config Debug    # Debug 构建
.\build.ps1 -Clean           # 删除 build/ 后重新 configure
.\build.ps1 -Run             # 构建后直接启动
```

Release 产物：

```text
build\bin\ShatteredSpire\Release\ShatteredSpire.exe
```

也可以使用 `CMakePresets.json` 中的 `win32-debug` / `win32-release` 预设（要求本机装有对应的 Visual Studio 生成器）。新增或删除 `Resource/` 文件后如果资源没有同步，可重新执行一次 CMake configure。

### 5.5 构建 Android

在已配置好 JDK 8、Android SDK 和 NDK（`ANDROID_HOME` / `ANDROID_NDK_ROOT`）的环境中：

```powershell
cd proj.android
.\gradlew.bat assembleDebug -PPROP_BUILD_TYPE=ndk-build -PPROP_APP_ABI=armeabi-v7a
```

当前已验证的路线是 **ndk-build + armeabi-v7a**；`gradle.properties` 里的默认值可能仍写着 cmake，使用上面的 `-P` 参数覆盖即可。

APK 输出位置：

```text
build\a\outputs\apk\debug\ShatteredSpire-debug.apk
```

版本号配置在 `proj.android/app/build.gradle`：当前 `versionName "1.1"`、`versionCode 2`，应用名为 `ShatteredSpire`。

### 5.6 从提交包源码重新构建

提交包的 `source` 收录 Windows 客户端源码和构建脚本。为避免重复打包，游戏资源只有一份，位于包根 `Resources`。引擎源码与预编译依赖由脚本联网还原。首次构建时，在解压包根目录打开 PowerShell 执行：

```powershell
Copy-Item -LiteralPath .\Resources -Destination .\source\Resource -Recurse
Set-Location .\source
python .\tools\bootstrap-engine.py
cmake -S . -B build -G "Visual Studio 18 2026" -A Win32
cmake --build build --config Release --target ShatteredSpire
.\build\bin\ShatteredSpire\Release\ShatteredSpire.exe
```

第一行仅首次需要，运行前确认 `source` 下尚无 `Resource` 目录。后续修改代码后在 `source` 目录重新执行构建命令即可。中继使用 JavaScript，无需编译；如需从锁文件恢复依赖，在 `server` 目录执行 `npm ci`，然后执行 `npm start`。

Android 工程位于提交包的 `source/proj.android`。在 `source/proj.android/local.properties` 中设置 `sdk.dir` 和 `ndk.dir`，在 PowerShell 执行：

```powershell
.\gradlew.bat "-PPROP_BUILD_TYPE=ndk-build" "-PPROP_APP_ABI=armeabi-v7a" :ShatteredSpire:assembleDebug
```

产物目录为 `source/build/a/outputs/apk/debug`。

## 6. 目录结构

```text
ShatteredSpire/
├─ Classes/
│  ├─ AppDelegate.*       应用入口、窗口与启动资源加载
│  ├─ Audio/              Sound.h：BGM / 音效 / 音量 / 淡入淡出
│  ├─ Battle/             战斗回合、牌堆、能量、伤害与效果结算
│  ├─ Card/               卡牌定义、实例、牌组与卡牌数据库
│  ├─ Character/          角色数据
│  ├─ Core/               GameManager、RunState、RunSave、随机数等
│  ├─ Enemy/              敌人数据、角色（小怪/精英/Boss）与遭遇组合
│  ├─ Map/                三章地图生成、节点、营火与进度
│  ├─ Network/            WebSocket 传输、LanSession、联机验证与战斗桥接
│  ├─ Relic/              遗物数据、抽取与触发效果
│  ├─ Rules/              战斗规则扩展（PowerHooks）
│  ├─ Scenes/             主菜单、选人、地图、战斗、奖励、结算、联机大厅
│  └─ UI/                 卡牌视图、状态栏、遗物栏、主题字体、设置等
├─ Resource/
│  ├─ audio/              OGG 背景音乐与音效
│  ├─ fonts/              Noto Sans SC 字体与许可证
│  ├─ data/cards/         卡牌数据（ironclad / silent / colorless / curses / status）
│  ├─ data/enemies/       敌人定义与 encounters.json 遭遇组合
│  ├─ data/characters/    角色数据
│  ├─ data/relics/        遗物数据
│  ├─ starting_decks.json 初始牌组
│  └─ ui/                 界面与卡牌/敌人/角色图片
├─ server/                Node.js WebSocket 中继服务器（src、test、NETWORK_GUIDE.md）
├─ proj.win32/            Windows 入口、rc 与 ICO
├─ proj.android/          Android Gradle 工程
├─ tests/                 回归测试源码（CardRules / DamagePreview / MapGenerator / RelicRewards / RunSave）
├─ docs/                  环境、战斗、联机架构与 UI 文档
├─ tools/                 引擎引导与资源/编码工具
├─ build.ps1              Windows 一键构建脚本
├─ CMakeLists.txt         桌面与 Android 共用 CMake 入口
└─ CMakePresets.json      Win32 Debug/Release 预设
```

提交包中的 `source/` 为仓库源码快照，运行资源统一放在包根 `Resources/`，并附带 `Android/`、`server/`、`ShatteredSpire.exe`、`StartRelay.cmd`、随包 DLL 与 `GIT_HISTORY.md`。

以下目录由本地生成，不进入 Git：

```text
coco2d-x/
build/
out/
proj.android/.gradle/
```

## 7. 文件与许可

- `ShatteredSpire.exe`、同级 DLL 和 `Resources` 组成客户端。运行时产生的存档和个人设置不在提交包中。
- `server` 包含中继源码、依赖及锁文件。启动脚本为 `StartRelay.cmd`。
- 提交包另附 `GIT_HISTORY.md`，记录提交统计、合并记录、完整提交图谱和 Git 核查方法；在仓库中也可直接用 `git log` 查看提交历史。
- 引擎及相关组件许可见 `licenses`，字体许可见 `Resources/fonts/NotoSansSC-LICENSE.txt`，ws 许可见 `server/node_modules/ws/LICENSE`。
- 复现本包版本请使用随包的 `source` 目录；Android APK 位于包内的 `Android/`。

## 8. 相关文档

以下文档位于仓库的 `docs/` 与 `server/` 目录：

- [环境搭建与构建说明](docs/SETUP.md)
- [战斗系统说明](docs/BATTLE.md)
- [联机架构](docs/NETWORK_ARCHITECTURE.md)
- [联机协议与服务器使用指南](server/NETWORK_GUIDE.md)
- [UI 开发记录](docs/UI_TASKS.md)

部分文档是开发过程中的记录，可能落后于当前代码；以根目录 README 和实际源码为准。

## 9. 已知限制

- 静默猎手的一些「选择」类效果（弃牌、夜魇选牌、深谋远虑保留手牌、布局选牌等）目前以随机选择代替选择界面。
- 商店节点尚未开放。
- 少数需要额外选牌的卡牌（武装、头槌、真正的勇气、战吼、二刀流、掘墓）目前以随机选择代替选择界面。
- 灼烧打击在引擎中只支持一次升级；诅咒目前没有牌组移除机制。
- 随包 APK 为 `armeabi-v7a` Debug 版；仅支持 64 位应用的手机无法安装。

## 10. 第三方资源

- Cocos2d-x 3.17.2（引擎）
- Noto Sans SC — SIL Open Font License 1.1，许可证见 `Resource/fonts/NotoSansSC-LICENSE.txt`
- 音频文件为本项目内置的本地合成 OGG 资源
