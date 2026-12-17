#include <gtest/gtest.h>

#include <QTcpServer>
#include <QTcpSocket>

#include <memory>
#include <optional>
#include <vector>

#include "../app/manual_clock.h"
#include "../qt_wait.h"
#include "app/local_session.h"
#include "compose/session_factory.h"
#include "net/protocol.h"

namespace {

NetConfig fastNetConfig() {
    NetConfig c;
    c.heartbeatInterval = 100;
    c.timeout = 1000;
    c.timeoutCheckInterval = 20;
    c.leaveGracePeriod = 300;
    return c;
}

// 固定的 seed，並記錄被取了幾次
struct SeedRecorder {
    std::uint32_t seed = 42;
    int calls = 0;
    SessionFactory::SeedSource source() {
        return [this] {
            ++calls;
            return seed;
        };
    }
};

// 收下 Factory 交出的 Session
struct Receiver {
    explicit Receiver(SessionFactory& factory) {
        factory.setReadyHandler([this](SessionSetup s) {
            ++count;
            setup = std::move(s);
            if (onReady) onReady(*setup->session);
        });
    }
    int count = 0;
    std::optional<SessionSetup> setup;
    std::function<void(GameSession&)> onReady;
};

std::vector<Cell> cellsOf(const Board& board) {
    std::vector<Cell> cells;
    for (int y = 0; y < Board::kSize; ++y) {
        for (int x = 0; x < Board::kSize; ++x) {
            cells.push_back(board.at({x, y}));
        }
    }
    return cells;
}

int countStones(const Board& board, Cell cell) {
    int n = 0;
    for (Cell c : cellsOf(board)) n += c == cell ? 1 : 0;
    return n;
}

}  // namespace

// ---- 本機（M3、M1） ----

TEST(SessionFactoryTest, M3_LocalDevControlsBothPlayers) {
    ManualClock clock;
    SeedRecorder seeds;
    SessionFactory factory{clock, seeds.source()};
    Receiver receiver{factory};
    MatchConfig config;
    config.targetScore = 7;
    factory.startLocalDev(config);
    ASSERT_EQ(receiver.count, 1);
    const SessionSetup& s = *receiver.setup;
    ASSERT_NE(s.session, nullptr);
    EXPECT_EQ(s.localPlayers, (std::vector<PlayerId>{PlayerId::Black, PlayerId::White}));
    EXPECT_FALSE(s.aiPlayer.has_value());
    EXPECT_FALSE(s.networked);
    EXPECT_EQ(s.config.targetScore, 7);
    EXPECT_EQ(s.session->viewFor(PlayerId::Black).status, GameStatus::SkillSelect);
    EXPECT_EQ(seeds.calls, 0);
    EXPECT_FALSE(factory.isPending());
}

TEST(SessionFactoryTest, M1_AIConfirmsAfterUiConnected) {
    ManualClock clock;
    SeedRecorder seeds;
    SessionFactory factory{clock, seeds.source()};
    Receiver receiver{factory};
    int opponentReady = 0;
    receiver.onReady = [&](GameSession& s) {
        QObject::connect(&s, &GameSession::opponentReady, [&] { ++opponentReady; });
    };
    factory.startVsAI(MatchConfig{});
    ASSERT_EQ(receiver.count, 1);
    EXPECT_EQ(opponentReady, 1);  // AI 確定技能時 UI 已經接好 signal
    const SessionSetup& s = *receiver.setup;
    EXPECT_EQ(s.localPlayers, (std::vector<PlayerId>{PlayerId::Black}));
    EXPECT_EQ(s.aiPlayer, PlayerId::White);
    EXPECT_FALSE(s.networked);
}

