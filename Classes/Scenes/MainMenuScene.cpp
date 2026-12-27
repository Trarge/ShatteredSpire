#include "Scenes/MainMenuScene.h"
#include "Audio/Sound.h"

#include <algorithm>

#include "Scenes/SceneRouter.h"
#include "UI/DisplaySettings.h"
#include "UI/Theme.h"
#include "UI/VolumeControls.h"

USING_NS_CC;

Scene* MainMenuScene::createScene()
{
    auto scene = Scene::create();
    auto layer = MainMenuScene::create();
    DisplaySettings::centerContent(layer);
    scene->addChild(layer);
    return scene;
}

bool MainMenuScene::init()
{
    if (!Layer::init())
    {
        return false;
    }

    Sound::playBgm("bgm_menu", 0.60f);

    const auto winSize = Size(960, 640);
    const auto origin  = Director::getInstance()->getVisibleOrigin();
    const auto center  = Vec2(origin.x + winSize.width * 0.5f,
                              origin.y + winSize.height * 0.5f);

    // 背景图（3:2，铺满屏幕；找不到图时退回纯色）
    auto bgSprite = Sprite::create("ui/menu/bg_menu.jpg");
    if (bgSprite != nullptr)
    {
        DisplaySettings::coverScreen(bgSprite);
        this->addChild(bgSprite, -2);
    }
    else
    {
        auto bg = LayerColor::create(Color4B(Theme::bg()));
        DisplaySettings::coverScreen(bg);
        this->addChild(bg, -2);
    }

    // 标题：金色 + 深色描边 + 投影 + 字距，做成艺术字的感觉
    auto title = Theme::label("ShatteredSpire", Theme::font(), 84);
    title->setColor(Color3B(240, 202, 126));
    title->enableOutline(Color4B(58, 30, 8, 255), 14);
    title->enableShadow(Color4B(0, 0, 0, 210), Size(10, -10), 16);
    title->setAdditionalKerning(10.0f / Theme::textScale);
    title->setPosition(center.x, center.y + 186);
    this->addChild(title, 1);

    // 按钮
    Vector<MenuItem*> menuItems;
    if (GameManager::getInstance().hasSavedRun())
    {
        auto continueLabel = Theme::label("继续游戏", Theme::font(), 34);
        continueLabel->setColor(Theme::gold());
        continueLabel->enableOutline(Color4B(0, 0, 0, 200), 6);
        continueLabel->enableShadow(Color4B(0, 0, 0, 180), Size(4, -4), 6);
        menuItems.pushBack(Theme::menuItem(continueLabel, CC_CALLBACK_1(MainMenuScene::onContinueGame, this)));
    }

    auto startLabel = Theme::label("开始游戏", Theme::font(), 34);
    startLabel->setColor(Theme::text());
    startLabel->enableOutline(Color4B(0, 0, 0, 200), 6);
    startLabel->enableShadow(Color4B(0, 0, 0, 180), Size(4, -4), 6);
    auto startItem = Theme::menuItem(startLabel, CC_CALLBACK_1(MainMenuScene::onStartGame, this));

    auto lanLabel = Theme::label("联机游戏", Theme::font(), 34);

    lanLabel->setColor(Theme::text());
    lanLabel->enableOutline(Color4B(0, 0, 0, 200), 6);
    lanLabel->enableShadow(Color4B(0, 0, 0, 180), Size(4, -4), 6);

    auto lanItem = Theme::menuItem(lanLabel, CC_CALLBACK_1(MainMenuScene::onLanGame, this));

    auto settingsLabel = Theme::label("设置", Theme::font(), 28);
    settingsLabel->setColor(Color3B(216, 210, 200));
    settingsLabel->enableOutline(Color4B(0, 0, 0, 200), 6);
    settingsLabel->enableShadow(Color4B(0, 0, 0, 180), Size(4, -4), 6);
    auto settingsItem = Theme::menuItem(settingsLabel, [this](Ref*) { showSettings(); });

    auto quitLabel = Theme::label("退出", Theme::font(), 28);
    quitLabel->setColor(Color3B(216, 210, 200));
    quitLabel->enableOutline(Color4B(0, 0, 0, 200), 6);
    quitLabel->enableShadow(Color4B(0, 0, 0, 180), Size(4, -4), 6);
    auto quitItem = Theme::menuItem(quitLabel, CC_CALLBACK_1(MainMenuScene::onQuit, this));

    menuItems.pushBack(startItem);
    menuItems.pushBack(lanItem);
    menuItems.pushBack(settingsItem);
    menuItems.pushBack(quitItem);

    auto menu = Menu::createWithArray(menuItems);
    menu->alignItemsVerticallyWithPadding(26);
    menu->setPosition(center.x, center.y - 70);
    this->addChild(menu, 1);

    _saveHint = Theme::label("", Theme::font(), 18);
    _saveHint->setColor(Theme::dim());
    _saveHint->setPosition(center.x, origin.y + 42.0f);
    this->addChild(_saveHint, 1);

    auto listener = EventListenerKeyboard::create();
    listener->onKeyPressed = CC_CALLBACK_2(MainMenuScene::onKeyPressed, this);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);

    buildSettingsPanel();
    buildNewGameDialog();

    return true;
}

