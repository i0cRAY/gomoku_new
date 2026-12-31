#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>
#include <variant>

#include "board_test_util.h"
#include "core/ai_engine.h"
#include "core/config.h"
#include "core/player_view.h"
#include "core/threat_search.h"

namespace {

// AIEngine 改收整份 MatchConfig（design §4.8）；其他設定用預設值
MatchConfig matchOf(const AIConfig& ai, const SkillConfig& skill) {
    MatchConfig match;
    match.ai = ai;
    match.skill = skill;
    return match;
}

constexpr TimeMs kReaction = 350;  // spec A2：固定反應時間

struct ViewSpec {
    std::vector<std::string_view> rows;
    SkillId skill = SkillId::Dominate;
    int energy = 7;  // A15：下完剩 6，不論對手能量多少都可以照常下子
    TimeMs cooldownRemaining = 0;  // 0：下子間隔已過
    TimeMs regenProgress = 0;      // 正在累積的那一格已經過的時間（E2）
    std::vector<Pos> zones = {};   // 對手（白）的禁區，尚未到期
    int dominateCharges = 3;
    bool destroyUsed = false;
    TimeMs now = 30000;
};

// 黑方（X）的視角；O 是對手
PlayerView viewOf(const ViewSpec& spec) {
    PlayerView v;
    v.me = PlayerId::Black;
    v.board = boardFromRows(spec.rows);
    v.status = GameStatus::Running;
    v.now = spec.now;
    v.self.energy = spec.energy;
    v.self.skill = spec.skill;
    v.placeCooldownRemaining = spec.cooldownRemaining;
    v.self.regenProgress = spec.regenProgress;
    v.self.dominateCharges = spec.dominateCharges;
    v.self.destroyUsed = spec.destroyUsed;
    for (Pos p : spec.zones) {
        v.zones.push_back({p, PlayerId::White, spec.now + 1000});
    }
    return v;
}

AIEngine engine(std::uint32_t seed = 1) {
    return AIEngine(PlayerId::Black, matchOf(AIConfig{}, SkillConfig{}), seed);
}

std::optional<Pos> placedAt(const std::optional<Action>& action) {
    if (!action) {
        return std::nullopt;
    }
    if (const auto* place = std::get_if<PlaceAction>(&*action)) {
        return place->pos;
    }
    return std::nullopt;
}

// 回傳複本：decide() 的結果常是暫時物件，不能回傳指向它內部的指標
std::optional<SkillAction> skillOf(const std::optional<Action>& action) {
    if (const SkillAction* skill = action ? std::get_if<SkillAction>(&*action) : nullptr) {
        return *skill;
    }
    return std::nullopt;
}

std::set<std::pair<int, int>> cells(std::initializer_list<std::pair<int, int>> list) {
    return std::set<std::pair<int, int>>(list);
}

bool placedIn(const std::optional<Action>& action, const std::set<std::pair<int, int>>& allowed) {
    const auto pos = placedAt(action);
    return pos && allowed.count({pos->x, pos->y}) == 1;
}

bool usedSkill(const std::optional<Action>& action, SkillId skill) {
    const auto s = skillOf(action);
    return s && s->skill == skill;
}

// 模擬炸彈（SB3：以 target 為左上角的 2×2 清空雙方棋子）後，白方的成五點數
int whiteFivePointsAfterBomb(Board board, Pos target) {
    for (int y = target.y; y <= target.y + 1; ++y) {
        for (int x = target.x; x <= target.x + 1; ++x) {
            if (board.inBounds({x, y}) && board.at({x, y}) != Cell::Destroyed) {
                board.set({x, y}, Cell::Empty);
            }
        }
    }
    int count = 0;
    for (int y = 0; y < Board::kSize; ++y) {
        for (int x = 0; x < Board::kSize; ++x) {
            for (int d = 0; d < AIEngine::kDirectionCount; ++d) {
                if (AIEngine::patternAt(board, {x, y}, PlayerId::White, d) == Pattern::Five) {
                    ++count;
                    break;
                }
            }
        }
    }
    return count;
}

// 第 7 列放一排棋子（避免碰到上下邊界）
ViewSpec rowSpec(std::string_view row) {
    return ViewSpec{{"", "", "", "", "", "", "", row}};
}

}  // namespace

// ---- A4：自己一步成五 ----

TEST(AIDecisionTest, A4_CompletesOwnFive) {
    AIEngine ai = engine();
    const auto action = ai.decide(viewOf({{"", "", "", "", "", "", "", ".OXXXX..."}}));
    EXPECT_EQ(placedAt(action), std::optional<Pos>(Pos{6, 7}));
}

TEST(AIDecisionTest, A4_WinBeatsBlocking) {
    AIEngine ai = engine();
    const auto action = ai.decide(viewOf({{"", "", "", "", "", "", "", ".OXXXX...", "", "..OOOO..."}}));
    EXPECT_EQ(placedAt(action), std::optional<Pos>(Pos{6, 7}));
}

