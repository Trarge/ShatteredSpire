#include "Scenes/RewardScene.h"

#include "Core/GameManager.h"
#include "Scenes/SceneRouter.h"
#include "UI/Theme.h"

USING_NS_CC;

Scene* RewardScene::createScene()
{
    auto scene = Scene::create();
    auto layer = RewardScene::create();
    scene->addChild(layer);
    return scene;
}

bool RewardScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    const auto origin = Director::getInstance()->getVisibleOrigin();
    const auto size   = Director::getInstance()->getVisibleSize();

    auto bg = LayerColor::create(Color4B(Theme::bg()), size.width, size.height);
    bg->setPosition(origin);
    this->addChild(bg, -1);

    // ---- 标题 ----
    auto title = Label::createWithSystemFont("战斗胜利", Theme::font(), 52);
    title->setColor(Theme::gold());
    title->setPosition(origin.x + 480, origin.y + 560);
    this->addChild(title, 1);

    // ---- 本场战果（有数据就显示，没有就跳过）----
    const auto& run = GameManager::getInstance().getRunState();
    if (!run.players.empty())
    {
        const auto& me = run.local();
        auto stat = Label::createWithSystemFont(
            StringUtils::format("剩余血量  %d / %d", me.hp, me.maxHp),
            Theme::font(), 22);
        stat->setColor(Theme::text());
        stat->setPosition(origin.x + 480, origin.y + 505);
        this->addChild(stat, 1);
    }

    buildRewardArea();

    // ---- 返回按钮 ----
    auto backLabel = Label::createWithSystemFont("返回", Theme::font(), 30);
    backLabel->setColor(Theme::text());
    auto backItem = MenuItemLabel::create(backLabel, CC_CALLBACK_1(RewardScene::onBack, this));
    auto menu = Menu::create(backItem, nullptr);
    menu->setPosition(origin.x + 480, origin.y + 90);
    this->addChild(menu, 2);

    return true;
}

void RewardScene::buildRewardArea()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    // 奖励面板
    auto panel = LayerColor::create(Color4B(Theme::panel()), 700, 260);
    panel->setPosition(origin.x + 130, origin.y + 200);
    this->addChild(panel, 0);

    auto panelTitle = Label::createWithSystemFont("获得奖励", Theme::font(), 24);
    panelTitle->setColor(Theme::gold());
    panelTitle->setPosition(origin.x + 480, origin.y + 430);
    this->addChild(panelTitle, 1);

    // TODO(奖励系统): 这里按奖励列表生成 3 张卡牌 / 金币 / 遗物条目
    auto placeholder = Label::createWithSystemFont(
        "奖励系统开发中\n（卡牌 · 金币 · 遗物）", Theme::font(), 20);
    placeholder->setColor(Theme::dim());
    placeholder->setPosition(origin.x + 480, origin.y + 325);
    placeholder->setAlignment(TextHAlignment::CENTER);
    this->addChild(placeholder, 1);
}

void RewardScene::onBack(Ref* sender)
{
    CC_UNUSED_PARAM(sender);

    // TODO(地图): 地图界面做好后，这里改成回到地图，继续下一层
    SceneRouter::goTo(GameState::MENU);
}
