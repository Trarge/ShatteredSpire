#include "Network/WebSocketTransport.h"

#include <utility>

namespace network {
namespace {

//将收到的消息传递给主线程，以避免网络传递的子线程去开启UI渲染的主线程，与原本运行的主线程冲突崩溃
void runOnCocosThread(std::function<void()> function)
{
    cocos2d::Director::getInstance()
        ->getScheduler()
        ->performFunctionInCocosThread(std::move(function));
}

const char* errorText(
    cocos2d::network::WebSocket::ErrorCode error)
{
    using ErrorCode = cocos2d::network::WebSocket::ErrorCode;

    switch (error)
    {
    case ErrorCode::TIME_OUT:
        return "WebSocket连接超时";
    case ErrorCode::CONNECTION_FAILURE:
        return "WebSocket连接失败";
    default:
        return "WebSocket未知错误";
    }
}

} // namespace

WebSocketTransport::WebSocketTransport() = default;

WebSocketTransport::~WebSocketTransport()
{
    _onOpen = nullptr;
    _onMessage = nullptr;
    _onClose = nullptr;
    _onError = nullptr;

    disconnect();
}

void WebSocketTransport::setHandlers(
    OpenHandler onOpen,
    MessageHandler onMessage,
    CloseHandler onClose,
    ErrorHandler onError)
{
    _onOpen = std::move(onOpen);
    _onMessage = std::move(onMessage);
    _onClose = std::move(onClose);
    _onError = std::move(onError);
}

bool WebSocketTransport::connect(
    const std::string& url,
    std::string& error)
{
    error.clear();

    if (_socket != nullptr)
    {
        error = "已经连接或正在连接";
        return false;
    }

    _socket = new cocos2d::network::WebSocket();

    if (!_socket->init(*this, url))
    {
        delete _socket;
        _socket = nullptr;
        error = "WebSocket初始化失败";
        return false;
    }

    return true;
}

void WebSocketTransport::disconnect()
{
    if (_socket == nullptr)
    {
        return;
    }

    auto* socket = _socket;
    _socket = nullptr;

    socket->close();
    delete socket;
}

bool WebSocketTransport::sendText(const std::string& text)
{
    if (!isOpen())
    {
        return false;
    }

    _socket->send(text);
    return true;
}

bool WebSocketTransport::isOpen()
{
    return _socket != nullptr
        && _socket->getReadyState()
            == cocos2d::network::WebSocket::State::OPEN;
}

void WebSocketTransport::onOpen(
    cocos2d::network::WebSocket* socket)
{
    (void)socket;

    auto callback = _onOpen;
    runOnCocosThread([callback]()
    {
        if (callback)
        {
            callback();
        }
    });
}

void WebSocketTransport::onMessage(
    cocos2d::network::WebSocket* socket,
    const cocos2d::network::WebSocket::Data& data)
{
    (void)socket;

    if (data.isBinary
        || data.bytes == nullptr
        || data.len <= 0)
    {
        return;
    }

    auto callback = _onMessage;
    std::string text(
        data.bytes,
        static_cast<std::size_t>(data.len));

    runOnCocosThread([callback, text = std::move(text)]()
    {
        if (callback)
        {
            callback(text);
        }
    });
}

void WebSocketTransport::onClose(
    cocos2d::network::WebSocket* socket)
{
    (void)socket;

    auto callback = _onClose;
    runOnCocosThread([callback]()
    {
        if (callback)
        {
            callback();
        }
    });
}

void WebSocketTransport::onError(
    cocos2d::network::WebSocket* socket,
    const cocos2d::network::WebSocket::ErrorCode& error)
{
    (void)socket;

    auto callback = _onError;
    std::string message = errorText(error);

    runOnCocosThread([callback, message]()
    {
        if (callback)
        {
            callback(message);
        }
    });
}

} // namespace network

