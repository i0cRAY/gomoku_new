#include "ui/main_window.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QStatusBar>
#include <QShortcut>
#include <QVBoxLayout>

#include <algorithm>

#include "core/messages.h"
#include "ui/board_overlay.h"
#include "ui/board_picture.h"
#include "ui/hud_model.h"
#include "ui/menu_model.h"
#include "ui/style.h"

namespace {

constexpr int kMenuPanelWidth = 380;
constexpr int kMenuPanelMargin = 48;
constexpr int kMenuSpacing = 12;
constexpr int kMenuSectionSpacing = 24;
constexpr int kMenuInputWidth = 92;
constexpr int kCancelButtonWidth = 160;
constexpr int kPanelWidth = 280;
constexpr int kPanelMargin = 20;
constexpr int kPanelSpacing = 16;
constexpr int kStatusMessageMs = 3000;

QString toQString(const std::string& s) {
    return QString::fromStdString(s);
}

// 動態屬性，樣式見 ui/style.cpp
template <typename Widget>
Widget* styled(Widget* widget, const char* property, const char* value) {
    widget->setProperty(property, value);
    return widget;
}

// Qt 內建的按鈕文字會跟著系統語言變，對話框一律自己給中文
void warn(QWidget* parent, const QString& title, const QString& text) {
    QMessageBox box(QMessageBox::Warning, title, text, QMessageBox::Ok, parent);
    box.button(QMessageBox::Ok)->setText(QStringLiteral("確定"));
    box.exec();
}

bool confirm(QWidget* parent, const QString& title, const QString& text) {
    QMessageBox box(QMessageBox::Question, title, text, QMessageBox::Yes | QMessageBox::No, parent);
    box.button(QMessageBox::Yes)->setText(QStringLiteral("確定"));
    box.button(QMessageBox::No)->setText(QStringLiteral("取消"));
    return box.exec() == QMessageBox::Yes;
}

}  // namespace

MainWindow::MainWindow(SessionFactory& factory, QWidget* parent)
    : QMainWindow(parent), factory(factory), pages(new QStackedWidget), skillPage(new SkillSelectView(config.skill)) {
    setStyleSheet(style::appSheet());
    menuPage = buildMenuPage();
    gamePage = buildGamePage();
    waitPage = buildWaitPage();
    pages->addWidget(menuPage);
    pages->addWidget(skillPage);
    pages->addWidget(gamePage);
    pages->addWidget(waitPage);
    setCentralWidget(pages);
    setWindowTitle(QStringLiteral("即時五子棋"));

    connect(skillPage, &SkillSelectView::skillSelected, this, [this](PlayerId p, SkillId s) {
        if (session) {
            session->selectSkill(p, s);
        }
    });
    connect(skillPage, &SkillSelectView::skillConfirmed, this, [this](PlayerId p, SkillId s) {
        lastConfirmed[p] = s;
        if (session) {
            session->confirmSkill(p);
        }
    });
    connect(skillPage, &SkillSelectView::backToMenuRequested, this, &MainWindow::backToMenu);  // G4b

    auto* escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escape, &QShortcut::activated, this, &MainWindow::cancelTargeting);  // U3

    factory.setReadyHandler([this](SessionSetup setup) { startSession(std::move(setup)); });
    connect(&factory, &SessionFactory::versionMismatch, this, [this](int hostVersion) {
        pages->setCurrentWidget(menuPage);
        warn(this, QStringLiteral("加入"),
             QStringLiteral("協定版本不同（主機 %1，本機 %2），無法連線。").arg(hostVersion).arg(kProtocolVersion));  // N5
    });
    connect(&factory, &SessionFactory::connectFailed, this, [this] {
        pages->setCurrentWidget(menuPage);
        warn(this, QStringLiteral("加入"), QStringLiteral("無法連線到 %1。").arg(lastJoinAddress));
    });
}

MainWindow::~MainWindow() {
    factory.setReadyHandler(nullptr);  // Factory 比視窗活得久，不能再呼叫回來
}

