#include "Card/CardDatabase.h"
#include <cocos2d.h>
#include "json/document.h"
#include "json/error/en.h"      // GetParseError_En：把解析错误码转成可读文字

using namespace cocos2d;

// 将json文件转化为牌组
namespace{
    bool toCardType(const std::string& s, CardType& out){
        static const std::unordered_map<std::string, CardType> t = {
            {"ATTACK", CardType::ATTACK },  {"SKILL", CardType::SKILL},
            {"POWER",  CardType::POWER},  {"STATUS", CardType::STATUS},
            {"CURSE",  CardType::CURSE}, 
        };
        auto it = t.find(s);
        if(it == t.end())   return false;
        out = it->second;
        return true;
    }

    bool toCardRarity(const std::string& s, CardRarity& out) {
        static const std::unordered_map<std::string, CardRarity> t = {
            {"BASIC", CardRarity::BASIC}, {"COMMON", CardRarity::COMMON},
            {"UNCOMMON", CardRarity::UNCOMMON}, {"RARE", CardRarity::RARE},
        };
        auto it = t.find(s); if (it == t.end()) return false; out = it->second; return true;
    }

    bool toTarget(const std::string& s, TargetType& out) {
        static const std::unordered_map<std::string, TargetType> t = {
            {"NONE", TargetType::NONE}, {"SELF", TargetType::SELF},
            {"SINGLE_ENEMY", TargetType::SINGLE_ENEMY},
            {"ALL_ENEMY", TargetType::ALL_ENEMY}, {"RANDOM_ENEMY", TargetType::RANDOM_ENEMY},
        };
        auto it = t.find(s); if (it == t.end()) return false; out = it->second; return true;
    }

    bool toEffectType(const std::string& s, EffectType& out) {
        static const std::unordered_map<std::string, EffectType> t = {
            {"DAMAGE", EffectType::DAMAGE}, {"BLOCK", EffectType::BLOCK},
            {"DRAW", EffectType::DRAW}, {"GAIN_ENERGY", EffectType::GAIN_ENERGY},
            {"APPLY_STATUS", EffectType::APPLY_STATUS}, {"HEAL", EffectType::HEAL},
            {"TRANSFORM", EffectType::TRANSFORM},
            {"DELIVER", EffectType::DELIVER},
            {"GRANT_POWER", EffectType::GRANT_POWER},
            {"EXHAUST_HAND", EffectType::EXHAUST_HAND},
            {"ADD_CARD", EffectType::ADD_CARD},
            {"DOUBLE", EffectType::DOUBLE},
            {"GROW", EffectType::GROW},
            {"LOCK", EffectType::LOCK},
            {"UPGRADE_HAND", EffectType::UPGRADE_HAND},
            {"PLAY_TOP", EffectType::PLAY_TOP},
            {"RETURN_DISCARD_TOP", EffectType::RETURN_DISCARD_TOP},
            {"PUT_BACK", EffectType::PUT_BACK},
            {"EXHUME", EffectType::EXHUME},
            {"COPY_HAND_CARD", EffectType::COPY_HAND_CARD},
            {"THORNS", EffectType::THORNS},
            {"DISCARD", EffectType::DISCARD},
            {"DISCARD_DRAW", EffectType::DISCARD_DRAW},
            {"DRAW_TO_HAND_SIZE", EffectType::DRAW_TO_HAND_SIZE},
            {"NEXT_TURN", EffectType::NEXT_TURN},
            {"MULTIPLY_POISON", EffectType::MULTIPLY_POISON},
            {"CHOKE", EffectType::CHOKE},
            {"CORPSE_EXPLOSION", EffectType::CORPSE_EXPLOSION},
            {"ESCAPE_PLAN", EffectType::ESCAPE_PLAN},
            {"STORM_OF_STEEL", EffectType::STORM_OF_STEEL},
            {"MALAISE", EffectType::MALAISE},
            {"BULLET_TIME", EffectType::BULLET_TIME},
            {"SETUP", EffectType::SETUP},
            {"NIGHTMARE", EffectType::NIGHTMARE},
            {"DOPPELGANGER", EffectType::DOPPELGANGER},
            {"NEXT_TURN_DOUBLE_DAMAGE", EffectType::NEXT_TURN_DOUBLE_DAMAGE},
            {"ALCHEMIZE", EffectType::ALCHEMIZE},
        };
        auto it = t.find(s); if (it == t.end()) return false; out = it->second; return true;
    }

