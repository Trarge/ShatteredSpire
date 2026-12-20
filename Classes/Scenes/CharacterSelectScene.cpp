#include "Scenes/CharacterSelectScene.h"

#include <algorithm>
#include <cmath>

#include "Character/CharacterDatabase.h"
#include "Core/GameManager.h"
#include "Relic/RelicDatabase.h"
#include "Scenes/SceneRouter.h"
#include "UI/RunStats.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    const float kButtonSize = 86.0f;   // 角色按钮边长
    const float kButtonGap  = 130.0f;  // 按钮间距
    const float kButtonY    = 128.0f;  // 按钮中心高度
}

Scene* CharacterSelectScene::createScene()
{
    auto scene = Scene::create();
    auto layer = CharacterSelectScene::create();
    scene->addChild(layer);
    return scene;
}

bool CharacterSelectScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    // 进入界面：重置选择状态（单机 = 1 个槽位）
    auto& gm = GameManager::getInstance();
    gm.beginCharacterSelection(1, 0);

    const auto& ids = CharacterDatabase::instance().allIds();
    _ids.assign(ids.begin(), ids.end());
    if (_ids.empty())
    {
        _ids.push_back("ironclad");   // 角色表没加载时的兜底
    }

    buildBackground();
    buildInfoPanel();
    buildCharacterButtons();
    buildBottomBar();

    auto listener = EventListenerKeyboard::create();
    listener->onKeyPressed = CC_CALLBACK_2(CharacterSelectScene::onKeyPressed, this);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);

    selectCharacter(0);
    return true;
}

void CharacterSelectScene::buildBackground()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();
    const auto size   = Director::getInstance()->getVisibleSize();

    // 背景：先铺黑色，角色立绘由 updateBackground() 叠在上面
    auto bg = LayerColor::create(Color4B(0, 0, 0, 255), size.width, size.height);
    bg->setPosition(origin);
    this->addChild(bg, -3);

    auto title = Label::createWithSystemFont("英雄选择", Theme::font(), 40);
    title->setColor(Theme::gold());
    title->setPosition(origin.x + 480.0f, origin.y + 596.0f);
    this->addChild(title, 5);

    auto line = DrawNode::create();
    line->drawSegment(Vec2(origin.x + 372.0f, origin.y + 566.0f),
                      Vec2(origin.x + 588.0f, origin.y + 566.0f),
                      1.0f, Color4F(Color3B(96, 84, 60)));
    this->addChild(line, 5);
}

void CharacterSelectScene::buildInfoPanel()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    _nameLabel = Label::createWithSystemFont("", Theme::font(), 40);
    _nameLabel->setColor(Theme::gold());
    _nameLabel->setAnchorPoint(Vec2(0.0f, 0.5f));
    _nameLabel->setPosition(origin.x + 56.0f, origin.y + 486.0f);
    this->addChild(_nameLabel, 5);

    _hpLabel = Label::createWithSystemFont("", Theme::font(), 18);
    _hpLabel->setColor(Theme::text());
    _hpLabel->setAnchorPoint(Vec2(0.0f, 0.5f));
    _hpLabel->setPosition(origin.x + 56.0f, origin.y + 440.0f);
    this->addChild(_hpLabel, 5);

    _descLabel = Label::createWithSystemFont("", Theme::font(), 17);
    _descLabel->setColor(Theme::text());
    _descLabel->setAnchorPoint(Vec2(0.0f, 1.0f));
    _descLabel->setPosition(origin.x + 56.0f, origin.y + 408.0f);
    _descLabel->setWidth(360.0f);
    _descLabel->setOverflow(Label::Overflow::RESIZE_HEIGHT);
    _descLabel->setLineSpacing(6.0f);
    this->addChild(_descLabel, 5);

    auto relicTitle = Label::createWithSystemFont("初始遗物", Theme::font(), 16);
    relicTitle->setColor(Theme::dim());
    relicTitle->setAnchorPoint(Vec2(0.0f, 0.5f));
    relicTitle->setPosition(origin.x + 56.0f, origin.y + 300.0f);
    this->addChild(relicTitle, 5);

    _relicLabel = Label::createWithSystemFont("", Theme::font(), 17);
    _relicLabel->setColor(Theme::gold());
    _relicLabel->setAnchorPoint(Vec2(0.0f, 1.0f));
    _relicLabel->setPosition(origin.x + 56.0f, origin.y + 282.0f);
    _relicLabel->setWidth(380.0f);
    _relicLabel->setOverflow(Label::Overflow::RESIZE_HEIGHT);
    _relicLabel->setLineSpacing(5.0f);
    this->addChild(_relicLabel, 5);
}

