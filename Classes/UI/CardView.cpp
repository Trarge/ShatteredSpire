#include "UI/CardView.h"

#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    // 卡牌描述里的 {0} {1} 占位符，按 effects 顺序替换成实际数值。
    // 升级后优先用 valueUpgraded。
    std::string fillDescription(const CardDef& def, bool upgraded)
    {
        std::string text = def.description;

        for (std::size_t i = 0; i < def.effects.size(); ++i)
        {
            const CardEffect& e = def.effects[i];
            const int value = (upgraded && e.valueUpgraded >= 0) ? e.valueUpgraded : e.value;

            const std::string token = "{" + std::to_string(i) + "}";
            const std::size_t pos = text.find(token);
            if (pos != std::string::npos)
            {
                text.replace(pos, token.size(), std::to_string(value));
            }
        }
        return text;
    }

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
    setAnchorPoint(Vec2(0.0f, 0.0f));

    _bg = DrawNode::create();
    addChild(_bg, 0);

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

    _desc = Label::createWithSystemFont("", Theme::font(), 13);
    _desc->setColor(Theme::text());
    _desc->setAnchorPoint(Vec2(0.5f, 1.0f));
    _desc->setPosition(Vec2(kWidth * 0.5f, kHeight - 56));
    _desc->setWidth(kWidth - 16);
    _desc->setOverflow(Label::Overflow::RESIZE_HEIGHT);
    addChild(_desc, 2);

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
        const Vec2 local = convertToNodeSpace(touch->getLocation());
        if (local.x < 0 || local.y < 0 || local.x > kWidth || local.y > kHeight)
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
    _desc->setString(fillDescription(_def, _inst.upgraded));
    _type->setString(labelOfType(_def.type));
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

void CardView::setHomePosition(const Vec2& pos)
{
    _home = pos;
    if (!_selected)
    {
        setPosition(pos);
    }
}

void CardView::setSelected(bool selected)
{
    _selected = selected;
    setPosition(_home + Vec2(0, selected ? 20.0f : 0.0f));
    redraw();
}

void CardView::setPlayable(bool playable)
{
    _playable = playable;
    const GLubyte opacity = playable ? 255 : 130;
    _name->setOpacity(opacity);
    _desc->setOpacity(opacity);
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
