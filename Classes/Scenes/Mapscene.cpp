#include "UI/DisplaySettings.h"
#include "Scenes/MapScene.h"
#include "Audio/Sound.h"

#include <algorithm>
#include <cmath>

#include "Core/GameManager.h"
#include "Network/LanSession.h"
#include "Network/NetworkBattleBridge.h"
#include "Map/Map.h"
#include "Relic/RelicDatabase.h"
#include "Scenes/SceneRouter.h"
#include "UI/RelicBar.h"
#include "UI/Theme.h"
#include "UI/Tooltip.h"
#include "UI/TopBar.h"
#include "UI/RelicBar.h"
#include "UI/Tooltip.h"
#include "UI/CardView.h"
#include "Card/CardDatabase.h"

USING_NS_CC;

namespace
{
    const char* const kMapHint = "点击金色节点前进";
    const float kNodeRadius = 20.0f;   // 节点半径
    const float kTopY       = 510.0f;  // 预留顶部状态栏空间
    const float kColGap     = 118.0f;  // 列间距
    const float kBottomY    = 132.0f;  // 第 0 行的 y

    struct NodeStyle
    {
        Color3B color;
        const char* text;
    };

    NodeStyle styleOf(MapNodeType type)
    {
        switch (type)
        {
        case MapNodeType::MONSTER:  return { Color3B(150, 70, 58),  "战" };
        case MapNodeType::ELITE:    return { Color3B(176, 104, 52), "精" };
        case MapNodeType::REST:     return { Color3B(74, 132, 100), "休" };
        case MapNodeType::TREASURE: return { Color3B(188, 156, 76), "宝" };
        case MapNodeType::BOSS:     return { Color3B(128, 78, 168), "王" };
        case MapNodeType::SHOP:     return { Color3B(74, 124, 172), "店" };
        case MapNodeType::EVENT:
        default:                    return { Color3B(110, 104, 96), "事" };
        }
    }
}

Scene* MapScene::createScene()
{
    auto scene = Scene::create();
    auto layer = MapScene::create();
    DisplaySettings::centerContent(layer);
    scene->addChild(layer);
    return scene;
}

bool MapScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    Sound::playBgm("bgm_map", 0.68f);

    buildBackground();
    buildTopBar();

    // 遗物栏：和战斗界面一样放在顶部栏下面，悬停显示名称/效果
    _relicBar = RelicBar::create();
    _relicBar->setPosition(Director::getInstance()->getVisibleOrigin().x + 24.0f,
                           Director::getInstance()->getVisibleOrigin().y + 548.0f);
    this->addChild(_relicBar, 11);
    _relicBar->setHoverHandler([this](const std::string& t, const std::string& b, const Vec2& p) {
        if (_tooltip == nullptr)
        {
            return;
        }
        if (t.empty())
        {
            _tooltip->hideFrom(_relicBar);
        }
        else
        {
            _tooltip->show(t, b, p, _relicBar);
        }
    });

    _tooltip = Tooltip::create();
    this->addChild(_tooltip, 35);

    refreshTopBarValues();   // 建好遗物栏后刷新一次（buildTopBar 里那次还没建）

    _mapLayer = Node::create();
    _mapLayer->setContentSize(Size(960.0f, 640.0f));
    _mapLayer->setAnchorPoint(Vec2::ZERO);
    this->addChild(_mapLayer, 5);

    // 提示与飘字
    _hint = Theme::label(kMapHint, Theme::font(), 16);
    _hint->setColor(Theme::dim());
    _hint->setPosition(Director::getInstance()->getVisibleOrigin().x + 480.0f,
                       Director::getInstance()->getVisibleOrigin().y + 44.0f);
    this->addChild(_hint, 6);

    _toast = Theme::label("", Theme::font(), 22);
    _toast->setColor(Theme::gold());
    _toast->enableOutline(Color4B(0, 0, 0, 200), 6);
    _toast->setOpacity(0);
    _toast->setPosition(Director::getInstance()->getVisibleOrigin().x + 480.0f,
                        Director::getInstance()->getVisibleOrigin().y + 96.0f);
    this->addChild(_toast, 7);

    // 点节点：只吞命中节点的点击，其他交给上层（顶部栏按钮）
    auto listener = EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(false);
    listener->onTouchBegan = [this](Touch* touch, Event*) {
        auto& run = GameManager::getInstance().getRunState();
        const auto available = run.map.availableNextNodeIds();

        for (int id : available)
        {
            const MapNode* node = run.map.graph().findNode(id);
            if (node == nullptr)
            {
                continue;
            }
            if (nodePosition(node->row, node->col).distance(convertToNodeSpace(touch->getLocation())) <= kNodeRadius + 10.0f)
            {
                enterNode(id);
                return true;
            }
        }
        return false;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, _mapLayer);

    // 进入地图就是一个干净的检查点：开局、领完奖励回地图、读档后都会经过这里。
    saveCheckpoint();

    {
        auto& gm = GameManager::getInstance();
        if (gm.networkBattleBridge().active())
        {
            gm.networkBattleBridge().enterMapScene(gm.lanSession(), gm.getRunState());
        }
    }

    refreshMap();
    syncCamp();
    scheduleUpdate();
    return true;
}

