#include "Core/CharacterSelect.h"

#include "Character/CharacterDatabase.h"
#include "Core/Rng.h"
#include "cocos2d.h"

USING_NS_CC;

namespace {

// 可供选择的角色（存在且已解锁）
std::vector<std::string> selectableIds()
{
    std::vector<std::string> ids;
    auto& db = CharacterDatabase::instance();
    for (const auto& id : db.allIds()) {
        const CharacterDef* d = db.find(id);
        if (d != nullptr && d->unlocked) ids.push_back(id);
    }
    return ids;
}

bool isValidIndex(int slot, int count)
{
    return slot >= 0 && slot < count;
}

} // namespace

void CharacterSelect::reset(int playerCount, int localIndex, bool allowDuplicates)
{
    if (playerCount < 1) playerCount = 1;
    _selections.assign(static_cast<std::size_t>(playerCount), std::string());
    _allowDuplicates = allowDuplicates;

    if (localIndex < 0) localIndex = 0;
    if (localIndex >= playerCount) localIndex = playerCount - 1;
    _localIndex = localIndex;
}

bool CharacterSelect::setSelection(int slot, const std::string& characterId)
{
    if (!isValidIndex(slot, playerCount())) return false;

    const CharacterDef* def = CharacterDatabase::instance().find(characterId);
    if (def == nullptr || !def->unlocked) {
        CCLOG("[CharacterSelect] 角色不可选: %s", characterId.c_str());
        return false;
    }

    if (!_allowDuplicates) {
        for (int i = 0; i < playerCount(); ++i) {
            if (i != slot && _selections[static_cast<std::size_t>(i)] == characterId) {
                CCLOG("[CharacterSelect] 角色已被其他玩家选择: %s", characterId.c_str());
                return false;
            }
        }
    }

    _selections[static_cast<std::size_t>(slot)] = characterId;
    return true;
}

void CharacterSelect::clearSelection(int slot)
{
    if (!isValidIndex(slot, playerCount())) return;
    _selections[static_cast<std::size_t>(slot)].clear();
}

const std::string& CharacterSelect::selectionOf(int slot) const
{
    static const std::string empty;
    if (!isValidIndex(slot, playerCount())) return empty;
    return _selections[static_cast<std::size_t>(slot)];
}

int CharacterSelect::chosenCount() const
{
    int n = 0;
    for (const auto& s : _selections) {
        if (!s.empty()) ++n;
    }
    return n;
}

void CharacterSelect::randomFill(Rng& rng)
{
    const std::vector<std::string> pool = selectableIds();
    if (pool.empty()) return;

    for (int slot = 0; slot < playerCount(); ++slot) {
        auto& cur = _selections[static_cast<std::size_t>(slot)];
        if (!cur.empty()) continue;

        std::vector<std::string> candidates = pool;
        if (!_allowDuplicates) {
            // 去掉其他槽位已经选过的
            std::vector<std::string> filtered;
            for (const auto& id : candidates) {
                bool taken = false;
                for (int i = 0; i < playerCount(); ++i) {
                    if (i != slot && _selections[static_cast<std::size_t>(i)] == id) { taken = true; break; }
                }
                if (!taken) filtered.push_back(id);
            }
            candidates.swap(filtered);
        }
        if (candidates.empty()) continue;

        cur = candidates[static_cast<std::size_t>(rng.range(0, static_cast<int>(candidates.size()) - 1))];
    }
}

std::vector<std::string> CharacterSelect::buildCharacterIds() const
{
    std::vector<std::string> ids;
    if (!isComplete()) return ids;

    ids.reserve(_selections.size());
    for (const auto& s : _selections) ids.push_back(s);
    return ids;
}
