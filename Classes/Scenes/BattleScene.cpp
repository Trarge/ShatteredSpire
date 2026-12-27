#include "Scenes/BattleScene.h"
#include "Audio/Sound.h"

#include <algorithm>
#include <map>
#include <set>

#include "Card/CardDatabase.h"
#include "Core/GameManager.h"
#include "Enemy/EnemyDatabase.h"
#include "Network/LanSession.h"
#include "Network/NetworkBattleBridge.h"
#include "Scenes/SceneRouter.h"
#include "UI/CardView.h"
#include "UI/CharacterView.h"
#include "UI/BlockBadge.h"
#include "UI/PileView.h"
#include "UI/StatusBar.h"
#include "UI/TopBar.h"
#include "UI/RelicBar.h"
#include "UI/DisplaySettings.h"
#include "UI/RunStats.h"
#include "UI/Tooltip.h"
#include "UI/Theme.h"
#include "UI/VolumeControls.h"

USING_NS_CC;

namespace
{
    // 战斗区域：屏幕中上部、包含双方角色的那块地方。
    // 选中的牌移进这个区域后进入「预览」状态，点一下才真正使用。
    // 下边界放在屏幕中线附近，避免鼠标稍微一抬就误入。
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    constexpr bool kTapToPreview = true;
#else
    constexpr bool kTapToPreview = false;
#endif
    const char* const kAttackHint = kTapToPreview
        ? "点选敌人查看伤害，再点同一目标出牌" : "悬停查看伤害，单击敌人出牌";

    const Rect kBattleArea(40.0f, 300.0f, 880.0f, 290.0f);
}

// ---------------------------------------------------------------------------
// 创建场景
// ---------------------------------------------------------------------------
Scene* BattleScene::createScene()
{
    auto scene = Scene::create();
    auto layer = BattleScene::create();
    DisplaySettings::centerContent(layer);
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

    auto bg = LayerColor::create(Color4B(Theme::bg()));
    DisplaySettings::coverScreen(bg);
    this->addChild(bg, -1);

    auto& gm = GameManager::getInstance();
    _lanSession = &gm.lanSession();
    _networkBattle = gm.networkBattleBridge().active()
        && gm.networkBattleBridge().stage() == network::NetworkBattleBridge::Stage::BATTLE;

    setupBattle();   // 先有数据
    buildHud();      // 再画界面
    refreshHud();    // 最后把数据刷上去

    if (!_networkBattle
        || GameManager::getInstance().networkBattleBridge().battleReady())
    {
        showTurnBanner("战斗开始", 0.35f);
    }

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
    // 联机：本地玩家是角色选择时自己的槽位；单机就是 0 号
    {
        const int localSlot = gm.characterSelect().localIndex();
        const int maxSlot = static_cast<int>(_battle->characterCount()) - 1;
        _battle->setLocalPlayer(static_cast<std::size_t>(std::max(0, std::min(localSlot, maxSlot))));
    }

    // 按当前地图节点生成敌人（精英/Boss 有血量倍率）
    const MapEncounterSpec spec = run.map.buildCurrentEncounter();
    Sound::playBgm(spec.type == MapNodeType::BOSS ? "bgm_boss" : "bgm_battle", spec.type == MapNodeType::BOSS ? 0.95f : 0.82f);
    if (_networkBattle)
    {
        // 联机与单机使用同样的遭遇组合（小怪/精英/Boss 的全部敌人）；
        // 人数倍率对组合里的每只敌人同时作用于生命和输出，保持多人难度。
        const std::uint16_t multiplier = std::max<std::uint16_t>(
            1, gm.lanSession().hasStartConfig()
                ? gm.lanSession().startConfig().cpuStatMultiplier
                : gm.lanSession().room().cpuStatMultiplier);
        std::vector<std::string> enemyIds = spec.enemyIds;
        if (enemyIds.empty())
        {
            enemyIds.push_back("cultist");
        }
        for (const auto& enemyId : enemyIds)
        {
            Enemy enemy = EnemyDatabase::instance().spawn(enemyId);
            if (!enemy.alive())
            {
                enemy.defId.clear();
                enemy.name = "联机测试敌人";
                enemy.maxHp = 20;
                enemy.hp = 20;
            }
            const float combinedMultiplier =
                std::max(0.01f, spec.hpMultiplier) * static_cast<float>(multiplier);
            enemy.maxHp = std::max(1, static_cast<int>(enemy.maxHp * combinedMultiplier));
            enemy.hp = enemy.maxHp;
            enemy.damageMultiplier = multiplier;
            _battle->addEnemy(enemy);
        }
    }
    else if (!spec.enemyIds.empty())
    {
        for (const auto& enemyId : spec.enemyIds)
        {
            Enemy e = EnemyDatabase::instance().spawn(enemyId);
            if (!e.alive())
            {
                continue;
            }
            if (spec.hpMultiplier > 0.0f && spec.hpMultiplier != 1.0f)
            {
                e.maxHp = std::max(1, static_cast<int>(e.maxHp * spec.hpMultiplier));
                e.hp    = e.maxHp;
            }
            _battle->addEnemy(e);
        }
    }

    // 兜底：地图没配置（比如从菜单直接进战斗）时至少有一个敌人
    if (!_networkBattle && _battle->enemies().empty())
    {
        Enemy enemy = EnemyDatabase::instance().spawn("cultist");
        if (!enemy.alive())
        {
            CCLOG("[BattleScene] 敌人生成失败（检查 data/enemies/index.json）");
            enemy.defId = "";
            enemy.name  = "测试敌人";
            enemy.maxHp = 20;
            enemy.hp    = 20;
        }
        _battle->addEnemy(enemy);
    }

    _battle->start();
    RunStats::addBattle();   // 统计：本局第几场战斗
}

// ---------------------------------------------------------------------------
// 界面
// ---------------------------------------------------------------------------
void BattleScene::buildHud()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    // ---- 背景：先按层数找图，找不到用通用战斗背景，再不行纯黑 ----
    {
        const int floorNo = GameManager::getInstance().getRunState().floor;
        Sprite* bg = Sprite::create(StringUtils::format("ui/battle/bg_floor_%d.jpg", floorNo));
        if (bg == nullptr)
        {
            bg = Sprite::create("ui/battle/bg_battle.jpg");
        }

        if (bg != nullptr)
        {
            DisplaySettings::coverScreen(bg);
            this->addChild(bg, -1);   // init() 里已经有一层底色(-1)，这里后加会盖在它上面
        }
        else
        {
            auto black = LayerColor::create(Color4B(18, 16, 22, 255));
            DisplaySettings::coverScreen(black);
            this->addChild(black, -1);
        }
    }

    // ---- 顶部数据栏：角色名 / 生命 / 金币 / 药水 / 牌组 / 回合 / 菜单 ----
    _topBar = TopBar::create(
        [this]() { openCardPanel("牌组", GameManager::getInstance().localRunPlayer().deck); },
        [this]() { showPauseMenu(); });
    _topBar->setPosition(origin.x, origin.y + 592.0f);
    this->addChild(_topBar, 12);

    buildPauseMenu();

    // 遗物栏：顶部栏下面，左上角从左往右排（没有遗物时整体隐藏）
    _relicBar = RelicBar::create();
    _relicBar->setPosition(origin.x + 24.0f, origin.y + 548.0f);
    this->addChild(_relicBar, 11);

    // 悬停说明面板（遗物 / 药水 / 状态共用）
    _tooltip = Tooltip::create();
    this->addChild(_tooltip, 35);

    _topBar->setHoverHandler([this](const std::string& t, const std::string& b, const Vec2& p) {
        showTooltip(t, b, p, _topBar);
    });
    _relicBar->setHoverHandler([this](const std::string& t, const std::string& b, const Vec2& p) {
        showTooltip(t, b, p, _relicBar);
    });

    // ---- 玩家面板：单机 1 个 / 联机多个，都走同一套 ----
    buildPlayerUi();

    // ---- 敌人界面：按实际数量创建（1 个或多个都走同一套）----
    buildEnemyUi();

    _damagePanel = LayerColor::create(Color4B(22, 17, 27, 244), 564, 42);
    _damagePanel->setPosition(388, 546);
    _damagePanel->setVisible(false);
    addChild(_damagePanel, 21);
    _previewLabel = Theme::battleLabel("", 18);
    _previewLabel->setColor(Theme::gold());
    _previewLabel->setDimensions(544 / Theme::textScale, 40 / Theme::textScale);
    _previewLabel->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    _previewLabel->setOverflow(Label::Overflow::SHRINK);
    _previewLabel->setPosition(282, 21);
    _damagePanel->addChild(_previewLabel);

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

    // ---- 手牌层（每次刷新整体重建，牌数少，开销可以忽略）----
    _handLayer = Node::create();
    this->addChild(_handLayer, 6);

    // ---- 提示条 ----
    _tipLabel = Theme::battleLabel("", 20);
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
    areaListener->onTouchBegan = [this](Touch* touch, Event*) {
        if (_selected < 0 || !kBattleArea.containsPoint(convertToNodeSpace(touch->getLocation())))
        {
            return false;   // 没选牌，不拦点击
        }
        onBattleAreaClicked();
        return true;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(areaListener, battleArea);

    // 敌人的点击监听在 buildEnemyUi() 里按每个敌人单独注册

    // ---- 结束回合（放在右侧中间，避开右下角的弃牌堆）----
    auto endLabel = Theme::battleLabel("结束回合", 26, true);
    endLabel->setColor(Theme::gold());
    auto endItem = Theme::menuItem(endLabel, CC_CALLBACK_1(BattleScene::onEndTurn, this));
    auto endMenu = Menu::create(endItem, nullptr);
    endMenu->setPosition(origin.x + 862, origin.y + 200);
    endMenu->setTag(100);   // 结算后用来禁用
    this->addChild(endMenu, 10);

    // ---- 结算提示（默认隐藏）----
    _resultLabel = Theme::battleLabel("", 48, true);
    _resultLabel->setColor(Theme::gold());
    _resultLabel->setPosition(origin.x + 480, origin.y + 320);
    _resultLabel->setVisible(false);
    this->addChild(_resultLabel, 20);
}

