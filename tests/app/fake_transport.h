#pragma once

#include <optional>
#include <variant>
#include <vector>

#include "core/transport.h"

// Session 測試用的連線（design §4.9）：記錄送出的訊息，直接呼叫 callback 模擬對方。
// 全部同步執行，不開 socket、不需要 event loop
class FakeTransport : public Transport {
public:
    void send(const Message& m) override {
        if (!closed) {
            sent.push_back(m);
        }
    }
    void sendLeave() override {
        leaveSent = true;
        closed = true;  // N8：之後不再呼叫任何 callback
    }

    // 模擬對方送來一則訊息
    void receive(const Message& m) {
        if (!closed && onMessage) {
            onMessage(m);
        }
    }
    // 模擬對方送 leave（N8）
    void opponentLeaves() {
        if (!closed && onOpponentLeft) {
            closed = true;
            onOpponentLeft();
        }
    }
    // 模擬斷線或心跳逾時（N6）
    void loseConnection() {
        if (!closed && onDisconnected) {
            closed = true;
            onDisconnected();
        }
    }

    template <typename T>
    std::vector<T> sentOf() const {
        std::vector<T> result;
        for (const Message& m : sent) {
            if (const auto* t = std::get_if<T>(&m)) {
                result.push_back(*t);
            }
        }
        return result;
    }

    template <typename T>
    std::optional<T> lastSentOf() const {
        const auto all = sentOf<T>();
        return all.empty() ? std::nullopt : std::optional<T>(all.back());
    }

    std::vector<Message> sent;
    bool leaveSent = false;
    bool closed = false;
};
