#ifndef SHATTERED_SPIRE_UI_DISPLAY_SETTINGS_H
#define SHATTERED_SPIRE_UI_DISPLAY_SETTINGS_H

#include "platform/CCPlatformConfig.h"

namespace cocos2d { class Node; class Sprite; class LayerColor; }

namespace DisplaySettings
{
    // Alternate mode is fullscreen on Windows and extra padding on Android.
    bool alternateMode();
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
    void surfaceChanged(int width, int height);
#endif

    // Keep game coordinates local to a centered 960 x 640 canvas.
    void centerContent(cocos2d::Node* layer);
    void coverScreen(cocos2d::Sprite* image);
    void coverScreen(cocos2d::LayerColor* fill);

    // 应用并保存（下次启动由 applySaved() 恢复）
    void apply(bool alternate);

    // 启动时调用：恢复上次的选择
    void applySaved();
}

#endif // SHATTERED_SPIRE_UI_DISPLAY_SETTINGS_H
