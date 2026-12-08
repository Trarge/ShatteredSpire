#ifndef SHATTERED_SPIRE_UI_RELIC_BAR_H
#define SHATTERED_SPIRE_UI_RELIC_BAR_H

#include "cocos2d.h"
#include <vector>

#include "Relic/RelicInstance.h"

/**
 * @brief 遗物栏：左上角一排图标，从左往右排列。
 *
 * 只负责显示玩家当前拥有的遗物（RunState::relics）。
 * 列表为空时整个隐藏——遗物系统还没接，等别人发了遗物会自动出现。
 * 现在图标是白色方块占位，之后换成贴图。
 */
class RelicBar : public cocos2d::Node
{
public:
    static RelicBar* create();

    void setRelics(const std::vector<RelicInstance>& relics);

private:
    bool init() override;

    void rebuild();

    std::vector<RelicInstance> _relics;
    cocos2d::Node* _iconLayer = nullptr;
};

#endif // SHATTERED_SPIRE_UI_RELIC_BAR_H
