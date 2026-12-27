#include "Enemy/EnemyDatabase.h"
#include "cocos2d.h"
#include "json/document.h"
#include "json/error/en.h"

USING_NS_CC;

namespace {

// 读取json文件为EnemyDatabse
bool toActionType(const std::string& s, EnemyActionType& out)
{
    if (s == "ATTACK") { out = EnemyActionType::ATTACK; return true; }
    if (s == "BLOCK")  { out = EnemyActionType::BLOCK;  return true; }
    if (s == "BUFF")   { out = EnemyActionType::BUFF;   return true; }
    if (s == "ADD_CARD") { out = EnemyActionType::ADD_CARD; return true; }
    return false;
}

bool toAttackType(const std::string& s, EnemyAttackType& out)
{
    if (s == "RANDOM")     { out = EnemyAttackType::RANDOM;     return true; }
    if (s == "ALL")        { out = EnemyAttackType::ALL;        return true; }
    if (s == "PARTICULAR") { out = EnemyAttackType::PARTICULAR; return true; }
    return false;
}

bool toStatus(const std::string& s, StatusType& out)
{
    static const std::unordered_map<std::string, StatusType> t = {
        {"STRENGTH", StatusType::STRENGTH}, {"DEXTERITY", StatusType::DEXTERITY},
        {"VULNERABLE", StatusType::VULNERABLE}, {"WEAK", StatusType::WEAK},
        {"POISON", StatusType::POISON},
    };
    auto it = t.find(s);
    if (it == t.end()) return false;
    out = it->second;
    return true;
}

bool toRole(const std::string& s, EnemyRole& out)
{
    if (s == "normal") { out = EnemyRole::NORMAL; return true; }
    if (s == "elite")  { out = EnemyRole::ELITE;  return true; }
    if (s == "boss")   { out = EnemyRole::BOSS;   return true; }
    return false;
}

std::string getStr(const rapidjson::Value& v, const char* k, const std::string& def = "")
{
    if (!v.IsObject() || !v.HasMember(k) || !v[k].IsString()) return def;
    return v[k].GetString();
}

int getInt(const rapidjson::Value& v, const char* k, int def)
{
    if (!v.IsObject() || !v.HasMember(k) || !v[k].IsInt()) return def;
    return v[k].GetInt();
}

bool parseAction(const rapidjson::Value& j, EnemyAction& a, std::string& err)
{
    if (!toActionType(getStr(j, "type", ""), a.type)) { err = "未知 action.type"; return false; }
    a.value = getInt(j, "value", 0);
    a.times = std::max(1, getInt(j, "times", 1));

    // 攻击目标：RANDOM（默认）/ ALL / PARTICULAR（此时读 target 作为玩家下标）
    if (j.HasMember("attackType") && !toAttackType(getStr(j, "attackType", ""), a.attackType)) {
        err = "未知 action.attackType"; return false;
    }
    a.target = getInt(j, "target", 0);

    if (a.type == EnemyActionType::BUFF) {
        if (!toStatus(getStr(j, "status", ""), a.status)) { err = "BUFF 缺少合法 status"; return false; }
    }
    if (a.type == EnemyActionType::ADD_CARD) {
        a.cardId = getStr(j, "card", "");
        a.pile = getStr(j, "pile", "DISCARD");
        if (a.cardId.empty()) { err = "ADD_CARD 缺少 card"; return false; }
        if (a.pile != "DRAW" && a.pile != "DISCARD" && a.pile != "HAND") {
            err = "ADD_CARD pile 只能是 DRAW / DISCARD / HAND"; return false;
        }
    }
    return true;
}

bool parseEnemy(const rapidjson::Value& j, EnemyDef& d, std::string& err)
{
    if (!j.IsObject()) { err = "不是 JSON 对象"; return false; }

    d.id = getStr(j, "id");
    if (d.id.empty()) { err = "缺少 id"; return false; }

    d.name   = getStr(j, "name", d.id);
    if (j.HasMember("role")) {
        if (!toRole(getStr(j, "role", ""), d.role)) { err = "未知 role"; return false; }
    }
    d.maxHp  = getInt(j, "maxHp", 20);
    if (d.maxHp <= 0) { err = "maxHp 必须 > 0"; return false; }

    if (!j.HasMember("actions") || !j["actions"].IsArray() || j["actions"].Empty()) {
        err = "actions 缺失或为空"; return false;
    }
    for (const auto& ja : j["actions"].GetArray()) {
        EnemyAction a;
        if (!parseAction(ja, a, err)) return false;
        d.actions.push_back(a);
    }
    return true;
}

} // namespace

