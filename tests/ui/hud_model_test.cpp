#include <gtest/gtest.h>

#include <array>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "ui/hud_model.h"

namespace {

PlayerView viewWith(int energy, double ratio) {
    PlayerView v;
    v.status = GameStatus::Running;
    v.self.energy = energy;
    v.nextEnergyRatio = ratio;
    return v;
}

}  // namespace

// ---- E6：能量條 ----

TEST(HudModelTest, E6_FilledSegmentsThenPartialSegment) {
    const auto segments = energySegments(viewWith(3, 0.5), 10);
    ASSERT_EQ(segments.size(), 10u);
    EXPECT_DOUBLE_EQ(segments[0], 1.0);
    EXPECT_DOUBLE_EQ(segments[1], 1.0);
    EXPECT_DOUBLE_EQ(segments[2], 1.0);
    EXPECT_DOUBLE_EQ(segments[3], 0.5);
    for (std::size_t i = 4; i < 10; ++i) {
        EXPECT_DOUBLE_EQ(segments[i], 0.0);
    }
}

TEST(HudModelTest, E6_ZeroEnergyStillShowsProgress) {
    const auto segments = energySegments(viewWith(0, 0.25), 10);
    EXPECT_DOUBLE_EQ(segments[0], 0.25);
    EXPECT_DOUBLE_EQ(segments[1], 0.0);
}

TEST(HudModelTest, E6_ConsumingShiftsPartialSegmentLeft) {
    const auto before = energySegments(viewWith(5, 0.6), 10);
    const auto after = energySegments(viewWith(4, 0.6), 10);
    EXPECT_DOUBLE_EQ(before[5], 0.6);
    EXPECT_DOUBLE_EQ(after[4], 0.6);
    EXPECT_DOUBLE_EQ(after[5], 0.0);
}

TEST(HudModelTest, E6_FullEnergyFillsAllWithoutPartial) {
    const auto segments = energySegments(viewWith(10, 0.0), 10);
    for (double s : segments) {
        EXPECT_DOUBLE_EQ(s, 1.0);
    }
}

// ---- U2：下子間隔、冷卻與加速剩餘時間 ----

TEST(HudModelTest, U2_PlaceReadyWhenNoPreviousPlacement) {
    PlayerView v = viewWith(1, 0.0);
    EXPECT_TRUE(isPlaceReady(v));
}

TEST(HudModelTest, U2_PlaceNotReadyWithinInterval) {
    PlayerView v = viewWith(1, 0.0);
    v.placeCooldownRemaining = 1;
    EXPECT_FALSE(isPlaceReady(v));
    v.placeCooldownRemaining = 0;
    EXPECT_TRUE(isPlaceReady(v));
}

// ---- U2、U5：文字 ----

TEST(HudModelTest, U5_EveryRejectReasonHasDistinctText) {
    const RejectReason all[] = {RejectReason::GameNotRunning, RejectReason::OutOfBoard, RejectReason::Occupied,
                                RejectReason::PlaceCooldown,  RejectReason::NoEnergy,   RejectReason::SkillNotOwned,
                                RejectReason::InvalidTarget,  RejectReason::DestroyedCell,
                                RejectReason::RestrictedZone, RejectReason::SkillUsedUp};
    std::set<std::string> texts;
    for (RejectReason r : all) {
        const std::string text = rejectReasonText(r);
        EXPECT_FALSE(text.empty());
        texts.insert(text);
    }
    EXPECT_EQ(texts.size(), std::size(all));
}

TEST(HudModelTest, U2_SkillNames) {
    const SkillId all[] = {SkillId::Bomb, SkillId::Dominate, SkillId::Destroy};
    std::set<std::string> names;
    for (SkillId s : all) {
        EXPECT_FALSE(skillName(s).empty());
        names.insert(skillName(s));
    }
    EXPECT_EQ(names.size(), std::size(all));
}

// ---- U2：霸道次數、摧毀已用（T13 🔄）----

TEST(HudModelTest, U2_SZ1_DominateChargesText) {
    PlayerView v = viewWith(1, 0.0);
    v.self.skill = SkillId::Dominate;
    EXPECT_EQ(skillDetailText(v), "");
    v.self.dominateCharges = 2;
    EXPECT_EQ(skillDetailText(v), "霸道：還有 2 子");
}

