#pragma once

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "app/game_events.h"

// 測試用的 GameEvents（design §4.6）：記錄每個事件的次數與參數，以及全部事件的先後順序
struct RecordingEvents : GameEvents {
    struct Rejection {
        PlayerId player;
        RejectReason reason;
        std::optional<Pos> pos;
    };
    struct GameOver {
        GameStatus status;
        std::array<int, 2> scores;
        std::optional<std::array<int, 2>> boardScores;
    };

    void stateChanged() override {
        ++stateChangedCount;
        order.push_back("stateChanged");
        if (onStateChanged) onStateChanged();
    }
    void actionRejected(PlayerId p, RejectReason r, std::optional<Pos> pos) override {
        rejections.push_back({p, r, pos});
        order.push_back("actionRejected");
    }
    void linesCleared(const std::vector<ClearedLine>& lines) override {
        cleared.push_back(lines);
        order.push_back("linesCleared");
    }
    void gameOver(GameStatus s, std::array<int, 2> scores, std::optional<std::array<int, 2>> boardScores) override {
        gameOvers.push_back({s, scores, boardScores});
        order.push_back("gameOver");
    }
    void skillConfirmed(PlayerId p) override {
        confirmed.push_back(p);
        order.push_back("skillConfirmed");
    }

    std::vector<RejectReason> rejectReasons() const {
        std::vector<RejectReason> result;
        for (const auto& r : rejections) result.push_back(r.reason);
        return result;
    }

    int stateChangedCount = 0;
    std::vector<Rejection> rejections;
    std::vector<std::vector<ClearedLine>> cleared;
    std::vector<GameOver> gameOvers;
    std::vector<PlayerId> confirmed;
    std::vector<std::string> order;       // 全部事件依發生順序
    std::function<void()> onStateChanged;  // 需要在 stateChanged 當下檢查狀態的測試用
};
