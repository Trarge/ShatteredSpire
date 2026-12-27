#include "UI/CharacterView.h"

#include <algorithm>
#include <cmath>

#include "UI/Theme.h"

USING_NS_CC;

CharacterView* CharacterView::create(float width, float height)
{
    CharacterView* view = new (std::nothrow) CharacterView();
    if (view != nullptr && view->init(width, height))
    {
        view->autorelease();
        return view;
    }
    CC_SAFE_DELETE(view);
    return nullptr;
}

bool CharacterView::init(float width, float height)
{
    if (!Node::init())
    {
        return false;
    }

    _width  = width;
    _height = height;

    setContentSize(Size(width, height));
    setAnchorPoint(Vec2(0.5f, 0.5f));

    // 占位图：一块浅色矩形 + 描边（有美术图后会被 setBodyImage 隐藏）
    // 注意：子节点坐标以「节点左下角」为原点（与锚点无关），
    // 锚点已经负责把节点摆到中心，这里直接铺满即可，不要再减半个宽高。
    _body = LayerColor::create(Color4B(232, 232, 236, 255), width, height);
    _body->setPosition(Vec2(0.0f, 0.0f));
    addChild(_body, 0);

    _border = DrawNode::create();
    _border->drawRect(Vec2(0.0f, 0.0f), Vec2(width, height),
                      Color4F(Color3B(120, 116, 128)));
    addChild(_border, 1);

    // 受击红光（平时透明）
    _flash = LayerColor::create(Color4B(220, 60, 60, 255), width, height);
    _flash->setPosition(Vec2(0.0f, 0.0f));
    _flash->setOpacity(0);
    addChild(_flash, 2);

    return true;
}

bool CharacterView::hitTest(const Vec2& worldPoint) const
{
    // 和 CardView 一样：convertToNodeSpace 的原点是内容左下角，
    // 与锚点无关，所以范围是 [0, 宽] × [0, 高]。
    const Vec2 local = convertToNodeSpace(worldPoint);
    return local.x >= 0.0f && local.x <= _width &&
           local.y >= 0.0f && local.y <= _height;
}

void CharacterView::setBodyImage(const std::string& path)
{
    Sprite* sprite = Sprite::create(path);
    if (sprite == nullptr)
    {
        return;   // 没有图就继续用占位方块
    }

    if (_sprite != nullptr)
    {
        _sprite->removeFromParent();
        _sprite = nullptr;
    }

    // 等比缩放，完整塞进判定框（contain），居中摆放
    const Size size = sprite->getContentSize();
    if (size.width > 0.0f && size.height > 0.0f)
    {
        const float scale = std::min(_width / size.width, _height / size.height);
        sprite->setScale(scale);
    }
    sprite->setPosition(Vec2(_width * 0.5f, _height * 0.5f));
    addChild(sprite, 1);

    _sprite = sprite;

    if (_body != nullptr)   _body->setVisible(false);
    if (_border != nullptr) _border->setVisible(false);
}

void CharacterView::setHomePosition(const Vec2& pos)
{
    _home = pos;
    _hasHome = true;
}

void CharacterView::playAttack(float dirX)
{
    const Vec2 home = _hasHome ? _home : getPosition();

    stopAllActions();
    setPosition(home);

    // 前冲 -> 回位；前冲用 EaseOut（起步快），回位用 EaseIn
    runAction(Sequence::create(
        EaseOut::create(MoveTo::create(0.10f, home + Vec2(dirX * 46.0f, 6.0f)), 2.0f),
        EaseIn::create(MoveTo::create(0.14f, home), 2.0f),
        nullptr));
}

void CharacterView::playHit()
{
    playSlash();   // 先来一道斩击，再做闪红和抖动

    if (_flash != nullptr)
    {
        _flash->stopAllActions();
        _flash->setOpacity(0);
        _flash->runAction(Sequence::create(
            FadeTo::create(0.06f, 180),
            FadeTo::create(0.40f, 0),
            nullptr));
    }

    stopAllActions();
    const Vec2 base = _hasHome ? _home : getPosition();
    setPosition(base);
    runAction(Sequence::create(
        MoveTo::create(0.05f, base + Vec2(14.0f, 0.0f)),
        MoveTo::create(0.07f, base + Vec2(-12.0f, 0.0f)),
        MoveTo::create(0.07f, base + Vec2(8.0f, 0.0f)),
        MoveTo::create(0.05f, base + Vec2(-4.0f, 0.0f)),
        MoveTo::create(0.05f, base),
        nullptr));
}

