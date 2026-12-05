#pragma once

#include <cstdint>

enum class CardId : std::uint16_t {
    NONE = 0,      //表示无效卡牌

    STRIKE = 1,
    DEFEND = 2,
    POISON_NEEDLE = 3,
    POISON_BLADE = 4,

    COUNT = 5     //哨兵节点
};
