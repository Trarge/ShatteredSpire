#include "UI/DisplaySettings.h"
// ============================================================================
#include "Audio/Sound.h"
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
#include <algorithm>
#include <cctype>

using namespace cocos2d;

namespace
{
    std::string trimmed(ui::TextField* field)
    {
        const std::string value = field->getString();
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return {};
        return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
    }


    const float kRowY      = 536.0f;   // 服务器/名字/连接 这一行
    const float kPanelTop  = 448.0f;   // 中间两个面板的上沿
    void styleButton(MenuItemLabel* item, float width)
    {
        item->setContentSize(Size(width, 40));
        auto label = item->getLabel();
        label->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
        label->setPosition(width / 2, 20);
        auto plate = DrawNode::create();
        plate->drawSolidRect(Vec2::ZERO, Vec2(width, 40), Color4F(Color3B(63, 48, 36)));
        plate->drawRect(Vec2::ZERO, Vec2(width, 40), Color4F(Color3B(154, 122, 72)));
        item->addChild(plate, -1);
    }
}

Scene* LanLobbyScene::createScene()
{
    auto scene = Scene::create();
    auto layer = LanLobbyScene::create();
    DisplaySettings::centerContent(layer);
    scene->addChild(layer);
    return scene;
}

bool LanLobbyScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    Sound::playBgm("bgm_menu", 0.66f);

    _lanSession = &GameManager::getInstance().lanSession();

    buildUi();
    scheduleUpdate();

    return true;
}

