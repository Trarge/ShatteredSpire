#include "Scenes/RewardScene.h"

#include <algorithm>

#include "Card/CardDatabase.h"
#include "Core/GameManager.h"
#include "Map/Map.h"
#include "Network/LanSession.h"
#include "Network/NetworkBattleBridge.h"
#include "Relic/RelicDatabase.h"
#include "Scenes/SceneRouter.h"
#include "UI/CardView.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    const float kRowWidth  = 560.0f;
    const float kRowHeight = 74.0f;
    const float kRowGap    = 88.0f;
    const float kRowTopY   = 470.0f;
}

Scene* RewardScene::createScene()
{
    auto scene = Scene::create();
    auto layer = RewardScene::create();
    scene->addChild(layer);
    return scene;
}

bool RewardScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    buildBackground();
    {
        auto& gm = GameManager::getInstance();
        auto& bridge = gm.networkBattleBridge();
        _networkReward = bridge.active();
        _lanSession = &gm.lanSession();
        if (_networkReward)
        {
            bridge.enterRewardScene(*_lanSession);
            scheduleUpdate();
        }
    }
    collectRewards();

    _listLayer = Node::create();
    this->addChild(_listLayer, 5);

    rebuildList();

    const auto& run = GameManager::getInstance().getRunState();
    std::string destination = "返回地图 →";
    if (run.isVictory()) destination = "通关结算 →";
    else if (run.map.progress().bossDefeated)
        destination = StringUtils::format("进入第 %d 章 →", run.currentChapter() + 1);
    auto nextLabel = Label::createWithSystemFont(destination, Theme::font(), 26);
    nextLabel->setColor(Theme::gold());
    nextLabel->enableOutline(Color4B(0, 0, 0, 200), 3);
    auto nextItem = MenuItemLabel::create(nextLabel, CC_CALLBACK_1(RewardScene::onNextPage, this));
    auto nextMenu = Menu::create(nextItem, nullptr);
    nextMenu->setPosition(Director::getInstance()->getVisibleOrigin().x + 480.0f,
                          Director::getInstance()->getVisibleOrigin().y + 74.0f);
    this->addChild(nextMenu, 8);

    _hint = Label::createWithSystemFont("点击奖励领取", Theme::font(), 16);
    _hint->setColor(Theme::dim());
    _hint->setPosition(Director::getInstance()->getVisibleOrigin().x + 480.0f,
                       Director::getInstance()->getVisibleOrigin().y + 120.0f);
    this->addChild(_hint, 6);

    return true;
}

void RewardScene::update(float dt)
{
    CC_UNUSED_PARAM(dt);
    if (!_networkReward || _lanSession == nullptr) return;
    auto& gm = GameManager::getInstance();
    auto& bridge = gm.networkBattleBridge();
    // 奖励阶段只收房主的 RUN_STATE（含权威卡牌 uid）和定向拒绝。
    bridge.pollReward(*_lanSession, gm.getRunState());
    bridge.takeRunStateRefresh();
    // 房主断线时中继会关闭房间，继续等待将永远收不到换章消息。
    if (_lanSession->state() == network::SessionState::CLOSED)
    {
        unscheduleUpdate();
        gm.leaveGameToMenu();
        SceneRouter::goTo(GameState::MENU);
        return;
    }
    if (bridge.takeChapterExit())
    {
        unscheduleUpdate();
        SceneRouter::goTo(gm.getRunState().isVictory() ? GameState::GAME_OVER : GameState::MAP);
        return;
    }
    std::string notice;
    if (bridge.takeNotice(notice) && _hint != nullptr)
    {
        _hint->setString(notice);
    }
}

void RewardScene::buildBackground()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();
    const auto size   = Director::getInstance()->getVisibleSize();

    auto black = LayerColor::create(Color4B(12, 10, 16, 255), size.width, size.height);
    black->setPosition(origin);
    this->addChild(black, -3);

    auto bg = Sprite::create("ui/battle/bg_battle.jpg");
    if (bg != nullptr)
    {
        const Size s = bg->getContentSize();
        bg->setScale(std::max(size.width / s.width, size.height / s.height));
        bg->setPosition(origin.x + size.width * 0.5f, origin.y + size.height * 0.5f);
        bg->setOpacity(90);
        this->addChild(bg, -2);
    }

    auto title = Label::createWithSystemFont("战斗胜利", Theme::font(), 44);
    title->setColor(Theme::gold());
    title->enableOutline(Color4B(50, 26, 8, 255), 5);
    title->enableShadow(Color4B(0, 0, 0, 200), Size(4, -4), 6);
    title->setPosition(origin.x + 480.0f, origin.y + 566.0f);
    this->addChild(title, 4);
}

