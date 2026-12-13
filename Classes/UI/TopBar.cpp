#include "UI/TopBar.h"

#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    const float kBarHeight = 48.0f;
    const float kBarWidth  = 960.0f;
    const float kMidY      = kBarHeight * 0.5f;
}

TopBar* TopBar::create(const std::function<void()>& onDeck,
                       const std::function<void()>& onMenu)
{
    TopBar* bar = new (std::nothrow) TopBar();
    if (bar != nullptr && bar->init(onDeck, onMenu))
    {
        bar->autorelease();
        return bar;
    }
    CC_SAFE_DELETE(bar);
    return nullptr;
}

bool TopBar::init(const std::function<void()>& onDeck,
                  const std::function<void()>& onMenu)
{
    if (!Node::init())
    {
        return false;
    }

    setContentSize(Size(kBarWidth, kBarHeight));

    // 背景条
    auto bg = LayerColor::create(Color4B(24, 22, 32, 255), kBarWidth, kBarHeight);
    addChild(bg, 0);

    auto border = DrawNode::create();
    border->drawSegment(Vec2(0.0f, 0.5f), Vec2(kBarWidth, 0.5f), 1.0f,
                        Color4F(Color3B(70, 66, 82)));
    addChild(border, 1);

    // 角色名
    _nameLabel = Label::createWithSystemFont("", Theme::font(), 18);
    _nameLabel->setColor(Theme::text());
    _nameLabel->setAnchorPoint(Vec2(0.0f, 0.5f));
    _nameLabel->setPosition(Vec2(16.0f, kMidY));
    addChild(_nameLabel, 2);

    // 生命：红心 + 数值
    auto heart = Label::createWithSystemFont("♥", Theme::font(), 16);
    heart->setColor(Color3B(214, 70, 70));
    heart->setAnchorPoint(Vec2(0.0f, 0.5f));
    heart->setPosition(Vec2(148.0f, kMidY));
    addChild(heart, 2);

    _hpLabel = Label::createWithSystemFont("", Theme::font(), 17);
    _hpLabel->setColor(Theme::text());
    _hpLabel->setAnchorPoint(Vec2(0.0f, 0.5f));
    _hpLabel->setPosition(Vec2(168.0f, kMidY));
    addChild(_hpLabel, 2);

    // 金币：黄色圆币 + 数值
    auto coin = DrawNode::create();
    coin->drawSolidCircle(Vec2(254.0f, kMidY), 8.0f, 0.0f, 20,
                          Color4F(Color3B(228, 186, 82)));
    coin->drawCircle(Vec2(254.0f, kMidY), 8.0f, 0.0f, 20, false,
                     Color4F(Color3B(150, 118, 40)));
    addChild(coin, 2);

    _goldLabel = Label::createWithSystemFont("0", Theme::font(), 17);
    _goldLabel->setColor(Theme::text());
    _goldLabel->setAnchorPoint(Vec2(0.0f, 0.5f));
    _goldLabel->setPosition(Vec2(268.0f, kMidY));
    addChild(_goldLabel, 2);

    // 药水槽（和金币留出足够间距，金币到 4 位数也不会挤到）
    _potionLayer = Node::create();
    _potionLayer->setPosition(Vec2(372.0f, kMidY));
    addChild(_potionLayer, 2);
    rebuildPotions();

    // 牌组按钮
    _deckLabel = Label::createWithSystemFont("牌组 (0)", Theme::font(), 17);
    _deckLabel->setColor(Theme::text());
    auto deckItem = MenuItemLabel::create(_deckLabel, [onDeck](Ref*) {
        if (onDeck) onDeck();
    });
    auto deckMenu = Menu::create(deckItem, nullptr);
    deckMenu->setPosition(Vec2(470.0f, kMidY));
    addChild(deckMenu, 3);

    // 回合数
    _turnLabel = Label::createWithSystemFont("", Theme::font(), 17);
    _turnLabel->setColor(Theme::dim());
    _turnLabel->setPosition(Vec2(650.0f, kMidY));
    addChild(_turnLabel, 2);

    // 菜单按钮
    auto menuLabel = Label::createWithSystemFont("菜单", Theme::font(), 17);
    menuLabel->setColor(Theme::text());
    auto menuItem = MenuItemLabel::create(menuLabel, [onMenu](Ref*) {
        if (onMenu) onMenu();
    });
    auto menu = Menu::create(menuItem, nullptr);
    menu->setPosition(Vec2(920.0f, kMidY));
    addChild(menu, 3);

    setPlayer("", 0, 0);
    setGold(0);
    setDeckCount(0);
    setTurn(0);

    // 药水槽悬停说明（药水系统还没接，先给占位文案）
    auto mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](EventMouse* event) {
        if (!isVisible() || !_onHover)
        {
            return;
        }

        const Vec2 world(event->getCursorX(), event->getCursorY());
        const Vec2 local = convertToNodeSpace(world);
        const bool overPotions = local.x >= 328.0f && local.x <= 418.0f &&
                                 local.y >= 4.0f && local.y <= 44.0f;
        if (overPotions == _hoverPotion)
        {
            return;
        }
        _hoverPotion = overPotions;

        if (overPotions)
        {
            _onHover("药水", "药水槽：目前还没有获得药水（药水系统尚未接入）", world);
        }
        else
        {
            _onHover("", "", world);
        }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);

    return true;
}

