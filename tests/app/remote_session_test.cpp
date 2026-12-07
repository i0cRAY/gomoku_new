#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <vector>

#include "app/remote_session.h"
#include "app/game_clock.h"
#include "fake_transport.h"
#include "manual_clock.h"

// ---- RemoteSession::extrapolate（design §4.9：兩次快照之間依本機時間往前推）----

namespace {

PlayerView runningView() {
    PlayerView v;
    v.me = PlayerId::White;
    v.status = GameStatus::Running;
    v.now = 10000;
    v.self.energy = 4;
    v.nextEnergyRatio = 0.5;
    v.mode = MatchMode::TimeLimit;
    v.timeRemaining = 60000;
    v.placeCooldownRemaining = 300;
    return v;
}

}  // namespace

TEST(RemoteExtrapolateTest, E6_EnergyRatioGrowsWithLocalTime) {
    MatchConfig config;  // 回能間隔 2000
    const PlayerView v = RemoteSession::extrapolate(runningView(), 500, config);
    EXPECT_DOUBLE_EQ(v.nextEnergyRatio, 0.75);
    EXPECT_EQ(v.self.energy, 4);  // 格數等主機的快照
    EXPECT_EQ(v.now, 10500);
}

TEST(RemoteExtrapolateTest, E6_EnergyRatioStopsAtOne) {
    MatchConfig config;
    const PlayerView v = RemoteSession::extrapolate(runningView(), 5000, config);
    EXPECT_DOUBLE_EQ(v.nextEnergyRatio, 1.0);
    EXPECT_EQ(v.self.energy, 4);
}

TEST(RemoteExtrapolateTest, E4_FullEnergyDoesNotAccumulate) {
    MatchConfig config;
    PlayerView full = runningView();
    full.self.energy = config.maxEnergy;
    full.nextEnergyRatio = 0.0;
    EXPECT_DOUBLE_EQ(RemoteSession::extrapolate(full, 500, config).nextEnergyRatio, 0.0);
}

TEST(RemoteExtrapolateTest, U8_TimeAndCooldownCountDown) {
    MatchConfig config;
    const PlayerView v = RemoteSession::extrapolate(runningView(), 400, config);
    EXPECT_EQ(v.timeRemaining, 59600);
    EXPECT_EQ(v.placeCooldownRemaining, 0);
}

TEST(RemoteExtrapolateTest, G2_CountdownCountsDown) {
    MatchConfig config;
    PlayerView v;
    v.status = GameStatus::Countdown;
    v.now = -2000;
    v.countdownRemaining = 2000;
    const PlayerView later = RemoteSession::extrapolate(v, 2500, config);
    EXPECT_EQ(later.countdownRemaining, 0);
    EXPECT_EQ(later.now, 0);
    EXPECT_EQ(later.status, GameStatus::Countdown);  // 開始與否等主機決定
}

TEST(RemoteExtrapolateTest, SZ3_ExpiredZonesDisappear) {
    MatchConfig config;
    PlayerView v = runningView();
    v.zones = {ZoneCell{{1, 1}, PlayerId::Black, 10200}, ZoneCell{{2, 2}, PlayerId::Black, 11000}};
    const PlayerView later = RemoteSession::extrapolate(v, 200, config);  // 剛好到期那一刻不是禁區
    ASSERT_EQ(later.zones.size(), 1u);
    EXPECT_EQ(later.zones[0].pos.x, 2);
}

TEST(RemoteExtrapolateTest, N3_FinishedViewIsUnchanged) {
    MatchConfig config;
    PlayerView v = runningView();
    v.status = GameStatus::WhiteWon;
    const PlayerView later = RemoteSession::extrapolate(v, 1000, config);
    EXPECT_EQ(later.now, v.now);
    EXPECT_DOUBLE_EQ(later.nextEnergyRatio, v.nextEnergyRatio);
}

// ---- RemoteSession 本身（加入方）：主機用 FakeTransport 代替，不開 socket（design §4.9） ----

