#include "Scenes/BattleScene.h"

#include <algorithm>
#include <map>
#include <set>

#include "Card/CardDatabase.h"
#include "Core/GameManager.h"
#include "Enemy/EnemyDatabase.h"
#include "Scenes/SceneRouter.h"
#include "UI/CardView.h"
#include "UI/CharacterView.h"
#include "UI/BlockBadge.h"
#include "UI/PileView.h"
#include "UI/StatusBar.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    // 战斗区域：屏幕中上部、包含双方角色的那块地方。
    // 选中的牌移进这个区域后进入「预览」状态，点一下才真正使用。
    // 下边界放在屏幕中线附近，避免鼠标稍微一抬就误入。
    const Rect kBattleArea(40.0f, 300.0f, 880.0f, 290.0f);
}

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

    showTurnBanner("你的回合", 0.35f);   // 开场提示

    auto listener = EventListenerKeyboard::create();
    listener->onKeyPressed = CC_CALLBACK_2(BattleScene::onKeyPressed, this);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);

    // 鼠标移动：用来做手牌悬停效果（桌面端才有）
    auto mouse = EventListenerMouse::create();
    mouse->onMouseMove = CC_CALLBACK_1(BattleScene::onMouseMove, this);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);

    scheduleUpdate();   // 血条平滑需要每帧更新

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
    _playerLabel->setPosition(origin.x + 180, origin.y + 320);
    this->addChild(_playerLabel, 5);

    _playerHpBar = DrawNode::create();
    this->addChild(_playerHpBar, 4);

    _energyLabel = Label::createWithSystemFont("", Theme::font(), 22);
    _energyLabel->setColor(Theme::energy());
    _energyLabel->setPosition(origin.x + 180, origin.y + 230);
    this->addChild(_energyLabel, 5);

    // 护甲盾牌：血条左侧
    _playerShield = BlockBadge::create();
    _playerShield->setPosition(origin.x + 78, origin.y + 299);
    this->addChild(_playerShield, 6);

    // 状态图标条（力量/敏捷/易伤/虚弱/中毒）
    _playerStatus = StatusBar::create();
    _playerStatus->setPosition(origin.x + 180, origin.y + 272);
    this->addChild(_playerStatus, 5);

    // ---- 玩家模型（暂时用白色占位图，之后换成贴图）----
    _playerView = CharacterView::create(150.0f, 170.0f);
    _playerView->setPosition(origin.x + 180, origin.y + 430);
    this->addChild(_playerView, 3);

    // ---- 敌人面板 ----
    _enemyLabel = Label::createWithSystemFont("", Theme::font(), 24);
    _enemyLabel->setColor(Theme::text());
    _enemyLabel->setPosition(origin.x + 700, origin.y + 320);
    this->addChild(_enemyLabel, 5);

    _enemyHpBar = DrawNode::create();
    this->addChild(_enemyHpBar, 4);

    _intentLabel = Label::createWithSystemFont("", Theme::font(), 22);
    _intentLabel->setColor(Theme::gold());
    _intentLabel->setPosition(origin.x + 700, origin.y + 230);
    this->addChild(_intentLabel, 5);

    // 敌人护甲盾牌：血条左侧
    _enemyShield = BlockBadge::create();
    _enemyShield->setPosition(origin.x + 588, origin.y + 299);
    this->addChild(_enemyShield, 6);

    _enemyStatus = StatusBar::create();
    _enemyStatus->setPosition(origin.x + 700, origin.y + 272);
    this->addChild(_enemyStatus, 5);

    // ---- 敌人模型（同时是攻击牌的目标判定区域）----
    _enemyView = CharacterView::create(150.0f, 170.0f);
    _enemyView->setPosition(origin.x + 700, origin.y + 430);
    this->addChild(_enemyView, 3);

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

    // 消耗堆没有实体牌，只显示数字（放顶部，避免被下沉的手牌挡住）
    _exhaustLabel = Label::createWithSystemFont("", Theme::font(), 16);
    _exhaustLabel->setColor(Theme::dim());
    _exhaustLabel->setPosition(origin.x + 560, origin.y + 606);
    this->addChild(_exhaustLabel, 5);

    // ---- 手牌层（每次刷新整体重建，牌数少，开销可以忽略）----
    _handLayer = Node::create();
    this->addChild(_handLayer, 6);

    // ---- 提示条 ----
    _tipLabel = Label::createWithSystemFont("", Theme::font(), 20);
    _tipLabel->setColor(Theme::gold());
    _tipLabel->setPosition(origin.x + 480, origin.y + 330);   // 放在预览牌上方，避免文字压在牌上
    _tipLabel->setVisible(false);
    this->addChild(_tipLabel, 15);

    // ---- 瞄准箭头（选牌后指向鼠标，默认隐藏）----
    _aimArrow = DrawNode::create();
    _aimArrow->setVisible(false);
    this->addChild(_aimArrow, 19);

    // ---- 战斗区域点击层：选中卡牌后点这里使用 ----
    auto battleArea = Node::create();
    battleArea->setContentSize(Size(kBattleArea.size.width, kBattleArea.size.height));
    battleArea->setPosition(kBattleArea.origin);
    this->addChild(battleArea, 2);

    auto areaListener = EventListenerTouchOneByOne::create();
    areaListener->setSwallowTouches(true);
    areaListener->onTouchBegan = [this](Touch*, Event*) {
        if (_selected < 0)
        {
            return false;   // 没选牌，不拦点击
        }
        onBattleAreaClicked();
        return true;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(areaListener, battleArea);

    // ---- 敌人点击：选中单体牌后点敌人模型确定目标 ----
    auto enemyListener = EventListenerTouchOneByOne::create();
    enemyListener->setSwallowTouches(true);
    enemyListener->onTouchBegan = [this](Touch* touch, Event*) {
        if (_selected < 0 || _enemyView == nullptr)
        {
            return false;   // 没在选目标，交给别的节点处理
        }
        if (!_enemyView->hitTest(touch->getLocation()))
        {
            return false;
        }
        playSelected(0);    // 第一版只有 1 个敌人
        return true;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(enemyListener, _enemyView);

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
    refreshStats();
    refreshPileCounts();
    rebuildHand();
}

void BattleScene::refreshPileCounts()
{
    if (!_battle || _drawPile == nullptr || _discardPile == nullptr)
    {
        return;
    }

    const std::size_t local = _battle->localIndex();
    _drawPile->setCount(static_cast<int>(_battle->drawCountOf(local)));
    _discardPile->setCount(static_cast<int>(_battle->discardCountOf(local)));
}

void BattleScene::refreshStats()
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
    _playerShield->setValue(me.block);
    _playerStatus->setStatuses({
        { "力", Color3B(196, 88, 62),  me.strength },
        { "敏", Color3B(88, 168, 108), me.dexterity },
        { "易", Color3B(150, 92, 190), me.vulnerable },
        { "弱", Color3B(108, 120, 152), me.weak },
        { "毒", Color3B(110, 172, 72), me.poison },
    });

    // 血条目标值：由 update() 平滑过渡过去
    _playerHpTarget = static_cast<float>(me.hp);
    _playerMaxHp    = std::max(1, me.maxHp);

    // 敌人：取第一个活着的
    int ei = -1;
    const auto& enemies = _battle->enemies();
    for (std::size_t i = 0; i < enemies.size(); ++i)
    {
        if (enemies[i].alive()) { ei = (int)i; break; }
    }

    if (ei >= 0)
    {
        const Enemy& e = enemies[(std::size_t)ei];
        _enemyLabel->setString(StringUtils::format("%s  %d / %d", e.name.c_str(), e.hp, e.maxHp));
        _enemyHpTarget = static_cast<float>(e.hp);
        _enemyMaxHp    = std::max(1, e.maxHp);

        _enemyShield->setValue(e.block);
        _enemyStatus->setStatuses({
            { "力", Color3B(196, 88, 62),  e.strength },
            { "易", Color3B(150, 92, 190), e.vulnerable },
            { "弱", Color3B(108, 120, 152), e.weak },
            { "毒", Color3B(110, 172, 72), e.poison },
        });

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
        // 敌人全灭：保留名字并把血量显示为 0，不要突然换成一句提示
        if (!enemies.empty())
        {
            const Enemy& e = enemies.front();
            _enemyLabel->setString(StringUtils::format("%s  0 / %d", e.name.c_str(), e.maxHp));
            _enemyHpTarget = 0.0f;
            _enemyMaxHp    = std::max(1, e.maxHp);
        }
        _intentLabel->setString("");
        _enemyShield->setValue(0);
        _enemyStatus->setStatuses({});
    }

    // 牌堆数字由 syncHandAnimated() 按动画时间轴更新，这里不再直接改
    const std::size_t local = _battle->localIndex();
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
}

