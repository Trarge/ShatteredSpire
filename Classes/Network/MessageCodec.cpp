// ============================================================================
// MessageCodec.cpp
//
// 文件职责：
//   实现消息帧的编码、解码和字段长度校验。
//
// 需要实现：
//   1. 4 字节消息长度和 2 字节字段长度的网络字节序转换。
//   2. NetworkMessage 到连续字节流的编码。
//   3. 把 recv() 数据追加到 StreamDecoder 的内部缓冲区。
//   4. 缓冲区中不足一帧时返回“继续等待”。
//   5. 缓冲区中存在完整帧时解析并取出该帧。
//   6. 非法长度、非法字段数和尾随数据检测。
//
// 单元测试要求：
//   - 一条完整消息可以正确往返。
//   - 一次追加半条消息不会提前解析。
//   - 一次追加多条消息可以逐条取出。
//   - 最大帧长度和恶意长度会被拒绝。
// ============================================================================
#include "Network/MessageCodec.h"

#include <cstddef>
#include <limits>
#include <utility>

namespace network {
    namespace {

        void setError(std::string* error, const char* text) {
            if (error != nullptr) {
                *error = text;
            }
        }

        void appendU16(
            std::vector<std::uint8_t>* output,
            std::uint16_t value) {
            output->push_back(
                static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
            output->push_back(
                static_cast<std::uint8_t>(value & 0xFFU));
        }

        void appendU32(
            std::vector<std::uint8_t>* output,
            std::uint32_t value) {
            output->push_back(
                static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
            output->push_back(
                static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
            output->push_back(
                static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
            output->push_back(
                static_cast<std::uint8_t>(value & 0xFFU));
        }

        std::uint16_t readU16(const std::uint8_t* input) {
            return static_cast<std::uint16_t>(
                (static_cast<std::uint16_t>(input[0]) << 8U) |
                static_cast<std::uint16_t>(input[1]));
        }

        std::uint32_t readU32(const std::uint8_t* input) {
            return
                (static_cast<std::uint32_t>(input[0]) << 24U) |
                (static_cast<std::uint32_t>(input[1]) << 16U) |
                (static_cast<std::uint32_t>(input[2]) << 8U) |
                static_cast<std::uint32_t>(input[3]);
        }

        bool isKnownMessageType(MessageType type) {
            switch (type) {
            case MessageType::HELLO:
            case MessageType::WELCOME:
            case MessageType::ROOM_STATE:
            case MessageType::READY:
            case MessageType::START:
            case MessageType::GAME_MESSAGE:
            case MessageType::REJECT:
            case MessageType::PING:
            case MessageType::PONG:
            case MessageType::LEAVE:
                return true;
            }
            return false;
        }

    }  // namespace

    std::vector<std::uint8_t> encodeMessage(
        const NetworkMessage& message,
        std::string* error) {
        if (error != nullptr) {
            error->clear();
        }

        if (!isKnownMessageType(message.type)) {
            setError(error, "Unknown message type");
            return {};
        }

        if (message.fields.size() >
            static_cast<std::size_t>(
                std::numeric_limits<std::uint16_t>::max())) {
            setError(error, "Too many message fields");
            return {};
        }

        std::vector<std::uint8_t> payload;
        payload.push_back(
            static_cast<std::uint8_t>(message.type));

        appendU16(
            &payload,
            static_cast<std::uint16_t>(message.fields.size()));

        for (const auto& field : message.fields) {
            if (field.size() >
                static_cast<std::size_t>(
                    std::numeric_limits<std::uint16_t>::max())) {
                setError(error, "Message field is too large");
                return {};
            }

            appendU16(
                &payload,
                static_cast<std::uint16_t>(field.size()));

            payload.insert(
                payload.end(),
                field.begin(),
                field.end());
        }

        if (payload.size() + 4U > kMaxFrameSize) {
            setError(error, "Message exceeds maximum frame size");
            return {};
        }

        std::vector<std::uint8_t> frame;
        frame.reserve(payload.size() + 4U);

        appendU32(
            &frame,
            static_cast<std::uint32_t>(payload.size()));

        frame.insert(
            frame.end(),
            payload.begin(),
            payload.end());

        return frame;
    }

    void StreamDecoder::append(
        const std::uint8_t* data,
        std::size_t size) {
        if (data == nullptr || size == 0) {
            return;
        }

        buffer_.insert(
            buffer_.end(),
            data,
            data + size);
    }

    bool StreamDecoder::next(
        NetworkMessage* message,
        std::string* error) {
        if (error != nullptr) {
            error->clear();
        }

        if (message == nullptr) {
            setError(error, "Output message is null");
            return false;
        }

        if (buffer_.size() < 4U) {
            return false;
        }

        const std::uint32_t frameSize = readU32(buffer_.data());

        if (frameSize < 3U ||
            frameSize > kMaxFrameSize - 4U) {
            setError(error, "Invalid frame size");
            buffer_.clear();
            return false;
        }

        const std::size_t totalSize =
            static_cast<std::size_t>(frameSize) + 4U;

        if (buffer_.size() < totalSize) {
            return false;
        }

        const std::uint8_t* payload =
            buffer_.data() + 4U;

        std::size_t offset = 0;

        const MessageType type =
            static_cast<MessageType>(payload[offset++]);

        if (!isKnownMessageType(type)) {
            setError(error, "Unknown message type");
            buffer_.clear();
            return false;
        }

        const std::uint16_t fieldCount =
            readU16(payload + offset);
        offset += 2U;

        NetworkMessage decoded;
        decoded.type = type;
        decoded.fields.reserve(fieldCount);

        for (std::uint16_t i = 0;
            i < fieldCount;
            ++i) {
            if (offset + 2U > frameSize) {
                setError(error, "Truncated field length");
                buffer_.clear();
                return false;
            }

            const std::uint16_t fieldSize =
                readU16(payload + offset);
            offset += 2U;

            if (offset + fieldSize > frameSize) {
                setError(error, "Truncated field payload");
                buffer_.clear();
                return false;
            }

            decoded.fields.emplace_back(
                reinterpret_cast<const char*>(
                    payload + offset),
                fieldSize);

            offset += fieldSize;
        }

        if (offset != frameSize) {
            setError(error, "Unexpected trailing frame data");
            buffer_.clear();
            return false;
        }

        buffer_.erase(
            buffer_.begin(),
            buffer_.begin() +
            static_cast<std::ptrdiff_t>(totalSize));

        *message = std::move(decoded);
        return true;
    }

}  // namespace network