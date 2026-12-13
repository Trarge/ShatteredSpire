#ifndef SHATTERED_SPIRE_UI_STATUS_BAR_H
#define SHATTERED_SPIRE_UI_STATUS_BAR_H

#include "cocos2d.h"
#include <functional>
#include <string>
#include <vector>

/**
 * @brief 状态图标条：把"力量 2 / 易伤 1 / 中毒 3"画成一行小色块。
 *
 * 每个状态是一个 40×22 的小方块，左边一个字、右边层数；
 * 层数为 0 的状态不显示，所以状态越多这一行越长（居中排布）。
 * 鼠标悬停时通过 HoverHandler 把说明交给外面的 Tooltip。
 */
struct StatusEntry
{
    std::string name;                 // "力" "敏" "易" "弱" "毒"（能力牌是单字缩写）
    cocos2d::Color3B color;
    int stacks = 0;
    std::string title;                // 悬停标题（空 = 用 name）
    std::string desc;                 // 悬停说明（空 = 用 describe(name)）
};

using StatusHoverHandler = std::function<void(const std::string& title,
                                              const std::string& body,
                                              const cocos2d::Vec2& worldPos)>;

class StatusBar : public cocos2d::Node
{
public:
    static StatusBar* create();

    void setStatuses(const std::vector<StatusEntry>& entries);

    // 悬停回调：鼠标移到某个状态上时调用；移出时 title 为空
    void setHoverHandler(const StatusHoverHandler& handler) { _onHover = handler; }

    // 状态名 -> 效果说明
    static std::string describe(const std::string& name);

    // 能力牌（GRANT_POWER）-> 状态条目：单字缩写 + 完整名称 + 带层数的说明
    static StatusEntry makePowerEntry(const std::string& powerId, int stacks);

private:
    bool init();

    int itemIndexAt(const cocos2d::Vec2& worldPoint) const;

    std::vector<StatusEntry> _visible;
    std::vector<cocos2d::Node*> _items;
    StatusHoverHandler _onHover;
    int _hoverIndex = -1;
};

#endif // SHATTERED_SPIRE_UI_STATUS_BAR_H
