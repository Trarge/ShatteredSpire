// 实现能够由cardInstance查找到cardDef里面的牌，以及实现卡的特殊效果
#ifndef CARDDATABASE_H
#define CARDDATABASE_H
#include "CardDef.h"

#include <cstddef>
#include <vector>

class CardDatabase final {
public:
    // 只读访问全部卡牌数据
    static const std::vector<CardDef>& all();

    // 按 ID 查询卡牌
    static const CardDef& get(CardId id);

    // 判断 ID 是否存在
    static bool contains(CardId id);

    // 返回卡牌数量
    static std::size_t size();

private:
    // 真实卡牌数据，只允许本类内部访问
    static const std::vector<CardDef> cards_;
};


#endif
