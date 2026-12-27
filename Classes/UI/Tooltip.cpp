#include "UI/Tooltip.h"

#include <algorithm>

#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    const float kPadding = 10.0f;
    const float kMaxWidth = 300.0f;
    const float kGap = 16.0f;   // 面板和鼠标之间留的间距
}

Tooltip* Tooltip::create()
{
    Tooltip* tip = new (std::nothrow) Tooltip();
    if (tip != nullptr && tip->init())
    {
        tip->autorelease();
        return tip;
    }
    CC_SAFE_DELETE(tip);
    return nullptr;
}

bool Tooltip::init()
{
    if (!Node::init())
    {
        return false;
    }

    _bg = LayerColor::create(Color4B(20, 18, 26, 238), 10.0f, 10.0f);
    addChild(_bg, 0);

    _border = DrawNode::create();
    addChild(_border, 1);

    _title = Theme::label("", Theme::font(), 18);
    _title->setColor(Theme::gold());
    _title->setAnchorPoint(Vec2(0.0f, 1.0f));
    addChild(_title, 2);

    _body = Theme::label("", Theme::font(), 15);
    _body->setColor(Theme::text());
    _body->setAnchorPoint(Vec2(0.0f, 1.0f));
    _body->setWidth(kMaxWidth / Theme::textScale);
    _body->setOverflow(Label::Overflow::RESIZE_HEIGHT);
    _body->setLineSpacing(4.0f / Theme::textScale);
    addChild(_body, 2);

    setVisible(false);
    return true;
}

void Tooltip::show(const std::string& title, const std::string& body,
                   const Vec2& anchor, const void* owner)
{
    _owner = owner;
    _title->setString(title);
    _body->setString(body);

    const Size titleSize = Theme::displayedSize(_title);
    const Size bodySize  = Theme::displayedSize(_body);

    const float width  = std::max(titleSize.width, bodySize.width) + kPadding * 2.0f;
    const float height = titleSize.height + bodySize.height + kPadding * 2.0f + 4.0f;

    _bg->setContentSize(Size(width, height));

    _border->clear();
    _border->drawRect(Vec2(0.0f, 0.0f), Vec2(width, height), Color4F(Color3B(120, 108, 78)));

    _title->setPosition(Vec2(kPadding, height - kPadding));
    _body->setPosition(Vec2(kPadding, height - kPadding - titleSize.height - 4.0f));

    // 默认放在鼠标右下方；靠边时翻到另一侧
    const auto origin = Director::getInstance()->getVisibleOrigin();
    const auto size   = Director::getInstance()->getVisibleSize();

    float x = anchor.x + kGap;
    float y = anchor.y + kGap;

    if (x + width > origin.x + size.width - 8.0f)
    {
        x = anchor.x - kGap - width;
    }
    if (y + height > origin.y + size.height - 8.0f)
    {
        y = anchor.y - kGap - height;
    }
    x = std::max(x, origin.x + 8.0f);
    y = std::max(y, origin.y + 8.0f);

    setPosition(getParent()->convertToNodeSpace(Vec2(x, y)));
    setVisible(true);
}

void Tooltip::hideFrom(const void* owner)
{
    if (_owner != owner)
    {
        return;   // 别的组件正在显示提示，不要抢
    }
    _owner = nullptr;
    setVisible(false);
}
