#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <vector>

#include "../qt_wait.h"
#include "app/host_session.h"
#include "fake_transport.h"

namespace {

constexpr TimeMs kSnapshotInterval = 200;  // NetConfig 的預設值（N4）

// 主機端用真的 HostSession；加入方用 FakeTransport 直接收發訊息，不開 socket（design §4.9）
class HostSessionTest : public ::testing::Test {
protected:
    void SetUp() override {
        config.countdown = 0;       // 不必等 3 秒倒數
        config.placeCooldown = 0;   // 連續下子不必等
        config.startEnergy = 10;
        config.maxEnergy = 10;
        auto transport = std::make_unique<FakeTransport>();
        joiner = transport.get();
        session = std::make_unique<HostSession>(config, std::move(transport), kSnapshotInterval);
        QObject::connect(session.get(), &GameSession::opponentReady, [this] { ++opponentReadyCount; });
        QObject::connect(session.get(), &GameSession::opponentLeft, [this] { ++opponentLeftCount; });
        QObject::connect(session.get(), &GameSession::connectionLost, [this] { ++connectionLostCount; });
    }

    template <typename T>
    std::vector<T> receivedOf() const {
        return joiner->sentOf<T>();
    }

    std::optional<PlayerView> lastSnapshot() const {
        const auto snapshot = joiner->lastSentOf<SnapshotMessage>();
        return snapshot ? std::optional<PlayerView>(snapshot->view) : std::nullopt;
    }

    // 倒數為 0，進入對局要等 GameClock 的第一次 tick（真的時間，R3 之後改成手動推進）
    void startMatch() {
        session->selectSkill(PlayerId::Black, SkillId::Dominate);
        session->confirmSkill(PlayerId::Black);
        joiner->receive(SelectSkillMessage{SkillId::Destroy});
        joiner->receive(ConfirmSkillMessage{});
        ASSERT_TRUE(waitUntil([&] { return lastSnapshot() && lastSnapshot()->status == GameStatus::Running; }));
    }

    GameStatus status() const { return session->viewFor(PlayerId::Black).status; }

    MatchConfig config;
    FakeTransport* joiner = nullptr;  // 由 session 擁有
    std::unique_ptr<HostSession> session;
    int opponentReadyCount = 0;
    int opponentLeftCount = 0;
    int connectionLostCount = 0;
};

}  // namespace

TEST_F(HostSessionTest, N4_SendsSnapshotOfJoinerOnConnect) {
    ASSERT_TRUE(lastSnapshot().has_value());
    EXPECT_EQ(lastSnapshot()->me, PlayerId::White);
    EXPECT_EQ(lastSnapshot()->status, GameStatus::SkillSelect);
}

TEST_F(HostSessionTest, G1a_RemoteSkillSelectionReachesController) {
    joiner->receive(SelectSkillMessage{SkillId::Destroy});
    EXPECT_EQ(lastSnapshot()->self.skill, SkillId::Destroy);
    joiner->receive(ConfirmSkillMessage{});
    EXPECT_EQ(opponentReadyCount, 1);
    EXPECT_EQ(status(), GameStatus::SkillSelect);
    EXPECT_TRUE(receivedOf<OpponentReadyMessage>().empty());  // 主機還沒確定

    session->selectSkill(PlayerId::Black, SkillId::Dominate);
    session->confirmSkill(PlayerId::Black);
    EXPECT_NE(status(), GameStatus::SkillSelect);  // G2：雙方確定後開始倒數
    EXPECT_EQ(receivedOf<OpponentReadyMessage>().size(), 1u);
    // S1：主機選的技能不會出現在加入方的快照裡
    EXPECT_FALSE(lastSnapshot()->opponentSkillRevealed.has_value());
    EXPECT_EQ(lastSnapshot()->self.skill, SkillId::Destroy);
}

// S1b：加入方選未開放的技能（炸彈）時主機忽略，維持原本的選擇
TEST_F(HostSessionTest, S1b_HostIgnoresRemoteSelectionOfClosedSkill) {
    joiner->receive(SelectSkillMessage{SkillId::Destroy});
    joiner->receive(SelectSkillMessage{SkillId::Bomb});
    joiner->receive(ConfirmSkillMessage{});
    EXPECT_EQ(opponentReadyCount, 1);
    EXPECT_EQ(session->viewFor(PlayerId::White).self.skill, SkillId::Destroy);
}

// S1b：只選過未開放的技能時等於沒選，不能確定（G1a）
TEST_F(HostSessionTest, S1b_ClosedSkillDoesNotCountAsSelection) {
    joiner->receive(SelectSkillMessage{SkillId::Bomb});
    joiner->receive(ConfirmSkillMessage{});
    joiner->receive(SelectSkillMessage{SkillId::Dominate});
    EXPECT_EQ(lastSnapshot()->self.skill, SkillId::Dominate);
    EXPECT_EQ(opponentReadyCount, 0);
}

