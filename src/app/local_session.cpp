#include "app/local_session.h"

#include <memory>

#include "core/ai_engine.h"

LocalSession::LocalSession(MatchConfig config, PlayerId localPlayer, Clock& clock, QObject* parent)
    : GameSession(parent), config(config), localPlayer(localPlayer), controller(config), gameClock(clock) {
    connect(&controller, &GameController::stateChanged, this, &GameSession::stateChanged);
    connect(&controller, &GameController::actionRejected, this, &GameSession::actionRejected);
    connect(&controller, &GameController::linesCleared, this, &GameSession::linesCleared);
    connect(&controller, &GameController::gameOver, this,
            [this](GameStatus status, std::array<int, 2> scores, std::optional<std::array<int, 2>> boardScores) {
                gameClock.stop();
                emit gameOver(status, scores, boardScores);
            });
    connect(&controller, &GameController::skillConfirmed, this, [this](PlayerId player) {
        if (player != this->localPlayer) {
            emit opponentReady();
        }
    });
    gameClock.onTick = [this](TimeMs now) { onTick(now); };
}

void LocalSession::onTick(TimeMs now) {
    controller.tick(now);
}

void LocalSession::selectSkill(PlayerId player, SkillId skill) {
    controller.selectSkill(player, skill);
}

void LocalSession::confirmSkill(PlayerId player) {
    controller.confirmSkill(player);
    if (controller.viewFor(player).status == GameStatus::Countdown && !gameClock.isRunning()) {
        gameClock.start(-config.countdown);  // G2：倒數開始時對局時間為 −3000
    }
}

void LocalSession::request(const Action& action) {
    controller.submit(action, gameClock.now());
}

PlayerView LocalSession::viewFor(PlayerId player) const {
    return controller.viewFor(player);
}

void LocalSession::requestRematch() {
    gameClock.stop();
    controller.restart();
}

void LocalSession::answerRematch(bool) {}

void LocalSession::leave() {
    gameClock.stop();
    controller.abort();
}

void LocalSession::attachAI(PlayerId player, std::uint32_t seed) {
    controller.attachAI(player, std::make_unique<AIEngine>(player, config, seed));
    if (controller.viewFor(player).status == GameStatus::Countdown && !gameClock.isRunning()) {
        gameClock.start(-config.countdown);
    }
}
