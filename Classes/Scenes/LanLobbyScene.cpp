// ============================================================================
// LanLobbyScene.cpp
//
// 联机大厅：连接服务器 → 创建/加入房间 → 准备 → 房主开始。
// 只通过 LanSession 操作网络，不直接碰 WebSocket 或战斗状态。
// ============================================================================
#include "Scenes/LanLobbyScene.h"

#include "Core/GameManager.h"
#include "Network/LanSession.h"
#include "Scenes/SceneRouter.h"
#include "UI/Theme.h"
#include "ui/CocosGUI.h"

#include <string>

using namespace cocos2d;

namespace
{
    const float kRowY      = 548.0f;   // 服务器/名字/连接 这一行
    const float kPanelTop  = 480.0f;   // 中间两个面板的上沿
    const float kRoomTop   = 300.0f;   // 房间面板的上沿
}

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

    _lanSession = &GameManager::getInstance().lanSession();

    buildUi();
    scheduleUpdate();

    return true;
}

void LanLobbyScene::buildUi()
{
    const auto size   = Director::getInstance()->getVisibleSize();
    const auto origin = Director::getInstance()->getVisibleOrigin();
    const float cx = origin.x + size.width * 0.5f;

    // ---- 背景 ----
    auto bg = LayerColor::create(Color4B(18, 18, 24, 255), size.width, size.height);
    bg->setPosition(origin);
    addChild(bg, 0);

    auto bgImage = Sprite::create("ui/battle/bg_battle.jpg");
    if (bgImage != nullptr)
    {
        const Size s = bgImage->getContentSize();
        bgImage->setScale(std::max(size.width / s.width, size.height / s.height));
        bgImage->setPosition(cx, origin.y + size.height * 0.5f);
        bgImage->setOpacity(50);
        addChild(bgImage, 1);
    }

    // ---- 标题 ----
    auto title = Label::createWithSystemFont("联机大厅", Theme::font(), 40);
    title->setColor(Theme::gold());
    title->enableOutline(Color4B(40, 26, 8, 255), 4);
    title->setPosition(cx, origin.y + 600.0f);
    addChild(title, 2);

    // ---- 连接行：服务器 / 名字 / 连接 ----
    addInputBox(Size(320, 38), "ws://127.0.0.1:34567",
                Vec2(cx - 190.0f, kRowY), 128, &_serverInput);
    _serverInput->setString("ws://127.0.0.1:34567");

    addInputBox(Size(160, 38), "玩家名称",
                Vec2(cx + 110.0f, kRowY), 32, &_nameInput);
    _nameInput->setString("Player");

    addLabel("服务器", Vec2(cx - 430.0f, kRowY), 20, Theme::dim(), Vec2(0.0f, 0.5f));
    addLabel("名字", Vec2(cx - 20.0f, kRowY), 20, Theme::dim(), Vec2(0.0f, 0.5f));

    auto connectLabel = Label::createWithSystemFont("连接服务器", Theme::font(), 22);
    connectLabel->setColor(Theme::text());
    _connectItem = MenuItemLabel::create(connectLabel, CC_CALLBACK_1(LanLobbyScene::onConnect, this));
    auto menu = Menu::create(_connectItem, nullptr);
    menu->setPosition(Vec2(cx + 300.0f, kRowY));
    addChild(menu, 4);

    // ---- 状态提示 ----
    _statusLabel = Label::createWithSystemFont("未连接", Theme::font(), 18);
    _statusLabel->setColor(Theme::dim());
    _statusLabel->setPosition(cx, origin.y + 506.0f);
    addChild(_statusLabel, 3);

    // ---- 左：创建房间 ----
    addPanel(Vec2(cx - 420.0f, kPanelTop - 130.0f), Size(400, 130));
    addLabel("创建房间", Vec2(cx - 390.0f, kPanelTop - 32.0f), 22, Theme::gold(), Vec2(0.0f, 0.5f));
    addLabel("创建一个新房间，你会成为房主", Vec2(cx - 390.0f, kPanelTop - 66.0f), 16,
             Theme::dim(), Vec2(0.0f, 0.5f));

    auto createLabel = Label::createWithSystemFont("创建房间", Theme::font(), 24);
    createLabel->setColor(Theme::text());
    _createItem = MenuItemLabel::create(createLabel, CC_CALLBACK_1(LanLobbyScene::onCreateRoom, this));
    auto createMenu = Menu::create(_createItem, nullptr);
    createMenu->setPosition(Vec2(cx - 220.0f, kPanelTop - 100.0f));
    addChild(createMenu, 4);

    // ---- 右：加入房间 ----
    addPanel(Vec2(cx + 20.0f, kPanelTop - 130.0f), Size(400, 130));
    addLabel("加入房间", Vec2(cx + 50.0f, kPanelTop - 32.0f), 22, Theme::gold(), Vec2(0.0f, 0.5f));
    addLabel("输入房主给的房间码", Vec2(cx + 50.0f, kPanelTop - 66.0f), 16,
             Theme::dim(), Vec2(0.0f, 0.5f));

    addInputBox(Size(190, 38), "房间码", Vec2(cx + 130.0f, kPanelTop - 100.0f), 8, &_roomCodeInput);
    // 掉线/返回菜单后本地保留了重连 token，自动填回原房间码方便直接恢复。
    if (!_lanSession->reconnectRoomCode().empty())
    {
        _roomCodeInput->setString(_lanSession->reconnectRoomCode());
    }

    auto joinLabel = Label::createWithSystemFont("加入房间", Theme::font(), 24);
    joinLabel->setColor(Theme::text());
    _joinItem = MenuItemLabel::create(joinLabel, CC_CALLBACK_1(LanLobbyScene::onJoinRoom, this));
    auto joinMenu = Menu::create(_joinItem, nullptr);
    joinMenu->setPosition(Vec2(cx + 330.0f, kPanelTop - 100.0f));
    addChild(joinMenu, 4);

    // ---- 房间面板 ----
    addPanel(Vec2(cx - 420.0f, origin.y + 96.0f), Size(840, 180));

    _roomInfoLabel = Label::createWithSystemFont("尚未加入房间", Theme::font(), 20);
    _roomInfoLabel->setColor(Theme::text());
    _roomInfoLabel->setAnchorPoint(Vec2(0.0f, 1.0f));
    _roomInfoLabel->setPosition(cx - 390.0f, origin.y + 252.0f);
    _roomInfoLabel->setWidth(450.0f);
    _roomInfoLabel->setLineSpacing(4.0f);
    addChild(_roomInfoLabel, 3);

    auto readyLabel = Label::createWithSystemFont("准备", Theme::font(), 24);
    readyLabel->setColor(Theme::text());
    _readyItem = MenuItemLabel::create(readyLabel, CC_CALLBACK_1(LanLobbyScene::onReady, this));
    auto readyMenu = Menu::create(_readyItem, nullptr);
    readyMenu->setPosition(Vec2(cx + 140.0f, origin.y + 140.0f));
    addChild(readyMenu, 4);

    auto startLabel = Label::createWithSystemFont("开始游戏", Theme::font(), 24);
    startLabel->setColor(Theme::gold());
    _startItem = MenuItemLabel::create(startLabel, CC_CALLBACK_1(LanLobbyScene::onStart, this));
    auto startMenu = Menu::create(_startItem, nullptr);
    startMenu->setPosition(Vec2(cx + 320.0f, origin.y + 140.0f));
    addChild(startMenu, 4);

    // ---- 返回 ----
    auto backLabel = Label::createWithSystemFont("返回主菜单", Theme::font(), 22);
    backLabel->setColor(Theme::dim());
    auto backItem = MenuItemLabel::create(backLabel, CC_CALLBACK_1(LanLobbyScene::onBack, this));
    auto backMenu = Menu::create(backItem, nullptr);
    backMenu->setPosition(origin.x + 100.0f, origin.y + 40.0f);
    addChild(backMenu, 4);

    refreshUi();
}