// 建立实例
EnemyDatabase& EnemyDatabase::instance()
{
    static EnemyDatabase db;
    return db;
}

bool EnemyDatabase::load(const std::string& indexPath)
{
    _defs.clear();
    _order.clear();
    _encountersNormal.clear();
    _encountersElite.clear();
    _encountersBoss.clear();
    _loaded = false;

    const std::string text = FileUtils::getInstance()->getStringFromFile(indexPath);
    if (text.empty()) {
        CCLOG("[EnemyDatabase] 读不到索引文件: %s", indexPath.c_str());
        return false;
    }

    rapidjson::Document doc;
    doc.Parse(text.c_str());
    if (doc.HasParseError()) {
        CCLOG("[EnemyDatabase] %s JSON 语法错误 @%u : %s", indexPath.c_str(),
              (unsigned)doc.GetErrorOffset(),
              rapidjson::GetParseError_En(doc.GetParseError()));
        return false;
    }
    if (!doc.IsObject() || !doc.HasMember("files") || !doc["files"].IsArray()) {
        CCLOG("[EnemyDatabase] %s 格式错误，应为 {\"files\":[\"...json\"]}", indexPath.c_str());
        return false;
    }

    const std::string::size_type slash = indexPath.find_last_of("/\\");
    const std::string dir = (slash == std::string::npos) ? std::string() : indexPath.substr(0, slash + 1);

    for (const auto& f : doc["files"].GetArray()) {
        if (!f.IsString()) { CCLOG("[EnemyDatabase] files 里有非字符串项，已跳过"); continue; }
        if (!loadFile(dir + f.GetString())) return false;
    }
    _loaded = true;   // loadEncounterFile 里用 find() 校验 id，必须先置位
    if (doc.HasMember("encounters")) {
        if (!doc["encounters"].IsString()
            || !loadEncounterFile(dir + doc["encounters"].GetString())) {
            CCLOG("[EnemyDatabase] 遭遇组合配置无效: %s", indexPath.c_str());
            _loaded = false;
            return false;
        }
    }
    CCLOG("[EnemyDatabase] 载入 %zu 种敌人 ← %s", _defs.size(), indexPath.c_str());
    return true;
}

bool EnemyDatabase::loadFile(const std::string& path)
{
    const std::string text = FileUtils::getInstance()->getStringFromFile(path);
    if (text.empty()) {
        CCLOG("[EnemyDatabase] 读不到文件: %s", path.c_str());
        return false;
    }

    rapidjson::Document doc;
    doc.Parse(text.c_str());
    if (doc.HasParseError()) {
        CCLOG("[EnemyDatabase] %s JSON 语法错误 @%u : %s", path.c_str(),
              (unsigned)doc.GetErrorOffset(),
              rapidjson::GetParseError_En(doc.GetParseError()));
        return false;
    }
    if (!doc.IsArray()) { CCLOG("[EnemyDatabase] %s 顶层必须是数组", path.c_str()); return false; }

    for (rapidjson::SizeType i = 0; i < doc.Size(); ++i) {
        EnemyDef def;
        std::string err;
        if (!parseEnemy(doc[i], def, err)) {
            CCLOG("[EnemyDatabase] %s 第 %u 个敌人无效（%s）", path.c_str(), (unsigned)i, err.c_str());
            return false;
        }
        if (_defs.count(def.id)) {
            CCLOG("[EnemyDatabase] 敌人 id 重复: %s（%s）", def.id.c_str(), path.c_str());
            return false;
        }
        _order.push_back(def.id);
        _defs.emplace(def.id, std::move(def));
    }
    return true;
}