TEST(AIDecisionTest, A4_NoActionWhenCannotPlace) {
    AIEngine ai = engine();
    ViewSpec spec{{"", "", "", "", "", "", "", ".OXXXX..."}};
    spec.energy = 0;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

// ---- A5：對手有成五點 ----

TEST(AIDecisionTest, A5_BlocksSingleFivePoint) {
    AIEngine ai = engine();
    const auto action = ai.decide(viewOf({{"", "", "", "", "", "", "", ".XOOOO..."}}));
    EXPECT_EQ(placedAt(action), std::optional<Pos>(Pos{6, 7}));
}

TEST(AIDecisionTest, A5_A5c_DoubleThreatWithBombClearsThreat) {
    AIEngine ai = engine();
    ViewSpec spec{{"", "", "", "", "", "", "", "..OOOO..."}};
    spec.skill = SkillId::Bomb;
    spec.energy = 2;  // S2：炸彈 2 格
    const auto action = ai.decide(viewOf(spec));
    const auto bomb = skillOf(action);
    ASSERT_TRUE(bomb.has_value());
    EXPECT_EQ(bomb->skill, SkillId::Bomb);
    ASSERT_TRUE(bomb->target.has_value());
    // 2×2 以目標為左上角，要涵蓋 (2..5, 7) 的威脅棋子
    EXPECT_GE(bomb->target->x, 1);
    EXPECT_LE(bomb->target->x, 5);
    EXPECT_GE(bomb->target->y, 6);
    EXPECT_LE(bomb->target->y, 7);
    EXPECT_EQ(whiteFivePointsAfterBomb(viewOf(spec).board, *bomb->target), 0);  // 炸完後擋得住
}

TEST(AIDecisionTest, A5c_PrefersNotClearingOwnStones) {
    // 第 6 列有兩顆黑子；從第 6 列炸會清掉它們，所以選第 7 列為左上角
    AIEngine ai = engine();
    ViewSpec spec{{"", "", "", "", "", "", "..X.X....", "..OOOO..."}};
    spec.skill = SkillId::Bomb;
    const auto bomb = skillOf(ai.decide(viewOf(spec)));
    ASSERT_TRUE(bomb.has_value());
    ASSERT_TRUE(bomb->target.has_value());
    EXPECT_EQ(bomb->target->y, 7);
    EXPECT_EQ(whiteFivePointsAfterBomb(viewOf(spec).board, *bomb->target), 0);
}

TEST(AIDecisionTest, A5c_TargetReproducibleWithSeed) {
    for (std::uint32_t seed : {1u, 2u, 7u}) {
        AIEngine a = engine(seed);
        AIEngine b = engine(seed);
        ViewSpec spec = rowSpec("..OOOO...");
        spec.skill = SkillId::Bomb;
        const auto x = skillOf(a.decide(viewOf(spec)));
        const auto y = skillOf(b.decide(viewOf(spec)));
        ASSERT_TRUE(x.has_value());
        ASSERT_TRUE(y.has_value());
        EXPECT_EQ(x->target, y->target);
    }
}

TEST(AIDecisionTest, A5_DoubleThreatWithDominateStillBlocksOne) {
    AIEngine ai = engine();
    const auto action = ai.decide(viewOf({{"", "", "", "", "", "", "", "..OOOO..."}}));
    EXPECT_TRUE(placedIn(action, cells({{1, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A5_DoubleThreatWithBombButNoEnergyForItBlocksOne) {
    SkillConfig skill;
    skill.bombCost = 2;
    AIEngine ai(PlayerId::Black, matchOf(AIConfig{}, skill), 1);
    ViewSpec spec{{"", "", "", "", "", "", "", "..OOOO..."}};
    spec.skill = SkillId::Bomb;
    spec.energy = 1;  // 能下子，但不夠用炸彈（2 格）
    const auto action = ai.decide(viewOf(spec));
    EXPECT_TRUE(placedIn(action, cells({{1, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A5_CannotPlaceButBombReadyBombs) {
    AIEngine ai = engine();
    ViewSpec spec{{"", "", "", "", "", "", "", ".XOOOO..."}};
    spec.skill = SkillId::Bomb;
    spec.cooldownRemaining = 300;  // 下子間隔未過
    const auto action = ai.decide(viewOf(spec));
    const auto bomb = skillOf(action);
    ASSERT_TRUE(bomb.has_value());
    EXPECT_EQ(bomb->skill, SkillId::Bomb);
}

TEST(AIDecisionTest, A5_CannotPlaceAndNoBombDoesNothing) {
    AIEngine ai = engine();
    ViewSpec spec{{"", "", "", "", "", "", "", ".XOOOO..."}};
    spec.energy = 0;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A5_BlockChoiceMinimisesThreat) {
    // 兩個成五點：(6,7) 只擋橫向；(6,9) 是另一條線。擋任何一個都剩 1 個成五點，所以兩者都可以，
    // 但結果一定是成五點之一
    AIEngine ai = engine();
    const auto action =
        ai.decide(viewOf({{"", "", "", "", "", "", "", ".XOOOO...", "", ".XOOOO..."}}));
    EXPECT_TRUE(placedIn(action, cells({{6, 7}, {6, 9}})));
}

// ---- A6：自己能形成活四 ----

TEST(AIDecisionTest, A6_MakesOpenFour) {
    AIEngine ai = engine();
    const auto action = ai.decide(viewOf({{"", "", "", "", "", "", "", "...XXX..."}}));
    EXPECT_TRUE(placedIn(action, cells({{2, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A6_OpenFourBeatsBlockingOpenThree) {
    AIEngine ai = engine();
    const auto action = ai.decide(viewOf({{"", "", "", "", "", "", "", "...XXX...", "", "...OOO..."}}));
    EXPECT_TRUE(placedIn(action, cells({{2, 7}, {6, 7}})));
}

// ---- A7：對手有活三 ----

TEST(AIDecisionTest, A7_BlocksOpenThreeAtEnd) {
    AIEngine ai = engine();
    const auto action = ai.decide(viewOf({{"", "", "", "", "", "", "", "...OOO..."}}));
    EXPECT_TRUE(placedIn(action, cells({{2, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A7_JumpThreeCanBeBlockedInTheGap) {
    AIEngine ai = engine();
    const auto action = ai.decide(viewOf({{"", "", "", "", "", "", "", "..OO.O..."}}));
    EXPECT_TRUE(placedIn(action, cells({{1, 7}, {4, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A7_PrefersBlockThatHelpsSelf) {
    // 兩端都能擋；(6,7) 同時讓自己直向形成活三，評分較高
    AIEngine ai = engine();
    const auto action = ai.decide(viewOf({{"", "", "", "", "", "......X", "......X", "...OOO..."}}));
    EXPECT_EQ(placedAt(action), std::optional<Pos>(Pos{6, 7}));
}

// ---- A9：沒有威脅時不浪費技能 ----

TEST(AIDecisionTest, A9_BombOwnerPlacesWhenNoThreat) {
    AIEngine ai = engine();
    ViewSpec spec{{"", "", "", "", "", "", "", ".....X..."}};
    spec.skill = SkillId::Bomb;
    const auto action = ai.decide(viewOf(spec));
    EXPECT_TRUE(placedAt(action).has_value());
}

// ---- A9：評分 ----

TEST(AIDecisionTest, A9_A12_EmptyBoardPlaysCenter) {
    AIEngine ai = engine();
    EXPECT_EQ(placedAt(ai.decide(viewOf({{""}}))), std::optional<Pos>(Pos{7, 7}));
}

TEST(AIDecisionTest, A9_NoActionWhenCannotPlace) {
    AIEngine ai = engine();
    ViewSpec spec{{"", "", "", "", "", "", "", ".....X..."}};
    spec.energy = 0;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

// ---- A5、A5a：成五點在對手禁區內視為不能擋 ----

TEST(AIDecisionTest, A5_A5a_SingleFivePointInZoneAndNoSkillDoesNothing) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec(".XOOOO...");
    spec.zones = {{6, 7}};
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);  // 不往下做 A9
}

TEST(AIDecisionTest, A5_A5a_SingleFivePointInZoneBombs) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec(".XOOOO...");
    spec.skill = SkillId::Bomb;
    spec.zones = {{6, 7}};
    EXPECT_TRUE(usedSkill(ai.decide(viewOf(spec)), SkillId::Bomb));
}

TEST(AIDecisionTest, A5_A5a_SingleFivePointInZoneDestroys) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec(".XOOOO...");
    spec.skill = SkillId::Destroy;
    spec.zones = {{6, 7}};
    EXPECT_TRUE(usedSkill(ai.decide(viewOf(spec)), SkillId::Destroy));
}

TEST(AIDecisionTest, A5_A5a_DoubleThreatBlocksPointOutsideZone) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec("..OOOO...");
    spec.zones = {{1, 7}};
    EXPECT_EQ(placedAt(ai.decide(viewOf(spec))), std::optional<Pos>(Pos{6, 7}));
}

TEST(AIDecisionTest, A5a_ExpiredZoneDoesNotBlock) {
    AIEngine ai = engine();
    PlayerView view = viewOf(rowSpec(".XOOOO..."));
    view.zones = {{{6, 7}, PlayerId::White, view.now}};  // 剛好到期（SZ3）
    EXPECT_EQ(placedAt(ai.decide(view)), std::optional<Pos>(Pos{6, 7}));
}

TEST(AIDecisionTest, A5a_OwnZoneDoesNotRestrictSelf) {
    AIEngine ai = engine();
    PlayerView view = viewOf(rowSpec(".XOOOO..."));
    view.zones = {{{6, 7}, PlayerId::Black, view.now + 1000}};  // 自己產生的禁區（SZ3）
    EXPECT_EQ(placedAt(ai.decide(view)), std::optional<Pos>(Pos{6, 7}));
}

TEST(AIDecisionTest, A4_A5a_OwnFivePointInZoneIsSkipped) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec("#XXXX....");
    spec.zones = {{5, 7}};
    const auto action = ai.decide(viewOf(spec));
    ASSERT_TRUE(placedAt(action).has_value());
    EXPECT_NE(*placedAt(action), (Pos{5, 7}));
}

TEST(AIDecisionTest, A6_A5a_OpenFourPointInZoneIsSkipped) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec("...XXX...");
    spec.zones = {{2, 7}};
    EXPECT_EQ(placedAt(ai.decide(viewOf(spec))), std::optional<Pos>(Pos{6, 7}));
}

TEST(AIDecisionTest, A7_A5a_BlockCandidatesExcludeZone) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec("...OOO...");
    spec.zones = {{2, 7}};
    EXPECT_EQ(placedAt(ai.decide(viewOf(spec))), std::optional<Pos>(Pos{6, 7}));
}

TEST(AIDecisionTest, A9_A5a_NeverPicksZoneCell) {
    // 最高分的幾格都在禁區內，換任何 seed 都不會選它們
    const std::vector<Pos> zone{{2, 7}, {3, 7}, {4, 7}, {7, 7}, {8, 7}, {9, 7}};
    for (std::uint32_t seed = 0; seed < 20; ++seed) {
        AIEngine ai = engine(seed);
        ViewSpec spec = rowSpec(".....XX..");
        spec.zones = zone;
        const auto pos = placedAt(ai.decide(viewOf(spec)));
        ASSERT_TRUE(pos.has_value());
        EXPECT_EQ(std::find(zone.begin(), zone.end(), *pos), zone.end()) << "seed " << seed;
    }
}

// ---- A12：中央不能下時改用評分 ----

TEST(AIDecisionTest, A12_DestroyedCenterNotPlayed) {
    for (std::uint32_t seed = 0; seed < 10; ++seed) {
        AIEngine ai = engine(seed);
        ViewSpec spec = rowSpec(".......#");  // 只有中央 (7,7) 已摧毀，沒有棋子
        const auto pos = placedAt(ai.decide(viewOf(spec)));
        ASSERT_TRUE(pos.has_value());
        EXPECT_NE(*pos, (Pos{7, 7}));
    }
}

TEST(AIDecisionTest, A12_A5a_CenterInZoneNotPlayed) {
    for (std::uint32_t seed = 0; seed < 10; ++seed) {
        AIEngine ai = engine(seed);
        ViewSpec spec{{""}};
        spec.zones = {{7, 7}};
        const auto pos = placedAt(ai.decide(viewOf(spec)));
        ASSERT_TRUE(pos.has_value());
        EXPECT_NE(*pos, (Pos{7, 7}));
    }
}

// ---- A5b：摧毀 ----

TEST(AIDecisionTest, A5b_DoubleThreatDestroysBestArea) {
    // 威脅棋子在 (2..5, 7)。中心 (3,5)、(4,5) 都涵蓋 5 顆白子，但 (3,5) 也涵蓋黑子 (1,5)，所以選 (4,5)
    AIEngine ai = engine();
    ViewSpec spec{{"", "", "", "....O", "", ".X", "", "..OOOO..."}};
    spec.skill = SkillId::Destroy;
    const auto destroy = skillOf(ai.decide(viewOf(spec)));
    ASSERT_TRUE(destroy.has_value());
    EXPECT_EQ(destroy->skill, SkillId::Destroy);
    EXPECT_EQ(destroy->target, std::optional<Pos>(Pos{4, 5}));
}

TEST(AIDecisionTest, A5b_TargetAlwaysCoversThreatStone) {
    // 遠處有一大群白子，但不在威脅棋型裡，摧毀範圍仍要涵蓋威脅棋子
    AIEngine ai = engine();
    ViewSpec spec{{"..........OOO", "..........OOO", "..........OOO", "", "", "", "", "..OOOO..."}};
    spec.skill = SkillId::Destroy;
    const auto destroy = skillOf(ai.decide(viewOf(spec)));
    ASSERT_TRUE(destroy.has_value());
    ASSERT_TRUE(destroy->target.has_value());
    EXPECT_GE(destroy->target->x, 0);
    EXPECT_LE(destroy->target->x, 7);
    EXPECT_GE(destroy->target->y, 5);
    EXPECT_LE(destroy->target->y, 9);
}

TEST(AIDecisionTest, A5b_TieBrokenReproduciblyWithSeed) {
    for (std::uint32_t seed : {1u, 2u, 7u}) {
        AIEngine a = engine(seed);
        AIEngine b = engine(seed);
        ViewSpec spec = rowSpec("..OOOO...");
        spec.skill = SkillId::Destroy;
        const auto x = skillOf(a.decide(viewOf(spec)));
        const auto y = skillOf(b.decide(viewOf(spec)));
        ASSERT_TRUE(x.has_value());
        ASSERT_TRUE(y.has_value());
        EXPECT_EQ(x->target, y->target);
    }
}

TEST(AIDecisionTest, A5b_CannotPlaceDestroys) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec(".XOOOO...");
    spec.skill = SkillId::Destroy;
    spec.cooldownRemaining = 300;
    EXPECT_TRUE(usedSkill(ai.decide(viewOf(spec)), SkillId::Destroy));
}

TEST(AIDecisionTest, A5b_SingleBlockablePointIsBlockedNotDestroyed) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec(".XOOOO...");
    spec.skill = SkillId::Destroy;
    EXPECT_EQ(placedAt(ai.decide(viewOf(spec))), std::optional<Pos>(Pos{6, 7}));
}

TEST(AIDecisionTest, A5b_SX3_UsedDestroyIsNotTriedAgain) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec("..OOOO...");
    spec.skill = SkillId::Destroy;
    spec.destroyUsed = true;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{1, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A5b_DestroyNeedsEnergy) {
    SkillConfig skill;
    skill.destroyCost = 3;
    AIEngine ai(PlayerId::Black, matchOf(AIConfig{}, skill), 1);
    ViewSpec spec = rowSpec("..OOOO...");
    spec.skill = SkillId::Destroy;
    spec.energy = 2;  // 能下子，但不夠用摧毀（3 格）
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{1, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A5b_A8b_DestroyNotUsedWithoutThreatOrGain) {
    for (std::string_view row : {"...OOO...", ".....X...", "...XXX..."}) {  // A7 優先、A9 差值不夠、A6 優先
        AIEngine ai = engine();
        ViewSpec spec = rowSpec(row);
        spec.skill = SkillId::Destroy;
        spec.energy = 10;
        const auto action = ai.decide(viewOf(spec));
        EXPECT_TRUE(placedAt(action).has_value()) << row;
    }
}

// ---- A8a（已刪除）：AI 不使用霸道 ----

TEST(AIDecisionTest, A8a_MakesOpenFourWithoutDominate) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec("...XXX...");
    spec.dominateCharges = 0;
    spec.energy = 10;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{2, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A8a_DoesNotDominateWhenItCannotPlace) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec("...XXX...");
    spec.dominateCharges = 0;
    spec.energy = 10;
    spec.cooldownRemaining = 300;  // 技能不受下子間隔影響（S5），但 AI 不用霸道
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

// ---- A5、A7：衝四與活三一律擋，不用炸彈 ----

TEST(AIDecisionTest, A5_BombOwnerBlocksSingleFourInsteadOfBombing) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec(".XOOOO...");
    spec.skill = SkillId::Bomb;
    spec.energy = 10;
    EXPECT_EQ(placedAt(ai.decide(viewOf(spec))), std::optional<Pos>(Pos{6, 7}));
}

TEST(AIDecisionTest, A7_BombOwnerBlocksOpenThreeInsteadOfBombing) {
    for (std::string_view row : {"...OOO...", "..OO.O..."}) {
        AIEngine ai = engine();
        ViewSpec spec = rowSpec(row);
        spec.skill = SkillId::Bomb;
        spec.energy = 10;
        const auto action = ai.decide(viewOf(spec));
        EXPECT_FALSE(skillOf(action).has_value()) << row;
        EXPECT_TRUE(placedAt(action).has_value()) << row;
    }
}

// ---- A8b：主動摧毀 ----

namespace {

// 以 (4,4) 為中心的 5×5 剛好涵蓋 6 顆白子，彼此湊不成三子，沒有活三或連續衝四
ViewSpec sixEnemyStones(std::string_view row5 = "..O") {
    ViewSpec spec{{"", "", "..O", "....O", "......O", row5, "....O.O"}};
    spec.skill = SkillId::Destroy;
    spec.energy = 10;
    return spec;
}

}  // namespace

TEST(AIDecisionTest, A8b_DestroysWhenGainReachesThreshold) {
    EXPECT_EQ(AIConfig{}.destroyMinGain, 6);
    AIEngine ai = engine();
    const auto destroy = skillOf(ai.decide(viewOf(sixEnemyStones())));
    ASSERT_TRUE(destroy.has_value());
    EXPECT_EQ(destroy->skill, SkillId::Destroy);
    EXPECT_EQ(destroy->target, std::optional<Pos>(Pos{4, 4}));
}

TEST(AIDecisionTest, A8b_NotUsedBelowThreshold) {
    AIEngine ai = engine();
    // 範圍內多一顆黑子，差值只剩 5
    EXPECT_TRUE(placedAt(ai.decide(viewOf(sixEnemyStones("..O.X")))).has_value());
}

TEST(AIDecisionTest, A8b_ThresholdComesFromConfig) {
    AIConfig config;
    config.destroyMinGain = 5;
    AIEngine ai(PlayerId::Black, matchOf(config, SkillConfig{}), 1);
    EXPECT_TRUE(usedSkill(ai.decide(viewOf(sixEnemyStones("..O.X"))), SkillId::Destroy));
}

TEST(AIDecisionTest, A8b_NeedsEnergyToSpare) {
    AIEngine ai = engine();
    ViewSpec spec = sixEnemyStones();
    spec.energy = 1;  // 夠用摧毀（1 格），但用完不能下子
    EXPECT_FALSE(usedSkill(ai.decide(viewOf(spec)), SkillId::Destroy));
    spec.now += kReaction;
    spec.energy = 2;
    EXPECT_TRUE(usedSkill(ai.decide(viewOf(spec)), SkillId::Destroy));
}

TEST(AIDecisionTest, A8b_SX3_NotUsedAfterDestroyUsed) {
    AIEngine ai = engine();
    ViewSpec spec = sixEnemyStones();
    spec.destroyUsed = true;
    EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value());
}

// ---- A15：保留能量（取代 A9a） ----

namespace {

AIEngine engineWithReserve(int reserve, bool useSkills = true) {
    AIConfig config;
    config.reserveEnergy = reserve;  // 上下限相同：固定的保留能量，不看對手
    config.reserveMax = reserve;
    config.useSkills = useSkills;
    return AIEngine(PlayerId::Black, matchOf(config, SkillConfig{}), 1);
}

}  // namespace

TEST(AIDecisionTest, A15_DefaultReserveConfig) {
    EXPECT_EQ(AIConfig{}.reserveLead, 0);
    EXPECT_EQ(AIConfig{}.reserveEnergy, 1);  // 下限
    EXPECT_EQ(AIConfig{}.reserveMax, 6);
}

namespace {

// 盤面平靜、選霸道（消耗 1）。對局時間 100 時對手還沒回能，推算能量就是開局能量。
// 回傳會下子的最低自己能量（每個能量各用一個新的 AI）
int lowestEnergyToPlace(const AIConfig& ai, int opponentEnergy) {
    for (int energy = 1; energy <= 10; ++energy) {
        MatchConfig match = matchOf(ai, SkillConfig{});
        match.startEnergy = opponentEnergy;
        AIEngine engine(PlayerId::Black, match, 1);
        ViewSpec spec = rowSpec(".....X...");
        spec.now = 100;
        spec.energy = energy;
        if (placedAt(engine.decide(viewOf(spec)))) {
            return energy;
        }
    }
    return 11;
}

}  // namespace

TEST(AIDecisionTest, A15_ReserveEqualsOpponentEnergy) {
    for (int opponent = 1; opponent <= 6; ++opponent) {
        // 下完剩 opponent
        EXPECT_EQ(lowestEnergyToPlace(AIConfig{}, opponent), opponent + 1) << opponent;
    }
}

TEST(AIDecisionTest, A15_ReserveIsAtLeastOne) {
    AIConfig noSkill;
    noSkill.useSkills = false;  // 排除「至少保留技能消耗」的影響
    EXPECT_EQ(lowestEnergyToPlace(noSkill, 0), 2);  // 下完剩 1
}

TEST(AIDecisionTest, A15_ReserveIsCappedSoAIDoesNotWaitForever) {
    for (int opponent : {7, 8, 10}) {
        EXPECT_EQ(lowestEnergyToPlace(AIConfig{}, opponent), 7) << opponent;  // 下完剩 6
    }
}

TEST(AIDecisionTest, A15_LeadAndLimitsComeFromConfig) {
    AIConfig config;
    config.reserveLead = 2;
    EXPECT_EQ(lowestEnergyToPlace(config, 3), 6);
    config.reserveLead = 1;
    config.reserveMax = 3;
    EXPECT_EQ(lowestEnergyToPlace(config, 5), 4);
    config.reserveEnergy = 3;
    EXPECT_EQ(lowestEnergyToPlace(config, 0), 4);
}

TEST(AIDecisionTest, A14_A15_ReserveDropsWhenOpponentSpendsEnergy) {
    AIEngine ai = engine();  // 雙方開局 3 格：R = 3，要有 4 格才下
    ViewSpec spec = rowSpec(".....X...");
    spec.now = 0;
    spec.energy = 3;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
    spec.rows = {"", "", "", "", "", "", "", ".....X...", "", "", ".......O"};  // 對手下一子，剩 2：R = 2
    spec.now = kReaction;
    EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value());
}

TEST(AIDecisionTest, A15_HoldsWhenBelowReserve) {
    AIEngine ai = engineWithReserve(2);
    ViewSpec spec = rowSpec(".....X...");
    spec.energy = 2;  // 下完剩 1 < 2
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
    spec.now += kReaction;
    spec.energy = 3;
    EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value());
}

TEST(AIDecisionTest, A15_ReserveComesFromConfig) {
    AIEngine ai = engineWithReserve(4);
    ViewSpec spec = rowSpec(".....X...");
    spec.energy = 4;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
    spec.now += kReaction;
    spec.energy = 5;
    EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value());
}

TEST(AIDecisionTest, A15_KeepsAtLeastOwnSkillCost) {
    for (SkillId skill : {SkillId::Bomb, SkillId::Dominate, SkillId::Destroy}) {
        AIEngine ai = engineWithReserve(0);
        ViewSpec spec = rowSpec(".....X...");
        spec.skill = skill;
        spec.energy = 1;  // 下完剩 0 < 技能消耗 1
        EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt) << static_cast<int>(skill);
        spec.now += kReaction;
        spec.energy = 2;
        EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value()) << static_cast<int>(skill);
    }
}

TEST(AIDecisionTest, A15_NoSkillCostAfterDestroyUsed) {
    AIEngine ai = engineWithReserve(0);
    ViewSpec spec = rowSpec(".....X...");
    spec.skill = SkillId::Destroy;
    spec.destroyUsed = true;
    spec.energy = 1;
    EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value());
}

TEST(AIDecisionTest, A15_UrgentMovesIgnoreReserve) {
    for (std::string_view row : {".XXXX....", ".XOOOO...", "...OOO..."}) {  // A4、A5、A7
        AIEngine ai = engine();
        ViewSpec spec = rowSpec(row);
        spec.energy = 1;
        EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value()) << row;
    }
    AIEngine ai = engine();
    ViewSpec spec = rowSpec("...XXX...");  // A6：能量 2 才能接著成五（A16），下完剩 1 < R
    spec.energy = 2;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{2, 7}, {6, 7}})));
}

// ---- S1a：每種技能的 AI 只用自己的技能 ----

TEST(AIDecisionTest, S1a_AIOnlyUsesOwnSkill) {
    // 選炸彈、摧毀的 AI 不會用霸道
    for (SkillId skill : {SkillId::Bomb, SkillId::Destroy}) {
        AIEngine ai = engine();
        ViewSpec spec = rowSpec(".....X...");
        spec.skill = skill;
        spec.energy = 10;
        EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value());
    }
    // 擋不完時，選霸道的 AI 不會用炸彈或摧毀
    AIEngine ai = engine();
    ViewSpec spec = rowSpec("..OOOO...");
    spec.energy = 10;
    spec.dominateCharges = 3;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{1, 7}, {6, 7}})));
    // 選炸彈的 AI 擋不完時用炸彈，不用摧毀
    AIEngine bomber = engine();
    ViewSpec bombSpec = rowSpec("..OOOO...");
    bombSpec.skill = SkillId::Bomb;
    EXPECT_TRUE(usedSkill(bomber.decide(viewOf(bombSpec)), SkillId::Bomb));
}

