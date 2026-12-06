#include "Scenes/BattleScene.h"

#include <algorithm>

#include "Card/CardDatabase.h"
#include "Core/GameManager.h"
#include "Enemy/EnemyDatabase.h"
#include "Scenes/SceneRouter.h"
#include "UI/CardView.h"
#include "UI/PileView.h"
#include "UI/Theme.h"

USING_NS_CC;

// ---------------------------------------------------------------------------
// 创建场景
// ---------------------------------------------------------------------------
Scene* BattleScene::createScene()
{
    auto scene = Scene::create();
    auto layer = BattleScene::create();
    scene->addChild(layer);
    return scene;
}

BattleScene::~BattleScene() = default;

const char* BattleScene::displayName(const std::string& characterId)
{
    // TODO(数据): 角色表（CharacterDatabase）就绪后改成查表
    if (characterId == "ironclad") return "铁甲战士";
    if (characterId == "silent")   return "静默猎手";
    return characterId.c_str();
}

// ---------------------------------------------------------------------------
// 初始化
// ---------------------------------------------------------------------------
bool BattleScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    const auto origin = Director::getInstance()->getVisibleOrigin();
    const auto size   = Director::getInstance()->getVisibleSize();

    auto bg = LayerColor::create(Color4B(Theme::bg()), size.width, size.height);
    bg->setPosition(origin);
    this->addChild(bg, -1);

    setupBattle();   // 先有数据
    buildHud();      // 再画界面
    refreshHud();    // 最后把数据刷上去

    auto listener = EventListenerKeyboard::create();
    listener->onKeyPressed = CC_CALLBACK_2(BattleScene::onKeyPressed, this);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);

    return true;
}

void BattleScene::setupBattle()
{
    auto& gm = GameManager::getInstance();

    // 从菜单直接进来的情况：还没有本局数据，先开一局（固定 1 个角色）
    if (gm.getRunState().players.empty())
    {
        gm.startNewRunMulti(0, { "ironclad" }, 80);
    }

    RunState& run = gm.getRunState();

    // Battle 持有 RunState 的引用，所以 RunState 必须比它活得久
    // （这里 RunState 在 GameManager 单例里，安全）
    _battle.reset(new Battle(run, run.seed));
    _battle->addPlayersFromRun();          // 血量 / 牌组从 RunState 带进来
    _battle->setLocalPlayer(0);            // 单机：本地玩家就是 0 号

    Enemy enemy = EnemyDatabase::instance().spawn("cultist");
    if (!enemy.alive())
    {
        // 敌表没加载 / id 写错时的兜底，避免一进战斗就「敌人已死」
        CCLOG("[BattleScene] 敌人生成失败（检查 data/enemies/index.json）");
        enemy.defId = "";
        enemy.name  = "测试敌人";
        enemy.maxHp = 20;
        enemy.hp    = 20;
    }
    _battle->addEnemy(enemy);

    _battle->start();
}