void MainMenuScene::buildSettingsPanel()
{
    _settingsPanel = Node::create();
    this->addChild(_settingsPanel, 50);

    // 遮罩：挡住背后的按钮
    auto mask = LayerColor::create(Color4B(0, 0, 0, 190));
    DisplaySettings::coverScreen(mask);
    _settingsPanel->addChild(mask, 0);

    auto maskListener = EventListenerTouchOneByOne::create();
    maskListener->setSwallowTouches(true);
    maskListener->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(maskListener, mask);
    _settingsMask = maskListener;

    // 面板
    auto panel = LayerColor::create(Color4B(Theme::panel()), 512, 400);
    panel->setPosition(224, 120);
    _settingsPanel->addChild(panel, 1);

    auto border = DrawNode::create();
    border->drawRect(Vec2(224, 120), Vec2(736, 520), Color4F(Color3B(96, 90, 78)));
    _settingsPanel->addChild(border, 2);

    auto title = Theme::label("设置", Theme::font(), 30);
    title->setColor(Theme::gold());
    title->setPosition(480, 478);
    _settingsPanel->addChild(title, 3);

    auto modeTitle = Theme::label("显示模式", Theme::font(), 20);
    modeTitle->setColor(Theme::text());
    modeTitle->setAnchorPoint(Vec2(0.0f, 0.5f));
    modeTitle->setPosition(261, 408);
    _settingsPanel->addChild(modeTitle, 3);

    _windowLabel = Theme::label("窗口", Theme::font(), 24);
    _fullLabel   = Theme::label("全屏", Theme::font(), 24);

#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
    modeTitle->setString("界面缩放");
    _windowLabel->setString("自动");
    _fullLabel->setString("留边");
#endif
    auto windowItem = Theme::menuItem(_windowLabel, [this](Ref*) { setDisplayMode(false); });
    auto fullItem   = Theme::menuItem(_fullLabel, [this](Ref*) { setDisplayMode(true); });

    auto closeLabel = Theme::label("关闭", Theme::font(), 22);
    closeLabel->setColor(Theme::text());
    auto closeItem = Theme::menuItem(closeLabel, [this](Ref*) { hideSettings(); });

    _settingsMenu = Menu::create(windowItem, fullItem, closeItem, nullptr);
    _settingsMenu->setPosition(Vec2::ZERO);
    windowItem->setPosition(454, 408);
    fullItem->setPosition(574, 408);
    closeItem->setPosition(480, 165);
    _settingsPanel->addChild(_settingsMenu, 4);

    VolumeControls::addTo(_settingsPanel);
    refreshSettingsButtons();
    _settingsPanel->setVisible(false);
    _settingsMenu->setEnabled(false);
    _settingsMask->setEnabled(false);
}

void MainMenuScene::showSettings()
{
    if (_settingsPanel == nullptr)
    {
        return;
    }

    refreshSettingsButtons();
    _settingsPanel->setVisible(true);

    if (_settingsMenu != nullptr) _settingsMenu->setEnabled(true);
    if (_settingsMask != nullptr) _settingsMask->setEnabled(true);
}

void MainMenuScene::hideSettings()
{
    if (_settingsPanel == nullptr)
    {
        return;
    }

    _settingsPanel->setVisible(false);
    if (_settingsMenu != nullptr) _settingsMenu->setEnabled(false);
    if (_settingsMask != nullptr) _settingsMask->setEnabled(false);
}

void MainMenuScene::setDisplayMode(bool fullscreen)
{
    DisplaySettings::apply(fullscreen);
    refreshSettingsButtons();
}

void MainMenuScene::refreshSettingsButtons()
{
    if (_windowLabel == nullptr || _fullLabel == nullptr)
    {
        return;
    }

    const bool full = DisplaySettings::alternateMode();
    _windowLabel->setColor(full ? Theme::dim() : Theme::gold());
    _fullLabel->setColor(full ? Theme::gold() : Theme::dim());
}

void MainMenuScene::onContinueGame(Ref* sender)
{
    Sound::sfx("click");
    CC_UNUSED_PARAM(sender);
    std::string error;
    auto& gm = GameManager::getInstance();
    if (gm.continueSavedRun("", &error))
    {
        SceneRouter::goTo(GameState::MAP);
        return;
    }

    // 读取失败可能是暂时的，保留存档和继续游戏按钮，允许重试。
    if (_saveHint != nullptr)
    {
        _saveHint->setString("存档无法读取：" + error);
    }
}

