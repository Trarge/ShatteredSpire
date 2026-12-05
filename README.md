# ShatteredSpire（破碎尖塔）

基于 Cocos2d-x 3.17.2 的 C++ 卡牌 Roguelike 课程项目。

当前仓库处于纵向切片开发阶段：Windows 工程可以编译运行，主菜单、卡牌数据模型和战斗回合骨架已经建立；角色、敌人、奖励、地图与联机玩法仍在开发中。

![主菜单](docs/screenshot.png)

## 当前进度

| 模块 | 状态 | 说明 |
| --- | --- | --- |
| Windows 构建与启动 | 已完成 | VS 2026 + Win32/x86，Debug 和 Release 预设 |
| 主菜单 | 已完成 | 标题、背景、状态显示与键盘输入 |
| 全局状态与本局数据 | 已完成 | `GameManager`、`GameState`、`RunState` |
| 随机系统 | 已完成 | 固定种子可复现，支持区间随机、概率与洗牌 |
| 卡牌数据 | 已完成基础版本 | `CardId`、`CardDef`、`CardInstance`、`CardDatabase` |
| 战斗框架 | 部分完成 | 牌堆移动、抽牌、回合切换与能量框架已建立 |
| 卡牌结算 | 未完成 | `Battle::playCard()` 尚未扣费和执行效果 |
| 角色、敌人、遗物 | 未完成 | 目前只有数据结构占位 |
| 地图、奖励、结算界面 | 未完成 | 场景文件已预留 |
| 局域网双人联机 | 未开始 | 应在单机战斗稳定后实现 |

## 环境要求

- Cocos2d-x **3.17.2**
- Cocos2d-x 第三方依赖 **v3-deps-158**
- Visual Studio 2026，安装“使用 C++ 的游戏开发”和 Windows SDK
- CMake 3.20 或更高版本
- Python 3，用于还原引擎和运行工具脚本

引擎源码和预编译依赖体积较大，不进入 Git。目标平台必须为 **Win32/x86**，因为当前第三方预编译库只有 32 位版本。

## 首次配置

克隆仓库后，在项目根目录还原引擎：

```powershell
python tools\bootstrap-engine.py
```

脚本会下载并解压：

```text
coco2d-x/
├── cocos/              Cocos2d-x 3.17.2 引擎源码
├── external/           v3-deps-158 第三方依赖
└── .engine-version     引擎与依赖版本标记
```

如果网络无法直接访问 GitHub，可先使用 Steam++ 等 GitHub 加速工具或代理恢复连接，或按 `docs/SETUP.md` 中的版本信息从镜像还原。不要提交 `coco2d-x/`。

## 构建与运行

### 方式一：Visual Studio（推荐）

1. 使用 Visual Studio 以“打开文件夹”的方式打开项目根目录。
2. 选择 CMake 预设 **ShatteredSpire Win32 Debug**。
3. 等待 CMake 配置完成。
4. 选择菜单“生成 → 生成全部”。
5. 运行生成的 `ShatteredSpire.exe`。

CMake 会生成：

```text
out\build\win32-debug\ShatteredSpire.slnx
out\build\win32-debug\bin\ShatteredSpire\Debug\ShatteredSpire.exe
```

Release 构建使用预设 **ShatteredSpire Win32 Release**，产物位于：

```text
out\build\win32-release\bin\ShatteredSpire\Release\ShatteredSpire.exe
```

### 方式二：VS Developer PowerShell

在 Visual Studio 的 Developer PowerShell 中执行：

```powershell
cmake --preset win32-debug
cmake --build --preset win32-debug --parallel 1
```

Release 构建：

```powershell
cmake --preset win32-release
cmake --build --preset win32-release --parallel 1
```

首次完整编译 Cocos2d-x 时间较长。若并行编译出现 `cl.exe D8040`，使用 `--parallel 1` 进行单进程编译。

### 方式三：旧构建脚本

已配置好 Visual Studio 环境时，也可运行：

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

当前推荐的入口仍是 `CMakePresets.json`，因为该文件明确固定了 Win32/x86 与 Visual Studio 2026。

## 操作说明

目前主菜单支持：

- 鼠标点击 `ADVANCE STATE`
- 按空格或 Enter 切换状态文字

当前实现只验证菜单和状态机显示，尚未真正进入战斗场景。

## 目录结构

```text
ShatteredSpire/
├─ Classes/
│  ├─ AppDelegate.*          应用入口、窗口与首个场景
│  ├─ Battle/                战斗回合、牌堆与出牌框架
│  ├─ Card/                  卡牌 ID、定义、实例和静态数据库
│  ├─ Character/             角色数据（待实现）
│  ├─ Enemy/                 敌人数据与意图（待实现）
│  ├─ Relic/                 遗物数据与触发逻辑（待实现）
│  ├─ Map/                   冒险路线（待实现）
│  ├─ Core/                  GameManager、GameState、RunState、RNG
│  └─ Scenes/                菜单及预留的场景类
├─ Resource/                 运行时资源
├─ proj.win32/               Windows 入口和图标资源
├─ proj.android/             Android 工程结构
├─ tools/                    引擎引导、编码与 IntelliSense 工具
├─ docs/SETUP.md             环境、版本与构建踩坑记录
├─ CMakePresets.json         Win32 Debug/Release 构建预设
└─ build.ps1                 备用命令行构建脚本
```

以下目录由本地生成，不进入 Git：

```text
coco2d-x/
out/
build/
.vs/
```

## 开发约定

### CMake 文件登记

- 新增 `.cpp` 必须加入 `CMakeLists.txt` 的 `GAME_SOURCE`。
- 新增 `.h` 建议加入 `GAME_HEADER`，便于 Visual Studio 显示和团队维护。
- 不要直接修改 `out/` 下自动生成的 `.vcxproj` 或 `.slnx`。
- 修改 `CMakeLists.txt` 后必须重新运行 CMake configure。

### 代码职责

- `CardDef` 保存卡牌模板，不保存玩家手牌或当前战斗状态。
- `CardInstance` 只保存卡牌 ID 与实例状态。
- `CardDatabase` 只提供静态卡牌查询，不执行效果。
- `Battle` 负责能量、手牌、牌堆、目标和战斗结算。
- UI 场景负责显示和输入，不复制战斗规则。

### Git 协作

- 每位成员使用独立功能分支并在本地提交。
- 每次提交应聚焦一个模块，避免把无关改动混入同一提交。
- 合并前至少完成一次本地 Win32 Debug 构建。
- 课程提交前应保留每位成员可核查的提交记录。

## 课程提交提醒

- 原生目标平台只使用 Cocos2d-x C++，不要与 Cocos Creator 项目混淆。
- 提交物需包含源码、可执行程序、运行资源、README 和设计文档。
- 使用了 AI 辅助生成的代码时，应按课程要求提交对话记录，并在文档中注明受影响模块和负责成员。
- 当前 README 描述的是开发中版本；完成基础功能后需更新功能清单、C++ 特性说明、类图和测试方法。

## 相关文档

- [环境与构建细节](docs/SETUP.md)
- [Cocos2d-x 官方文档](https://docs.cocos2d-x.org/)
- [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html)