void MapScene::update(float dt)
{
    CC_UNUSED_PARAM(dt);
    auto& gm = GameManager::getInstance();
    auto& bridge = gm.networkBattleBridge();
    if (!bridge.active())
    {
        return;
    }

    // 每帧收房主广播的 RunState/outcome；成员不在这里计算节点规则。
    bridge.pollMap(gm.lanSession(), gm.getRunState());
    // 章末掉线重连会直接回到地图，等房主推送新章节或最终通关。
    if (bridge.takeChapterExit() && gm.getRunState().isVictory())
    {
        unscheduleUpdate();
        SceneRouter::goTo(GameState::GAME_OVER);
        return;
    }
    if (bridge.takeRunStateRefresh())
    {
        refreshTopBarValues();
        refreshMap();
        syncCamp();
    }

    MapNodeOutcome outcome;
    if (bridge.takeMapOutcome(outcome))
    {
        applyMapOutcome(outcome);
        return;
    }

    std::string notice;
    if (bridge.takeNotice(notice))
    {
        showToast(notice);
    }
}

void MapScene::buildBackground()
{

    // 背景：先黑，再叠战斗背景图（压暗，突出节点）
    auto black = LayerColor::create(Color4B(14, 12, 18, 255));
    DisplaySettings::coverScreen(black);
    this->addChild(black, -3);

    auto bg = Sprite::create("ui/battle/bg_battle.jpg");
    if (bg != nullptr)
    {
        DisplaySettings::coverScreen(bg);
        bg->setOpacity(120);
        this->addChild(bg, -2);
    }
}

void MapScene::buildTopBar()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    _topBar = TopBar::create(
        [this]() {
            auto& game = GameManager::getInstance();
            const auto& runState = game.getRunState();
            const int slot = game.characterSelect().localIndex();
            const auto& state = runState.at(slot >= 0 ? static_cast<std::size_t>(slot) : 0);
            showToast(StringUtils::format("牌组共 %d 张（战斗中可查看）",
                                          static_cast<int>(state.deck.size())));
        },
        // 顶栏菜单既可能是单机返回，也可能是联机退出；统一清理房间和连接，
        // 否则再次进入 LAN_LOBBY 时 LanSession 仍会停留在 IN_GAME。
        [this]() {
            GameManager::getInstance().leaveGameToMenu();
            SceneRouter::goTo(GameState::MENU);
        });
    _topBar->setPosition(origin.x, origin.y + 592.0f);
    this->addChild(_topBar, 12);

    _topBar->setPotions(0);
    refreshTopBarValues();
}