QWidget* MainWindow::buildMenuPage() {
    auto* page = new QWidget;
    auto* pageLayout = new QHBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);
    pageLayout->addWidget(new MenuBoardView, 1);

    auto* panel = new QWidget;
    panel->setFixedWidth(kMenuPanelWidth);
    pageLayout->addWidget(panel);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(kMenuPanelMargin, kMenuPanelMargin, kMenuPanelMargin, kMenuSectionSpacing);
    layout->setSpacing(kMenuSpacing);
    layout->addStretch();
    layout->addWidget(styled(new QLabel(QStringLiteral("即時五子棋")), "role", "title"));
    layout->addSpacing(kMenuSectionSpacing);

    const QPalette inputColors = style::inputPalette();
    const auto setUpInput = [&](QWidget* input) {
        input->setPalette(inputColors);
        input->setFixedWidth(kMenuInputWidth);
    };

    // G1：回能間隔
    auto* intervalRow = new QHBoxLayout;
    intervalRow->addWidget(new QLabel(QStringLiteral("回能間隔")), 1);
    intervalBox = new QComboBox;
    for (TimeMs interval : regenIntervalOptions()) {
        intervalBox->addItem(toQString(regenIntervalLabel(interval)), QVariant::fromValue<qlonglong>(interval));
    }
    intervalBox->setCurrentIndex(static_cast<int>(defaultRegenIntervalIndex()));
    setUpInput(intervalBox);
    intervalRow->addWidget(intervalBox);
    layout->addLayout(intervalRow);

    // G1b：比賽模式（限時 5／3／1 分鐘，或達分自訂目標）
    auto* modeRow = new QHBoxLayout;
    modeRow->addWidget(new QLabel(QStringLiteral("比賽模式")), 1);
    modeBox = new QComboBox;
    for (MatchMode mode : {MatchMode::TimeLimit, MatchMode::ScoreTarget}) {
        modeBox->addItem(toQString(matchModeLabel(mode)), static_cast<int>(mode));
    }
    modeBox->setCurrentIndex(modeBox->findData(static_cast<int>(MatchConfig{}.mode)));
    setUpInput(modeBox);
    modeRow->addWidget(modeBox);
    timeLimitBox = new QComboBox;
    for (TimeMs limit : timeLimitOptions()) {
        timeLimitBox->addItem(toQString(timeLimitLabel(limit)), QVariant::fromValue<qlonglong>(limit));
    }
    timeLimitBox->setCurrentIndex(static_cast<int>(defaultTimeLimitIndex()));
    setUpInput(timeLimitBox);
    modeRow->addWidget(timeLimitBox);
    targetScoreBox = new QSpinBox;
    targetScoreBox->setRange(kMinTargetScore, kMaxTargetScore);
    targetScoreBox->setValue(MatchConfig{}.targetScore);
    targetScoreBox->setSuffix(QStringLiteral(" 分"));
    setUpInput(targetScoreBox);
    modeRow->addWidget(targetScoreBox);
    layout->addLayout(modeRow);
    connect(modeBox, &QComboBox::currentIndexChanged, this, &MainWindow::refreshModeWidgets);
    refreshModeWidgets();

    // M1a：只影響人機對戰的畫面
    showAiInfoBox = new QCheckBox(QStringLiteral("顯示 AI 資訊（僅人機對戰）"));
    showAiInfoBox->setChecked(MatchConfig{}.showAiInfo);
    showAiInfoBox->setPalette(inputColors);
    layout->addWidget(showAiInfoBox);
    layout->addSpacing(kMenuSectionSpacing);

    auto* vsAI = styled(new QPushButton(QStringLiteral("人機對戰")), "state", "ready");
    connect(vsAI, &QPushButton::clicked, this, &MainWindow::startVsAI);
    layout->addWidget(vsAI);
    auto* lanRow = new QHBoxLayout;
    lanRow->setSpacing(kMenuSpacing);
    auto* hostButton = new QPushButton(QStringLiteral("開房（區網）"));
    connect(hostButton, &QPushButton::clicked, this, &MainWindow::startHost);
    lanRow->addWidget(hostButton);
    auto* joinButton = new QPushButton(QStringLiteral("加入（區網）"));
    connect(joinButton, &QPushButton::clicked, this, &MainWindow::startJoin);
    lanRow->addWidget(joinButton);
    layout->addLayout(lanRow);
    layout->addStretch();

    // M3：只供手動測試，放在不顯眼處
    auto* localDev = styled(new QPushButton(QStringLiteral("本機雙人（開發用）")), "state", "link");
    connect(localDev, &QPushButton::clicked, this, &MainWindow::startLocalDev);
    layout->addWidget(localDev, 0, Qt::AlignLeft);
    return page;
}

