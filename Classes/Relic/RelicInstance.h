#ifndef RELIC_INSTANCE_H
#define RELIC_INSTANCE_H

#include <string>

using RelicId = std::string;

struct RelicInstance
{
    RelicId defId;
    int counter = 0;     // 累计计数，随玩家冒险状态保留
    bool used = false;  // 当前战斗中是否已触发
};

#endif // RELIC_INSTANCE_H