namespace {

class RemoteSessionTest : public ::testing::Test {
protected:
    void SetUp() override {
        config.mode = MatchMode::ScoreTarget;
        config.targetScore = 5;
        auto transport = std::make_unique<FakeTransport>();
        host = transport.get();
        session = std::make_unique<RemoteSession>(config, PlayerId::White, std::move(transport), clock);
        QObject::connect(session.get(), &GameSession::stateChanged, [this] { ++stateChangedCount; });
        QObject::connect(session.get(), &GameSession::opponentReady, [this] { ++opponentReadyCount; });
        QObject::connect(session.get(), &GameSession::opponentLeft, [this] { ++opponentLeftCount; });
        QObject::connect(session.get(), &GameSession::connectionLost, [this] { ++connectionLostCount; });
        QObject::connect(session.get(), &GameSession::rematchRequested, [this] { ++rematchRequestedCount; });
        QObject::connect(session.get(), &GameSession::rematchDeclined, [this] { ++rematchDeclinedCount; });
        QObject::connect(session.get(), &GameSession::linesCleared,
                         [this](std::vector<ClearedLine> l) { cleared.push_back(l); });
        QObject::connect(session.get(), &GameSession::actionRejected,
                         [this](PlayerId p, RejectReason r, std::optional<Pos> pos) { rejections.push_back({p, r, pos}); });
        QObject::connect(session.get(), &GameSession::gameOver,
                         [this](GameStatus st, std::array<int, 2>, std::optional<std::array<int, 2>>) { gameOver.push_back(st); });
    }

    // 主機送來一張快照（主機那邊的 me 是什麼都不影響，加入方一律當成自己的顏色）
    void snapshot(GameStatus status, std::optional<Pos> whiteStone = std::nullopt) {
        PlayerView v;
        v.me = PlayerId::White;
        v.status = status;
        v.mode = config.mode;
        v.targetScore = config.targetScore;
        if (whiteStone) {
            v.board.set(*whiteStone, Cell::White);
        }
        host->receive(SnapshotMessage{v});
    }

    PlayerView view() const { return session->viewFor(PlayerId::White); }

    struct Rejection {
        PlayerId player;
        RejectReason reason;
        std::optional<Pos> pos;
    };

    MatchConfig config;
    ManualClock clock;  // 必須比 session 活得久
    FakeTransport* host = nullptr;  // 由 session 擁有
    std::unique_ptr<RemoteSession> session;
    int stateChangedCount = 0;
    int opponentReadyCount = 0;
    int opponentLeftCount = 0;
    int connectionLostCount = 0;
    int rematchRequestedCount = 0;
    int rematchDeclinedCount = 0;
    std::vector<std::vector<ClearedLine>> cleared;
    std::vector<Rejection> rejections;
    std::vector<GameStatus> gameOver;
};

}  // namespace

TEST_F(RemoteSessionTest, N7_JoinerUsesHostSettingsBeforeFirstSnapshot) {
    EXPECT_EQ(view().me, PlayerId::White);
    EXPECT_EQ(view().status, GameStatus::SkillSelect);
    EXPECT_EQ(view().mode, MatchMode::ScoreTarget);
    EXPECT_EQ(view().targetScore, 5);
}

TEST_F(RemoteSessionTest, S1_SkillChoiceIsSentToHost) {
    session->selectSkill(PlayerId::White, SkillId::Destroy);
    session->selectSkill(PlayerId::Black, SkillId::Dominate);  // 不是自己的顏色，忽略
    session->confirmSkill(PlayerId::White);
    ASSERT_EQ(host->sentOf<SelectSkillMessage>().size(), 1u);
    EXPECT_EQ(host->sentOf<SelectSkillMessage>()[0].skill, SkillId::Destroy);
    EXPECT_EQ(host->sentOf<ConfirmSkillMessage>().size(), 1u);
}

