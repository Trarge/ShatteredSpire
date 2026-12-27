#ifndef SHATTERED_SPIRE_UI_CHARACTER_VIEW_H
#define SHATTERED_SPIRE_UI_CHARACTER_VIEW_H

#include "cocos2d.h"

/**
 * @brief 战斗中的角色/敌人模型。
 *
 * 现在没有美术资源，用一块白色占位图代替，等图片到位后
 * 只需要把 _body 换成 Sprite，外部代码（判定、受击、飘字）都不用改。
 *
 * 判定区域就是这块占位图的矩形（锚点在中心），
 * 攻击牌选目标时用的就是 hitTest()。
 */
class CharacterView : public cocos2d::Node
{
public:
    static CharacterView* create(float width, float height);

    // 受击反馈：泛红 + 抖动
    enum class Aura { Buff, Debuff, Heal };
    void playAura(Aura kind);
    void playHit();

    // 攻击前冲：dirX = +1 朝右、-1 朝左（前冲后自动回到原位）
    void playAttack(float dirX);

    // 斩击特效：一道斜向红光 + 放射状火星
    void playSlash();

    // 换成美术图：等比缩放塞进判定框，找不到图就保持白色占位
    void setBodyImage(const std::string& path);

    // 记录"原位"：受击/前冲结束后回到这里（不设则用当前坐标）
    void setHomePosition(const cocos2d::Vec2& pos);

    // 命中判定（世界坐标）
    bool hitTest(const cocos2d::Vec2& worldPoint) const;

    cocos2d::Size bodySize() const { return cocos2d::Size(_width, _height); }

private:
    bool init(float width, float height);

    float _width  = 0.0f;
    float _height = 0.0f;

    cocos2d::Vec2 _home;
    bool _hasHome = false;

    cocos2d::LayerColor* _body  = nullptr;   // 占位图（换图后隐藏）
    cocos2d::LayerColor* _flash = nullptr;   // 受击时的红光
    cocos2d::DrawNode*   _border = nullptr;  // 占位边框（换图后隐藏）
    cocos2d::Sprite*     _sprite = nullptr;  // 角色美术图
};

#endif // SHATTERED_SPIRE_UI_CHARACTER_VIEW_H
