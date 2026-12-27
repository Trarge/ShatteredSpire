cmake_minimum_required(VERSION 3.6)

# ============================================================================
#  ShatteredSpire - 破碎尖塔
#
#  版本策略（单一来源，勿在别处再写死）：
#    * 引擎版本     SP_COCOS2DX_VERSION   —— 钉死，与 coco2d-x/.engine-version 比对
#    * 最低 CMake   SP_MIN_CMAKE_VERSION  —— 钉死并断言
#    * 目标平台     Win32 / x86           —— 钉死并断言（第三方预编译库只有 x86）
#    * Visual Studio 版本                  —— 不写死，由 build.ps1 自动探测
# ============================================================================

set(SP_COCOS2DX_VERSION     "3.17.2" CACHE STRING "Requires exactly this cocos2d-x engine version")
set(SP_MIN_CMAKE_VERSION    "3.6"    CACHE STRING "Minimum supported CMake version")
set(APP_NAME ShatteredSpire)

# ---------------------------------------------------------------- 断言 1/3
if(CMAKE_VERSION VERSION_LESS SP_MIN_CMAKE_VERSION)
    message(FATAL_ERROR
        "CMake 版本过低：需要 >= ${SP_MIN_CMAKE_VERSION}，当前 ${CMAKE_VERSION}。")
endif()

project(${APP_NAME} VERSION 0.1.0 LANGUAGES CXX)

message(STATUS "[${APP_NAME}] cmake ${CMAKE_VERSION} / generator: ${CMAKE_GENERATOR}")

# ---------------------------------------------------------------- 断言 2/3
set(COCOS2DX_ROOT_PATH ${CMAKE_CURRENT_SOURCE_DIR}/coco2d-x)
set(CMAKE_MODULE_PATH ${COCOS2DX_ROOT_PATH}/cmake/Modules/)

if(NOT EXISTS ${COCOS2DX_ROOT_PATH}/cocos/CMakeLists.txt)
    message(FATAL_ERROR
        "cocos2d-x 引擎缺失：${COCOS2DX_ROOT_PATH}\n"
        "请先执行：python tools/bootstrap-engine.py")
endif()

# .engine-version 由 bootstrap-engine.py 写入；手工放置的引擎可能没有这个文件
set(SP_ENGINE_MARKER ${COCOS2DX_ROOT_PATH}/.engine-version)
if(EXISTS ${SP_ENGINE_MARKER})
    file(STRINGS ${SP_ENGINE_MARKER} _engine_lines REGEX "^engine=")
    if(_engine_lines)
        list(GET _engine_lines 0 _engine_line)
        string(REPLACE "engine=" "" SP_ENGINE_VERSION "${_engine_line}")
        string(STRIP "${SP_ENGINE_VERSION}" SP_ENGINE_VERSION)
    endif()
endif()

if(NOT SP_ENGINE_VERSION)
    message(WARNING
        "未找到 ${SP_ENGINE_MARKER}，跳过引擎版本校验（期望 ${SP_COCOS2DX_VERSION}）。\n"
        "手工安装的引擎请自行确认版本，或运行 tools/bootstrap-engine.py 重新部署。")
elseif(NOT SP_ENGINE_VERSION STREQUAL SP_COCOS2DX_VERSION)
    if(SP_ALLOW_ENGINE_VERSION_MISMATCH)
        message(WARNING
            "引擎版本不匹配：已安装 ${SP_ENGINE_VERSION}，期望 ${SP_COCOS2DX_VERSION}；"
            "按 SP_ALLOW_ENGINE_VERSION_MISMATCH=ON 继续。")
    else()
        message(FATAL_ERROR
            "引擎版本不匹配：已安装 ${SP_ENGINE_VERSION}，本工程要求 ${SP_COCOS2DX_VERSION}。\n"
            "请运行 python tools/bootstrap-engine.py --force 重装引擎；\n"
            "如确需使用其他版本，可加 -DSP_ALLOW_ENGINE_VERSION_MISMATCH=ON。")
    endif()
else()
    message(STATUS "[${APP_NAME}] cocos2d-x ${SP_ENGINE_VERSION} @ ${COCOS2DX_ROOT_PATH}")
endif()