void RewardScene::collectRewards()
{
    auto& gm = GameManager::getInstance();
    RunState& run = gm.getRunState();

    // 结算当前地图节点：金币 / 遗物在这里入账，返回的是"给了什么"，用来展示
    const MapNodeOutcome outcome = run.completeCurrentMapNode();
    if (run.isVictory())
    {
        gm.clearSavedRunOnRunEnd();   // 仅清理单机通关存档
    }

    if (outcome.goldGranted > 0)
    {
        Row row;
        row.kind  = Kind::GOLD;
        row.title = StringUtils::format("获得 %d 金币", outcome.goldGranted);
        row.detail = "金币已入账，点击标记为已领取";
        _rows.push_back(row);
    }

    for (const auto& reward : outcome.grantedRelics)
    {
        if (reward.playerUid != gm.localRunPlayer().uid) continue;
        const RelicDef* def = RelicDatabase::instance().find(reward.relicId);
        Row row;
        row.kind   = Kind::RELIC;
        row.title  = def != nullptr ? StringUtils::format("获得遗物：%s", def->name.c_str())
                                    : StringUtils::format("获得遗物：%s", reward.relicId.c_str());
        row.detail = def != nullptr ? def->description : "";
        _rows.push_back(row);
    }

    // 卡牌奖励（三选一）：真正需要玩家操作的奖励
    Row card;
    card.kind   = Kind::CARD;
    card.title  = "卡牌奖励：三选一";
    card.detail = "点击选择一张加入牌组";
    _rows.push_back(card);
}

void RewardScene::rebuildList()
{
    if (_listLayer == nullptr)
    {
        return;
    }

    _listLayer->removeAllChildren();

    const auto origin = Director::getInstance()->getVisibleOrigin();

    for (std::size_t i = 0; i < _rows.size(); ++i)
    {
        Row& row = _rows[i];
        const float y = origin.y + kRowTopY - kRowGap * static_cast<float>(i);

        auto node = Node::create();
        node->setContentSize(Size(kRowWidth, kRowHeight));
        node->setAnchorPoint(Vec2(0.0f, 0.0f));
        node->setPosition(Vec2(origin.x + 480.0f - kRowWidth * 0.5f, y));
        _listLayer->addChild(node, 1);
        row.node = node;

        auto bg = DrawNode::create();
        const Color3B fill = row.claimed ? Color3B(26, 24, 30) : Color3B(38, 36, 46);
        bg->drawSolidRect(Vec2(0.0f, 0.0f), Vec2(kRowWidth, kRowHeight), Color4F(fill, 0.95f));
        bg->drawRect(Vec2(0.0f, 0.0f), Vec2(kRowWidth, kRowHeight),
                     Color4F(row.claimed ? Color3B(70, 66, 76) : Color3B(120, 108, 78)));
        node->addChild(bg, 0);

        auto title = Label::createWithSystemFont(row.title, Theme::font(), 24);
        title->setColor(row.claimed ? Color3B(120, 116, 110) : Theme::text());
        title->setAnchorPoint(Vec2(0.0f, 0.5f));
        title->setPosition(Vec2(24.0f, kRowHeight * 0.62f));
        node->addChild(title, 1);

        auto detail = Label::createWithSystemFont(row.detail, Theme::font(), 15);
        detail->setColor(row.claimed ? Color3B(90, 86, 82) : Theme::dim());
        detail->setAnchorPoint(Vec2(0.0f, 0.5f));
        detail->setPosition(Vec2(24.0f, kRowHeight * 0.26f));
        node->addChild(detail, 1);

        auto state = Label::createWithSystemFont(row.claimed ? "已领取" : "领取",
                                                 Theme::font(), 20);
        state->setColor(row.claimed ? Color3B(110, 106, 100) : Theme::gold());
        state->setAnchorPoint(Vec2(1.0f, 0.5f));
        state->setPosition(Vec2(kRowWidth - 24.0f, kRowHeight * 0.5f));
        node->addChild(state, 1);

        // 点击领取
        auto listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);
        listener->onTouchBegan = [this, i](Touch* touch, Event*) {
            if (i >= _rows.size() || _rows[i].claimed)
            {
                return false;
            }
            const Vec2 local = _rows[i].node->convertToNodeSpace(touch->getLocation());
            if (local.x < 0.0f || local.y < 0.0f || local.x > kRowWidth || local.y > kRowHeight)
            {
                return false;
            }
            onRowClicked(static_cast<int>(i));
            return true;
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, node);
    }
}

