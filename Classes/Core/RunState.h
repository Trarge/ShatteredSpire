#ifndef RUNSTATE_H
#define RUNSTATE_H
#include <algorithm>
#include <cstdint>
#include <vector>
#include <string>

// 存储整局游戏中的参数（不包括一关之内的参数，如strength等）
struct RunState
{
    std::string characterId;
    int maxHp = 0;
    int hp = 0;
    int gold = 0;
    int floor = 0;
    std::uint32_t seed = 0;

    // 这里等后面card和relic写好了再改
    // std::vector<CardsInstance> deck;
    // std::vector<RelicsInstance> relics;

    void reset(
        const std::string& newCharacterId,
        int initialHp,
        std::uint32_t newseed
    )
    {
        characterId = newCharacterId;

        maxHp = initialHp;
        hp = initialHp;

        gold = 0;
        floor = 1;

        seed = newseed;

        // 后续补充
        // deck.clear();塞入初试牌
        // relics.clear(); 清空遗物列表
    }

    bool isDead() const { 
        return maxHp > 0 && hp <= 0; 
    }

    void takeDamage(int n){
        if(maxHp <= 0 || n <= 0)  return;
        hp = std::max(0, hp - n);
    }
    void heal(int n){
        if(maxHp <= 0 || n <= 0) return;
        hp = std::min(maxHp, hp + n);
        return;
    }
};
#endif