// ---- A2：反應時間 ----

TEST(AIDecisionTest, A2_OneDecisionPerReactionTime) {
    AIEngine ai = engine();
    ViewSpec spec{{""}};
    spec.now = 0;
    EXPECT_TRUE(ai.decide(viewOf(spec)).has_value());  // 開局立即決策
    spec.now = kReaction - 1;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
    spec.now = kReaction;
    EXPECT_TRUE(ai.decide(viewOf(spec)).has_value());
}

TEST(AIDecisionTest, A2_NoActionStillCountsAsDecision) {
    AIEngine ai = engine();
    ViewSpec spec{{""}};
    spec.now = 0;
    spec.energy = 0;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);  // 不行動，但算一次決策
    spec.now = 300;
    spec.energy = 7;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);  // 反應時間未到
    spec.now = kReaction;
    EXPECT_TRUE(ai.decide(viewOf(spec)).has_value());
}

TEST(AIDecisionTest, A2_ReactionTimeComesFromConfig) {
    EXPECT_EQ(AIConfig{}.reactionTime, kReaction);
    AIConfig config;
    config.reactionTime = 600;
    AIEngine ai(PlayerId::Black, matchOf(config, SkillConfig{}), 1);
    ViewSpec spec{{""}};
    spec.now = 0;
    ASSERT_TRUE(ai.decide(viewOf(spec)).has_value());
    spec.now = config.reactionTime - 1;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
    spec.now = config.reactionTime;
    EXPECT_TRUE(ai.decide(viewOf(spec)).has_value());
}