void BattleScene::update(float dt)
{
    if (_inputLock > 0.0f)
    {
        _inputLock -= dt;   // 受击动画期间锁住输入
    }

    if (_playerHpBar == nullptr || _enemyHpBar == nullptr)
    {
        return;
    }

    if (!_barsInitialized)
    {
        _playerHpShown = _playerHpTarget;
        _enemyHpShown  = _enemyHpTarget;
        _barsInitialized = true;
    }

    // 向目标值缓动，做出"血条滑下去"的效果
    const float k = std::min(1.0f, dt * 10.0f);
    _playerHpShown += (_playerHpTarget - _playerHpShown) * k;
    _enemyHpShown  += (_enemyHpTarget  - _enemyHpShown)  * k;

    _playerHpBar->clear();
    const float pw = 160.0f;
    const float pr = std::max(0.0f, std::min(1.0f, _playerHpShown / static_cast<float>(_playerMaxHp)));
    _playerHpBar->drawSolidRect(Vec2(100, 292), Vec2(100 + pw, 306), Color4F(Theme::panel()));
    _playerHpBar->drawSolidRect(Vec2(100, 292), Vec2(100 + pw * pr, 306), Color4F(Theme::hp()));

    _enemyHpBar->clear();
    const float ew = 180.0f;
    const float er = std::max(0.0f, std::min(1.0f, _enemyHpShown / static_cast<float>(_enemyMaxHp)));
    _enemyHpBar->drawSolidRect(Vec2(610, 292), Vec2(610 + ew, 306), Color4F(Theme::panel()));
    _enemyHpBar->drawSolidRect(Vec2(610, 292), Vec2(610 + ew * er, 306), Color4F(Theme::hp()));

    // ---- 瞄准箭头：选中单体攻击牌、鼠标在战斗区时，从卡牌指向鼠标 ----
    if (_aimArrow == nullptr)
    {
        return;
    }

    bool showArrow = false;
    Vec2 from(0.0f, 0.0f);

    if (_selected >= 0 && !_panelOpen && _battle != nullptr && !_battle->finished() &&
        _selected < static_cast<int>(_cards.size()) && _cards[_selected] != nullptr &&
        kBattleArea.containsPoint(_cursor))
    {
        const auto& hand = _battle->localHand();
        if (_selected < static_cast<int>(hand.size()))
        {
            const CardDef* def = CardDatabase::instance().find(hand[static_cast<std::size_t>(_selected)].defId);
            if (def != nullptr && def->target == TargetType::SINGLE_ENEMY)
            {
                const Rect box = _cards[_selected]->getBoundingBox();
                from = Vec2(box.getMidX(), box.getMaxY() - 12.0f);
                showArrow = true;
            }
        }
    }

    _aimArrow->setVisible(showArrow);
    if (!showArrow)
    {
        return;
    }

    _aimArrow->clear();

    // 指到敌人身上变红，否则白色
    const bool onEnemy = (_enemyView != nullptr) && _enemyView->hitTest(_cursor);
    const Color3B color = onEnemy ? Color3B(224, 58, 58) : Color3B(240, 240, 240);

    // 三次贝塞尔：起点在卡牌上沿，控制点都抬到上方，
    // 保证箭头"先向上、再向左右弯"，指右边时向左上凸。
    const Vec2 p0 = from;
    const Vec2 p3 = _cursor;
    const Vec2 p1 = p0 + Vec2(0.0f, 165.0f);
    const Vec2 p2 = Vec2(p0.x + (p3.x - p0.x) * 0.55f, p3.y + 150.0f);

    auto bezier = [&](float t) {
        const float u = 1.0f - t;
        return p0 * (u * u * u)
             + p1 * (3.0f * u * u * t)
             + p2 * (3.0f * u * t * t)
             + p3 * (t * t * t);
    };

    // 用一串四边形拼出"根部宽、尖端窄"的曲线
    const int segments = 26;
    const float rootWidth = 15.0f;
    const float tipWidth  = 4.0f;

    for (int i = 0; i < segments; ++i)
    {
        const float t0 = static_cast<float>(i) / segments;
        const float t1 = static_cast<float>(i + 1) / segments;

        const Vec2 a = bezier(t0);
        const Vec2 b = bezier(t1);

        Vec2 dir = b - a;
        if (dir.lengthSquared() < 0.0001f)
        {
            continue;
        }
        dir.normalize();
        const Vec2 n(-dir.y, dir.x);

        const float w0 = rootWidth + (tipWidth - rootWidth) * t0;
        const float w1 = rootWidth + (tipWidth - rootWidth) * t1;

        Vec2 quad[4] = {
            a + n * w0,
            b + n * w1,
            b - n * w1,
            a - n * w0,
        };
        _aimArrow->drawSolidPoly(quad, 4, Color4F(color, 0.9f));
    }

    // 箭头尖：沿曲线末端方向
    Vec2 tipDir = p3 - bezier(0.94f);
    if (tipDir.lengthSquared() < 0.0001f)
    {
        return;
    }
    tipDir.normalize();
    const Vec2 tipNormal(-tipDir.y, tipDir.x);
    const Vec2 tipBase = p3 - tipDir * 30.0f;

    Vec2 head[3] = {
        p3,
        tipBase + tipNormal * 13.0f,
        tipBase - tipNormal * 13.0f,
    };
    _aimArrow->drawSolidPoly(head, 3, Color4F(color, 0.95f));
}

