// ============================================================================
// LanLobbyScene.cpp
//
// 后续实现：
//   1. 输入或配置Node WebSocket服务器地址。
//   2. 连接服务器。
//   3. 创建房间并显示房间码。
//   4. 输入房间码加入房间。
//   5. 每帧消费LanSession::takeEvents。
//   6. 刷新玩家列表、准备状态和房间码。
//   7. 准备/取消准备和房主开始按钮。
//   8. 显示连接失败、拒绝和断线提示。
//   9. 开始后切换BattleScene。
//   10. 返回主菜单时关闭WebSocket并离开房间。
// ============================================================================
#include "Scenes/LanLobbyScene.h"

#include "Core/GameManager.h"
#include "Network/LanSession.h"
#include "Scenes/SceneRouter.h"
#include "ui/CocosGUI.h"

#include <string>

using namespace cocos2d;

Scene* LanLobbyScene::createScene()
{
    auto scene = Scene::create();
    auto layer = LanLobbyScene::create();
    scene->addChild(layer);
    return scene;
}

bool LanLobbyScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    _lanSession =
        &GameManager::getInstance().lanSession();

    buildUi();
    scheduleUpdate();

    return true;
}

void LanLobbyScene::buildUi()
{
    const auto size =
        Director::getInstance()->getVisibleSize();
    const auto origin =
        Director::getInstance()->getVisibleOrigin();
    const float centerX = origin.x + size.width * 0.5f;

    auto background = LayerColor::create(
        Color4B(22, 24, 30, 255),
        size.width,
        size.height);
    background->setPosition(origin);
    addChild(background, 0);

    auto title = Label::createWithSystemFont(
        "联机大厅",
        "Arial",
        42);
    title->setPosition(centerX, origin.y + size.height - 60);
    addChild(title, 2);

    auto makeInput = [this](
        const Size& inputSize,
        const std::string& placeholder,
        const Vec2& position,
        int maxLength)
    {
        auto normal = ui::Scale9Sprite::create();
        normal->setContentSize(inputSize);
        normal->setColor(Color3B(48, 52, 62));

        auto edit = ui::EditBox::create(inputSize, normal);
        edit->setPlaceHolder(placeholder.c_str());
        edit->setFontSize(20);
        edit->setMaxLength(maxLength);
        edit->setPosition(position);
        addChild(edit, 3);

        return edit;
    };

    _serverInput = makeInput(
        Size(420, 42),
        "ws://127.0.0.1:34567",
        Vec2(centerX, origin.y + size.height - 145),
        128);
    _serverInput->setText("ws://127.0.0.1:34567");

    _nameInput = makeInput(
        Size(300, 42),
        "玩家名称",
        Vec2(centerX, origin.y + size.height - 205),
        32);
    _nameInput->setText("Player");

    _roomCodeInput = makeInput(
        Size(260, 42),
        "输入房间码",
        Vec2(centerX, origin.y + size.height - 330),
        8);

    auto connectLabel =
        Label::createWithSystemFont("连接服务器", "Arial", 24);
    auto createLabel =
        Label::createWithSystemFont("创建房间", "Arial", 24);
    auto joinLabel =
        Label::createWithSystemFont("加入房间", "Arial", 24);
    auto backLabel =
        Label::createWithSystemFont("返回主菜单", "Arial", 22);

    _connectItem = MenuItemLabel::create(
        connectLabel,
        CC_CALLBACK_1(LanLobbyScene::onConnect, this));

    _createItem = MenuItemLabel::create(
        createLabel,
        CC_CALLBACK_1(LanLobbyScene::onCreateRoom, this));

    _joinItem = MenuItemLabel::create(
        joinLabel,
        CC_CALLBACK_1(LanLobbyScene::onJoinRoom, this));

    auto backItem = MenuItemLabel::create(
        backLabel,
        CC_CALLBACK_1(LanLobbyScene::onBack, this));

    auto menu = Menu::create(
        _connectItem,
        _createItem,
        _joinItem,
        backItem,
        nullptr);

    menu->setPosition(Vec2::ZERO);
    addChild(menu, 4);

    _connectItem->setPosition(
        centerX,
        origin.y + size.height - 260);

    _createItem->setPosition(
        centerX - 120,
        origin.y + size.height - 390);

    _joinItem->setPosition(
        centerX + 140,
        origin.y + size.height - 330);

    backItem->setPosition(
        origin.x + 100,
        origin.y + 40);

    _statusLabel = Label::createWithSystemFont(
        "未连接",
        "Arial",
        20);
    _statusLabel->setPosition(
        centerX,
        origin.y + 125);
    addChild(_statusLabel, 3);

    _roomInfoLabel = Label::createWithSystemFont(
        "尚未加入房间",
        "Arial",
        20);
    _roomInfoLabel->setAnchorPoint(Vec2(0.0f, 1.0f));
    _roomInfoLabel->setPosition(
        origin.x + 160,
        origin.y + 300);
    addChild(_roomInfoLabel, 3);

    refreshUi();
}

