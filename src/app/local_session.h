#pragma once

#include <cstdint>

#include "app/game_clock.h"
#include "app/game_controller.h"
#include "app/game_events.h"
#include "app/game_session.h"
#include "core/clock.h"
#include "core/config.h"

// 本機執行規則的 GameSession：M1、M3 與區網主機端都用它
class LocalSession : public GameSession {
    Q_OBJECT
public:
    // localPlayer：這台電腦的玩家，用來判斷「對手已確定」（M3 兩方都在本機時任選一方）
    // clock：時間來源（design §4.7），必須比 LocalSession 活得久
    LocalSession(MatchConfig, PlayerId localPlayer, Clock& clock, QObject* parent = nullptr);

    void selectSkill(PlayerId, SkillId) override;
    void confirmSkill(PlayerId) override;
    void request(const Action&) override;
    PlayerView viewFor(PlayerId) const override;
    void requestRematch() override;     // 本機直接重開（G4、G4a）
    void answerRematch(bool) override;  // 本機沒有邀請，忽略
    void leave() override;              // 中止本局並停止時鐘（G4a、G4b）

    void attachAI(PlayerId, std::uint32_t seed);  // M1：AI 操作這一方
    const GameClock& clock() const { return gameClock; }

protected:
    virtual void onTick(TimeMs now);  // GameClock 每次 tick 呼叫

    // GameController 的事件（design §4.6 GameEvents）。預設轉成 GameSession 的 Qt signal；
    // 子類別覆寫時先呼叫這裡，再加上自己的處理
    virtual void onStateChanged();
    virtual void onActionRejected(PlayerId, RejectReason, std::optional<Pos>);
    virtual void onLinesCleared(const std::vector<ClearedLine>&);
    virtual void onGameOver(GameStatus, std::array<int, 2> scores, std::optional<std::array<int, 2>> boardScores);
    virtual void onSkillConfirmed(PlayerId);  // 只有對手確定才發 opponentReady（S1、U7）

    MatchConfig config;
    PlayerId localPlayer;

private:
    // GameSession 的 signal 和 GameEvents 的方法同名，所以不直接繼承 GameEvents，改由這個轉接器轉給 on… 方法
    class ControllerEvents : public GameEvents {
    public:
        explicit ControllerEvents(LocalSession& session) : session(session) {}
        void stateChanged() override { session.onStateChanged(); }
        void actionRejected(PlayerId p, RejectReason r, std::optional<Pos> pos) override {
            session.onActionRejected(p, r, pos);
        }
        void linesCleared(const std::vector<ClearedLine>& lines) override { session.onLinesCleared(lines); }
        void gameOver(GameStatus s, std::array<int, 2> scores, std::optional<std::array<int, 2>> boardScores) override {
            session.onGameOver(s, scores, boardScores);
        }
        void skillConfirmed(PlayerId p) override { session.onSkillConfirmed(p); }

    private:
        LocalSession& session;
    };
    ControllerEvents controllerEvents{*this};  // 宣告在 controller 前面，比它先建立、後銷毀

protected:
    GameController controller;
    GameClock gameClock;
};
