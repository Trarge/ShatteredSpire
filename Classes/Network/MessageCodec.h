#pragma once

// 最终架构状态：
//   本文件属于旧的TCP直连方案，WebSocket最终主流程不接入。
//   WebSocket的onMessage已经保证完整消息边界。
//   最终应改由NetworkJsonCodec完成NetworkMessage和JSON之间的转换。
//   当前实现暂时保留用于编译和协议测试，迁移稳定后再从CMake移除。

// ============================================================================
// MessageCodec.h
//
// 文件职责：
//   声明 TCP 帧编码器和流式解码器，解决 TCP 拆包、粘包问题。
//
// 编码后每帧由以下部分组成：
//   1. 4 字节网络字节序的消息长度。
//   2. 1 字节消息类型。
//   3. 2 字节字段数量。
//   4. 每个字段的 2 字节长度和 UTF-8 内容。
//
// 需要声明：
//   - encodeMessage：把 NetworkMessage 编码成字节帧。
//   - StreamDecoder::append：追加 recv() 收到的任意长度数据。
//   - StreamDecoder::next：从缓冲区中取出一条完整消息。
//   - 缓冲区清理和当前字节数查询接口。
//
// 错误要求：
//   - 拒绝超过最大帧长度的消息。
//   - 拒绝字段长度越界或存在尾随垃圾的帧。
//   - 解码错误后应清空缓冲区并通知上层断开该客户端。
// ============================================================================
#pragma once

#include "Network/NetworkTypes.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace network {

    constexpr std::size_t kMaxFrameSize = 64U * 1024U;

    std::vector<std::uint8_t> encodeMessage(
        const NetworkMessage& message,
        std::string* error = nullptr);

    class StreamDecoder final {
    public:
        void append(
            const std::uint8_t* data,
            std::size_t size);

        bool next(
            NetworkMessage* message,
            std::string* error);

        std::size_t bufferedBytes() const {
            return buffer_.size();
        }

        void clear() {
            buffer_.clear();
        }

    private:
        std::vector<std::uint8_t> buffer_;
    };

}  // namespace network
