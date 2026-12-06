#include "UI/PileView.h"

#include "UI/Theme.h"

USING_NS_CC;

PileView* PileView::create(const std::string& name,
                           const Color3B& tint,
                           const std::function<void()>& onClick)
{
    PileView* view = new (std::nothrow) PileView();
    if (view != nullptr && view->init(name, tint, onClick))
    {
        view->autorelease();
        return view;
    }
    CC_SAFE_DELETE(view);
    return nullptr;
}

bool PileView::init(const std::string& name,
                    const Color3B& tint,
                    const std::function<void()>& onClick)
{
    if (!Node::init())
    {
        return false;
    }

    _name    = name;
    _tint    = tint;
    _onClick = onClick;

    setContentSize(Size(kWidth, kHeight));
    setAnchorPoint(Vec2(0.0f, 0.0f));

    _art = DrawNode::create();
    addChild(_art, 0);

    _countLabel = Label::createWithSystemFont("0", Theme::font(), 24);
    _countLabel->setColor(Theme::text());
    _countLabel->setPosition(Vec2(kWidth * 0.5f, 72));
    addChild(_countLabel, 2);

    _nameLabel = Label::createWithSystemFont(name, Theme::font(), 14);
    _nameLabel->setColor(Theme::dim());
    _nameLabel->setPosition(Vec2(kWidth * 0.5f, 14));
    addChild(_nameLabel, 2);

    redraw();

    auto listener = EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [this](Touch* touch, Event*) {
        const Vec2 local = convertToNodeSpace(touch->getLocation());
        if (local.x < 0 || local.y < 0 || local.x > kWidth || local.y > kHeight)
        {
            return false;
        }
        if (_onClick)
        {
            _onClick();
        }
        return true;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
    _listener = listener;

    return true;
}

void PileView::setCount(int count)
{
    _count = count;
    _countLabel->setString(std::to_string(count));
    redraw();
}

void PileView::setTouchEnabled(bool enabled)
{
    if (_listener != nullptr)
    {
        _listener->setEnabled(enabled);
    }
}

void PileView::redraw()
{
    if (_art == nullptr)
    {
        return;
    }

    _art->clear();

    // 空牌堆画一个虚线感的空框，避免"看起来还能点"
    if (_count <= 0)
    {
        _art->drawRect(Vec2(8, 34), Vec2(kWidth - 8, kHeight - 6), Color4F(Theme::dim()));
        return;
    }

    // 三张错位的牌背，做出"一叠"的感觉
    const Vec2 offsets[3] = { Vec2(8, 34), Vec2(4, 40), Vec2(0, 46) };
    for (int i = 0; i < 3; ++i)
    {
        const Vec2 base = offsets[i];
        _art->drawSolidRect(base, base + Vec2(kWidth - 16, 88), Color4F(_tint));
        _art->drawRect(base, base + Vec2(kWidth - 16, 88), Color4F(Theme::dim()));
    }

    // 最上面那张加个内框，看起来像牌背花纹
    const Vec2 top = offsets[2];
    _art->drawRect(top + Vec2(6, 6), top + Vec2(kWidth - 22, 82), Color4F(Theme::dim()));
}
