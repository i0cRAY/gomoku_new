#include <gtest/gtest.h>

#include <memory>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "arena.h"

// spec §11：AI 強化的跑分工具（design §4.8）

TEST(ArenaRateTest, Spec11_WinRateWithInterval) {
    const RateInterval even = winRate(200, 400);
    EXPECT_DOUBLE_EQ(even.rate, 0.5);
    EXPECT_NEAR(even.low, 0.451, 0.0005);  // 0.5 ± 1.96 × √(0.25 / 400)
    EXPECT_NEAR(even.high, 0.549, 0.0005);

    const RateInterval strong = winRate(304, 400);
    EXPECT_DOUBLE_EQ(strong.rate, 0.76);
    EXPECT_NEAR(strong.low, 0.7181, 0.0005);
    EXPECT_NEAR(strong.high, 0.8019, 0.0005);
}

TEST(ArenaRateTest, Spec11_DrawCountsAsHalf) {
    ArenaResult result;
    result.games = 4;
    result.wins = 1;
    result.draws = 2;
    result.losses = 1;
    EXPECT_DOUBLE_EQ(result.points(), 2.0);
    EXPECT_DOUBLE_EQ(winRate(result.points(), result.games).rate, 0.5);
}

TEST(ArenaRateTest, Spec11_IntervalStaysWithinZeroAndOne) {
    const RateInterval all = winRate(10, 10);
    EXPECT_DOUBLE_EQ(all.rate, 1.0);
    EXPECT_DOUBLE_EQ(all.high, 1.0);
    const RateInterval none = winRate(0, 10);
    EXPECT_DOUBLE_EQ(none.low, 0.0);
}

// ---- decide 時間的百分位數（T27a） ----

TEST(ArenaPercentileTest, Spec11_NearestRank) {
    std::vector<float> values;
    for (int i = 20000; i >= 1; --i) {  // 沒有排序過的輸入
        values.push_back(static_cast<float>(i));
    }
    EXPECT_FLOAT_EQ(percentile(values, 0.9999), 19998.0f);  // 20000 筆中只有 2 筆比它大
    EXPECT_FLOAT_EQ(percentile(values, 0.5), 10000.0f);
    EXPECT_FLOAT_EQ(percentile(values, 1.0), 20000.0f);
}

TEST(ArenaPercentileTest, Spec11_SingleOutlierDoesNotMovePercentile) {
    std::vector<float> values(10000, 1.0f);
    values[1234] = 99.0f;
    EXPECT_FLOAT_EQ(percentile(values, 0.9999), 1.0f);
    values[4321] = 99.0f;  // 超過萬分之一就看得出來
    EXPECT_FLOAT_EQ(percentile(values, 0.9999), 99.0f);
}

TEST(ArenaPercentileTest, Spec11_FewOrNoSamples) {
    EXPECT_FLOAT_EQ(percentile({}, 0.9999), 0.0f);
    EXPECT_FLOAT_EQ(percentile({3.0f, 7.0f, 5.0f}, 0.9999), 7.0f);  // 不到一萬筆時就是最長值
}

TEST(ArenaArgsTest, Spec11_Defaults) {
    std::string error;
    const auto options = parseArenaArgs({}, error);
    ASSERT_TRUE(options.has_value()) << error;
    EXPECT_EQ(options->games, 400);
    EXPECT_EQ(options->modes, (std::vector<MatchMode>{MatchMode::TimeLimit, MatchMode::ScoreTarget}));
    EXPECT_EQ(options->skill, ArenaSkill::None);
    EXPECT_EQ(options->a, ArenaEngine::New);
    EXPECT_EQ(options->b, ArenaEngine::Baseline);
    EXPECT_FALSE(options->reserve.has_value());
    EXPECT_FALSE(options->vcfMargin.has_value());
    EXPECT_FALSE(options->reaction.has_value());
    EXPECT_FALSE(options->timing.has_value());
}