void BattleScene::buildPauseMenu()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    _pausePanel = Node::create();
    _pausePanel->setVisible(false);
    this->addChild(_pausePanel, 40);

    // 遮罩：吞掉战斗界面的点击
    auto mask = LayerColor::create(Color4B(0, 0, 0, 180));
    DisplaySettings::coverScreen(mask);
    _pausePanel->addChild(mask, 0);

    auto maskListener = EventListenerTouchOneByOne::create();
    maskListener->setSwallowTouches(true);
    maskListener->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(maskListener, mask);
    _pauseMask = maskListener;
    _pauseMask->setEnabled(false);

    // 面板
    auto panel = LayerColor::create(Color4B(Theme::panel()), 512, 400);
    panel->setPosition(origin.x + 224, origin.y + 120);
    _pausePanel->addChild(panel, 1);

    auto border = DrawNode::create();
    border->drawRect(Vec2(origin.x + 224, origin.y + 120),
                     Vec2(origin.x + 736, origin.y + 520),
                     Color4F(Color3B(96, 90, 78)));
    _pausePanel->addChild(border, 2);

    auto title = Theme::battleLabel("菜单", 30, true);
    title->setColor(Theme::gold());
    title->setPosition(origin.x + 480, origin.y + 478);
    _pausePanel->addChild(title, 3);

    // ---- 第一页：继续 / 设置 / 返回主菜单 ----
    _pauseMain = Node::create();
    _pausePanel->addChild(_pauseMain, 3);

    auto continueLabel = Theme::battleLabel("继续游戏", 24);
    continueLabel->setColor(Theme::text());
    auto continueItem = Theme::menuItem(continueLabel, [this](Ref*) { hidePauseMenu(); });

    auto settingsLabel = Theme::battleLabel("设置", 24);
    settingsLabel->setColor(Theme::text());
    auto settingsItem = Theme::menuItem(settingsLabel, [this](Ref*) { showPauseSettings(true); });

    auto backLabel = Theme::battleLabel("返回主菜单", 24);
    backLabel->setColor(Theme::text());
    // 战斗暂停菜单也走统一退出：先 LEAVE 房间并断开，再切回主菜单。
    auto backItem = Theme::menuItem(backLabel, [this](Ref*) {
        GameManager::getInstance().leaveGameToMenu();
        SceneRouter::goTo(GameState::MENU);
    });

    _pauseMainMenu = Menu::create(continueItem, settingsItem, backItem, nullptr);
    _pauseMainMenu->setPosition(Vec2::ZERO);
    continueItem->setPosition(origin.x + 480, origin.y + 372);
    settingsItem->setPosition(origin.x + 480, origin.y + 312);
    backItem->setPosition(origin.x + 480, origin.y + 252);
    _pauseMain->addChild(_pauseMainMenu);

    // ---- 第二页：显示设置 ----
    _pauseSettings = Node::create();
    _pauseSettings->setVisible(false);
    _pausePanel->addChild(_pauseSettings, 3);

    auto modeTitle = Theme::battleLabel("显示模式", 20);
    modeTitle->setColor(Theme::dim());
    modeTitle->setAnchorPoint(Vec2(0.0f, 0.5f));
    modeTitle->setPosition(origin.x + 261, origin.y + 408);
    _pauseSettings->addChild(modeTitle);

    _pauseWindowLabel = Theme::battleLabel("窗口", 22);
    _pauseFullLabel   = Theme::battleLabel("全屏", 22);

#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
    modeTitle->setString("界面缩放");
    _pauseWindowLabel->setString("自动");
    _pauseFullLabel->setString("留边");
#endif
    auto windowItem = Theme::menuItem(_pauseWindowLabel, [this](Ref*) {
        DisplaySettings::apply(false);
        refreshPauseSettingsButtons();
    });
    auto fullItem = Theme::menuItem(_pauseFullLabel, [this](Ref*) {
        DisplaySettings::apply(true);
        refreshPauseSettingsButtons();
    });
    auto settingsBackLabel = Theme::battleLabel("返回", 22);
    settingsBackLabel->setColor(Theme::text());
    auto settingsBackItem = Theme::menuItem(settingsBackLabel, [this](Ref*) { showPauseSettings(false); });

    _pauseSettingsMenu = Menu::create(windowItem, fullItem, settingsBackItem, nullptr);
    _pauseSettingsMenu->setPosition(Vec2::ZERO);
    windowItem->setPosition(origin.x + 454, origin.y + 408);
    fullItem->setPosition(origin.x + 574, origin.y + 408);
    settingsBackItem->setPosition(origin.x + 480, origin.y + 165);
    VolumeControls::addTo(_pauseSettings);
    _pauseSettings->addChild(_pauseSettingsMenu);
    _pauseSettingsMenu->setEnabled(false);
}

void BattleScene::showPauseMenu()
{
    if (_pausePanel == nullptr)
    {
        return;
    }

    _pauseOpen = true;
    _pausePanel->setVisible(true);
    showPauseSettings(false);

    if (_pauseMask != nullptr) _pauseMask->setEnabled(true);
    if (_pauseMainMenu != nullptr) _pauseMainMenu->setEnabled(true);
}

void BattleScene::hidePauseMenu()
{
    if (_pausePanel == nullptr)
    {
        return;
    }

    _pauseOpen = false;
    _pausePanel->setVisible(false);

    if (_pauseMask != nullptr) _pauseMask->setEnabled(false);
    if (_pauseMainMenu != nullptr) _pauseMainMenu->setEnabled(false);
    if (_pauseSettingsMenu != nullptr) _pauseSettingsMenu->setEnabled(false);
}

void BattleScene::showPauseSettings(bool show)
{
    if (_pauseMain != nullptr) _pauseMain->setVisible(!show);
    if (_pauseSettings != nullptr) _pauseSettings->setVisible(show);
    if (_pauseMainMenu != nullptr) _pauseMainMenu->setEnabled(!show);
    if (_pauseSettingsMenu != nullptr) _pauseSettingsMenu->setEnabled(show);

    if (show)
    {
        refreshPauseSettingsButtons();
    }
}

void BattleScene::refreshPauseSettingsButtons()
{
    if (_pauseWindowLabel == nullptr || _pauseFullLabel == nullptr)
    {
        return;
    }

    const bool full = DisplaySettings::alternateMode();
    _pauseWindowLabel->setColor(full ? Theme::dim() : Theme::gold());
    _pauseFullLabel->setColor(full ? Theme::gold() : Theme::dim());
}