void TopBar::setPlayer(const std::string& name, int hp, int maxHp)
{
    _name = name;
    _hp = hp;
    _maxHp = maxHp;

    _nameLabel->setString(name);
    _hpLabel->setString(StringUtils::format("%d/%d", hp, maxHp));
}

void TopBar::setGold(int gold)
{
    _gold = gold;
    _goldLabel->setString(std::to_string(gold));
}

void TopBar::setPotions(int filled, int total)
{
    _potions = filled;
    _potionSlots = total;
    rebuildPotions();
}

void TopBar::setDeckCount(int count)
{
    _deckCount = count;
    _deckLabel->setString(StringUtils::format("牌组 (%d)", count));
}

void TopBar::setTurn(int turn)
{
    _turn = turn;
    _turnLabel->setString(StringUtils::format("第 %d 回合", turn));
}

void TopBar::setCenterText(const std::string& text)
{
    if (_turnLabel != nullptr)
    {
        _turnLabel->setString(text);
    }
}

void TopBar::rebuildPotions()
{
    if (_potionLayer == nullptr)
    {
        return;
    }

    _potionLayer->removeAllChildren();

    const float slotW = 18.0f;
    const float slotH = 24.0f;
    const float gap = 26.0f;

    for (int i = 0; i < _potionSlots; ++i)
    {
        auto slot = DrawNode::create();
        const float cx = (static_cast<float>(i) - (_potionSlots - 1) * 0.5f) * gap;

        // 瓶身
        const Vec2 bottomLeft(cx - slotW * 0.5f, -slotH * 0.5f);
        const Vec2 topRight(cx + slotW * 0.5f, slotH * 0.5f - 5.0f);

        if (i < _potions)
        {
            slot->drawSolidRect(bottomLeft, topRight, Color4F(Color3B(92, 168, 120)));
            slot->drawRect(bottomLeft, topRight, Color4F(Color3B(160, 220, 180)));
        }
        else
        {
            slot->drawRect(bottomLeft, topRight, Color4F(Color3B(92, 88, 104)));
        }

        // 瓶颈
        slot->drawRect(Vec2(cx - 4.0f, topRight.y), Vec2(cx + 4.0f, topRight.y + 5.0f),
                       Color4F(i < _potions ? Color3B(160, 220, 180) : Color3B(92, 88, 104)));

        _potionLayer->addChild(slot, i);
    }
}