void CharacterSelectScene::buildCharacterButtons()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    _buttonLayer = Node::create();
    this->addChild(_buttonLayer, 6);

    const int n = static_cast<int>(_ids.size());
    const float totalW = kButtonGap * static_cast<float>(n - 1) + kButtonSize;
    const float startX = 480.0f - totalW * 0.5f + kButtonSize * 0.5f;

    for (int i = 0; i < n; ++i)
    {
        const float x = startX + kButtonGap * static_cast<float>(i);
        const float worldX = origin.x + x;
        const float worldY = origin.y + kButtonY;

        auto frame = DrawNode::create();
        frame->setPosition(worldX, worldY);
        _buttonLayer->addChild(frame, 0);
        _buttonFrames.push_back(frame);

        // 按钮内容：优先用图标（不显示文字），没有图就用名字兜底
        const std::string& id = _ids[static_cast<std::size_t>(i)];
        Sprite* icon = Sprite::create("ui/charselect/icon_" + id + ".jpg");

        if (icon != nullptr)
        {
            const float fit = (kButtonSize - 8.0f) /
                              std::max(icon->getContentSize().width, icon->getContentSize().height);
            icon->setScale(fit);
            icon->setPosition(worldX, worldY);
            _buttonLayer->addChild(icon, 1);
            _buttonLabels.push_back(nullptr);
        }
        else
        {
            const CharacterDef* def = CharacterDatabase::instance().find(id);
            auto label = Label::createWithSystemFont(def ? def->name : id, Theme::font(), 20);
            label->setColor(Theme::text());
            label->setPosition(worldX, worldY);
            _buttonLayer->addChild(label, 1);
            _buttonLabels.push_back(label);
        }

        auto listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);
        listener->onTouchBegan = [this, i, worldX, worldY](Touch* touch, Event*) {
            const Vec2 p = touch->getLocation();
            const float h = kButtonSize * 0.5f;
            if (std::fabs(p.x - worldX) > h || std::fabs(p.y - worldY) > h)
            {
                return false;
            }
            selectCharacter(i);
            return true;
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, frame);
    }
}

void CharacterSelectScene::buildBottomBar()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    auto backLabel = Label::createWithSystemFont("← 返回", Theme::font(), 26);
    backLabel->setColor(Theme::text());
    auto backItem = MenuItemLabel::create(backLabel, CC_CALLBACK_1(CharacterSelectScene::onBack, this));
    auto backMenu = Menu::create(backItem, nullptr);
    backMenu->setPosition(origin.x + 90.0f, origin.y + 44.0f);
    this->addChild(backMenu, 7);

    auto contLabel = Label::createWithSystemFont("继续 →", Theme::font(), 26);
    contLabel->setColor(Theme::gold());
    auto contItem = MenuItemLabel::create(contLabel, CC_CALLBACK_1(CharacterSelectScene::onContinue, this));
    auto contMenu = Menu::create(contItem, nullptr);
    contMenu->setPosition(origin.x + 870.0f, origin.y + 44.0f);
    this->addChild(contMenu, 7);
}

