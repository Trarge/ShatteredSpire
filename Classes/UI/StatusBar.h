#ifndef SHATTERED_SPIRE_UI_STATUS_BAR_H
#define SHATTERED_SPIRE_UI_STATUS_BAR_H

#include "cocos2d.h"
#include <string>
#include <vector>

/**
 * @brief 状态图标条：把"力量 2 / 易伤 1 / 中毒 3"画成一行小色块。
 *
 * 每个状态是一个 40×22 的小方块，左边一个字、右边层数；
 * 层数为 0 的状态不显示，所以状态越多这一行越长（居中排布）。
 */
struct StatusEntry
{
    std::string name;                 // "力" "敏" "易" "弱" "毒"
    cocos2d::Color3B color;
    int stacks = 0;
};

class StatusBar : public cocos2d::Node
{
public:
    static StatusBar* create();

    void setStatuses(const std::vector<StatusEntry>& entries);

private:
    bool init();

    std::vector<cocos2d::Node*> _items;
};

#endif // SHATTERED_SPIRE_UI_STATUS_BAR_H
