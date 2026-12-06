#ifndef SHATTERED_SPIRE_REWARD_SCENE_H
#define SHATTERED_SPIRE_REWARD_SCENE_H

#include "cocos2d.h"

/**
 * @brief 战斗胜利后的奖励结算界面。
 *
 * 当前是骨架版：
 *   * 上方是奖励区（卡牌 / 金币 / 遗物），暂时只放占位说明；
 *   * 下方是「返回」按钮。
 *
 * 等奖励系统（RewardSystem）做好后，只需要在 buildRewardArea() 里
 * 按奖励列表生成卡片和金币条目，其余流程不用改。
 */
class RewardScene : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    virtual bool init() override;

    CREATE_FUNC(RewardScene);

private:
    void buildRewardArea();   // 奖励区（目前是占位）
    void onBack(cocos2d::Ref* sender);
};

#endif // SHATTERED_SPIRE_REWARD_SCENE_H
