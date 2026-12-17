#pragma once

#include <QObject>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "app/game_session.h"
#include "core/clock.h"
#include "core/config.h"
#include "net/network_manager.h"

// 交給 UI 的一局（design §4.11）
struct SessionSetup {
    std::unique_ptr<GameSession> session;
    MatchConfig config;                  // 加入方是主機的設定（N7）
    std::vector<PlayerId> localPlayers;  // M3 兩方；其他模式只有自己
    std::optional<PlayerId> aiPlayer;    // M1 才有值
    bool networked = false;              // M2
};

// 組裝層（design §2.1、§4.11）：建立 Local／Host／Remote Session，注入 Transport、時鐘與 AI seed。
// 區網握手期間的 NetworkManager 由這裡持有，UI 只拿到 GameSession。
class SessionFactory : public QObject {
    Q_OBJECT
public:
    using SeedSource = std::function<std::uint32_t()>;
    using ReadyHandler = std::function<void(SessionSetup)>;

    // clock：所有 Session 的時間來源，必須比 Factory 交出的 Session 活得久
    SessionFactory(Clock& clock, SeedSource nextSeed, NetConfig netConfig = {}, quint16 port = kDefaultPort,
                   QObject* parent = nullptr);
    ~SessionFactory() override;

    void setReadyHandler(ReadyHandler);      // UI 收下 Session、接好 signal
    void startLocalDev(const MatchConfig&);  // M3：馬上呼叫 handler
    void startVsAI(const MatchConfig&);      // M1：先呼叫 handler，回來後才 attachAI(White, nextSeed())
    bool startHost(const MatchConfig&);      // M2、N1：埠被占用時回傳 false；握手完成時呼叫 handler
    bool startJoin(const QString& address);  // M2、N1：IP 格式錯誤時回傳 false
    void cancelPending();                    // 取消開房或連線中的等待
    bool isPending() const { return pendingNetwork != nullptr; }
    quint16 hostPort() const;                // 等待畫面要顯示的埠（實際在聽的埠）
    quint16 port() const { return listenPort; }  // 設定的埠：開房失敗時顯示
    static QString localAddresses();         // 開房時顯示的本機 IPv4 位址

signals:
    void versionMismatch(int hostVersion);  // N5
    void connectFailed();                   // 加入時連不上主機

private:
    void deliver(SessionSetup);
    std::unique_ptr<NetworkManager> takePending();

    Clock& clock;
    SeedSource nextSeed;
    NetConfig netConfig;
    quint16 listenPort;
    ReadyHandler onReady;
    MatchConfig hostConfig;                          // 開房時的設定
    std::unique_ptr<NetworkManager> pendingNetwork;  // 開房或加入後、握手完成前
};
