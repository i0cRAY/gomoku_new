#include <gtest/gtest.h>

#include <vector>

#include "app/game_clock.h"
#include "app/local_session.h"
#include "manual_clock.h"

namespace {

int countStones(const Board& board, Cell cell) {
    int n = 0;
    for (int y = 0; y < Board::kSize; ++y) {
        for (int x = 0; x < Board::kSize; ++x) {
            n += board.at({x, y}) == cell ? 1 : 0;
        }
    }
    return n;
}

}  // namespace

// ---- GameClock（design §4.7）：用 ManualClock 推進，時間是精確值 ----

TEST(GameClockTest, G2_NowStartsFromGivenOrigin) {
    ManualClock base;
    base.advance(12345);  // Clock 的起點不重要
    GameClock clock{base};
    EXPECT_FALSE(clock.isRunning());
    clock.start(-3000);
    EXPECT_TRUE(clock.isRunning());
    EXPECT_EQ(clock.now(), -3000);
    base.advance(1200);
    EXPECT_EQ(clock.now(), -1800);
    clock.stop();
    EXPECT_FALSE(clock.isRunning());
}

TEST(GameClockTest, T11_TicksEvery50Ms) {
    EXPECT_EQ(GameClock::kTickInterval, 50);
    ManualClock base;
    GameClock clock{base};
    std::vector<TimeMs> ticks;
    clock.onTick = [&](TimeMs now) { ticks.push_back(now); };
    clock.start(-100);
    base.advance(49);
    EXPECT_TRUE(ticks.empty());
    base.advance(151);
    EXPECT_EQ(ticks, (std::vector<TimeMs>{-50, 0, 50, 100}));
}

TEST(GameClockTest, T11_StopEndsTicks) {
    ManualClock base;
    GameClock clock{base};
    int ticks = 0;
    clock.onTick = [&](TimeMs) { ++ticks; };
    clock.start(0);
    base.advance(100);
    clock.stop();
    base.advance(1000);
    EXPECT_EQ(ticks, 2);
}

// ---- LocalSession ----

class LocalSessionTest : public ::testing::Test {
protected:
    void SetUp() override {
        QObject::connect(&session, &GameSession::stateChanged, [this] { ++stateChangedCount; });
        QObject::connect(&session, &GameSession::opponentReady, [this] { ++opponentReadyCount; });
        QObject::connect(&session, &GameSession::actionRejected,
                         [this](PlayerId, RejectReason r, std::optional<Pos>) { rejections.push_back(r); });
    }

    void bothConfirm() {
        session.selectSkill(PlayerId::Black, SkillId::Dominate);
        session.selectSkill(PlayerId::White, SkillId::Destroy);
        session.confirmSkill(PlayerId::Black);
        session.confirmSkill(PlayerId::White);
    }

    GameStatus status() const { return session.viewFor(PlayerId::Black).status; }

    MatchConfig config;
    ManualClock clock;
    LocalSession session{config, PlayerId::Black, clock};
    int stateChangedCount = 0;
    int opponentReadyCount = 0;
    std::vector<RejectReason> rejections;
};

TEST_F(LocalSessionTest, G1a_ForwardsSelectionAndState) {
    session.selectSkill(PlayerId::Black, SkillId::Bomb);
    EXPECT_GE(stateChangedCount, 1);
    EXPECT_EQ(session.viewFor(PlayerId::Black).self.skill, SkillId::Bomb);
    EXPECT_EQ(session.viewFor(PlayerId::Black).status, GameStatus::SkillSelect);
}

TEST_F(LocalSessionTest, U7_OpponentReadyOnlyForOpponent) {
    session.selectSkill(PlayerId::Black, SkillId::Bomb);
    session.selectSkill(PlayerId::White, SkillId::Dominate);
    session.confirmSkill(PlayerId::Black);
    EXPECT_EQ(opponentReadyCount, 0);  // 自己確定不算
    session.confirmSkill(PlayerId::White);
    EXPECT_EQ(opponentReadyCount, 1);
}

