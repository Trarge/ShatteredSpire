// 菜单界面
#ifndef _MAIN_MENU_SCENE_H_
#define _MAIN_MENU_SCENE_H_

#include "cocos2d.h"
#include "Core/GameManager.h"

/**
 * @brief 主菜单场景。
 *
 * 目前负责：标题、开始游戏（进入战斗）、退出、键盘快捷键。
 * 选角 / 联机入口等界面做好后，在这里各加一个按钮即可。
 */
class MainMenuScene : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    virtual bool init() override;

    CREATE_FUNC(MainMenuScene);

private:
    void onStartGame(cocos2d::Ref* sender);
    void onQuit(cocos2d::Ref* sender);
    void onKeyPressed(cocos2d::EventKeyboard::KeyCode keyCode, cocos2d::Event* event);
};

#endif // _MAIN_MENU_SCENE_H_