void MapScene::refreshTopBarValues()
{
    if (_topBar == nullptr) return;
    auto& gm = GameManager::getInstance();
    const auto& run = gm.getRunState();
    if (run.players.empty()) return;
    const int slot = gm.characterSelect().localIndex();
    const auto& me = run.at(slot >= 0 ? static_cast<std::size_t>(slot) : 0);
    _topBar->setPlayer(me.characterId == "silent" ? "静默猎手" : "铁甲战士", me.hp, me.maxHp);
    _topBar->setGold(me.money);
    _topBar->setDeckCount(static_cast<int>(me.deck.size()));
    _topBar->setCenterText(StringUtils::format("第 %d 章 · 第 %d 层", run.currentChapter(), std::max(1, run.floor)));

    if (_relicBar != nullptr)
    {
        _relicBar->setRelics(gm.localRunPlayer().relics);
    }
}

Vec2 MapScene::nodePosition(int row, int col) const
{
    const auto& run = GameManager::getInstance().getRunState();
    const auto& graph = run.map.graph();
    const auto origin = Director::getInstance()->getVisibleOrigin();

    const int cols = std::max(1, graph.totalCols);
    const float x = origin.x + 480.0f + (static_cast<float>(col) - (cols - 1) * 0.5f) * kColGap;
    const float rowGap = (kTopY - kBottomY) / std::max(1, graph.totalRows - 1);
    const float y = origin.y + kBottomY + static_cast<float>(row) * rowGap;
    return Vec2(x, y);
}

void MapScene::saveCheckpoint()
{
    auto& game = GameManager::getInstance();
    if (!game.canSaveCurrentRun()) return;

    // 使用底部常驻提示，避免覆盖宝箱和休息的飘字。下一次存档成功后恢复。
    std::string error;
    if (!game.saveCurrentRun("", &error))
    {
        _hint->setString("自动存档失败（" + error + "），请检查磁盘空间和写入权限");
        _hint->setColor(Theme::gold());
        return;
    }
    _hint->setString(kMapHint);
    _hint->setColor(Theme::dim());
}

void MapScene::refreshMap()
{
    if (_mapLayer == nullptr)
    {
        return;
    }

    _mapLayer->removeAllChildren();

    auto& run = GameManager::getInstance().getRunState();
    const auto& graph = run.map.graph();

    if (graph.nodes.empty())
    {
        auto empty = Theme::label("本局没有地图数据", Theme::font(), 20);
        empty->setColor(Theme::text());
        empty->setPosition(Director::getInstance()->getVisibleOrigin().x + 480.0f,
                           Director::getInstance()->getVisibleOrigin().y + 320.0f);
        _mapLayer->addChild(empty);
        return;
    }

    const auto available = run.map.availableNextNodeIds();
    const auto& progress = run.map.progress();
    const int currentId = progress.currentNodeId;

    // ---- 连线 ----
    auto lines = DrawNode::create();
    _mapLayer->addChild(lines, 0);

    for (const auto& node : graph.nodes)
    {
        const Vec2 from = nodePosition(node.row, node.col);
        const bool fromCurrent = (node.id == currentId);

        for (int nextId : node.nextIds)
        {
            const MapNode* child = graph.findNode(nextId);
            if (child == nullptr)
            {
                continue;
            }
            const Vec2 to = nodePosition(child->row, child->col);
            const Color4F color = fromCurrent
                ? Color4F(Color3B(226, 196, 120), 0.85f)
                : Color4F(Color3B(120, 112, 104), 0.30f);
            lines->drawSegment(from, to, fromCurrent ? 3.0f : 2.0f, color);
        }
    }

    // ---- 节点 ----
    for (const auto& node : graph.nodes)
    {
        const Vec2 pos = nodePosition(node.row, node.col);
        const bool visited  = run.map.isVisited(node.id);
        const bool isCurrent = (node.id == currentId);
        const bool canGo = std::find(available.begin(), available.end(), node.id) != available.end();

        const NodeStyle style = styleOf(node.type);

        auto dot = DrawNode::create();
        dot->setPosition(pos);

        const float fillAlpha = visited && !isCurrent ? 0.28f : 0.95f;
        dot->drawSolidCircle(Vec2::ZERO, kNodeRadius, 0.0f, 28,
                             Color4F(style.color, fillAlpha));

        Color4F ring;
        if (canGo)
        {
            ring = Color4F(Color3B(240, 202, 126), 1.0f);
        }
        else if (isCurrent)
        {
            ring = Color4F(Color3B(255, 255, 255), 0.95f);
        }
        else
        {
            ring = Color4F(Color3B(96, 90, 84), 0.75f);
        }

        // drawCircle 不支持线宽，用几圈同心圆模拟粗描边
        const int ringCount = canGo ? 3 : 2;
        for (int k = 0; k < ringCount; ++k)
        {
            dot->drawCircle(Vec2::ZERO, kNodeRadius - static_cast<float>(k), 0.0f, 28, false, ring);
        }

        _mapLayer->addChild(dot, 1);

        auto text = Theme::label(style.text, Theme::font(), 18);
        text->setColor(visited && !isCurrent ? Color3B(160, 156, 150) : Color3B(255, 252, 244));
        text->setPosition(pos);
        _mapLayer->addChild(text, 2);

        // 可点节点：金色光环呼吸
        if (canGo)
        {
            auto glow = DrawNode::create();
            glow->setPosition(pos);
            for (int k = 0; k < 2; ++k)
            {
                glow->drawCircle(Vec2::ZERO, kNodeRadius + 5.0f + static_cast<float>(k), 0.0f, 28,
                                 false, Color4F(Color3B(240, 202, 126), 0.55f));
            }
            glow->runAction(RepeatForever::create(Sequence::create(
                ScaleTo::create(0.8f, 1.12f),
                ScaleTo::create(0.8f, 1.0f),
                nullptr)));
            _mapLayer->addChild(glow, 0);
        }
    }

    if (_hint && GameManager::getInstance().networkBattleBridge().active())
    {
        _hint->setString(progress.bossDefeated ? "等待队伍完成章节结算…" : kMapHint);
    }
}