// ---------------------------------------------------------------------------
// 界面
// ---------------------------------------------------------------------------
void BattleScene::buildHud()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    // ---- 顶部：返回 + 回合 + 牌组 ----
    auto backLabel = Label::createWithSystemFont("← 返回菜单", Theme::font(), 20);
    backLabel->setColor(Theme::dim());
    auto backItem = MenuItemLabel::create(backLabel, CC_CALLBACK_1(BattleScene::onBack, this));
    auto backMenu = Menu::create(backItem, nullptr);
    backMenu->setPosition(origin.x + 80, origin.y + 606);
    this->addChild(backMenu, 10);

    _turnLabel = Label::createWithSystemFont("", Theme::font(), 20);
    _turnLabel->setColor(Theme::dim());
    _turnLabel->setAnchorPoint(Vec2(1.0f, 0.5f));
    _turnLabel->setPosition(origin.x + 790, origin.y + 606);
    this->addChild(_turnLabel, 10);

    const int deckCount = static_cast<int>(GameManager::getInstance().getRunState().local().deck.size());
    auto deckLabel = Label::createWithSystemFont(
        StringUtils::format("牌组 (%d)", deckCount), Theme::font(), 20);
    deckLabel->setColor(Theme::text());
    auto deckItem = MenuItemLabel::create(deckLabel, [this](Ref*) {
        openCardPanel("牌组", GameManager::getInstance().getRunState().local().deck);
    });
    auto deckMenu = Menu::create(deckItem, nullptr);
    deckMenu->setPosition(origin.x + 882, origin.y + 606);
    this->addChild(deckMenu, 10);

    // ---- 玩家面板 ----
    _playerLabel = Label::createWithSystemFont("", Theme::font(), 24);
    _playerLabel->setColor(Theme::text());
    _playerLabel->setPosition(origin.x + 180, origin.y + 430);
    this->addChild(_playerLabel, 5);

    _playerHpBar = DrawNode::create();
    this->addChild(_playerHpBar, 4);

    _energyLabel = Label::createWithSystemFont("", Theme::font(), 22);
    _energyLabel->setColor(Theme::energy());
    _energyLabel->setPosition(origin.x + 180, origin.y + 350);
    this->addChild(_energyLabel, 5);

    _blockLabel = Label::createWithSystemFont("", Theme::font(), 22);
    _blockLabel->setColor(Theme::block());
    _blockLabel->setPosition(origin.x + 180, origin.y + 316);
    this->addChild(_blockLabel, 5);

    // ---- 敌人面板 ----
    _enemyLabel = Label::createWithSystemFont("", Theme::font(), 24);
    _enemyLabel->setColor(Theme::text());
    _enemyLabel->setPosition(origin.x + 700, origin.y + 470);
    this->addChild(_enemyLabel, 5);

    _enemyHpBar = DrawNode::create();
    this->addChild(_enemyHpBar, 4);

    _intentLabel = Label::createWithSystemFont("", Theme::font(), 22);
    _intentLabel->setColor(Theme::gold());
    _intentLabel->setPosition(origin.x + 700, origin.y + 512);
    this->addChild(_intentLabel, 5);

    // ---- 左下角：抽牌堆 ----
    _drawPile = PileView::create("抽牌堆", Color3B(46, 66, 100), [this]() {
        if (_battle)
        {
            openCardPanel("抽牌堆", _battle->drawPileOf(_battle->localIndex()));
        }
    });
    _drawPile->setPosition(origin.x + 24, origin.y + 30);
    this->addChild(_drawPile, 5);

    // ---- 右下角：弃牌堆 ----
    _discardPile = PileView::create("弃牌堆", Color3B(84, 70, 54), [this]() {
        if (_battle)
        {
            openCardPanel("弃牌堆", _battle->discardPileOf(_battle->localIndex()));
        }
    });
    _discardPile->setPosition(origin.x + 852, origin.y + 30);
    this->addChild(_discardPile, 5);

    // 消耗堆没有实体牌，只显示数字
    _exhaustLabel = Label::createWithSystemFont("", Theme::font(), 16);
    _exhaustLabel->setColor(Theme::dim());
    _exhaustLabel->setPosition(origin.x + 480, origin.y + 24);
    this->addChild(_exhaustLabel, 5);

    // ---- 手牌层（每次刷新整体重建，牌数少，开销可以忽略）----
    _handLayer = Node::create();
    this->addChild(_handLayer, 6);

    // ---- 提示条 ----
    _tipLabel = Label::createWithSystemFont("", Theme::font(), 20);
    _tipLabel->setColor(Theme::gold());
    _tipLabel->setPosition(origin.x + 480, origin.y + 260);
    _tipLabel->setVisible(false);
    this->addChild(_tipLabel, 15);

    // ---- 敌人点击区（选中单体牌后点这里出牌）----
    auto enemyHit = Node::create();
    enemyHit->setContentSize(Size(340, 200));
    enemyHit->setPosition(origin.x + 540, origin.y + 380);
    this->addChild(enemyHit, 3);

    auto enemyListener = EventListenerTouchOneByOne::create();
    enemyListener->setSwallowTouches(true);
    enemyListener->onTouchBegan = [this, enemyHit](Touch* touch, Event*) {
        if (_selected < 0)
        {
            return false;   // 没在选目标，交给别的节点处理
        }
        const Vec2 local = enemyHit->convertToNodeSpace(touch->getLocation());
        if (local.x < 0 || local.y < 0 ||
            local.x > enemyHit->getContentSize().width ||
            local.y > enemyHit->getContentSize().height)
        {
            return false;
        }
        playSelected(0);    // 第一版只有 1 个敌人
        return true;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(enemyListener, enemyHit);

    // ---- 结束回合（放在右侧中间，避开右下角的弃牌堆）----
    auto endLabel = Label::createWithSystemFont("结束回合", Theme::font(), 26);
    endLabel->setColor(Theme::gold());
    auto endItem = MenuItemLabel::create(endLabel, CC_CALLBACK_1(BattleScene::onEndTurn, this));
    auto endMenu = Menu::create(endItem, nullptr);
    endMenu->setPosition(origin.x + 862, origin.y + 300);
    endMenu->setTag(100);   // 结算后用来禁用
    this->addChild(endMenu, 10);

    // ---- 结算提示（默认隐藏）----
    _resultLabel = Label::createWithSystemFont("", Theme::font(), 48);
    _resultLabel->setColor(Theme::gold());
    _resultLabel->setPosition(origin.x + 480, origin.y + 320);
    _resultLabel->setVisible(false);
    this->addChild(_resultLabel, 20);
}

