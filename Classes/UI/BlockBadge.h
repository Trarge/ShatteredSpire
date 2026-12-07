#ifndef SHATTERED_SPIRE_UI_BLOCK_BADGE_H
#define SHATTERED_SPIRE_UI_BLOCK_BADGE_H

#include "cocos2d.h"

/**
 * @brief 护甲徽章：一个蓝色小盾牌，中间写数字（最多三位）。
 *
 * 护甲为 0 时整个徽章隐藏，避免界面上挂着一堆 0。
 * 放在血条左侧，比血条略高一点，视觉上像"护在血条前面"。
 */
class BlockBadge : public cocos2d::Node
{
public:
    static BlockBadge* create();

    void setValue(int value);

private:
    bool init();

    int _value = 0;
    cocos2d::DrawNode* _shape = nullptr;
    cocos2d::Label* _label = nullptr;
};

#endif // SHATTERED_SPIRE_UI_BLOCK_BADGE_H