void MapScene::enterNode(int nodeId)
{
    Sound::sfx("click");
    auto& gm = GameManager::getInstance();
    auto& bridge = gm.networkBattleBridge();
    if (bridge.active())
    {
        // 成员只提交选择；房主通过 MAP_SELECT_NODE 处理，并广播 RUN_STATE。
        if (!bridge.isHost())
        {
            bridge.requestMapNode(gm.lanSession(), gm.getRunState(), nodeId);
            showToast("路线已发送，等待房主同步");
            return;
        }
        if (!bridge.requestMapNode(gm.lanSession(), gm.getRunState(), nodeId))
        {
            std::string notice;
            if (bridge.takeNotice(notice)) showToast(notice);
            return;
        }
        MapNodeOutcome outcome;
        if (bridge.takeMapOutcome(outcome)) applyMapOutcome(outcome);
        return;
    }

    applyMapOutcome(gm.getRunState().enterMapNode(nodeId));
}

void MapScene::applyMapOutcome(const MapNodeOutcome& outcome)
{
    // 房主和成员拿到同一份 outcome 后都由这里决定留在 MAP 还是切到战斗。
    if (!outcome.accepted)
    {
        showToast("这个节点现在走不了");
        return;
    }

    if (outcome.nextState == GameState::BATTLE)
    {
        SceneRouter::goTo(GameState::BATTLE);
        return;
    }

    if (outcome.nodeType == MapNodeType::REST)
    {
        refreshTopBarValues();
        refreshMap();
        syncCamp();
        return;
    }

    std::string message;
    if (outcome.nodeType == MapNodeType::TREASURE)
    {
        // 只展示本地玩家拿到的遗物；逐个弹出（图片 + 名称 + 效果）
        std::vector<std::string> localRelics;
        const auto& localPlayer = GameManager::getInstance().localRunPlayer();
        for (const auto& reward : outcome.grantedRelics)
        {
            if (reward.playerUid == localPlayer.uid)
            {
                localRelics.push_back(reward.relicId);
            }
        }

        if (!localRelics.empty())
        {
            showRelicPopup(localRelics);
        }
        else
        {
            message = outcome.grantedRelics.empty() ? "宝箱：空无一物" : "宝箱：获得遗物";
        }
    }
    else if (outcome.nodeType == MapNodeType::SHOP)
    {
        message = "商店：尚未开放";
    }
    else
    {
        message = "继续前进";
    }

    if (!message.empty())
    {
        showToast(message);
    }

    // 宝箱即时结算后落盘（联机时 saveCheckpoint 会自行跳过），
    // 再刷新顶部生命/金币/牌组。refreshTopBarValues 按本地角色槽位取值。
    saveCheckpoint();
    refreshTopBarValues();
    refreshMap();
}