int BattleScene::totalEnemyHp() const
{
    int sum = 0;
    if (_battle != nullptr)
    {
        for (const auto& enemy : _battle->enemies())
        {
            if (enemy.alive())
            {
                sum += enemy.hp;
            }
        }
    }
    return sum;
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
    _hovered  = -1;
    _previewing = false;

    const auto& hand = _battle->localHand();
    const int count = static_cast<int>(hand.size());
    if (count <= 0)
    {
        return;
    }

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

        const int cost = (inst.upgraded && def->costUpgraded >= 0) ? def->costUpgraded : def->cost;
        card->setPlayable(myTurn && me.energy >= cost);
        card->setDamageResolver([this](int base) {
            return _battle->localCharacter().outgoingDamage(base);
        });

        _handLayer->addChild(card, i);
        _cards.push_back(card);
    }

    layoutHand(false);   // 新建的牌直接落到位置，避免从 (0,0) 飞过来
}

void BattleScene::layoutHand(bool animate)
{
    if (_battle == nullptr || _cards.empty())
    {
        return;
    }

    const int count = static_cast<int>(_cards.size());

    // 预览态：选中的那张牌离开扇形，其余牌重新铺开
    const bool previewing = _previewing
        && _selected >= 0 && _selected < count
        && _cards[_selected] != nullptr;

    std::vector<int> fanIndices;
    fanIndices.reserve(count);
    for (int i = 0; i < count; ++i)
    {
        if (previewing && i == _selected)
        {
            continue;
        }
        if (_cards[i] != nullptr)
        {
            fanIndices.push_back(i);
        }
    }

    const int n = static_cast<int>(fanIndices.size());
    const float spread   = std::min(780.0f, 112.0f * static_cast<float>(std::max(0, n - 1)));
    const float centerX  = 480.0f;
    const float baseY    = -90.0f;  // 手牌沉到屏幕下方，只露出上半部分
    const float arcLift  = 18.0f;   // 中间比两边高多少
    const float maxAngle = 9.0f;    // 最边上的牌倾斜多少度

    for (int k = 0; k < n; ++k)
    {
        const int i = fanIndices[static_cast<std::size_t>(k)];

        // t ∈ [-1, 1]：-1 最左，0 正中，+1 最右
        const float t = (n > 1)
            ? (static_cast<float>(k) / static_cast<float>(n - 1) * 2.0f - 1.0f)
            : 0.0f;

        CardView* card = _cards[i];
        card->setPreview(false);
        card->setHomePosition(Vec2(centerX + t * spread * 0.5f,
                                   baseY + (1.0f - t * t) * arcLift), animate);
        card->setRotation(t * maxAngle);
        card->setLocalZOrder(i);
        card->setTouchEnabled(true);
    }

    if (previewing)
    {
        CardView* card = _cards[_selected];
        card->setHomePosition(Vec2(centerX, 120.0f), animate);
        card->setPreview(true);
        card->setLocalZOrder(100);
        card->setTouchEnabled(false);   // 点它应该落到战斗区域上，由战斗区域处理
    }
}

