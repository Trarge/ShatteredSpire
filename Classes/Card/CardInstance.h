#pragma once
#include "CardId.h"
struct CardInstance {
    CardId cardId = CardId::NONE;
    bool upgraded = false;
};
