#include "app/local_session.h"

#include <memory>

#include "core/ai_engine.h"

LocalSession::LocalSession(MatchConfig config, PlayerId localPlayer, Clock& clock, QObject* parent)
    : GameSession(parent),
      config(config),
      localPlayer(localPlayer),
      controller(config, &controllerEvents),
      gameClock(clock) {
    gameClock.onTick = [this](TimeMs now) { onTick(now); };
}

void LocalSession::onStateChanged() {
    emit stateChanged();
}

void LocalSession::onActionRejected(PlayerId player, RejectReason reason, std::optional<Pos> pos) {
    emit actionRejected(player, reason, pos);
}

void LocalSession::onLinesCleared(const std::vector<ClearedLine>& lines) {
    emit linesCleared(lines);
}

void LocalSession::onGameOver(GameStatus status, std::array<int, 2> scores,
                              std::optional<std::array<int, 2>> boardScores) {
    gameClock.stop();
    emit gameOver(status, scores, boardScores);
}

void LocalSession::onSkillConfirmed(PlayerId player) {
    if (player != localPlayer) {
        emit opponentReady();
    }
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
