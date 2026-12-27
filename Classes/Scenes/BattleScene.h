#ifndef SHATTERED_SPIRE_BATTLE_SCENE_H
#define SHATTERED_SPIRE_BATTLE_SCENE_H

#include "cocos2d.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Battle/Battle.h"

class CardView;
class PileView;
class CharacterView;
class BlockBadge;
class StatusBar;
class TopBar;
class RelicBar;
class Tooltip;
namespace network { class LanSession; }

/**
 * @brief 战斗界面（第一版骨架）。
 *
 * 职责边界（很重要，答辩会问）：
 *   * 本类只负责「显示」和「把点击转成命令」；
 *   * 伤害、格挡、抽牌、敌人行动全部由 Battle 算，界面不复制任何规则；
 *   * 界面只调用 Battle 的两个命令：playCard() / endTurn()。
 *
 * 当前完成度：
 *   [x] 进入场景即开一场真实战斗（1 玩家 vs 1 邪教徒）
 *   [x] 显示玩家血/护甲/能量、敌人血/意图、抽弃牌堆数量
 *   [x] 结束回合（含敌人行动后的刷新）
 *   [x] 返回菜单
 *   [x] 手牌区：点击选牌、单体牌选目标、能量不足置灰并提示
 *   [ ] 伤害飘字、战斗日志、动画
 */
class BattleScene : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    virtual bool init() override;
    virtual void update(float dt) override;
    virtual ~BattleScene();

    CREATE_FUNC(BattleScene);