TEST(ArenaArgsTest, Spec11_ParsesAllOptions) {
    std::string error;
    const auto options = parseArenaArgs(
        {"--games", "12", "--mode", "score", "--seed", "7", "--skill", "destroy", "--a", "baseline", "--b", "new",
         "--reserve", "3", "--vcf-margin", "10", "--reaction", "250", "--timing", "ready"},
        error);
    ASSERT_TRUE(options.has_value()) << error;
    EXPECT_EQ(options->games, 12);
    EXPECT_EQ(options->modes, std::vector<MatchMode>{MatchMode::ScoreTarget});
    EXPECT_EQ(options->seed, 7u);
    EXPECT_EQ(options->skill, ArenaSkill::Destroy);
    EXPECT_EQ(options->a, ArenaEngine::Baseline);
    EXPECT_EQ(options->b, ArenaEngine::New);
    EXPECT_EQ(options->reserve, std::optional<int>(3));
    EXPECT_EQ(options->vcfMargin, std::optional<int>(10));
    EXPECT_EQ(options->reaction, std::optional<TimeMs>(250));
    EXPECT_EQ(options->timing, std::optional<DecisionTiming>(DecisionTiming::Ready));
}

TEST(ArenaArgsTest, Spec11_ParsesFrozenT25) {
    std::string error;
    const auto options = parseArenaArgs({"--a", "t25", "--b", "t25"}, error);
    ASSERT_TRUE(options.has_value()) << error;
    EXPECT_EQ(options->a, ArenaEngine::T25);
    EXPECT_EQ(options->b, ArenaEngine::T25);
}

TEST(ArenaArgsTest, Spec11_ParsesFrozenT26) {
    std::string error;
    const auto options = parseArenaArgs({"--a", "t26", "--b", "t26"}, error);
    ASSERT_TRUE(options.has_value()) << error;
    EXPECT_EQ(options->a, ArenaEngine::T26);
    EXPECT_EQ(options->b, ArenaEngine::T26);
}

TEST(ArenaArgsTest, Spec11_ParsesFrozenT27) {
    std::string error;
    const auto options = parseArenaArgs({"--a", "t27", "--b", "t27"}, error);
    ASSERT_TRUE(options.has_value()) << error;
    EXPECT_EQ(options->a, ArenaEngine::T27);
    EXPECT_EQ(options->b, ArenaEngine::T27);
}

TEST(ArenaArgsTest, Spec11_ParsesFrozenT30) {
    std::string error;
    const auto options = parseArenaArgs({"--a", "t30", "--b", "t30"}, error);
    ASSERT_TRUE(options.has_value()) << error;
    EXPECT_EQ(options->a, ArenaEngine::T30);
    EXPECT_EQ(options->b, ArenaEngine::T30);
}

TEST(ArenaArgsTest, Spec11_ParsesFrozenT31) {
    std::string error;
    const auto options = parseArenaArgs({"--a", "t31", "--b", "t31"}, error);
    ASSERT_TRUE(options.has_value()) << error;
    EXPECT_EQ(options->a, ArenaEngine::T31);
    EXPECT_EQ(options->b, ArenaEngine::T31);
}

TEST(ArenaArgsTest, Spec11_ParsesFrozenT32) {
    std::string error;
    const auto options = parseArenaArgs({"--a", "t32", "--b", "t32"}, error);
    ASSERT_TRUE(options.has_value()) << error;
    EXPECT_EQ(options->a, ArenaEngine::T32);
    EXPECT_EQ(options->b, ArenaEngine::T32);
}

TEST(ArenaArgsTest, Spec11_ParsesFrozenT33) {
    std::string error;
    const auto options = parseArenaArgs({"--a", "t33", "--b", "t33"}, error);
    ASSERT_TRUE(options.has_value()) << error;
    EXPECT_EQ(options->a, ArenaEngine::T33);
    EXPECT_EQ(options->b, ArenaEngine::T33);
}

TEST(ArenaArgsTest, Spec11_ParsesJobs) {
    std::string error;
    EXPECT_EQ(parseArenaArgs({}, error)->jobs, 1);
    const auto options = parseArenaArgs({"--jobs", "12"}, error);
    ASSERT_TRUE(options.has_value()) << error;
    EXPECT_EQ(options->jobs, 12);
}

TEST(ArenaArgsTest, Spec11_RejectsInvalidArguments) {
    for (const std::vector<std::string>& args : std::vector<std::vector<std::string>>{
             {"--games", "0"}, {"--games", "abc"}, {"--games"}, {"--mode", "fast"}, {"--skill", "bomb"},
             {"--a", "old"}, {"--b", "t99"}, {"--jobs", "0"}, {"--jobs", "x"}, {"--seed", "-1"}, {"--reserve", "x"}, {"--vcf-margin", "-2"}, {"--reaction", "0"}, {"--timing", "fast"}, {"--unknown"}}) {
        std::string error;
        EXPECT_FALSE(parseArenaArgs(args, error).has_value()) << args[0];
        EXPECT_FALSE(error.empty());
    }
}