void BattleScene::refreshHud()
{
    if (!_battle)
    {
        return;
    }

    const Character& me = _battle->localCharacter();

    // 玩家
    _playerLabel->setString(StringUtils::format("%s  %d / %d",
        displayName(me.id), me.hp, me.maxHp));
    _energyLabel->setString(StringUtils::format("能量 %d / %d", me.energy, me.maxEnergy));
    _blockLabel->setString(StringUtils::format("护甲 %d", me.block));

    _playerHpBar->clear();
    const float pw = 160.0f;
    const float ratio = (me.maxHp > 0) ? (float)me.hp / (float)me.maxHp : 0.0f;
    _playerHpBar->drawSolidRect(Vec2(100, 398), Vec2(100 + pw, 412),
                                Color4F(Theme::panel()));
    _playerHpBar->drawSolidRect(Vec2(100, 398), Vec2(100 + pw * ratio, 412),
                                Color4F(Theme::hp()));

    // 敌人：取第一个活着的
    int ei = -1;
    const auto& enemies = _battle->enemies();
    for (std::size_t i = 0; i < enemies.size(); ++i)
    {
        if (enemies[i].alive()) { ei = (int)i; break; }
    }

    _enemyHpBar->clear();
    if (ei >= 0)
    {
        const Enemy& e = enemies[(std::size_t)ei];
        _enemyLabel->setString(StringUtils::format("%s  %d / %d", e.name.c_str(), e.hp, e.maxHp));

        const float ew = 180.0f;
        const float er = (e.maxHp > 0) ? (float)e.hp / (float)e.maxHp : 0.0f;
        _enemyHpBar->drawSolidRect(Vec2(610, 436), Vec2(610 + ew, 450),
                                   Color4F(Theme::panel()));
        _enemyHpBar->drawSolidRect(Vec2(610, 436), Vec2(610 + ew * er, 450),
                                   Color4F(Theme::hp()));

        // 意图：数值一律用 Enemy 自己的换算（力量/虚弱），界面不重算规则
        const EnemyAction* a = _battle->enemyIntent((std::size_t)ei);
        std::string intent = "意图：未知";
        if (a != nullptr)
        {
            switch (a->type)
            {
            case EnemyActionType::ATTACK:
                intent = StringUtils::format("意图：攻击 %d × %d",
                                             e.outgoingDamage(a->value),
                                             (a->times > 1 ? a->times : 1));
                break;
            case EnemyActionType::BLOCK:
                intent = StringUtils::format("意图：格挡 %d", a->value);
                break;
            case EnemyActionType::BUFF:
                intent = "意图：强化";
                break;
            }
        }
        _intentLabel->setString(intent);
    }
    else
    {
        _enemyLabel->setString("没有存活的敌人");
        _intentLabel->setString("");
    }

    // 牌堆
    const std::size_t local = _battle->localIndex();
    _drawPile->setCount(static_cast<int>(_battle->drawCountOf(local)));
    _discardPile->setCount(static_cast<int>(_battle->discardCountOf(local)));
    _exhaustLabel->setString(StringUtils::format("消耗 %d  ·  手牌 %d",
        static_cast<int>(_battle->exhaustCountOf(local)),
        static_cast<int>(_battle->handCountOf(local))));

    _turnLabel->setString(StringUtils::format("第 %d 回合", _battle->getTurn()));

    // 结算
    if (_battle->finished())
    {
        const bool win = (_battle->getPhase() == Phase::VICTORY);
        _resultLabel->setString(win ? "胜利！" : "战斗失败…");
        _resultLabel->setColor(win ? Theme::gold() : Theme::hp());
        _resultLabel->setVisible(true);

        if (auto* menu = this->getChildByTag(100))
        {
            if (auto* m = dynamic_cast<Menu*>(menu))
            {
                m->setEnabled(false);   // 结算后不能再结束回合
            }
        }

        // 胜利：停留 1.2 秒让玩家看清最后一击，然后进奖励结算界面
        if (win && !_rewardScheduled)
        {
            _rewardScheduled = true;
            this->runAction(Sequence::create(
                DelayTime::create(1.2f),
                CallFunc::create([]() { SceneRouter::goTo(GameState::REWARD); }),
                nullptr));
        }
    }

    rebuildHand();
}