// ---- A1：下子間隔從 PlayerView 讀取 ----

TEST(AIDecisionTest, A1_NoPlacementWhileCooldownRemaining) {
    AIEngine ai = engine();
    ViewSpec spec{{""}};
    spec.cooldownRemaining = 1;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
    spec.now += kReaction;
    spec.cooldownRemaining = 0;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{7, 7}})));
}

// ---- S2、A5：技能耗能取自 SkillConfig ----

TEST(AIDecisionTest, S2_A5_BombEnergyCostComesFromConfig) {
    SkillConfig skill;
    skill.bombCost = 4;
    AIEngine ai(PlayerId::Black, matchOf(AIConfig{}, skill), 1);
    ViewSpec spec{{"", "", "", "", "", "", "", "..OOOO..."}};
    spec.skill = SkillId::Bomb;
    spec.energy = 3;  // 預設耗能 2 夠用，但這裡要 4
    const auto action = ai.decide(viewOf(spec));
    EXPECT_FALSE(skillOf(action).has_value());
    EXPECT_TRUE(placedIn(action, cells({{1, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A2_NewGameResetsReactionTimer) {
    AIEngine ai = engine();
    ViewSpec spec{{""}};
    spec.now = 90000;
    ASSERT_TRUE(ai.decide(viewOf(spec)).has_value());
    ai.newGame();
    spec.now = 0;
    EXPECT_TRUE(ai.decide(viewOf(spec)).has_value());
}

TEST(AIDecisionTest, A1_NoDecisionWhenNotRunning) {
    AIEngine ai = engine();
    PlayerView view = viewOf({{""}});
    view.status = GameStatus::Countdown;
    EXPECT_EQ(ai.decide(view), std::nullopt);
}

// ---- A2a：技能選擇 ----

TEST(AIDecisionTest, A2a_ChooseSkillReproducibleWithSeed) {
    for (std::uint32_t seed : {1u, 2u, 3u, 99u}) {
        AIEngine a = engine(seed);
        AIEngine b = engine(seed);
        EXPECT_EQ(a.chooseSkill(), b.chooseSkill());
    }
}

TEST(AIDecisionTest, A2a_S1b_ChooseSkillUsesOpenSkillsOnly) {
    std::set<SkillId> seen;
    for (std::uint32_t seed = 0; seed < 30; ++seed) {
        seen.insert(engine(seed).chooseSkill());
    }
    EXPECT_EQ(seen, (std::set<SkillId>{SkillId::Dominate, SkillId::Destroy}));  // 炸彈暫停使用
}

// ---- A3、E5：只吃得到 PlayerView ----

TEST(AIDecisionTest, A3_E5_DecideOnlyTakesOwnView) {
    // decide 的唯一參數是 PlayerView，型別上沒有對手的 PlayerState 可讀
    static_assert(std::is_invocable_r_v<std::optional<Action>, decltype(&AIEngine::decide), AIEngine&,
                                        const PlayerView&>);
    SUCCEED();
}

// ---- spec §11：useSkills = false（只給 ai_arena 的無技能跑分使用，design §4.8）----

namespace {

AIEngine noSkillEngine() {
    AIConfig config;
    config.useSkills = false;
    return AIEngine(PlayerId::Black, matchOf(config, SkillConfig{}), 1);
}

}  // namespace

TEST(AIDecisionTest, A5b_UseSkillsOffBlocksInsteadOfDestroying) {
    EXPECT_TRUE(AIConfig{}.useSkills);
    AIEngine ai = noSkillEngine();
    ViewSpec spec = rowSpec("..OOOO...");  // 雙四：選摧毀的 AI 原本會摧毀（A5b）
    spec.skill = SkillId::Destroy;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{1, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A5b_UseSkillsOffCannotPlaceDoesNothing) {
    AIEngine ai = noSkillEngine();
    ViewSpec spec = rowSpec(".XOOOO...");
    spec.skill = SkillId::Destroy;
    spec.cooldownRemaining = 300;  // 原本會改用摧毀
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A8b_UseSkillsOffDoesNotDestroyForGain) {
    AIEngine ai = noSkillEngine();
    const ViewSpec spec = sixEnemyStones();
    const auto action = ai.decide(viewOf(spec));
    EXPECT_FALSE(skillOf(action).has_value());
    EXPECT_TRUE(placedAt(action).has_value());
}

TEST(AIDecisionTest, A15_UseSkillsOffIgnoresSkillCost) {
    for (SkillId skill : {SkillId::Dominate, SkillId::Destroy}) {
        AIEngine ai = engineWithReserve(0, false);
        ViewSpec spec = rowSpec(".....X...");
        spec.skill = skill;
        spec.energy = 1;  // 用技能時會為技能保留 1 格
        EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value()) << static_cast<int>(skill);
    }
}

// ---- A14、A16–A18：推算對手的能量，存夠能量再出手 ----

namespace {

// 對手（白）開局 0 格能量：對局時間 100 時對手一子都不能下，下一格要到 2000 才回來
AIEngine engineVsEmptyOpponent(int reserve = 2, int opponentStart = 0) {
    MatchConfig match;
    match.startEnergy = opponentStart;  // 雙方開局能量相同；AI 自己的能量由 ViewSpec 指定
    match.ai.reserveEnergy = reserve;  // 固定的保留能量，不看對手
    match.ai.reserveMax = reserve;
    return AIEngine(PlayerId::Black, match, 1);
}

bool formsPattern(const ViewSpec& spec, const std::optional<Action>& action, Pattern pattern) {
    const auto pos = placedAt(action);
    if (!pos) {
        return false;
    }
    const Board board = boardFromRows(spec.rows);
    for (int d = 0; d < AIEngine::kDirectionCount; ++d) {
        if (AIEngine::patternAt(board, *pos, PlayerId::Black, d) == pattern) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST(AIDecisionTest, A16_OneEnergyOpenFourWaitsWhenOpponentCanBlockBoth) {
    AIEngine ai = engine();  // 對局時間 30000：對手推算是滿格
    ViewSpec spec = rowSpec("...XXX...");
    spec.energy = 1;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A16_OneEnergyOpenFourWhenOpponentCanBlockOnlyOne) {
    AIEngine ai = engineVsEmptyOpponent();
    ViewSpec spec = rowSpec("...XXX...");
    spec.now = 100;
    spec.energy = 1;  // 自己下一格在 2100 回來；對手到 2600 前只能下 2000 那一子
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{2, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A16_OneEnergyOpenFourWaitsWhenOpponentCanPlaceTwo) {
    AIEngine ai = engineVsEmptyOpponent(2, 1);  // 對手現在 1 格，2000 再回 1 格
    ViewSpec spec = rowSpec("...XXX...");
    spec.now = 100;
    spec.energy = 1;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A17_RushesOpenThreeWhenOpponentCannotRespond) {
    AIEngine ai = engineVsEmptyOpponent(3);  // R = 3：A9 會保留，只有 A17 會下
    ViewSpec spec = rowSpec("...XX....");
    spec.now = 100;
    spec.energy = 3;
    const auto action = ai.decide(viewOf(spec));
    EXPECT_TRUE(formsPattern(spec, action, Pattern::OpenThree));
}

TEST(AIDecisionTest, A17_NeedsThreeEnergy) {
    AIEngine ai = engineVsEmptyOpponent(3);
    ViewSpec spec = rowSpec("...XX....");
    spec.now = 100;
    spec.energy = 2;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A17_NotWhenOpponentCanRespond) {
    AIEngine ai = engineVsEmptyOpponent(3, 1);
    ViewSpec spec = rowSpec("...XX....");
    spec.now = 100;
    spec.energy = 3;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A17_A5a_SkipsZoneCells) {
    AIEngine ai = engineVsEmptyOpponent(3);
    ViewSpec spec = rowSpec("...XX....");
    spec.now = 100;
    spec.energy = 3;
    spec.zones = {{1, 7}, {2, 7}, {5, 7}, {6, 7}};  // 所有能形成活三的格子
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A17_A7_BlocksOpponentOpenThreeFirst) {
    AIEngine ai = engineVsEmptyOpponent(3);
    ViewSpec spec{{"", "", "", "...OOO...", "", "", "", "...XX...."}};
    spec.now = 100;
    spec.energy = 3;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{2, 3}, {6, 3}})));
}

TEST(AIDecisionTest, A18_SnipesFourWhenOpponentCannotRespond) {
    AIEngine ai = engineVsEmptyOpponent();
    ViewSpec spec = rowSpec("OXXX.....");
    spec.now = 100;
    spec.energy = 2;  // A9 會保留（下完剩 1 < R = 2），只有 A18 會下
    const auto action = ai.decide(viewOf(spec));
    ASSERT_TRUE(formsPattern(spec, action, Pattern::Four));

    // 下一次能下子的決策就成五（A4）
    std::string row = "OXXX.....";
    row[static_cast<std::size_t>(placedAt(action)->x)] = 'X';
    ViewSpec next = rowSpec(row);
    next.now = 100 + 2 * kReaction;
    next.energy = 1;
    const auto five = ai.decide(viewOf(next));
    const Board board = boardFromRows(next.rows);
    ASSERT_TRUE(placedAt(five).has_value());
    bool completes = false;
    for (int d = 0; d < AIEngine::kDirectionCount; ++d) {
        completes = completes || AIEngine::patternAt(board, *placedAt(five), PlayerId::Black, d) == Pattern::Five;
    }
    EXPECT_TRUE(completes);
}

TEST(AIDecisionTest, A18_NotWhenOpponentCanRespond) {
    AIEngine ai = engine();
    ViewSpec spec = rowSpec("OXXX.....");
    spec.energy = 2;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A14_ObservesEvenBeforeReactionTime) {
    // 對手開局 1 格：100 時能應對。200 時（反應時間未到）看到對手下了一子，之後那一格被摧毀；
    // 450 決策時，只有在 200 那次也觀察過，才知道對手已經沒有能量
    AIEngine ai = engineVsEmptyOpponent(2, 1);
    ViewSpec spec = rowSpec("OXXX.....");
    spec.now = 100;
    spec.energy = 1;  // 能下子但沒有能量出手
    ASSERT_EQ(ai.decide(viewOf(spec)), std::nullopt);

    spec.rows = {"", "", "", "", "", "", "", "OXXX.....", "", "", "", "", "O"};
    spec.now = 200;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);  // 反應時間未到

    spec.rows = {"", "", "", "", "", "", "", "OXXX.....", "", "", "", "", "#"};
    spec.now = 450;
    spec.energy = 2;
    EXPECT_TRUE(formsPattern(spec, ai.decide(viewOf(spec)), Pattern::Four));  // A18
}

// ---- A19、A19a、A20：連續衝四（spec §8.7） ----

namespace {

// 黑方：(4,7) 橫向衝四（對手擋 (5,7)）同時直向成活三，接著 (4,6) 或 (4,10) 做活四。L = 3
ViewSpec ownFourThree() {
    return ViewSpec{{"", "", "", "", "", "", "", "OXXX.....", "....X", "....X"}};
}

// 同樣的形狀換成白方（對手），L₀ = 3
ViewSpec opponentFourThree() {
    return ViewSpec{{"", "", "", "", "", "", "", "XOOO.....", "....O", "....O"}};
}

bool opponentHasVcf(const ViewSpec& spec, const std::optional<Action>& action) {
    Board board = boardFromRows(spec.rows);
    if (const auto pos = placedAt(action)) {
        board.set(*pos, Cell::Black);
    }
    VcfLimits limits{8, 100000};
    return !findVcf(board, PlayerId::White, {}, limits).empty();
}

}  // namespace

TEST(AIDecisionTest, A19_PlaysFirstMoveWithEnoughEnergy) {
    AIEngine ai = engine();
    ViewSpec spec = ownFourThree();
    spec.energy = 3;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{4, 7}})));
}