QWidget* MainWindow::buildGamePage() {
    auto* page = new QWidget;
    auto* layout = new QHBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    board = new BoardView;
    layout->addWidget(board, 1);

    auto* panel = new QWidget;
    panel->setFixedWidth(kPanelWidth);
    auto* side = new QVBoxLayout(panel);
    side->setContentsMargins(kPanelMargin, kPanelMargin, kPanelMargin, kPanelMargin);
    side->setSpacing(kPanelSpacing);
    scoreBoard = new ScoreBoard;
    blackHud = new HudView(config, QKeySequence(Qt::Key_Q));
    whiteHud = new HudView(config, QKeySequence(Qt::Key_P));
    rematchButton = new QPushButton(QStringLiteral("再來一局"));
    menuButton = new QPushButton(QStringLiteral("回主選單"));
    side->addWidget(scoreBoard);
    side->addWidget(blackHud);
    side->addWidget(whiteHud);
    side->addStretch();
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(rematchButton);
    buttons->addWidget(menuButton);
    side->addLayout(buttons);
    layout->addWidget(panel);

    connect(board, &BoardView::cellClicked, this, &MainWindow::onBoardClicked);
    connect(blackHud, &HudView::skillTriggered, this, [this] { onSkillKey(PlayerId::Black); });
    connect(whiteHud, &HudView::skillTriggered, this, [this] { onSkillKey(PlayerId::White); });
    rematchButton->setFocusPolicy(Qt::NoFocus);
    menuButton->setFocusPolicy(Qt::NoFocus);
    connect(rematchButton, &QPushButton::clicked, this, &MainWindow::onRematchClicked);
    connect(menuButton, &QPushButton::clicked, this, &MainWindow::onMenuClicked);
    return page;
}

QWidget* MainWindow::buildWaitPage() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setAlignment(Qt::AlignCenter);
    layout->setSpacing(kMenuSectionSpacing);
    waitTitle = styled(new QLabel, "role", "headline");
    waitTitle->setAlignment(Qt::AlignCenter);
    layout->addWidget(waitTitle);
    waitDetail = new QLabel;
    waitDetail->setAlignment(Qt::AlignCenter);
    waitDetail->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 方便複製 IP 給對手
    layout->addWidget(waitDetail);
    auto* cancel = new QPushButton(QStringLiteral("取消"));
    cancel->setFixedWidth(kCancelButtonWidth);
    layout->addWidget(cancel, 0, Qt::AlignCenter);
    connect(cancel, &QPushButton::clicked, this, [this] {
        factory.cancelPending();
        pages->setCurrentWidget(menuPage);
    });
    return page;
}

void MainWindow::refreshModeWidgets() {
    const bool timeLimited = static_cast<MatchMode>(modeBox->currentData().toInt()) == MatchMode::TimeLimit;
    timeLimitBox->setVisible(timeLimited);
    targetScoreBox->setVisible(!timeLimited);
}

MatchConfig MainWindow::configFromMenu() const {
    MatchConfig result;
    result.regenInterval = intervalBox->currentData().toLongLong();
    result.mode = static_cast<MatchMode>(modeBox->currentData().toInt());
    result.timeLimit = timeLimitBox->currentData().toLongLong();
    result.targetScore = targetScoreBox->value();
    result.showAiInfo = showAiInfoBox->isChecked();
    return result;
}

