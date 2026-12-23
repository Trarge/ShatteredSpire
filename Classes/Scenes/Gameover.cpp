#include "Scenes/Gameover.h"

#include <algorithm>

#include "Core/GameManager.h"
#include "Scenes/SceneRouter.h"
#include "UI/RunStats.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    const char* characterName(const std::string& id)
    {
        if (id == "ironclad") return "铁甲战士";
        if (id == "silent")   return "静默猎手";
        return id.c_str();
    }
}

Scene* GameoverScene::createScene()
{
    auto scene = Scene::create();
    auto layer = GameoverScene::create();
    scene->addChild(layer);
    return scene;
}

bool GameoverScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    // 胜/败判定：Boss 已击败 = 通关
    _victory = GameManager::getInstance().getRunState().map.progress().bossDefeated;

    buildBackground();
    buildStats();

    // 继续 -> 主菜单
    auto continueLabel = Label::createWithSystemFont("继续", Theme::font(), 28);
    continueLabel->setColor(Theme::gold());
    continueLabel->enableOutline(Color4B(0, 0, 0, 200), 3);
    auto continueItem = MenuItemLabel::create(continueLabel, CC_CALLBACK_1(GameoverScene::onContinue, this));
    auto menu = Menu::create(continueItem, nullptr);
    menu->setPosition(Director::getInstance()->getVisibleOrigin().x + 480.0f,
                      Director::getInstance()->getVisibleOrigin().y + 96.0f);
    this->addChild(menu, 8);

    return true;
}

void GameoverScene::buildBackground()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();
    const auto size   = Director::getInstance()->getVisibleSize();

    auto black = LayerColor::create(Color4B(10, 8, 12, 255), size.width, size.height);
    black->setPosition(origin);
    this->addChild(black, -3);

    auto bg = Sprite::create("ui/battle/bg_battle.jpg");
    if (bg != nullptr)
    {
        const Size s = bg->getContentSize();
        bg->setScale(std::max(size.width / s.width, size.height / s.height));
        bg->setPosition(origin.x + size.width * 0.5f, origin.y + size.height * 0.5f);
        bg->setOpacity(70);
        this->addChild(bg, -2);
    }

    auto title = Label::createWithSystemFont(_victory ? "通关！" : "游戏结束",
                                             Theme::font(), 52);
    title->setColor(_victory ? Theme::gold() : Theme::hp());
    title->enableOutline(_victory ? Color4B(40, 30, 10, 255) : Color4B(40, 10, 10, 255), 5);
    title->enableShadow(Color4B(0, 0, 0, 200), Size(4, -4), 6);
    title->setPosition(origin.x + 480.0f, origin.y + 566.0f);
    this->addChild(title, 4);

    auto subtitle = Label::createWithSystemFont(_victory ? "恭喜通关，本局冒险圆满结束"
                                                         : "本局冒险到此结束",
                                                Theme::font(), 20);
    subtitle->setColor(Theme::dim());
    subtitle->setPosition(origin.x + 480.0f, origin.y + 516.0f);
    this->addChild(subtitle, 4);
}

void GameoverScene::buildStats()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();
    auto& gm = GameManager::getInstance();
    const auto& run = gm.getRunState();

    // 统计面板
    auto panel = LayerColor::create(Color4B(Theme::panel()), 520, 330);
    panel->setPosition(origin.x + 220.0f, origin.y + 150.0f);
    this->addChild(panel, 1);

    auto border = DrawNode::create();
    border->drawRect(Vec2(origin.x + 220.0f, origin.y + 150.0f),
                     Vec2(origin.x + 740.0f, origin.y + 480.0f),
                     Color4F(Color3B(96, 90, 78)));
    this->addChild(border, 2);

    if (run.players.empty())
    {
        auto empty = Label::createWithSystemFont("没有本局数据", Theme::font(), 20);
        empty->setColor(Theme::dim());
        empty->setPosition(origin.x + 480.0f, origin.y + 315.0f);
        this->addChild(empty, 3);
        return;
    }

    const auto& me = GameManager::getInstance().localRunPlayer();

    struct StatRow
    {
        const char* label;
        std::string value;
    };

    const std::vector<StatRow> rows = {
        { "角色",       characterName(me.characterId) },
        { "到达层数",   StringUtils::format("第 %d 层", std::max(1, run.floor)) },
        { "通过关卡",   StringUtils::format("%d 个", static_cast<int>(run.map.progress().visitedNodeIds.size())) },
        { "战斗场次",   StringUtils::format("%d 场", RunStats::battles()) },
        { "击杀怪物",   StringUtils::format("%d 只", RunStats::kills()) },
        { "获得金币",   StringUtils::format("%d", me.money) },
        { "牌组张数",   StringUtils::format("%d 张", static_cast<int>(me.deck.size())) },
    };

    float y = origin.y + 448.0f;
    for (const auto& row : rows)
    {
        auto label = Label::createWithSystemFont(row.label, Theme::font(), 22);
        label->setColor(Theme::dim());
        label->setAnchorPoint(Vec2(0.0f, 0.5f));
        label->setPosition(origin.x + 270.0f, y);
        this->addChild(label, 3);

        auto value = Label::createWithSystemFont(row.value, Theme::font(), 24);
        value->setColor(Theme::text());
        value->setAnchorPoint(Vec2(1.0f, 0.5f));
        value->setPosition(origin.x + 690.0f, y);
        this->addChild(value, 3);

        y -= 44.0f;
    }
}

void GameoverScene::onContinue(Ref* sender)
{
    CC_UNUSED_PARAM(sender);
    // 通关/失败结算已经结束本局；同时释放可能仍占用的联机房间。
    GameManager::getInstance().leaveGameToMenu();
    SceneRouter::goTo(GameState::MENU);
}
