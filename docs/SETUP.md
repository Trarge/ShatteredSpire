# 环境搭建与构建说明

本文记录 `ShatteredSpire` 的 cocos2d-x 3.17.2 环境配置结果、构建方式，以及本机验证时踩到的坑。

---

## 1. 结论（已完成的部分）

| 项 | 状态 | 说明 |
| --- | --- | --- |
| 引擎源码 `coco2d-x/` | ✅ 已就位 | cocos2d-x 3.17.2（tag `cocos2d-x-3.17.2`），约 5900 个文件 |
| 第三方依赖 `coco2d-x/external/` | ✅ 已就位 | 官方 `v3-deps-158` 预编译包（含头文件与 `.lib/.dll`） |
| Windows 工程（CMake → VS 18） | ✅ 已生成 | `build/ShatteredSpire.slnx`，Win32 平台 |
| Release 构建 | ✅ 通过 | 产物 `build/bin/ShatteredSpire/Release/ShatteredSpire.exe` |
| Debug 构建 | ✅ 通过 | 产物 `build/bin/ShatteredSpire/Debug/` |
| 实际运行 | ✅ 通过 | 960×640 窗口，60 FPS，截图见 `docs/screenshot.png` |
| Android 工程 `proj.android/` | ⚠️ 已预留、未验证 | 本机没有 Android SDK / NDK / JDK 8，见第 6 节 |

## 2. 版本策略（单一来源，避免各处写死）

| 组件 | 版本 | 策略 | 定义 / 校验位置 |
| --- | --- | --- | --- |
| cocos2d-x 引擎 | **3.17.2** | 钉死；不一致直接 configure 失败 | `CMakeLists.txt` 的 `SP_COCOS2DX_VERSION` ↔ `coco2d-x/.engine-version` |
| 第三方依赖 | **v3-deps-158** | 跟随引擎 `external/config.json` | `tools/bootstrap-engine.py` |
| CMake | **≥ 3.6**（已验证 4.4.0） | 钉死并断言 | `SP_MIN_CMAKE_VERSION` |
| 目标平台 | **Win32 / x86** | 钉死并断言；64 位配置直接报错 | `CMAKE_SIZEOF_VOID_P` 检查 |
| Visual Studio | **不写死** | 交给 CMake 取本机默认（即已安装的最新 VS），可 `-Generator` 覆盖 | `build.ps1` |
| Python | 3.x | 仅引导脚本使用 | — |

本机实测：VS 18 Community（MSVC 14.52.37025）、Windows SDK 10.0.26100、CMake 4.4.0、Python 3.14。

> 想换引擎版本：改 `tools/bootstrap-engine.py` 顶部的 `ENGINE_VERSION` 后
> `python tools\bootstrap-engine.py --force`。若要沿用现有引擎强行继续，
> 可加 `-DSP_ALLOW_ENGINE_VERSION_MISMATCH=ON`（不保证能编过）。
> 64 位目标同理，逃生开关是 `-DSP_ALLOW_64BIT=ON`。

## 3. 构建方式

### 3.1 一键脚本

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1            # Release
powershell -ExecutionPolicy Bypass -File build.ps1 -Config Debug
powershell -ExecutionPolicy Bypass -File build.ps1 -Run       # 构建后启动
powershell -ExecutionPolicy Bypass -File build.ps1 -Clean     # 清理重建
```

> 直接双击/在当前会话执行 `.ps1` 可能被 ExecutionPolicy 拒绝（本机默认策略为 Restricted），
> 用上面的 `-ExecutionPolicy Bypass -File` 形式最稳。

### 3.2 手工命令

```powershell
# 生成器交给 CMake 选（本机会选中已安装的最新 VS）
cmake -S . -B build -A Win32
# 或显式指定生成器
cmake -S . -B build -A Win32 -G "Visual Studio 17 2022"

