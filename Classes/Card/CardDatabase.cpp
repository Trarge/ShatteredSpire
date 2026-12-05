#include "Card/CardDatabase.h"

#include <cstdint>
#include <exception>
#include <stdexcept>

const std::vector<CardDef>& CardDatabase::all() {
    return cards_;
}

const CardDef& CardDatabase::get(CardId id) {
    const auto numericId = static_cast<std::uint16_t>(id);

    if (numericId == 0 || numericId >= static_cast<std::uint16_t>(CardId::COUNT)) {
        throw std::out_of_range("Invalid card id");
    }

    const auto index = static_cast<std::size_t>(numericId - 1);

    const auto& cards = all();

    if (index >= cards.size() || cards[index].id != id) {
        throw std::logic_error( "Card id does not match database index");
    }

    return cards[index];
}

bool CardDatabase::contains(CardId id) {
    try {
        get(id);
        return true;
    }
    catch (const std::out_of_range&) {
        return false;
    }
}

std::size_t CardDatabase::size() {
    return all().size();
}

//privat:
const std::vector<CardDef> CardDatabase::cards_ = {
    {
        CardId::STRIKE,
        "Strike",
        "Deal 6 damage.",
        1,
        CardType::ATTACK,
        TargetType::SINGLE_ENEMY,
        {
            { EffectType::DAMAGE, 6 }
        },
        false
    },
    {
        CardId::DEFEND,
        "Defend",
        "Gain 5 block.",
        1,
        CardType::SKILL,
        TargetType::SELF,
        {
            { EffectType::BLOCK, 5 }
        },
        false
    },
    {
        CardId::POISON_NEEDLE,
        "Poison Needle",
        "Apply 3 poison.",
        1,
        CardType::SKILL,
        TargetType::SINGLE_ENEMY,
        {
            { EffectType::POISON, 3 }
        },
        false
    },
    {
        CardId::POISON_BLADE,
        "Poison Blade",
        "Deal 4 damage and apply 2 poison.",
        1,
        CardType::ATTACK,
        TargetType::SINGLE_ENEMY,
        {
            { EffectType::DAMAGE, 4 },
            { EffectType::POISON, 2 }
        },
        false
    }
};
