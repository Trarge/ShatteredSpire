#include "UI/RelicBar.h"

#include "Relic/RelicDatabase.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    const float kIconSize = 30.0f;   // 图标边长
    const float kIconGap  = 36.0f;   // 图标间距
}

RelicBar* RelicBar::create()
{
    RelicBar* bar = new (std::nothrow) RelicBar();
    if (bar != nullptr && bar->init())
    {
        bar->autorelease();
        return bar;
    }
    CC_SAFE_DELETE(bar);
    return nullptr;
}

bool RelicBar::init()
{
    if (!Node::init())
    {
        return false;
    }

    _iconLayer = Node::create();
    addChild(_iconLayer);

    setVisible(false);
    return true;
}

void RelicBar::setRelics(const std::vector<RelicInstance>& relics)
{
    // 数量一样且 id 都一样就不重建，避免每帧刷新时闪烁
    bool same = (_relics.size() == relics.size());
    if (same)
    {
        for (std::size_t i = 0; i < relics.size(); ++i)
        {
            if (_relics[i].defId != relics[i].defId || _relics[i].counter != relics[i].counter)
            {
                same = false;
                break;
            }
        }
    }
    if (same)
    {
        return;
    }

    _relics = relics;
    rebuild();
}

void RelicBar::rebuild()
{
    if (_iconLayer == nullptr)
    {
        return;
    }

    _iconLayer->removeAllChildren();

    const int count = static_cast<int>(_relics.size());
    setVisible(count > 0);
    if (count == 0)
    {
        return;
    }

    const float half = kIconSize * 0.5f;

    for (int i = 0; i < count; ++i)
    {
        const float x = half + kIconGap * static_cast<float>(i);

        // 白色方块占位：之后换成遗物贴图
        auto icon = DrawNode::create();
        icon->setPosition(Vec2(x, half));
        icon->drawSolidRect(Vec2(-half, -half), Vec2(half, half),
                            Color4F(Color3B(236, 234, 228)));
        icon->drawRect(Vec2(-half, -half), Vec2(half, half),
                       Color4F(Color3B(120, 112, 96)));

        // 有计数（counter）的遗物在右下角标数字
        if (_relics[static_cast<std::size_t>(i)].counter > 0)
        {
            auto num = Label::createWithSystemFont(
                std::to_string(_relics[static_cast<std::size_t>(i)].counter),
                Theme::font(), 13);
            num->setColor(Color3B(40, 36, 30));
            num->setAnchorPoint(Vec2(1.0f, 0.0f));
            num->setPosition(Vec2(half - 2.0f, -half + 1.0f));
            icon->addChild(num);
        }

        _iconLayer->addChild(icon, i);
    }
}
