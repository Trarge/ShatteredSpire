// 对所有卡的信息
#pragma once
#include "CardId.h"
#include <string>
#include <vector>
#include <cstdint>

enum class CardType {
	ATTACK,
	SKILL,
	POWER       //之后再拓展，先留着
};

enum class TargetType {
	SELF,
	SINGLE_ENEMY,
	ALL_ENEMIES
};

enum class EffectType {
	DAMAGE,
	BLOCK,
	POISON,
	DRAW_CARD,
	GAIN_ENERGY
};

struct EffectSpec {
	EffectType type;     //产生的效果
	int amount;			//造成效果的数值
};

//卡牌模版如下

struct CardDef {
	CardId id;
	std::string name;
	std::string description;

	int cost = 0;
	CardType cardType = CardType::ATTACK;
	TargetType targetType = TargetType::SINGLE_ENEMY;

	std::vector<EffectSpec> effects;

	bool exhaust = false;
};