# ---------------------------------------------------------------- 断言 3/3
# v3-deps-158 提供的 glew32 / OpenAL32 / iconv 等预编译库均为 x86（dumpbin: 14C），
# 因此目标平台必须是 Win32；用 x64 会在链接期报 LNK1112，不如在这里提前说清楚。
if(MSVC AND NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    if(SP_ALLOW_64BIT)
        message(WARNING "[${APP_NAME}] 正在构建 64 位目标，链接期可能因 x86 预编译库失败。")
    else()
        message(FATAL_ERROR
            "目标平台必须是 Win32 (x86)，当前为 64 位。\n"
            "cocos2d-x ${SP_COCOS2DX_VERSION} 的第三方预编译库只有 x86 版本。\n"
            "请重新配置：cmake -S . -B build -A Win32（或使用 build.ps1）")
    endif()
endif()

include(CocosBuildSet)
add_subdirectory(${COCOS2DX_ROOT_PATH}/cocos ${ENGINE_BINARY_PATH}/cocos/core)

# ---------------------------------------------------------------------------
#  Game sources
# ---------------------------------------------------------------------------
set(GAME_SOURCE)
set(GAME_HEADER)

set(GAME_RES_FOLDER "${CMAKE_CURRENT_SOURCE_DIR}/Resource")

if(APPLE OR WINDOWS)
    cocos_mark_multi_resources(common_res_files RES_TO "Resources" FOLDERS ${GAME_RES_FOLDER})
endif()

list(APPEND GAME_HEADER
     Classes/AppDelegate.h
     Classes/Audio/Sound.h
     Classes/Battle/Battle.h
     Classes/Card/CardDatabase.h
     Classes/Card/CardDef.h
     Classes/Card/CardInstance.h
     Classes/Card/Deck.h
     Classes/Enemy/EnemyDatabase.h
     Classes/Rules/PowerHooks.h
     Classes/Character/CharacterDatabase.h
     Classes/Core/CharacterSelect.h
     Classes/Enemy/EnemyDef.h
     Classes/Core/GameManager.h
     Classes/Core/GameState.h
     Classes/Core/Rng.h
     Classes/Core/RunState.h
     Classes/Core/RunSave.h
     Classes/Core/Seed.h
     Classes/Map/Map.h
     Classes/Map/MapGenerator.h
     Classes/Network/NetworkTypes.h
     Classes/Network/NetworkJsonCodec.h
     Classes/Network/WebSocketTransport.h
     Classes/Network/LanServer.h
     Classes/Network/LanSession.h
     Classes/Network/NetworkBattleBridge.h
     Classes/Relic/Relic.h
     Classes/Relic/RelicDatabase.h
     Classes/Relic/RelicDef.h
     Classes/Relic/RelicInstance.h
     Classes/Relic/RelicSystem.h
     Classes/Scenes/BattleScene.h
     Classes/Scenes/CharacterSelectScene.h
     Classes/Scenes/MapScene.h
     Classes/Scenes/Gameover.h
     Classes/Scenes/LanLobbyScene.h
     Classes/Scenes/MainMenuScene.h
     Classes/Scenes/RewardScene.h
     Classes/Scenes/SceneRouter.h
     Classes/UI/BlockBadge.h
     Classes/UI/CardView.h
     Classes/UI/CharacterView.h
     Classes/UI/PileView.h
     Classes/UI/StatusBar.h
     Classes/UI/TopBar.h
     Classes/UI/RelicBar.h
     Classes/UI/RunStats.h
     Classes/UI/Tooltip.h
     Classes/UI/DisplaySettings.h
     Classes/UI/Theme.h
     Classes/UI/VolumeControls.h
     )

list(APPEND GAME_SOURCE
     Classes/AppDelegate.cpp
     Classes/Battle/Battle.cpp
     Classes/Card/CardDatabase.cpp
     Classes/Card/Deck.cpp
     Classes/Core/RunState.cpp
     Classes/Core/RunSave.cpp
     Classes/Map/Map.cpp
     Classes/Map/MapGenerator.cpp
     Classes/Enemy/EnemyDatabase.cpp
     Classes/Rules/PowerHooks.cpp
     Classes/Character/CharacterDatabase.cpp
     Classes/Core/CharacterSelect.cpp
     Classes/Network/NetworkJsonCodec.cpp
     Classes/Network/WebSocketTransport.cpp
     Classes/Network/LanServer.cpp
     Classes/Network/LanSession.cpp
     Classes/Network/NetworkBattleBridge.cpp
     Classes/Relic/RelicDatabase.cpp
     Classes/Relic/RelicSystem.cpp
     Classes/Scenes/BattleScene.cpp
     Classes/Scenes/CharacterSelectScene.cpp
     Classes/Scenes/MapScene.cpp
     Classes/Scenes/Gameover.cpp
     Classes/Scenes/LanLobbyScene.cpp
     Classes/Scenes/MainMenuScene.cpp
     Classes/Scenes/RewardScene.cpp
     Classes/Scenes/SceneRouter.cpp
     Classes/UI/BlockBadge.cpp
     Classes/UI/CardView.cpp
     Classes/UI/CharacterView.cpp
     Classes/UI/PileView.cpp
     Classes/UI/StatusBar.cpp
     Classes/UI/TopBar.cpp
     Classes/UI/RelicBar.cpp
     Classes/UI/RunStats.cpp
     Classes/UI/Tooltip.cpp
     Classes/UI/DisplaySettings.cpp
     )

if(ANDROID)
    # 库名必须与 AndroidManifest.xml 中 android.app.lib_name 一致
    list(APPEND GAME_SOURCE
         proj.android/app/jni/main.cpp
         )
elseif(LINUX)
    list(APPEND GAME_SOURCE
         proj.linux/main.cpp
         )
elseif(WINDOWS)
    list(APPEND GAME_HEADER
         proj.win32/main.h
         proj.win32/resource.h
         )
    list(APPEND GAME_SOURCE
         proj.win32/main.cpp
         proj.win32/game.rc
         ${common_res_files}
         )
endif()

set(all_code_files ${GAME_HEADER} ${GAME_SOURCE})

if(NOT ANDROID)
    add_executable(${APP_NAME} ${all_code_files})
else()
    add_library(${APP_NAME} SHARED ${all_code_files})
    add_subdirectory(${COCOS2DX_ROOT_PATH}/cocos/platform/android ${ENGINE_BINARY_PATH}/cocos/platform)
    target_link_libraries(${APP_NAME} PRIVATE
        -Wl,--whole-archive cpp_android_spec -Wl,--no-whole-archive
    )
endif()

target_link_libraries(${APP_NAME} PRIVATE cocos2d)

target_include_directories(${APP_NAME}
        PRIVATE Classes
        PRIVATE ${COCOS2DX_ROOT_PATH}/cocos/audio/include/
)

# 源码统一 UTF-8（.h/.cpp 带 BOM），MSVC 显式指定源码/执行字符集
if(MSVC)
    target_compile_options(${APP_NAME} PRIVATE /utf-8)
endif()

# 版本号落地到 exe 资源里（game.rc 之外的一层保障，便于回查构建来源）
target_compile_definitions(${APP_NAME} PRIVATE
    SP_VERSION="${PROJECT_VERSION}"
    SP_ENGINE_VERSION="${SP_COCOS2DX_VERSION}"
)

setup_cocos_app_config(${APP_NAME})

if(WINDOWS)
    cocos_copy_target_dll(${APP_NAME})
endif()

if(LINUX OR WINDOWS)
    set(APP_RES_DIR "$<TARGET_FILE_DIR:${APP_NAME}>/Resources")
    cocos_copy_target_res(${APP_NAME} COPY_TO ${APP_RES_DIR} FOLDERS ${GAME_RES_FOLDER})

    # 上面的拷贝挂在链接之后：只改图片/数据、不改代码时不会重新链接，拷贝就被跳过，
    # 于是"改了图却看不到变化"。这里再加一个每次构建都执行的目标，保证资源始终同步。
    # 注意：这里不能用 $<TARGET_FILE_DIR:${APP_NAME}>，否则会和 APP_NAME 形成依赖环。
    add_custom_target(copy_resources ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${GAME_RES_FOLDER}"
                "${CMAKE_BINARY_DIR}/bin/${APP_NAME}/$<CONFIG>/Resources"
        COMMENT "同步 Resource 到输出目录")
    add_dependencies(${APP_NAME} copy_resources)
endif()
