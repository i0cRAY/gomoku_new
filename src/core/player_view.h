#pragma once

#include <array>
#include <optional>
#include <vector>

#include "core/board.h"
#include "core/types.h"

// 自己的狀態裡公開給自己的部分（spec E5，R6）。由 GameController::viewFor 逐欄填入，
// PlayerState 新增的欄位不會自動流到 UI、AI、封包
struct SelfView {
    int energy = 0;                     // E1
    TimeMs regenProgress = 0;           // E2–E4（AI 推算下一格能量的時間）
    SkillId skill = SkillId::Dominate;  // S1
    int dominateCharges = 0;            // SZ1–SZ2
    bool destroyUsed = false;           // SX3
};

// 某位玩家看得到的資訊（spec E5）。沒有任何對手 PlayerState 的欄位，自己的狀態也只帶 SelfView。
// 放在 core 而不是 app，因為 src/net 也要用它，而 net 不能依賴 app。
struct PlayerView {
    PlayerId me = PlayerId::Black;
    Board board;                                    // 公開
    GameStatus status = GameStatus::SkillSelect;
    TimeMs now = 0;
    SelfView self;                                  // 只有自己的狀態（R6）
    TimeMs placeCooldownRemaining = 0;              // 自己的下子間隔剩餘毫秒，0 表示已過（P1-6、P4）
    double nextEnergyRatio = 0.0;                   // spec E6，下一格的累積比例 0.0–1.0
    std::optional<SkillId> opponentSkillRevealed;   // 對手第一次用技能後才有值，只有名稱（spec S1）
    TimeMs countdownRemaining = 0;                  // Countdown 狀態時的剩餘毫秒（spec G2）
    // 以下為公開資訊（spec E5）
    std::array<int, 2> scores{};                    // 以 PlayerId 為索引（W1、U8）
    MatchMode mode = MatchMode::TimeLimit;          // G1b
    TimeMs timeRemaining = 0;                       // 限時模式的剩餘毫秒（W7、U8）；延長賽中為延長賽的剩餘毫秒
    bool overtime = false;                          // 是否在延長賽中（W10、U8）
    std::optional<std::array<int, 2>> boardScores;  // 只有用盤面分決勝時才有值（W11、U6）
    int targetScore = 0;                            // 達分模式的目標分數（W8、U8）
    std::vector<ZoneCell> zones;                    // 未到期的禁區（SZ4、U9）
    std::vector<ClearedLine> lastClearedLines;      // 最近一次消除的連線（U11）
};