// ---------------------------------------------------------------------------
// 手牌差分更新 + 飞牌动画
// ---------------------------------------------------------------------------
BattleScene::HandSnapshot BattleScene::captureHand() const
{
    HandSnapshot snap;

    for (CardView* card : _cards)
    {
        if (card == nullptr)
        {
            continue;
        }
        HandCardState state;
        state.uid = card->uid();
        state.pos = card->getPosition();
        snap.hand.push_back(state);
    }

    if (_battle != nullptr)
    {
        const std::size_t local = _battle->localIndex();
        for (const auto& inst : _battle->drawPileOf(local))
        {
            snap.drawUids.push_back(inst.uid);
        }
        for (const auto& inst : _battle->discardPileOf(local))
        {
            snap.discardUids.push_back(inst.uid);
        }
    }

    return snap;
}

void BattleScene::syncHandAnimated(const HandSnapshot& before, bool handWiped, float startDelay)
{
    if (_handLayer == nullptr || !_battle)
    {
        return;
    }

    // 旧手牌：uid -> 位置
    std::map<std::uint32_t, Vec2> oldPos;
    for (const auto& state : before.hand)
    {
        oldPos[state.uid] = state.pos;
    }

    // 操作前抽牌堆里的牌：用来区分「直接从抽牌堆抽的」和「洗牌后抽的」
    const std::set<std::uint32_t> oldDraw(before.drawUids.begin(), before.drawUids.end());

    const auto& hand = _battle->localHand();

    std::set<std::uint32_t> newUids;
    for (const auto& inst : hand)
    {
        newUids.insert(inst.uid);
    }

    // 1) 离开手牌的牌：飞向弃牌堆
    const Vec2 discardPos(894.0f, 100.0f);
    int flyIndex = 0;

    for (CardView* card : _cards)
    {
        if (card == nullptr)
        {
            continue;
        }
        // 整手牌被弃掉时，全部飞走；否则只飞走不在新手牌里的
        if (!handWiped && newUids.count(card->uid()) > 0)
        {
            continue;
        }

        card->retain();
        card->removeFromParent();
        this->addChild(card, 20);      // 放到最上层，飞的时候不会被手牌挡住
        card->setTouchEnabled(false);
        card->setPreview(false);       // 先退出预览态（可能触发一次回位动画）
        card->stopAllActions();        // 再停掉，避免和飞行冲突

        card->runAction(Sequence::create(
            DelayTime::create(0.06f * flyIndex),
            Spawn::create(
                EaseIn::create(MoveTo::create(0.24f, discardPos), 1.6f),
                ScaleTo::create(0.24f, 0.35f),
                FadeTo::create(0.24f, 60),
                nullptr),
            RemoveSelf::create(),
            nullptr));
        card->release();

        ++flyIndex;
    }

    // 统计新抽到的牌：来自原抽牌堆的，和洗牌后从弃牌堆抽到的
    int fromDrawCount = 0;
    int fromReshuffleCount = 0;

    for (const auto& inst : hand)
    {
        const bool wasInHand = oldPos.find(inst.uid) != oldPos.end();
        if (!handWiped && wasInHand)
        {
            continue;
        }
        if (oldDraw.find(inst.uid) != oldDraw.end())
        {
            ++fromDrawCount;
        }
        else
        {
            ++fromReshuffleCount;
        }
    }

    // 第一批抽完之后，插入「弃牌堆洗回抽牌堆」的动画
    const float phase1End = startDelay + 0.30f
        + 0.21f * static_cast<float>(std::max(0, fromDrawCount - 1))
        + 0.26f;
    const float reshuffleStart = phase1End + 0.05f;

    // ---- 牌堆数字跟着动画走 ----
    const int oldDrawCount    = static_cast<int>(before.drawUids.size());
    const int oldDiscardCount = static_cast<int>(before.discardUids.size());
    const int finalDraw       = static_cast<int>(_battle->drawCountOf(_battle->localIndex()));
    const int finalDiscard    = static_cast<int>(_battle->discardCountOf(_battle->localIndex()));

    _drawPile->setCount(oldDrawCount);
    _discardPile->setCount(oldDiscardCount);

    // 1) 第一批：每抽一张，抽牌堆减一
    for (int i = 0; i < fromDrawCount; ++i)
    {
        schedulePileCount(startDelay + 0.30f + 0.21f * i, _drawPile, oldDrawCount - i - 1);
    }

    // 2) 弃牌：每张牌落地时，弃牌堆加一（弃牌是立刻发生的，不跟着 startDelay 走）
    for (int i = 0; i < flyIndex; ++i)
    {
        schedulePileCount(0.24f + 0.06f * i, _discardPile, oldDiscardCount + i + 1);
    }

    // 3) 洗牌：弃牌堆清零，抽牌堆变成「洗回去的张数」，再逐张抽走
    if (fromReshuffleCount > 0)
    {
        const int moved = finalDraw + fromReshuffleCount;   // 洗回抽牌堆的总张数
        schedulePileCount(reshuffleStart, _discardPile, 0);
        schedulePileCount(reshuffleStart + 0.34f, _drawPile, moved);

        for (int j = 0; j < fromReshuffleCount; ++j)
        {
            schedulePileCount(reshuffleStart + 0.38f + 0.21f * j, _drawPile, moved - j - 1);
        }
    }

    // 4) 最后对齐真实值，避免误差累积
    const float endTime = reshuffleStart + 0.38f + 0.21f * fromReshuffleCount + 0.6f;
    schedulePileCount(endTime, _drawPile, finalDraw);
    schedulePileCount(endTime, _discardPile, finalDiscard);

    if (fromReshuffleCount > 0)
    {
        playReshuffleAnimation(reshuffleStart);
    }

    // 2) 重建手牌节点：留下的牌放回原位，新抽到的牌从抽牌堆飞入
    _handLayer->removeAllChildren();
    _cards.clear();
    _selected = -1;
    _hovered = -1;
    _previewing = false;

    const Vec2 drawPos(66.0f, 100.0f);
    const Character& me = _battle->localCharacter();
    const bool myTurn = (_battle->getPhase() == Phase::PLAYER)
                     && (_battle->activeIndex() == _battle->localIndex());

    int drawIndex = 0;
    int reshuffleIndex = 0;

    for (std::size_t i = 0; i < hand.size(); ++i)
    {
        const CardInstance& inst = hand[i];
        const CardDef* def = CardDatabase::instance().find(inst.defId);
        if (def == nullptr)
        {
            _cards.push_back(nullptr);
            continue;
        }

        CardView* card = CardView::create(inst, *def, [this, i]() { onCardClicked(static_cast<int>(i)); });
        if (card == nullptr)
        {
            _cards.push_back(nullptr);
            continue;
        }

        const int cost = (inst.upgraded && def->costUpgraded >= 0) ? def->costUpgraded : def->cost;
        card->setPlayable(myTurn && me.energy >= cost);
        card->setDamageResolver([this](int base) {
            return _battle->localCharacter().outgoingDamage(base);
        });

        const auto it = oldPos.find(inst.uid);
        if (!handWiped && it != oldPos.end())
        {
            card->setPosition(it->second);   // 留下的牌：原地不动，只做位置微调
        }
        else
        {
            card->setPosition(drawPos);      // 新抽的牌：从抽牌堆出发

            if (oldDraw.find(inst.uid) != oldDraw.end())
            {
                // 第一批：直接从原抽牌堆抽的
                card->setEnterDelay(startDelay + 0.30f + 0.21f * drawIndex);
                ++drawIndex;
            }
            else
            {
                // 第二批：洗牌之后抽的，等洗牌动画播完
                card->setEnterDelay(reshuffleStart + 0.38f + 0.21f * reshuffleIndex);
                ++reshuffleIndex;
            }
        }

        _handLayer->addChild(card, static_cast<int>(i));
        _cards.push_back(card);
    }

    layoutHand(true);
}