namespace {

// Debug 建置一場要 1–2 秒，單元測試只跑 2 場（一場執黑、一場執白）
ArenaOptions twoGames(ArenaSkill skill) {
    ArenaOptions options;
    options.games = 2;
    options.seed = 3;
    options.skill = skill;
    return options;
}

}  // namespace

TEST(ArenaRunTest, Spec11_EveryGameFinishesAndColorsAlternate) {
    for (MatchMode mode : {MatchMode::TimeLimit, MatchMode::ScoreTarget}) {
        const ArenaResult result = runArena(twoGames(ArenaSkill::None), mode);
        EXPECT_EQ(result.games, 2);
        EXPECT_EQ(result.wins + result.losses + result.draws, 2);
        EXPECT_EQ(result.unfinished, 0);
        EXPECT_EQ(result.blackGames, 1);
        EXPECT_EQ(result.whiteGames, 1);
        EXPECT_GT(result.a.decisions, 0);
        EXPECT_GT(result.b.decisions, 0);
        EXPECT_GT(result.a.score + result.b.score, 0);
    }
}

TEST(ArenaRunTest, Spec11_EveryFourGamesCoverColorAndFirstDecider) {
    for (int start : {0, 4}) {
        std::set<std::pair<PlayerId, PlayerId>> seen;
        for (int g = start; g < start + 4; ++g) {
            seen.insert({arenaColorOfA(g), arenaFirstAI(g)});
        }
        EXPECT_EQ(seen.size(), 4u);
    }
}

TEST(ArenaRunTest, Spec11_RecordsCpuTimeOfEveryDecideCall) {
    const ArenaResult result = runArena(twoGames(ArenaSkill::None), MatchMode::ScoreTarget);
    for (const SideStats* side : {&result.a, &result.b}) {
        EXPECT_EQ(static_cast<long long>(side->cpuMs.size()), side->decisions);  // 母體是全部呼叫
        EXPECT_GT(percentile(side->cpuMs, 1.0), 0.0f);
    }
}

TEST(ArenaRunTest, Spec11_SameOptionsGiveSameResult) {
    const ArenaResult first = runArena(twoGames(ArenaSkill::Random), MatchMode::ScoreTarget);
    const ArenaResult second = runArena(twoGames(ArenaSkill::Random), MatchMode::ScoreTarget);
    EXPECT_EQ(first.wins, second.wins);
    EXPECT_EQ(first.losses, second.losses);
    EXPECT_EQ(first.draws, second.draws);
    EXPECT_DOUBLE_EQ(first.blackPoints, second.blackPoints);
    for (auto side : {&ArenaResult::a, &ArenaResult::b}) {
        EXPECT_EQ((first.*side).score, (second.*side).score);
        EXPECT_EQ((first.*side).skillUses, (second.*side).skillUses);
        EXPECT_EQ((first.*side).rejections, (second.*side).rejections);
        EXPECT_EQ((first.*side).decisions, (second.*side).decisions);
    }
}

// 每場的 seed 事先決定，平行執行不能影響任何結果；執行緒比場數多時也一樣
TEST(ArenaRunTest, Spec11_JobsDoNotChangeResult) {
    ArenaOptions options = twoGames(ArenaSkill::Random);
    options.games = 5;
    const ArenaResult serial = runArena(options, MatchMode::ScoreTarget);
    options.jobs = 8;
    const ArenaResult parallel = runArena(options, MatchMode::ScoreTarget);
    EXPECT_EQ(parallel.games, 5);
    EXPECT_EQ(serial.wins, parallel.wins);
    EXPECT_EQ(serial.losses, parallel.losses);
    EXPECT_EQ(serial.draws, parallel.draws);
    EXPECT_EQ(serial.unfinished, parallel.unfinished);
    EXPECT_EQ(serial.blackGames, parallel.blackGames);
    EXPECT_EQ(serial.whiteGames, parallel.whiteGames);
    EXPECT_DOUBLE_EQ(serial.blackPoints, parallel.blackPoints);
    EXPECT_DOUBLE_EQ(serial.whitePoints, parallel.whitePoints);
    for (auto side : {&ArenaResult::a, &ArenaResult::b}) {
        EXPECT_EQ((serial.*side).score, (parallel.*side).score);
        EXPECT_EQ((serial.*side).skillUses, (parallel.*side).skillUses);
        EXPECT_EQ((serial.*side).rejections, (parallel.*side).rejections);
        EXPECT_EQ((serial.*side).decisions, (parallel.*side).decisions);
        EXPECT_EQ((parallel.*side).cpuMs.size(), static_cast<std::size_t>((parallel.*side).decisions));
    }
}