void CharacterView::playSlash()
{
    const float cx = _width * 0.5f;
    const float cy = _height * 0.5f;

    auto effect = Node::create();
    effect->setPosition(Vec2(cx, cy));
    addChild(effect, 6);

    // 斜向斩击：红色外光 + 白色内芯
    auto slash = Node::create();
    slash->setRotation(-26.0f);

    auto glow = DrawNode::create();
    glow->drawSolidRect(Vec2(-88.0f, -10.0f), Vec2(88.0f, 10.0f),
                        Color4F(Color3B(226, 46, 46), 0.55f));
    slash->addChild(glow, 0);

    auto core = DrawNode::create();
    core->drawSolidRect(Vec2(-82.0f, -3.0f), Vec2(82.0f, 3.0f),
                        Color4F(Color3B(255, 244, 236), 0.95f));
    slash->addChild(core, 1);

    slash->setScale(0.45f);
    slash->setOpacity(0);
    effect->addChild(slash, 1);

    // 放射状火星
    auto burst = DrawNode::create();
    for (int i = 0; i < 8; ++i)
    {
        const float angle = (3.14159265f * 2.0f / 8.0f) * static_cast<float>(i) + 0.35f;
        const float len = (i % 2 == 0) ? 46.0f : 28.0f;
        burst->drawSegment(Vec2(0.0f, 0.0f),
                           Vec2(std::cos(angle) * len, std::sin(angle) * len),
                           2.0f,
                           Color4F(Color3B(255, 196, 96), 0.9f));
    }
    burst->setScale(0.4f);
    burst->setOpacity(0);
    effect->addChild(burst, 0);

    // 展开 -> 淡出
    effect->runAction(Sequence::create(
        Spawn::create(
            ScaleTo::create(0.10f, 1.0f),
            FadeIn::create(0.05f),
            nullptr),
        Spawn::create(
            ScaleTo::create(0.20f, 1.18f),
            FadeOut::create(0.20f),
            nullptr),
        RemoveSelf::create(),
        nullptr));

    slash->runAction(Spawn::create(ScaleTo::create(0.10f, 1.0f), nullptr));
    burst->runAction(Spawn::create(ScaleTo::create(0.10f, 1.0f), nullptr));
}

void CharacterView::playAura(Aura kind)
{
    const bool down = kind == Aura::Debuff;
    const bool heal = kind == Aura::Heal;
    const Color4F color = heal ? Color4F(.35f, 1, .62f, 1)
        : down ? Color4F(.82f, .44f, 1, 1) : Color4F(1, .83f, .29f, 1);
    for (int i = 0; i < 7; ++i)
    {
        auto mark = DrawNode::create();
        const float r = 4.f + (i * 5 % 3);
        const float dir = down ? -1.f : 1.f;
        if (heal)
        {
            mark->drawSolidRect(Vec2(-r,-2), Vec2(r,2), color);
            mark->drawSolidRect(Vec2(-2,-r), Vec2(2,r), color);
        }
        else
        {
            for (int side : {-1, 1})
                mark->drawSegment(Vec2(side*r, -dir*r*.5f), Vec2(0, dir*r*.5f), 1.8f, color);
        }
        mark->setPosition(_width * (.11f + .13f*i), _height * ((down ? .73f : .16f) + .06f*(i%3)));
        addChild(mark, 30);
        mark->setOpacity(0);
        mark->runAction(Sequence::create(DelayTime::create(.035f * (i*3%7)),
            Spawn::create(MoveBy::create(.54f, Vec2(0, dir*_height*.55f)),
                Sequence::create(FadeIn::create(.08f), DelayTime::create(.20f), FadeOut::create(.26f), nullptr),
                nullptr), RemoveSelf::create(), nullptr));
    }
}
