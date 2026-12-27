#include "UI/RelicBar.h"

#include <algorithm>

#include "Relic/RelicDatabase.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    const float kIconSize = 34.0f;   // 图标边长
    const float kIconGap  = 40.0f;   // 图标间距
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

    // 悬停：显示遗物名称和效果
    auto mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](EventMouse* event) {
        if (!isVisible() || !_onHover)
        {
            return;
        }

        const Vec2 p(event->getCursorX(), event->getCursorY());
        const int index = iconIndexAt(p);
        if (index == _hoverIndex)
        {
            return;
        }
        _hoverIndex = index;
        _tapped = -1;

        showEffect(index, p);
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);

    auto tap = EventListenerTouchOneByOne::create();
    tap->setSwallowTouches(true);
    tap->onTouchBegan = [this](Touch* touch, Event*) {
        if (!isVisible() || !_onHover) return false;
        const auto point = touch->getLocation();
        const int index = iconIndexAt(point);
        if (index < 0 && _tapped < 0) return false;
        _tapped = index == _tapped ? -1 : index;
        showEffect(_tapped, point);
        return index >= 0;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(tap, this);
    setVisible(false);
    return true;
}

void RelicBar::showEffect(int index, const Vec2& p)
{
    if (index < 0 || index >= static_cast<int>(_relics.size()))
    {
        _onHover("", "", p);
        return;
    }

    const RelicInstance& relic = _relics[static_cast<std::size_t>(index)];
    const RelicDef* def = RelicDatabase::instance().find(relic.defId);
    if (def != nullptr)
    {
        _onHover(def->name, def->description, p);
    }
    else
    {
        _onHover(relic.defId, "（没有找到遗物定义）", p);
    }
}

int RelicBar::iconIndexAt(const Vec2& worldPoint) const
{
    if (_relics.empty())
    {
        return -1;
    }

    const Vec2 local = convertToNodeSpace(worldPoint);
    if (local.y < -4.0f || local.y > kIconSize + 4.0f)
    {
        return -1;
    }

    for (std::size_t i = 0; i < _relics.size(); ++i)
    {
        const float left = kIconGap * static_cast<float>(i);
        if (local.x >= left - 3.0f && local.x <= left + kIconSize + 3.0f)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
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

    if (_onHover && (_hoverIndex >= 0 || _tapped >= 0)) showEffect(-1, Vec2::ZERO);
    _hoverIndex = _tapped = -1;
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
        const RelicInstance& relic = _relics[static_cast<std::size_t>(i)];
        const float x = half + kIconGap * static_cast<float>(i);

        auto slot = Node::create();
        slot->setPosition(Vec2(x, half));

        Sprite* sprite = Sprite::create("ui/relics/" + relic.defId + ".png");
        if (sprite != nullptr)
        {
            const Size texSize = sprite->getContentSize();
            const float maxSide = std::max(texSize.width, texSize.height);
            if (maxSide > 0.0f)
            {
                sprite->setScale(kIconSize / maxSide);
            }
            slot->addChild(sprite, 0);
        }
        else
        {
            // 找不到对应贴图时的兜底：保留浅色方块占位
            auto fallback = DrawNode::create();
            fallback->drawSolidRect(Vec2(-half, -half), Vec2(half, half),
                                    Color4F(Color3B(236, 234, 228)));
            fallback->drawRect(Vec2(-half, -half), Vec2(half, half),
                               Color4F(Color3B(120, 112, 96)));
            slot->addChild(fallback, 0);
        }

        // 有计数（counter）的遗物在右下角标数字
        if (relic.counter > 0)
        {
            auto num = Theme::label(
                std::to_string(relic.counter),
                Theme::font(), 14);
            if (sprite != nullptr)
            {
                num->setColor(Color3B(255, 245, 215));
                num->enableOutline(Color4B(0, 0, 0, 235), 4);
            }
            else
            {
                num->setColor(Color3B(40, 36, 30));
            }
            num->setAnchorPoint(Vec2(1.0f, 0.0f));
            num->setPosition(Vec2(half, -half));
            slot->addChild(num, 1);
        }

        _iconLayer->addChild(slot, i);
    }
}