TEST(ArenaRunTest, Spec11_DifferentSeedGivesDifferentGames) {
    ArenaOptions other = twoGames(ArenaSkill::None);
    other.seed = 4;
    const ArenaResult a = runArena(twoGames(ArenaSkill::None), MatchMode::TimeLimit);
    const ArenaResult b = runArena(other, MatchMode::TimeLimit);
    EXPECT_NE(a.a.score * 1000 + a.b.score, b.a.score * 1000 + b.b.score);
}

TEST(ArenaRunTest, Spec11_NoSkillModeNeverUsesSkills) {
    const ArenaResult result = runArena(twoGames(ArenaSkill::None), MatchMode::TimeLimit);
    EXPECT_EQ(result.a.skillUses, 0);
    EXPECT_EQ(result.b.skillUses, 0);
}

TEST(ArenaRunTest, Spec11_ForcedSkillIsUsed) {
    const ArenaResult result = runArena(twoGames(ArenaSkill::Destroy), MatchMode::TimeLimit);
    EXPECT_GT(result.a.skillUses, 0);
    EXPECT_GT(result.b.skillUses, 0);
    EXPECT_LE(result.a.skillUses, 2);  // SX3：每局最多一次
    EXPECT_LE(result.b.skillUses, 2);
}

TEST(ArenaRunTest, Spec11_SameEngineOnBothSidesIsSymmetric) {
    ArenaOptions options = twoGames(ArenaSkill::None);
    options.a = ArenaEngine::Baseline;
    options.b = ArenaEngine::Baseline;
    const ArenaResult result = runArena(options, MatchMode::ScoreTarget);
    EXPECT_EQ(result.games, 2);
    EXPECT_EQ(result.unfinished, 0);
}

TEST(ArenaFormatTest, Spec11_ReportShowsRateAndRejections) {
    ArenaOptions options = twoGames(ArenaSkill::None);
    ArenaResult result;
    result.games = 4;
    result.wins = 3;
    result.losses = 1;
    result.blackGames = 2;
    result.whiteGames = 2;
    result.blackPoints = 2;
    result.whitePoints = 1;
    result.b.rejections[RejectReason::NoEnergy] = 2;
    const std::string text = formatResult(options, MatchMode::TimeLimit, result);
    EXPECT_NE(text.find("75.0%"), std::string::npos) << text;
    EXPECT_NE(text.find("能量不足 2"), std::string::npos) << text;
    EXPECT_NE(text.find("限時"), std::string::npos) << text;
}

TEST(ArenaFormatTest, Spec11_ReportShowsCpuPercentileAndMax) {
    ArenaResult result;
    result.games = 1;
    result.a.decisions = 10000;
    result.a.cpuMs.assign(10000, 2.5f);
    result.a.cpuMs[0] = 8.25f;
    result.a.totalDecideMs = 5000.0;
    result.a.maxDecideMs = 21.75;
    const std::string text = formatResult(twoGames(ArenaSkill::None), MatchMode::TimeLimit, result);
    EXPECT_NE(text.find("A 99.99 百分位 2.50 ms 最長 8.25 ms"), std::string::npos) << text;
    EXPECT_NE(text.find("A 平均 0.500 ms 最長 21.75 ms"), std::string::npos) << text;
}

TEST(ArenaRunTest, A15_ReserveOptionChangesNewEngineOnly) {
    ArenaOptions keep = twoGames(ArenaSkill::None);
    keep.reserve = 9;  // 幾乎不下不緊急的棋
    const ArenaResult held = runArena(keep, MatchMode::ScoreTarget);
    const ArenaResult normal = runArena(twoGames(ArenaSkill::None), MatchMode::ScoreTarget);
    EXPECT_NE(held.a.decisions, normal.a.decisions);  // 比決策次數：達分模式的總分容易剛好相同
}