void BattleScene::playReshuffleAnimation(float delay)
{
    const Vec2 discardPos(894.0f, 100.0f);
    const Vec2 drawPos(66.0f, 100.0f);

    // 几张牌背从弃牌堆飞向抽牌堆，表示"洗回去"
    for (int i = 0; i < 4; ++i)
    {
        auto back = LayerColor::create(Color4B(126, 104, 72, 255), 64, 90);
        auto inner = LayerColor::create(Color4B(84, 70, 54, 255), 56, 82);
        inner->setPosition(Vec2(4, 4));
        back->addChild(inner);

        back->setPosition(discardPos - Vec2(32.0f, 45.0f));
        this->addChild(back, 21);

        back->runAction(Sequence::create(
            DelayTime::create(delay + 0.07f * i),
            Spawn::create(
                EaseInOut::create(MoveTo::create(0.34f, drawPos - Vec2(32.0f, 45.0f)), 1.6f),
                FadeTo::create(0.34f, 40),
                nullptr),
            RemoveSelf::create(),
            nullptr));
    }
}

void BattleScene::schedulePileCount(float delay, PileView* pile, int value)
{
    if (pile == nullptr)
    {
        return;
    }

    this->runAction(Sequence::create(
        DelayTime::create(std::max(0.0f, delay)),
        CallFunc::create([pile, value]() { pile->setCount(value); }),
        nullptr));
}