void CharacterSelectScene::selectCharacter(int index)
{
    if (index < 0 || index >= static_cast<int>(_ids.size()))
    {
        return;
    }
    _selected = index;

    GameManager::getInstance().characterSelect().setLocalSelection(_ids[static_cast<std::size_t>(index)]);

    for (std::size_t i = 0; i < _buttonFrames.size(); ++i)
    {
        const bool selected = (static_cast<int>(i) == index);
        const float h = kButtonSize * 0.5f;

        DrawNode* frame = _buttonFrames[i];
        frame->clear();
        frame->drawSolidRect(Vec2(-h, -h), Vec2(h, h),
                             Color4F(selected ? Color3B(74, 64, 40) : Color3B(32, 30, 40)));
        frame->drawRect(Vec2(-h, -h), Vec2(h, h),
                        Color4F(selected ? Theme::gold() : Color3B(92, 88, 104)));

        if (selected)
        {
            frame->drawRect(Vec2(-h + 3.0f, -h + 3.0f), Vec2(h - 3.0f, h - 3.0f),
                            Color4F(Theme::gold()));
        }

        if (_buttonLabels[i] != nullptr)
        {
            _buttonLabels[i]->setColor(selected ? Theme::gold() : Theme::text());
        }
    }

    refreshInfo();
    updateBackground(_ids[static_cast<std::size_t>(index)]);
}

void CharacterSelectScene::updateBackground(const std::string& characterId)
{
    if (characterId == _bgId && _bgSprite != nullptr)
    {
        return;
    }

    if (_bgSprite != nullptr)
    {
        _bgSprite->removeFromParent();
        _bgSprite = nullptr;
    }
    _bgId = characterId;

    const auto origin = Director::getInstance()->getVisibleOrigin();

    // 找不到立绘就保持黑色背景
    Sprite* sprite = Sprite::create("ui/charselect/bg_" + characterId + ".jpg");
    if (sprite == nullptr)
    {
        return;
    }

    // 铺满屏幕（保持比例，超出部分裁掉）
    const Size size = sprite->getContentSize();
    const float scale = std::max(960.0f / size.width, 640.0f / size.height);
    sprite->setScale(scale);
    sprite->setPosition(origin.x + 480.0f, origin.y + 320.0f);
    this->addChild(sprite, -2);
    _bgSprite = sprite;
}

void CharacterSelectScene::refreshInfo()
{
    if (_selected < 0)
    {
        return;
    }

    const std::string& id = _ids[static_cast<std::size_t>(_selected)];
    const CharacterDef* def = CharacterDatabase::instance().find(id);

    _nameLabel->setString(def ? def->name : id);
    _hpLabel->setString(StringUtils::format("生命 %d      能量 %d",
                                            def ? def->maxHp : 80,
                                            def ? def->energy : 3));
    _descLabel->setString(def && !def->description.empty() ? def->description : "（暂无介绍）");

    std::string relicText;
    const RelicId relicId = RelicDatabase::instance().starterForCharacter(id);
    if (!relicId.empty())
    {
        const RelicDef* relic = RelicDatabase::instance().find(relicId);
        if (relic != nullptr)
        {
            relicText = relic->name + "\n" + relic->description;
        }
    }
    if (relicText.empty())
    {
        relicText = "（暂无）";
    }
    _relicLabel->setString(relicText);
}

void CharacterSelectScene::onContinue(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    auto& gm = GameManager::getInstance();
    if (!gm.confirmCharacterSelection(0))
    {
        return;   // 还没选角色
    }

    // 选完角色 -> 进入冒险地图
    RunStats::reset();   // 新一局，统计清零
    SceneRouter::goTo(GameState::MAP);
}

void CharacterSelectScene::onBack(Ref* sender)
{
    CC_UNUSED_PARAM(sender);
    SceneRouter::goTo(GameState::MENU);
}

void CharacterSelectScene::onKeyPressed(EventKeyboard::KeyCode code, Event* event)
{
    CC_UNUSED_PARAM(event);

    if (code == EventKeyboard::KeyCode::KEY_ESCAPE)
    {
        onBack(nullptr);
    }
    else if (code == EventKeyboard::KeyCode::KEY_ENTER ||
             code == EventKeyboard::KeyCode::KEY_KP_ENTER)
    {
        onContinue(nullptr);
    }
}