TEST(HudModelTest, U2_SX3_DestroyUsedText) {
    PlayerView v = viewWith(5, 0.0);
    v.self.skill = SkillId::Destroy;
    EXPECT_EQ(skillDetailText(v), "每局一次");
    v.self.destroyUsed = true;
    EXPECT_EQ(skillDetailText(v), "已使用");
    EXPECT_FALSE(isSkillAvailable(v, SkillConfig{}));  // 能量夠也不能再用
}

TEST(HudModelTest, U2_S3_SkillAvailabilityDependsOnEnergy) {
    PlayerView v = viewWith(0, 0.0);
    v.self.skill = SkillId::Dominate;
    EXPECT_FALSE(isSkillAvailable(v, SkillConfig{}));
    v.self.energy = 1;  // 消耗 1 格
    EXPECT_TRUE(isSkillAvailable(v, SkillConfig{}));
    SkillConfig custom;
    custom.dominateCost = 3;  // 消耗取自設定
    EXPECT_FALSE(isSkillAvailable(v, custom));
}

TEST(HudModelTest, U2_S3_SkillStatusText) {
    SkillConfig config;
    PlayerView v = viewWith(0, 0.0);
    v.self.skill = SkillId::Dominate;
    EXPECT_EQ(skillStatusText(v, config), "能量不足（需要 1 格）");
    v.self.energy = 1;
    EXPECT_EQ(skillStatusText(v, config), "可使用（消耗 1 格）");
    config.dominateCost = 3;  // 文字依技能的消耗顯示
    EXPECT_EQ(skillStatusText(v, config), "能量不足（需要 3 格）");
    v.self.energy = 4;
    EXPECT_EQ(skillStatusText(v, config), "可使用（消耗 3 格）");
    v.self.skill = SkillId::Destroy;
    v.self.destroyUsed = true;
    EXPECT_EQ(skillStatusText(v, config), "");  // detail 已顯示「已使用」
}

TEST(HudModelTest, U3_TargetingPromptDependsOnSkill) {
    const SkillConfig config;
    EXPECT_NE(targetingPrompt(SkillId::Bomb, config), targetingPrompt(SkillId::Destroy, config));
    EXPECT_NE(targetingPrompt(SkillId::Destroy, config).find("5×5"), std::string::npos);
    EXPECT_NE(targetingPrompt(SkillId::Bomb, config).find("2×2"), std::string::npos);
    EXPECT_NE(targetingPrompt(SkillId::Bomb, config).find("左上角"), std::string::npos);
}

TEST(HudModelTest, U2_SX3_SkillButtonDisabledAfterDestroyUsed) {
    PlayerView v = viewWith(0, 0.0);
    v.self.skill = SkillId::Destroy;
    EXPECT_TRUE(isSkillButtonEnabled(v));  // 能量不足仍可按，按了會提示原因（U5）
    v.self.destroyUsed = true;
    EXPECT_FALSE(isSkillButtonEnabled(v));
    v.self.skill = SkillId::Bomb;
    EXPECT_TRUE(isSkillButtonEnabled(v));
}

// ---- U6、U8、G2：資訊欄最上方的標題 ----

TEST(HudModelTest, U8_TimeLimitShowsRemainingClock) {
    PlayerView v;
    v.status = GameStatus::Running;
    v.mode = MatchMode::TimeLimit;
    v.timeRemaining = 179001;
    EXPECT_EQ(panelHeadline(v, "").caption, "剩餘時間");
    EXPECT_EQ(panelHeadline(v, "").value, "3:00");
    EXPECT_EQ(panelHeadline(v, "").detail, "");
    v.timeRemaining = 61000;
    EXPECT_EQ(panelHeadline(v, "").value, "1:01");
    v.timeRemaining = 9000;
    EXPECT_EQ(panelHeadline(v, "").value, "0:09");
    v.timeRemaining = 0;
    EXPECT_EQ(panelHeadline(v, "").value, "0:00");
}