// ---- 凍結的 T25（T26a） ----

TEST(ArenaRunTest, Spec11_FrozenT25OnBothSides) {
    ArenaOptions options = twoGames(ArenaSkill::None);
    options.a = ArenaEngine::T25;
    options.b = ArenaEngine::T25;
    const ArenaResult result = runArena(options, MatchMode::TimeLimit);
    EXPECT_EQ(result.games, 2);
    EXPECT_EQ(result.unfinished, 0);
    EXPECT_GT(result.a.decisions, 0);
    EXPECT_GT(result.b.decisions, 0);
    EXPECT_EQ(result.a.skillUses, 0);  // 無技能
    EXPECT_EQ(result.b.skillUses, 0);
    EXPECT_TRUE(result.a.rejections.empty());
    EXPECT_TRUE(result.b.rejections.empty());
}

TEST(ArenaRunTest, Spec11_FrozenT25UsesForcedSkill) {
    ArenaOptions options = twoGames(ArenaSkill::Destroy);
    options.a = ArenaEngine::T25;
    const ArenaResult result = runArena(options, MatchMode::TimeLimit);
    EXPECT_GT(result.a.skillUses, 0);
    EXPECT_LE(result.a.skillUses, 2);  // SX3：每局最多一次
}

TEST(ArenaRunTest, Spec11_NewEngineOptionsDoNotAffectFrozenT25) {
    ArenaOptions plain = twoGames(ArenaSkill::None);
    plain.a = ArenaEngine::T25;
    ArenaOptions tuned = plain;
    tuned.reserve = 9;
    tuned.vcfMargin = 10;
    const ArenaResult x = runArena(plain, MatchMode::ScoreTarget);
    const ArenaResult y = runArena(tuned, MatchMode::ScoreTarget);
    EXPECT_EQ(x.a.score, y.a.score);
    EXPECT_EQ(x.b.score, y.b.score);
    EXPECT_EQ(x.a.decisions, y.a.decisions);
    EXPECT_EQ(x.wins, y.wins);
}

// ---- 凍結的 T26（T27） ----

TEST(ArenaRunTest, Spec11_FrozenT26OnBothSides) {
    ArenaOptions options = twoGames(ArenaSkill::None);
    options.a = ArenaEngine::T26;
    options.b = ArenaEngine::T26;
    const ArenaResult result = runArena(options, MatchMode::TimeLimit);
    EXPECT_EQ(result.games, 2);
    EXPECT_EQ(result.unfinished, 0);
    EXPECT_GT(result.a.decisions, 0);
    EXPECT_GT(result.b.decisions, 0);
    EXPECT_EQ(result.a.skillUses, 0);  // 無技能
    EXPECT_EQ(result.b.skillUses, 0);
    EXPECT_TRUE(result.a.rejections.empty());
    EXPECT_TRUE(result.b.rejections.empty());
}

TEST(ArenaRunTest, Spec11_NewEngineOptionsDoNotAffectFrozenT26) {
    ArenaOptions plain = twoGames(ArenaSkill::None);
    plain.a = ArenaEngine::T26;
    ArenaOptions tuned = plain;
    tuned.reserve = 9;
    tuned.vcfMargin = 10;
    tuned.reaction = 250;
    tuned.timing = DecisionTiming::Ready;
    const ArenaResult x = runArena(plain, MatchMode::ScoreTarget);
    const ArenaResult y = runArena(tuned, MatchMode::ScoreTarget);
    EXPECT_EQ(x.a.score, y.a.score);
    EXPECT_EQ(x.b.score, y.b.score);
    EXPECT_EQ(x.a.decisions, y.a.decisions);
    EXPECT_EQ(x.wins, y.wins);
}

