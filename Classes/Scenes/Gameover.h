#ifndef SHATTERED_SPIRE_GAMEOVER_SCENE_H
#define SHATTERED_SPIRE_GAMEOVER_SCENE_H

#include "cocos2d.h"

/**
 * @brief 游戏结束（战败）结算界面。
 *
 * 显示本局统计：到达层数、通过关卡、战斗场次、击杀怪物、金币、牌组张数。
 * 只有一个「继续」按钮，点了回主菜单。
 *
 * 数据来源：
 *   * 层数 / 关卡 / 金币 / 牌组：GameManager 里的 RunState
 *   * 击杀 / 战斗场次：UI 侧的 RunStats（新开一局时清零）
 */
class GameoverScene : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    virtual bool init() override;

    CREATE_FUNC(GameoverScene);

private:
    void buildBackground();
    void buildStats();
    void onContinue(cocos2d::Ref* sender);
};

#endif // SHATTERED_SPIRE_GAMEOVER_SCENE_H
