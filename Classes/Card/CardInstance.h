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
    int     turnModifier = 0;   // 本回合额外减费（猎手：弃牌减费、子弹时间等；下回合重置）
    bool    freeUntilPlayed = false; // 布局：直到打出前费用为 0
    int     battleDamageModifier = 0; // 本场战斗内的伤害修正（玻璃刀刃每次 -2）
};
#endif
