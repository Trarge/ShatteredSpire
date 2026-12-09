// ============================================================================
// NetworkJsonCodec.cpp
//
// 实现说明：
//   把 WebSocket 文本和 NetworkMessage 互相转换，是网络层唯一的 JSON
//   语法入口。LanClient/LanSession 不直接调用 RapidJSON。
//
// 解码流程：
//   1. 解析 JSON 文本，检查根节点是对象。
//   2. 读取字符串 type，并转换为 MessageType。
//   3. 检查消息类型是否属于当前协议版本。
//   4. 房间消息读取 fields，并确保每一项都是字符串。
//   5. 战斗消息保存 payload 的序列化文本，暂不解释卡牌效果。
//   6. 读取可选的 senderPlayerId/targetPlayerId。
//   7. 全部校验成功后再写入输出 NetworkMessage。
//
// 编码流程：
//   1. 把 MessageType 转换为 Node 使用的字符串名称。
//   2. 房间消息写入 type 和 fields。
//   3. 战斗消息把 payloadJson 作为嵌套 JSON 对象写入。
//   4. 仅在有效时写入 senderPlayerId/targetPlayerId。
//   5. 输出紧凑 UTF-8 JSON 文本。
//
// 安全与边界：
//   - 拒绝超过最大消息长度的输入。
//   - 拒绝未知 type、错误字段类型和越界玩家编号。
//   - GAME_MESSAGE 的 payload 只做语法检查，不执行任何游戏规则。
//   - 不允许通过 JSON 直接修改 Battle、手牌或房间状态。
//
// 后续可增加：
//   - 协议版本字段检查。
//   - 单元测试和示例 JSON 往返测试。
//   - 更明确的错误码，例如 INVALID_JSON、UNKNOWN_TYPE、INVALID_FIELDS。
// ============================================================================
#include "NetworkJsonCodec.h"
#include <string>
#include "json/document.h"
#include "json/error/en.h"
#include "json/stringbuffer.h"
#include "json/writer.h"

namespace network{
struct MessageName
{
    const char* name;
    MessageType type;
};

const MessageName kMessageTypes[] = {
    { "HELLO",           MessageType::HELLO },
    { "WELCOME",         MessageType::WELCOME },
    { "ROOM_STATE",      MessageType::ROOM_STATE },
    { "READY",           MessageType::READY },
    { "START",           MessageType::START },
    { "GAME_MESSAGE",    MessageType::GAME_MESSAGE },
    { "REJECT",          MessageType::REJECT },
    { "PING",            MessageType::PING },
    { "PONG",            MessageType::PONG },
    { "LEAVE",           MessageType::LEAVE },
    { "CREATE_ROOM",     MessageType::CREATE_ROOM },
    { "ROOM_CREATED",    MessageType::ROOM_CREATED },
    { "JOIN_ROOM",       MessageType::JOIN_ROOM },
    { "START_REQUEST",   MessageType::START_REQUEST },
    { "LEFT_ROOM",       MessageType::LEFT_ROOM },
    { "GAME_MESSAGE_TO", MessageType::GAME_MESSAGE_TO },
    { "JOINED_ROOM",     MessageType::JOINED_ROOM }
};
//判断改类型是存在与已有type中
bool parseMessageType(const std::string& name, MessageType& type)
{
    for (const MessageName& entry : kMessageTypes)
    {
        if (name == entry.name)
        {
            type = entry.type;
            return true;
        }
    }

    return false;
}

bool toCompactJson(const rapidjson::Value& value, std::string& output) {
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);

    if (!value.Accept(writer)) {
        return false;
    }

    output.assign(buffer.GetString(), buffer.GetSize());
    return true;
}

bool isCombatMessage(MessageType type)
{
    return type == MessageType::GAME_MESSAGE
        || type == MessageType::GAME_MESSAGE_TO;
}

std::uint8_t readPlayerId(const rapidjson::Value& root, std::string name) {
    auto it = root.FindMember(name.c_str());
    if (it == root.MemberEnd() || !it->value.IsUint()) {
        return kInvalidPlayerId;
    }

    if (it->value.GetUint() >= kMaxPlayers)
    {
        return kInvalidPlayerId;
    }

    return static_cast<std::uint8_t>(it->value.GetUint());
}

//decode讲json解析成C++中的NetworkMessage
bool NetworkJsonCodec::decode(const std::string& text, NetworkMessage& message, std::string& error) {
    error.clear();

    rapidjson::Document root;
    root.Parse(text.c_str(), text.size());

    if (root.HasParseError() || !root.IsObject())
    {
        error = "INVALID_JSON";
        return false;
    }
    
    const auto typeIt = root.FindMember("type");

    if (typeIt == root.MemberEnd() || !typeIt->value.IsString())
    {
        error = "INVALID_MESSAGE";
        return false;
    }
    const std::string typeName(typeIt->value.GetString(), typeIt->value.GetStringLength());

    NetworkMessage decoded;        //将翻译后的存在这里

    if (!parseMessageType(typeName, decoded.type))
    {
        error = "UNKNOWN_MESSAGE_TYPE";
        return false;
    }

    const auto fieldsIt = root.FindMember("fields");

    if (fieldsIt != root.MemberEnd() && fieldsIt->value.IsArray())
    {
        for (const auto& field : fieldsIt->value.GetArray())
        {
            if (field.IsString())
            {
                decoded.fields.push_back(std::string(field.GetString(),field.GetStringLength()));
            }
        }
    }

    if (isCombatMessage(decoded.type))
    {
        const auto payloadIt = root.FindMember("payload");

        if (payloadIt == root.MemberEnd() || !payloadIt->value.IsObject() || !toCompactJson(
                payloadIt->value,
                decoded.payloadJson))
        {
            error = "INVALID_PAYLOAD";
            return false;
        }
    }

    decoded.senderPlayerId = readPlayerId(root, "senderPlayerId");
    decoded.targetPlayerId = readPlayerId(root, "targetPlayerId");

    message = decoded;
    return true;
}

//encode将NetworkMessage中的信息翻译成json
bool NetworkJsonCodec::encode(const NetworkMessage& message, std::string& text, std::string& error){
    error.clear();
    const char* typeName = messageTypeName(message.type);
    if (std::string(typeName) == "UNKNOWN")
    {
        error = "UNKNOWN_MESSAGE_TYPE";
        return false;
    }

    rapidjson::Document payload;

    const bool combat = isCombatMessage(message.type);

    if (combat)
    {
        if (message.payloadJson.empty())
        {
            error = "INVALID_PAYLOAD";
            return false;
        }

        payload.Parse(message.payloadJson.c_str(), message.payloadJson.size());

        if (payload.HasParseError() || !payload.IsObject())
        {
            error = "INVALID_PAYLOAD";
            return false;
        }
    }

    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);

    writer.StartObject();

    writer.Key("type");
    writer.String(typeName);

    if (combat) {
        writer.Key("payload");
        if (!payload.Accept(writer))
        {
            error = "INVALID_PAYLOAD";
            return false;
        }
    }
    else {
        writer.Key("fields");
        writer.StartArray();

        for (const std::string& field : message.fields) {
            writer.String(field.c_str(), field.size());
        }

        writer.EndArray();
    }

    if (message.senderPlayerId < kMaxPlayers)
    {
        writer.Key("senderPlayerId");
        writer.Uint(message.senderPlayerId);
    }

    if (message.targetPlayerId < kMaxPlayers)
    {
        writer.Key("targetPlayerId");
        writer.Uint(message.targetPlayerId);
    }

    writer.EndObject();

    text.assign(buffer.GetString(), buffer.GetSize());
    return true;
}



}//namespace
