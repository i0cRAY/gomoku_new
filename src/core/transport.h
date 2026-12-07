#pragma once

#include <functional>

#include "core/messages.h"

// 一條已經握手完成的連線（design §4.9、§2.2 R2）。純 C++：HostSession、RemoteSession 只依賴它，
// 正式程式由 NetworkManager 實作，測試用 FakeTransport。
// 放在 core 是因為使用它的 src/app 與實作它的 src/net 都只能依賴 core（比照 core/ai_player.h）
class Transport {
public:
    virtual ~Transport() = default;

    virtual void send(const Message&) = 0;
    virtual void sendLeave() = 0;  // N8：送出 leave 後斷線，之後不再呼叫任何 callback

    std::function<void(const Message&)> onMessage;  // hello、welcome、ping、leave 以外的訊息
    std::function<void()> onOpponentLeft;           // N8：收到 leave
    std::function<void()> onDisconnected;           // N6：心跳逾時或 socket 斷開
};
