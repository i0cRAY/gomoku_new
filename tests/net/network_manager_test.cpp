#include <gtest/gtest.h>

#include <QTcpServer>
#include <QTcpSocket>

#include <memory>
#include <optional>
#include <vector>

#include "../qt_wait.h"
#include "net/network_manager.h"

namespace {

// 縮短心跳與逾時，讓測試跑得快
NetConfig fastConfig() {
    NetConfig c;
    c.heartbeatInterval = 100;
    c.timeout = 500;
    c.timeoutCheckInterval = 20;
    c.leaveGracePeriod = 300;
    return c;
}

// 記錄一個 NetworkManager 發出的所有 signal
struct Recorder {
    explicit Recorder(NetworkManager& net) {
        QObject::connect(&net, &NetworkManager::connected, [this](MatchConfig c, PlayerId color) {
            config = c;
            this->color = color;
        });
        QObject::connect(&net, &NetworkManager::versionMismatch, [this](int v) { mismatch = v; });
        QObject::connect(&net, &NetworkManager::messageReceived, [this](const Message& m) { messages.push_back(m); });
        QObject::connect(&net, &NetworkManager::opponentLeft, [this] { ++leftCount; });
        QObject::connect(&net, &NetworkManager::disconnected, [this] { ++disconnectedCount; });
    }

    std::optional<MatchConfig> config;
    std::optional<PlayerId> color;
    std::optional<int> mismatch;
    std::vector<Message> messages;
    int leftCount = 0;
    int disconnectedCount = 0;
};

class NetworkManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        match.regenInterval = 3500;
        match.mode = MatchMode::ScoreTarget;
        match.targetScore = 30;
        ASSERT_TRUE(host.host(match, 0));
    }

    void connectJoiner() {
        joiner.join(QHostAddress::LocalHost, host.serverPort());
        ASSERT_TRUE(waitUntil([&] { return hostLog.color && joinerLog.color; }));
    }

    MatchConfig match;
    NetworkManager host{fastConfig()};
    NetworkManager joiner{fastConfig()};
    Recorder hostLog{host};
    Recorder joinerLog{joiner};
};

// 用一般 socket 假裝成加入方，送出 hello 後就不再說話
std::unique_ptr<QTcpSocket> rawJoin(quint16 port, int version) {
    auto socket = std::make_unique<QTcpSocket>();
    socket->connectToHost(QHostAddress::LocalHost, port);
    EXPECT_TRUE(waitUntil([&] { return socket->state() == QAbstractSocket::ConnectedState; }));
    socket->write(encodeMessage(HelloMessage{version}));
    return socket;
}

// 用一般 server 假裝成主機：接受連線、讀掉 hello、回 welcome，之後不再說話（不送 ping）
struct RawHost {
    RawHost() { EXPECT_TRUE(server.listen(QHostAddress::LocalHost, 0)); }

    // joiner 已經呼叫 join(..., port()) 之後才呼叫；回傳時 joiner 已收到 welcome
    void acceptAndWelcome(const Recorder& joinerLog) {
        ASSERT_TRUE(waitUntil([&] { return server.hasPendingConnections(); }));
        peer = server.nextPendingConnection();
        ASSERT_TRUE(waitUntil([&] { return peer->canReadLine(); }));
        peer->readLine();  // hello
        peer->write(encodeMessage(WelcomeMessage{kProtocolVersion, MatchConfig{}, PlayerId::White}));
        ASSERT_TRUE(waitUntil([&] { return joinerLog.color.has_value(); }));
    }

    quint16 port() const { return server.serverPort(); }

    QTcpServer server;
    QTcpSocket* peer = nullptr;
};

}  // namespace

TEST(NetConfigTest, N1_N4_N6_DefaultValues) {
    EXPECT_EQ(kDefaultPort, 50505);
    const NetConfig c;
    EXPECT_EQ(c.heartbeatInterval, 1000);
    EXPECT_EQ(c.timeout, 5000);
    EXPECT_EQ(c.snapshotInterval, 200);
}

TEST_F(NetworkManagerTest, N7_JoinerReceivesHostConfig) {
    connectJoiner();
    EXPECT_EQ(*hostLog.color, PlayerId::Black);
    EXPECT_EQ(*joinerLog.color, PlayerId::White);
    EXPECT_EQ(joinerLog.config->regenInterval, 3500);
    EXPECT_EQ(joinerLog.config->mode, MatchMode::ScoreTarget);
    EXPECT_EQ(joinerLog.config->targetScore, 30);
    EXPECT_TRUE(host.isConnected());
    EXPECT_TRUE(joiner.isConnected());
}

TEST_F(NetworkManagerTest, N1_OnlyOneOpponent) {
    connectJoiner();
    NetworkManager third{fastConfig()};
    Recorder thirdLog{third};
    third.join(QHostAddress::LocalHost, host.serverPort());
    EXPECT_TRUE(waitUntil([&] { return thirdLog.disconnectedCount > 0; }));
    EXPECT_FALSE(thirdLog.color.has_value());
    EXPECT_TRUE(host.isConnected());
    EXPECT_EQ(hostLog.disconnectedCount, 0);
}

