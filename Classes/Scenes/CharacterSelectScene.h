#ifndef SHATTERED_SPIRE_CHARACTER_SELECT_SCENE_H
#define SHATTERED_SPIRE_CHARACTER_SELECT_SCENE_H

#include "cocos2d.h"
#include <string>
#include <vector>

/**
 * @brief 角色选择界面。
 *
 * 布局参考杀戮尖塔：
 *   * 顶部居中标题「英雄选择」
 *   * 左侧：角色名、生命、介绍、初始遗物
 *   * 下方：一排角色按钮（现在用色块 + 名字占位，之后换成立绘）
 *   * 左下「返回」、右下「继续」
 *
 * 数据来自 CharacterDatabase（角色定义）和 RelicDatabase（初始遗物），
 * 选择状态存在 GameManager::characterSelect() 里，界面不自己记规则。
 */
class CharacterSelectScene : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    virtual bool init() override;

    CREATE_FUNC(CharacterSelectScene);

private:
    void buildBackground();
    void buildInfoPanel();
    void buildCharacterButtons();
    void buildBottomBar();

    void selectCharacter(int index);
    void refreshInfo();
    void updateBackground(const std::string& characterId);   // 按角色 id 换背景图

    void onContinue(cocos2d::Ref* sender);
    void onBack(cocos2d::Ref* sender);
    void onKeyPressed(cocos2d::EventKeyboard::KeyCode code, cocos2d::Event* event);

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
};

#endif // SHATTERED_SPIRE_CHARACTER_SELECT_SCENE_H
