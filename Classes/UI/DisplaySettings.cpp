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
        auto* view = dynamic_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
        return view != nullptr && view->isFullscreen();
    }

    void apply(bool fullscreen)
    {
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
