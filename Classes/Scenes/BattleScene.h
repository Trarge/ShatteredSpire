#ifndef SHATTERED_SPIRE_BATTLE_SCENE_H
#define SHATTERED_SPIRE_BATTLE_SCENE_H

#include "cocos2d.h"
#include <memory>
#include <string>
#include <vector>

#include "Battle/Battle.h"

class CardView;
class PileView;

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
    virtual ~BattleScene();

    CREATE_FUNC(BattleScene);

private:
    void setupBattle();     // 建一局 + 建战斗 + 加敌人 + start()
    void buildHud();        // 只建一次：背景、文字、按钮
    void refreshHud();      // 状态变了就调：把 Battle 的数据刷到界面上
    void rebuildHand();     // 手牌区重建（每次出牌/回合变化后）
    void openCardPanel(const std::string& title,
                       const std::vector<CardInstance>& cards);   // 查看牌组/牌堆
    void closeCardPanel();
    void setPanelInteractive(bool enabled);
    void onCardClicked(int handIndex);
    void playSelected(int targetIndex);
    void cancelSelection();
    void showTip(const std::string& text);
    void onEndTurn(cocos2d::Ref* sender);
    void onBack(cocos2d::Ref* sender);
    void onKeyPressed(cocos2d::EventKeyboard::KeyCode code, cocos2d::Event* event);

    static const char* displayName(const std::string& characterId);

    std::unique_ptr<Battle> _battle;

    cocos2d::DrawNode* _playerHpBar = nullptr;
    cocos2d::DrawNode* _enemyHpBar  = nullptr;

    cocos2d::Label* _playerLabel = nullptr;
    cocos2d::Label* _energyLabel = nullptr;
    cocos2d::Label* _blockLabel  = nullptr;
    cocos2d::Label* _enemyLabel  = nullptr;
    cocos2d::Label* _intentLabel = nullptr;
    cocos2d::Label* _exhaustLabel = nullptr;
    cocos2d::Label* _turnLabel   = nullptr;
    cocos2d::Label* _resultLabel = nullptr;
    cocos2d::Label* _tipLabel    = nullptr;

    PileView* _drawPile    = nullptr;
    PileView* _discardPile = nullptr;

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
    int _selected = -1;      // 当前选中的手牌下标，-1 表示没选
    bool _rewardScheduled = false;   // 胜利后只跳转一次奖励界面
};

#endif // SHATTERED_SPIRE_BATTLE_SCENE_H