void RewardScene::onRowClicked(int index)
{
    if (_waitingForTeam || index < 0 || index >= static_cast<int>(_rows.size()))
    {
        return;
    }

    Row& row = _rows[static_cast<std::size_t>(index)];
    if (row.claimed)
    {
        return;
    }

    if (row.kind == Kind::CARD)
    {
        openCardPicker();
        return;
    }

    // 金币 / 遗物：已经入账，这里只标记已领取
    row.claimed = true;
    rebuildList();
}

void RewardScene::openCardPicker()
{
    if (_cardOverlay != nullptr)
    {
        return;
    }

    auto& gm = GameManager::getInstance();
    RunState& run = gm.getRunState();
    if (run.players.empty())
    {
        return;
    }

    const auto& pool = CardDatabase::instance().idsOfPool(gm.localRunPlayer().characterId);
    if (pool.empty())
    {
        return;
    }

    _offered.clear();
    _selected = -1;

    for (int i = 0; i < 3; ++i)
    {
        const int pick = gm.getRng().range(0, static_cast<int>(pool.size()) - 1);
        _offered.push_back(CardDatabase::instance().makeInstance(pool[static_cast<std::size_t>(pick)]));
    }

    const auto origin = Director::getInstance()->getVisibleOrigin();

    _cardOverlay = Node::create();
    this->addChild(_cardOverlay, 20);

    auto mask = LayerColor::create(Color4B(0, 0, 0, 205), 2000, 2000);
    mask->setPosition(-520, -680);
    _cardOverlay->addChild(mask, 0);

    auto maskListener = EventListenerTouchOneByOne::create();
    maskListener->setSwallowTouches(true);
    maskListener->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(maskListener, mask);

    auto title = Label::createWithSystemFont("选择一张卡牌加入牌组", Theme::font(), 30);
    title->setColor(Theme::gold());
    title->setPosition(origin.x + 480.0f, origin.y + 552.0f);
    _cardOverlay->addChild(title, 2);

    _cardLayer = Node::create();
    _cardOverlay->addChild(_cardLayer, 2);
    _cardViews.clear();

    const float xs[3] = { 340.0f, 480.0f, 620.0f };
    for (int i = 0; i < 3 && i < static_cast<int>(_offered.size()); ++i)
    {
        const CardDef* def = CardDatabase::instance().find(_offered[static_cast<std::size_t>(i)].defId);
        if (def == nullptr)
        {
            continue;
        }

        CardView* view = CardView::create(_offered[static_cast<std::size_t>(i)], *def, [this, i]() {
            selectCard(i);
        });
        if (view == nullptr)
        {
            continue;
        }

        view->setHomePosition(Vec2(origin.x + xs[i], origin.y + 360.0f), false);
        view->setPosition(Vec2(origin.x + xs[i], origin.y + 360.0f));
        _cardLayer->addChild(view);
        _cardViews.push_back(view);
    }

    // 确定 / 跳过
    _confirmLabel = Label::createWithSystemFont("确定", Theme::font(), 26);
    _confirmLabel->setColor(Color3B(110, 106, 100));
    _confirmItem = MenuItemLabel::create(_confirmLabel, [this](Ref*) {
        if (_selected < 0 || _selected >= static_cast<int>(_offered.size()))
        {
            return;
        }

        auto& gm = GameManager::getInstance();
        if (_networkReward && _lanSession != nullptr)
        {
            // 联机三选一不直接改本地牌组；房主验证后广播 RUN_STATE 再覆盖本地。
            const auto& chosen = _offered[static_cast<std::size_t>(_selected)];
            const auto result = gm.networkBattleBridge().chooseRewardCard(
                *_lanSession, gm.getRunState(), chosen.defId, chosen.upgraded);
            if (result == network::NetworkBattleBridge::CommandResult::REJECTED)
            {
                return;
            }
        }
        else
        {
            gm.localRunPlayer().deck.push_back(
                _offered[static_cast<std::size_t>(_selected)]);
        }

        for (auto& row : _rows)
        {
            if (row.kind == Kind::CARD)
            {
                row.claimed = true;
            }
        }

        closeCardPicker();
        rebuildList();
    });

    auto skipLabel = Label::createWithSystemFont("跳过", Theme::font(), 26);
    skipLabel->setColor(Theme::text());
    auto skipItem = MenuItemLabel::create(skipLabel, [this](Ref*) { closeCardPicker(); });

    auto menu = Menu::create(_confirmItem, skipItem, nullptr);
    menu->setPosition(Vec2::ZERO);
    _confirmItem->setPosition(origin.x + 410.0f, origin.y + 180.0f);
    skipItem->setPosition(origin.x + 550.0f, origin.y + 180.0f);
    _cardOverlay->addChild(menu, 3);

    refreshConfirmButton();
}