private:
    // 手牌 + 两个牌堆的快照：用来判断操作后哪些牌是新抽的、来自哪个堆
    struct HandCardState
    {
        std::uint32_t uid = 0;
        cocos2d::Vec2 pos;
    };

    struct HandSnapshot
    {
        std::vector<HandCardState> hand;
        std::vector<std::uint32_t> drawUids;     // 操作前抽牌堆里的牌
        std::vector<std::uint32_t> discardUids;  // 操作前弃牌堆里的牌
    };

    // 每个敌人一套界面：模型 + 名字 + 血条 + 意图 + 护甲 + 状态
    struct EnemyUi
    {
        CharacterView* view   = nullptr;
        cocos2d::Label* name  = nullptr;
        cocos2d::Label* intent = nullptr;
        cocos2d::DrawNode* hpBar = nullptr;
        BlockBadge* shield = nullptr;
        StatusBar*  status = nullptr;

        float hpShown  = 0.0f;
        float hpTarget = 0.0f;
        int   maxHp    = 1;
        bool  dead     = false;   // 死亡淡出只播一次
    };

    // 每个玩家一套界面：模型 + 名字 + 血条 + 护甲 + 状态（单机也走这一套，只是只有 1 个）
    struct PlayerUi
    {
        CharacterView* view   = nullptr;
        cocos2d::Label* name  = nullptr;
        cocos2d::DrawNode* hpBar = nullptr;
        BlockBadge* shield = nullptr;
        StatusBar*  status = nullptr;

        float hpShown  = 0.0f;
        float hpTarget = 0.0f;
        int   maxHp    = 1;
        float x        = 180.0f;   // 血条中心 x（布局用）
        float hpY      = 466.0f;   // 血条底部 y
        float hpWidth  = 160.0f;
    };

    void setupBattle();     // 建一局 + 建战斗 + 加敌人 + start()
    void buildHud();        // 只建一次：背景、文字、按钮
    void buildPlayerUi();   // 按玩家数量创建界面（本地玩家 + 队友）
    void buildEnemyUi();    // 按当前敌人数量创建界面
    void layoutEnemyUi();   // 多敌人横向排布
    int  enemyIndexAt(const cocos2d::Vec2& worldPoint) const;   // 鼠标指着哪个敌人
    void refreshHud();      // 立即刷新（初始化用）
    void refreshStats();    // 只刷数值，不动手牌
    void refreshPileCounts();   // 只刷两个牌堆的数字
    HandSnapshot captureHand() const;                 // 记录手牌 + 牌堆状态
    void syncHandAnimated(const HandSnapshot& before, bool handWiped = false,
                          float startDelay = 0.0f);
    void playReshuffleAnimation(float delay);         // 弃牌堆洗回抽牌堆的动画
    void schedulePileCount(float delay, PileView* pile, int value);  // 延迟改牌堆数字
    void rebuildHand();     // 手牌区重建（每次出牌/回合变化后）
    void layoutHand(bool animate = true);  // 按当前状态（是否预览）重新排布手牌
    void onBattleAreaClicked();   // 选中卡牌后点战斗区域
    void openCardPanel(const std::string& title,
                       const std::vector<CardInstance>& cards);   // 查看牌组/牌堆
    void showPanelPage(int page);   // 翻页：每页 15 张
    void closeCardPanel();
    void setPanelInteractive(bool enabled);
    void onCardClicked(int handIndex);
    void onMouseMove(cocos2d::EventMouse* event);
    void updateHover(int handIndex);
    bool previewTarget(int index);
    void playSelected(int targetIndex);
    void playUnplayableFeedback();   // 无法打出的牌：泛红抖动 + 飘字
    void cancelSelection();
    void showTip(const std::string& text);
    void playFeedback(const BattleEvent& event);
    void showFloatingText(const std::string& text, const cocos2d::Vec2& pos,
                          const cocos2d::Color3B& color);   // 向上飘并淡出的文字
    void showTooltip(const std::string& title, const std::string& body,
                     const cocos2d::Vec2& pos, const void* owner);   // 悬停说明（空标题 = 隐藏）
    void animateAddedCards(const std::vector<CardInstance>& cards,
                           const cocos2d::Vec2& target, float delay);  // 打出后生成的牌
    void showTurnBanner(const std::string& text, float delay, float hold = 0.35f);  // 屏幕中央的回合提示
    void setPlayerHpDisplay(int hp);   // 只改玩家血量的显示（血条 + 文字）
    void onEndTurn(cocos2d::Ref* sender);
    void onBack(cocos2d::Ref* sender);

    // ---- 战斗内菜单（右上角「菜单」）----
    void buildPauseMenu();
    void showPauseMenu();
    void hidePauseMenu();
    void showPauseSettings(bool show);
    void refreshPauseSettingsButtons();
    void onKeyPressed(cocos2d::EventKeyboard::KeyCode code, cocos2d::Event* event);

    static const char* displayName(const std::string& characterId);

    std::unique_ptr<Battle> _battle;

    cocos2d::Label* _energyLabel = nullptr;
    cocos2d::Sprite* _energyOrb  = nullptr;   // 能量球底图
    cocos2d::Label* _resultLabel = nullptr;
    cocos2d::Label* _tipLabel    = nullptr;
    int _attackTarget = -1;
    cocos2d::LayerColor* _damagePanel = nullptr;
    cocos2d::Label* _previewLabel = nullptr;   // 瞄准敌人时的伤害预览
    cocos2d::Label* _turnHintLabel = nullptr;  // 多人：当前轮到谁

    TopBar* _topBar = nullptr;
    RelicBar* _relicBar = nullptr;   // 左上角：当前拥有的遗物
    Tooltip* _tooltip = nullptr;     // 悬停说明

    PileView* _drawPile    = nullptr;
    PileView* _discardPile = nullptr;

    cocos2d::DrawNode* _aimArrow = nullptr;   // 选牌后从卡牌指向鼠标的箭头
    cocos2d::Vec2 _cursor;                    // 最近一次鼠标位置

    std::vector<PlayerUi> _playersUi;
    std::vector<EnemyUi> _enemiesUi;

    bool  _barsInitialized = false;

    cocos2d::Node* _handLayer = nullptr;
    cocos2d::Node* _cardPanel = nullptr;   // 查看牌组/牌堆的浮层（每次打开重建）
    bool _panelOpen = false;
    std::vector<CardView*> _cards;

    // 浮层里所有会吞点击的东西，隐藏时必须一并禁用
    // （cocos 的触摸分发不检查节点是否可见）
    cocos2d::EventListenerTouchOneByOne* _panelMaskListener = nullptr;
    cocos2d::EventListenerTouchOneByOne* _panelBodyListener = nullptr;
    cocos2d::Menu* _panelCloseMenu = nullptr;
    std::vector<CardView*> _panelCards;

    // 翻页
    std::vector<CardInstance> _panelData;
    int _panelPage = 0;
    cocos2d::Node* _panelCardLayer = nullptr;
    cocos2d::Label* _panelPageLabel = nullptr;
    cocos2d::Menu* _panelPrevMenu = nullptr;
    cocos2d::Menu* _panelNextMenu = nullptr;
    int _selected = -1;      // 当前选中的手牌下标，-1 表示没选
    int _hovered  = -1;      // 鼠标悬停的手牌下标，-1 表示没悬停
    bool _previewing = false; // 选中的牌是否已移到战斗区域上方
    float _inputLock = 0.0f;  // 受击动画期间的输入锁，>0 时不响应出牌/结束回合
    bool _rewardScheduled = false;   // 胜利后只跳转一次奖励界面

    // 联机战斗：普通成员只发命令并应用房主快照，房主才真正执行 Battle。
    bool _networkBattle = false;
    network::LanSession* _lanSession = nullptr;
    bool _networkDisconnectScheduled = false;

    // 战斗内菜单
    bool _pauseOpen = false;
    cocos2d::Node* _pausePanel = nullptr;
    cocos2d::Node* _pauseMain = nullptr;
    cocos2d::Node* _pauseSettings = nullptr;
    cocos2d::Menu* _pauseMainMenu = nullptr;
    cocos2d::Menu* _pauseSettingsMenu = nullptr;
    cocos2d::EventListenerTouchOneByOne* _pauseMask = nullptr;
    cocos2d::Label* _pauseWindowLabel = nullptr;
    cocos2d::Label* _pauseFullLabel = nullptr;
};

#endif // SHATTERED_SPIRE_BATTLE_SCENE_H