TEST(ArenaRunTest, Spec11_NewEngineOptionsDoNotAffectFrozenT27) {
    ArenaOptions plain = twoGames(ArenaSkill::None);
    plain.a = ArenaEngine::T27;
    ArenaOptions tuned = plain;
    tuned.reserve = 9;
    tuned.vcfMargin = 10;
    tuned.reaction = 250;
    tuned.timing = DecisionTiming::Fixed;  // 凍結的設定是 ready
    const ArenaResult x = runArena(plain, MatchMode::ScoreTarget);
    const ArenaResult y = runArena(tuned, MatchMode::ScoreTarget);
    EXPECT_EQ(x.a.score, y.a.score);
    EXPECT_EQ(x.b.score, y.b.score);
    EXPECT_EQ(x.a.decisions, y.a.decisions);
    EXPECT_EQ(x.wins, y.wins);
}

TEST(ArenaRunTest, Spec11_NewEngineOptionsDoNotAffectFrozenT30) {
    ArenaOptions plain = twoGames(ArenaSkill::None);
    plain.a = ArenaEngine::T30;
    ArenaOptions tuned = plain;
    tuned.reserve = 9;
    tuned.vcfMargin = 10;
    tuned.reaction = 250;
    tuned.timing = DecisionTiming::Fixed;  // 凍結的設定是 ready
    const ArenaResult x = runArena(plain, MatchMode::ScoreTarget);
    const ArenaResult y = runArena(tuned, MatchMode::ScoreTarget);
    EXPECT_EQ(x.a.score, y.a.score);
    EXPECT_EQ(x.b.score, y.b.score);
    EXPECT_EQ(x.a.decisions, y.a.decisions);
    EXPECT_EQ(x.wins, y.wins);
}

TEST(ArenaRunTest, Spec11_NewEngineOptionsDoNotAffectFrozenT31) {
    ArenaOptions plain = twoGames(ArenaSkill::None);
    plain.a = ArenaEngine::T31;
    ArenaOptions tuned = plain;
    tuned.reserve = 9;
    tuned.vcfMargin = 10;
    tuned.reaction = 250;
    tuned.timing = DecisionTiming::Fixed;  // 凍結的設定是 ready
    const ArenaResult x = runArena(plain, MatchMode::ScoreTarget);
    const ArenaResult y = runArena(tuned, MatchMode::ScoreTarget);
    EXPECT_EQ(x.a.score, y.a.score);
    EXPECT_EQ(x.b.score, y.b.score);
    EXPECT_EQ(x.a.decisions, y.a.decisions);
    EXPECT_EQ(x.wins, y.wins);
}

TEST(ArenaRunTest, Spec11_NewEngineOptionsDoNotAffectFrozenT32) {
    ArenaOptions plain = twoGames(ArenaSkill::None);
    plain.a = ArenaEngine::T32;
    ArenaOptions tuned = plain;
    tuned.reserve = 9;
    tuned.vcfMargin = 10;
    tuned.reaction = 250;
    tuned.timing = DecisionTiming::Fixed;  // 凍結的設定是 ready
    const ArenaResult x = runArena(plain, MatchMode::ScoreTarget);
    const ArenaResult y = runArena(tuned, MatchMode::ScoreTarget);
    EXPECT_EQ(x.a.score, y.a.score);
    EXPECT_EQ(x.b.score, y.b.score);
    EXPECT_EQ(x.a.decisions, y.a.decisions);
    EXPECT_EQ(x.wins, y.wins);
}

TEST(ArenaRunTest, Spec11_NewEngineOptionsDoNotAffectFrozenT33) {
    ArenaOptions plain = twoGames(ArenaSkill::None);
    plain.a = ArenaEngine::T33;
    ArenaOptions tuned = plain;
    tuned.reserve = 9;
    tuned.vcfMargin = 10;
    tuned.reaction = 250;
    tuned.timing = DecisionTiming::Fixed;  // 凍結的設定是 ready
    const ArenaResult x = runArena(plain, MatchMode::ScoreTarget);
    const ArenaResult y = runArena(tuned, MatchMode::ScoreTarget);
    EXPECT_EQ(x.a.score, y.a.score);
    EXPECT_EQ(x.b.score, y.b.score);
    EXPECT_EQ(x.a.decisions, y.a.decisions);
    EXPECT_EQ(x.wins, y.wins);
}