TEST(HudModelTest, U8_W10_OvertimeShowsLabelAndRemaining) {
    PlayerView v;
    v.status = GameStatus::Running;
    v.mode = MatchMode::TimeLimit;
    v.overtime = true;
    v.timeRemaining = 60000;
    EXPECT_EQ(panelHeadline(v, "").caption, "延長賽");
    EXPECT_EQ(panelHeadline(v, "").value, "1:00");
    v.timeRemaining = 44500;
    EXPECT_EQ(panelHeadline(v, "").value, "0:45");
}

TEST(HudModelTest, U8_ScoreTargetShowsTarget) {
    PlayerView v;
    v.status = GameStatus::Running;
    v.mode = MatchMode::ScoreTarget;
    v.targetScore = 25;
    EXPECT_EQ(panelHeadline(v, "").caption, "目標分數");
    EXPECT_EQ(panelHeadline(v, "").value, "25 分");
}

TEST(HudModelTest, G2_CountdownReplacesClock) {
    PlayerView v;
    v.status = GameStatus::Countdown;
    v.countdownRemaining = 2001;
    EXPECT_EQ(panelHeadline(v, "").caption, "準備開始");
    EXPECT_EQ(panelHeadline(v, "").value, "3");
}

TEST(HudModelTest, U6_HeadlineShowsResult) {
    PlayerView v;
    v.status = GameStatus::BlackWon;
    EXPECT_EQ(panelHeadline(v, "").caption, "對局結束");
    EXPECT_EQ(panelHeadline(v, "").value, "黑方獲勝");
    EXPECT_EQ(panelHeadline(v, "").detail, "");  // 沒有用盤面分決勝時不顯示
    v.status = GameStatus::Draw;
    EXPECT_EQ(panelHeadline(v, "").value, "和局");
}

TEST(HudModelTest, U6_W11_HeadlineShowsBoardScores) {
    PlayerView v;
    v.status = GameStatus::WhiteWon;
    v.boardScores = std::array<int, 2>{1, 3};
    EXPECT_EQ(panelHeadline(v, "").value, "白方獲勝");
    EXPECT_EQ(panelHeadline(v, "").detail, "盤面分　黑 1 : 3 白");
    v.status = GameStatus::Draw;
    v.boardScores = std::array<int, 2>{0, 0};
    EXPECT_EQ(panelHeadline(v, "").detail, "盤面分　黑 0 : 0 白");
    v.status = GameStatus::Running;
    EXPECT_EQ(panelHeadline(v, "").detail, "");
}

TEST(HudModelTest, N6_N8_HeadlineShowsNotice) {
    PlayerView v;
    v.status = GameStatus::Aborted;  // 對局中離開或斷線：沒有勝負
    EXPECT_EQ(panelHeadline(v, "對手已離開").caption, "對局中止");
    EXPECT_EQ(panelHeadline(v, "對手已離開").value, "對手已離開");
    v.status = GameStatus::BlackWon;  // 結束後才離開：結果仍要看得到
    EXPECT_EQ(panelHeadline(v, "對手已離開").caption, "對手已離開");
    EXPECT_EQ(panelHeadline(v, "對手已離開").value, "黑方獲勝");
}

// ---- U2、U8：標出自己執哪一色 ----

TEST(HudModelTest, U2_SideLabelMarksOwnColour) {
    const std::vector<PlayerId> black{PlayerId::Black};
    EXPECT_EQ(sideLabel(PlayerId::Black, black, PlayerId::White), "黑方（你）");
    EXPECT_EQ(sideLabel(PlayerId::White, black, PlayerId::White), "白方（AI）");
    const std::vector<PlayerId> white{PlayerId::White};  // 區網加入方
    EXPECT_EQ(sideLabel(PlayerId::White, white, std::nullopt), "白方（你）");
    EXPECT_EQ(sideLabel(PlayerId::Black, white, std::nullopt), "黑方（對手）");
}

TEST(HudModelTest, M3_SideLabelWithoutOwnerInLocalDevMode) {
    const std::vector<PlayerId> both{PlayerId::Black, PlayerId::White};
    EXPECT_EQ(sideLabel(PlayerId::Black, both, std::nullopt), "黑方");
    EXPECT_EQ(sideLabel(PlayerId::White, both, std::nullopt), "白方");
}
