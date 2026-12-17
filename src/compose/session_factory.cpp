#include "compose/session_factory.h"

#include <QHostAddress>
#include <QNetworkInterface>
#include <QStringList>

#include "app/host_session.h"
#include "app/local_session.h"
#include "app/remote_session.h"

SessionFactory::SessionFactory(Clock& clock, SeedSource nextSeed, NetConfig netConfig, quint16 port, QObject* parent)
    : QObject(parent), clock(clock), nextSeed(std::move(nextSeed)), netConfig(netConfig), listenPort(port) {}

SessionFactory::~SessionFactory() {
    cancelPending();
}

void SessionFactory::setReadyHandler(ReadyHandler handler) {
    onReady = std::move(handler);
}

void SessionFactory::deliver(SessionSetup setup) {
    if (onReady) {
        onReady(std::move(setup));
    }
}

void SessionFactory::startLocalDev(const MatchConfig& config) {
    SessionSetup setup;
    setup.session = std::make_unique<LocalSession>(config, PlayerId::Black, clock);
    setup.config = config;
    setup.localPlayers = {PlayerId::Black, PlayerId::White};  // M3：兩方都在本機
    deliver(std::move(setup));
}

void SessionFactory::startVsAI(const MatchConfig& config) {
    constexpr PlayerId kHuman = PlayerId::Black;
    constexpr PlayerId kAI = PlayerId::White;
    auto session = std::make_unique<LocalSession>(config, kHuman, clock);
    LocalSession* local = session.get();  // handler 收下後由 UI 持有，attachAI 在同一個呼叫裡完成
    SessionSetup setup;
    setup.session = std::move(session);
    setup.config = config;
    setup.localPlayers = {kHuman};
    setup.aiPlayer = kAI;
    deliver(std::move(setup));
    // AI 在 attachAI 裡同步確定技能，UI 必須先接好 opponentReady
    local->attachAI(kAI, nextSeed());
}

bool SessionFactory::startHost(const MatchConfig& config) {
    cancelPending();
    hostConfig = config;
    hostConfig.showAiInfo = false;  // M1a 只用在人機對戰
    auto network = std::make_unique<NetworkManager>(netConfig);
    if (!network->host(hostConfig, listenPort)) {
        return false;
    }
    connect(network.get(), &NetworkManager::connected, this, [this] {
        auto ready = takePending();
        const TimeMs snapshotInterval = ready->netConfig().snapshotInterval;  // N4
        SessionSetup setup;
        setup.session = std::make_unique<HostSession>(hostConfig, std::move(ready), snapshotInterval, clock);
        setup.config = hostConfig;
        setup.localPlayers = {HostSession::kHostColor};
        setup.networked = true;
        deliver(std::move(setup));
    });
    pendingNetwork = std::move(network);
    return true;
}

bool SessionFactory::startJoin(const QString& text) {
    QHostAddress address;
    if (!address.setAddress(text)) {
        return false;
    }
    cancelPending();
    auto network = std::make_unique<NetworkManager>(netConfig);
    connect(network.get(), &NetworkManager::connected, this, [this](MatchConfig config, PlayerId color) {
        auto ready = takePending();
        SessionSetup setup;
        setup.session = std::make_unique<RemoteSession>(config, color, std::move(ready), clock);
        setup.config = config;  // N7：設定由主機決定
        setup.localPlayers = {color};
        setup.networked = true;
        deliver(std::move(setup));
    });
    connect(network.get(), &NetworkManager::versionMismatch, this, [this](int hostVersion) {
        cancelPending();
        emit versionMismatch(hostVersion);  // N5
    });
    connect(network.get(), &NetworkManager::disconnected, this, [this] {
        cancelPending();
        emit connectFailed();
    });
    pendingNetwork = std::move(network);
    pendingNetwork->join(address, listenPort);
    return true;
}

// 握手完成：交給 Session 之前，斷開 Factory 自己接的 signal
std::unique_ptr<NetworkManager> SessionFactory::takePending() {
    auto ready = std::move(pendingNetwork);
    ready->disconnect(this);
    return ready;
}

// 可能由 NetworkManager 的 signal 呼叫，不能馬上刪除它，所以用 deleteLater
void SessionFactory::cancelPending() {
    if (!pendingNetwork) {
        return;
    }
    pendingNetwork->disconnect(this);
    pendingNetwork->close();
    pendingNetwork.release()->deleteLater();
}

quint16 SessionFactory::hostPort() const {
    return pendingNetwork ? pendingNetwork->serverPort() : 0;
}

QString SessionFactory::localAddresses() {
    QStringList result;
    for (const QHostAddress& address : QNetworkInterface::allAddresses()) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback()) {
            result << address.toString();
        }
    }
    return result.isEmpty() ? QStringLiteral("127.0.0.1") : result.join(QStringLiteral("、"));
}