void RewardScene::closeCardPicker()
{
    if (_cardOverlay != nullptr)
    {
        _cardOverlay->removeFromParent();
        _cardOverlay = nullptr;
    }
    _cardLayer = nullptr;
    _cardViews.clear();
    _selected = -1;
    _confirmLabel = nullptr;
    _confirmItem = nullptr;
}

void RewardScene::selectCard(int index)
{
    if (index < 0 || index >= static_cast<int>(_cardViews.size()))
    {
        return;
    }

    _selected = index;
    for (std::size_t i = 0; i < _cardViews.size(); ++i)
    {
        _cardViews[i]->setSelected(static_cast<int>(i) == index);
    }
    refreshConfirmButton();
}

void RewardScene::refreshConfirmButton()
{
    if (_confirmLabel == nullptr || _confirmItem == nullptr)
    {
        return;
    }

    const bool ready = (_selected >= 0);
    _confirmLabel->setColor(ready ? Theme::gold() : Color3B(110, 106, 100));
    _confirmItem->setEnabled(ready);
}

void RewardScene::onNextPage(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (_waitingForTeam) return;
    bool hasUnclaimed = false;
    for (const auto& row : _rows)
    {
        if (!row.claimed)
        {
            hasUnclaimed = true;
            break;
        }
    }

    if (hasUnclaimed)
    {
        showUnclaimedDialog();
        return;
    }

    goNext();
}

void RewardScene::showUnclaimedDialog()
{
    if (_dialog != nullptr)
    {
        return;
    }

    const auto origin = Director::getInstance()->getVisibleOrigin();

    std::string list;
    for (const auto& row : _rows)
    {
        if (!row.claimed)
        {
            list += "· " + row.title + "\n";
        }
    }

    _dialog = Node::create();
    this->addChild(_dialog, 30);

    auto mask = LayerColor::create(Color4B(0, 0, 0, 190), 2000, 2000);
    mask->setPosition(-520, -680);
    _dialog->addChild(mask, 0);

    auto maskListener = EventListenerTouchOneByOne::create();
    maskListener->setSwallowTouches(true);
    maskListener->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(maskListener, mask);

    auto panel = LayerColor::create(Color4B(Theme::panel()), 460, 260);
    panel->setPosition(origin.x + 250.0f, origin.y + 190.0f);
    _dialog->addChild(panel, 1);

    auto title = Label::createWithSystemFont("还有奖励未领取", Theme::font(), 24);
    title->setColor(Theme::gold());
    title->setPosition(origin.x + 480.0f, origin.y + 412.0f);
    _dialog->addChild(title, 2);

    auto body = Label::createWithSystemFont(list, Theme::font(), 18);
    body->setColor(Theme::text());
    body->setAnchorPoint(Vec2(0.0f, 1.0f));
    body->setPosition(origin.x + 280.0f, origin.y + 380.0f);
    body->setWidth(400.0f);
    _dialog->addChild(body, 2);

    auto continueLabel = Label::createWithSystemFont("继续（跳过）", Theme::font(), 22);
    continueLabel->setColor(Theme::text());
    auto continueItem = MenuItemLabel::create(continueLabel, [this](Ref*) {
        closeUnclaimedDialog();
        goNext();
    });

    auto cancelLabel = Label::createWithSystemFont("取消", Theme::font(), 22);
    cancelLabel->setColor(Theme::dim());
    auto cancelItem = MenuItemLabel::create(cancelLabel, [this](Ref*) { closeUnclaimedDialog(); });

    auto menu = Menu::create(continueItem, cancelItem, nullptr);
    menu->setPosition(Vec2::ZERO);
    continueItem->setPosition(origin.x + 390.0f, origin.y + 240.0f);
    cancelItem->setPosition(origin.x + 570.0f, origin.y + 240.0f);
    _dialog->addChild(menu, 2);
}

void RewardScene::closeUnclaimedDialog()
{
    if (_dialog != nullptr)
    {
        _dialog->removeFromParent();
        _dialog = nullptr;
    }
}

void RewardScene::goNext()
{
    auto& game = GameManager::getInstance();
    auto& run = game.getRunState();
    if (run.map.progress().bossDefeated)
    {
        if (_networkReward)
        {
            _waitingForTeam = game.networkBattleBridge().finishChapterRewards(*_lanSession, run);
            _hint->setString(_waitingForTeam ? "等待队友完成领奖…" : "确认失败，请重试");
            return;
        }
        if (run.isVictory())
        {
            SceneRouter::goTo(GameState::GAME_OVER);
            return;
        }
        // 选牌或明确跳过后才换图，由新地图的初始化入口保存完整检查点。
        if (!run.advanceChapter())
        {
            _hint->setString("无法进入下一章");
            return;
        }
    }
    SceneRouter::goTo(GameState::MAP);
}
