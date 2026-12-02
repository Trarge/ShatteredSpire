# ShatteredSpire（破碎尖塔）

基于 cocos2d-x 的卡牌 Roguelike 工程骨架，Windows 桌面已可直接编译运行，Android 工程结构已预留。

![主菜单](docs/screenshot.png)

## 快速开始

```powershell
# 1) 首次：拉取引擎（仓库里不存引擎，见 .gitignore）
python tools\bootstrap-engine.py

# 2) 构建（Release / Win32）
powershell -ExecutionPolicy Bypass -File build.ps1

# 3) 运行
.\build\bin\ShatteredSpire\Release\ShatteredSpire.exe
```

或直接用 Visual Studio 打开 `build\ShatteredSpire.slnx`（由 CMake 生成）。

## 版本约定

具体版本号只在 [docs/SETUP.md](docs/SETUP.md#2-版本策略单一来源避免各处写死) 的表格里维护一份，
这里不重复，以免改漏。三条硬性规则：

| 规则 | 由谁保证 |
| --- | --- |
| 引擎版本必须匹配（当前钉死在 `CMakeLists.txt` 的 `SP_COCOS2DX_VERSION`） | CMake configure 断言 |
| CMake 版本不得低于 `SP_MIN_CMAKE_VERSION` | CMake configure 断言 |
| 目标平台必须是 Win32（x86），第三方预编译库只有 x86 | CMake configure 断言 + `build.ps1` 固定 `-A Win32` |
| Visual Studio 版本不写死 | `build.ps1` 让 CMake 选本机默认生成器 |

换机器时不需要改脚本：装了哪个 VS，CMake 就用哪个。

## 目录结构

```
ShatteredSpire/
├─ Classes/              游戏代码（GAME_SOURCE 在 CMakeLists.txt 中登记）
│  ├─ AppDelegate.*      应用入口、分辨率、首个场景
│  ├─ Core/              GameManager / GameState（已有骨架）
│  ├─ Scenes/            MainMenuScene（当前唯一场景）
│  ├─ Card/              卡牌
│  ├─ Character/         角色
│  ├─ Enemy/             敌人
│  ├─ Relic/             遗物
│  ├─ Map/               地图
├─ Resource/             运行时资源（构建后复制到 exe 同级的 Resources/）
├─ proj.win32/           Win32 入口 main.cpp、图标资源（源码，须入库）
├─ proj.android/         Android 工程（Gradle + 复用根 CMakeLists；源码须入库）
├─ coco2d-x/             引擎源码 + 第三方预编译库（不入库，用脚本还原）
├─ build/                CMake 构建目录（不入库）
├─ build.ps1             一键构建脚本
├─ tools/
│  ├─ bootstrap-engine.py     引擎引导（下载 + 解压 + 写版本标记）
│  └─ normalize-encoding.py   编码检查 / 转 UTF-8
└─ docs/SETUP.md         版本策略、构建细节、踩坑记录
```