// ---------------------------------------------------------------------------
// 手牌悬停
// ---------------------------------------------------------------------------
void BattleScene::updateHover(int handIndex)
{
    if (_hovered == handIndex)
    {
        return;
    }

    if (_hovered >= 0 && _hovered < static_cast<int>(_cards.size()) && _cards[_hovered] != nullptr)
    {
        _cards[_hovered]->setHovered(false);
        _cards[_hovered]->setLocalZOrder(_hovered);   // 恢复原来的层级
    }

    _hovered = handIndex;

    if (_hovered >= 0 && _hovered < static_cast<int>(_cards.size()) && _cards[_hovered] != nullptr)
    {
        _cards[_hovered]->setHovered(true);
        _cards[_hovered]->setLocalZOrder(100);        // 悬停的牌盖住相邻的牌
    }
}

void BattleScene::onMouseMove(EventMouse* event)
{
    // 浮层打开、战斗结束时不响应手牌悬停
    if (_panelOpen || _cards.empty() || _battle == nullptr || _battle->finished())
    {
        updateHover(-1);
        return;
    }

    // cocos 已经把鼠标坐标换算成设计分辨率坐标（左下角为原点）
    const Vec2 cursor(event->getCursorX(), event->getCursorY());
    _cursor = cursor;

    // 选中了牌：鼠标进/出战斗区域时，切换「预览」状态
    if (_selected >= 0)
    {
        const bool inBattle = kBattleArea.containsPoint(cursor);
        if (inBattle != _previewing)
        {
            _previewing = inBattle;
            layoutHand();
        }
    }
    else if (_previewing)
    {
        _previewing = false;
        layoutHand();
    }

    // 预览时不处理悬停：那张牌已经离开手牌了
    if (_previewing)
    {
        updateHover(-1);
        return;
    }

    // 手牌是叠着画的，从最上面（后加入的）往下找。
    // 注意：当前悬停的那张已经被提到 z=100，要优先判定它，否则会和视觉层级不一致。
    int hit = -1;
    if (_hovered >= 0 && _hovered < static_cast<int>(_cards.size()) &&
        _cards[_hovered] != nullptr && _cards[_hovered]->hitTest(cursor))
    {
        hit = _hovered;
    }
    else
    {
        for (int i = static_cast<int>(_cards.size()) - 1; i >= 0; --i)
        {
            if (i == _hovered)
            {
                continue;
            }
            CardView* card = _cards[static_cast<std::size_t>(i)];
            if (card != nullptr && card->hitTest(cursor))
            {
                hit = i;
                break;
            }
        }
    }

    updateHover(hit);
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
    updateHover(-1);   // 打开浮层时先取消手牌悬停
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
        card->setHomePosition(Vec2(startX + spacingX * col + CardView::kWidth * cardScale * 0.5f,
                                   topY - spacingY * row));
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
    if (!_battle || _battle->finished() || _inputLock > 0.0f)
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

    const CardInstance& inst = hand[static_cast<std::size_t>(handIndex)];
    const CardDef* def = CardDatabase::instance().find(inst.defId);
    if (def == nullptr)
    {
        return;
    }

    // 再点一次同一张 = 取消选中（使用改成在战斗区域点击）
    if (_selected == handIndex)
    {
        cancelSelection();
        return;
    }

    if (_selected >= 0 && _selected < static_cast<int>(_cards.size()) && _cards[_selected])
    {
        _cards[_selected]->setSelected(false);
    }

    const int cost = (inst.upgraded && def->costUpgraded >= 0) ? def->costUpgraded : def->cost;
    if (_battle->localCharacter().energy < cost)
    {
        // 能量不足：牌泛红抖动 + 红字上飘
        CardView* card = (handIndex < static_cast<int>(_cards.size())) ? _cards[handIndex] : nullptr;
        if (card != nullptr)
        {
            card->playInsufficientFeedback();
            showFloatingText("体力不支",
                             card->getPosition() + Vec2(0.0f, 200.0f),
                             Theme::hp());
        }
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
        showTip("点击战斗区域使用「" + def->name + "」");
    }
}

