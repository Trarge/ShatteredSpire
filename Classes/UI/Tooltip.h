#ifndef SHATTERED_SPIRE_UI_TOOLTIP_H
#define SHATTERED_SPIRE_UI_TOOLTIP_H

#include "cocos2d.h"
#include <string>

/**
 * @brief 通用悬停提示：一个小面板，显示标题 + 说明。
 *
 * 用法：
 *   tooltip->show("力量", "每层使攻击伤害 +1", 鼠标附近的坐标);
 *   tooltip->hide();
 *
 * 面板会自动避开屏幕边缘（靠近右边就往左弹，靠近上边就往下弹）。
 */
class Tooltip : public cocos2d::Node
{
public:
    static Tooltip* create();

    // owner：谁触发的提示。多个组件同时监听鼠标时，避免 A 的"移出"把 B 的提示关掉
    void show(const std::string& title, const std::string& body,
              const cocos2d::Vec2& anchor, const void* owner);
    void hideFrom(const void* owner);   // 只有当前提示属于 owner 时才关

private:
    bool init() override;

    cocos2d::LayerColor* _bg = nullptr;
    cocos2d::DrawNode*   _border = nullptr;
    cocos2d::Label*      _title = nullptr;
    cocos2d::Label*      _body = nullptr;
    const void*          _owner = nullptr;
};

#endif // SHATTERED_SPIRE_UI_TOOLTIP_H
