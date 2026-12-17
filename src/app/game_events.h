#pragma once

#include <array>
#include <optional>
#include <vector>

#include "core/types.h"

// GameController 的輸出埠（design §2.2、§4.6）：Use Case 透過它通知外層，不依賴 Qt。
// 每個方法都有空的預設實作，聽的一方只覆寫自己關心的事件
class GameEvents {
public:
    virtual ~GameEvents() = default;

    virtual void stateChanged() {}  // 收到後呼叫 viewFor(自己) 取資料
    virtual void actionRejected(PlayerId, RejectReason, std::optional<Pos>) {}
    virtual void linesCleared(const std::vector<ClearedLine>&) {}  // W1、U11
    // U6；boardScores 只有用盤面分決勝時才有值（W11）
    virtual void gameOver(GameStatus, std::array<int, 2> /*scores*/, std::optional<std::array<int, 2>> /*boardScores*/) {}
    virtual void skillConfirmed(PlayerId) {}  // 只告知是誰，不透露選了什麼（S1、U7）

protected:
    GameEvents() = default;
    GameEvents(const GameEvents&) = default;
    GameEvents& operator=(const GameEvents&) = default;
};
