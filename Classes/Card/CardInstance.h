#ifndef CARDINSTANCE_H
#define CARDINSTANCE_H

#include <string>

using CardId = std::string;     // 用string存储卡牌名称

struct CardInstance
{
    CardId  defId;
    bool    upgraded = false;
    int     constModifier = 0;  // 战斗内减费（血债血偿等；逃跑/新战斗重置）
    uint32_t uid = 0;           // 唯一查询卡牌的方式
};
#endif
