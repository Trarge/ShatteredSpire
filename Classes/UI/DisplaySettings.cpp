#include "UI/DisplaySettings.h"

#include "cocos2d.h"

USING_NS_CC;

namespace
{
    const char* kKey = "display_fullscreen";
    const int   kWindowWidth  = 960;
    const int   kWindowHeight = 640;
}

namespace DisplaySettings
{
    bool isFullscreen()
    {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
        auto* view = dynamic_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
        return view != nullptr && view->isFullscreen();
#else
        return false;   // Android 等移动平台没有窗口全屏/窗口化切换
#endif
    }

    void apply(bool fullscreen)
    {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
        auto* view = dynamic_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
        if (view == nullptr)
        {
            return;
        }

        if (fullscreen)
        {
            view->setFullscreen();
        }
        else
        {
            view->setWindowed(kWindowWidth, kWindowHeight);
        }
#else
        (void)fullscreen;
#endif
        UserDefault::getInstance()->setBoolForKey(kKey, fullscreen);
        UserDefault::getInstance()->flush();
    }

    void applySaved()
    {
        if (UserDefault::getInstance()->getBoolForKey(kKey, false))
        {
            apply(true);
        }
    }
}