TEST(AIDecisionTest, A19_ContinuesAfterOpponentBlocks) {
    AIEngine ai = engine();
    ViewSpec spec{{"", "", "", "", "", "", "", "OXXXXO...", "....X", "....X"}};  // 對手擋了 (5,7)
    spec.energy = 2;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{4, 6}, {4, 10}})));
}

TEST(AIDecisionTest, A19a_ChargesWhenEnergyBelowLength) {
    AIEngine ai = engineWithReserve(0);  // R = 0：沒有 A19a 的話 A9 會下
    ViewSpec spec = ownFourThree();
    spec.energy = 2;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A19a_UrgentMovesStillPlayed) {
    AIEngine ai = engineWithReserve(0);
    ViewSpec spec = ownFourThree();
    spec.rows[2] = "......OOO..";  // 對手有活三（A7）
    spec.energy = 2;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{5, 2}, {9, 2}})));
}

TEST(AIDecisionTest, A20_BlocksOpponentVcf) {
    AIEngine ai = engine();  // 對局時間 30000：對手推算是滿格
    ViewSpec spec = opponentFourThree();
    const auto action = ai.decide(viewOf(spec));
    ASSERT_TRUE(placedAt(action).has_value());
    EXPECT_FALSE(opponentHasVcf(spec, action));
}