void MainWindow::startVsAI() {
    factory.startVsAI(configFromMenu());  // M1：玩家為黑方，AI 為白方
}

void MainWindow::startLocalDev() {
    factory.startLocalDev(configFromMenu());  // M3
}

void MainWindow::startHost() {
    if (!factory.startHost(configFromMenu())) {
        warn(this, QStringLiteral("開房"),
             QStringLiteral("無法在埠 %1 開房，可能已有其他程式在使用。").arg(factory.port()));
        return;
    }
    waitTitle->setText(QStringLiteral("等待對手加入…"));
    waitDetail->setText(QStringLiteral("本機 IP：%1\n埠：%2").arg(SessionFactory::localAddresses()).arg(factory.hostPort()));
    pages->setCurrentWidget(waitPage);
}

void MainWindow::startJoin() {
    QInputDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("加入（區網）"));
    dialog.setLabelText(QStringLiteral("主機 IP："));
    dialog.setTextValue(lastJoinAddress);
    dialog.setOkButtonText(QStringLiteral("加入"));
    dialog.setCancelButtonText(QStringLiteral("取消"));
    const bool accepted = dialog.exec() == QDialog::Accepted;
    const QString text = dialog.textValue().trimmed();
    if (!accepted || text.isEmpty()) {
        return;
    }
    if (!factory.startJoin(text)) {
        warn(this, QStringLiteral("加入"), QStringLiteral("「%1」不是正確的 IP 位址。").arg(text));
        return;
    }
    lastJoinAddress = text;
    waitTitle->setText(QStringLiteral("正在連線…"));
    waitDetail->setText(QStringLiteral("主機 IP：%1").arg(text));
    pages->setCurrentWidget(waitPage);
}

// HUD 依模式顯示（E5：只顯示自己的資訊；M1a、M3 例外）
void MainWindow::setupHuds() {
    const auto label = [this](PlayerId p) { return toQString(sideLabel(p, localPlayers, aiPlayer)); };
    scoreBoard->setSideLabels({sideLabel(PlayerId::Black, localPlayers, aiPlayer),
                               sideLabel(PlayerId::White, localPlayers, aiPlayer)});
    if (isLocalDev()) {
        blackHud->setTitle(QStringLiteral("黑方（左鍵、Q）"));
        blackHud->show();
        whiteHud->setTitle(QStringLiteral("白方（右鍵、P）"));
        whiteHud->setReadOnly(false);
        whiteHud->setSkillKey(QKeySequence(Qt::Key_P));
        whiteHud->show();  // M3：HUD 同時顯示雙方（E5 的例外）
    } else if (aiPlayer) {
        // 開啟 M1a 時另外顯示 AI 的唯讀 HUD（U10）
        blackHud->setTitle(config.showAiInfo ? label(PlayerId::Black) : QString());
        blackHud->show();
        whiteHud->setTitle(label(PlayerId::White));
        whiteHud->setReadOnly(true);
        whiteHud->setVisible(config.showAiInfo);
    } else if (primary == PlayerId::Black) {  // 區網主機
        blackHud->setTitle(QString());
        blackHud->show();
        whiteHud->hide();  // E5：看不到對手的資訊
    } else {  // 區網加入方
        blackHud->hide();  // E5：看不到對手的資訊
        whiteHud->setTitle(QString());
        whiteHud->setReadOnly(false);
        whiteHud->setSkillKey(QKeySequence(Qt::Key_Q));  // U4
        whiteHud->show();
    }
}

