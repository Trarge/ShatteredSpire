// 菜单界面
#ifndef _MAIN_MENU_SCENE_H_
#define _MAIN_MENU_SCENE_H_

#include "cocos2d.h"
#include "Core/GameManager.h"

/**
 * @brief 主菜单场景。
 *
 * 目前负责：标题、开始游戏、设置（窗口/全屏）、退出、键盘快捷键。
 * 选角 / 联机入口等界面做好后，在这里各加一个按钮即可。
 */
class MainMenuScene : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    virtual bool init() override;

    CREATE_FUNC(MainMenuScene);

private:
    void onContinueGame(cocos2d::Ref* sender);
    void onStartGame(cocos2d::Ref* sender);
    void onLanGame(cocos2d::Ref* sender);
    void onQuit(cocos2d::Ref* sender);
    void onKeyPressed(cocos2d::EventKeyboard::KeyCode keyCode, cocos2d::Event* event);

    // ---- 设置面板 ----
    void buildSettingsPanel();
    void showSettings();
    void hideSettings();
    void setDisplayMode(bool fullscreen);
    void refreshSettingsButtons();

    // ---- 新游戏确认弹框（有存档时提醒会覆盖进度）----
    void buildNewGameDialog();
    void showNewGameConfirm();
    void hideNewGameConfirm();

    cocos2d::Label* _saveHint     = nullptr;
    cocos2d::Node* _settingsPanel = nullptr;
    cocos2d::Menu* _settingsMenu  = nullptr;
    cocos2d::Label* _windowLabel  = nullptr;
    cocos2d::Label* _fullLabel    = nullptr;
    cocos2d::EventListenerTouchOneByOne* _settingsMask = nullptr;

    cocos2d::Node* _newGameDialog = nullptr;
    cocos2d::Menu* _newGameMenu   = nullptr;
    cocos2d::EventListenerTouchOneByOne* _newGameMask = nullptr;
};

#endif // _MAIN_MENU_SCENE_H_