void BattleScene::onBattleAreaClicked()
{
    if (!_battle || _selected < 0)
    {
        return;
    }

    const auto& hand = _battle->localHand();
    if (_selected >= static_cast<int>(hand.size()))
    {
        return;
    }

    const CardDef* def = CardDatabase::instance().find(hand[static_cast<std::size_t>(_selected)].defId);
    if (def == nullptr)
    {
        return;
    }

    // 单体牌必须有目标：战斗区域里只有敌人身上才算数
    if (def->target == TargetType::SINGLE_ENEMY)
    {
        showTip("请点击敌人");
        return;
    }

    playSelected(-1);
}

void BattleScene::playSelected(int targetIndex)
{
    if (!_battle || _selected < 0)
    {
        return;
    }

    const int handIndex = _selected;
    _selected = -1;
    _previewing = false;

    const HandSnapshot before = captureHand();
    const int enemyHpBefore = totalEnemyHp();

    _battle->clearEvents();

    if (!_battle->playCard(static_cast<std::size_t>(handIndex), targetIndex))
    {
        showTip("这张牌现在打不出去");
    }

    // 受击反馈：敌人掉血就闪红、抖动、飘伤害数字；
    // 受击动画没播完之前不抽牌，避免"还在挨打就开始摸牌"
    const int enemyHpAfter = totalEnemyHp();
    float hitDelay = 0.0f;
    if (enemyHpAfter < enemyHpBefore && _enemyView != nullptr)
    {
        _enemyView->playHit();
        showFloatingText(StringUtils::format("-%d", enemyHpBefore - enemyHpAfter),
                         _enemyView->getPosition() + Vec2(0.0f, 105.0f),
                         Color3B(255, 130, 100));
        hitDelay = 0.55f;
        _inputLock = 0.55f;
    }

    refreshStats();
    syncHandAnimated(before, false, hitDelay);   // 打出的牌飞向弃牌堆，新抽的牌飞进手牌
}