TEST(AIDecisionTest, A20_IgnoredWhenOpponentLacksEnergy) {
    AIEngine ai = engineVsEmptyOpponent();  // 對手 0 格 < L₀ − 1 = 2
    ViewSpec spec = opponentFourThree();
    spec.now = 100;
    spec.energy = 2;  // A9 會保留（R = 2），只有 A20 會下
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A20_MarginComesFromConfig) {
    MatchConfig match;
    match.startEnergy = 0;
    match.ai.vcfDefenseMargin = 10;  // 一律擋
    AIEngine ai(PlayerId::Black, match, 1);
    ViewSpec spec = opponentFourThree();
    spec.now = 100;
    spec.energy = 2;
    const auto action = ai.decide(viewOf(spec));
    ASSERT_TRUE(placedAt(action).has_value());
    EXPECT_FALSE(opponentHasVcf(spec, action));
}

TEST(AIDecisionTest, A20_FallsThroughWhenOneStoneCannotBlockAll) {
    // 對手的活三本身就是 L₀ = 2 的連續衝四，另外還有四三：一子擋不完，A20 不成立，改由 A7 擋活三
    AIEngine ai = engine();
    ViewSpec spec = opponentFourThree();
    spec.rows[2] = "......OOO..";
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{5, 2}, {9, 2}})));
}

TEST(AIDecisionTest, A20_A7_OpenThreeStillBlockedWhenA20Skipped) {
    AIEngine ai = engineVsEmptyOpponent();  // 對手 0 格 < L₀ − 1 = 1，A20 不擋
    ViewSpec spec = rowSpec("...OOO...");
    spec.now = 100;
    spec.energy = 1;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{2, 7}, {6, 7}})));
}

TEST(AIDecisionTest, A19_ComesBeforeA20) {
    AIEngine ai = engine();
    // 白方在上方（第 2–4 列）也有一樣的形狀
    ViewSpec spec{{"", "", "XOOO.....", "....O", "....O", "", "", "OXXX.....", "....X", "....X"}};
    spec.energy = 3;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{4, 7}})));
}

TEST(AIDecisionTest, A6_ComesBeforeA19) {
    AIEngine ai = engine();
    ViewSpec spec = ownFourThree();
    spec.rows[2] = "...XXX...";  // 另外可以直接做活四
    spec.energy = 3;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{2, 2}, {6, 2}})));
}

TEST(AIDecisionTest, A19_PicksShortestLine) {
    AIEngine ai = engine();
    ViewSpec spec = ownFourThree();  // 左邊：L = 3
    // 右邊：(10,12) 同時做出橫向與直向的衝四（另一端都被擋住），L = 2
    spec.rows[8] = "....X.....O";
    spec.rows[9] = "....X.....X";
    spec.rows.push_back("..........X");
    spec.rows.push_back("..........X");
    spec.rows.push_back("...........XXXO");
    spec.energy = 3;
    EXPECT_TRUE(placedIn(ai.decide(viewOf(spec)), cells({{10, 12}})));
}