void BattleScene::rebuildHand()
{
    if (_handLayer == nullptr || !_battle)
    {
        return;
    }

    _handLayer->removeAllChildren();
    _cards.clear();
    _selected = -1;

    const auto& hand = _battle->localHand();
    const int count = static_cast<int>(hand.size());
    if (count <= 0)
    {
        return;
    }

    // 10 张以内平铺，超过就压缩间距，保证不超出屏幕
    const float spacing = std::min(112.0f, 780.0f / static_cast<float>(std::max(1, count)));
    const float total   = spacing * static_cast<float>(count - 1) + CardView::kWidth;
    const float startX  = (960.0f - total) * 0.5f;

    const Character& me = _battle->localCharacter();
    const bool myTurn = (_battle->getPhase() == Phase::PLAYER)
                     && (_battle->activeIndex() == _battle->localIndex());

    for (int i = 0; i < count; ++i)
    {
        const CardInstance& inst = hand[static_cast<std::size_t>(i)];
        const CardDef* def = CardDatabase::instance().find(inst.defId);
        if (def == nullptr)
        {
            _cards.push_back(nullptr);   // 保持下标与手牌一一对应
            continue;
        }

        CardView* card = CardView::create(inst, *def, [this, i]() { onCardClicked(i); });
        if (card == nullptr)
        {
            _cards.push_back(nullptr);
            continue;
        }

        card->setHomePosition(Vec2(startX + spacing * static_cast<float>(i), 56.0f));

        const int cost = (inst.upgraded && def->costUpgraded >= 0) ? def->costUpgraded : def->cost;
        card->setPlayable(myTurn && me.energy >= cost);

        _handLayer->addChild(card, i);
        _cards.push_back(card);
    }
}

// ---------------------------------------------------------------------------
// 牌组 / 牌堆查看浮层
// ---------------------------------------------------------------------------
void BattleScene::setPanelInteractive(bool enabled)
{
    // 关键：隐藏的节点仍然会接收触摸事件，必须显式开关监听，
    // 否则关闭面板后全屏遮罩会继续吞掉所有鼠标点击。
    if (_panelMaskListener != nullptr)
    {
        _panelMaskListener->setEnabled(enabled);
    }
    if (_panelBodyListener != nullptr)
    {
        _panelBodyListener->setEnabled(enabled);
    }
    if (_panelCloseMenu != nullptr)
    {
        _panelCloseMenu->setEnabled(enabled);
    }
    for (CardView* card : _panelCards)
    {
        if (card != nullptr)
        {
            card->setTouchEnabled(enabled);
        }
    }
}

void BattleScene::closeCardPanel()
{
    _panelOpen = false;

    if (_cardPanel == nullptr)
    {
        return;
    }

    _cardPanel->setVisible(false);
    setPanelInteractive(false);
}

