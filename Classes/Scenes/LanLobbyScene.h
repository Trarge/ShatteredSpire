#pragma once

// ============================================================================
// LanLobbyScene.h
//
// 文件职责：
//   声明连接Node服务器、创建/加入房间和准备的联机大厅。
//
// 需要显示：
//   1. WebSocket服务器地址，例如ws://192.168.1.20:34567。
//   2. 创建房间按钮。
//   3. 房间码输入框和加入按钮。
//   4. 创建成功后显示房间码。
//   5. 最多5个玩家槽位和准备状态。
//   6. 准备/取消准备按钮。
//   7. 房主开始游戏按钮。
//   8. CPU只有1个，显示cpuStatMultiplier。
//   9. 连接中、等待、错误和断开提示。
//
// 当前模式：
//   COOP_VS_CPU，PVP暂不显示。
//
// 约束：
//   场景只通过LanSession操作网络，
//   不直接使用WebSocket或修改战斗权威状态。
// ============================================================================
#include "cocos2d.h"
#include "Network/NetworkTypes.h"

namespace cocos2d {
    namespace ui {
        class EditBox;
    }
}

namespace network {
    class LanSession;
}

class LanLobbyScene final : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    bool init() override;
    void update(float dt) override;
    void onExit() override;

    CREATE_FUNC(LanLobbyScene);

private:
    void buildUi();
    void onConnect(cocos2d::Ref* sender);
    void onCreateRoom(cocos2d::Ref* sender);
    void onJoinRoom(cocos2d::Ref* sender);
    void onBack(cocos2d::Ref* sender);

    void processNetworkEvents();
    void refreshUi();
    void refreshRoomInfo();
    void showStatus(const std::string& text, bool error = false);

    network::LanSession* _lanSession = nullptr;

    cocos2d::MenuItemLabel* _connectItem = nullptr;
    cocos2d::MenuItemLabel* _createItem = nullptr;
    cocos2d::MenuItemLabel* _joinItem = nullptr;

    cocos2d::ui::EditBox* _serverInput = nullptr;
    cocos2d::ui::EditBox* _nameInput = nullptr;
    cocos2d::ui::EditBox* _roomCodeInput = nullptr;

    cocos2d::Label* _statusLabel = nullptr;
    cocos2d::Label* _roomInfoLabel = nullptr;

    network::SessionState _lastSessionState =
        network::SessionState::IDLE;
};
