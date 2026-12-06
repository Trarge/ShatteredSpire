#include "UI/StatusBar.h"

#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    const float kItemWidth  = 40.0f;
    const float kItemHeight = 22.0f;
    const float kItemGap    = 44.0f;
}

StatusBar* StatusBar::create()
{
    StatusBar* bar = new (std::nothrow) StatusBar();
    if (bar != nullptr && bar->init())
    {
        bar->autorelease();
        return bar;
    }
    CC_SAFE_DELETE(bar);
    return nullptr;
}

bool StatusBar::init()
{
    if (!Node::init())
    {
        return false;
    }

    setContentSize(Size(0.0f, kItemHeight));
    return true;
}

void StatusBar::setStatuses(const std::vector<StatusEntry>& entries)
{
    removeAllChildren();
    _items.clear();

    // 只保留层数大于 0 的
    std::vector<StatusEntry> visible;
    for (const auto& entry : entries)
    {
        if (entry.stacks > 0)
        {
            visible.push_back(entry);
        }
    }

    const int count = static_cast<int>(visible.size());
    const float totalWidth = kItemGap * static_cast<float>(count - 1);

    for (int i = 0; i < count; ++i)
    {
        const StatusEntry& entry = visible[static_cast<std::size_t>(i)];

        auto item = Node::create();
        item->setPosition(Vec2(-totalWidth * 0.5f + kItemGap * i, 0.0f));

        auto bg = DrawNode::create();
        bg->drawSolidRect(Vec2(-kItemWidth * 0.5f, -kItemHeight * 0.5f),
                          Vec2(kItemWidth * 0.5f, kItemHeight * 0.5f),
                          Color4F(entry.color, 0.85f));
        bg->drawRect(Vec2(-kItemWidth * 0.5f, -kItemHeight * 0.5f),
                     Vec2(kItemWidth * 0.5f, kItemHeight * 0.5f),
                     Color4F(Color3B(230, 226, 216)));
        item->addChild(bg, 0);

        auto label = Label::createWithSystemFont(
            StringUtils::format("%s%d", entry.name.c_str(), entry.stacks),
            Theme::font(), 14);
        label->setColor(Color3B(255, 255, 255));
        label->setPosition(Vec2(0.0f, 0.0f));
        item->addChild(label, 1);

        addChild(item, i);
        _items.push_back(item);
    }
}
