#include "UI/CardView.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    // 按 UTF-8 拆成单个字符，中文一个字一个元素，用于逐字换行
    std::vector<std::string> splitUtf8(const std::string& text)
    {
        std::vector<std::string> out;
        std::size_t i = 0;
        while (i < text.size())
        {
            const unsigned char c = static_cast<unsigned char>(text[i]);
            std::size_t len = 1;
            if ((c & 0xE0) == 0xC0)      len = 2;
            else if ((c & 0xF0) == 0xE0) len = 3;
            else if ((c & 0xF8) == 0xF0) len = 4;
            if (i + len > text.size())   len = 1;

            out.push_back(text.substr(i, len));
            i += len;
        }
        return out;
    }

    // 估算字符宽度：中文按字号算，数字/字母按 7px
    float charWidth(const std::string& ch)
    {
        return (ch.size() >= 3) ? 13.0f : 7.0f;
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

    _cost = Theme::battleLabel("", 20, true);
    _cost->setColor(Theme::energy());
    _cost->setPosition(Vec2(18, kHeight - 18));
    addChild(_cost, 2);

    _name = Theme::battleLabel("", 18, true);
    _name->setColor(inst.upgraded ? Color3B(174, 255, 192) : Color3B(255, 243, 208));
    _name->setPosition(Vec2(kWidth * 0.5f + 14, kHeight - 22));
    _name->enableShadow(Color4B(0, 0, 0, 180), Size(1, -1), 0);
    addChild(_name, 2);

    _descLayer = Node::create();
    _descLayer->setAnchorPoint(Vec2(0.0f, 1.0f));
    _descLayer->setPosition(Vec2(8.0f, kHeight - 56.0f));
    _descLayer->setCascadeOpacityEnabled(true);
    addChild(_descLayer, 2);

    _type = Theme::battleLabel("", 12);
    _type->setColor(Theme::dim());
    _type->setPosition(Vec2(kWidth * 0.5f, 14));
    addChild(_type, 2);

    buildKeywords();

    // 有关键字标签时，描述区下移一行
    if (_hasKeywordTags)
    {
        _descLayer->setPosition(Vec2(8.0f, kHeight - 78.0f));
    }

    // 不可打出的牌：整张压一层暗色
    if (_def.hasKeyword(CardKeyword::UNPLAYABLE, _inst.upgraded))
    {
        _unplayableShade = LayerColor::create(Color4B(0, 0, 0, 110), kWidth, kHeight);
        addChild(_unplayableShade, 8);
    }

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

void CardView::buildKeywords()
{
    // 卡牌关键字：卡面底部的小标签（消耗 / 虚无 / 不可打出）
    // XCOST 已经用费用显示成 "X"，这里不再重复
    struct KeywordTag
    {
        CardKeyword keyword;
        const char* text;
        Color3B fg;
        Color3B bg;
    };

    const KeywordTag tags[] = {
        { CardKeyword::EXHAUST,    "消耗",     Color3B(255, 196, 120), Color3B(88, 52, 20) },
        { CardKeyword::INNATE,     "固有",     Color3B(158, 236, 199), Color3B(25, 72, 58) },
        { CardKeyword::ETHEREAL,   "虚无",     Color3B(170, 210, 255), Color3B(28, 52, 88) },
        { CardKeyword::UNPLAYABLE, "不可打出", Color3B(255, 150, 150), Color3B(80, 20, 20) },
    };

    struct Built
    {
        Label* label;
        float width;
        Color3B bg;
    };

    std::vector<Built> built;
    float totalWidth = 0.0f;

    for (const auto& tag : tags)
    {
        if (!_def.hasKeyword(tag.keyword, _inst.upgraded))
        {
            continue;
        }

        auto label = Theme::battleLabel(tag.text, 11);
        label->setColor(tag.fg);

        const float w = label->getContentSize().width * label->getScaleX() + 8.0f;
        built.push_back({ label, w, tag.bg });
        totalWidth += w + 4.0f;
    }

    if (built.empty())
    {
        return;
    }

    _hasKeywordTags = true;
    totalWidth -= 4.0f;   // 去掉最后一个间隙

    _keywordLayer = Node::create();
    _keywordLayer->setPosition(Vec2(kWidth * 0.5f, kHeight - 62.0f));
    addChild(_keywordLayer, 9);   // 在不可打出的阴影之上，标签保持醒目

    float x = -totalWidth * 0.5f;
    for (const auto& item : built)
    {
        auto bg = LayerColor::create(Color4B(item.bg, 220), item.width, 16.0f);
        bg->setPosition(Vec2(x, -8.0f));
        _keywordLayer->addChild(bg, 0);

        item.label->setAnchorPoint(Vec2(0.5f, 0.5f));
        item.label->setPosition(Vec2(x + item.width * 0.5f, 0.0f));
        _keywordLayer->addChild(item.label, 1);

        x += item.width + 4.0f;
    }
}

void CardView::refreshText()
{
    const int cost = _def.effectiveCost(_inst);

    // X 费牌（旋风斩等）：费用位显示 X，不能显示 -1
    if (_def.hasKeyword(CardKeyword::XCOST, _inst.upgraded) || cost < 0)
    {
        _cost->setString("X");
    }
    else
    {
        _cost->setString(std::to_string(cost));
    }
    _name->setString(_def.name + (_inst.upgraded ? "+" : ""));
    // Fit the complete title, including the upgrade mark, beside the cost.
    const float titleWidth = _name->getContentSize().width;
    _name->setScale(titleWidth * Theme::textScale > 78.f ? 78.f / titleWidth : Theme::textScale);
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
    const int   maxLines   = _hasKeywordTags ? 4 : 5;

    float lineX = 0.0f;     // 本行已经排到的 x
    int   line  = 0;        // 当前行号
    bool  truncated = false;

    // 把一段同色文字逐字排进当前行；放不下就换行，超过行数就截断
    auto addRun = [&](const std::string& text, const Color3B& color) {
        if (text.empty() || truncated)
        {
            return;
        }

        std::string buffer;
        float bufferWidth = 0.0f;

        auto flush = [&]() {
            if (buffer.empty() || line >= maxLines)
            {
                return;
            }
            auto label = Theme::battleLabel(buffer, 13);
            label->setColor(color);
            label->setAnchorPoint(Vec2(0.0f, 1.0f));
            label->setPosition(Vec2(lineX, -line * lineHeight));
            _descLayer->addChild(label);

            lineX += label->getContentSize().width * label->getScaleX();
            buffer.clear();
            bufferWidth = 0.0f;
        };

        for (const auto& ch : splitUtf8(text))
        {
            const float w = charWidth(ch);

            if (lineX + bufferWidth + w > maxWidth)
            {
                flush();
                lineX = 0.0f;
                ++line;
                if (line >= maxLines)
                {
                    truncated = true;
                    return;
                }
            }

            buffer += ch;
            bufferWidth += w;
        }

        flush();
    };

    std::string text = _def.description;
    const bool targeted = _def.target == TargetType::SINGLE_ENEMY;
    if (targeted)
    {
        for (std::size_t i = 0; i < _def.effects.size(); ++i)
        {
            if (_def.effects[i].type != EffectType::DAMAGE) continue;
            const std::string token = "{" + std::to_string(i) + "}";
            const std::string phrase = "造成 " + token + " 点伤害";
            const auto start = text.find(phrase);
            if (start != std::string::npos) text.replace(start, phrase.size(), "基础伤害 " + token);
        }
    }
    std::size_t pos = 0;

    while (pos < text.size() && !truncated)
    {
        const std::size_t open = text.find('{', pos);
        if (open == std::string::npos)
        {
            addRun(text.substr(pos), Theme::text());
            break;
        }

        if (open > pos)
        {
            addRun(text.substr(pos, open - pos), Theme::text());
        }

        const std::size_t close = text.find('}', open);
        if (close == std::string::npos)
        {
            addRun(text.substr(open), Theme::text());
            break;
        }

        const int index = std::atoi(text.substr(open + 1, close - open - 1).c_str());
        if (index >= 0 && index < static_cast<int>(_def.effects.size()))
        {
            const CardEffect& e = _def.effects[static_cast<std::size_t>(index)];
            int base = (_inst.upgraded && e.valueUpgraded != -1) ? e.valueUpgraded : e.value;
            if (e.type == EffectType::DAMAGE && e.valueFrom == "CARD_BATTLE_BONUS")
                base += _inst.battleDamageModifier;

            // TRANSFORM 的 value 是"变化量"（失血 -2、降力量 -2），卡面写的是数量，取绝对值
            if (e.type == EffectType::TRANSFORM)
            {
                base = std::abs(base);
            }

            int shown = base;
            if (!targeted && e.type == EffectType::DAMAGE && _damageResolver)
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

            addRun(std::to_string(shown), color);
        }
        else if (!_def.effects.empty() && _def.effects.front().type == EffectType::DAMAGE)
        {
            // 有些牌用 {1} 表示"次数"（如 猛击、回旋剑），但 effects 里只有一条带 times 的伤害
            const auto& damage = _def.effects.front();
            const int hits = _inst.upgraded && damage.timesUpgraded >= 0
                ? damage.timesUpgraded : std::max(1, damage.times);
            addRun(std::to_string(hits), Theme::text());
        }

        pos = close + 1;
    }

    // 被截断时补一个省略号
    if (truncated && line < maxLines)
    {
        auto dots = Theme::battleLabel("…", 13);
        dots->setColor(Theme::text());
        dots->setAnchorPoint(Vec2(0.0f, 1.0f));
        if (lineX + 13.0f <= maxWidth)
        {
            dots->setPosition(Vec2(lineX, -line * lineHeight));
            _descLayer->addChild(dots);
        }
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
    const Color4F trim(_selected ? Color3B(255, 224, 132) :
                       _inst.upgraded ? Color3B(148, 212, 172) : Color3B(193, 158, 102));
    const float w = kWidth, h = kHeight;
    Vec2 frame[] = {{0,8},{8,0},{w-8,0},{w,8},{w,h-8},{w-8,h},{8,h},{0,h-8}};
    _bg->drawPolygon(frame, 8, Color4F(base), _selected ? 1.8f : 0.9f, trim);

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