    bool toStatus(const std::string& s, StatusType& out) {
        static const std::unordered_map<std::string, StatusType> t = {
            {"STRENGTH", StatusType::STRENGTH}, {"DEXTERITY", StatusType::DEXTERITY},
            {"VULNERABLE", StatusType::VULNERABLE}, {"WEAK", StatusType::WEAK},
            {"POISON", StatusType::POISON},
        };
        auto it = t.find(s); if (it == t.end()) return false; out = it->second; return true;
    }

    bool toKeyword(const std::string& s, CardKeyword& out) {
        static const std::unordered_map<std::string, CardKeyword> t = {
            {"EXHAUST",    CardKeyword::EXHAUST},
            {"ETHEREAL",   CardKeyword::ETHEREAL},
            {"UNPLAYABLE", CardKeyword::UNPLAYABLE},
            {"XCOST",      CardKeyword::XCOST},
            {"INNATE",     CardKeyword::INNATE},
        };
        auto it = t.find(s); if (it == t.end()) return false; out = it->second; return true;
    }

    // ---- 带默认值的字段读取（缺失就用默认，类型不对也算缺失）----
    std::string getStr(const rapidjson::Value& v, const char* k, const std::string& def = "") {
        if (!v.IsObject() || !v.HasMember(k) || !v[k].IsString()) return def;
        return v[k].GetString();
    }
    int getInt(const rapidjson::Value& v, const char* k, int def) {
        if (!v.IsObject() || !v.HasMember(k) || !v[k].IsInt()) return def;
        return v[k].GetInt();
    }
    bool getBool(const rapidjson::Value& v, const char* k, bool def) {
        if (!v.IsObject() || !v.HasMember(k) || !v[k].IsBool()) return def;
        return v[k].GetBool();
    }

    bool parseEffect(const rapidjson::Value& j, TargetType cardTarget, CardEffect& e, std::string& err) {
        if (!toEffectType(getStr(j, "type", ""), e.type)) { err = "未知 effect.type"; return false; }

        e.value         = getInt(j, "value", 0);
        e.valueUpgraded = getInt(j, "valueUpgraded", -1);   // -1 = 不随升级变化
        e.times         = std::max(1, getInt(j, "times", 1));
        e.duration      = getInt(j, "duration", 0);          // 0 = 永久/按层数
        e.attribute     = getStr(j, "attribute", "");        // TRANSFORM：要改的属性名
        e.valueFrom     = getStr(j, "valueFrom", "");        // DAMAGE：动态数值来源（BLOCK 等）
        e.pile          = getStr(j, "pile", "");             // ADD_CARD：DRAW / DISCARD / HAND
        e.timesFromX    = getBool(j, "timesFromX", false);   // X 费牌：times = X
        e.timesUpgraded = getInt(j, "timesUpgraded", -1);     // 升级后的段数（重刃）
        e.condition     = getStr(j, "condition", "");          // 效果条件

        if (!j.HasMember("target"))       e.target = cardTarget;          // 缺省跟随整张牌
        else if (!toTarget(getStr(j, "target", ""), e.target)) { err = "未知 effect.target"; return false; }

        if (!j.HasMember("status"))       e.status = StatusType::STRENGTH;
        else if (!toStatus(getStr(j, "status", ""), e.status)) { err = "未知 effect.status"; return false; }

        return true;
    }