cocos2d::Label* LanLobbyScene::addLabel(const std::string& text, const Vec2& pos, int size,
                                        const Color3B& color, const Vec2& anchor)
{
    auto label = Label::createWithSystemFont(text, Theme::font(), size);
    label->setColor(color);
    label->setAnchorPoint(anchor);
    label->setPosition(pos);
    addChild(label, 3);
    return label;
}

void LanLobbyScene::addPanel(const Vec2& bottomLeft, const Size& size)
{
    auto panel = LayerColor::create(Color4B(30, 30, 40, 210), size.width, size.height);
    panel->setPosition(bottomLeft);
    addChild(panel, 2);

    auto border = DrawNode::create();
    border->drawRect(bottomLeft, Vec2(bottomLeft.x + size.width, bottomLeft.y + size.height),
                     Color4F(Color3B(90, 84, 74)));
    addChild(border, 3);
}

void LanLobbyScene::addInputBox(const Size& inputSize, const std::string& placeholder,
                                const Vec2& position, int maxLength, ui::TextField** out)
{
    const Vec2 bottomLeft(position.x - inputSize.width * 0.5f, position.y - inputSize.height * 0.5f);

    // 背景框
    auto back = LayerColor::create(Color4B(48, 52, 62, 255), inputSize.width, inputSize.height);
    back->setPosition(bottomLeft);
    addChild(back, 3);

    // 聚焦高亮（正在输入时显示，给玩家反馈）
    auto focus = LayerColor::create(Color4B(96, 82, 46, 220), inputSize.width, inputSize.height);
    focus->setPosition(bottomLeft);
    focus->setVisible(false);
    addChild(focus, 3);

    auto border = DrawNode::create();
    border->drawRect(bottomLeft,
                     Vec2(position.x + inputSize.width * 0.5f, position.y + inputSize.height * 0.5f),
                     Color4F(Color3B(100, 96, 110)));
    addChild(border, 3);

    // 用 ui::TextField（cocos 自己画的输入框）而不是 ui::EditBox（Win32 原生编辑框）：
    // 全屏模式下原生编辑框拿不到键盘焦点，文字输不进去。
    auto field = ui::TextField::create(placeholder, Theme::font(), 20);
    field->ignoreContentAdaptWithSize(true);
    field->setContentSize(inputSize);
    field->setMaxLengthEnabled(true);
    field->setMaxLength(maxLength);
    field->setTextColor(Color4B(Theme::text()));
    field->setPlaceHolderColor(Color4B(Theme::dim()));
    field->setTouchAreaEnabled(true);
    field->setTouchSize(inputSize);
    field->setPosition(position);
    field->addEventListener([focus](Ref*, ui::TextField::EventType type) {
        if (type == ui::TextField::EventType::ATTACH_WITH_IME)
        {
            focus->setVisible(true);
        }
        else if (type == ui::TextField::EventType::DETACH_WITH_IME)
        {
            focus->setVisible(false);
        }
    });
    addChild(field, 4);

    // 兜底：点在输入框背景上也能进入输入状态
    // （TextField 自己的命中区域如果没吃到点击，事件会继续往下传到这里）
    auto click = EventListenerTouchOneByOne::create();
    click->setSwallowTouches(true);
    click->onTouchBegan = [field](Touch*, Event*) {
        field->attachWithIME();
        return true;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(click, back);

    if (out != nullptr)
    {
        *out = field;
    }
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

    const std::string serverUrl = _serverInput->getString();
    const std::string playerName = _nameInput->getString();

    if (serverUrl.empty() || playerName.empty())
    {
        showStatus("服务器地址和玩家名称不能为空", true);
        return;
    }

    _resumeWaiting = false;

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

    const std::string roomCode = _roomCodeInput->getString();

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

void LanLobbyScene::onReady(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    const auto& room = _lanSession->room();
    const auto* me = room.findPlayer(_lanSession->localPlayerId());
    const bool ready = (me != nullptr) && me->ready;

    std::string error;
    if (!_lanSession->setReady(!ready, error))
    {
        showStatus(error, true);
        return;
    }

    showStatus(ready ? "已取消准备" : "已准备");
}

void LanLobbyScene::onStart(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (_lanSession->localPlayerId() != 0)
    {
        showStatus("只有房主可以开始游戏", true);
        return;
    }

    std::string error;
    if (!_lanSession->requestStart(error))
    {
        showStatus(error, true);
        return;
    }

    showStatus("正在开始游戏...");
}

void LanLobbyScene::onBack(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (!_lanSession->room().roomCode.empty())
    {
        std::string error;
        _lanSession->leaveRoom(error);
    }

    _lanSession->disconnect();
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
    auto events = _lanSession->takeEvents();
    for (std::size_t index = 0; index < events.size(); ++index)
    {
        const auto& event = events[index];
        if (event.type == network::NetworkEventType::ROOM_UPDATED)
        {
            refreshRoomInfo();
            showStatus("房间状态已更新");
        }
        else if (event.type == network::NetworkEventType::GAME_STARTED)
        {
            // 带 token 重连时 Node 会重发原 START。此时不能重新进入角色选择，
            // 要等待房主 RESUME_STATE 告知当前到底是选角、地图还是战斗。
            if (_lanSession->wasResumed())
            {
                _resumeWaiting = true;
                showStatus("已重新连接，正在等待房主恢复当前对局...");
                continue;
            }

            // 房主点了开始：按开始配置建好多人槽位，进角色选择
            auto& gm = GameManager::getInstance();
            const auto& room = _lanSession->room();

            int localSlot = 0;
            for (std::size_t i = 0; i < room.players.size(); ++i)
            {
                if (room.players[i].playerId == _lanSession->localPlayerId())
                {
                    localSlot = static_cast<int>(i);
                    break;
                }
            }

            int count = static_cast<int>(room.players.size());
            if (_lanSession->hasStartConfig() && _lanSession->startConfig().playerCount > 0)
            {
                count = static_cast<int>(_lanSession->startConfig().playerCount);
            }
            if (count < 1)
            {
                count = 1;
            }

            gm.beginCharacterSelection(count, localSlot);
            SceneRouter::goTo(GameState::CHARACTER);
        }
        else if (event.type == network::NetworkEventType::GAME_MESSAGE
                 && _resumeWaiting)
        {
            if (handleResumeMessage(event.message.payloadJson) && index + 1 < events.size())
            {
                // RESUME_STATE 后面可能同一批还有 BATTLE_STATE 等下一场景消息；
                // 把剩余事件放回 LanSession，交给马上创建的地图/战斗场景消费。
                std::vector<network::NetworkEvent> remaining;
                remaining.reserve(events.size() - index - 1);
                for (std::size_t rest = index + 1; rest < events.size(); ++rest)
                {
                    remaining.push_back(std::move(events[rest]));
                }
                _lanSession->requeueEvents(std::move(remaining));
                break;
            }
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

// 重连成员收到房主定向发来的 RESUME_STATE 后还原 RunState/战斗现场，
// 并按 stage 直接进入 CHARACTER / MAP / BATTLE。
bool LanLobbyScene::handleResumeMessage(const std::string& payloadJson)
{
    auto& gm = GameManager::getInstance();
    auto& bridge = gm.networkBattleBridge();
    const auto& room = _lanSession->room();

    int localSlot = 0;
    for (std::size_t i = 0; i < room.players.size(); ++i)
    {
        if (room.players[i].playerId == _lanSession->localPlayerId())
        {
            localSlot = static_cast<int>(i);
            break;
        }
    }

    int count = static_cast<int>(room.players.size());
    if (_lanSession->hasStartConfig() && _lanSession->startConfig().playerCount > 0)
    {
        count = static_cast<int>(_lanSession->startConfig().playerCount);
    }
    if (count < 1) count = 1;

    // beginCharacterSelection 建立与初次进房间相同的槽位映射；
    // restoreResumedState 再覆盖阶段、RunState 和待应用的战斗快照。
    gm.beginCharacterSelection(count, localSlot);
    std::string stage;
    if (!bridge.restoreResumedState(
            *_lanSession, gm.getRunState(), payloadJson, stage))
    {
        showStatus("恢复对局失败：状态数据无效", true);
        return false;
    }

    _resumeWaiting = false;
    if (stage == "CHARACTER")
    {
        SceneRouter::goTo(GameState::CHARACTER);
    }
    else if (stage == "BATTLE")
    {
        SceneRouter::goTo(GameState::BATTLE);
    }
    else
    {
        SceneRouter::goTo(GameState::MAP);
    }
    return true;
}

void LanLobbyScene::refreshUi()
{
    using network::SessionState;

    const SessionState state = _lanSession->state();

    const bool connecting =
        state == SessionState::CONNECTING || state == SessionState::HANDSHAKING;
    const bool connected =
        state == SessionState::LOBBY || state == SessionState::IN_GAME;

    const auto& room = _lanSession->room();
    const bool hasRoom = !room.roomCode.empty();

    if (_connectItem)
    {
        _connectItem->setEnabled(!connecting && !connected);
    }
    if (_createItem)
    {
        _createItem->setEnabled(connected && !hasRoom);
    }
    if (_joinItem)
    {
        _joinItem->setEnabled(connected && !hasRoom);
    }

    const auto* me = room.findPlayer(_lanSession->localPlayerId());
    const bool isHost = (_lanSession->localPlayerId() == 0);

    if (_readyItem)
    {
        _readyItem->setVisible(hasRoom);
        _readyItem->setEnabled(hasRoom && !room.gameStarted);

        // MenuItemLabel 内部的 Label 直接改文字
        auto* inner = dynamic_cast<Label*>(_readyItem->getLabel());
        if (inner != nullptr)
        {
            inner->setString((me != nullptr && me->ready) ? "取消准备" : "准备");
        }
    }

    if (_startItem)
    {
        _startItem->setVisible(hasRoom && isHost);
        _startItem->setEnabled(hasRoom && isHost && !room.gameStarted);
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
    if (_roomInfoLabel == nullptr || _lanSession == nullptr)
    {
        return;
    }

    const auto& room = _lanSession->room();

    if (room.roomCode.empty())
    {
        _roomInfoLabel->setString("尚未加入房间");
        return;
    }

    std::string text = "房间码：" + room.roomCode + "\n";

    for (const auto& player : room.players)
    {
        text += std::to_string(player.playerId) + "  " + player.name;
        if (player.playerId == _lanSession->localPlayerId())
        {
            text += "  (你)";
        }
        if (player.ready)
        {
            text += "  [已准备]";
        }
        text += "\n";
    }

    _roomInfoLabel->setString(text);
}

void LanLobbyScene::showStatus(const std::string& text, bool error)
{
    if (_statusLabel == nullptr)
    {
        return;
    }

    _statusLabel->setString(text);
    _statusLabel->setColor(error ? Color3B(255, 120, 120) : Color3B(210, 230, 180));
}

void LanLobbyScene::onExit()
{
    unscheduleUpdate();
    Layer::onExit();
}
