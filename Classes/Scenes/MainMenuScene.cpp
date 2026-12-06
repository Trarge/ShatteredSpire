#include "Scenes/MainMenuScene.h"

#include "Scenes/SceneRouter.h"
#include "UI/Theme.h"

USING_NS_CC;

Scene* MainMenuScene::createScene()
{
    auto scene = Scene::create();
    auto layer = MainMenuScene::create();
    scene->addChild(layer);
    return scene;
}

bool MainMenuScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    const auto winSize = Director::getInstance()->getVisibleSize();
    const auto origin  = Director::getInstance()->getVisibleOrigin();
    const auto center  = Vec2(origin.x + winSize.width * 0.5f,
                              origin.y + winSize.height * 0.5f);

    // 背景
    auto bg = LayerColor::create(Color4B(Theme::bg()), winSize.width, winSize.height);
    bg->setPosition(origin);
    this->addChild(bg, -1);

    // 标题
    auto title = Label::createWithSystemFont("破碎尖塔", Theme::font(), 72);
    title->setColor(Theme::gold());
    title->setPosition(center.x, center.y + 150);
    this->addChild(title, 1);

    auto subtitle = Label::createWithSystemFont("SHATTERED SPIRE", Theme::font(), 22);
    subtitle->setColor(Theme::dim());
    subtitle->setPosition(center.x, center.y + 92);
    this->addChild(subtitle, 1);

    // 按钮
    auto startLabel = Label::createWithSystemFont("开始游戏", Theme::font(), 30);
    startLabel->setColor(Theme::text());
    auto startItem = MenuItemLabel::create(startLabel, CC_CALLBACK_1(MainMenuScene::onStartGame, this));

    auto quitLabel = Label::createWithSystemFont("退出", Theme::font(), 26);
    quitLabel->setColor(Theme::dim());
    auto quitItem = MenuItemLabel::create(quitLabel, CC_CALLBACK_1(MainMenuScene::onQuit, this));

    auto menu = Menu::create(startItem, quitItem, nullptr);
    menu->alignItemsVerticallyWithPadding(22);
    menu->setPosition(center.x, center.y - 60);
    this->addChild(menu, 1);

    auto hint = Label::createWithSystemFont("空格 / 回车：开始游戏    Esc：退出", Theme::font(), 16);
    hint->setColor(Theme::dim());
    hint->setPosition(center.x, origin.y + 28);
    this->addChild(hint, 1);

    auto listener = EventListenerKeyboard::create();
    listener->onKeyPressed = CC_CALLBACK_2(MainMenuScene::onKeyPressed, this);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);

    return true;
}

void MainMenuScene::onStartGame(Ref* sender)
{
    CC_UNUSED_PARAM(sender);
    SceneRouter::goTo(GameState::BATTLE);
}

void MainMenuScene::onQuit(Ref* sender)
{
    CC_UNUSED_PARAM(sender);
    Director::getInstance()->end();
}

void MainMenuScene::onKeyPressed(EventKeyboard::KeyCode keyCode, Event* event)
{
    CC_UNUSED_PARAM(event);

    if (keyCode == EventKeyboard::KeyCode::KEY_SPACE ||
        keyCode == EventKeyboard::KeyCode::KEY_ENTER ||
        keyCode == EventKeyboard::KeyCode::KEY_KP_ENTER)
    {
        onStartGame(nullptr);
    }
    else if (keyCode == EventKeyboard::KeyCode::KEY_ESCAPE)
    {
        onQuit(nullptr);
    }
}
