#include "AppDelegate.h"
#include "Scenes/MainMenuScene.h"
#include "Card/CardDatabase.h"
#include "Enemy/EnemyDatabase.h"
#include "Relic/RelicDatabase.h"
#include "UI/DisplaySettings.h"

USING_NS_CC;

// 设计分辨率：横屏 960x640
static cocos2d::Size designResolutionSize = cocos2d::Size(960, 640);

AppDelegate::AppDelegate()
{
}

AppDelegate::~AppDelegate()
{
}

// 设置 OpenGL 上下文属性：red, green, blue, alpha, depth, stencil, multisamples
void AppDelegate::initGLContextAttrs()
{
    GLContextAttrs glContextAttrs = {8, 8, 8, 8, 24, 8, 0};
    GLView::setGLContextAttrs(glContextAttrs);
}

static int register_all_packages()
{
    return 0;
}

bool AppDelegate::applicationDidFinishLaunching()
{
    auto director = Director::getInstance();
    auto glview = director->getOpenGLView();
    if (!glview)
    {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
        glview = GLViewImpl::createWithRect("杀戮尖塔",
                                            cocos2d::Rect(0, 0, designResolutionSize.width, designResolutionSize.height));
#else
        glview = GLViewImpl::create("杀戮尖塔");
#endif
        director->setOpenGLView(glview);
    }

    director->setDisplayStats(false);   // 关闭左下角调试信息，避免压住牌堆 UI
    director->setAnimationInterval(1.0f / 120);

    glview->setDesignResolutionSize(designResolutionSize.width, designResolutionSize.height,
                                    ResolutionPolicy::SHOW_ALL);

    // 恢复上次的窗口 / 全屏选择
    DisplaySettings::applySaved();

    register_all_packages();

    // 卡牌表：启动时加载一次（index.json 里列出每个角色的卡池文件）
    if (!CardDatabase::instance().load("data/cards/index.json")) {
        CCLOG("[App] 卡牌表加载失败，检查 Resources/data/cards/index.json");
    }

    // 敌人表：同一套索引式加载
    if (!EnemyDatabase::instance().load("data/enemies/index.json")) {
        CCLOG("[App] 敌人表加载失败，检查 Resources/data/enemies/index.json");
    }

    if (!RelicDatabase::instance().load("data/relics/index.json")) {
        CCLOG("[App] 遗物表加载失败，检查 Resources/data/relics/index.json");
    }

    auto scene = MainMenuScene::createScene();
    director->runWithScene(scene);

    return true;
}

void AppDelegate::applicationDidEnterBackground()
{
    Director::getInstance()->stopAnimation();
}

void AppDelegate::applicationWillEnterForeground()
{
    Director::getInstance()->startAnimation();
}