void MapScene::showToast(const std::string& text)
{
    if (_toast == nullptr)
    {
        return;
    }

    _toast->stopAllActions();
    _toast->setString(text);
    _toast->setOpacity(255);
    _toast->runAction(Sequence::create(
        DelayTime::create(1.6f),
        FadeOut::create(0.5f),
        nullptr));
}

// ---------------------------------------------------------------------------
// 宝箱：获得遗物弹窗
// ---------------------------------------------------------------------------
void MapScene::showRelicPopup(const std::vector<std::string>& relicIds)
{
    for (const auto& id : relicIds)
    {
        _relicPopupQueue.push_back(id);
    }

    if (_relicPopup == nullptr)
    {
        openNextRelicPopup();
    }
}

void MapScene::openNextRelicPopup()
{
    if (_relicPopupQueue.empty())
    {
        return;
    }

    const std::string relicId = _relicPopupQueue.front();
    _relicPopupQueue.erase(_relicPopupQueue.begin());

    const auto origin = Director::getInstance()->getVisibleOrigin();

    _relicPopup = Node::create();
    this->addChild(_relicPopup, 40);

    // 遮罩：挡住背后的地图点击
    auto mask = LayerColor::create(Color4B(0, 0, 0, 180), 2000, 2000);
    mask->setPosition(-520, -680);
    _relicPopup->addChild(mask, 0);

    auto maskListener = EventListenerTouchOneByOne::create();
    maskListener->setSwallowTouches(true);
    maskListener->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(maskListener, mask);

    // 面板
    auto panel = LayerColor::create(Color4B(Theme::panel()), 460, 420);
    panel->setPosition(origin.x + 250.0f, origin.y + 110.0f);
    _relicPopup->addChild(panel, 1);

    auto border = DrawNode::create();
    border->drawRect(Vec2(origin.x + 250.0f, origin.y + 110.0f),
                     Vec2(origin.x + 710.0f, origin.y + 530.0f),
                     Color4F(Color3B(96, 90, 78)));
    _relicPopup->addChild(border, 2);

    auto title = Label::createWithSystemFont("获得遗物", Theme::font(), 28);
    title->setColor(Theme::gold());
    title->setPosition(origin.x + 480.0f, origin.y + 500.0f);
    _relicPopup->addChild(title, 3);

    // 遗物图片
    const RelicDef* def = RelicDatabase::instance().find(relicId);
    Sprite* icon = Sprite::create("ui/relics/" + relicId + ".png");
    if (icon != nullptr)
    {
        const Size size = icon->getContentSize();
        if (size.width > 0.0f && size.height > 0.0f)
        {
            const float scale = std::min(150.0f / size.width, 150.0f / size.height);
            icon->setScale(scale);
        }
        icon->setPosition(origin.x + 480.0f, origin.y + 405.0f);
        _relicPopup->addChild(icon, 3);
    }

    // 名称
    auto nameLabel = Label::createWithSystemFont(def != nullptr ? def->name : relicId,
                                                 Theme::font(), 26);
    nameLabel->setColor(Theme::text());
    nameLabel->setPosition(origin.x + 480.0f, origin.y + 295.0f);
    _relicPopup->addChild(nameLabel, 3);

    // 效果
    auto descLabel = Label::createWithSystemFont(def != nullptr ? def->description : "",
                                                 Theme::font(), 18);
    descLabel->setColor(Theme::dim());
    descLabel->setAnchorPoint(Vec2(0.5f, 1.0f));
    descLabel->setPosition(origin.x + 480.0f, origin.y + 262.0f);
    descLabel->setWidth(390.0f);
    descLabel->setOverflow(Label::Overflow::RESIZE_HEIGHT);
    descLabel->setLineSpacing(5.0f);
    _relicPopup->addChild(descLabel, 3);

    // 确定
    auto okLabel = Label::createWithSystemFont("确定", Theme::font(), 26);
    okLabel->setColor(Theme::gold());
    auto okItem = MenuItemLabel::create(okLabel, [this](Ref*) { closeRelicPopup(); });
    auto menu = Menu::create(okItem, nullptr);
    menu->setPosition(origin.x + 480.0f, origin.y + 160.0f);
    _relicPopup->addChild(menu, 4);
}