void MainWindow::startSession(SessionSetup setup) {
    config = setup.config;  // 加入方用主機的設定（N7）
    localPlayers = std::move(setup.localPlayers);
    primary = localPlayers.front();
    aiPlayer = setup.aiPlayer;
    lastConfirmed.clear();
    lastStatus.reset();
    networked = setup.networked;
    notice.clear();
    setupHuds();
    blackHud->setConfig(config);
    whiteHud->setConfig(config);
    board->setZoneDuration(config.skill.zoneDuration);

    session = std::move(setup.session);
    connect(session.get(), &GameSession::stateChanged, this, &MainWindow::refresh);
    connect(session.get(), &GameSession::linesCleared, board, &BoardView::flashCleared);  // U11
    connect(session.get(), &GameSession::actionRejected, this, &MainWindow::onRejected);
    connect(session.get(), &GameSession::opponentReady, this, [this] { skillPage->setOpponentReady(true); });
    connect(session.get(), &GameSession::rematchRequested, this, &MainWindow::onRematchRequested);  // N9
    connect(session.get(), &GameSession::rematchDeclined, this, [this] {
        statusBar()->showMessage(QStringLiteral("對手拒絕重新開局，本局繼續"), kStatusMessageMs);
    });
    connect(session.get(), &GameSession::opponentLeft, this, [this] { showNotice(QStringLiteral("對手已離開")); });  // N8
    connect(session.get(), &GameSession::connectionLost, this, [this] { showNotice(QStringLiteral("連線中斷")); });  // N6
    refresh();
}

void MainWindow::showNotice(const QString& text) {
    notice = text;
    if (rematchDialog) {
        rematchDialog->close();
    }
    statusBar()->clearMessage();
    refresh();
}

