#ifndef SHATTERED_SPIRE_UI_TOP_BAR_H
#define SHATTERED_SPIRE_UI_TOP_BAR_H

#include "cocos2d.h"
#include <functional>
#include <string>

/**
 * @brief 顶部数据栏：从左到右依次是
 *   角色名 · 生命 · 金币 · 药水槽 · 牌组按钮 · 回合数 · 菜单按钮
 *
 * 只负责显示和把按钮点击转成回调，不持有任何游戏数据。
 */
class TopBar : public cocos2d::Node
{
public:
    static TopBar* create(const std::function<void()>& onDeck,
                          const std::function<void()>& onMenu);

    void setPlayer(const std::string& name, int hp, int maxHp);
    void setGold(int gold);
    void setPotions(int filled, int total = 3);
    void setDeckCount(int count);
    void setTurn(int turn);

    // 直接设置中间那行文字（地图界面用来显示「第 N 层」）
    void setCenterText(const std::string& text);

    // 悬停回调：鼠标停在药水槽上时调用（药水系统未接入，先给占位说明）
    void setHoverHandler(const std::function<void(const std::string&, const std::string&,
                                                  const cocos2d::Vec2&)>& handler)
    {
        _onHover = handler;
    }

private:
    bool init(const std::function<void()>& onDeck,
              const std::function<void()>& onMenu);

    void rebuildPotions();

    std::string _name;
    int _hp = 0;
    int _maxHp = 0;
    int _gold = 0;
    int _potions = 0;
    int _potionSlots = 3;
    int _deckCount = 0;
    int _turn = 0;

    cocos2d::Label* _nameLabel = nullptr;
    cocos2d::Label* _hpLabel   = nullptr;
    cocos2d::Label* _goldLabel = nullptr;
    cocos2d::Label* _deckLabel = nullptr;
    cocos2d::Label* _turnLabel = nullptr;
    cocos2d::Node*  _potionLayer = nullptr;

    std::function<void(const std::string&, const std::string&, const cocos2d::Vec2&)> _onHover;
    bool _hoverPotion = false;
};

#endif // SHATTERED_SPIRE_UI_TOP_BAR_H