void LanLobbyScene::onConnect(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (_lanSession->state() == network::SessionState::CONNECTING
        || _lanSession->state() == network::SessionState::HANDSHAKING
        || _lanSession->state() == network::SessionState::LOBBY)
    {
        return;
    }

    const std::string serverUrl =
        _serverInput->getText() ? _serverInput->getText() : "";
    const std::string playerName =
        _nameInput->getText() ? _nameInput->getText() : "";

    if (serverUrl.empty() || playerName.empty())
    {
        showStatus("服务器地址和玩家名称不能为空", true);
        return;
    }

    std::string error;

    if (!_lanSession->connect(serverUrl, playerName, error))
    {
        showStatus(error, true);
        return;
    }

    showStatus("正在连接服务器...");
    refreshUi();
}

void LanLobbyScene::onCreateRoom(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (_lanSession->state() != network::SessionState::LOBBY)
    {
        showStatus("请先连接服务器", true);
        return;
    }

    std::string error;

    if (!_lanSession->createRoom(error))
    {
        showStatus(error, true);
        return;
    }

    showStatus("正在创建房间...");
}

void LanLobbyScene::onJoinRoom(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (_lanSession->state() != network::SessionState::LOBBY)
    {
        showStatus("请先连接服务器", true);
        return;
    }

    const std::string roomCode =
        _roomCodeInput->getText()
            ? _roomCodeInput->getText()
            : "";

    if (roomCode.empty())
    {
        showStatus("请输入房间码", true);
        return;
    }

    std::string error;

    if (!_lanSession->joinRoom(roomCode, error))
    {
        showStatus(error, true);
        return;
    }

    showStatus("正在加入房间...");
}

void LanLobbyScene::onBack(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (!_lanSession->room().roomCode.empty())
    {
        std::string error;
        _lanSession->leaveRoom(error);
    }

    GameManager::getInstance().returnToMenu();
    SceneRouter::goTo(GameState::MENU);
}

void LanLobbyScene::update(float dt)
{
    CC_UNUSED_PARAM(dt);

    processNetworkEvents();
    refreshUi();
}

void LanLobbyScene::processNetworkEvents()
{
    for (const auto& event : _lanSession->takeEvents())
    {
        if (event.type == network::NetworkEventType::ROOM_UPDATED)
        {
            refreshRoomInfo();
            showStatus("房间状态已更新");
        }
        else if (event.type == network::NetworkEventType::GAME_STARTED)
        {
            showStatus("房主已开始游戏");
        }
        else if (event.type == network::NetworkEventType::NETWORK_ERROR)
        {
            showStatus(event.detail, true);
        }
        else if (event.type == network::NetworkEventType::CONNECTION_LOST)
        {
            showStatus("连接已关闭", true);
        }
    }
}

void LanLobbyScene::refreshUi()
{
    using network::SessionState;

    const SessionState state = _lanSession->state();

    const bool connecting =
        state == SessionState::CONNECTING
        || state == SessionState::HANDSHAKING;

    const bool connected =
        state == SessionState::LOBBY
        || state == SessionState::IN_GAME;

    const bool hasRoom =
        !_lanSession->room().roomCode.empty();

    if (_connectItem)
    {
        _connectItem->setEnabled(
            !connecting && !connected);
    }

    if (_createItem)
    {
        _createItem->setEnabled(connected && !hasRoom);
    }

    if (_joinItem)
    {
        _joinItem->setEnabled(connected && !hasRoom);
    }

    if (state == SessionState::LOBBY
        && _lastSessionState != SessionState::LOBBY
        && !hasRoom)
    {
        showStatus("已连接服务器");
    }

    _lastSessionState = state;

    refreshRoomInfo();
}

void LanLobbyScene::refreshRoomInfo()
{
    if (!_roomInfoLabel || !_lanSession)
    {
        return;
    }

    const auto& room = _lanSession->room();

    if (room.roomCode.empty())
    {
        _roomInfoLabel->setString("尚未加入房间");
        return;
    }

    std::string text =
        "房间码：" + room.roomCode + "\n";

    for (const auto& player : room.players)
    {
        text += std::to_string(player.playerId)
            + "  " + player.name;

        if (player.ready)
        {
            text += "  [已准备]";
        }

        text += "\n";
    }

    _roomInfoLabel->setString(text);
}

void LanLobbyScene::showStatus(
    const std::string& text,
    bool error)
{
    if (!_statusLabel)
    {
        return;
    }

    _statusLabel->setString(text);
    _statusLabel->setColor(
        error ? Color3B(255, 120, 120)
        : Color3B(210, 230, 180));
}

void LanLobbyScene::onExit()
{
    unscheduleUpdate();
    Layer::onExit();
}
