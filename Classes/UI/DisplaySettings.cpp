#include "UI/DisplaySettings.h"

#include "cocos2d.h"
#include <algorithm>
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
#include <jni.h>
#endif

USING_NS_CC;

namespace
{
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
    const char* kKey = "display_mobile_padding";
    int insetX = 0, insetY = 0;
    bool mobileReady = false;
    bool padded = false;
#else
    const char* kKey = "display_fullscreen";
#endif
    const int   kWindowWidth  = 960;
    const int   kWindowHeight = 640;

    const char* kCanvasChanged = "spire.canvas.changed";

    Vec2 canvasOffset()
    {
        const auto size = Director::getInstance()->getVisibleSize();
        return Vec2((size.width - kWindowWidth) * 0.5f, (size.height - kWindowHeight) * 0.5f);
    }

    void bindLayout(Node* target, const std::function<void()>& layout)
    {
        layout();
        auto listener = EventListenerCustom::create(kCanvasChanged,
            [layout](EventCustom*) { layout(); });
        target->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, target);
    }

    void resizeCanvas()
    {
        auto director = Director::getInstance();
        auto view = director->getOpenGLView();
        const auto frame = view->getFrameSize();
        if (frame.width <= 0 || frame.height <= 0) return;
        Size usable = frame;
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
        // Mirror the larger inset so a cutout on either end leaves the controls centered.
        usable.width -= 2 * std::min(float(insetX), frame.width * 0.2f);
        usable.height -= 2 * std::min(float(insetY), frame.height * 0.2f);
        if (padded) usable = Size(usable.width * 0.92f, usable.height * 0.92f);
#endif
        const float scale = std::min(usable.width / kWindowWidth, usable.height / kWindowHeight);
        // Both axes use the same scale. Only the extra space around the UI changes.
        view->setDesignResolutionSize(frame.width / scale, frame.height / scale, ResolutionPolicy::EXACT_FIT);
        director->setViewport();
        director->getEventDispatcher()->dispatchCustomEvent(kCanvasChanged);
    }

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
    int currentMonitor(int x, int y, int width, int height)
    {
        int count = 0, best = 0, largest = 0;
        auto monitors = glfwGetMonitors(&count);
        for (int i = 0; i < count; ++i)
        {
            const auto mode = glfwGetVideoMode(monitors[i]);
            if (!mode) continue;
            int left, top;
            glfwGetMonitorPos(monitors[i], &left, &top);
            const int w = std::min(x + width, left + mode->width) - std::max(x, left);
            const int h = std::min(y + height, top + mode->height) - std::max(y, top);
            if (w > 0 && h > 0 && w * h > largest)
            {
                largest = w * h;
                best = i;
            }
        }
        return best;
    }
#endif
}

#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
extern "C" JNIEXPORT void JNICALL
Java_com_shatteredspire_AppActivity_nativeSafeInsets(JNIEnv*, jclass, jint x, jint y)
{
    if (insetX == x && insetY == y) return;
    insetX = x;
    insetY = y;
    if (mobileReady) resizeCanvas();
}
#endif

namespace DisplaySettings
{
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
    void surfaceChanged(int width, int height)
    {
        auto view = Director::getInstance()->getOpenGLView();
        if (!view || width <= 0 || height <= 0) return;
        view->setFrameSize(width, height);
        resizeCanvas();
    }
#endif

    void centerContent(Node* layer)
    {
        layer->setContentSize(Size(kWindowWidth, kWindowHeight));
        bindLayout(layer, [layer]() { layer->setPosition(canvasOffset()); });
    }

    void coverScreen(Sprite* image)
    {
        bindLayout(image, [image]() {
            const auto screen = Director::getInstance()->getVisibleSize();
            const auto art = image->getContentSize();
            image->setScale(std::max(screen.width / art.width, screen.height / art.height));
            image->setPosition(kWindowWidth * 0.5f, kWindowHeight * 0.5f);
        });
    }

    void coverScreen(LayerColor* fill)
    {
        bindLayout(fill, [fill]() {
            fill->setContentSize(Director::getInstance()->getVisibleSize());
            fill->setPosition(-canvasOffset());
        });
    }

    bool alternateMode()
    {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
        auto* view = dynamic_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
        return view != nullptr && view->isFullscreen();
#elif (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
        return padded;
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

        if (view->isFullscreen() == fullscreen) return;
        auto window = view->getWindow();
        if (!window) return;

        static int x = 0, y = 0, width = kWindowWidth, height = kWindowHeight;
        static bool saved = false;
        if (fullscreen)
        {
            glfwGetWindowPos(window, &x, &y);
            glfwGetWindowSize(window, &width, &height);
            saved = width > 0 && height > 0;
            view->setFullscreen(currentMonitor(x, y, width, height));
        }
        else
        {
            view->setWindowed(saved ? width : kWindowWidth, saved ? height : kWindowHeight);
            if (saved) glfwSetWindowPos(window, x, y);
        }
        // Reapply the logical canvas even when GLFW skips a same-size resize event.
        resizeCanvas();
        fullscreen = view->isFullscreen();
#elif (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
        padded = fullscreen;
        resizeCanvas();
#else
        (void)fullscreen;
#endif
        UserDefault::getInstance()->setBoolForKey(kKey, fullscreen);
        UserDefault::getInstance()->flush();
    }

    void applySaved()
    {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
        Director::getInstance()->getEventDispatcher()->addCustomEventListener(
            GLViewImpl::EVENT_WINDOW_RESIZED, [](EventCustom*) { resizeCanvas(); });
        resizeCanvas();
#elif (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
        padded = UserDefault::getInstance()->getBoolForKey(kKey, false);
        mobileReady = true;
        resizeCanvas();
        return;
#endif
        if (UserDefault::getInstance()->getBoolForKey(kKey, false))
        {
            apply(true);
        }
    }
}