cmake --build build --config Release --target ShatteredSpire
```

> `-A Win32` 不能省：不写就是 x64，会触发 `CMakeLists.txt` 里的平台断言并直接报错。

### 3.3 Visual Studio

打开 `build/ShatteredSpire.slnx`（VS 18 用 slnx 格式，VS 17 及更早生成 `build/ShatteredSpire.sln`），
选择 `Release | Win32` 后 **生成 ShatteredSpire** 即可。
注意必须重新运行一次 CMake configure（或删掉 `build/`）后，新增的源文件才会出现在工程里，
因为源文件列表来自根 `CMakeLists.txt` 的 `GAME_SOURCE` / `GAME_HEADER`。

### 3.4 VS Code（IntelliSense 与编译是两套东西）

**现象**：MSVC 编译通过，编辑器里却满屏红色波浪线（`cocos2d.h`、`std::` 未定义等）。

**原因**：编译走 CMake → `.vcxproj` → MSBuild，include 路径由 CMake 写进工程文件；
而 VS Code 的 C/C++ 扩展是另一个语言服务器，默认只有一份手写的 `includePath`，
既不知道 `coco2d-x/external/*` 这 30 多个第三方目录，也不知道 `WIN32`、`CC_STATIC` 这些宏。

**做法**：`tools/gen-intellisense.py` 从 `build/ShatteredSpire.vcxproj` 里原样抽取
`AdditionalIncludeDirectories` 与 `PreprocessorDefinitions`，生成 `.vscode/c_cpp_properties.json`
（38 个目录 / 12 个宏，`intelliSenseMode: windows-msvc-x86`，`compilerPath` 指向实际 `cl.exe`），
让编辑器看到的世界与编译器一致。

```powershell
python tools\gen-intellisense.py            # 默认 Release|Win32 的宏
python tools\gen-intellisense.py --config Debug
```

生成后执行一次 **“C/C++: Reset IntelliSense Database”**（或重载窗口）即可。
改了 `CMakeLists.txt` 的 include 目录后需要重新生成一次。

> 另外：本机装了 `C/C++ Compile Run` 扩展，它按 `c-cpp-compile-run.cpp-compiler`
> 指向 `D:\MinGW\bin\g++.exe` 单独编译单文件 —— 对本工程无效（缺引擎库与链接参数）。
> 构建请用 `Ctrl+Shift+B`（`.vscode/tasks.json` 里的 `build (Release)` 任务）或 `build.ps1`。

## 4. 关键配置决策（以及原因）

1. **平台固定 Win32（x86），不是 x64。**
   `v3-deps-158` 里的第三方库只有 x86 版本（`dumpbin` 显示 `14C machine (x86)`），
   用 x64 会在链接阶段报 `LNK1112: module machine type 'x86' conflicts with target machine type 'x64'`。
   纯 2D 游戏没有 64 位需求，官方模板同样只给 Win32。
   `CMakeLists.txt` 因此在 configure 阶段就对 64 位配置 `FATAL_ERROR`，不让问题拖到链接期。

2. **根 `CMakeLists.txt` 由桌面与 Android 共用。**
   `proj.android/app/build.gradle` 里 `cmake { path "../../CMakeLists.txt" }` 指向同一个文件，
   因此新增源文件只登记一次。

3. **源码统一 UTF-8。**
   `GameManager.h` / `GameState.h` 原本是 GBK 编码（中文注释），已转为 UTF-8；
   同时给游戏目标加了 `/utf-8` 编译选项，避免 MSVC 按本地代码页（936）误读。
   新增 `.cpp/.h` 请保持 UTF-8。

4. **不要给 CMake 传 `-DCMAKE_POLICY_VERSION_MINIMUM`。**
   在 PowerShell 里该参数会被拆成 `3` 传进去，导致
   `Invalid CMAKE_POLICY_VERSION_MINIMUM value "3"` 且被写进 `CMakeCache.txt`，
   之后即使去掉参数也会继续报错——必须删掉 `build/` 重新 configure。
   引擎自身的 `cmake_minimum_required(VERSION 3.6)` 在 CMake 4.4 下是合法的，无需额外处理。

5. **`Resource/`（单数）作为资源目录。**
   引擎模板用的是 `Resources/`，本工程沿用原有的 `Resource/`，并在 `CMakeLists.txt` 中通过
   `GAME_RES_FOLDER` 指定；构建后会复制到 `exe 同级/Resources/`（运行时搜索路径）。

6. **版本靠断言，不靠口头约定。**
   `CMakeLists.txt` 里有三道检查，任一不满足就在 configure 阶段停下：
   ① `CMAKE_VERSION >= 3.6`；② 引擎版本与 `coco2d-x/.engine-version` 一致；
   ③ 目标平台为 32 位。这样换机器、换 VS、误删 `external/` 时都能立刻定位，而不是编译到一半才炸。

## 5. 运行时注意

- exe 依赖同目录下的若干 DLL（`glew32.dll`、`OpenAL32.dll`、`libcurl.dll` 等），
  CMake 里的 `cocos_copy_target_dll` 会自动复制，**不要单独把 exe 拷走**。
- 资源目录为空时也能启动（当前界面全部使用系统字体绘制），后续把图片/音频放进 `Resource/` 即可。
- 控制台没有输出是正常的：Win32 目标为 Windows 子系统，日志默认走 `OutputDebugString`。

## 6. Android（预留，未验证）

结构已按引擎模板搭好，**但没有在本机跑通过**，因为缺少工具链：

| 依赖 | 建议版本 | 备注 |
| --- | --- | --- |
| JDK | **8** | `AGP 3.1.0 + Gradle 4.6` 不支持更新的 JDK（本机是 JDK 21，不满足） |
| Android SDK | platform 28 / build-tools 28.x | 与 `gradle.properties` 中 `PROP_*_SDK_VERSION` 对应 |
| Android NDK | r19c 或 r21e | 需设置 `ANDROID_NDK_ROOT` |

配置入口：

- `proj.android/settings.gradle` —— 把 `:libcocos2dx` 指向 `coco2d-x/cocos/platform/android/libcocos2dx`
- `proj.android/gradle.properties` —— SDK 版本、ABI（默认 `armeabi-v7a:arm64-v8a`）、`PROP_BUILD_TYPE=cmake`
- `proj.android/app/AndroidManifest.xml` —— 包名 `com.shatteredspire`，`android.app.lib_name=ShatteredSpire`
- `proj.android/app/jni/main.cpp` —— JNI 入口（`cocos_android_app_init`）
- `proj.android/app/jni/Android.mk` —— 备用 ndk-build 路线（与 CMake 路线二选一）

构建命令（工具链就绪后）：

```powershell
cd proj.android
.\gradlew.bat assembleDebug
```

> 原模板用 `jcenter()` 拉依赖，该仓库已下线，已改为 `mavenCentral()`。
> 若后续要升级到 AGP 7/8，需要同时改写引擎内
> `coco2d-x/cocos/platform/android/libcocos2dx/build.gradle`（补 `namespace`、升级 DSL）。

## 7. 引擎来源与还原

引擎目录不入库（见 `.gitignore`），还原方式：

```powershell
python tools\bootstrap-engine.py          # 下载源码 + 第三方依赖并解压到 coco2d-x/
python tools\bootstrap-engine.py --force  # 强制重装
```

脚本来源：

- 引擎：`https://codeload.github.com/cocos2d/cocos2d-x/zip/refs/tags/cocos2d-x-3.17.2`
- 依赖：由引擎 `external/config.json` 里的 `v3-deps-158` 决定
  （`https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/archive/v3-deps-158.zip`）

引擎源码本身**未做任何修改**；只在 `external/` 下补充了第三方依赖，并把 `fbx-conv` 移到 `tools/`。

脚本结束时会在 `coco2d-x/.engine-version` 写入：

```
engine=3.17.2
deps=v3-deps-158
source=https://codeload.github.com/cocos2d/cocos2d-x/zip/refs/tags/cocos2d-x-3.17.2
installed_at=2026-12-02
```

CMake 读取其中的 `engine=` 做版本一致性校验；手工拷贝引擎进来（没有这个文件）只会得到
一条 WARNING 并跳过校验，不会阻断构建。

## 8. 下一步建议

1. 在 `Classes/Scenes/` 下按 `GameState` 建场景：`CharacterSelectScene`、`MapScene`、`BattleScene`、`RewardScene`，
   由 `GameManager` 统一跳转（当前 `MainMenuScene` 已用按钮演示了状态流转）。
2. 抽一个 `SceneRouter`（或给 `GameManager` 加 `switchTo(state)`），避免场景间互相 `#include`。
3. 卡牌/遗物数据建议先用 JSON（`Resource/data/`）描述，用 `FileUtils::getStringFromFile` 读取，
   避免把数值硬编码进 `Classes/Card`。