void BattleScene::openCardPanel(const std::string& title,
                                const std::vector<CardInstance>& cards)
{
    // 每次打开都重建：牌组/牌堆内容会变，重建比增量更新简单可靠。
    // 重建前先把旧浮层的监听摘干净，避免悬空指针。
    closeCardPanel();
    if (_cardPanel != nullptr)
    {
        _panelMaskListener = nullptr;
        _panelBodyListener = nullptr;
        _panelCloseMenu = nullptr;
        _panelCards.clear();
        _cardPanel->removeFromParent();
        _cardPanel = nullptr;
    }

    const auto origin = Director::getInstance()->getVisibleOrigin();

    _cardPanel = Node::create();
    _cardPanel->setPosition(origin);
    this->addChild(_cardPanel, 30);

    // 半透明遮罩：点空白处关闭
    auto mask = LayerColor::create(Color4B(0, 0, 0, 180), 960, 640);
    _cardPanel->addChild(mask, 0);

    auto maskListener = EventListenerTouchOneByOne::create();
    maskListener->setSwallowTouches(true);
    maskListener->onTouchBegan = [this](Touch*, Event*) {
        closeCardPanel();
        return true;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(maskListener, mask);
    _panelMaskListener = maskListener;

    // 面板本体：只吞面板范围内的点击，范围外放行给遮罩，否则点外面关不掉
    auto panel = LayerColor::create(Color4B(Theme::panel()), 820, 520);
    panel->setPosition(70, 60);
    _cardPanel->addChild(panel, 1);

    auto panelListener = EventListenerTouchOneByOne::create();
    panelListener->setSwallowTouches(true);
    panelListener->onTouchBegan = [panel](Touch* touch, Event*) {
        const Vec2 local = panel->convertToNodeSpace(touch->getLocation());
        const Size size = panel->getContentSize();
        return local.x >= 0 && local.y >= 0 && local.x <= size.width && local.y <= size.height;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(panelListener, panel);
    _panelBodyListener = panelListener;

    // 标题
    auto titleLabel = Label::createWithSystemFont(
        StringUtils::format("%s  %d 张", title.c_str(), static_cast<int>(cards.size())),
        Theme::font(), 24);
    titleLabel->setColor(Theme::gold());
    titleLabel->setAnchorPoint(Vec2(0.0f, 0.5f));
    titleLabel->setPosition(100, 552);
    _cardPanel->addChild(titleLabel, 2);

    // 关闭按钮
    auto closeLabel = Label::createWithSystemFont("关闭 ✕", Theme::font(), 20);
    closeLabel->setColor(Theme::dim());
    auto closeItem = MenuItemLabel::create(closeLabel, [this](Ref*) { closeCardPanel(); });
    auto closeMenu = Menu::create(closeItem, nullptr);
    closeMenu->setPosition(830, 552);
    _cardPanel->addChild(closeMenu, 2);
    _panelCloseMenu = closeMenu;

    // 卡牌网格：5 列 × 最多 3 行，缩放 0.8 才放得下
    const int perRow = 5;
    const int maxShown = 15;
    const float cardScale = 0.8f;
    const float spacingX = 108.0f;
    const float spacingY = 150.0f;
    const float rowWidth = spacingX * (perRow - 1) + CardView::kWidth * cardScale;
    const float startX = 70.0f + (820.0f - rowWidth) * 0.5f;
    const float topY = 380.0f;

    const int total = static_cast<int>(cards.size());
    for (int i = 0; i < total && i < maxShown; ++i)
    {
        const CardInstance& inst = cards[static_cast<std::size_t>(i)];
        const CardDef* def = CardDatabase::instance().find(inst.defId);
        if (def == nullptr)
        {
            continue;
        }

        // 展示用：点击不做任何事
        CardView* card = CardView::create(inst, *def, []() {});
        if (card == nullptr)
        {
            continue;
        }

        const int row = i / perRow;
        const int col = i % perRow;
        card->setScale(cardScale);
        card->setHomePosition(Vec2(startX + spacingX * col, topY - spacingY * row));
        _cardPanel->addChild(card, 3);
        _panelCards.push_back(card);
    }

    // 超过 15 张时的提示（后续换成滚动列表）
    if (total > maxShown)
    {
        auto more = Label::createWithSystemFont(
            StringUtils::format("共 %d 张，当前只显示前 %d 张", total, maxShown),
            Theme::font(), 16);
        more->setColor(Theme::dim());
        more->setPosition(480, 74);
        _cardPanel->addChild(more, 2);
    }

    _panelOpen = true;
    _cardPanel->setVisible(true);
    setPanelInteractive(true);
}

// ---------------------------------------------------------------------------
// 出牌
// ---------------------------------------------------------------------------
void BattleScene::onCardClicked(int handIndex)
{
    if (!_battle || _battle->finished())
    {
        return;
    }

    if (_battle->getPhase() != Phase::PLAYER ||
        _battle->activeIndex() != _battle->localIndex())
    {
        showTip("现在不是你的回合");
        return;
    }

    const auto& hand = _battle->localHand();
    if (handIndex < 0 || handIndex >= static_cast<int>(hand.size()))
    {
        return;
    }

    // 再点一次同一张 = 取消
    if (_selected == handIndex)
    {
        cancelSelection();
        return;
    }

    if (_selected >= 0 && _selected < static_cast<int>(_cards.size()) && _cards[_selected])
    {
        _cards[_selected]->setSelected(false);
    }

    const CardInstance& inst = hand[static_cast<std::size_t>(handIndex)];
    const CardDef* def = CardDatabase::instance().find(inst.defId);
    if (def == nullptr)
    {
        return;
    }

    const int cost = (inst.upgraded && def->costUpgraded >= 0) ? def->costUpgraded : def->cost;
    if (_battle->localCharacter().energy < cost)
    {
        showTip("能量不足");
        return;
    }

    _selected = handIndex;
    if (_selected < static_cast<int>(_cards.size()) && _cards[_selected])
    {
        _cards[_selected]->setSelected(true);
    }

    if (def->target == TargetType::SINGLE_ENEMY)
    {
        showTip("点击敌人以打出「" + def->name + "」");
    }
    else
    {
        playSelected(-1);   // 自身 / 全体 / 无目标，直接结算
    }
}

void BattleScene::playSelected(int targetIndex)
{
    if (!_battle || _selected < 0)
    {
        return;
    }

    const int handIndex = _selected;
    _selected = -1;

    if (!_battle->playCard(static_cast<std::size_t>(handIndex), targetIndex))
    {
        showTip("这张牌现在打不出去");
    }

    refreshHud();   // 无论成功失败都重建，避免界面和状态不一致
}

void BattleScene::cancelSelection()
{
    if (_selected >= 0 && _selected < static_cast<int>(_cards.size()) && _cards[_selected])
    {
        _cards[_selected]->setSelected(false);
    }
    _selected = -1;
}

void BattleScene::showTip(const std::string& text)
{
    if (_tipLabel == nullptr)
    {
        return;
    }

    _tipLabel->stopAllActions();
    _tipLabel->setString(text);
    _tipLabel->setOpacity(255);
    _tipLabel->setVisible(true);
    _tipLabel->runAction(Sequence::create(
        DelayTime::create(1.2f),
        FadeOut::create(0.4f),
        nullptr));
}

// ---------------------------------------------------------------------------
// 命令
// ---------------------------------------------------------------------------
void BattleScene::onEndTurn(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (!_battle || _battle->finished())
    {
        return;
    }

    // endTurn 是同步的：敌人行动、抽牌、判胜负都在这一行里做完，
    // 所以调用后必须整体刷新一次。
    _battle->endTurn();
    refreshHud();
}

void BattleScene::onBack(Ref* sender)
{
    CC_UNUSED_PARAM(sender);
    SceneRouter::goTo(GameState::MENU);
}

void BattleScene::onKeyPressed(EventKeyboard::KeyCode code, Event* event)
{
    CC_UNUSED_PARAM(event);

    // 浮层打开时：Esc / D 关闭，其余按键不响应，避免误操作
    if (_panelOpen)
    {
        if (code == EventKeyboard::KeyCode::KEY_ESCAPE ||
            code == EventKeyboard::KeyCode::KEY_D)
        {
            closeCardPanel();
        }
        return;
    }

    // D：打开牌组
    if (code == EventKeyboard::KeyCode::KEY_D)
    {
        openCardPanel("牌组", GameManager::getInstance().getRunState().local().deck);
        return;
    }

    // Esc：先取消选牌，没选牌才返回菜单
    if (code == EventKeyboard::KeyCode::KEY_ESCAPE)
    {
        if (_selected >= 0)
        {
            cancelSelection();
        }
        else
        {
            onBack(nullptr);
        }
        return;
    }

    // 空格 / 回车：结束回合（选牌中不响应，避免误触）
    if (code == EventKeyboard::KeyCode::KEY_SPACE ||
        code == EventKeyboard::KeyCode::KEY_ENTER ||
        code == EventKeyboard::KeyCode::KEY_KP_ENTER)
    {
        if (_selected < 0)
        {
            onEndTurn(nullptr);
        }
        return;
    }

    // 数字键 1-9：选中对应手牌
    const int first = static_cast<int>(EventKeyboard::KeyCode::KEY_1);
    const int last  = static_cast<int>(EventKeyboard::KeyCode::KEY_9);
    const int key   = static_cast<int>(code);
    if (key >= first && key <= last)
    {
        onCardClicked(key - first);
    }
}