void LanLobbyScene::buildUi()
{
    const auto size   = Size(960, 640);
    const auto origin = Director::getInstance()->getVisibleOrigin();
    const float cx = origin.x + size.width * 0.5f;

    // ---- 背景 ----
    auto bg = LayerColor::create(Color4B(18, 18, 24, 255));
    DisplaySettings::coverScreen(bg);
    addChild(bg, 0);

    auto bgImage = Sprite::create("ui/battle/bg_battle.jpg");
    if (bgImage != nullptr)
    {
        DisplaySettings::coverScreen(bgImage);
        bgImage->setOpacity(50);
        addChild(bgImage, 1);
    }

    // ---- 标题 ----
    auto title = Theme::label("联机大厅", Theme::font(), 40);
    title->setColor(Theme::gold());
    title->enableOutline(Color4B(40, 26, 8, 255), 8);
    title->setPosition(cx, origin.y + 600.0f);
    addChild(title, 2);

    addPanel(Vec2(cx - 420, 502), Size(840, 68));
    // ---- 连接行：服务器 / 名字 / 连接 ----
    addInputBox(Size(320, 38), "ws://127.0.0.1:34567",
                Vec2(cx - 168.0f, kRowY), 128, &_serverInput);
    auto prefs = UserDefault::getInstance();
    _serverInput->setString(prefs->getStringForKey("lan_address", "ws://127.0.0.1:34567").c_str());

    addInputBox(Size(160, 38), "玩家名称",
                Vec2(cx + 144.0f, kRowY), 32, &_nameInput);
    _nameInput->setString(prefs->getStringForKey("lan_name", "Player").c_str());

    addLabel("服务器", Vec2(cx - 408.0f, kRowY), 20, Theme::dim(), Vec2(0.0f, 0.5f));
    addLabel("名字", Vec2(cx + 8.0f, kRowY), 20, Theme::dim(), Vec2(0.0f, 0.5f));

    auto connectLabel = Theme::label("连接服务器", Theme::font(), 22);
    connectLabel->setColor(Theme::text());
    _connectItem = Theme::menuItem(connectLabel, CC_CALLBACK_1(LanLobbyScene::onConnect, this));
    auto menu = Menu::create(_connectItem, nullptr);
    menu->setPosition(Vec2(cx + 322.0f, kRowY));
    addChild(menu, 4);

    // ---- 状态提示 ----
    _statusLabel = Theme::label("请先连接服务器，再创建或加入房间", Theme::font(), 18);
    _statusLabel->setColor(Theme::dim());
    _statusLabel->setPosition(cx, origin.y + 480.0f);
    _statusLabel->setDimensions(1640, 76);
    _statusLabel->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    _statusLabel->setOverflow(Label::Overflow::SHRINK);
    addChild(_statusLabel, 3);

    // ---- 左：创建房间 ----
    addPanel(Vec2(cx - 420.0f, kPanelTop - 130.0f), Size(400, 130));
    addLabel("创建房间", Vec2(cx - 390.0f, kPanelTop - 32.0f), 22, Theme::gold(), Vec2(0.0f, 0.5f));
    addLabel("创建一个新房间，你会成为房主", Vec2(cx - 390.0f, kPanelTop - 66.0f), 16,
             Theme::dim(), Vec2(0.0f, 0.5f));

    auto createLabel = Theme::label("创建房间", Theme::font(), 19);
    createLabel->setColor(Theme::text());
    _createItem = Theme::menuItem(createLabel, CC_CALLBACK_1(LanLobbyScene::onCreateRoom, this));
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

    auto joinLabel = Theme::label("加入房间", Theme::font(), 19);
    joinLabel->setColor(Theme::text());
    _joinItem = Theme::menuItem(joinLabel, CC_CALLBACK_1(LanLobbyScene::onJoinRoom, this));
    auto joinMenu = Menu::create(_joinItem, nullptr);
    joinMenu->setPosition(Vec2(cx + 330.0f, kPanelTop - 100.0f));
    addChild(joinMenu, 4);

    addPanel(Vec2(cx - 420, 80), Size(840, 220));
    const Vec2 left(0, 0.5f);
    _roomInfoLabel = addLabel("队伍", Vec2(cx - 398, 270), 21, Theme::gold(), left);
    for (int i = 0; i < kSeats; ++i)
    {
        const float y = 230.0f - 31.0f * i;
        addLabel("0" + std::to_string(i + 1), Vec2(cx - 398, y), 14, Theme::dim(), left);
        _names[i] = addLabel("", Vec2(cx - 360, y), 17, Theme::text(), left);
        _names[i]->setDimensions(304 / Theme::textScale, 28 / Theme::textScale);
        _names[i]->setAlignment(TextHAlignment::LEFT, TextVAlignment::CENTER);
        _names[i]->setOverflow(Label::Overflow::SHRINK);
        _states[i] = addLabel("", Vec2(cx + 46, y), 16, Theme::dim(), Vec2(1, 0.5f));
    }
    auto divider = DrawNode::create();
    divider->drawSegment(Vec2(cx + 78, 100), Vec2(cx + 78, 280), 0.6f, Color4F(Color3B(90, 84, 74)));
    addChild(divider, 3);
    _hint = addLabel("", Vec2(cx + 248, 242), 16, Theme::text());

    auto readyLabel = Theme::label("准备", Theme::font(), 19);
    readyLabel->setColor(Theme::text());
    _readyItem = Theme::menuItem(readyLabel, CC_CALLBACK_1(LanLobbyScene::onReady, this));
    auto readyMenu = Menu::create(_readyItem, nullptr);
    readyMenu->setPosition(Vec2(cx + 248, origin.y + 184));
    addChild(readyMenu, 4);

    auto startLabel = Theme::label("开始游戏", Theme::font(), 19);
    startLabel->setColor(Theme::gold());
    _startItem = Theme::menuItem(startLabel, CC_CALLBACK_1(LanLobbyScene::onStart, this));
    auto startMenu = Menu::create(_startItem, nullptr);
    startMenu->setPosition(Vec2(cx + 248, origin.y + 126));
    addChild(startMenu, 4);

    // ---- 返回 ----
    auto backLabel = Theme::label("返回主菜单", Theme::font(), 22);
    backLabel->setColor(Theme::dim());
    auto backItem = Theme::menuItem(backLabel, CC_CALLBACK_1(LanLobbyScene::onBack, this));
    auto backMenu = Menu::create(backItem, nullptr);
    backMenu->setPosition(origin.x + 140.0f, origin.y + 40.0f);
    addChild(backMenu, 4);

    styleButton(_connectItem, 156);
    styleButton(_createItem, 180);
    styleButton(_joinItem, 140);
    styleButton(_readyItem, 222);
    styleButton(_startItem, 222);
    styleButton(backItem, 160);
    refreshUi();
}