TEST(ArenaRunTest, A2_TimingOptionsChangeNewEngine) {
    ArenaOptions fixed = twoGames(ArenaSkill::None);
    fixed.timing = DecisionTiming::Fixed;  // 預設是 ready（T27），指定非預設值才看得出差別
    const ArenaResult changed = runArena(fixed, MatchMode::ScoreTarget);
    const ArenaResult normal = runArena(twoGames(ArenaSkill::None), MatchMode::ScoreTarget);
    EXPECT_NE(changed.a.decisions, normal.a.decisions);
    EXPECT_EQ(changed.unfinished, 0);
}

// ---- 隨機開局（T33a） ----

namespace {

// 每次都回傳同一個動作的假 AI
class FixedAI : public AIPlayer {
public:
    explicit FixedAI(std::optional<Action> action) : action(std::move(action)) {}
    SkillId chooseSkill() override { return SkillId::Destroy; }
    std::optional<Action> decide(const PlayerView&) override { return action; }
    void newGame() override {}

private:
    std::optional<Action> action;
};

std::unique_ptr<AIPlayer> placerAt(Pos p) {
    return std::make_unique<FixedAI>(PlaceAction{PlayerId::Black, p});
}

Pos placed(const std::optional<Action>& action) {
    return std::get<PlaceAction>(action.value()).pos;
}

constexpr Pos kCorner{0, 0};  // 中央 7×7 之外

bool inCenterArea(Pos p) {
    return p.x >= 4 && p.x <= 10 && p.y >= 4 && p.y <= 10;
}

}  // namespace

TEST(ArenaOpeningTest, Spec11_ReplacesOnlyFirstStones) {
    const auto ai = withRandomOpening(placerAt(kCorner), 2, 1);
    PlayerView view;
    const Pos first = placed(ai->decide(view));
    EXPECT_TRUE(inCenterArea(first));
    view.board.set(first, Cell::Black);
    const Pos second = placed(ai->decide(view));
    EXPECT_TRUE(inCenterArea(second));
    EXPECT_FALSE(second == first);
    EXPECT_EQ(placed(ai->decide(view)), kCorner);
}

TEST(ArenaOpeningTest, Spec11_ZeroStonesKeepsActions) {
    EXPECT_EQ(placed(withRandomOpening(placerAt(kCorner), 0, 1)->decide(PlayerView{})), kCorner);
}

TEST(ArenaOpeningTest, Spec11_AvoidsOccupiedCellsAndOpponentZones) {
    PlayerView view;  // 中央 7×7 只剩 (4,4)、(5,4)、(6,4) 三格空格
    for (int y = 4; y <= 10; ++y) {
        for (int x = 4; x <= 10; ++x) {
            if (y != 4 || x > 6) {
                view.board.set({x, y}, x % 2 == 0 ? Cell::White : Cell::Destroyed);
            }
        }
    }
    view.now = 1000;
    view.zones.push_back({{4, 4}, PlayerId::White, 2000});  // 對手的禁區：不能下
    view.zones.push_back({{6, 4}, PlayerId::Black, 2000});  // 自己的禁區：可以下
    std::set<int> columns;
    for (std::uint32_t seed = 0; seed < 40; ++seed) {
        const Pos p = placed(withRandomOpening(placerAt(kCorner), 1, seed)->decide(view));
        EXPECT_EQ(p.y, 4);
        columns.insert(p.x);
    }
    EXPECT_EQ(columns, (std::set<int>{5, 6}));
}

TEST(ArenaOpeningTest, Spec11_KeepsActionWhenCenterIsFull) {
    PlayerView view;
    for (int y = 4; y <= 10; ++y) {
        for (int x = 4; x <= 10; ++x) {
            view.board.set({x, y}, Cell::Destroyed);
        }
    }
    EXPECT_EQ(placed(withRandomOpening(placerAt(kCorner), 1, 1)->decide(view)), kCorner);
}

TEST(ArenaOpeningTest, Spec11_OtherDecisionsPassThrough) {
    EXPECT_EQ(withRandomOpening(std::make_unique<FixedAI>(std::nullopt), 2, 1)->decide(PlayerView{}), std::nullopt);
    const auto skill = withRandomOpening(
        std::make_unique<FixedAI>(SkillAction{PlayerId::Black, SkillId::Destroy, kCorner}), 2, 1);
    EXPECT_TRUE(std::holds_alternative<SkillAction>(skill->decide(PlayerView{}).value()));
    EXPECT_EQ(skill->chooseSkill(), SkillId::Destroy);
}