void MainMenuScene::buildNewGameDialog()
{
    const auto origin = Director::getInstance()->getVisibleOrigin();

    _newGameDialog = Node::create();
    this->addChild(_newGameDialog, 55);   // z 比设置面板(50)高

    // 半透明遮罩：挡住背后的按钮并吞掉点击
    auto mask = LayerColor::create(Color4B(0, 0, 0, 190));
    DisplaySettings::coverScreen(mask);
    _newGameDialog->addChild(mask, 0);

    auto maskListener = EventListenerTouchOneByOne::create();
    maskListener->setSwallowTouches(true);
    maskListener->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(maskListener, mask);
    _newGameMask = maskListener;

    // 面板
    auto panel = LayerColor::create(Color4B(Theme::panel()), 460, 240);
    panel->setPosition(origin.x + 250.0f, origin.y + 200.0f);
    _newGameDialog->addChild(panel, 1);

    auto border = DrawNode::create();
    border->drawRect(Vec2(origin.x + 250.0f, origin.y + 200.0f),
                     Vec2(origin.x + 710.0f, origin.y + 440.0f),
                     Color4F(Color3B(96, 90, 78)));
    _newGameDialog->addChild(border, 2);

    auto title = Theme::label("开始新游戏？", Theme::font(), 26);
    title->setColor(Theme::gold());
    title->setPosition(origin.x + 480.0f, origin.y + 402.0f);
    _newGameDialog->addChild(title, 3);

    auto body = Theme::label("当前有未完成的进度，\n开始新游戏会放弃它。",
                                            Theme::font(), 18);
    body->setColor(Theme::text());
    body->setPosition(origin.x + 480.0f, origin.y + 330.0f);
    _newGameDialog->addChild(body, 3);

    // 确认：删存档 -> 关弹框 -> 进选角
    auto okLabel = Theme::label("放弃进度，开始新游戏", Theme::font(), 20);
    okLabel->setColor(Theme::hp());          // 危险操作用红色
    auto okItem = Theme::menuItem(okLabel, [this](Ref*) {
        const bool cleared = GameManager::getInstance().clearSavedRun();
        hideNewGameConfirm();
        if (!cleared)
        {
            if (_saveHint != nullptr)
            {
                _saveHint->setString("无法删除原存档，请检查文件权限或占用情况后重试。");
            }
            return;
        }
        SceneRouter::goTo(GameState::CHARACTER);
    });

    auto cancelLabel = Theme::label("取消", Theme::font(), 20);
    cancelLabel->setColor(Theme::text());
    auto cancelItem = Theme::menuItem(cancelLabel, [this](Ref*) {
        hideNewGameConfirm();
    });

    _newGameMenu = Menu::create(okItem, cancelItem, nullptr);
    _newGameMenu->setPosition(Vec2::ZERO);
    okItem->setPosition(origin.x + 370.0f, origin.y + 252.0f);
    cancelItem->setPosition(origin.x + 590.0f, origin.y + 252.0f);
    _newGameDialog->addChild(_newGameMenu, 3);

    // 初始隐藏：可见性、菜单、遮罩监听三样一起关
    _newGameDialog->setVisible(false);
    _newGameMenu->setEnabled(false);
    _newGameMask->setEnabled(false);
}

void MainMenuScene::showNewGameConfirm()
{
    if (_newGameDialog == nullptr)
    {
        return;
    }

    _newGameDialog->setVisible(true);
    _newGameMenu->setEnabled(true);
    _newGameMask->setEnabled(true);
}

void MainMenuScene::hideNewGameConfirm()
{
    if (_newGameDialog == nullptr)
    {
        return;
    }

    _newGameDialog->setVisible(false);
    _newGameMenu->setEnabled(false);
    _newGameMask->setEnabled(false);
}

void MainMenuScene::onStartGame(Ref* sender)
{
    Sound::sfx("click");
    CC_UNUSED_PARAM(sender);

    // 有存档：先问一句，别直接把人家进度冲掉
    if (GameManager::getInstance().hasSavedRun())
    {
        showNewGameConfirm();
        return;
    }

    SceneRouter::goTo(GameState::CHARACTER);
}

void MainMenuScene::onLanGame(Ref* sender)
{
    Sound::sfx("click");
    CC_UNUSED_PARAM(sender);
    SceneRouter::goTo(GameState::LAN_LOBBY);
}

void MainMenuScene::onQuit(Ref* sender)
{
    Sound::sfx("click");
    CC_UNUSED_PARAM(sender);
    Director::getInstance()->end();
}

void MainMenuScene::onKeyPressed(EventKeyboard::KeyCode keyCode, Event* event)
{
    CC_UNUSED_PARAM(event);

    // 新游戏确认框开着时，只响应 Esc
    if (_newGameDialog != nullptr && _newGameDialog->isVisible())
    {
        if (keyCode == EventKeyboard::KeyCode::KEY_ESCAPE)
        {
            hideNewGameConfirm();
        }
        return;
    }

    if (keyCode == EventKeyboard::KeyCode::KEY_SPACE ||
        keyCode == EventKeyboard::KeyCode::KEY_ENTER ||
        keyCode == EventKeyboard::KeyCode::KEY_KP_ENTER)
    {
        onStartGame(nullptr);
    }
    else if (keyCode == EventKeyboard::KeyCode::KEY_ESCAPE)
    {
        // 设置面板打开时，Esc 先关面板
        if (_settingsPanel != nullptr && _settingsPanel->isVisible())
        {
            hideSettings();
            return;
        }
        onQuit(nullptr);
    }
}