cocos2d::Label* LanLobbyScene::addLabel(const std::string& text, const Vec2& pos, int size,
                                        const Color3B& color, const Vec2& anchor)
{
    auto label = Theme::label(text, Theme::font(), static_cast<float>(size));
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
                     Color4F(Color3B(137, 115, 77)));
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

    auto serverUrl = trimmed(_serverInput);
    const auto playerName = trimmed(_nameInput);
    if (serverUrl.empty() || playerName.empty())
    {
        showStatus("服务器地址和玩家名称不能为空", true);
        return;
    }

    if (serverUrl.find("://") == std::string::npos) serverUrl = "ws://" + serverUrl;
    if ((serverUrl.find("ws://") != 0 && serverUrl.find("wss://") != 0) ||
        serverUrl.find_first_of(" \t\r\n") != std::string::npos ||
        serverUrl.find("://") + 3 == serverUrl.size())
    {
        showStatus("地址格式有误，请输入主机和端口，例如 192.168.1.10:34567", true);
        return;
    }
    _serverInput->setString(serverUrl);
    _nameInput->setString(playerName);
    _resumeWaiting = false;

    std::string error;
    if (!_lanSession->connect(serverUrl, playerName, error))
    {
        showStatus(error, true);
        return;
    }

    waitFor(Pending::Connect, "正在连接服务器...");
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

    waitFor(Pending::Enter, "正在创建房间...");
}