TEST(AIDecisionTest, A20_ComesBeforeA7) {
    // 對手的活三 (3,7)–(5,7)：擋 (2,7) 時對手 (6,7) 衝四兼直向活三，還有連續衝四；只有 (6,7) 擋得住。
    // 黑方在 (2,7) 周圍有子，只看 A7 時 (2,7) 分數較高
    const ViewSpec spec{{"", "", "", "", "", "", ".X", "...OOO...", "..XX..O", "..X...O"}};

    MatchConfig withoutA20;
    withoutA20.ai.vcfDefenseMargin = -100;  // 對手能量永遠不夠，A20 不成立
    AIEngine a7Only(PlayerId::Black, withoutA20, 1);
    EXPECT_TRUE(placedIn(a7Only.decide(viewOf(spec)), cells({{2, 7}})));

    for (std::uint32_t seed = 1; seed <= 5; ++seed) {
        AIEngine ai = engine(seed);
        const auto action = ai.decide(viewOf(spec));
        EXPECT_TRUE(placedIn(action, cells({{6, 7}}))) << seed;
        EXPECT_FALSE(opponentHasVcf(spec, action)) << seed;
    }
}

// ---- A2、A17、A18：決策時機（T27） ----

namespace {

AIEngine timedEngine(DecisionTiming timing, TimeMs reaction = kReaction) {
    MatchConfig match;
    match.ai.decisionTiming = timing;
    match.ai.reactionTime = reaction;
    return AIEngine(PlayerId::Black, match, 1);
}

// 對手開局 0 格、2000 才有第一格（P4：第一子沒有下子間隔）；R = 3：A9 會保留，只有 A17 會下
AIEngine timedEngineVsEmptyOpponent(DecisionTiming timing, TimeMs reaction = kReaction) {
    MatchConfig match;
    match.startEnergy = 0;
    match.ai.reserveEnergy = 3;
    match.ai.reserveMax = 3;
    match.ai.decisionTiming = timing;
    match.ai.reactionTime = reaction;
    return AIEngine(PlayerId::Black, match, 1);
}

constexpr TimeMs kCooldown = 500;  // spec §5

}  // namespace

TEST(AIDecisionTest, A2_DefaultTimingIsReady) {
    EXPECT_EQ(AIConfig{}.decisionTiming, DecisionTiming::Ready);  // T27 跑分選定 C2
}

TEST(AIDecisionTest, A2_FixedTimingWaitsForNextReaction) {
    AIEngine ai = timedEngine(DecisionTiming::Fixed);
    ViewSpec spec{{""}};
    spec.now = 0;
    ASSERT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value());
    spec.rows = {"", "", "", "", "", "", "", ".......X"};
    spec.now = kReaction;
    spec.cooldownRemaining = kCooldown - kReaction;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);  // 想下子但下子間隔未過
    spec.now = kCooldown;
    spec.cooldownRemaining = 0;
    EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);  // 下一次決策在 700
    spec.now = 2 * kReaction;
    EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value());
}

TEST(AIDecisionTest, A2_CooldownTimingDecidesWhenCooldownEnds) {
    for (DecisionTiming timing : {DecisionTiming::Cooldown, DecisionTiming::Ready}) {
        AIEngine ai = timedEngine(timing);
        ViewSpec spec{{""}};
        spec.now = 0;
        ASSERT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value());
        spec.rows = {"", "", "", "", "", "", "", ".......X"};
        spec.now = kReaction;
        spec.cooldownRemaining = kCooldown - kReaction;
        EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
        spec.now = kCooldown;
        spec.cooldownRemaining = 0;
        EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value()) << static_cast<int>(timing);
    }
}

TEST(AIDecisionTest, A2_ReadyTimingDecidesWhenEnergyArrives) {
    // 對手有 1 個成五點（A5）但自己能量 0；下一格在 420 回來，下一個 tick 是 450
    ViewSpec spec = rowSpec("XOOOO....");
    spec.energy = 0;
    spec.now = 0;
    spec.regenProgress = 2000 - 420;

    AIEngine ready = timedEngine(DecisionTiming::Ready);
    AIEngine cooldown = timedEngine(DecisionTiming::Cooldown);
    AIEngine fixed = timedEngine(DecisionTiming::Fixed);
    for (AIEngine* ai : {&ready, &cooldown, &fixed}) {
        EXPECT_EQ(ai->decide(viewOf(spec)), std::nullopt);
    }
    spec.now = kReaction;
    spec.regenProgress = 2000 - 70;
    for (AIEngine* ai : {&ready, &cooldown, &fixed}) {
        EXPECT_EQ(ai->decide(viewOf(spec)), std::nullopt);
    }
    spec.now = 450;
    spec.energy = 1;
    spec.regenProgress = 30;
    EXPECT_EQ(placedAt(ready.decide(viewOf(spec))), std::optional<Pos>(Pos{5, 7}));
    EXPECT_EQ(cooldown.decide(viewOf(spec)), std::nullopt);  // 只提早等下子間隔，不等能量
    EXPECT_EQ(fixed.decide(viewOf(spec)), std::nullopt);
}

TEST(AIDecisionTest, A2_NotWantingToPlaceKeepsReactionTime) {
    for (DecisionTiming timing : {DecisionTiming::Cooldown, DecisionTiming::Ready}) {
        AIEngine ai = timedEngine(timing);
        ViewSpec spec = rowSpec(".....X...");
        spec.now = 0;
        spec.energy = 2;  // A15：下完剩 1 < R = 3（對手開局 3 格），不下
        EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt);
        spec.now = 100;
        spec.energy = 7;
        EXPECT_EQ(ai.decide(viewOf(spec)), std::nullopt) << static_cast<int>(timing);  // 照常等反應時間
        spec.now = kReaction;
        EXPECT_TRUE(placedAt(ai.decide(viewOf(spec))).has_value()) << static_cast<int>(timing);
    }
}

TEST(AIDecisionTest, A17_WindowFollowsDecisionTiming) {
    // 1400 時：對手 2000 才能下子。cooldown／ready 的時間窗 500（到 1900）對手來不及，強攻；
    // fixed 350 的時間窗 700（到 2100）對手來得及；fixed 250 的時間窗 500
    ViewSpec spec = rowSpec("...XX....");
    spec.now = 1400;
    spec.energy = 3;
    for (DecisionTiming timing : {DecisionTiming::Cooldown, DecisionTiming::Ready}) {
        AIEngine ai = timedEngineVsEmptyOpponent(timing);
        EXPECT_TRUE(formsPattern(spec, ai.decide(viewOf(spec)), Pattern::OpenThree)) << static_cast<int>(timing);
    }
    AIEngine fixed = timedEngineVsEmptyOpponent(DecisionTiming::Fixed);
    EXPECT_EQ(fixed.decide(viewOf(spec)), std::nullopt);
    AIEngine fast = timedEngineVsEmptyOpponent(DecisionTiming::Fixed, 250);
    EXPECT_TRUE(formsPattern(spec, fast.decide(viewOf(spec)), Pattern::OpenThree));
}

TEST(AIDecisionTest, A17_FixedWindowIsFirstDecisionAfterCooldown) {
    // fixed 350：下一子實際在 700 後（不是 500 + 350 = 850）。1250 + 700 = 1950 < 2000，強攻
    AIEngine ai = timedEngineVsEmptyOpponent(DecisionTiming::Fixed);
    ViewSpec spec = rowSpec("...XX....");
    spec.now = 1250;
    spec.energy = 3;
    EXPECT_TRUE(formsPattern(spec, ai.decide(viewOf(spec)), Pattern::OpenThree));
}

TEST(AIDecisionTest, A18_WindowFollowsDecisionTiming) {
    ViewSpec spec = rowSpec("OXXX.....");
    spec.now = 1400;
    spec.energy = 2;
    AIEngine ready = timedEngineVsEmptyOpponent(DecisionTiming::Ready);
    EXPECT_TRUE(formsPattern(spec, ready.decide(viewOf(spec)), Pattern::Four));
    AIEngine fixed = timedEngineVsEmptyOpponent(DecisionTiming::Fixed);
    EXPECT_EQ(fixed.decide(viewOf(spec)), std::nullopt);
}

// ---- A21、A22：比分與剩餘時間（spec §8.8） ----

