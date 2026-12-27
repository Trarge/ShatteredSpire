#include "UI/BlockBadge.h"

#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    const float kShieldWidth  = 34.0f;
    const float kShieldHeight = 40.0f;
}

BlockBadge* BlockBadge::create()
{
    BlockBadge* badge = new (std::nothrow) BlockBadge();
    if (badge != nullptr && badge->init())
    {
        badge->autorelease();
        return badge;
    }
    CC_SAFE_DELETE(badge);
    return nullptr;
}

bool BlockBadge::init()
{
    if (!Node::init())
    {
        return false;
    }

    setContentSize(Size(kShieldWidth, kShieldHeight));

    _shape = DrawNode::create();
    addChild(_shape, 0);

    // 盾牌形状：上方平、下方收成尖角
    const Vec2 points[5] = {
        Vec2(-kShieldWidth * 0.5f,  kShieldHeight * 0.34f),
        Vec2( kShieldWidth * 0.5f,  kShieldHeight * 0.34f),
        Vec2( kShieldWidth * 0.5f, -kShieldHeight * 0.10f),
        Vec2( 0.0f,                -kShieldHeight * 0.50f),
        Vec2(-kShieldWidth * 0.5f, -kShieldHeight * 0.10f),
    };

    _shape->drawSolidPoly(points, 5, Color4F(Color3B(62, 118, 196)));
    _shape->drawPoly(points, 5, true, Color4F(Color3B(150, 198, 255)));

    _label = Theme::battleLabel("0", 18, true);
    _label->setColor(Color3B(255, 255, 255));
    _label->setPosition(Vec2(0.0f, 3.0f));
    addChild(_label, 1);

    setValue(0);
    return true;
}

void BlockBadge::setValue(int value)
{
    _value = value;

    if (value <= 0)
    {
        setVisible(false);
        return;
    }

    setVisible(true);
    _label->setString(std::to_string(value));

    // 三位数时字号小一点，保证塞得下
    _label->setScale(Theme::textScale * (value >= 100 ? 0.78f : (value >= 10 ? 0.9f : 1.0f)));
}