void BattleScene::buildPlayerUi()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();
    const int count = static_cast<int>(_battle->characterCount());
    const int local = static_cast<int>(_battle->localIndex());
    const bool multi = count > 1;

    _playersUi.clear();
    _playersUi.resize(static_cast<std::size_t>(count));

    int teammateIndex = 0;

    for (int i = 0; i < count; ++i)
    {
        PlayerUi& ui = _playersUi[static_cast<std::size_t>(i)];
        const Character& ch = _battle->characterAt(static_cast<std::size_t>(i));

        // 布局：单机保持原来的位置；多人时本地玩家在中间，队友缩成一列排在左边
        const bool isLocal = (i == local);
        float x = 180.0f;
        float y = 350.0f;
        float scale = 1.0f;

        if (multi)
        {
            if (isLocal)
            {
                x = 250.0f;
            }
            else
            {
                x = 70.0f;
                y = 480.0f - 120.0f * static_cast<float>(teammateIndex++);
                scale = 0.5f;
            }
        }

        // 模型
        ui.view = CharacterView::create(150.0f, 170.0f);
        ui.view->setScale(scale);
        ui.view->setPosition(origin.x + x, origin.y + y);
        ui.view->setHomePosition(Vec2(origin.x + x, origin.y + y));
        ui.view->setBodyImage("ui/battle/player_" + ch.id + ".png");
        this->addChild(ui.view, 3);

        // 名字
        ui.name = Theme::battleLabel("", (multi && !isLocal) ? 15 : 24, true);
        ui.name->setColor(Theme::text());
        ui.name->setPosition(origin.x + x,
                             origin.y + ((multi && !isLocal) ? (y + 60.0f) : 500.0f));
        this->addChild(ui.name, 5);

        // 血条
        ui.hpBar = DrawNode::create();
        this->addChild(ui.hpBar, 4);
        ui.x = x;
        ui.hpWidth = (multi && !isLocal) ? 90.0f : 160.0f;
        ui.hpY = (multi && !isLocal) ? (y + 44.0f) : 466.0f;

        // 护甲盾牌
        ui.shield = BlockBadge::create();
        ui.shield->setPosition(origin.x + ((multi && !isLocal) ? (x - 52.0f) : (x - 102.0f)),
                               origin.y + ((multi && !isLocal) ? (ui.hpY + 7.0f) : 473.0f));
        this->addChild(ui.shield, 6);

        // 状态条
        ui.status = StatusBar::create();
        ui.status->setPosition(origin.x + x,
                               origin.y + ((multi && !isLocal) ? (y + 26.0f) : 448.0f));
        ui.status->setHoverHandler([this, i](const std::string& t, const std::string& b, const Vec2& p) {
            if (i < static_cast<int>(_playersUi.size()))
            {
                showTooltip(t, b, p, _playersUi[static_cast<std::size_t>(i)].status);
            }
        });
        this->addChild(ui.status, 5);
    }

    // 能量球：只显示本地玩家的
    const float localX = _playersUi.empty()
        ? 180.0f
        : _playersUi[static_cast<std::size_t>(std::max(0, std::min(local, count - 1)))].x;

    _energyOrb = Sprite::create("ui/battle/energy_orb.png");
    if (_energyOrb != nullptr)
    {
        const Size orbSize = _energyOrb->getContentSize();
        _energyOrb->setScale(92.0f / std::max(orbSize.width, orbSize.height));
        _energyOrb->setPosition(origin.x + localX, origin.y + 210);
        _energyOrb->setOpacity(200);   // 稍微压暗，中间的数字更清楚
        this->addChild(_energyOrb, 5);
    }

    _energyLabel = Theme::battleLabel("", 28, true);
    _energyLabel->setColor(Color3B(255, 255, 255));
    _energyLabel->enableOutline(Color4B(0, 10, 26, 255), 8);
    _energyLabel->setPosition(origin.x + localX, origin.y + 210);
    this->addChild(_energyLabel, 6);

    // 多人：显示现在轮到谁
    if (multi)
    {
        _turnHintLabel = Theme::battleLabel("", 20);
        _turnHintLabel->setColor(Theme::gold());
        _turnHintLabel->enableOutline(Color4B(0, 0, 0, 200), 6);
        _turnHintLabel->setPosition(origin.x + 480.0f, origin.y + 560.0f);
        this->addChild(_turnHintLabel, 16);
    }
}

void BattleScene::buildEnemyUi()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    // 清掉旧的
    for (auto& ui : _enemiesUi)
    {
        if (ui.view)   ui.view->removeFromParent();
        if (ui.name)   ui.name->removeFromParent();
        if (ui.intent) ui.intent->removeFromParent();
        if (ui.hpBar)  ui.hpBar->removeFromParent();
        if (ui.shield) ui.shield->removeFromParent();
        if (ui.status) ui.status->removeFromParent();
    }
    _enemiesUi.clear();

    const int count = _battle ? static_cast<int>(_battle->enemies().size()) : 0;

    for (int i = 0; i < count; ++i)
    {
        EnemyUi ui;

        ui.view = CharacterView::create(150.0f, 170.0f);
        ui.view->setBodyImage("ui/battle/enemy_" +
                              _battle->enemies()[static_cast<std::size_t>(i)].defId + ".png");
        this->addChild(ui.view, 3);

        ui.name = Theme::battleLabel("", 22, true);
        ui.name->setColor(Theme::text());
        this->addChild(ui.name, 5);

        ui.intent = Theme::battleLabel("", 20);
        ui.intent->setColor(Theme::gold());
        this->addChild(ui.intent, 5);

        ui.hpBar = DrawNode::create();
        this->addChild(ui.hpBar, 4);

        ui.shield = BlockBadge::create();
        this->addChild(ui.shield, 6);

        ui.status = StatusBar::create();
        {
            StatusBar* bar = ui.status;
            bar->setHoverHandler([this, bar](const std::string& t, const std::string& b, const Vec2& p) {
                showTooltip(t, b, p, bar);
            });
        }
        this->addChild(ui.status, 5);

        // 点这个敌人 = 选中单体牌时以它为目标
        auto listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);
        listener->onTouchBegan = [this, i](Touch* touch, Event*) {
            if (_selected < 0 || i >= static_cast<int>(_enemiesUi.size()))
            {
                return false;
            }
            if (_enemiesUi[static_cast<std::size_t>(i)].dead)
            {
                return false;   // 已死亡的敌人不可选中
            }
            if (_battle != nullptr && i < static_cast<int>(_battle->enemies().size()) &&
                !_battle->enemies()[static_cast<std::size_t>(i)].alive())
            {
                return false;
            }
            CharacterView* view = _enemiesUi[static_cast<std::size_t>(i)].view;
            if (view == nullptr || !view->hitTest(touch->getLocation()))
            {
                return false;
            }
            const auto& hand = _battle->localHand();
            if (_selected >= static_cast<int>(hand.size()) || _inputLock > 0 || _pauseOpen || _panelOpen)
                return false;
            const auto& card = hand[_selected];
            const auto* def = CardDatabase::instance().find(card.defId);
            if (!def || def->target != TargetType::SINGLE_ENEMY) return false;
            if (kTapToPreview && _attackTarget != i && previewTarget(i))
                return true;
            playSelected(i);
            return true;
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, ui.view);

        _enemiesUi.push_back(ui);
    }

    layoutEnemyUi();
}

void BattleScene::layoutEnemyUi()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();
    const int n = static_cast<int>(_enemiesUi.size());
    if (n == 0)
    {
        return;
    }

    float scale = 1.0f;
    float startX = 700.0f;
    float spacing = 0.0f;

    if (n == 2)
    {
        scale = 0.9f;
        startX = 600.0f;
        spacing = 200.0f;
    }
    else if (n >= 3)
    {
        scale = 0.8f;
        startX = 500.0f;
        spacing = 170.0f;
    }

    for (int i = 0; i < n; ++i)
    {
        EnemyUi& ui = _enemiesUi[static_cast<std::size_t>(i)];
        const float x = startX + spacing * static_cast<float>(i);

        ui.view->setScale(scale);
        ui.view->setPosition(origin.x + x, origin.y + 350.0f);
        ui.view->setHomePosition(Vec2(origin.x + x, origin.y + 350.0f));

        ui.name->setPosition(origin.x + x, origin.y + 500.0f);
        ui.intent->setPosition(origin.x + x, origin.y + 230.0f);
        ui.shield->setPosition(origin.x + x - 72.0f, origin.y + 473.0f);
        ui.status->setPosition(origin.x + x, origin.y + 448.0f);
    }
}

