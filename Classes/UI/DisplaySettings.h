#ifndef SHATTERED_SPIRE_UI_DISPLAY_SETTINGS_H
#define SHATTERED_SPIRE_UI_DISPLAY_SETTINGS_H

/**
 * @brief 显示设置：窗口 / 全屏。
 *
 * 只做两件事：立刻切换窗口模式、把选择存进 UserDefault。
 * 具体怎么切是引擎的事（GLViewImpl::setFullscreen / setWindowed）。
 */
namespace DisplaySettings
{
    bool isFullscreen();

    // 应用并保存（下次启动由 applySaved() 恢复）
    void apply(bool fullscreen);

    // 启动时调用：恢复上次的选择
    void applySaved();
}

#endif // SHATTERED_SPIRE_UI_DISPLAY_SETTINGS_H
