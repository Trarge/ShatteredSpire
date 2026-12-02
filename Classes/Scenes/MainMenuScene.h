// 菜单界面
#ifndef _MAIN_MENU_SCENE_H_
#define _MAIN_MENU_SCENE_H_

#include "cocos2d.h"
#include "Core/GameManager.h"

/**
 * @brief 主菜单场景。
 *
 * 目前只做两件事：
 *   1. 验证引擎能正常渲染（标题 + 按钮）；
 *   2. 用 GameManager 驱动 GameState 的状态切换，作为后续「选角 / 地图 / 战斗 / 奖励」的场景入口。
 */
class MainMenuScene : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    virtual bool init() override;

    CREATE_FUNC(MainMenuScene);

private:
    void advanceState();
    void refreshStateLabel();
    void onKeyPressed(cocos2d::EventKeyboard::KeyCode keyCode, cocos2d::Event* event);

    static const char* stateName(GameState state);

    cocos2d::Label* _stateLabel = nullptr;
};

#endif // _MAIN_MENU_SCENE_H_