TEST_F(NetworkManagerTest, N1_SecondConnectionBeforeHandshakeIsClosed) {
    auto first = std::make_unique<QTcpSocket>();
    first->connectToHost(QHostAddress::LocalHost, host.serverPort());
    ASSERT_TRUE(waitUntil([&] { return first->state() == QAbstractSocket::ConnectedState; }));
    processEventsFor(50);
    QTcpSocket second;
    second.connectToHost(QHostAddress::LocalHost, host.serverPort());
    EXPECT_TRUE(waitUntil([&] { return second.state() == QAbstractSocket::UnconnectedState; }));
}

TEST_F(NetworkManagerTest, N5_HostRejectsDifferentVersion) {
    auto socket = rawJoin(host.serverPort(), kProtocolVersion + 1);
    // 主機回 welcome 告知自己的版本，然後關閉連線
    ASSERT_TRUE(waitUntil([&] { return socket->canReadLine(); }));
    const auto reply = decodeMessage(socket->readLine());
    ASSERT_TRUE(reply && std::holds_alternative<WelcomeMessage>(*reply));
    EXPECT_EQ(std::get<WelcomeMessage>(*reply).version, kProtocolVersion);
    EXPECT_TRUE(waitUntil([&] { return socket->state() == QAbstractSocket::UnconnectedState; }));
    EXPECT_FALSE(hostLog.color.has_value());
    EXPECT_FALSE(host.isConnected());

    // 版本相同的加入方之後還是可以連進來
    connectJoiner();
}

TEST(NetworkManagerJoinTest, N5_JoinerReportsVersionMismatch) {
    QTcpServer fakeHost;
    ASSERT_TRUE(fakeHost.listen(QHostAddress::LocalHost, 0));
    NetworkManager joiner{fastConfig()};
    Recorder log{joiner};
    joiner.join(QHostAddress::LocalHost, fakeHost.serverPort());
    ASSERT_TRUE(waitUntil([&] { return fakeHost.hasPendingConnections(); }));
    QTcpSocket* peer = fakeHost.nextPendingConnection();
    ASSERT_TRUE(waitUntil([&] { return peer->canReadLine(); }));
    const auto hello = decodeMessage(peer->readLine());
    ASSERT_TRUE(hello && std::holds_alternative<HelloMessage>(*hello));
    EXPECT_EQ(std::get<HelloMessage>(*hello).version, kProtocolVersion);

    peer->write(encodeMessage(WelcomeMessage{kProtocolVersion + 1, MatchConfig{}, PlayerId::White}));
    ASSERT_TRUE(waitUntil([&] { return log.mismatch.has_value(); }));
    EXPECT_EQ(*log.mismatch, kProtocolVersion + 1);
    EXPECT_FALSE(log.color.has_value());
    EXPECT_FALSE(joiner.isConnected());
    processEventsFor(100);
    EXPECT_EQ(log.disconnectedCount, 0);  // 版本不同只顯示版本提示
}

TEST(NetworkManagerJoinTest, N6_JoinerReportsUnreachableHost) {
    QTcpServer probe;
    ASSERT_TRUE(probe.listen(QHostAddress::LocalHost, 0));
    const quint16 port = probe.serverPort();
    probe.close();  // 沒有人在聽的埠
    NetworkManager joiner{fastConfig()};
    Recorder log{joiner};
    joiner.join(QHostAddress::LocalHost, port);
    EXPECT_TRUE(waitUntil([&] { return log.disconnectedCount == 1; }));
}

TEST_F(NetworkManagerTest, N4_MessagesFlowBothWays) {
    connectJoiner();
    joiner.send(SelectSkillMessage{SkillId::Destroy});
    host.send(OpponentReadyMessage{});
    ASSERT_TRUE(waitUntil([&] { return hostLog.messages.size() == 1 && joinerLog.messages.size() == 1; }));
    ASSERT_TRUE(std::holds_alternative<SelectSkillMessage>(hostLog.messages[0]));
    EXPECT_EQ(std::get<SelectSkillMessage>(hostLog.messages[0]).skill, SkillId::Destroy);
    EXPECT_TRUE(std::holds_alternative<OpponentReadyMessage>(joinerLog.messages[0]));
}

TEST_F(NetworkManagerTest, N6_HeartbeatKeepsConnectionAlive) {
    connectJoiner();
    processEventsFor(3 * fastConfig().timeout);  // 沒有遊戲訊息，只有心跳
    EXPECT_TRUE(host.isConnected());
    EXPECT_TRUE(joiner.isConnected());
    EXPECT_EQ(hostLog.disconnectedCount, 0);
    EXPECT_EQ(joinerLog.disconnectedCount, 0);
    EXPECT_TRUE(hostLog.messages.empty());  // ping 不會往上傳
}