TEST(SessionFactoryTest, M1_SeedFromSource) {
    MatchConfig config;
    SeedRecorder seeds;
    seeds.seed = 12345;

    ManualClock clock;
    SessionFactory factory{clock, seeds.source()};
    Receiver receiver{factory};
    factory.startVsAI(config);
    EXPECT_EQ(seeds.calls, 1);
    GameSession& viaFactory = *receiver.setup->session;

    // 對照組：直接用同一個 seed 接上 AI
    ManualClock refClock;
    LocalSession reference{config, PlayerId::Black, refClock};
    reference.attachAI(PlayerId::White, seeds.seed);

    for (GameSession* s : {&viaFactory, static_cast<GameSession*>(&reference)}) {
        s->selectSkill(PlayerId::Black, SkillId::Dominate);
        s->confirmSkill(PlayerId::Black);
    }
    clock.advance(config.countdown);
    refClock.advance(config.countdown);
    const Action center = PlaceAction{PlayerId::Black, Pos{7, 7}};  // 給 AI 一個要回應的局面
    viaFactory.request(center);
    reference.request(center);
    // 每秒比對一次：AI 連成五會被消除計分，所以只要求中途出現過白子
    constexpr int kSeconds = 10;
    bool aiPlaced = false;
    for (int i = 0; i < kSeconds; ++i) {
        clock.advance(1000);
        refClock.advance(1000);
        const PlayerView view = viaFactory.viewFor(PlayerId::Black);
        const PlayerView expected = reference.viewFor(PlayerId::Black);
        ASSERT_EQ(cellsOf(view.board), cellsOf(expected.board)) << "第 " << i + 1 << " 秒";
        aiPlaced = aiPlaced || countStones(view.board, Cell::White) > 0;
    }
    EXPECT_TRUE(aiPlaced);  // AI 真的在下
    EXPECT_EQ(seeds.calls, 1);
}

// ---- 區網（M2、N1、N5、N7） ----

TEST(SessionFactoryTest, N1_HostAndJoinHandshake) {
    ManualClock clock;
    SeedRecorder seeds;
    SessionFactory host{clock, seeds.source(), fastNetConfig(), 0};
    Receiver hostReceiver{host};
    MatchConfig config;
    config.mode = MatchMode::ScoreTarget;
    config.targetScore = 33;
    config.showAiInfo = true;
    ASSERT_TRUE(host.startHost(config));
    EXPECT_TRUE(host.isPending());
    ASSERT_NE(host.hostPort(), 0);

    SessionFactory joiner{clock, seeds.source(), fastNetConfig(), host.hostPort()};
    Receiver joinReceiver{joiner};
    ASSERT_TRUE(joiner.startJoin(QStringLiteral("127.0.0.1")));
    EXPECT_TRUE(joiner.isPending());
    ASSERT_TRUE(waitUntil([&] { return hostReceiver.count == 1 && joinReceiver.count == 1; }));

    const SessionSetup& h = *hostReceiver.setup;
    EXPECT_EQ(h.localPlayers, (std::vector<PlayerId>{PlayerId::Black}));
    EXPECT_TRUE(h.networked);
    EXPECT_FALSE(h.aiPlayer.has_value());
    EXPECT_FALSE(h.config.showAiInfo);  // M1a 只用在人機對戰

    const SessionSetup& j = *joinReceiver.setup;
    EXPECT_EQ(j.localPlayers, (std::vector<PlayerId>{PlayerId::White}));
    EXPECT_TRUE(j.networked);
    EXPECT_EQ(j.config.mode, MatchMode::ScoreTarget);  // N7：設定由主機決定
    EXPECT_EQ(j.config.targetScore, 33);
    EXPECT_FALSE(host.isPending());
    EXPECT_FALSE(joiner.isPending());
    EXPECT_EQ(seeds.calls, 0);

    // 交出的 Session 真的連在一起
    int opponentReady = 0;
    QObject::connect(j.session.get(), &GameSession::opponentReady, [&] { ++opponentReady; });
    h.session->selectSkill(PlayerId::Black, SkillId::Dominate);
    h.session->confirmSkill(PlayerId::Black);
    EXPECT_TRUE(waitUntil([&] { return opponentReady == 1; }));
}

TEST(SessionFactoryTest, N1_HostPortInUse) {
    ManualClock clock;
    SeedRecorder seeds;
    SessionFactory first{clock, seeds.source(), fastNetConfig(), 0};
    ASSERT_TRUE(first.startHost(MatchConfig{}));
    SessionFactory second{clock, seeds.source(), fastNetConfig(), first.hostPort()};
    EXPECT_FALSE(second.startHost(MatchConfig{}));
    EXPECT_FALSE(second.isPending());
}