TEST_F(RemoteSessionTest, U7_OpponentReadyFromHost) {
    host->receive(OpponentReadyMessage{});
    EXPECT_EQ(opponentReadyCount, 1);
}

TEST_F(RemoteSessionTest, N3_RequestIsSentAndViewWaitsForHost) {
    snapshot(GameStatus::Running);
    session->request(PlaceAction{PlayerId::Black, {4, 4}});  // N2：一律以自己的顏色送出
    session->request(PlaceAction{PlayerId::White, {5, 4}});
    const auto requests = host->sentOf<RequestMessage>();
    ASSERT_EQ(requests.size(), 2u);
    EXPECT_EQ(requests[0].seq, 1u);
    EXPECT_EQ(requests[1].seq, 2u);
    EXPECT_EQ(std::get<PlaceAction>(requests[0].action).player, PlayerId::White);
    EXPECT_TRUE(view().board.isEmpty({4, 4}));  // N3：不先改畫面

    snapshot(GameStatus::Running, Pos{4, 4});
    EXPECT_EQ(view().board.at({4, 4}), Cell::White);
}

TEST_F(RemoteSessionTest, N4_SnapshotReplacesViewAndNotifies) {
    const int before = stateChangedCount;
    snapshot(GameStatus::Running, Pos{2, 3});
    EXPECT_EQ(view().status, GameStatus::Running);
    EXPECT_EQ(view().board.at({2, 3}), Cell::White);
    EXPECT_EQ(stateChangedCount, before + 1);
}

TEST_F(RemoteSessionTest, P6_RejectReportsReasonAndCell) {
    snapshot(GameStatus::Running);
    session->request(PlaceAction{PlayerId::White, {6, 6}});
    host->receive(RejectMessage{1, RejectReason::Occupied});
    host->receive(RejectMessage{99, RejectReason::NoEnergy});  // 不認得的 seq：沒有位置
    ASSERT_EQ(rejections.size(), 2u);
    EXPECT_EQ(rejections[0].player, PlayerId::White);
    EXPECT_EQ(rejections[0].reason, RejectReason::Occupied);
    EXPECT_EQ(rejections[0].pos, std::optional<Pos>(Pos{6, 6}));
    EXPECT_FALSE(rejections[1].pos.has_value());
}

TEST_F(RemoteSessionTest, U11_LinesClearedForwarded) {
    snapshot(GameStatus::Running);
    host->receive(LinesClearedMessage{{ClearedLine{PlayerId::White, {{0, 3}, {1, 3}, {2, 3}, {3, 3}, {4, 3}}}}});
    ASSERT_EQ(cleared.size(), 1u);
    EXPECT_EQ(cleared[0][0].stones.size(), 5u);
}

TEST_F(RemoteSessionTest, U6_GameOverEmittedOnce) {
    snapshot(GameStatus::Running);
    snapshot(GameStatus::WhiteWon);
    snapshot(GameStatus::WhiteWon);  // 結束後的快照不再重複通知
    EXPECT_EQ(gameOver, std::vector<GameStatus>{GameStatus::WhiteWon});
}

TEST_F(RemoteSessionTest, N6_W5_ConnectionLossAbortsMatch) {
    snapshot(GameStatus::Running);
    host->loseConnection();
    EXPECT_EQ(view().status, GameStatus::Aborted);
    EXPECT_EQ(connectionLostCount, 1);
    EXPECT_EQ(opponentLeftCount, 0);
}

TEST_F(RemoteSessionTest, N8_OpponentLeftIsNotConnectionLoss) {
    snapshot(GameStatus::Running);
    host->opponentLeaves();
    EXPECT_EQ(view().status, GameStatus::Aborted);
    EXPECT_EQ(opponentLeftCount, 1);
    EXPECT_EQ(connectionLostCount, 0);
}

TEST_F(RemoteSessionTest, G4_ConnectionLossAfterGameOverKeepsResult) {
    snapshot(GameStatus::WhiteWon);
    host->loseConnection();
    EXPECT_EQ(view().status, GameStatus::WhiteWon);
}