TEST_F(LocalSessionTest, G2_ClockStartsWhenCountdownBegins) {
    EXPECT_FALSE(session.clock().isRunning());
    session.selectSkill(PlayerId::Black, SkillId::Bomb);
    session.selectSkill(PlayerId::White, SkillId::Dominate);
    session.confirmSkill(PlayerId::Black);
    EXPECT_FALSE(session.clock().isRunning());
    session.confirmSkill(PlayerId::White);
    EXPECT_TRUE(session.clock().isRunning());
    EXPECT_EQ(session.clock().now(), -config.countdown);  // 從 −3000 起算
    EXPECT_EQ(session.viewFor(PlayerId::Black).status, GameStatus::Countdown);
}

TEST_F(LocalSessionTest, G3_RequestDuringCountdownIsRejected) {
    session.selectSkill(PlayerId::Black, SkillId::Bomb);
    session.selectSkill(PlayerId::White, SkillId::Dominate);
    session.confirmSkill(PlayerId::Black);
    session.confirmSkill(PlayerId::White);
    session.request(PlaceAction{PlayerId::Black, {7, 7}});
    ASSERT_EQ(rejections.size(), 1u);
    EXPECT_EQ(rejections[0], RejectReason::GameNotRunning);
}

TEST_F(LocalSessionTest, G4a_RematchDuringCountdownGoesBackToSkillSelect) {
    session.selectSkill(PlayerId::Black, SkillId::Bomb);
    session.selectSkill(PlayerId::White, SkillId::Dominate);
    session.confirmSkill(PlayerId::Black);
    session.confirmSkill(PlayerId::White);
    session.requestRematch();
    EXPECT_EQ(session.viewFor(PlayerId::Black).status, GameStatus::SkillSelect);
    EXPECT_FALSE(session.clock().isRunning());

    session.confirmSkill(PlayerId::Black);  // 預設上一局的技能，直接確定就能再開始
    session.confirmSkill(PlayerId::White);
    EXPECT_EQ(session.viewFor(PlayerId::Black).status, GameStatus::Countdown);
    EXPECT_TRUE(session.clock().isRunning());
}

TEST_F(LocalSessionTest, G4a_LeaveAbortsAndStopsClock) {
    session.selectSkill(PlayerId::Black, SkillId::Bomb);
    session.selectSkill(PlayerId::White, SkillId::Dominate);
    session.confirmSkill(PlayerId::Black);
    session.confirmSkill(PlayerId::White);
    session.leave();
    EXPECT_EQ(session.viewFor(PlayerId::Black).status, GameStatus::Aborted);
    EXPECT_FALSE(session.clock().isRunning());
}

TEST_F(LocalSessionTest, N9_AnswerRematchIsNoOpLocally) {
    session.answerRematch(true);
    EXPECT_EQ(session.viewFor(PlayerId::Black).status, GameStatus::SkillSelect);
}

// ---- 依時鐘推進的行為（R3 之前只能真的等 3 秒，沒有在 Session 層測過） ----

TEST_F(LocalSessionTest, G2_CountdownEndsAndMatchStarts) {
    bothConfirm();
    clock.advance(config.countdown - GameClock::kTickInterval);
    EXPECT_EQ(status(), GameStatus::Countdown);
    clock.advance(GameClock::kTickInterval);  // 對局時間 = 0 的那次 tick
    EXPECT_EQ(status(), GameStatus::Running);
    EXPECT_EQ(session.viewFor(PlayerId::Black).now, 0);
}

TEST_F(LocalSessionTest, G2_RequestUsesClockTime) {
    bothConfirm();
    clock.advance(config.countdown + 1234);
    session.request(PlaceAction{PlayerId::Black, {7, 7}});
    EXPECT_EQ(session.viewFor(PlayerId::Black).board.at({7, 7}), Cell::Black);
    const PlayerView view = session.viewFor(PlayerId::Black);
    EXPECT_EQ(view.now, 1234);
    EXPECT_EQ(view.placeCooldownRemaining, config.placeCooldown);  // 下子時間就是 1234
}