TEST(ArenaOpeningTest, Spec11_FourGamesShareOneOpening) {
    for (int g = 1; g < 4; ++g) {
        EXPECT_EQ(arenaOpeningSeed(1, g, PlayerId::Black), arenaOpeningSeed(1, 0, PlayerId::Black));
    }
    EXPECT_NE(arenaOpeningSeed(1, 4, PlayerId::Black), arenaOpeningSeed(1, 0, PlayerId::Black));
    EXPECT_NE(arenaOpeningSeed(1, 0, PlayerId::White), arenaOpeningSeed(1, 0, PlayerId::Black));
    EXPECT_NE(arenaOpeningSeed(2, 0, PlayerId::Black), arenaOpeningSeed(1, 0, PlayerId::Black));
}

TEST(ArenaRateTest, Spec11_IntervalUsesOpeningsAsUnits) {
    // 兩個開局，各 4 場：一個全勝、一個全敗。誤差 = 1.96 × √(2 × (2² + 2²)) ÷ 8 = 0.98
    const RateInterval split = openingWinRate({4.0, 0.0}, 8);
    EXPECT_DOUBLE_EQ(split.rate, 0.5);
    EXPECT_NEAR(split.low, 0.0, 0.021);
    EXPECT_NEAR(split.high, 1.0, 0.021);
    // 每個開局都 2 勝 2 敗：開局之間沒有差異
    const RateInterval same = openingWinRate({2.0, 2.0, 2.0}, 12);
    EXPECT_DOUBLE_EQ(same.low, 0.5);
    EXPECT_DOUBLE_EQ(same.high, 0.5);
}

TEST(ArenaRateTest, Spec11_IntervalHandlesPartialLastOpening) {
    // 最後一個開局只有 2 場：rate = 4/6；偏差 3 − 4 × 2/3 = 1/3、1 − 2 × 2/3 = −1/3
    const RateInterval r = openingWinRate({3.0, 1.0}, 6);
    EXPECT_NEAR(r.rate, 4.0 / 6, 1e-12);
    EXPECT_NEAR(r.rate - r.low, 1.96 * (2.0 / 3) / 6, 1e-9);
}

TEST(ArenaRateTest, Spec11_IntervalFallsBackWithSingleOpening) {
    EXPECT_DOUBLE_EQ(openingWinRate({3.0}, 4).low, winRate(3.0, 4).low);
    EXPECT_DOUBLE_EQ(openingWinRate({}, 0).rate, 0.0);
}

TEST(ArenaArgsTest, Spec11_ParsesOpening) {
    std::string error;
    EXPECT_EQ(parseArenaArgs({}, error)->opening, 2);
    EXPECT_EQ(parseArenaArgs({"--opening", "0"}, error)->opening, 0);
    EXPECT_FALSE(parseArenaArgs({"--opening", "-1"}, error).has_value());
}

TEST(ArenaRunTest, Spec11_ResultRecordsPointsPerOpening) {
    ArenaOptions options = twoGames(ArenaSkill::None);
    options.games = 6;
    options.jobs = 6;
    const ArenaResult result = runArena(options, MatchMode::ScoreTarget);
    ASSERT_EQ(result.openingPoints.size(), 2u);
    EXPECT_DOUBLE_EQ(result.openingPoints[0] + result.openingPoints[1], result.points());
    EXPECT_TRUE(result.a.rejections.empty());
    EXPECT_TRUE(result.b.rejections.empty());
}

TEST(ArenaRunTest, Spec11_OpeningChangesGames) {
    ArenaOptions empty = twoGames(ArenaSkill::None);
    empty.opening = 0;
    EXPECT_NE(runArena(empty, MatchMode::ScoreTarget).a.decisions,
              runArena(twoGames(ArenaSkill::None), MatchMode::ScoreTarget).a.decisions);
}

TEST(ArenaFormatTest, Spec11_ReportUsesOpeningInterval) {
    ArenaResult result;
    result.games = 12;
    result.wins = 6;
    result.losses = 6;
    result.openingPoints = {2.0, 2.0, 2.0};
    const std::string text = formatResult(twoGames(ArenaSkill::None), MatchMode::TimeLimit, result);
    EXPECT_NE(text.find("50.0%–50.0%"), std::string::npos) << text;
    EXPECT_NE(text.find("開局 2 子隨機"), std::string::npos) << text;
}
