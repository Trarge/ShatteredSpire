LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := ShatteredSpire_shared
LOCAL_MODULE_FILENAME := libShatteredSpire
LOCAL_SRC_FILES := \
                   $(LOCAL_PATH)/main.cpp \
                   $(LOCAL_PATH)/../../../Classes/AppDelegate.cpp \
                   $(LOCAL_PATH)/../../../Classes/Battle/Battle.cpp \
                   $(LOCAL_PATH)/../../../Classes/Card/CardDatabase.cpp \
                   $(LOCAL_PATH)/../../../Classes/Card/Deck.cpp \
                   $(LOCAL_PATH)/../../../Classes/Character/CharacterDatabase.cpp \
                   $(LOCAL_PATH)/../../../Classes/Core/CharacterSelect.cpp \
                   $(LOCAL_PATH)/../../../Classes/Core/RunSave.cpp \
                   $(LOCAL_PATH)/../../../Classes/Core/RunState.cpp \
                   $(LOCAL_PATH)/../../../Classes/Enemy/EnemyDatabase.cpp \
                   $(LOCAL_PATH)/../../../Classes/Map/Map.cpp \
                   $(LOCAL_PATH)/../../../Classes/Map/MapGenerator.cpp \
                   $(LOCAL_PATH)/../../../Classes/Network/LanServer.cpp \
                   $(LOCAL_PATH)/../../../Classes/Network/LanSession.cpp \
                   $(LOCAL_PATH)/../../../Classes/Network/NetworkBattleBridge.cpp \
                   $(LOCAL_PATH)/../../../Classes/Network/NetworkJsonCodec.cpp \
                   $(LOCAL_PATH)/../../../Classes/Network/WebSocketTransport.cpp \
                   $(LOCAL_PATH)/../../../Classes/Relic/RelicDatabase.cpp \
                   $(LOCAL_PATH)/../../../Classes/Relic/RelicSystem.cpp \
                   $(LOCAL_PATH)/../../../Classes/Rules/PowerHooks.cpp \
                   $(LOCAL_PATH)/../../../Classes/Scenes/BattleScene.cpp \
                   $(LOCAL_PATH)/../../../Classes/Scenes/CharacterSelectScene.cpp \
                   $(LOCAL_PATH)/../../../Classes/Scenes/Gameover.cpp \
                   $(LOCAL_PATH)/../../../Classes/Scenes/LanLobbyScene.cpp \
                   $(LOCAL_PATH)/../../../Classes/Scenes/MainMenuScene.cpp \
                   $(LOCAL_PATH)/../../../Classes/Scenes/Mapscene.cpp \
                   $(LOCAL_PATH)/../../../Classes/Scenes/RewardScene.cpp \
                   $(LOCAL_PATH)/../../../Classes/Scenes/SceneRouter.cpp \
                   $(LOCAL_PATH)/../../../Classes/UI/BlockBadge.cpp \
                   $(LOCAL_PATH)/../../../Classes/UI/CardView.cpp \
                   $(LOCAL_PATH)/../../../Classes/UI/CharacterView.cpp \
                   $(LOCAL_PATH)/../../../Classes/UI/DisplaySettings.cpp \
                   $(LOCAL_PATH)/../../../Classes/UI/PileView.cpp \
                   $(LOCAL_PATH)/../../../Classes/UI/RelicBar.cpp \
                   $(LOCAL_PATH)/../../../Classes/UI/RunStats.cpp \
                   $(LOCAL_PATH)/../../../Classes/UI/StatusBar.cpp \
                   $(LOCAL_PATH)/../../../Classes/UI/Tooltip.cpp \
                   $(LOCAL_PATH)/../../../Classes/UI/TopBar.cpp
LOCAL_C_INCLUDES := $(LOCAL_PATH)/../../../Classes
LOCAL_STATIC_LIBRARIES := cc_static
include $(BUILD_SHARED_LIBRARY)
$(call import-module, cocos)