TEST(SessionFactoryTest, N1_JoinInvalidAddress) {
    ManualClock clock;
    SeedRecorder seeds;
    SessionFactory factory{clock, seeds.source(), fastNetConfig()};
    EXPECT_FALSE(factory.startJoin(QStringLiteral("not an ip")));
    EXPECT_FALSE(factory.startJoin(QStringLiteral("300.1.1.1")));
    EXPECT_FALSE(factory.isPending());
}

TEST(SessionFactoryTest, N1_JoinUnreachableEmitsConnectFailed) {
    QTcpServer probe;
    ASSERT_TRUE(probe.listen(QHostAddress::LocalHost, 0));
    const quint16 port = probe.serverPort();
    probe.close();  // 沒有人在聽的埠

    ManualClock clock;
    SeedRecorder seeds;
    SessionFactory factory{clock, seeds.source(), fastNetConfig(), port};
    Receiver receiver{factory};
    int failed = 0;
    QObject::connect(&factory, &SessionFactory::connectFailed, [&] { ++failed; });
    ASSERT_TRUE(factory.startJoin(QStringLiteral("127.0.0.1")));
    ASSERT_TRUE(waitUntil([&] { return failed == 1; }));
    EXPECT_FALSE(factory.isPending());
    EXPECT_EQ(receiver.count, 0);
}

TEST(SessionFactoryTest, N1_CancelPendingNoSession) {
    ManualClock clock;
    SeedRecorder seeds;
    SessionFactory host{clock, seeds.source(), fastNetConfig(), 0};
    Receiver hostReceiver{host};
    ASSERT_TRUE(host.startHost(MatchConfig{}));
    const quint16 port = host.hostPort();
    host.cancelPending();
    EXPECT_FALSE(host.isPending());

    SessionFactory joiner{clock, seeds.source(), fastNetConfig(), port};
    Receiver joinReceiver{joiner};
    int failed = 0;
    QObject::connect(&joiner, &SessionFactory::connectFailed, [&] { ++failed; });
    ASSERT_TRUE(joiner.startJoin(QStringLiteral("127.0.0.1")));
    ASSERT_TRUE(waitUntil([&] { return failed == 1; }));
    processEventsFor(100);
    EXPECT_EQ(hostReceiver.count, 0);
    EXPECT_EQ(joinReceiver.count, 0);
}

TEST(SessionFactoryTest, N5_JoinVersionMismatch) {
    QTcpServer fakeHost;
    ASSERT_TRUE(fakeHost.listen(QHostAddress::LocalHost, 0));

    ManualClock clock;
    SeedRecorder seeds;
    SessionFactory factory{clock, seeds.source(), fastNetConfig(), fakeHost.serverPort()};
    Receiver receiver{factory};
    std::optional<int> mismatch;
    int failed = 0;
    QObject::connect(&factory, &SessionFactory::versionMismatch, [&](int v) { mismatch = v; });
    QObject::connect(&factory, &SessionFactory::connectFailed, [&] { ++failed; });
    ASSERT_TRUE(factory.startJoin(QStringLiteral("127.0.0.1")));

    ASSERT_TRUE(waitUntil([&] { return fakeHost.hasPendingConnections(); }));
    QTcpSocket* peer = fakeHost.nextPendingConnection();
    ASSERT_TRUE(waitUntil([&] { return peer->canReadLine(); }));
    peer->readLine();  // hello
    peer->write(encodeMessage(WelcomeMessage{kProtocolVersion + 1, MatchConfig{}, PlayerId::White}));

    ASSERT_TRUE(waitUntil([&] { return mismatch.has_value(); }));
    EXPECT_EQ(*mismatch, kProtocolVersion + 1);
    EXPECT_FALSE(factory.isPending());
    processEventsFor(100);
    EXPECT_EQ(failed, 0);
    EXPECT_EQ(receiver.count, 0);
}
