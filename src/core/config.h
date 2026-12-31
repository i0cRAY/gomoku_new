#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

#include "core/types.h"

// 所有數值集中在這裡（design §3.1）

// spec S1、S1b：開放選擇的技能，依顯示順序。技能選擇畫面、AI（A2a）與區網主機共用；炸彈暫停使用
inline constexpr std::array<SkillId, 2> kOpenSkills{SkillId::Dominate, SkillId::Destroy};

inline bool isOpenSkill(SkillId skill) {
    return std::find(kOpenSkills.begin(), kOpenSkills.end(), skill) != kOpenSkills.end();
}

struct SkillConfig {
    int bombCost = 1;             // spec S2：各技能的能量消耗，沒有冷卻（目前三項都是 1）⚠️待確認
    int dominateCost = 1;
    int destroyCost = 1;
    int bombSize = 2;             // spec SB3：以目標為左上角的 2×2
    int dominateStones = 3;       // spec SZ1
    TimeMs zoneDuration = 3000;   // spec SZ2
    int zoneRadius = 1;           // spec SZ2：中心 ±1 的 3×3，不含中心
    int destroyRadius = 2;        // spec SX2：5×5 = 中心 ±2

    // spec S2：規則檢查、HUD、AI 共用
    int costOf(SkillId skill) const {
        switch (skill) {
            case SkillId::Bomb: return bombCost;
            case SkillId::Dominate: return dominateCost;
            case SkillId::Destroy: return destroyCost;
        }
        return 0;
    }
};

// spec A10 的評分表
struct PatternScores {
    int five = 100000;
    int openFour = 10000;
    int doubleThreeBonus = 8000;  // 同一格兩個以上方向形成活三或更強
    int four = 1000;
    int openThree = 1000;
    int three = 100;
    int openTwo = 100;
    int two = 10;
    // 連線潛力：包含該格、沒被擋住的五格內已有幾顆該方棋子 → 加分 ⚠️待確認
    std::array<int, 5> potential{0, 4, 16, 48, 48};
};

// spec A2 的決策時機。決策選了下子但不能下時，下一次決策的時間：
// fixed：照反應時間；cooldown：下子間隔結束（若比反應時間早）；ready：下子間隔結束與下一格能量回來兩者較晚者（同上）。
// spec 採用 ready（T27 跑分選定）；fixed、cooldown 只留給 ai_arena 比較
enum class DecisionTiming { Fixed, Cooldown, Ready };

struct AIConfig {
    TimeMs reactionTime = 350;   // spec A2，不分難度
    DecisionTiming decisionTiming = DecisionTiming::Ready;  // spec A2
    double defenseWeight = 0.8;  // spec A10
    double leadingDefenseWeight = 1.2;   // spec A21：限時模式領先 scoreGap 分以上時的 w ⚠️待確認
    double trailingDefenseWeight = 0.5;  // spec A21：限時模式落後 scoreGap 分以上時的 w ⚠️待確認
    int scoreGap = 5;                    // spec A21 ⚠️待確認
    TimeMs boardScoreWindow = 3000;      // spec A22：延長賽剩多久以內、同分時搶盤面分 ⚠️待確認
    int destroyMinGain = 6;      // spec A8b：主動摧毀的最低「對手子 − 己方子」⚠️待確認
    bool useSkills = true;       // false：不用技能，A15 也不考慮技能消耗；只給 ai_arena 的無技能跑分（spec §11）
    int reserveLead = 0;         // spec A15：不緊急的棋下完後保留的能量 R = 推算的對手能量 + reserveLead ⚠️待確認
    int reserveEnergy = 1;       // spec A15：R 的下限 ⚠️待確認
    int reserveMax = 6;          // spec A15：R 的上限，避免雙方互等 ⚠️待確認
    bool countOpponentDestroy = true;  // spec A14a：對手可能還能用摧毀時視為能應對 ⚠️待確認
    int vcfMaxDepth = 8;         // spec §8.7：連續衝四最多幾子 ⚠️待確認
    int vcfNodeLimit = 1000;     // spec §8.7：每次決策最多檢查幾個盤面 ⚠️待確認
    int vcfDefenseMargin = 1;    // spec A20：對手推算能量 ≥ L₀ − margin 時才擋 ⚠️待確認
    PatternScores scores;
};

// spec W11：盤面分，只用來決勝 ⚠️待確認
struct BoardScoreConfig {
    int four = 2;   // 剛好連續 4 子
    int three = 1;  // 剛好連續 3 子
};

struct MatchConfig {
    TimeMs regenInterval = 2000;  // spec §4：500–10000 且為 500 的倍數
    int maxEnergy = 10;
    int startEnergy = 3;          // spec §4
    TimeMs placeCooldown = 500;   // spec §5
    TimeMs countdown = 3000;      // spec G2
    int minLineLength = 5;        // spec W1
    MatchMode mode = MatchMode::TimeLimit;  // spec G1b ⚠️待確認
    TimeMs timeLimit = 180000;    // 限時模式：60000／180000／300000，以及展示延長賽用的 3000
    int targetScore = 20;         // 達分模式：5–100 ⚠️待確認
    TimeMs overtime = 60000;      // spec W10：限時模式同分時的延長賽長度 ⚠️待確認
    BoardScoreConfig boardScore;  // spec W11
    bool showAiInfo = false;      // spec M1a，僅 M1 使用，只影響 UI
    SkillConfig skill;
    AIConfig ai;  // 僅 M1 使用
};