    bool parseCard(const rapidjson::Value& j, CardDef& d, std::string& err) {
        if (!j.IsObject()) { err = "不是 JSON 对象"; return false; }

        d.uid = getStr(j, "uid");
        if (d.uid.empty()) { err = "缺少 uid"; return false; }

        d.name        = getStr(j, "name", d.uid);
        d.description = getStr(j, "description");
        d.cost        = getInt(j, "cost", 1);
        d.costUpgraded= getInt(j, "costUpgraded", -1);
        d.canUpgrade  = getBool(j, "canUpgrade", true);
        d.condition   = getStr(j, "condition", "");            // 可打出条件（碰撞）

        // 关键字："keywords": ["EXHAUST", "ETHEREAL", "UNPLAYABLE", "XCOST"]
        d.keywords = 0;
        if (j.HasMember("keywords")) {
            if (!j["keywords"].IsArray()) { err = "keywords 不是数组"; return false; }
            for (const auto& jk : j["keywords"].GetArray()) {
                CardKeyword kw;
                if (!jk.IsString() || !toKeyword(jk.GetString(), kw)) {
                    err = std::string("未知 keyword：") + (jk.IsString() ? jk.GetString() : "?");
                    return false;
                }
                d.setKeyword(kw);
            }
        }
        d.keywordsUpgraded = d.keywords;
        d.hasKeywordsUpgraded = false;
        if (j.HasMember("keywordsUpgraded")) {
            if (!j["keywordsUpgraded"].IsArray()) { err = "keywordsUpgraded 不是数组"; return false; }
            d.keywordsUpgraded = 0;
            d.hasKeywordsUpgraded = true;
            for (const auto& jk : j["keywordsUpgraded"].GetArray()) {
                CardKeyword kw;
                if (!jk.IsString() || !toKeyword(jk.GetString(), kw)) {
                    err = std::string("未知 keyword：") + (jk.IsString() ? jk.GetString() : "?");
                    return false;
                }
                d.keywordsUpgraded |= static_cast<std::uint32_t>(kw);
            }
        }
        d.pool        = getStr(j, "pool", "");      // 空 = 用文件名当卡池

        if (!toCardType(getStr(j, "type", ""), d.type))     { err = "未知 type"; return false; }
        if (!toCardRarity(getStr(j, "rarity", ""), d.rarity)) { err = "未知 rarity"; return false; }
        if (!toTarget(getStr(j, "target", ""), d.target))   { err = "未知 target"; return false; }

        if (!j.HasMember("effects") || !j["effects"].IsArray() || j["effects"].Empty()) {
            err = "effects 缺失或为空"; return false;
        }
        for (const auto& je : j["effects"].GetArray()) {
            CardEffect e;
            if (!parseEffect(je, d.target, e, err)) return false;
            d.effects.push_back(e);
        }
        return true;
    }  
}   // namespace

CardDatabase& CardDatabase::instance(){
    static CardDatabase db;
    return db;
}

// 读 index.json，按 files 顺序逐个加载
bool CardDatabase::load(const std::string& indexPath){
    _defs.clear();
    _order.clear();
    _byPool.clear();
    _loaded = false;

    const std::string text = FileUtils::getInstance()->getStringFromFile(indexPath);
    if(text.empty()){
        CCLOG("[CardDatabase] 读不到索引文件: %s", indexPath.c_str());
        return false;
    }

    rapidjson::Document doc;
    doc.Parse(text.c_str());
    if (doc.HasParseError()) {
        CCLOG("[CardDatabase] %s JSON 语法错误 @%u : %s", indexPath.c_str(),
              (unsigned)doc.GetErrorOffset(),
              rapidjson::GetParseError_En(doc.GetParseError()));
        return false;
    }
    if (!doc.IsObject() || !doc.HasMember("files") || !doc["files"].IsArray()) {
        CCLOG("[CardDatabase] %s 格式错误，应为 {\"files\":[\"...json\"]}", indexPath.c_str());
        return false;
    }

    // 目录前缀："data/cards/index.json" -> "data/cards/"
    const std::string::size_type slash = indexPath.find_last_of("/\\");
    const std::string dir = (slash == std::string::npos) ? std::string() : indexPath.substr(0, slash + 1);

    // files 里每项可以是：
    //   "ch1_cards.json"                             —— 池名 = 文件名（去扩展名）
    //   { "path": "ch1_cards.json", "pool": "ironclad" } —— 显式指定池名
    for (const auto& f : doc["files"].GetArray()) {
        std::string file;
        std::string pool;

        if (f.IsString()) {
            file = f.GetString();
        } else if (f.IsObject() && f.HasMember("path") && f["path"].IsString()) {
            file        = f["path"].GetString();
            pool        = getStr(f, "pool", "");
        } else {
            CCLOG("[CardDatabase] files 里有无法识别的项，已跳过");
            continue;
        }

        if (file.empty()) { CCLOG("[CardDatabase] files 里有空的 path，已跳过"); continue; }

        if (pool.empty()) {                             // 没指定就用文件名
            pool = file;
            const std::string::size_type dot = pool.find_last_of('.');
            if (dot != std::string::npos) pool = pool.substr(0, dot);
        }

        if (!loadFile(dir + file, pool)) return false;   // 任一文件失败 -> 整体失败
    }

    _loaded = true;
    CCLOG("[CardDatabase] 载入 %zu 张卡，%zu 个卡池 ← %s", _defs.size(), _byPool.size(), indexPath.c_str());
    return true;
}

