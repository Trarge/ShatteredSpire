#ifndef SHATTERED_SPIRE_CHARACTER_SELECT_SCENE_H
#define SHATTERED_SPIRE_CHARACTER_SELECT_SCENE_H

#include "cocos2d.h"
#include <string>
#include <vector>

namespace network
{
    class LanSession;
}

/**
 * @brief 角色选择界面。
 *
 * 单机：一个槽位，选完点「继续 →」。
 * 联机：多人槽位，右侧显示队伍列表（名字 / 选了什么角色 / 是否已准备），
 *       右下角是「准备 / 取消准备」；所有人准备且都选好后各自开局。
 */
class CharacterSelectScene : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    virtual bool init() override;
    virtual void update(float dt) override;

    CREATE_FUNC(CharacterSelectScene);

private:
    void buildBackground();
    void buildInfoPanel();
    void buildCharacterButtons();
    void buildBottomBar();
    void buildMultiplayerPanel();

    void selectCharacter(int index);
    void refreshInfo();
    void updateBackground(const std::string& characterId);   // 按角色 id 换背景图

    void onContinue(cocos2d::Ref* sender);
    void onBack(cocos2d::Ref* sender);
    void onReady(cocos2d::Ref* sender);
    void onKeyPressed(cocos2d::EventKeyboard::KeyCode code, cocos2d::Event* event);

    // ---- 联机 ----
    void sendSelection(const std::string& characterId);
    void sendLanPayload(const std::string& payloadJson);
    void processNetworkEvents();
    void refreshMultiplayerPanel();
    void tryStartLanRun();

    std::vector<std::string> _ids;          // 可选角色 id（顺序 = 按钮顺序）
    int _selected = -1;

    cocos2d::Node* _buttonLayer = nullptr;
    std::vector<cocos2d::DrawNode*> _buttonFrames;
    std::vector<cocos2d::Label*> _buttonLabels;   // 有图标时为空指针

    cocos2d::Sprite* _bgSprite = nullptr;         // 角色立绘背景
    std::string _bgId;                            // 当前背景对应的角色 id

    cocos2d::Label* _nameLabel  = nullptr;
    cocos2d::Label* _hpLabel    = nullptr;
    cocos2d::Label* _descLabel  = nullptr;
    cocos2d::Label* _relicLabel = nullptr;

    // ---- 联机 ----
    bool _multiplayer = false;
    bool _lanStarted = false;
    network::LanSession* _lanSession = nullptr;
    std::vector<bool> _lanReady;   // 联机：每个槽位在选角界面是否已准备

    cocos2d::MenuItemLabel* _continueItem = nullptr;
    cocos2d::MenuItemLabel* _readyItem = nullptr;
    cocos2d::Label* _readyLabel = nullptr;

    cocos2d::Node* _teamLayer = nullptr;
    cocos2d::Label* _statusLabel = nullptr;
};

#endif // SHATTERED_SPIRE_CHARACTER_SELECT_SCENE_H
