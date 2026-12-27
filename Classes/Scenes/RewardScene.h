#ifndef SHATTERED_SPIRE_REWARD_SCENE_H
#define SHATTERED_SPIRE_REWARD_SCENE_H

#include "cocos2d.h"
#include <string>
#include <vector>

#include "Card/CardInstance.h"

class CardView;
namespace network { class LanSession; }

/**
 * @brief 战斗胜利后的奖励结算界面。
 *
 * 流程：
 *   1. 进界面时调 RunState::completeCurrentMapNode() 拿本场奖励（金币/遗物已入账）
 *   2. 奖励逐条列出，点一下领取（金币/遗物只是标记"已领取"，卡牌会进牌组）
 *   3. 卡牌奖励点开是"三选一"：选中一张 -> 确定加入牌组；跳过则回到列表可再次进入
 *   4. 底部「下一页」：有未领取的会弹框确认，确认后跳过剩余奖励继续
 */
class RewardScene : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    virtual bool init() override;
    virtual void update(float dt) override;

    CREATE_FUNC(RewardScene);

private:
    enum class Kind
    {
        GOLD,
        RELIC,
        CARD,
        POTION
    };

    struct Row
    {
        Kind kind = Kind::GOLD;
        std::string title;
        std::string detail;
        bool claimed = false;
        cocos2d::Node* node = nullptr;
    };

    void buildBackground();
    void collectRewards();
    void rebuildList();

    void onRowClicked(int index);

    void openCardPicker();
    void closeCardPicker();
    void selectCard(int index);
    void refreshConfirmButton();

    void onNextPage(cocos2d::Ref* sender);
    void showUnclaimedDialog();
    void closeUnclaimedDialog();
    void goNext();

    std::vector<Row> _rows;
    cocos2d::Node* _listLayer = nullptr;
    cocos2d::Label* _hint = nullptr;
    bool _waitingForTeam = false;

    // 三选一浮层
    cocos2d::Node* _cardOverlay = nullptr;
    cocos2d::Node* _cardLayer = nullptr;
    std::vector<CardView*> _cardViews;
    std::vector<CardInstance> _offered;
    int _selected = -1;
    cocos2d::Label* _confirmLabel = nullptr;
    cocos2d::MenuItemLabel* _confirmItem = nullptr;

    // 未领取提示
    cocos2d::Node* _dialog = nullptr;

    bool _networkReward = false;
    network::LanSession* _lanSession = nullptr;
};

#endif // SHATTERED_SPIRE_REWARD_SCENE_H