TEST_F(LocalSessionTest, W7_TimeLimitEndsMatchAndStopsClock) {
    bothConfirm();
    clock.advance(config.countdown + config.timeLimit - GameClock::kTickInterval);
    EXPECT_EQ(status(), GameStatus::Running);
    EXPECT_FALSE(session.viewFor(PlayerId::Black).overtime);
    clock.advance(GameClock::kTickInterval);
    EXPECT_TRUE(session.viewFor(PlayerId::Black).overtime);  // W10：雙方 0 分，時限那一刻進延長賽
    EXPECT_EQ(status(), GameStatus::Running);
    clock.advance(config.overtime);
    EXPECT_EQ(status(), GameStatus::Draw);  // W10、W11：延長賽後仍同分，盤面分也相同
    EXPECT_FALSE(session.clock().isRunning());
    EXPECT_EQ(clock.activeTimerCount(), 0u);
}

TEST_F(LocalSessionTest, A1_AIActsOnClockTicks) {
    session.attachAI(PlayerId::White, 7);
    session.selectSkill(PlayerId::Black, SkillId::Dominate);
    session.confirmSkill(PlayerId::Black);
    clock.advance(config.countdown - GameClock::kTickInterval);
    EXPECT_EQ(countStones(session.viewFor(PlayerId::Black).board, Cell::White), 0);  // G3：倒數中不能下
    // 對手一直不下時，AI 存到 7 格才下第一子（A15）：開局 3 格，再回 4 格
    clock.advance(4 * config.regenInterval + 1000);
    EXPECT_GE(countStones(session.viewFor(PlayerId::Black).board, Cell::White), 1);  // 對局開始後 AI 經由 tick 下子
}

// ---- R5：LocalSession 把 GameEvents 轉成 GameSession 的 Qt signal ----

TEST(LocalSessionEventsTest, R5_LocalSessionForwardsEvents) {
    MatchConfig config;
    config.countdown = 0;
    config.placeCooldown = 0;
    config.startEnergy = 10;
    config.mode = MatchMode::ScoreTarget;
    config.targetScore = 5;
    ManualClock clock;
    LocalSession session{config, PlayerId::Black, clock};
    int stateChanged = 0;
    int opponentReady = 0;
    std::vector<RejectReason> rejections;
    std::vector<std::vector<ClearedLine>> cleared;
    std::vector<GameStatus> overs;
    QObject::connect(&session, &GameSession::stateChanged, [&] { ++stateChanged; });
    QObject::connect(&session, &GameSession::opponentReady, [&] { ++opponentReady; });
    QObject::connect(&session, &GameSession::actionRejected,
                     [&](PlayerId, RejectReason r, std::optional<Pos>) { rejections.push_back(r); });
    QObject::connect(&session, &GameSession::linesCleared, [&](std::vector<ClearedLine> l) { cleared.push_back(l); });
    QObject::connect(&session, &GameSession::gameOver,
                     [&](GameStatus s, std::array<int, 2>, std::optional<std::array<int, 2>>) { overs.push_back(s); });

    session.request(PlaceAction{PlayerId::Black, {0, 0}});  // 技能選擇中
    EXPECT_EQ(rejections, std::vector<RejectReason>{RejectReason::GameNotRunning});

    session.selectSkill(PlayerId::Black, SkillId::Dominate);
    EXPECT_GE(stateChanged, 1);
    session.selectSkill(PlayerId::White, SkillId::Destroy);
    session.confirmSkill(PlayerId::Black);
    EXPECT_EQ(opponentReady, 0);  // 自己確定不算「對手已準備」
    session.confirmSkill(PlayerId::White);
    EXPECT_EQ(opponentReady, 1);  // S1、U7

    clock.advance(GameClock::kTickInterval);  // 倒數 0：第一個 tick 就開始對局
    for (int i = 0; i < 5; ++i) {
        session.request(PlaceAction{PlayerId::Black, {i, 0}});
    }
    ASSERT_EQ(cleared.size(), 1u);  // W1、U11
    EXPECT_EQ(cleared[0][0].owner, PlayerId::Black);
    EXPECT_EQ(overs, std::vector<GameStatus>{GameStatus::BlackWon});  // W8、U6
}
