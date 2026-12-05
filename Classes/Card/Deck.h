#ifndef SHATTERED_SPIRE_CARD_DECK_H
#define SHATTERED_SPIRE_CARD_DECK_H

#include <string>
#include <vector>
#include "Card/CardInstance.h"

// 牌组相关的工具函数（不含战斗中的抽/弃/洗，那些在 Battle 里）
namespace Deck {

// 按角色生成初始牌组：
//   1. 读 data/starting_decks.json 里该角色的配置
//   2. 文件缺失 / 角色没配 / 卡表未加载时，退回内置的兜底牌组
// 每张牌都是独立实例（uid 不同），类型/数值仍由 CardDef 决定。
std::vector<CardInstance> makeStartingDeck(const std::string& characterId);

} // namespace Deck

#endif // SHATTERED_SPIRE_CARD_DECK_H
