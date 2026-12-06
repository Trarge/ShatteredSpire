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
