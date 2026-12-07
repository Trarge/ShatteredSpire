#include "Card/Deck.h"
#include "Card/CardDatabase.h"
#include "cocos2d.h"
#include "json/document.h"

USING_NS_CC;

namespace {

struct DeckEntry {
    std::string id;
    int count = 1;
};

// 内置兜底：json 缺失时也能开局
std::vector<DeckEntry> fallbackDeck(const std::string& characterId){
    return { {"strike", 5}, {"defend", 4}};   // 默认5打击4防御
}

// 从 data/starting_decks.json 读某个角色的初始牌组
bool loadDeckEntries(const std::string& characterId, std::vector<DeckEntry>& out)
{
    const std::string text = FileUtils::getInstance()->getStringFromFile("data/starting_decks.json");
    if (text.empty()) {
        CCLOG("[Deck] 读不到 data/starting_decks.json，使用内置兜底牌组");
        return false;
    }

    rapidjson::Document doc;
    doc.Parse(text.c_str());
    if (doc.HasParseError()) {
        CCLOG("[Deck] starting_decks.json 语法错误 @%u", (unsigned)doc.GetErrorOffset());
        return false;
    }
    if (!doc.IsObject() || !doc.HasMember(characterId.c_str())) {
        CCLOG("[Deck] starting_decks.json 里没有角色 %s，使用内置兜底", characterId.c_str());
        return false;
    }

    const rapidjson::Value& arr = doc[characterId.c_str()];
    if (!arr.IsArray()) {
        CCLOG("[Deck] 角色 %s 的配置必须是数组", characterId.c_str());
        return false;
    }

    for (const auto& item : arr.GetArray()) {
        if (!item.IsObject() || !item.HasMember("id") || !item["id"].IsString()) {
            CCLOG("[Deck] 有一条配置缺少 id，已跳过");
            continue;
        }
        DeckEntry e;
        e.id    = item["id"].GetString();
        e.count = (item.HasMember("count") && item["count"].IsInt()) ? item["count"].GetInt() : 1;
        if (e.count > 0) out.push_back(e);
    }
    return !out.empty();
}

} // namespace

std::vector<CardInstance> Deck::makeStartingDeck(const std::string& characterId)
{
    std::vector<DeckEntry> entries;
    if (!loadDeckEntries(characterId, entries)) {
        entries = fallbackDeck(characterId);
    }

    auto& db = CardDatabase::instance();

    size_t total = 0;
    for (const auto& e : entries) total += static_cast<size_t>(e.count);

    std::vector<CardInstance> deck;
    deck.reserve(total);

    for (const auto& e : entries) {
        // 特殊写法：{"id":"*","count":N} = 整个卡池，每种牌 N 张（测试用）
        if (e.id == "*") {
            std::vector<CardId> ids = db.idsOfPool(characterId);
            if (ids.empty()) ids = db.allIds();
            for (const auto& id : ids) {
                if (!db.find(id)) continue;
                for (int i = 0; i < e.count; ++i) deck.push_back(db.makeInstance(id));
            }
            CCLOG("[Deck] %s 卡池全量：%zu 种 × %d 张", characterId.c_str(), ids.size(), e.count);
            continue;
        }

        const CardDef* def = db.find(e.id);
        if (!def) {                                   // 卡表没加载 / id 拼错，早暴露
            CCLOG("[Deck] 未知卡牌 id: %s（已跳过该条配置）", e.id.c_str());
            continue;
        }
        for (int i = 0; i < e.count; ++i) {
            deck.push_back(db.makeInstance(e.id));    // 每张牌一个独立 uid
        }
    }

    CCLOG("[Deck] %s 初始牌组 %zu 张", characterId.c_str(), deck.size());
    return deck;
}