bool BattleScene::previewTarget(int index)
{
    if (index < 0 || !_battle || index >= static_cast<int>(_battle->enemies().size()))
        return false;
    const auto& hand = _battle->localHand();
    if (_selected < 0 || _selected >= static_cast<int>(hand.size())) return false;
    const auto& card = hand[_selected];
    const auto* def = CardDatabase::instance().find(card.defId);
    if (!def || def->target != TargetType::SINGLE_ENEMY || def->hasKeyword(CardKeyword::UNPLAYABLE) ||
        std::none_of(def->effects.begin(), def->effects.end(),
            [](const CardEffect& e) { return e.type == EffectType::DAMAGE; })) return false;

    _attackTarget = index;
    _tipLabel->setVisible(false);
    const auto result = _battle->previewAttack(card, index);
    const auto& target = _battle->enemies()[index];
    _previewLabel->setString(StringUtils::format(
        "%s   伤害 %d  ·  格挡抵消 %d  ·  预计扣血 %d   |   %s",
        target.name.c_str(), result.damage, result.blocked, result.hpLoss,
        kTapToPreview ? "再点目标出牌" : "单击出牌"));
    _damagePanel->setVisible(true);
    return true;
}

int BattleScene::enemyIndexAt(const Vec2& worldPoint) const
{
    for (std::size_t i = 0; i < _enemiesUi.size(); ++i)
    {
        if (_enemiesUi[i].dead || _enemiesUi[i].view == nullptr)
        {
            continue;   // 死掉的敌人不再作为目标
        }
        if (_battle != nullptr && i < _battle->enemies().size() && !_battle->enemies()[i].alive())
        {
            continue;
        }
        if (_enemiesUi[i].view->hitTest(worldPoint))
        {
            return static_cast<int>(i);
        }
    }
    return -1;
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

    // 玩家：每个玩家都刷（名字 / 护甲 / 状态 / 血条目标值）
    auto statusesOf = [](const Character& ch) {
        // 临时力量/敏捷（如「屈伸」：本回合 +2 力量）也要显示：
        // 伤害/格挡结算用的是 strength + tmpStrength，状态条只显示 permanent 会看起来「没有状态」
        const int strengthTotal  = ch.strength + ch.tmpStrength;
        const int dexterityTotal = ch.dexterity + ch.tmpDexterity;

        std::vector<StatusEntry> list = {
            { "力", Color3B(196, 88, 62),  strengthTotal },
            { "敏", Color3B(88, 168, 108), dexterityTotal },
            { "易", Color3B(150, 92, 190), ch.vulnerable },
            { "弱", Color3B(108, 120, 152), ch.weak },
            { "毒", Color3B(110, 172, 72), ch.poison },
        };
        if (ch.tmpStrength > 0)
        {
            list[0].desc = StringUtils::format(
                "力量：每层使攻击伤害 +1（其中临时 %d 层，本回合结束消失）", ch.tmpStrength);
        }
        if (ch.tmpDexterity > 0)
        {
            list[1].desc = StringUtils::format(
                "敏捷：每层使获得的格挡 +1（其中临时 %d 层，本回合结束消失）", ch.tmpDexterity);
        }

        std::vector<std::string> powerIds;
        for (const auto& kv : ch.powers)
        {
            if (kv.second > 0)
            {
                powerIds.push_back(kv.first);
            }
        }
        std::sort(powerIds.begin(), powerIds.end());
        for (const auto& id : powerIds)
        {
            list.push_back(StatusBar::makePowerEntry(id, ch.power(id)));
        }
        return list;
    };

    const std::size_t playerCount = _battle->characterCount();
    for (std::size_t i = 0; i < playerCount && i < _playersUi.size(); ++i)
    {
        const Character& ch = _battle->characterAt(i);
        PlayerUi& ui = _playersUi[i];

        ui.name->setString(StringUtils::format("%s  %d / %d", displayName(ch.id), ch.hp, ch.maxHp));
        ui.shield->setValue(ch.block);
        ui.status->setStatuses(statusesOf(ch));
        ui.hpTarget = static_cast<float>(ch.hp);
        ui.maxHp    = std::max(1, ch.maxHp);
    }

    // 能量球和「轮到谁」只看本地玩家
    const Character& me = _battle->localCharacter();
    _energyLabel->setString(StringUtils::format("%d / %d", me.energy, me.maxEnergy));

    if (_turnHintLabel != nullptr)
    {
        if (_battle->getPhase() == Phase::PLAYER)
        {
            const Character& active = _battle->characterAt(_battle->activeIndex());
            if (_battle->activeIndex() == _battle->localIndex())
            {
                _turnHintLabel->setString("你的回合");
            }
            else
            {
                _turnHintLabel->setString(StringUtils::format("等待 %s 行动…",
                                                              displayName(active.id)));
            }
        }
        else
        {
            _turnHintLabel->setString("敌人行动中…");
        }
    }

    // 敌人：逐个刷新（死亡后保留名字、血量显示 0）
    const auto& enemies = _battle->enemies();
    for (std::size_t i = 0; i < enemies.size() && i < _enemiesUi.size(); ++i)
    {
        const Enemy& e = enemies[i];
        EnemyUi& ui = _enemiesUi[i];

        // 死亡：0.3 秒后整体隐藏（模型、名字、意图、血条、护盾、状态）
        if (!e.alive())
        {
            if (!ui.dead)
            {
                ui.dead = true;
                ui.intent->setString("");

                auto hideLater = [](Node* node) {
                    if (node == nullptr)
                    {
                        return;
                    }
                    node->stopAllActions();
                    node->runAction(Sequence::create(
                        DelayTime::create(0.30f),
                        Hide::create(),
                        nullptr));
                };
                hideLater(ui.view);
                hideLater(ui.name);
                hideLater(ui.intent);
                hideLater(ui.hpBar);
                hideLater(ui.shield);
                hideLater(ui.status);
            }
            continue;
        }

        ui.name->setString(StringUtils::format("%s  %d / %d", e.name.c_str(), e.hp, e.maxHp));
        ui.hpTarget = static_cast<float>(e.hp);
        ui.maxHp    = std::max(1, e.maxHp);
        ui.shield->setValue(e.block);
        ui.status->setStatuses({
            { "力", Color3B(196, 88, 62),  e.strength },
            { "易", Color3B(150, 92, 190), e.vulnerable },
            { "弱", Color3B(108, 120, 152), e.weak },
            { "毒", Color3B(110, 172, 72), e.poison },
        });

        // 意图：数值一律用 Enemy 自己的换算（力量/虚弱），界面不重算规则
        const EnemyAction* a = _battle->enemyIntent(i);
        std::string intent = "?";
        if (a != nullptr)
        {
            switch (a->type)
            {
            case EnemyActionType::ATTACK:
                intent = StringUtils::format("攻击 %d×%d",
                                             e.outgoingDamage(a->value),
                                             (a->times > 1 ? a->times : 1));
                break;
            case EnemyActionType::BLOCK:
                intent = StringUtils::format("格挡 %d", a->value);
                break;
            case EnemyActionType::BUFF:
                intent = "强化";
                break;
            }
        }
        ui.intent->setString(intent);
    }

    // 牌堆数字由 syncHandAnimated() 按动画时间轴更新，这里不再直接改

    // 顶部数据栏
    if (_topBar != nullptr)
    {
        const auto& run = GameManager::getInstance().getRunState();
        _topBar->setPlayer(displayName(me.id), me.hp, me.maxHp);
        _topBar->setGold(GameManager::getInstance().localRunPlayer().money);
        _topBar->setPotions(0);                                  // 药水系统还没做，先显示 3 个空槽
        _topBar->setDeckCount(static_cast<int>(
            GameManager::getInstance().localRunPlayer().deck.size()));
        _topBar->setTurn(_battle->getTurn());
    }

    // 遗物栏：当前拥有的遗物（空列表时不显示）
    if (_relicBar != nullptr)
    {
        _relicBar->setRelics(GameManager::getInstance().localRunPlayer().relics);
    }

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

        // 胜利：停留 1.2 秒让玩家看清最后一击，然后进奖励结算
        // （金币/遗物的入账在 RewardScene 里调 completeCurrentMapNode 完成）
        if (win && !_rewardScheduled)
        {
            _rewardScheduled = true;
            Sound::sfx("victory");
            this->runAction(Sequence::create(
                DelayTime::create(1.2f),
                CallFunc::create([]() { SceneRouter::goTo(GameState::REWARD); }),
                nullptr));
        }

        // 失败：停留 2 秒后回主菜单
        if (!win && !_rewardScheduled)
        {
            _rewardScheduled = true;
            Sound::sfx("defeat");
            GameManager::getInstance().clearSavedRunOnRunEnd();   // 仅清理单机战败存档
            this->runAction(Sequence::create(
                DelayTime::create(2.0f),
                CallFunc::create([]() { SceneRouter::goTo(GameState::GAME_OVER); }),
                nullptr));
        }
    }
}