void MapScene::closeRelicPopup()
{
    if (_relicPopup != nullptr)
    {
        _relicPopup->removeFromParent();
        _relicPopup = nullptr;
    }

    if (!_relicPopupQueue.empty())
    {
        openNextRelicPopup();
    }
}

void MapScene::syncCamp()
{
    auto& gm = GameManager::getInstance();
    const auto& run = gm.getRunState();
    const auto* node = run.map.currentNode();
    if (!node || node->type != MapNodeType::REST || run.map.progress().currentNodeResolved || run.players.empty())
    {
        if (_camp) _camp->removeFromParent();
        _camp = nullptr;
        _campNode = -1;
        _waitingAtCamp = false;
        return;
    }
    const bool waiting = !gm.localRunPlayer().restPending;
    if (_camp && _campNode == node->id && _waitingAtCamp == waiting) return;
    _campNode = node->id;
    _waitingAtCamp = waiting;
    showCamp();
}

void MapScene::chooseCamp(std::uint32_t cardUid)
{
    auto& gm = GameManager::getInstance();
    auto& run = gm.getRunState();
    auto& bridge = gm.networkBattleBridge();
    if (_campNode < 0 || _waitingAtCamp) return;
    const bool ok = bridge.active()
        ? bridge.requestRest(gm.lanSession(), run, _campNode, cardUid)
        : run.map.chooseRest(run, gm.localPlayerIndex(), _campNode, cardUid);
    if (!ok)
    {
        showCamp();
        showToast("选择未生效，请重试");
        return;
    }
    if (bridge.active() && !bridge.isHost())
    {
        showToast("已提交，等待房主确认");
        return;
    }
    refreshTopBarValues();
    refreshMap();
    syncCamp();
    if (run.map.progress().currentNodeResolved)
    {
        saveCheckpoint();
        showToast(cardUid ? "卡牌已加强" : "休息完毕");
    }
}

