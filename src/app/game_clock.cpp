#include "app/game_clock.h"

GameClock::GameClock(Clock& clock)
    : clock(clock), timer(clock.createTimer(kTickInterval, [this] {
          if (onTick) {
              onTick(now());
          }
      })) {}

void GameClock::start(TimeMs startAt) {
    origin = startAt;
    startedAt = clock.now();
    running = true;
    timer->start();
}

void GameClock::stop() {
    running = false;
    timer->stop();
}

bool GameClock::isRunning() const {
    return running;
}

TimeMs GameClock::now() const {
    return running ? origin + (clock.now() - startedAt) : origin;
}