void BattleScene::update(float dt)
{
    // 联机战斗每帧先拉取 Bridge：成员在这里接收房主快照并刷新 UI；
    // 房主在进入战斗的第一帧通过 pollBattle() 发出 BATTLE_STATE。
    if (_networkBattle && _lanSession != nullptr && _battle)
    {
        auto& gm = GameManager::getInstance();
        auto& bridge = gm.networkBattleBridge();
        bridge.pollBattle(*_lanSession, gm.getRunState(), *_battle);

        std::string notice;
        if (bridge.takeNotice(notice))
        {
            showTip(notice);
        }

        // 房主掉线时 Node 会关闭房间并断开所有成员；普通网络断开也会进入 CLOSED。
        // 延迟一小段时间让玩家看到提示，然后清理连接回主菜单，避免停在战斗界面。
        if (_lanSession->state() == network::SessionState::CLOSED
            && !_networkDisconnectScheduled)
        {
            _networkDisconnectScheduled = true;
            showTip(notice.empty() ? "联机连接已断开，正在返回主菜单" : notice);
            this->runAction(Sequence::create(
                DelayTime::create(1.2f),
                CallFunc::create([]() {
                    GameManager::getInstance().returnToMenu();
                    SceneRouter::goTo(GameState::MENU);
                }),
                nullptr));
        }

        if (bridge.takeBattleRefresh())
        {
            _attackTarget = -1;
            if (_damagePanel) _damagePanel->setVisible(false);
            _selected = -1;
            _previewing = false;
            _inputLock = 0.12f;
            refreshHud();
            const auto events = bridge.takeVisualEvents();
            for (const auto& event : events)
            {
                if (event.type == BattleEvent::Type::ENEMY_HIT
                    && event.enemyIndex >= 0
                    && event.enemyIndex < static_cast<int>(_enemiesUi.size())
                    && _enemiesUi[static_cast<std::size_t>(event.enemyIndex)].view != nullptr)
                {
                    Sound::sfx("hit");
                    showFloatingText(
                        StringUtils::format("-%d", std::max(0, event.amount)),
                        _enemiesUi[static_cast<std::size_t>(event.enemyIndex)].view->getPosition()
                            + Vec2(0.0f, 105.0f),
                        Color3B(255, 130, 100));
                }
                else if ((event.type == BattleEvent::Type::PLAYER_HIT
                          || event.type == BattleEvent::Type::PLAYER_HP_LOSS)
                         && event.playerIndex >= 0
                         && event.playerIndex < static_cast<int>(_playersUi.size())
                         && _playersUi[static_cast<std::size_t>(event.playerIndex)].view != nullptr)
                {
                    _playersUi[static_cast<std::size_t>(event.playerIndex)].view->playHit();
                    Sound::sfx("hurt");
                    showFloatingText(
                        StringUtils::format("-%d", std::max(0, event.amount)),
                        _playersUi[static_cast<std::size_t>(event.playerIndex)].view->getPosition()
                            + Vec2(0.0f, 105.0f),
                        Theme::hp());
                }
            }
        }
    }

    if (_inputLock > 0.0f)
    {
        _inputLock -= dt;   // 受击动画期间锁住输入
    }

    if (_playersUi.empty())
    {
        return;
    }

    if (!_barsInitialized)
    {
        for (auto& ui : _playersUi)
        {
            ui.hpShown = ui.hpTarget;
        }
        for (auto& ui : _enemiesUi)
        {
            ui.hpShown = ui.hpTarget;
        }
        _barsInitialized = true;
    }

    // 向目标值缓动，做出"血条滑下去"的效果
    const float k = std::min(1.0f, dt * 10.0f);

    // 每个玩家的血条（单机只有 1 个，联机有多个）
    for (auto& ui : _playersUi)
    {
        if (ui.hpBar == nullptr)
        {
            continue;
        }

        ui.hpShown += (ui.hpTarget - ui.hpShown) * k;

        ui.hpBar->clear();
        const float pw = ui.hpWidth;
        const float pr = std::max(0.0f, std::min(1.0f, ui.hpShown / static_cast<float>(ui.maxHp)));
        ui.hpBar->drawSolidRect(Vec2(ui.x - pw * 0.5f, ui.hpY),
                                Vec2(ui.x + pw * 0.5f, ui.hpY + 14.0f),
                                Color4F(Theme::panel()));
        ui.hpBar->drawSolidRect(Vec2(ui.x - pw * 0.5f, ui.hpY),
                                Vec2(ui.x - pw * 0.5f + pw * pr, ui.hpY + 14.0f),
                                Color4F(Theme::hp()));
    }

    // 每个敌人的血条
    const float ew = (_enemiesUi.size() == 1) ? 180.0f : 150.0f;
    for (auto& ui : _enemiesUi)
    {
        if (ui.hpBar == nullptr || ui.view == nullptr || ui.dead)
        {
            continue;
        }

        ui.hpShown += (ui.hpTarget - ui.hpShown) * k;

        const float cx = ui.view->getPosition().x;
        const float er = std::max(0.0f, std::min(1.0f, ui.hpShown / static_cast<float>(ui.maxHp)));

        ui.hpBar->clear();
        ui.hpBar->drawSolidRect(Vec2(cx - ew * 0.5f, 466), Vec2(cx + ew * 0.5f, 480),
                                Color4F(Theme::panel()));
        ui.hpBar->drawSolidRect(Vec2(cx - ew * 0.5f, 466), Vec2(cx - ew * 0.5f + ew * er, 480),
                                Color4F(Theme::hp()));
    }

    // ---- 瞄准箭头：选中单体攻击牌、鼠标在战斗区时，从卡牌指向鼠标 ----
    if (_aimArrow == nullptr)
    {
        return;
    }

    bool showArrow = false;
    bool selectedUnplayable = false;
    Vec2 from(0.0f, 0.0f);

    if (_selected >= 0 && !_panelOpen && !_pauseOpen && _battle != nullptr && !_battle->finished() &&
        _selected < static_cast<int>(_cards.size()) && _cards[_selected] != nullptr &&
        kBattleArea.containsPoint(_cursor))
    {
        const auto& hand = _battle->localHand();
        if (_selected < static_cast<int>(hand.size()))
        {
            const CardDef* def = CardDatabase::instance().find(hand[static_cast<std::size_t>(_selected)].defId);
            if (def != nullptr && (def->target == TargetType::SINGLE_ENEMY || def->hasKeyword(CardKeyword::UNPLAYABLE)))
            {
                const Rect box = _cards[_selected]->getBoundingBox();
                from = Vec2(box.getMidX(), box.getMaxY() - 12.0f);
                showArrow = true;
                selectedUnplayable = def->hasKeyword(CardKeyword::UNPLAYABLE);
            }
        }
    }

    if (!kTapToPreview)
    {
        const int hovered = showArrow && !selectedUnplayable && !_pauseOpen
            ? enemyIndexAt(convertToWorldSpace(_cursor)) : -1;
        if (hovered != _attackTarget && !previewTarget(hovered)) _attackTarget = -1;
    }

    const bool locked = _attackTarget >= 0 && _attackTarget < static_cast<int>(_enemiesUi.size()) &&
        !_enemiesUi[_attackTarget].dead && _enemiesUi[_attackTarget].view && _selected >= 0 &&
        _selected < static_cast<int>(_cards.size()) && _cards[_selected] && _battle && !_battle->finished();
    _damagePanel->setVisible(locked && !_panelOpen && !_pauseOpen);
    if (locked && !_panelOpen && !_pauseOpen)
    {
        const Rect box = _cards[_selected]->getBoundingBox();
        from = Vec2(box.getMidX(), box.getMaxY() - 12.0f);
        showArrow = true;
    }

    _aimArrow->setVisible(showArrow);
    if (!showArrow)
    {
        return;
    }

    _aimArrow->clear();

    // 无法打出的牌：箭头恒为灰色；锁定目标变红，其他情况白色
    const bool onEnemy = locked;
    const Color3B color = selectedUnplayable
        ? Color3B(140, 140, 150)
        : (onEnemy ? Color3B(224, 58, 58) : Color3B(240, 240, 240));

    // 三次贝塞尔：起点在卡牌上沿，控制点都抬到上方，
    // 保证箭头"先向上、再向左右弯"，指右边时向左上凸。
    const Vec2 p0 = from;
    const Vec2 p3 = kTapToPreview && locked ? _enemiesUi[_attackTarget].view->getPosition() : _cursor;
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

void BattleScene::animateAddedCards(const std::vector<CardInstance>& cards,
                                    const Vec2& target, float delay)
{
    for (std::size_t i = 0; i < cards.size(); ++i)
    {
        const CardDef* def = CardDatabase::instance().find(cards[i].defId);
        if (def == nullptr)
        {
            continue;
        }

        CardView* view = CardView::create(cards[i], *def, []() {});
        if (view == nullptr)
        {
            continue;
        }

        view->setTouchEnabled(false);
        view->setScale(1.0f);
        view->setPosition(Vec2(480.0f, 330.0f));
        view->setOpacity(0);
        this->addChild(view, 22);

        // 依次出现 -> 停留 1.5 秒 -> 飞向对应牌堆
        const float at = delay + 0.2f * static_cast<float>(i);
        view->runAction(Sequence::create(
            DelayTime::create(at),
            FadeIn::create(0.15f),
            DelayTime::create(1.5f),
            Spawn::create(
                EaseIn::create(MoveTo::create(0.35f, target), 1.6f),
                ScaleTo::create(0.35f, 0.3f),
                FadeOut::create(0.35f),
                nullptr),
            RemoveSelf::create(),
            nullptr));
    }
}

void BattleScene::rebuildHand()
{
    if (_handLayer == nullptr || !_battle)
    {
        return;
    }

    _handLayer->removeAllChildren();
    _cards.clear();
    _attackTarget = -1;
    if (_damagePanel) _damagePanel->setVisible(false);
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

        const int cost = ((inst.upgraded && def->costUpgraded >= 0) ? def->costUpgraded : def->cost) - inst.constModifier;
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
    _attackTarget = -1;
    if (_damagePanel) _damagePanel->setVisible(false);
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

        const int cost = ((inst.upgraded && def->costUpgraded >= 0) ? def->costUpgraded : def->cost) - inst.constModifier;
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
    _cursor = convertToNodeSpace(cursor);

    // 选中了牌：鼠标进/出战斗区域时，切换「预览」状态
    if (_selected >= 0)
    {
        const bool inBattle = kBattleArea.containsPoint(_cursor);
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
    if (_panelPrevMenu != nullptr)
    {
        _panelPrevMenu->setEnabled(enabled && _panelPage > 0);
    }
    if (_panelNextMenu != nullptr)
    {
        _panelNextMenu->setEnabled(enabled);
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
        _panelCardLayer = nullptr;
        _panelPageLabel = nullptr;
        _panelPrevMenu = nullptr;
        _panelNextMenu = nullptr;
        _cardPanel->removeFromParent();
        _cardPanel = nullptr;
    }

    _panelData = cards;   // 拷贝一份，翻页时用
    _panelPage = 0;

    const auto origin = Director::getInstance()->getVisibleOrigin();

    _cardPanel = Node::create();
    _cardPanel->setPosition(origin);
    this->addChild(_cardPanel, 30);

    // 半透明遮罩：点空白处关闭
    auto mask = LayerColor::create(Color4B(0, 0, 0, 180));
    DisplaySettings::coverScreen(mask);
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
    auto titleLabel = Theme::battleLabel(
        StringUtils::format("%s  %d 张", title.c_str(), static_cast<int>(cards.size())), 24, true);
    titleLabel->setColor(Theme::gold());
    titleLabel->setAnchorPoint(Vec2(0.0f, 0.5f));
    titleLabel->setPosition(100, 552);
    _cardPanel->addChild(titleLabel, 2);

    // 关闭按钮
    auto closeLabel = Theme::battleLabel("关闭 ×", 20);
    closeLabel->setColor(Theme::dim());
    auto closeItem = Theme::menuItem(closeLabel, [this](Ref*) { closeCardPanel(); });
    auto closeMenu = Menu::create(closeItem, nullptr);
    closeMenu->setPosition(830, 552);
    _cardPanel->addChild(closeMenu, 2);
    _panelCloseMenu = closeMenu;

    // 卡牌容器（每次翻页重建内容）
    _panelCardLayer = Node::create();
    _cardPanel->addChild(_panelCardLayer, 3);

    // 翻页控件
    auto prevLabel = Theme::battleLabel("← 上一页", 18);
    prevLabel->setColor(Theme::text());
    auto prevItem = Theme::menuItem(prevLabel, [this](Ref*) { showPanelPage(_panelPage - 1); });
    _panelPrevMenu = Menu::create(prevItem, nullptr);
    _panelPrevMenu->setPosition(300.0f, 74.0f);
    _cardPanel->addChild(_panelPrevMenu, 4);

    _panelPageLabel = Theme::battleLabel("", 18);
    _panelPageLabel->setColor(Theme::dim());
    _panelPageLabel->setPosition(480.0f, 74.0f);
    _cardPanel->addChild(_panelPageLabel, 4);

    auto nextLabel = Theme::battleLabel("下一页 →", 18);
    nextLabel->setColor(Theme::text());
    auto nextItem = Theme::menuItem(nextLabel, [this](Ref*) { showPanelPage(_panelPage + 1); });
    _panelNextMenu = Menu::create(nextItem, nullptr);
    _panelNextMenu->setPosition(660.0f, 74.0f);
    _cardPanel->addChild(_panelNextMenu, 4);

    _panelOpen = true;
    _cardPanel->setVisible(true);
    showPanelPage(0);
}

void BattleScene::showPanelPage(int page)
{
    if (_panelCardLayer == nullptr || _panelData.empty())
    {
        return;
    }

    const int perPage = 15;
    const int total = static_cast<int>(_panelData.size());
    const int pageCount = std::max(1, (total + perPage - 1) / perPage);

    page = std::max(0, std::min(page, pageCount - 1));
    _panelPage = page;

    _panelCardLayer->removeAllChildren();
    _panelCards.clear();

    const int begin = page * perPage;
    const int end = std::min(total, begin + perPage);

    const int perRow = 5;
    const float cardScale = 0.8f;
    const float spacingX = 108.0f;
    const float spacingY = 150.0f;
    const float rowWidth = spacingX * (perRow - 1) + CardView::kWidth * cardScale;
    const float startX = 70.0f + (820.0f - rowWidth) * 0.5f;
    const float topY = 400.0f;

    for (int i = begin; i < end; ++i)
    {
        const CardInstance& inst = _panelData[static_cast<std::size_t>(i)];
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

        const int slot = i - begin;
        const int row = slot / perRow;
        const int col = slot % perRow;

        card->setScale(cardScale);
        card->setHomePosition(Vec2(startX + spacingX * col + CardView::kWidth * cardScale * 0.5f,
                                   topY - spacingY * row));
        _panelCardLayer->addChild(card);
        _panelCards.push_back(card);
    }

    if (_panelPageLabel != nullptr)
    {
        _panelPageLabel->setString(StringUtils::format("第 %d / %d 页", page + 1, pageCount));
    }
    if (_panelPrevMenu != nullptr)
    {
        _panelPrevMenu->setVisible(page > 0);
        _panelPrevMenu->setEnabled(page > 0);
    }
    if (_panelNextMenu != nullptr)
    {
        _panelNextMenu->setVisible(page + 1 < pageCount);
        _panelNextMenu->setEnabled(page + 1 < pageCount);
    }

    setPanelInteractive(_panelOpen);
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

    // 联机时出牌前检查房主是否已同步、是否还在等待上一个命令结果。
    // 单机模式不会进入这个分支。
    if (_networkBattle)
    {
        const auto& bridge = GameManager::getInstance().networkBattleBridge();
        if (!bridge.battleReady())
        {
            showTip("正在同步房主的战斗状态");
            return;
        }
        if (bridge.waitingForResult())
        {
            showTip("上一个操作还在等待房主确认");
            return;
        }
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

    const int cost = ((inst.upgraded && def->costUpgraded >= 0) ? def->costUpgraded : def->cost) - inst.constModifier;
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

    _attackTarget = -1;
    _damagePanel->setVisible(false);
    _selected = handIndex;
    if (_selected < static_cast<int>(_cards.size()) && _cards[_selected])
    {
        _cards[_selected]->setSelected(true);
    }

    if (def->target == TargetType::SINGLE_ENEMY)
    {
        const bool attack = std::any_of(def->effects.begin(), def->effects.end(),
            [](const CardEffect& e) { return e.type == EffectType::DAMAGE; });
        showTip(attack ? kAttackHint : "点击敌人以打出「" + def->name + "」");
    }
    else if (def->hasKeyword(CardKeyword::UNPLAYABLE))
    {
        showTip("「" + def->name + "」无法打出");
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

    // 无法打出的牌：点战斗区也只会给反馈
    if (def->hasKeyword(CardKeyword::UNPLAYABLE))
    {
        playUnplayableFeedback();
        return;
    }

    // 单体牌必须有目标：战斗区域里只有敌人身上才算数
    if (def->target == TargetType::SINGLE_ENEMY)
    {
        _attackTarget = -1;
        _damagePanel->setVisible(false);
        showTip("请点击敌人");
        return;
    }

    playSelected(-1);
}

void BattleScene::playUnplayableFeedback()
{
    if (_selected < 0 || _selected >= static_cast<int>(_cards.size()) || _cards[_selected] == nullptr)
    {
        return;
    }

    CardView* card = _cards[_selected];
    card->playInsufficientFeedback();   // 复用：红色闪光 + 左右抖动

    showFloatingText("无法打出",
                     card->getPosition() + Vec2(0.0f, 200.0f),
                     Theme::hp());
}

void BattleScene::playSelected(int targetIndex)
{
    if (!_battle || _selected < 0)
    {
        return;
    }

    // 无法打出的牌（诅咒/状态）：不进入结算，直接给反馈
    {
        const auto& hand = _battle->localHand();
        if (_selected < static_cast<int>(hand.size()))
        {
            const CardDef* def = CardDatabase::instance().find(hand[static_cast<std::size_t>(_selected)].defId);
            if (def != nullptr && def->hasKeyword(CardKeyword::UNPLAYABLE))
            {
                playUnplayableFeedback();
                return;
            }
        }
    }

    const int handIndex = _selected;
    _attackTarget = -1;
    if (_damagePanel) _damagePanel->setVisible(false);
    _selected = -1;
    _previewing = false;

    const HandSnapshot before = captureHand();

    // 记录每个敌人的血量 + 两个牌堆的 uid，用来判断谁挨打了、谁被生成进牌堆
    std::vector<int> enemyHpBefore;
    for (const auto& e : _battle->enemies())
    {
        enemyHpBefore.push_back(e.hp);
    }

    std::set<std::uint32_t> drawBefore;
    std::set<std::uint32_t> discardBefore;
    for (const auto& c : _battle->drawPileOf(_battle->localIndex()))
    {
        drawBefore.insert(c.uid);
    }
    for (const auto& c : _battle->discardPileOf(_battle->localIndex()))
    {
        discardBefore.insert(c.uid);
    }
    const std::uint32_t playedUid =
        _battle->localHand()[static_cast<std::size_t>(handIndex)].uid;

    _battle->clearEvents();

    // 出牌统一交给 Bridge：
    // - 房主：Bridge 直接执行 Battle 并广播结果，本函数继续播放本地动画；
    // - 成员：Bridge 只发送 PLAY_CARD 并返回 SUBMITTED，本函数立即返回，
    //   真正的状态变化会等房主 PLAY_CARD_RESULT 到达后由 update() 应用。
    if (_networkBattle && _lanSession != nullptr)
    {
        auto& gm = GameManager::getInstance();
        auto& bridge = gm.networkBattleBridge();
        const auto result = bridge.requestPlayCard(
            *_lanSession,
            gm.getRunState(),
            *_battle,
            handIndex,
            targetIndex);
        if (result == network::NetworkBattleBridge::CommandResult::SUBMITTED)
        {
            rebuildHand();
            showTip("已发送出牌，等待房主确认");
            _inputLock = 0.12f;
            return;
        }
        if (result == network::NetworkBattleBridge::CommandResult::REJECTED)
        {
            std::string notice;
            if (!bridge.takeNotice(notice))
            {
                notice = "这张牌现在打不出去";
            }
            showTip(notice);
            rebuildHand();
            return;
        }
    }
    else if (!_battle->playCard(static_cast<std::size_t>(handIndex), targetIndex))
    {
        showTip("这张牌现在打不出去");
        rebuildHand();
        return;
    }

    Sound::sfx("card");
    // 统计：出牌打死的敌人
    {
        const auto& enemiesNow = _battle->enemies();
        int killed = 0;
        for (std::size_t i = 0; i < enemiesNow.size() && i < enemyHpBefore.size(); ++i)
        {
            if (enemyHpBefore[i] > 0 && enemiesNow[i].hp <= 0)
            {
                ++killed;
            }
        }
        RunStats::addKill(killed);
    }

    // 受击反馈：逐个敌人比较血量，掉血的才播
    float hitDelay = 0.0f;
    const auto& enemies = _battle->enemies();

    bool dealtDamage = false;
    for (std::size_t i = 0; i < enemies.size() && i < _enemiesUi.size(); ++i)
    {
        if (enemies[i].hp < enemyHpBefore[i])
        {
            dealtDamage = true;
            break;
        }
    }

    if (dealtDamage)
    {
        // 攻击牌：玩家先向敌人方向前冲
        {
            const std::size_t local = _battle->localIndex();
            if (local < _playersUi.size() && _playersUi[local].view != nullptr)
            {
                _playersUi[local].view->playAttack(1.0f);
            }
        }

        hitDelay = 0.55f;
        _inputLock = 0.55f;

        for (std::size_t i = 0; i < enemies.size() && i < _enemiesUi.size(); ++i)
        {
            if (enemies[i].hp >= enemyHpBefore[i] || _enemiesUi[i].view == nullptr)
            {
                continue;
            }

            const int dmg = enemyHpBefore[i] - enemies[i].hp;
            const int idx = static_cast<int>(i);

            // 命中比前冲晚 0.1 秒，看起来是"冲过去打到"
            this->runAction(Sequence::create(
                DelayTime::create(0.10f),
                CallFunc::create([this, idx, dmg]() {
                    if (idx < 0 || idx >= static_cast<int>(_enemiesUi.size()) ||
                        _enemiesUi[static_cast<std::size_t>(idx)].view == nullptr)
                    {
                        return;
                    }
                    CharacterView* view = _enemiesUi[static_cast<std::size_t>(idx)].view;
                    view->playHit();
                    Sound::sfx("hit");
                    showFloatingText(StringUtils::format("-%d", dmg),
                                     view->getPosition() + Vec2(0.0f, 105.0f),
                                     Color3B(255, 130, 100));
                }),
                nullptr));
        }
    }

    // 打出后生成的牌：先在屏幕中央展示 1.5 秒，再飞到对应牌堆
    std::vector<CardInstance> addedToDraw;
    std::vector<CardInstance> addedToDiscard;
    for (const auto& c : _battle->drawPileOf(_battle->localIndex()))
    {
        if (drawBefore.find(c.uid) == drawBefore.end() && c.uid != playedUid)
        {
            addedToDraw.push_back(c);
        }
    }
    for (const auto& c : _battle->discardPileOf(_battle->localIndex()))
    {
        if (discardBefore.find(c.uid) == discardBefore.end() && c.uid != playedUid)
        {
            addedToDiscard.push_back(c);
        }
    }

    if (!addedToDraw.empty())
    {
        animateAddedCards(addedToDraw, Vec2(66.0f, 100.0f), 0.45f);
    }
    if (!addedToDiscard.empty())
    {
        animateAddedCards(addedToDiscard, Vec2(894.0f, 100.0f), 0.45f);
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
    _attackTarget = -1;
    if (_damagePanel) _damagePanel->setVisible(false);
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

void BattleScene::showTooltip(const std::string& title, const std::string& body,
                              const Vec2& pos, const void* owner)
{
    if (_tooltip == nullptr)
    {
        return;
    }

    if (title.empty())
    {
        _tooltip->hideFrom(owner);
        return;
    }

    _tooltip->show(title, body, pos, owner);
}

void BattleScene::showFloatingText(const std::string& text, const Vec2& pos, const Color3B& color)
{
    auto label = Theme::battleLabel(text, 28, true);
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
    if (_battle == nullptr || _playersUi.empty())
    {
        return;
    }

    const std::size_t local = _battle->localIndex();
    if (local >= _playersUi.size())
    {
        return;
    }

    PlayerUi& ui = _playersUi[local];
    ui.hpTarget = static_cast<float>(hp);

    const Character& me = _battle->localCharacter();
    ui.name->setString(StringUtils::format("%s  %d / %d",
        displayName(me.id), hp, me.maxHp));
}

void BattleScene::onEndTurn(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    if (!_battle || _battle->finished() || _inputLock > 0.0f)
    {
        return;
    }

    // 结束回合的权限/等待状态检查；成员在这里只发送请求，不执行本地回合切换。
    if (_networkBattle && _lanSession != nullptr)
    {
        auto& gm = GameManager::getInstance();
        auto& bridge = gm.networkBattleBridge();
        if (!bridge.battleReady())
        {
            showTip("正在同步房主的战斗状态");
            return;
        }
        if (_battle->getPhase() != Phase::PLAYER
            || _battle->activeIndex() != _battle->localIndex())
        {
            showTip("现在不是你的回合");
            return;
        }
        if (!bridge.isHost())
        {
            const auto result = bridge.requestEndTurn(
                *_lanSession, gm.getRunState(), *_battle);
            if (result == network::NetworkBattleBridge::CommandResult::SUBMITTED)
            {
                _attackTarget = -1;
                if (_damagePanel) _damagePanel->setVisible(false);
                _selected = -1;
                _previewing = false;
                rebuildHand();
                showTip("已请求结束回合，等待房主确认");
                _inputLock = 0.12f;
            }
            else
            {
                std::string notice;
                if (bridge.takeNotice(notice)) showTip(notice);
            }
            return;
        }
    }

    // 逻辑是同步跑完的，但画面上要按顺序播：
    //   我弃牌 -> 敌人回合提示 -> 每个敌人依次出手 -> 我的回合提示 -> 我抽牌
    Sound::sfx("turn");
    _battle->clearEvents();

    const HandSnapshot before = captureHand();
    const int playerHpBefore    = _battle->localCharacter().hp;
    const int playerBlockBefore = _battle->localCharacter().block;

    // 统计：敌人回合里被打死的（中毒等）
    int aliveBefore = 0;
    for (const auto& e : _battle->enemies())
    {
        if (e.alive()) ++aliveBefore;
    }

    // 房主真正执行 endTurn() 的位置。Bridge 会在执行后广播 END_TURN_RESULT，
    // 后面的横幅和手牌动画仍由本场景负责；单机走原来的 else 分支。
    if (_networkBattle && _lanSession != nullptr)
    {
        auto& gm = GameManager::getInstance();
        auto& bridge = gm.networkBattleBridge();
        const auto result = bridge.requestEndTurn(
            *_lanSession, gm.getRunState(), *_battle);
        if (result != network::NetworkBattleBridge::CommandResult::EXECUTED)
        {
            std::string notice;
            if (!bridge.takeNotice(notice)) notice = "现在无法结束回合";
            showTip(notice);
            return;
        }
    }
    else
    {
        _battle->endTurn();
    }

    {
        int aliveAfter = 0;
        for (const auto& e : _battle->enemies())
        {
            if (e.alive()) ++aliveAfter;
        }
        if (aliveBefore > aliveAfter)
        {
            RunStats::addKill(aliveBefore - aliveAfter);
        }
    }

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
    const bool waitingForTeammate =
        !over
        && _battle->getPhase() == Phase::PLAYER
        && _battle->activeIndex() != _battle->localIndex();

    if (waitingForTeammate)
    {
        showTurnBanner("等待队友行动", 0.15f, 0.45f);
        this->runAction(Sequence::create(
            DelayTime::create(0.2f),
            CallFunc::create([this]() { refreshStats(); }),
            nullptr));
        syncHandAnimated(before, true, 0.15f);
        _inputLock = 0.45f;
        return;
    }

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
    int cumulativeBlocked = 0;
    for (std::size_t i = 0; i < hits.size(); ++i)
    {
        cumulative += hits[i].amount;
        cumulativeBlocked += hits[i].blocked;

        const int amount  = hits[i].amount;
        const int hpAfter = playerHpBefore - cumulative;
        const int blockAfter = std::max(0, playerBlockBefore - cumulativeBlocked);
        const float at    = kFirstHitAt + kHitGap * static_cast<float>(i);
        const int enemyIdx = hits[i].enemyIndex;

        // 敌人出手前先向玩家方向前冲
        this->runAction(Sequence::create(
            DelayTime::create(at - 0.12f),
            CallFunc::create([this, enemyIdx]() {
                if (enemyIdx < 0 || enemyIdx >= static_cast<int>(_enemiesUi.size()) ||
                    _enemiesUi[static_cast<std::size_t>(enemyIdx)].view == nullptr)
                {
                    return;
                }
                _enemiesUi[static_cast<std::size_t>(enemyIdx)].view->playAttack(-1.0f);
            }),
            nullptr));

        this->runAction(Sequence::create(
            DelayTime::create(at),
            CallFunc::create([this, amount, hpAfter, blockAfter]() {
                const std::size_t local = _battle->localIndex();
                if (local < _playersUi.size())
                {
                    PlayerUi& ui = _playersUi[local];
                    if (ui.view != nullptr)
                    {
                        ui.view->playHit();
                        Sound::sfx("hurt");
                    }
                    // 护甲实时扣减：盾牌数字跟着每次受击往下掉，归零自动隐藏
                    if (ui.shield != nullptr)
                    {
                        ui.shield->setValue(blockAfter);
                    }
                    if (amount > 0 && ui.view != nullptr)
                    {
                        showFloatingText(StringUtils::format("-%d", amount),
                                         ui.view->getPosition() + Vec2(0.0f, 105.0f),
                                         Theme::hp());
                    }
                }
                setPlayerHpDisplay(hpAfter);
            }),
            nullptr));
    }

    // 敌人全部出手后再刷新一次整体数值（回合数、意图等）
    // 注意要等"你的回合"提示出现再刷：新回合 startTurn 会清空护甲，
    // 提前刷新会让护盾在敌人回合中途就消失，看不到逐次扣减。
    this->runAction(Sequence::create(
        DelayTime::create(kPlayerBannerAt + 0.15f),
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

    auto label = Theme::battleLabel(text, 54, true);
    label->setColor(Theme::gold());
    label->setPosition(origin.x + 480.0f, origin.y + 320.0f);
    label->setOpacity(0);
    label->setScale(0.85f * Theme::textScale);
    this->addChild(label, 30);

    label->runAction(Sequence::create(
        DelayTime::create(std::max(0.0f, delay)),
        Spawn::create(FadeIn::create(0.15f), ScaleTo::create(0.15f, Theme::textScale), nullptr),
        DelayTime::create(std::max(0.0f, hold)),
        FadeOut::create(0.15f),
        RemoveSelf::create(),
        nullptr));
}

void BattleScene::onBack(Ref* sender)
{
    CC_UNUSED_PARAM(sender);
    // 与暂停菜单保持同一清理顺序，防止残留的 IN_GAME 房间锁死大厅按钮。
    GameManager::getInstance().leaveGameToMenu();
    SceneRouter::goTo(GameState::MENU);
}

void BattleScene::onKeyPressed(EventKeyboard::KeyCode code, Event* event)
{
    CC_UNUSED_PARAM(event);

    // 菜单打开时：只响应 Esc（关闭菜单）
    if (_pauseOpen)
    {
        if (code == EventKeyboard::KeyCode::KEY_ESCAPE)
        {
            hidePauseMenu();
        }
        return;
    }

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
        openCardPanel("牌组", GameManager::getInstance().localRunPlayer().deck);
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
