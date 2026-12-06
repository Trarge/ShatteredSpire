#ifndef SHATTERED_SPIRE_UI_CARD_VIEW_H
#define SHATTERED_SPIRE_UI_CARD_VIEW_H

#include "cocos2d.h"
#include <functional>

#include "Card/CardDef.h"
#include "Card/CardInstance.h"

/**
 * @brief 一张手牌的显示节点（纯显示 + 点击回调，不含任何规则）。
 *
 * 为什么单独一个类：
 *   手牌要重叠、要选中抬起、要置灰、要换皮肤。如果全写在 BattleScene 里，
 *   战斗场景会迅速膨胀到上千行。拆出来后，改卡面样式只需要动这个文件。
 *
 * 交互约定：
 *   * 只负责「被点了」时回调 onCard，选不选中、能不能打由 BattleScene 决定；
 *   * 位置由 BattleScene 用 setHomePosition 指定，选中时自己往上抬 18px。
 */
class CardView : public cocos2d::Node
{
public:
    enum
    {
        kWidth  = 120,
        kHeight = 170,
    };

    static CardView* create(const CardInstance& inst,
                            const CardDef& def,
                            const std::function<void()>& onCard);

    void setHomePosition(const cocos2d::Vec2& pos);
    void setSelected(bool selected);
    bool isSelected() const { return _selected; }

    // 能量不足 / 非我方回合时置灰
    void setPlayable(bool playable);

    // 开关这张牌的点击监听。
    // 用途：卡牌被放进「牌组查看」这类会被隐藏的浮层时，隐藏后必须关掉监听，
    // 否则 cocos 仍然会把点击吞掉（触摸分发不检查节点是否可见）。
    void setTouchEnabled(bool enabled);

private:
    bool init(const CardInstance& inst,
              const CardDef& def,
              const std::function<void()>& onCard);

    void redraw();
    void refreshText();

    CardInstance _inst;
    CardDef      _def;
    std::function<void()> _onCard;

    cocos2d::Vec2 _home;
    bool _selected = false;
    bool _playable = true;

    cocos2d::DrawNode* _bg     = nullptr;
    cocos2d::Label*    _cost   = nullptr;
    cocos2d::Label*    _name   = nullptr;
    cocos2d::Label*    _desc   = nullptr;
    cocos2d::Label*    _type   = nullptr;

    cocos2d::EventListenerTouchOneByOne* _listener = nullptr;
};

#endif // SHATTERED_SPIRE_UI_CARD_VIEW_H
