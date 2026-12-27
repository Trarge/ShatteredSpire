#ifndef SHATTERED_SPIRE_UI_THEME_H
#define SHATTERED_SPIRE_UI_THEME_H

#include "cocos2d.h"

/**
 * @brief 全局界面风格常量：颜色、字体、常用尺寸。
 *
 * 为什么单独放一个头文件：
 *   界面里最怕「同一个金色在 8 个文件里各写一遍 RGB」，改一次要改 8 处。
 *   所有颜色/字体只在这里定义，场景里只写 Theme::gold()。
 *
 * 注意：中文必须用系统里存在的中文字体（微软雅黑），
 *       Arial 不含中文字形，会渲染成方块。
 */
namespace Theme
{
    inline const char* font() { return "Microsoft YaHei"; }

    // 项目自带字体（Noto Sans SC，SIL OFL 许可）：Win32 / Android 用同一套字形，避免 Android 上落回默认字体。
    inline const char* fontFile() { return "fonts/NotoSansSC-Regular.otf"; }

    // 统一的 Label 创建入口：优先 TTF（自带 Noto Sans SC），失败时退回系统字体。
    constexpr float textScale = 0.5f;

    inline cocos2d::Label* makeLabel(const std::string& text, const char* path,
                                    const char* fallback, float size)
    {
        const float pixels = size / textScale;
        auto* files = cocos2d::FileUtils::getInstance();
        auto* result = files->isFileExist(path)
            ? cocos2d::Label::createWithTTF(text, path, pixels) : nullptr;
        if (!result && std::string(path) != fontFile() && files->isFileExist(fontFile()))
            result = cocos2d::Label::createWithTTF(text, fontFile(), pixels);
        if (!result)
            result = cocos2d::Label::createWithSystemFont(text, fallback, pixels);
        result->setScale(textScale);
        return result;
    }

    inline cocos2d::Label* label(const std::string& text, const char* fallback, float size)
    {
        return makeLabel(text, fontFile(), fallback, size);
    }

    inline cocos2d::Label* battleLabel(const std::string& text, float size, bool bold = false)
    {
        return makeLabel(text, bold ? "fonts/NotoSansSC-Bold.otf" : "fonts/NotoSansSC-Medium.otf",
                         font(), size);
    }

    inline cocos2d::Size displayedSize(cocos2d::Node* label)
    {
        const auto& size = label->getContentSize();
        return cocos2d::Size(size.width * label->getScaleX(), size.height * label->getScaleY());
    }

    // Cocos measures the unscaled label when creating a menu item.
    inline cocos2d::MenuItemLabel* menuItem(cocos2d::Label* label, const cocos2d::ccMenuCallback& callback)
    {
        auto* item = cocos2d::MenuItemLabel::create(label, callback);
        item->setContentSize(displayedSize(label));
        return item;
    }

    // ---- 颜色 ----
    inline cocos2d::Color3B bg()      { return cocos2d::Color3B(20, 18, 28); }
    inline cocos2d::Color3B panel()   { return cocos2d::Color3B(34, 31, 45); }
    inline cocos2d::Color3B text()    { return cocos2d::Color3B(230, 226, 216); }
    inline cocos2d::Color3B dim()     { return cocos2d::Color3B(150, 146, 160); }
    inline cocos2d::Color3B gold()    { return cocos2d::Color3B(226, 196, 120); }
    inline cocos2d::Color3B hp()      { return cocos2d::Color3B(198, 76, 76); }
    inline cocos2d::Color3B block()   { return cocos2d::Color3B(96, 148, 200); }
    inline cocos2d::Color3B energy()  { return cocos2d::Color3B(240, 180, 70); }
    inline cocos2d::Color3B good()    { return cocos2d::Color3B(120, 200, 160); }

    // ---- 设计分辨率（与 AppDelegate 保持一致）----
    inline float designWidth()  { return 960.0f; }
    inline float designHeight() { return 640.0f; }
}

#endif // SHATTERED_SPIRE_UI_THEME_H
