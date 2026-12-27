#ifndef SHATTERED_SPIRE_UI_RELIC_BAR_H
#define SHATTERED_SPIRE_UI_RELIC_BAR_H

#include "cocos2d.h"
#include <functional>
#include <vector>

#include "Relic/RelicInstance.h"

using RelicHoverHandler = std::function<void(const std::string& title,
                                             const std::string& body,
                                             const cocos2d::Vec2& worldPos)>;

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

    // 悬停回调：鼠标移到某个遗物图标上时调用；移出时 title 为空
    void setHoverHandler(const RelicHoverHandler& handler) { _onHover = handler; }

private:
    bool init() override;

    void rebuild();

    int iconIndexAt(const cocos2d::Vec2& worldPoint) const;

    std::vector<RelicInstance> _relics;
    cocos2d::Node* _iconLayer = nullptr;
    RelicHoverHandler _onHover;
    void showEffect(int index, const cocos2d::Vec2& point);
    int _tapped = -1;
    int _hoverIndex = -1;
};

#endif // SHATTERED_SPIRE_UI_RELIC_BAR_H