TEST_F(NetworkManagerTest, N6_SilentPeerTimesOut) {
    auto socket = rawJoin(host.serverPort(), kProtocolVersion);
    ASSERT_TRUE(waitUntil([&] { return hostLog.color.has_value(); }));
    QElapsedTimer timer;
    timer.start();
    ASSERT_TRUE(waitUntil([&] { return hostLog.disconnectedCount == 1; }, 3000));
    EXPECT_GE(timer.elapsed(), fastConfig().timeout - 100);
    EXPECT_FALSE(host.isConnected());
}

// N6：對方的 socket 真的被關掉（不經 leave），主機要發出 disconnected，不是 opponentLeft
TEST_F(NetworkManagerTest, N6_HostDetectsJoinerSocketLoss) {
    auto socket = rawJoin(host.serverPort(), kProtocolVersion);
    ASSERT_TRUE(waitUntil([&] { return hostLog.color.has_value(); }));
    socket->abort();
    EXPECT_TRUE(waitUntil([&] { return hostLog.disconnectedCount == 1; }));
    EXPECT_EQ(hostLog.leftCount, 0);
    EXPECT_FALSE(host.isConnected());
}

TEST(NetworkManagerJoinTest, N6_JoinerDetectsHostSocketLoss) {
    RawHost fakeHost;
    NetworkManager joiner{fastConfig()};
    Recorder log{joiner};
    joiner.join(QHostAddress::LocalHost, fakeHost.port());
    fakeHost.acceptAndWelcome(log);
    fakeHost.peer->abort();
    EXPECT_TRUE(waitUntil([&] { return log.disconnectedCount == 1; }));
    EXPECT_EQ(log.leftCount, 0);
    EXPECT_FALSE(joiner.isConnected());
}

// N6：主機的程式卡住（連線還在，但什麼都不送，連 ping 也沒有），加入方等到逾時才判定斷線
TEST(NetworkManagerJoinTest, N6_SilentHostTimesOut) {
    RawHost fakeHost;
    NetworkManager joiner{fastConfig()};
    Recorder log{joiner};
    joiner.join(QHostAddress::LocalHost, fakeHost.port());
    fakeHost.acceptAndWelcome(log);
    QElapsedTimer timer;
    timer.start();
    ASSERT_TRUE(waitUntil([&] { return log.disconnectedCount == 1; }, 3000));
    EXPECT_GE(timer.elapsed(), fastConfig().timeout - 100);
    EXPECT_FALSE(joiner.isConnected());
}

// design §4.9：Transport 的 callback 和對應的 signal 一起發生
TEST_F(NetworkManagerTest, N4_TransportCallbacksFollowSignals) {
    connectJoiner();
    Transport& transport = host;
    std::vector<Message> messages;
    int left = 0;
    transport.onMessage = [&](const Message& m) { messages.push_back(m); };
    transport.onOpponentLeft = [&] { ++left; };
    joiner.send(SelectSkillMessage{SkillId::Dominate});
    ASSERT_TRUE(waitUntil([&] { return messages.size() == 1; }));
    EXPECT_TRUE(std::holds_alternative<SelectSkillMessage>(messages[0]));
    joiner.sendLeave();
    EXPECT_TRUE(waitUntil([&] { return left == 1; }));
}

TEST_F(NetworkManagerTest, N6_TransportDisconnectCallback) {
    auto socket = rawJoin(host.serverPort(), kProtocolVersion);
    ASSERT_TRUE(waitUntil([&] { return hostLog.color.has_value(); }));
    int lost = 0;
    host.onDisconnected = [&] { ++lost; };
    socket->abort();
    EXPECT_TRUE(waitUntil([&] { return lost == 1; }));
    EXPECT_EQ(hostLog.disconnectedCount, 1);
}

TEST_F(NetworkManagerTest, N8_LeaveIsNotDisconnect) {
    connectJoiner();
    joiner.send(SelectSkillMessage{SkillId::Dominate});
    joiner.sendLeave();
    EXPECT_FALSE(joiner.isConnected());
    ASSERT_TRUE(waitUntil([&] { return hostLog.leftCount == 1; }));
    EXPECT_EQ(hostLog.messages.size(), 1u);  // leave 前送的訊息照樣收到
    processEventsFor(2 * fastConfig().timeout);
    EXPECT_EQ(hostLog.disconnectedCount, 0);
    EXPECT_EQ(joinerLog.disconnectedCount, 0);
    EXPECT_EQ(joinerLog.leftCount, 0);
}

TEST_F(NetworkManagerTest, N4_MalformedLineIsIgnored) {
    auto socket = rawJoin(host.serverPort(), kProtocolVersion);
    ASSERT_TRUE(waitUntil([&] { return hostLog.color.has_value(); }));
    socket->write("{not json\n");
    socket->write("{\"type\":\"unknown\"}\n");
    socket->write(encodeMessage(ConfirmSkillMessage{}));
    ASSERT_TRUE(waitUntil([&] { return hostLog.messages.size() == 1; }));
    EXPECT_TRUE(std::holds_alternative<ConfirmSkillMessage>(hostLog.messages[0]));
    EXPECT_TRUE(host.isConnected());
}
