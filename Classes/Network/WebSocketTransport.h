#pragma once

#include "network/WebSocket.h"
#include "cocos2d.h"
#include <functional>
#include <string>

namespace network {

class WebSocketTransport final
    : public cocos2d::network::WebSocket::Delegate
{
public:
    using OpenHandler = std::function<void()>;
    using MessageHandler = std::function<void(const std::string&)>;
    using CloseHandler = std::function<void()>;
    using ErrorHandler = std::function<void(const std::string&)>;

    WebSocketTransport();
    ~WebSocketTransport() override;

    void setHandlers(
        OpenHandler onOpen,
        MessageHandler onMessage,
        CloseHandler onClose,
        ErrorHandler onError);

    // 返回true只表示连接请求已启动，真正连上要等onOpen。
    bool connect(const std::string& url, std::string& error);

    void disconnect();
    bool sendText(const std::string& text);
    bool isOpen();

private:
    virtual void onOpen(cocos2d::network::WebSocket* socket) override;
    virtual void onMessage(
        cocos2d::network::WebSocket* socket,
        const cocos2d::network::WebSocket::Data& data) override;
    virtual void onClose(cocos2d::network::WebSocket* socket) override;
    virtual void onError(
        cocos2d::network::WebSocket* socket,
        const cocos2d::network::WebSocket::ErrorCode& error) override;

    cocos2d::network::WebSocket* _socket = nullptr;

    OpenHandler _onOpen;
    MessageHandler _onMessage;
    CloseHandler _onClose;
    ErrorHandler _onError;
};

} // namespace network

