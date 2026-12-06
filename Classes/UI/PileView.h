#ifndef SHATTERED_SPIRE_UI_PILE_VIEW_H
#define SHATTERED_SPIRE_UI_PILE_VIEW_H

#include "cocos2d.h"
#include <functional>
#include <string>

/**
 * @brief 牌堆的可视化：一叠牌背 + 张数 + 名称。
 *
 * 抽牌堆放左下角、弃牌堆放右下角，点一下可以查看里面有哪些牌。
 * 只负责画和"被点了"，牌堆内容由 Battle 提供。
 */
class PileView : public cocos2d::Node
{
public:
    enum
    {
        kWidth  = 84,
        kHeight = 140,
    };

    static PileView* create(const std::string& name,
                            const cocos2d::Color3B& tint,
                            const std::function<void()>& onClick);

    void setCount(int count);
    void setTouchEnabled(bool enabled);

private:
    bool init(const std::string& name,
              const cocos2d::Color3B& tint,
              const std::function<void()>& onClick);

    void redraw();

    std::string _name;
    cocos2d::Color3B _tint;
    int _count = 0;
    std::function<void()> _onClick;

    cocos2d::DrawNode* _art = nullptr;
    cocos2d::Label* _countLabel = nullptr;
    cocos2d::Label* _nameLabel = nullptr;
    cocos2d::EventListenerTouchOneByOne* _listener = nullptr;
};

#endif // SHATTERED_SPIRE_UI_PILE_VIEW_H