void LanLobbyScene::onJoinRoom(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (_lanSession->state() != network::SessionState::LOBBY)
    {
        showStatus("请先连接服务器", true);
        return;
    }

    auto roomCode = trimmed(_roomCodeInput);
    std::transform(roomCode.begin(), roomCode.end(), roomCode.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (roomCode.size() != 6 || roomCode.find_first_not_of("0123456789ABCDEF") != std::string::npos)
    {
        showStatus("房间码为 6 位，只能包含数字和字母 A 到 F", true);
        return;
    }
    _roomCodeInput->setString(roomCode);

    std::string error;
    if (!_lanSession->joinRoom(roomCode, error))
    {
        showStatus(error, true);
        return;
    }

    waitFor(Pending::Enter, "正在加入房间...");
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

    waitFor(ready ? Pending::Unready : Pending::Ready, "正在同步准备状态...");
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

    waitFor(Pending::Start, "正在开始游戏...");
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
    processNetworkEvents();
    const auto state = _lanSession->state();
    if (_pending == Pending::Connect && state == network::SessionState::LOBBY)
    {
        _pending = Pending::None;
        auto prefs = UserDefault::getInstance();
        const auto address = trimmed(_serverInput);
        if (address.find_first_of("@?#") == std::string::npos &&
            address.find('/', address.find("://") + 3) == std::string::npos)
            prefs->setStringForKey("lan_address", address);
        prefs->setStringForKey("lan_name", trimmed(_nameInput));
        prefs->flush();
    }
    if (_lastSessionState != state) refreshUi();
    if (_pending == Pending::None) return;
    _elapsed += dt;
    if (_elapsed < (_pending == Pending::Resume ? 25.0f : 12.0f)) return;

    const bool reconnect = _pending == Pending::Connect || _pending == Pending::Resume;
    _pending = Pending::None;
    if (reconnect)
    {
        _resumeWaiting = false;
        _lanSession->disconnect();
    }
    refreshUi();
    showStatus(reconnect ? "连接超时，请检查服务器地址后重连" : "服务器响应超时，请核对房间状态后重试", true);
}

void LanLobbyScene::waitFor(Pending request, const std::string& message)
{
    _pending = request;
    _elapsed = 0;
    showStatus(message);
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
            const auto& room = _lanSession->room();
            const auto* me = room.findPlayer(_lanSession->localPlayerId());
            if (me && (_pending == Pending::Enter ||
                       (_pending == Pending::Ready && me->ready) ||
                       (_pending == Pending::Unready && !me->ready)))
            {
                const bool entered = _pending == Pending::Enter;
                _pending = Pending::None;
                _roomCodeInput->setString(room.roomCode);
                showStatus(entered ? "已加入房间，可将房间码发给队友" : me->ready ? "已准备" : "已取消准备");
            }
            refreshUi();
        }
        else if (event.type == network::NetworkEventType::GAME_STARTED)
        {
            // 带 token 重连时 Node 会重发原 START。此时不能重新进入角色选择，
            // 要等待房主 RESUME_STATE 告知当前到底是选角、地图还是战斗。
            if (_lanSession->wasResumed())
            {
                _resumeWaiting = true;
                waitFor(Pending::Resume, "已重新连接，正在等待房主恢复当前对局...");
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

            _pending = Pending::None;
            gm.beginCharacterSelection(count, localSlot);
            // Preserve messages sent immediately after START for character selection.
            if (index + 1 < events.size())
            {
                events.erase(events.begin(), events.begin() + index + 1);
                _lanSession->requeueEvents(std::move(events));
            }
            SceneRouter::goTo(GameState::CHARACTER);
            return;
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
            if (_pending != Pending::Resume || _lanSession->state() == network::SessionState::CLOSED)
            {
                _pending = Pending::None;
                _resumeWaiting = false;
            }
            refreshUi();
            const auto code = event.detail.substr(0, event.detail.find(':'));
            if (code == "ROOM_NOT_FOUND") showStatus("未找到房间，请核对房间码", true);
            else if (code == "ROOM_FULL") showStatus("房间已满，请换一个房间", true);
            else if (code == "ROOM_ALREADY_STARTED") showStatus("该房间已经开始游戏", true);
            else if (code == "INVALID_RECONNECT_TOKEN") showStatus("重连凭证已失效，请联系房主", true);
            else if (code == "PLAYERS_NOT_READY") showStatus("还有队友尚未准备", true);
            else showStatus(event.detail, true);
        }
        else if (event.type == network::NetworkEventType::CONNECTION_LOST)
        {
            _pending = Pending::None;
            _resumeWaiting = false;
            refreshUi();
            showStatus("连接已断开，请重新连接服务器", true);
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

    _pending = Pending::None;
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
    const bool hasRoom = connected && !room.roomCode.empty();
    const bool idle = _pending == Pending::None;
    _serverInput->setTouchEnabled(!connecting && !connected);
    _nameInput->setTouchEnabled(!connecting && !connected);
    _roomCodeInput->setTouchEnabled(!hasRoom && idle);

    if (_connectItem)
    {
        auto caption = static_cast<Label*>(_connectItem->getLabel());
        caption->setString(connecting ? "连接中..." : connected ? "已连接" : "连接服务器");
        _connectItem->setEnabled(!connecting && !connected);
    }
    if (_createItem)
    {
        _createItem->setEnabled(idle && connected && !hasRoom);
    }
    if (_joinItem)
    {
        _joinItem->setEnabled(idle && connected && !hasRoom);
    }

    const auto* me = room.findPlayer(_lanSession->localPlayerId());
    const bool isHost = (_lanSession->localPlayerId() == 0);

    if (_readyItem)
    {
        _readyItem->setVisible(hasRoom);
        _readyItem->setEnabled(idle && me && hasRoom && !room.gameStarted);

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
        bool allReady = true;
        for (const auto& player : room.players)
            allReady = allReady && player.connected && player.ready;
        _startItem->setEnabled(idle && hasRoom && isHost && !room.gameStarted && room.players.size() >= 2 && allReady);
        _hint->setString(!hasRoom ? "加入房间后在这里准备" :
                         room.players.size() < 2 ? "至少需要 2 人才能开始" :
                         !allReady ? "等待所有队员准备" :
                         isHost ? "全员已准备，可以开始" : "等待房主开始游戏");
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

    const bool closed = _lanSession->state() == network::SessionState::CLOSED;
    _roomInfoLabel->setString(closed || room.roomCode.empty() ? "队伍  0 / 5" :
        "房间码  " + room.roomCode + "       队伍  " + std::to_string(room.players.size()) + " / 5");
    for (int i = 0; i < kSeats; ++i)
    {
        const auto* player = closed ? nullptr : room.findPlayer(static_cast<std::uint8_t>(i));
        auto name = _names[i];
        auto state = _states[i];
        if (!player)
        {
            name->setString("空位");
            name->setColor(Theme::dim());
            state->setString("");
            continue;
        }
        const bool local = player->playerId == _lanSession->localPlayerId();
        name->setString(std::string(i == 0 ? "房主  " : "") + (local ? "我  " : "") + player->name);
        name->setColor(local ? Theme::gold() : Theme::text());
        state->setString(!player->connected ? "离线" : player->ready ? "已准备" : "未准备");
        state->setColor(!player->connected ? Theme::hp() : player->ready ? Theme::good() : Theme::dim());
    }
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
