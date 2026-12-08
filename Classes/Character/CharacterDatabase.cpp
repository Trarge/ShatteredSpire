#include "Character/CharacterDatabase.h"

#include "cocos2d.h"
#include "json/document.h"
#include "json/error/en.h"

USING_NS_CC;

namespace {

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

bool getBool(const rapidjson::Value& v, const char* k, bool def)
{
    if (!v.IsObject() || !v.HasMember(k) || !v[k].IsBool()) return def;
    return v[k].GetBool();
}

} // namespace

CharacterDatabase& CharacterDatabase::instance()
{
    static CharacterDatabase db;
    return db;
}

bool CharacterDatabase::load(const std::string& indexPath)
{
    _defs.clear();
    _order.clear();
    _loaded = false;

    const std::string text = FileUtils::getInstance()->getStringFromFile(indexPath);
    if (text.empty()) {
        CCLOG("[CharacterDatabase] 读不到索引文件: %s", indexPath.c_str());
        return false;
    }

    rapidjson::Document doc;
    doc.Parse(text.c_str());
    if (doc.HasParseError()) {
        CCLOG("[CharacterDatabase] %s JSON 语法错误 @%u : %s", indexPath.c_str(),
              (unsigned)doc.GetErrorOffset(), rapidjson::GetParseError_En(doc.GetParseError()));
        return false;
    }
    if (!doc.IsObject() || !doc.HasMember("files") || !doc["files"].IsArray()) {
        CCLOG("[CharacterDatabase] %s 格式错误，应为 {\"files\":[\"...json\"]}", indexPath.c_str());
        return false;
    }

    const std::string::size_type slash = indexPath.find_last_of("/\\");
    const std::string dir = (slash == std::string::npos) ? std::string() : indexPath.substr(0, slash + 1);

    for (const auto& f : doc["files"].GetArray()) {
        if (!f.IsString()) { CCLOG("[CharacterDatabase] files 里有非字符串项，已跳过"); continue; }
        if (!loadFile(dir + f.GetString())) return false;
    }

    _loaded = true;
    CCLOG("[CharacterDatabase] 载入 %zu 个角色 ← %s", _defs.size(), indexPath.c_str());
    return true;
}

bool CharacterDatabase::loadFile(const std::string& path)
{
    const std::string text = FileUtils::getInstance()->getStringFromFile(path);
    if (text.empty()) {
        CCLOG("[CharacterDatabase] 读不到文件: %s", path.c_str());
        return false;
    }

    rapidjson::Document doc;
    doc.Parse(text.c_str());
    if (doc.HasParseError()) {
        CCLOG("[CharacterDatabase] %s JSON 语法错误 @%u : %s", path.c_str(),
              (unsigned)doc.GetErrorOffset(), rapidjson::GetParseError_En(doc.GetParseError()));
        return false;
    }
    if (!doc.IsArray()) { CCLOG("[CharacterDatabase] %s 顶层必须是数组", path.c_str()); return false; }

    for (rapidjson::SizeType i = 0; i < doc.Size(); ++i) {
        const rapidjson::Value& j = doc[i];
        CharacterDef d;
        d.id = getStr(j, "id");
        if (d.id.empty()) { CCLOG("[CharacterDatabase] %s 第 %u 项缺少 id", path.c_str(), (unsigned)i); return false; }

        d.name        = getStr(j, "name", d.id);
        d.description = getStr(j, "description");
        d.maxHp       = getInt(j, "maxHp", 80);
        d.energy      = getInt(j, "energy", 3);
        d.unlocked    = getBool(j, "unlocked", true);
        if (d.maxHp <= 0) { CCLOG("[CharacterDatabase] %s 的 maxHp 必须 > 0", d.id.c_str()); return false; }

        if (find(d.id)) { CCLOG("[CharacterDatabase] 角色 id 重复: %s", d.id.c_str()); return false; }

        _order.push_back(d.id);
        _defs.push_back(std::move(d));
    }
    return true;
}

const CharacterDef* CharacterDatabase::find(const std::string& id) const
{
    for (const auto& d : _defs) {
        if (d.id == id) return &d;
    }
    return nullptr;
}
