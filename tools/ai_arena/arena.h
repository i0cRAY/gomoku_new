#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/ai_player.h"
#include "core/config.h"
#include "core/types.h"

// AI 對戰跑分（spec §11、design §4.8）：A、B 兩個 AI 用 GameController 對戰，統計 A 方的勝率

// new：目前的 AIEngine；baseline：凍結的 BaselineAI（T24）；t25、t26、t27、t30、t31、t32、t33：凍結的 T25AI（T26a）、T26AI（T27）、T27AI（T29）、T30AI（T31）、T31AI（T32）、T32AI（T33）、T33AI（T34）
enum class ArenaEngine { New, Baseline, T25, T26, T27, T30, T31, T32, T33 };
enum class ArenaSkill { None, Random, Dominate, Destroy };  // none：雙方都不用技能（AIConfig::useSkills = false）

struct ArenaOptions {
    int games = 400;
    std::vector<MatchMode> modes{MatchMode::TimeLimit, MatchMode::ScoreTarget};
    std::uint32_t seed = 1;
    int jobs = 1;  // 同時跑幾場；只影響速度與量到的時間，不影響勝負（design §4.8）
    int opening = 2;  // 雙方各自的前幾子隨機下在中央（spec §11）；0：從空盤照常開始
    ArenaSkill skill = ArenaSkill::None;
    ArenaEngine a = ArenaEngine::New;
    ArenaEngine b = ArenaEngine::Baseline;
    std::optional<int> reserve;  // new 改用固定的保留能量 R（spec A15），沒指定時依推算的對手能量調整
    std::optional<int> vcfMargin;  // 指定 new 的 vcfDefenseMargin（spec A20）
    std::optional<TimeMs> reaction;          // 指定 new 的反應時間（spec A2）
    std::optional<DecisionTiming> timing;    // 指定 new 的決策時機（spec A2）
};

// 解析命令列參數（不含程式名稱）；不合法時回傳 nullopt，原因寫進 error
std::optional<ArenaOptions> parseArenaArgs(const std::vector<std::string>& args, std::string& error);
std::string arenaUsage();

struct SideStats {
    long long score = 0;   // 所有場次的分數總和
    int skillUses = 0;     // 成功使用技能的次數
    std::map<RejectReason, int> rejections;
    long long decisions = 0;  // decide 被呼叫的次數
    double totalDecideMs = 0.0;  // 實際經過時間，只做紀錄
    double maxDecideMs = 0.0;
    std::vector<float> cpuMs;  // 每次呼叫 decide 的 CPU 時間（spec §11 的門檻看它的 99.99 百分位數）
};

struct ArenaResult {
    int games = 0;
    int wins = 0;  // 以 A 方計
    int losses = 0;
    int draws = 0;       // 含沒有結束的場次
    int unfinished = 0;  // 模擬 30 分鐘還沒結束
    int blackGames = 0;  // A 方執黑的場數
    double blackPoints = 0.0;
    int whiteGames = 0;
    double whitePoints = 0.0;
    std::vector<double> openingPoints;  // A 方在每個開局（4 場一組）的得分
    SideStats a;
    SideStats b;

    double points() const { return wins + 0.5 * draws; }  // 勝 1、和 0.5
};

// 第 game 場（從 0 起算）A 方的顏色與開局先決策的一方；每 4 場涵蓋所有組合（design §4.8）
PlayerId arenaColorOfA(int game);
PlayerId arenaFirstAI(int game);

// 隨機開局（spec §11）：inner 決定下子時，前 stones 子改下在中央 7×7 內隨機的可下空格；沒有可下的格子時不改
std::unique_ptr<AIPlayer> withRandomOpening(std::unique_ptr<AIPlayer> inner, int stones, std::uint32_t seed);
// 同一組 4 場（每種顏色與先後組合）的開局相同
std::uint32_t arenaOpeningSeed(std::uint32_t seed, int game, PlayerId);

ArenaResult runArena(const ArenaOptions&, MatchMode);

struct RateInterval {
    double rate;
    double low;
    double high;
};

// 勝率（和局算半場）與 95% 信賴區間：rate ± 1.96 × √(rate × (1 − rate) ÷ games)，截在 0–1
RateInterval winRate(double points, int games);

// 以開局為單位的 95% 信賴區間（spec §11、design §4.8）：每個開局 4 場，最後一個可以不滿；不到 2 個開局時同 winRate
RateInterval openingWinRate(const std::vector<double>& openingPoints, int games);

// nearest-rank 百分位數，p 為 0–1；沒有資料時回傳 0
float percentile(std::vector<float> values, double p);

std::string formatResult(const ArenaOptions&, MatchMode, const ArenaResult&);
