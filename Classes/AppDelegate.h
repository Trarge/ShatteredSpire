// 生命周期代理
#ifndef _APP_DELEGATE_H_
#define _APP_DELEGATE_H_

#include "cocos2d.h"

/**
 * @brief cocos2d 应用代理，负责窗口/GL 上下文与首个场景的初始化。
 */
class AppDelegate : private cocos2d::Application
{
public:
    AppDelegate();
    virtual ~AppDelegate();

    virtual void initGLContextAttrs();

    virtual bool applicationDidFinishLaunching();

    virtual void applicationDidEnterBackground();

    virtual void applicationWillEnterForeground();
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
    void applicationScreenSizeChanged(int width, int height) override;
#endif
};

#endif // _APP_DELEGATE_H_