// N9：不用會卡住事件迴圈的對話框，等待回覆期間對局照常進行
void MainWindow::onRematchRequested() {
    if (rematchDialog) {
        rematchDialog->close();
    }
    auto* box = new QMessageBox(QMessageBox::Question, QStringLiteral("重新開局"),
                                QStringLiteral("對手想重新開局，同意嗎？\n同意後本局中止、不計勝負。"),
                                QMessageBox::Yes | QMessageBox::No, this);
    box->button(QMessageBox::Yes)->setText(QStringLiteral("同意"));
    box->button(QMessageBox::No)->setText(QStringLiteral("拒絕"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    connect(box, &QMessageBox::finished, this, [this, box] {
        if (session) {
            session->answerRematch(box->clickedButton() == box->button(QMessageBox::Yes));
        }
    });
    rematchDialog = box;
    box->open();
}

bool MainWindow::isLocal(PlayerId player) const {
    return std::find(localPlayers.begin(), localPlayers.end(), player) != localPlayers.end();
}

// G4a、G4b：中止本局（區網會通知對手，N8）後回主選單
void MainWindow::backToMenu() {
    if (session) {
        session->leave();
    }
    if (rematchDialog) {
        rematchDialog->close();
    }
    session.reset();
    factory.cancelPending();
    networked = false;
    notice.clear();
    statusBar()->clearMessage();
    board->setView(PlayerView{});  // 停止禁區笑聲等仍在播放的音效（U14）
    for (BoardInput& i : inputs) {
        i.cancel();
    }
    pages->setCurrentWidget(menuPage);
}

void MainWindow::refresh() {
    if (!session) {
        return;
    }
    const PlayerView view = session->viewFor(primary);
    const bool enteredSkillSelect = view.status == GameStatus::SkillSelect && lastStatus != GameStatus::SkillSelect;
    lastStatus = view.status;

    if (rematchDialog && (view.status == GameStatus::SkillSelect || isFinished(view.status))) {
        rematchDialog->close();  // N9：邀請已經沒有意義
    }
    rematchButton->setEnabled(notice.isEmpty());  // 對手已離開或斷線後不能再來一局

    if (view.status == GameStatus::SkillSelect) {
        if (enteredSkillSelect) {
            skillPage->reset(localPlayers, lastConfirmed);
            statusBar()->clearMessage();
        }
        board->setView(view);  // 停止禁區笑聲等仍在播放的音效（U14）
        pages->setCurrentWidget(skillPage);
        return;
    }

    pages->setCurrentWidget(gamePage);
    board->setView(view);
    scoreBoard->setView(view, notice.toStdString());  // G2、U6、U8、N6、N8
    for (PlayerId p : localPlayers) {
        const PlayerView own = session->viewFor(p);
        input(p).onViewChanged(own);
        hud(p)->setView(own);
        hud(p)->setTargeting(input(p).isTargeting());
    }
    if (aiPlayer && config.showAiInfo) {
        hud(*aiPlayer)->setView(session->viewFor(*aiPlayer));  // M1a：只有 UI 讀 AI 的資訊，AIEngine 不受影響
    }
    std::optional<SkillArea> previewArea;
    bool targeting = false;
    for (PlayerId p : localPlayers) {
        if (input(p).isTargeting()) {
            targeting = true;
            previewArea = skillArea(session->viewFor(p).self.skill, config.skill);  // U3：預覽範圍
        }
    }
    board->setTargeting(targeting, previewArea);

    // G4a：倒數、進行中與結束後都一直顯示（U12）
}

void MainWindow::onRematchClicked() {
    if (!session) {
        return;
    }
    if (networked) {
        const GameStatus status = session->viewFor(primary).status;
        if (isFinished(status)) {
            statusBar()->showMessage(QStringLiteral("等待對手也按「再來一局」…"));  // G4
        } else {
            if (!confirm(this, QStringLiteral("重新開局"), QStringLiteral("要邀請對手重新開局嗎？"))) {
                return;
            }
            statusBar()->showMessage(QStringLiteral("已送出重開邀請，等待對手回覆…"), kStatusMessageMs);  // N9
        }
        session->requestRematch();
        return;
    }
    if (!isFinished(session->viewFor(primary).status) && !confirmLeavingMatch(QStringLiteral("重新開局"))) {
        return;
    }
    for (BoardInput& i : inputs) {
        i.cancel();
    }
    session->requestRematch();  // G4、G4a
}

void MainWindow::onMenuClicked() {
    if (session && !isFinished(session->viewFor(primary).status) &&
        !confirmLeavingMatch(QStringLiteral("回到主選單"))) {
        return;
    }
    backToMenu();
}

bool MainWindow::confirmLeavingMatch(const QString& action) {
    return confirm(this, action, QStringLiteral("對局還在進行中，確定要%1嗎？本局不計勝負。").arg(action));
}

void MainWindow::onRejected(PlayerId player, RejectReason reason, std::optional<Pos> pos) {
    if (!isLocal(player)) {
        return;  // 只提示本機玩家自己的請求（AI 被拒不顯示）
    }
    if (pos && pages->currentWidget() == gamePage) {
        board->flashRejected(*pos);  // P6
    }
    hud(player)->showRejection(reason);  // U5
}

// 一般：左鍵依輸入模式下子或送出炸彈，右鍵取消選目標（U1、U3）
// M3：左鍵屬於黑方、右鍵屬於白方；黑方正在選目標時，右鍵先當取消
void MainWindow::onBoardClicked(Pos pos, Qt::MouseButton button) {
    if (!session) {
        return;
    }
    if (button == Qt::LeftButton) {
        send(input(primary).onBoardClick(pos, session->viewFor(primary)));
        return;
    }
    if (button != Qt::RightButton) {
        return;
    }
    if (isLocalDev() && !input(PlayerId::Black).isTargeting()) {
        send(input(PlayerId::White).onBoardClick(pos, session->viewFor(PlayerId::White)));
        return;
    }
    cancelTargeting();
}

void MainWindow::onSkillKey(PlayerId player) {
    if (!session || pages->currentWidget() != gamePage || !isLocal(player)) {
        return;
    }
    send(input(player).onSkillKey(session->viewFor(player)));
}

void MainWindow::cancelTargeting() {
    for (BoardInput& i : inputs) {
        i.cancel();
    }
    refresh();
}

void MainWindow::send(std::optional<Action> action) {
    if (action && session) {
        session->request(*action);
    }
    refresh();
}
