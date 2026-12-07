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
    void playHit();

    // 斩击特效：一道斜向红光 + 放射状火星
    void playSlash();

    // 命中判定（世界坐标）
    bool hitTest(const cocos2d::Vec2& worldPoint) const;

    cocos2d::Size bodySize() const { return cocos2d::Size(_width, _height); }

private:
    bool init(float width, float height);

    float _width  = 0.0f;
    float _height = 0.0f;

    cocos2d::LayerColor* _body  = nullptr;   // 占位图（以后换 Sprite）
    cocos2d::LayerColor* _flash = nullptr;   // 受击时的红光
};

#endif // SHATTERED_SPIRE_UI_CHARACTER_VIEW_H