// 追加一个卡池文件（不清空）
bool CardDatabase::loadMore(const std::string& path, const std::string& defaultPool){
    if (!loadFile(path, defaultPool)) return false;
    _loaded = true;
    return true;
}

// 解析单个卡牌数组文件
bool CardDatabase::loadFile(const std::string& path, const std::string& defaultPool){
    const std::string text = FileUtils::getInstance()->getStringFromFile(path);
    if(text.empty()){
        CCLOG("[CardDatabase] 读不到卡牌文件: %s", path.c_str());
        return false;
    }

    rapidjson::Document doc;
    doc.Parse(text.c_str());
    if (doc.HasParseError()) {
        CCLOG("[CardDatabase] %s JSON 语法错误 @%u : %s", path.c_str(),
              (unsigned)doc.GetErrorOffset(),
              rapidjson::GetParseError_En(doc.GetParseError()));
        return false;
    }
    if (!doc.IsArray()) { CCLOG("[CardDatabase] %s 顶层必须是数组", path.c_str()); return false; }

    for (rapidjson::SizeType i = 0; i < doc.Size(); ++i) {
        CardDef def;
        std::string err;
        if (!parseCard(doc[i], def, err)) {
            CCLOG("[CardDatabase] %s 第 %u 张卡无效（%s）", path.c_str(), (unsigned)i, err.c_str());
            return false;                          // 严格模式：一张坏就整体失败，避免带病运行
        }
        if (_defs.count(def.uid)) {
            CCLOG("[CardDatabase] uid 重复: %s（%s）", def.uid.c_str(), path.c_str());
            return false;
        }
        if (def.pool.empty()) def.pool = defaultPool;

        _byPool[def.pool].push_back(def.uid);
        _order.push_back(def.uid);
        _defs.emplace(def.uid, std::move(def));
    }
    return true;
}

const std::vector<CardId>& CardDatabase::idsOfPool(const std::string& pool) const{
    static const std::vector<CardId> kEmpty;
    auto it = _byPool.find(pool);
    return (it == _byPool.end()) ? kEmpty : it->second;
}


const CardDef* CardDatabase::find(const CardId& defId) const{
    if (!_loaded) {                                  // 忘了 load() 时给一次明确提示
        static bool warned = false;
        if (!warned) { warned = true; CCLOG("[CardDatabase] 尚未 load()，所有查询都会失败"); }
        return nullptr;
    }
    auto result = _defs.find(defId);
    return result == _defs.end() ? nullptr : &result->second;   // 返回CardDef对象的地址
}

CardInstance CardDatabase::makeInstance(const CardId& defId, bool upgraded){
    CardInstance inst;
    inst.defId      = defId;
    inst.upgraded   = upgraded;
    inst.uid        = ++_nextUid;   // 同一张牌复制n份，有n个不同的uid
    return inst;
}

void CardDatabase::syncNextUidAbove(std::uint32_t maxUsedUid)
{
    if (maxUsedUid > _nextUid) _nextUid = maxUsedUid;
}
