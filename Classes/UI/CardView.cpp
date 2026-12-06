#include "UI/CardView.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    Color3B colorOfType(CardType type)
    {
        switch (type)
        {
        case CardType::ATTACK: return Color3B(122, 48, 48);
        case CardType::SKILL:  return Color3B(44, 78, 118);
        case CardType::POWER:  return Color3B(88, 58, 128);
        default:               return Color3B(70, 70, 74);
        }
    }

    const char* labelOfType(CardType type)
    {
        switch (type)
        {
        case CardType::ATTACK: return "攻击";
        case CardType::SKILL:  return "技能";
        case CardType::POWER:  return "能力";
        case CardType::STATUS: return "状态";
        default:               return "诅咒";
        }
    }
}

CardView* CardView::create(const CardInstance& inst,
                           const CardDef& def,
                           const std::function<void()>& onCard)
{
    CardView* view = new (std::nothrow) CardView();
    if (view != nullptr && view->init(inst, def, onCard))
    {
        view->autorelease();
        return view;
    }
    CC_SAFE_DELETE(view);
    return nullptr;
}

bool CardView::init(const CardInstance& inst,
                    const CardDef& def,
                    const std::function<void()>& onCard)
{
    if (!Node::init())
    {
        return false;
    }

    _inst   = inst;
    _def    = def;
    _onCard = onCard;

    setContentSize(Size(kWidth, kHeight));
    // 锚点放在底边中点：扇形排列时绕牌底旋转，看起来才自然
    setAnchorPoint(Vec2(0.5f, 0.0f));
    // 让 setOpacity 能作用到牌面上的所有子节点（抽牌时靠它做隐身等待）
    setCascadeOpacityEnabled(true);

    // 选中时的光晕：放在卡牌底下，比牌大一圈，靠透明度呼吸
    _glow = LayerColor::create(Color4B(Theme::gold()), kWidth + 8, kHeight + 8);
    _glow->setPosition(Vec2(-4, -4));
    _glow->setVisible(false);
    addChild(_glow, -1);

    _bg = DrawNode::create();
    addChild(_bg, 0);

    // 能量不足时的红色覆盖层（平时全透明）
    _flash = LayerColor::create(Color4B(220, 60, 60, 255), kWidth, kHeight);
    _flash->setOpacity(0);
    addChild(_flash, 10);

    _cost = Label::createWithSystemFont("", Theme::font(), 20);
    _cost->setColor(Theme::energy());
    _cost->setPosition(Vec2(18, kHeight - 18));
    addChild(_cost, 2);

    _name = Label::createWithSystemFont("", Theme::font(), 18);
    _name->setColor(Theme::text());
    _name->setPosition(Vec2(kWidth * 0.5f + 8, kHeight - 26));
    _name->setWidth(kWidth - 44);
    _name->setOverflow(Label::Overflow::RESIZE_HEIGHT);
    addChild(_name, 2);

    _descLayer = Node::create();
    _descLayer->setAnchorPoint(Vec2(0.0f, 1.0f));
    _descLayer->setPosition(Vec2(8.0f, kHeight - 56.0f));
    _descLayer->setCascadeOpacityEnabled(true);
    addChild(_descLayer, 2);

    _type = Label::createWithSystemFont("", Theme::font(), 12);
    _type->setColor(Theme::dim());
    _type->setPosition(Vec2(kWidth * 0.5f, 14));
    addChild(_type, 2);

    refreshText();
    redraw();

    // 点击：只有落在卡牌矩形内才响应，并吞掉事件，
    // 这样叠在一起的牌只会触发最上面那张。
    auto listener = EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [this](Touch* touch, Event*) {
        if (!hitTest(touch->getLocation()))
        {
            return false;
        }
        if (_onCard)
        {
            _onCard();
        }
        return true;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
    _listener = listener;

    return true;
}

void CardView::refreshText()
{
    const int cost = (_inst.upgraded && _def.costUpgraded >= 0) ? _def.costUpgraded : _def.cost;

    _cost->setString(std::to_string(cost));
    _name->setString(_def.name + (_inst.upgraded ? "+" : ""));
    _type->setString(labelOfType(_def.type));
    rebuildDescription();
}

void CardView::rebuildDescription()
{
    if (_descLayer == nullptr)
    {
        return;
    }

    _descLayer->removeAllChildren();

    const float maxWidth   = kWidth - 16.0f;
    const float lineHeight = 16.0f;

    float cursorX = 0.0f;
    float cursorY = 0.0f;

    auto addLabel = [&](const std::string& text, const Color3B& color) {
        if (text.empty())
        {
            return;
        }

        auto label = Label::createWithSystemFont(text, Theme::font(), 13);
        label->setColor(color);
        label->setAnchorPoint(Vec2(0.0f, 1.0f));

        const Size size = label->getContentSize();
        if (cursorX > 0.0f && cursorX + size.width > maxWidth)
        {
            cursorX = 0.0f;
            cursorY += lineHeight;
        }

        label->setPosition(Vec2(cursorX, -cursorY));
        _descLayer->addChild(label);

        cursorX += size.width;
    };

    const std::string& text = _def.description;
    std::size_t pos = 0;

    while (pos < text.size())
    {
        const std::size_t open = text.find('{', pos);
        if (open == std::string::npos)
        {
            addLabel(text.substr(pos), Theme::text());
            break;
        }

        if (open > pos)
        {
            addLabel(text.substr(pos, open - pos), Theme::text());
        }

        const std::size_t close = text.find('}', open);
        if (close == std::string::npos)
        {
            addLabel(text.substr(open), Theme::text());
            break;
        }

        const int index = std::atoi(text.substr(open + 1, close - open - 1).c_str());
        if (index >= 0 && index < static_cast<int>(_def.effects.size()))
        {
            const CardEffect& e = _def.effects[static_cast<std::size_t>(index)];
            const int base = (_inst.upgraded && e.valueUpgraded >= 0) ? e.valueUpgraded : e.value;

            int shown = base;
            if (e.type == EffectType::DAMAGE && _damageResolver)
            {
                shown = _damageResolver(base);
            }

            Color3B color = Theme::text();
            if (shown > base)
            {
                color = Color3B(118, 218, 138);   // 变高：绿色
            }
            else if (shown < base)
            {
                color = Color3B(232, 108, 108);   // 变低：红色
            }

            addLabel(std::to_string(shown), color);
        }

        pos = close + 1;
    }
}

void CardView::setDamageResolver(const std::function<int(int)>& resolver)
{
    _damageResolver = resolver;
    refreshText();
}

void CardView::redraw()
{
    if (_bg == nullptr)
    {
        return;
    }

    _bg->clear();

    const Color3B base = colorOfType(_def.type);
    const Color3B border = _selected ? Theme::gold() : Color3B(110, 106, 118);

    _bg->drawSolidRect(Vec2(0, 0), Vec2(kWidth, kHeight), Color4F(base));

    // 选中时描一圈金色，比单纯位移更醒目
    const float t = _selected ? 3.0f : 1.5f;
    _bg->drawRect(Vec2(0, 0), Vec2(kWidth, kHeight), Color4F(border));
    _bg->drawRect(Vec2(t, t), Vec2(kWidth - t, kHeight - t), Color4F(border));

    // 费用底圆
    _bg->drawSolidCircle(Vec2(18, kHeight - 18), 15.0f, 0.0f, 24, Color4F(Theme::panel()));
}

void CardView::setHomePosition(const Vec2& pos, bool animate)
{
    _home = pos;

    if (animate)
    {
        applyTransform();
    }
    else if (!_selected && !_hovered && !_preview)
    {
        setPosition(pos);
    }
}

void CardView::setPreview(bool preview)
{
    if (_preview == preview)
    {
        return;
    }
    _preview = preview;
    applyTransform();
}

bool CardView::hitTest(const Vec2& worldPoint) const
{
    // convertToNodeSpace 得到的坐标原点始终是「内容左下角」，
    // 与锚点无关（锚点只影响节点摆在哪里）。
    // 所以范围是 [0, 宽] × [0, 高]，不能写成 [-宽/2, 宽/2]。
    const Vec2 local = convertToNodeSpace(worldPoint);
    return local.x >= 0.0f && local.x <= kWidth &&
           local.y >= 0.0f && local.y <= kHeight;
}

void CardView::setSelected(bool selected)
{
    if (_selected == selected)
    {
        return;
    }
    _selected = selected;
    redraw();
    applyTransform();

    // 选中：金色光晕呼吸（0.7 秒一个来回）
    if (_glow != nullptr)
    {
        _glow->stopAllActions();
        _glow->setVisible(selected);
        if (selected)
        {
            _glow->setOpacity(150);
            _glow->runAction(RepeatForever::create(Sequence::create(
                FadeTo::create(0.7f, 60),
                FadeTo::create(0.7f, 220),
                nullptr)));
        }
    }
}

void CardView::setHovered(bool hovered)
{
    if (_hovered == hovered)
    {
        return;
    }
    _hovered = hovered;
    applyTransform();
}

void CardView::applyTransform()
{
    // 预览态：整张牌摆到战斗区域上方，放大并摆正
    if (_preview)
    {
        stopAllActions();
        runAction(Spawn::create(
            MoveTo::create(0.15f, _home),
            ScaleTo::create(0.15f, 1.12f),
            RotateTo::create(0.15f, 0.0f),
            nullptr));
        return;
    }

    // 手牌平时只露出一部分；悬停或选中时整张牌升到屏幕内
    const float revealY = 6.0f;

    float targetY = _home.y;
    if (_selected)
    {
        targetY = std::max(targetY + 20.0f, revealY + 10.0f);
    }
    if (_hovered)
    {
        targetY = std::max(targetY + 14.0f, revealY + 4.0f);
    }

    const float targetScale = _hovered ? 1.05f : 1.0f;

    // 入场延迟只对「刚抽到的牌」生效，用一次就清掉
    const float delay = _enterDelay;
    _enterDelay = 0.0f;

    const float duration = 0.26f;

    stopAllActions();
    auto move = Spawn::create(
        EaseOut::create(MoveTo::create(duration, Vec2(_home.x, targetY)), 1.8f),
        ScaleTo::create(duration, targetScale),
        nullptr);

    if (delay > 0.0f)
    {
        // 新抽的牌：先隐身等着，轮到自己时淡入并飞向手牌，
        // 这样才是一张一张出现，而不是五张一起堆在抽牌堆上。
        setOpacity(0);
        runAction(Sequence::create(
            DelayTime::create(delay),
            Spawn::create(FadeIn::create(0.10f), move, nullptr),
            nullptr));
    }
    else
    {
        setOpacity(255);
        runAction(move);
    }
}

void CardView::setPlayable(bool playable)
{
    _playable = playable;
    const GLubyte opacity = playable ? 255 : 130;
    _name->setOpacity(opacity);
    _descLayer->setOpacity(opacity);
    _type->setOpacity(opacity);
    _cost->setOpacity(opacity);
    _bg->setOpacity(playable ? 255 : 190);
}

void CardView::setTouchEnabled(bool enabled)
{
    if (_listener != nullptr)
    {
        _listener->setEnabled(enabled);
    }
}

void CardView::playInsufficientFeedback()
{
    // 红光一闪
    if (_flash != nullptr)
    {
        _flash->stopAllActions();
        _flash->setOpacity(0);
        _flash->runAction(Sequence::create(
            FadeTo::create(0.06f, 130),
            FadeTo::create(0.30f, 0),
            nullptr));
    }

    // 左右抖动：净位移为零，抖完回原位
    stopAllActions();
    const Vec2 base = getPosition();
    runAction(Sequence::create(
        MoveTo::create(0.04f, base + Vec2(8.0f, 0.0f)),
        MoveTo::create(0.06f, base + Vec2(-8.0f, 0.0f)),
        MoveTo::create(0.06f, base + Vec2(6.0f, 0.0f)),
        MoveTo::create(0.06f, base + Vec2(-4.0f, 0.0f)),
        MoveTo::create(0.04f, base),
        nullptr));
}