TEST_F(RemoteSessionTest, N8_LeaveSendsLeaveAndAborts) {
    snapshot(GameStatus::Running);
    session->leave();
    EXPECT_TRUE(host->leaveSent);
    EXPECT_EQ(view().status, GameStatus::Aborted);
}

TEST_F(RemoteSessionTest, N9_OnlyOneOutgoingInvite) {
    snapshot(GameStatus::Running);
    session->requestRematch();
    session->requestRematch();
    EXPECT_EQ(host->sentOf<RematchRequestMessage>().size(), 1u);
    host->receive(RematchReplyMessage{false});
    EXPECT_EQ(rematchDeclinedCount, 1);
    session->requestRematch();  // 拒絕後可以再邀請
    EXPECT_EQ(host->sentOf<RematchRequestMessage>().size(), 2u);
}

TEST_F(RemoteSessionTest, N9_AnswerIncomingInvite) {
    snapshot(GameStatus::Running);
    session->answerRematch(true);  // 沒有邀請時忽略
    EXPECT_TRUE(host->sentOf<RematchReplyMessage>().empty());
    host->receive(RematchRequestMessage{});
    EXPECT_EQ(rematchRequestedCount, 1);
    session->answerRematch(false);
    ASSERT_EQ(host->sentOf<RematchReplyMessage>().size(), 1u);
    EXPECT_FALSE(host->sentOf<RematchReplyMessage>()[0].accept);
}

TEST_F(RemoteSessionTest, N9_InviteIgnoredDuringSkillSelect) {
    host->receive(RematchRequestMessage{});
    session->requestRematch();
    EXPECT_EQ(rematchRequestedCount, 0);
    EXPECT_TRUE(host->sentOf<RematchRequestMessage>().empty());
}

TEST_F(RemoteSessionTest, G4_RematchAfterGameOver) {
    snapshot(GameStatus::BlackWon);
    session->requestRematch();
    EXPECT_EQ(host->sentOf<RematchMessage>().size(), 1u);  // G4：不是 N9 的邀請
    EXPECT_TRUE(host->sentOf<RematchRequestMessage>().empty());
}

// ---- 兩次快照之間依 Clock 推算（E6、design §4.9）；R3 之前讀的是真實時間，只能測純函式 ----

TEST_F(RemoteSessionTest, E6_ViewExtrapolatesWithClock) {
    PlayerView v;
    v.me = PlayerId::White;
    v.status = GameStatus::Running;
    v.mode = MatchMode::TimeLimit;
    v.timeRemaining = 60000;
    v.self.energy = 2;
    v.nextEnergyRatio = 0.25;
    host->receive(SnapshotMessage{v});
    clock.advance(config.regenInterval / 2);
    EXPECT_DOUBLE_EQ(view().nextEnergyRatio, 0.75);
    EXPECT_EQ(view().timeRemaining, 60000 - config.regenInterval / 2);

    host->receive(SnapshotMessage{v});  // 新的快照：從這一刻重新起算
    EXPECT_DOUBLE_EQ(view().nextEnergyRatio, 0.25);
}

TEST_F(RemoteSessionTest, U8_RefreshesEveryTickDuringMatch) {
    snapshot(GameStatus::Running);
    const int before = stateChangedCount;
    clock.advance(10 * GameClock::kTickInterval);
    EXPECT_EQ(stateChangedCount - before, 10);  // 讓能量條、倒數跟著推算連續變化
}

TEST_F(RemoteSessionTest, U8_NoRefreshOutsideMatch) {
    clock.advance(1000);  // 技能選擇階段
    snapshot(GameStatus::Running);
    snapshot(GameStatus::WhiteWon);
    const int before = stateChangedCount;
    clock.advance(1000);
    EXPECT_EQ(stateChangedCount, before);
    EXPECT_EQ(clock.activeTimerCount(), 0u);
}