// 读遭遇组合：{ "normal": [[...]], "elite": [[...]], "boss": [[...]] }
bool EnemyDatabase::loadEncounterFile(const std::string& path)
{
    const std::string text = FileUtils::getInstance()->getStringFromFile(path);
    if (text.empty()) { CCLOG("[EnemyDatabase] 读不到遭遇文件: %s", path.c_str()); return false; }
    rapidjson::Document doc;
    doc.Parse(text.c_str());
    if (doc.HasParseError() || !doc.IsObject()) {
        CCLOG("[EnemyDatabase] %s 遭遇文件 JSON 语法错误", path.c_str()); return false;
    }

    auto loadGroup = [&](const char* key, EnemyRole role,
                         std::vector<std::vector<std::string>>& out) -> bool {
        if (!doc.HasMember(key) || !doc[key].IsArray()) {
            CCLOG("[EnemyDatabase] 遭遇文件缺少 %s 数组", key); return false;
        }
        for (const auto& enc : doc[key].GetArray()) {
            if (!enc.IsArray() || enc.Empty()) {
                CCLOG("[EnemyDatabase] %s 遭遇必须是非空 id 数组", key); return false;
            }
            std::vector<std::string> ids;
            for (const auto& v : enc.GetArray()) {
                if (!v.IsString()) { CCLOG("[EnemyDatabase] %s 遭遇里有非字符串 id", key); return false; }
                const EnemyDef* def = find(v.GetString());
                if (def == nullptr) { CCLOG("[EnemyDatabase] 遭遇里有未知敌人: %s", v.GetString()); return false; }
                ids.push_back(v.GetString());
            }
            if (role == EnemyRole::BOSS) {
                if (ids.size() != 1 || find(ids[0])->role != EnemyRole::BOSS) {
                    CCLOG("[EnemyDatabase] 首领遭遇只能有一个 boss 角色"); return false;
                }
            } else if (role == EnemyRole::ELITE) {
                bool hasElite = false;
                for (const auto& id : ids) {
                    const EnemyRole r = find(id)->role;
                    if (r == EnemyRole::BOSS) { CCLOG("[EnemyDatabase] 精英遭遇不能带 boss"); return false; }
                    if (r == EnemyRole::ELITE) hasElite = true;
                }
                if (!hasElite) { CCLOG("[EnemyDatabase] 精英遭遇至少要有一个 elite 角色"); return false; }
            } else {
                for (const auto& id : ids) {
                    if (find(id)->role != EnemyRole::NORMAL) {
                        CCLOG("[EnemyDatabase] 小怪遭遇只能带 normal 角色: %s", id.c_str()); return false;
                    }
                }
            }
            out.push_back(std::move(ids));
        }
        return true;
    };

    if (!loadGroup("normal", EnemyRole::NORMAL, _encountersNormal)) return false;
    if (!loadGroup("elite", EnemyRole::ELITE, _encountersElite)) return false;
    if (!loadGroup("boss", EnemyRole::BOSS, _encountersBoss)) return false;
    CCLOG("[EnemyDatabase] 载入遭遇组合：小怪 %zu，精英 %zu，首领 %zu",
          _encountersNormal.size(), _encountersElite.size(), _encountersBoss.size());
    return true;
}

const std::vector<std::vector<std::string>>& EnemyDatabase::encounters(EnemyRole role) const
{
    switch (role) {
    case EnemyRole::BOSS:  return _encountersBoss;
    case EnemyRole::ELITE: return _encountersElite;
    case EnemyRole::NORMAL:
    default:               return _encountersNormal;
    }
}

// 找敌人
const EnemyDef* EnemyDatabase::find(const std::string& defId) const
{
    if (!_loaded) {
        static bool warned = false;
        if (!warned) { warned = true; CCLOG("[EnemyDatabase] 尚未 load()，所有查询都会失败"); }
        return nullptr;
    }
    auto it = _defs.find(defId);
    return it == _defs.end() ? nullptr : &it->second;
}

// 新建全新的敌人实例
Enemy EnemyDatabase::spawn(const std::string& defId) const
{
    Enemy e;
    const EnemyDef* def = find(defId);
    if (!def) {
        CCLOG("[EnemyDatabase] 未知敌人 id: %s", defId.c_str());
        return e;
    }
    e.defId       = def->id;
    e.name        = def->name;
    e.maxHp       = def->maxHp;
    e.hp          = def->maxHp;
    return e;
}

// 用defId查找敌人
const EnemyAction* EnemyDatabase::actionAt(const std::string& defId, int actionIndex) const
{
    const EnemyDef* def = find(defId);
    if (!def || def->actions.empty()) return nullptr;

    const int n = static_cast<int>(def->actions.size());
    int idx = actionIndex % n;
    if (idx < 0) idx += n;
    return &def->actions[idx];
}