void BattleScene::cancelSelection()
{
    if (_selected >= 0 && _selected < static_cast<int>(_cards.size()) && _cards[_selected])
    {
        _cards[_selected]->setSelected(false);
    }
    _selected = -1;

    if (_previewing)
    {
        _previewing = false;
        layoutHand();   // 牌回位，其余牌重新排开
    }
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

void BattleScene::showFloatingText(const std::string& text, const Vec2& pos, const Color3B& color)
{
    auto label = Label::createWithSystemFont(text, Theme::font(), 28);
    label->setColor(color);
    label->setPosition(pos);
    this->addChild(label, 25);

    label->runAction(Sequence::create(
        Spawn::create(
            EaseOut::create(MoveBy::create(0.85f, Vec2(0.0f, 70.0f)), 1.6f),
            FadeOut::create(0.85f),
            nullptr),
        RemoveSelf::create(),
        nullptr));
}

// ---------------------------------------------------------------------------
// 命令
// ---------------------------------------------------------------------------
void BattleScene::setPlayerHpDisplay(int hp)
{
    if (_battle == nullptr || _playerLabel == nullptr)
    {
        return;
    }

    _playerHpTarget = static_cast<float>(hp);

    const Character& me = _battle->localCharacter();
    _playerLabel->setString(StringUtils::format("%s  %d / %d",
        displayName(me.id), hp, me.maxHp));
}

void BattleScene::onEndTurn(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (!_battle || _battle->finished() || _inputLock > 0.0f)
    {
        return;
    }

    // 逻辑是同步跑完的，但画面上要按顺序播：
    //   我弃牌 -> 敌人回合提示 -> 每个敌人依次出手 -> 我的回合提示 -> 我抽牌
    _battle->clearEvents();

    const HandSnapshot before = captureHand();
    const int playerHpBefore = _battle->localCharacter().hp;

    _battle->endTurn();

    // 收集"敌人打玩家"的事件（按发生顺序，即敌人从左到右）
    std::vector<BattleEvent> hits;
    for (const auto& ev : _battle->events())
    {
        if (ev.type == BattleEvent::Type::PLAYER_HIT)
        {
            hits.push_back(ev);
        }
    }
    _battle->clearEvents();

    const bool over = _battle->finished();

    const float kEnemyBannerAt = 0.25f;
    const float kFirstHitAt    = 1.75f;   // 提示出现后 1.5 秒才造成伤害
    const float kHitGap        = 2.0f;    // 多个敌人之间的出手间隔

    const float lastHitAt = hits.empty()
        ? (kFirstHitAt - 0.9f)
        : (kFirstHitAt + kHitGap * static_cast<float>(hits.size() - 1));

    const float kPlayerBannerAt = lastHitAt + 0.9f;
    const float kDrawAt         = kPlayerBannerAt + 0.7f;

    if (!over)
    {
        // 横幅一直显示到最后一个敌人出手
        const float enemyBannerHold = 1.2f + kHitGap * static_cast<float>(hits.empty() ? 0 : hits.size() - 1);
        showTurnBanner("敌人回合", kEnemyBannerAt, enemyBannerHold);
    }

    // 逐段播放每个敌人的伤害
    int cumulative = 0;
    for (std::size_t i = 0; i < hits.size(); ++i)
    {
        cumulative += hits[i].amount;
        const int amount  = hits[i].amount;
        const int hpAfter = playerHpBefore - cumulative;
        const float at    = kFirstHitAt + kHitGap * static_cast<float>(i);

        this->runAction(Sequence::create(
            DelayTime::create(at),
            CallFunc::create([this, amount, hpAfter]() {
                if (_playerView != nullptr)
                {
                    _playerView->playHit();
                }
                if (amount > 0 && _playerView != nullptr)
                {
                    showFloatingText(StringUtils::format("-%d", amount),
                                     _playerView->getPosition() + Vec2(0.0f, 105.0f),
                                     Theme::hp());
                }
                setPlayerHpDisplay(hpAfter);
            }),
            nullptr));
    }

    // 敌人全部出手后再刷新一次整体数值（回合数、意图等）
    this->runAction(Sequence::create(
        DelayTime::create(lastHitAt + 0.25f),
        CallFunc::create([this]() { refreshStats(); }),
        nullptr));

    if (!over)
    {
        showTurnBanner("你的回合", kPlayerBannerAt);
    }

    // 整手牌先飞向弃牌堆，新牌等到"我的回合"提示播完再抽
    syncHandAnimated(before, true, kDrawAt);

    _inputLock = kDrawAt + 0.5f;
}

void BattleScene::showTurnBanner(const std::string& text, float delay, float hold)
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    auto label = Label::createWithSystemFont(text, Theme::font(), 54);
    label->setColor(Theme::gold());
    label->setPosition(origin.x + 480.0f, origin.y + 320.0f);
    label->setOpacity(0);
    label->setScale(0.85f);
    this->addChild(label, 30);

    label->runAction(Sequence::create(
        DelayTime::create(std::max(0.0f, delay)),
        Spawn::create(FadeIn::create(0.15f), ScaleTo::create(0.15f, 1.0f), nullptr),
        DelayTime::create(std::max(0.0f, hold)),
        FadeOut::create(0.15f),
        RemoveSelf::create(),
        nullptr));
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