void MapScene::showCamp(int page, std::uint32_t preview)
{
    if (_camp) _camp->removeFromParent();
    _camp = Node::create();
    addChild(_camp, 20);
    _toast->setLocalZOrder(25);
    auto mask = LayerColor::create(Color4B(7, 6, 14, 222));
    DisplaySettings::coverScreen(mask);
    _camp->addChild(mask);
    auto block = EventListenerTouchOneByOne::create();
    block->setSwallowTouches(true);
    block->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(block, mask);

    auto panel = LayerColor::create(Color4B(33, 29, 41, 250), 840, 436);
    panel->setPosition(60, 110);
    _camp->addChild(panel, 1);
    auto frame = DrawNode::create();
    frame->drawRect(Vec2(60,110), Vec2(900,546), Color4F(Theme::gold()));
    _camp->addChild(frame, 2);
    auto label = [this](const std::string& text, float x, float y, int size, Color3B color) {
        auto l = Theme::label(text, Theme::font(), static_cast<float>(size));
        l->setPosition(x,y);
        l->setColor(color);
        _camp->addChild(l, 3);
    };
    auto button = [this](const std::string& text, float x, float y, float width,
                         const ccMenuCallback& callback, bool enabled = true) {
        auto l = Theme::label(text, Theme::font(), 21);
        l->setColor(Theme::gold());
        auto item = Theme::menuItem(l, callback);
        item->setContentSize(Size(width, 52));
        l->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
        l->setPosition(width/2, 26);
        auto plate = DrawNode::create();
        plate->drawSolidRect(Vec2::ZERO, Vec2(width,52), Color4F(Color3B(63,48,36)));
        plate->drawRect(Vec2::ZERO, Vec2(width,52), Color4F(enabled ? Theme::gold() : Theme::dim()));
        item->addChild(plate,-1);
        item->setEnabled(enabled);
        auto menu = Menu::create(item,nullptr);
        menu->setPosition(x,y);
        _camp->addChild(menu,4);
    };
    const auto& player = GameManager::getInstance().localRunPlayer();
    label(page < 0 ? "营火休息处" : preview ? "确认加强" : "选择要加强的卡牌",480,499,30,Theme::gold());
    if (_waitingAtCamp)
    {
        label("等待其他队员完成选择",480,340,23,Theme::text());
        button("返回主菜单",480,198,200,[](Ref*) {
            GameManager::getInstance().leaveGameToMenu();
            SceneRouter::goTo(GameState::MENU);
        });
        return;
    }

    std::vector<CardInstance> cards;
    for (const auto& card : player.deck)
    {
        const auto* def = CardDatabase::instance().find(card.defId);
        if (card.uid && !card.upgraded && def && def->canUpgrade) cards.push_back(card);
    }
    if (page < 0)
    {
        const int heal = player.restHealAmount();
        label(StringUtils::format("当前生命  %d / %d     本次只能选择一项",player.hp,player.maxHp),
              480,417,20,Theme::text());
        button("加强卡牌",290,314,290,[this](Ref*) { showCamp(0); },!cards.empty());
        button(heal ? "回血" : cards.empty() ? "休息并继续" : "生命已满",670,314,290,
               [this](Ref*) { chooseCamp(0); },heal > 0 || cards.empty());
        label(cards.empty() ? "暂无可加强的牌" : "永久升级牌组中的一张牌",290,249,18,Theme::dim());
        label(heal ? StringUtils::format("回复 %d 点生命（最大生命的 30%%）",heal) : "无需回复生命",
              670,249,18,heal ? Theme::good() : Theme::dim());
        label("选择加强后可先预览，再确认或返回",480,165,16,Theme::dim());
        return;
    }
    if (preview)
    {
        for (auto card : cards)
        {
            if (card.uid != preview) continue;
            const auto* def = CardDatabase::instance().find(card.defId);
            for (int side = 0; side < 2; ++side)
            {
                card.upgraded = side == 1;
                auto view = CardView::create(card,*def,nullptr);
                view->setTouchEnabled(false);
                view->setScale(1.36f);
                view->setPosition(side ? 620.0f : 340.0f, 215.0f);
                _camp->addChild(view,3);
            }
            label("升级为",480,330,18,Theme::good());
            button("确认加强",620,160,190,[this,preview](Ref*) { chooseCamp(preview); });
            break;
        }
        button("重新选牌",340,160,190,[this,page](Ref*) { showCamp(page); });
        return;
    }
    const int count = static_cast<int>(cards.size());
    const int start = page * 5;
    const int shown = std::min(5, count - start);
    for (int i = 0; i < shown; ++i)
    {
        const auto& card = cards[start+i];
        const auto uid = card.uid;
        auto view = CardView::create(card,*CardDatabase::instance().find(card.defId),
            [this,page,uid]() { showCamp(page,uid); });
        view->setScale(1.18f);
        view->setPosition(480.0f + (i - (shown - 1)*0.5f) * 156.0f,235);
        _camp->addChild(view,3);
    }
    label(StringUtils::format("%d / %d",page+1,(count+4)/5),480,210,16,Theme::dim());
    button("上一页",240,158,150,[this,page](Ref*) { showCamp(page-1); },page>0);
    button("返回",480,158,150,[this](Ref*) { showCamp(); });
    button("下一页",720,158,150,[this,page](Ref*) { showCamp(page+1); },start+shown<count);
}