TEST_F(HostSessionTest, N2_RemoteRequestGoesThroughController) {
    startMatch();
    joiner->receive(RequestMessage{7, PlaceAction{PlayerId::White, {3, 4}}});
    EXPECT_EQ(session->viewFor(PlayerId::Black).board.at({3, 4}), Cell::White);
    EXPECT_EQ(lastSnapshot()->board.at({3, 4}), Cell::White);
    EXPECT_EQ(lastSnapshot()->self.energy, config.startEnergy - 1);
    EXPECT_TRUE(receivedOf<RejectMessage>().empty());
}

TEST_F(HostSessionTest, N2_JoinerCanOnlyActAsWhite) {
    startMatch();
    joiner->receive(RequestMessage{1, PlaceAction{PlayerId::Black, {5, 5}}});
    EXPECT_EQ(session->viewFor(PlayerId::Black).board.at({5, 5}), Cell::White);
    EXPECT_EQ(session->viewFor(PlayerId::Black).self.energy, config.startEnergy);  // 主機的能量沒被扣
}

TEST_F(HostSessionTest, N2_RejectCarriesSeq) {
    startMatch();
    session->request(PlaceAction{PlayerId::Black, {6, 6}});
    joiner->receive(RequestMessage{42, PlaceAction{PlayerId::White, {6, 6}}});  // P5：主機先下的成功
    ASSERT_EQ(receivedOf<RejectMessage>().size(), 1u);
    EXPECT_EQ(receivedOf<RejectMessage>()[0].seq, 42u);
    EXPECT_EQ(receivedOf<RejectMessage>()[0].reason, RejectReason::Occupied);
}

TEST_F(HostSessionTest, N2_HostOwnRejectionIsNotSent) {
    startMatch();
    session->request(PlaceAction{PlayerId::Black, {20, 20}});
    EXPECT_TRUE(receivedOf<RejectMessage>().empty());  // 同步執行：沒送就是沒送，不必等
}

TEST_F(HostSessionTest, N4_SnapshotHidesHostPrivateState) {
    startMatch();
    session->request(PlaceAction{PlayerId::Black, {0, 0}});
    session->request(PlaceAction{PlayerId::Black, {1, 0}});
    EXPECT_EQ(lastSnapshot()->board.at({1, 0}), Cell::Black);
    EXPECT_EQ(lastSnapshot()->me, PlayerId::White);
    EXPECT_EQ(lastSnapshot()->self.energy, config.startEnergy);  // 是加入方自己的能量，不是主機的
}

// 定時快照依賴真的 QTimer，R3（時間來源注入）之後改成手動推進
TEST_F(HostSessionTest, N4_PeriodicSnapshotsEvery200Ms) {
    startMatch();
    processEventsFor(50);
    const std::size_t before = receivedOf<SnapshotMessage>().size();
    processEventsFor(1000);
    const std::size_t count = receivedOf<SnapshotMessage>().size() - before;
    EXPECT_GE(count, 3u);
    EXPECT_LE(count, 7u);  // 不是每 50 ms 的 tick 都送
}

TEST_F(HostSessionTest, U11_LinesClearedSentToJoiner) {
    startMatch();
    for (int x = 0; x < 5; ++x) {
        joiner->receive(RequestMessage{static_cast<std::uint32_t>(x), PlaceAction{PlayerId::White, {x, 2}}});
    }
    ASSERT_EQ(receivedOf<LinesClearedMessage>().size(), 1u);
    const auto lines = receivedOf<LinesClearedMessage>()[0].lines;
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0].owner, PlayerId::White);
    EXPECT_EQ(lines[0].stones.size(), 5u);
    EXPECT_EQ(lastSnapshot()->scores[1], 5);
}

TEST_F(HostSessionTest, N4_StatusChangeInTickIsSentImmediately) {
    session->selectSkill(PlayerId::Black, SkillId::Dominate);
    session->confirmSkill(PlayerId::Black);
    joiner->receive(SelectSkillMessage{SkillId::Destroy});
    joiner->receive(ConfirmSkillMessage{});
    // 倒數為 0：第一次 tick 就進入對局，不必等定時快照
    ASSERT_TRUE(waitUntil([&] { return lastSnapshot() && lastSnapshot()->status == GameStatus::Running; }, 150));
}

// ---- 連線結束（原本要靠 NetworkManager 的測試後門製造） ----

TEST_F(HostSessionTest, N6_W5_ConnectionLossAbortsMatch) {
    startMatch();
    joiner->loseConnection();
    EXPECT_EQ(status(), GameStatus::Aborted);  // W5：不計勝負
    EXPECT_EQ(connectionLostCount, 1);
    EXPECT_EQ(opponentLeftCount, 0);
}

TEST_F(HostSessionTest, N8_OpponentLeftIsNotConnectionLoss) {
    startMatch();
    joiner->opponentLeaves();
    EXPECT_EQ(status(), GameStatus::Aborted);
    EXPECT_EQ(opponentLeftCount, 1);
    EXPECT_EQ(connectionLostCount, 0);
}

TEST_F(HostSessionTest, N8_LeaveSendsLeaveAndAborts) {
    startMatch();
    session->leave();
    EXPECT_TRUE(joiner->leaveSent);
    EXPECT_EQ(status(), GameStatus::Aborted);
    EXPECT_EQ(opponentLeftCount + connectionLostCount, 0);  // 自己離開，不顯示對手離開或斷線
}
