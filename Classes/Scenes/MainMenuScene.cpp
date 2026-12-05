#include "MainMenuScene.h"

USING_NS_CC;

Scene* MainMenuScene::createScene()
{
    auto scene = Scene::create();
    auto layer = MainMenuScene::create();
    scene->addChild(layer);
    return scene;
}

const char* MainMenuScene::stateName(GameState state)
{
    switch (state)
    {
    case GameState::MENU:      return "MENU";
    case GameState::CHARACTER: return "CHARACTER";
    case GameState::MAP:       return "MAP";
    case GameState::BATTLE:    return "BATTLE";
    case GameState::REWARD:    return "REWARD";
    case GameState::GAME_OVER: return "GAME_OVER";
    }
    return "UNKNOWN";
}

bool MainMenuScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    const auto winSize = Director::getInstance()->getVisibleSize();
    const auto origin = Director::getInstance()->getVisibleOrigin();
    const auto center = Vec2(origin.x + winSize.width * 0.5f, origin.y + winSize.height * 0.5f);

    // 背景
    auto bg = LayerColor::create(Color4B(20, 18, 28, 255), winSize.width, winSize.height);
    bg->setPosition(origin);
    this->addChild(bg, -1);

    // 标题
    auto title = Label::createWithSystemFont("SHATTERED SPIRE", "BMFont", 64);
    title->setColor(Color3B(226, 196, 120));
    title->setPosition(center.x, center.y + 120);
    this->addChild(title, 1);

    auto subtitle = Label::createWithSystemFont("cocos2d-x 3.17.2  //  engine ready", "Arial", 20);
    subtitle->setColor(Color3B(160, 160, 175));
    subtitle->setPosition(center.x, center.y + 62);
    this->addChild(subtitle, 1);

    // 当前游戏状态（由 GameManager 单例驱动）
    _stateLabel = Label::createWithSystemFont("", "Arial", 26);
    _stateLabel->setColor(Color3B(120, 200, 160));
    _stateLabel->setPosition(center.x, center.y - 20);
    this->addChild(_stateLabel, 1);
    refreshStateLabel();

    // 循环切换状态的按钮
    auto buttonLabel = Label::createWithSystemFont("ADVANCE STATE", "Arial", 28);
    auto item = MenuItemLabel::create(buttonLabel, [this](Ref*) { advanceState(); });
    auto menu = Menu::create(item, nullptr);
    menu->setPosition(center.x, center.y - 110);
    this->addChild(menu, 1);

    auto hint = Label::createWithSystemFont("press SPACE / ENTER to advance", "Arial", 16);
    hint->setColor(Color3B(110, 110, 125));
    hint->setPosition(center.x, origin.y + 24);
    this->addChild(hint, 1);

    // 键盘支持
    auto listener = EventListenerKeyboard::create();
    listener->onKeyPressed = CC_CALLBACK_2(MainMenuScene::onKeyPressed, this);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);

    return true;
}

void MainMenuScene::onKeyPressed(EventKeyboard::KeyCode keyCode, Event* event)
{
    CC_UNUSED_PARAM(event);
    if (keyCode == EventKeyboard::KeyCode::KEY_SPACE ||
        keyCode == EventKeyboard::KeyCode::KEY_ENTER ||
        keyCode == EventKeyboard::KeyCode::KEY_KP_ENTER)
    {
        advanceState();
    }
}

void MainMenuScene::advanceState()
{
    auto& manager = GameManager::getInstance();

    // MENU -> CHARACTER -> MAP -> BATTLE -> REWARD -> GAME_OVER -> MENU
    GameState next = GameState::MENU;
    switch (manager.getState())
    {
    case GameState::MENU:      next = GameState::CHARACTER; break;
    case GameState::CHARACTER: next = GameState::MAP;       break;
    case GameState::MAP:       next = GameState::BATTLE;    break;
    case GameState::BATTLE:    next = GameState::REWARD;    break;
    case GameState::REWARD:    next = GameState::GAME_OVER; break;
    case GameState::GAME_OVER: next = GameState::MENU;      break;
    }

    manager.setState(next);
    refreshStateLabel();
}

void MainMenuScene::refreshStateLabel()
{
    if (!_stateLabel)
    {
        return;
    }
    _stateLabel->setString(std::string("STATE: ") + stateName(GameManager::getInstance().getState()));
}