namespace {

// 上方黑方活二（下了成活三，進攻 1000）、下方白方活二（防守 1000 × w）：w < 1 時進攻，w > 1 時防守
PlayerView attackOrDefendView(int ownScore, int opponentScore) {
    PlayerView v = viewOf({{"", "", "", "......XX", "", "", "", "", "", "", "", "......OO"}});
    v.mode = MatchMode::TimeLimit;
    v.timeRemaining = 60000;
    v.scores = {ownScore, opponentScore};
    return v;
}

bool defends(AIEngine ai, const PlayerView& view) {
    const auto pos = placedAt(ai.decide(view));
    EXPECT_TRUE(pos.has_value());
    return pos && pos->y >= 9;
}

AIEngine engineOf(const MatchConfig& match) {
    return AIEngine(PlayerId::Black, match, 1);
}

// 延長賽剩 3 秒、同分；能量 1：A15 會保留，A17、A18 也不成立，只有 A22 或必須擋的棋會下
PlayerView overtimeView(ViewSpec spec, TimeMs remaining = 3000) {
    spec.energy = 1;
    PlayerView v = viewOf(spec);
    v.mode = MatchMode::TimeLimit;
    v.overtime = true;
    v.timeRemaining = remaining;
    v.scores = {10, 10};
    return v;
}

const auto kExtendsPair = [] { return cells({{2, 7}, {5, 7}}); };  // "...XX..." 變成連三

}  // namespace

TEST(AIDecisionTest, A21_DefaultValues) {
    const AIConfig config;
    EXPECT_DOUBLE_EQ(config.leadingDefenseWeight, 1.2);
    EXPECT_DOUBLE_EQ(config.trailingDefenseWeight, 0.5);
    EXPECT_EQ(config.scoreGap, 5);
}

TEST(AIDecisionTest, A21_DefendsWhenLeadingByFive) {
    EXPECT_FALSE(defends(engine(), attackOrDefendView(10, 10)));
    EXPECT_FALSE(defends(engine(), attackOrDefendView(14, 10)));
    EXPECT_TRUE(defends(engine(), attackOrDefendView(15, 10)));
}

TEST(AIDecisionTest, A21_UsesTrailingWeightWhenBehindByFive) {
    MatchConfig match;
    match.ai.trailingDefenseWeight = 1.5;  // 用反方向的值，才看得出換了權重
    EXPECT_FALSE(defends(engineOf(match), attackOrDefendView(10, 14)));
    EXPECT_TRUE(defends(engineOf(match), attackOrDefendView(10, 15)));
}

TEST(AIDecisionTest, A21_ValuesComeFromConfig) {
    MatchConfig match;
    match.ai.scoreGap = 2;
    EXPECT_TRUE(defends(engineOf(match), attackOrDefendView(12, 10)));
    match.ai.leadingDefenseWeight = 0.7;
    EXPECT_FALSE(defends(engineOf(match), attackOrDefendView(12, 10)));
}

TEST(AIDecisionTest, A21_AppliesInOvertimeButNotInScoreMode) {
    PlayerView view = attackOrDefendView(15, 10);
    view.overtime = true;
    EXPECT_TRUE(defends(engine(), view));
    view.overtime = false;
    view.mode = MatchMode::ScoreTarget;
    view.targetScore = 20;
    EXPECT_FALSE(defends(engine(), view));
}

TEST(AIDecisionTest, A21_ReturnsToDefaultWhenGapCloses) {
    AIEngine ai = engine();
    const auto first = placedAt(ai.decide(attackOrDefendView(15, 10)));
    PlayerView later = attackOrDefendView(15, 14);
    later.now += kReaction;
    const auto second = placedAt(ai.decide(later));
    ASSERT_TRUE(first && second);
    EXPECT_GE(first->y, 9);
    EXPECT_LE(second->y, 5);
}

TEST(AIDecisionTest, A22_ExtendsRunInLastThreeSecondsOfTiedOvertime) {
    EXPECT_TRUE(placedIn(engine().decide(overtimeView(rowSpec("...XX..."))), kExtendsPair()));
    EXPECT_EQ(engine().decide(overtimeView(rowSpec("...XX..."), 3001)), std::nullopt);
}

TEST(AIDecisionTest, A22_OnlyInTiedOvertimeOfTimedMode) {
    PlayerView regular = overtimeView(rowSpec("...XX..."));
    regular.overtime = false;
    EXPECT_EQ(engine().decide(regular), std::nullopt);
    PlayerView leading = overtimeView(rowSpec("...XX..."));
    leading.scores = {11, 10};
    EXPECT_EQ(engine().decide(leading), std::nullopt);
    PlayerView scoreMode = overtimeView(rowSpec("...XX..."));
    scoreMode.mode = MatchMode::ScoreTarget;
    EXPECT_EQ(engine().decide(scoreMode), std::nullopt);
}

TEST(AIDecisionTest, A22_PicksLargestGain) {
    // 第 2 列兩端被擋，補中間變成連四（+2），但不能成五；第 7 列變成連三只有 +1
    const ViewSpec spec{{"", "", "OXX.XO", "", "", "", "", "...XX..."}};
    EXPECT_TRUE(placedIn(engine().decide(overtimeView(spec)), cells({{3, 2}})));
}

TEST(AIDecisionTest, A22_BreaksTiesByScore) {
    // 兩列都是 +1，第 2 列被擋死，A10 較低
    const ViewSpec spec{{"", "", "OXX.O", "", "", "", "", "...XX..."}};
    EXPECT_TRUE(placedIn(engine().decide(overtimeView(spec)), kExtendsPair()));
}

TEST(AIDecisionTest, A22_ExcludesOpponentZones) {
    ViewSpec spec = rowSpec("...XX...");
    spec.zones = {{2, 7}};
    EXPECT_TRUE(placedIn(engine().decide(overtimeView(spec)), cells({{5, 7}})));
    spec.zones = {{2, 7}, {5, 7}};
    EXPECT_EQ(engine().decide(overtimeView(spec)), std::nullopt);
}

TEST(AIDecisionTest, A22_FallsThroughWithoutGain) {
    EXPECT_EQ(engine().decide(overtimeView(rowSpec("...X...."))), std::nullopt);
    EXPECT_TRUE(placedIn(engine().decide(overtimeView(rowSpec("...OOO..."))), cells({{2, 7}, {6, 7}})));  // A7
}

TEST(AIDecisionTest, A22_ComesBeforeA20AndA7) {
    const ViewSpec spec{{"", "", "...OOO...", "", "", "", "", "...XX..."}};
    EXPECT_TRUE(placedIn(engine().decide(overtimeView(spec)), kExtendsPair()));
}

TEST(AIDecisionTest, A22_ComesAfterA4AndA5) {
    const ViewSpec five{{"", "", "OXXXX....", "", "", "", "", "...XX..."}};
    EXPECT_TRUE(placedIn(engine().decide(overtimeView(five)), cells({{5, 2}})));
    const ViewSpec threat{{"", "", "XOOOO....", "", "", "", "", "...XX..."}};
    EXPECT_TRUE(placedIn(engine().decide(overtimeView(threat)), cells({{5, 2}})));
}

TEST(AIDecisionTest, A22_ComesAfterA19) {
    // (3,2) 能增加 3 分（橫向連四、直向連三），連續衝四的第一子 (4,7) 只增加 2 分
    ViewSpec spec = ownFourThree();
    spec.rows[0] = "...X";
    spec.rows[1] = "...X";
    spec.rows[2] = "OXX.XO";
    spec.rows[3] = "...O";
    PlayerView view = overtimeView(spec);
    view.self.energy = 3;
    EXPECT_TRUE(placedIn(engine().decide(view), cells({{4, 7}})));
    view.self.energy = 2;  // 不夠連續衝四
    EXPECT_TRUE(placedIn(engine().decide(view), cells({{3, 2}})));
}

TEST(AIDecisionTest, A22_ValuesComeFromConfig) {
    MatchConfig match;
    match.ai.boardScoreWindow = 1000;
    EXPECT_EQ(engineOf(match).decide(overtimeView(rowSpec("...XX..."), 1001)), std::nullopt);
    EXPECT_TRUE(placedIn(engineOf(match).decide(overtimeView(rowSpec("...XX..."), 1000)), kExtendsPair()));
    match.boardScore.three = 0;  // W11
    EXPECT_EQ(engineOf(match).decide(overtimeView(rowSpec("...XX..."), 1000)), std::nullopt);
}
