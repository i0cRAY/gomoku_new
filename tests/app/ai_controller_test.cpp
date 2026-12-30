#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "app/game_controller.h"
#include "app/local_session.h"
#include "recording_events.h"
#include "core/ai_engine.h"
#include "manual_clock.h"

namespace {

constexpr TimeMs kTick = 50;
constexpr TimeMs kMatchLimit = 30 * 60 * 1000;  // spec §11：每場模擬時間上限 30 分鐘

int countStones(const Board& board, Cell cell) {
    int count = 0;
    for (int y = 0; y < Board::kSize; ++y) {
        for (int x = 0; x < Board::kSize; ++x) {
            count += board.at({x, y}) == cell ? 1 : 0;
        }
    }
    return count;
}

bool finished(GameStatus s) {
    return s == GameStatus::BlackWon || s == GameStatus::WhiteWon || s == GameStatus::Draw;
}

}  // namespace

class AIControllerTest : public ::testing::Test {
protected:
    // 保留能量固定為 2（不看對手，A15）、技能消耗 0：開局 3 格就會下子，方便測接線與出手節奏
    AIControllerTest() {
        config.ai.reserveEnergy = 2;
        config.ai.reserveMax = 2;
        config.skill.bombCost = 0;
        config.skill.dominateCost = 0;
        config.skill.destroyCost = 0;
    }

    std::unique_ptr<AIEngine> whiteAI(std::uint32_t seed = 3) {
        return std::make_unique<AIEngine>(PlayerId::White, config, seed);
    }

    void humanConfirms(GameController& game) {
        game.selectSkill(PlayerId::Black, SkillId::Dominate);
        game.confirmSkill(PlayerId::Black);
    }

    MatchConfig config;
};

TEST_F(AIControllerTest, A2a_AttachedAIChoosesAndConfirmsSkill) {
    RecordingEvents events;
    GameController game{config, &events};
    const std::vector<PlayerId>& confirmed = events.confirmed;
    game.attachAI(PlayerId::White, whiteAI());
    ASSERT_EQ(confirmed.size(), 1u);
    EXPECT_EQ(confirmed[0], PlayerId::White);
    EXPECT_EQ(game.viewFor(PlayerId::White).status, GameStatus::SkillSelect);  // 等人類確定
    humanConfirms(game);
    EXPECT_EQ(game.viewFor(PlayerId::White).status, GameStatus::Countdown);
}

TEST_F(AIControllerTest, M1_AIActsOnTickThroughSubmit) {
    GameController game{config};
    game.attachAI(PlayerId::White, whiteAI());
    humanConfirms(game);
    game.tick(-1000);
    EXPECT_EQ(countStones(game.viewFor(PlayerId::Black).board, Cell::White), 0);  // 倒數中不行動（G3）
    game.tick(0);
    EXPECT_EQ(game.viewFor(PlayerId::Black).board.at({7, 7}), Cell::White);  // A12
}

TEST_F(AIControllerTest, A1_AIRespectsEnergyAndPlaceInterval) {
    config.startEnergy = 1;
    GameController game{config};  // T = 2000：開局 1 格，之後每 2 秒 1 格
    game.attachAI(PlayerId::White, whiteAI());
    humanConfirms(game);
    for (TimeMs t = 0; t <= 5000; t += kTick) {
        game.tick(t);
    }
    // 0、2000、4000 ms 各最多一子
    EXPECT_LE(countStones(game.viewFor(PlayerId::Black).board, Cell::White), 3);
}

TEST_F(AIControllerTest, M1_A2_AIPaceFollowsConfigReactionTime) {
    // 能量與下子間隔都不是限制（每 500 ms 回 1 格），出手速度只由 AIConfig::reactionTime 決定
    config.regenInterval = 500;
    config.ai.reactionTime = 1000;
    GameController game{config};
    game.attachAI(PlayerId::White, whiteAI());
    humanConfirms(game);
    game.tick(0);
    EXPECT_EQ(countStones(game.viewFor(PlayerId::Black).board, Cell::White), 1);
    game.tick(500);
    EXPECT_EQ(countStones(game.viewFor(PlayerId::Black).board, Cell::White), 1);  // 預設 350 ms 會在這裡出手
    game.tick(1000);
    EXPECT_EQ(countStones(game.viewFor(PlayerId::Black).board, Cell::White), 2);
}

// M1a 只影響 UI：開關開啟與否，AI 拿到的都是 viewFor(AI 自己)，所以同一個 seed 下的行為完全相同
TEST_F(AIControllerTest, M1a_A3_ShowAiInfoDoesNotChangeWhatAISees) {
    auto play = [this](bool showAiInfo) {
        MatchConfig match = config;
        match.showAiInfo = showAiInfo;
        match.regenInterval = 500;
        GameController game{match};
        game.attachAI(PlayerId::White, std::make_unique<AIEngine>(PlayerId::White, match, 11));
        game.selectSkill(PlayerId::Black, SkillId::Bomb);
        game.confirmSkill(PlayerId::Black);
        std::vector<Board> boards;
        for (TimeMs t = 0; t <= 20000; t += kTick) {
            if (t % 1000 == 0) {
                game.submit(PlaceAction{PlayerId::Black, Pos{static_cast<int>(t / 1000) % Board::kSize, 3}}, t);
            }
            game.tick(t);
            boards.push_back(game.viewFor(PlayerId::Black).board);
        }
        return boards;
    };
    const std::vector<Board> hidden = play(false);
    const std::vector<Board> shown = play(true);
    ASSERT_EQ(hidden.size(), shown.size());
    for (std::size_t i = 0; i < hidden.size(); ++i) {
        for (int y = 0; y < Board::kSize; ++y) {
            for (int x = 0; x < Board::kSize; ++x) {
                ASSERT_EQ(hidden[i].at({x, y}), shown[i].at({x, y})) << "tick " << i;
            }
        }
    }
}

// design §4.8：兩方都是 AI 時，同一次 tick 裡的決策先後每次輪流；開局第一次 tick 由黑方先。
// 回能與下子間隔都是 500 ms，所以每次 tick 雙方都會各下一子
TEST_F(AIControllerTest, P5_TwoAIsAlternateFirstMoveEachTick) {
    config.regenInterval = 500;
    RecordingEvents events;
    GameController game{config, &events};
    std::vector<PlayerId> order;
    int blackStones = 0;
    int whiteStones = 0;
    events.onStateChanged = [&] {
        const Board board = game.viewFor(PlayerId::Black).board;
        const int black = countStones(board, Cell::Black);
        const int white = countStones(board, Cell::White);
        if (black > blackStones) {
            order.push_back(PlayerId::Black);
        }
        if (white > whiteStones) {
            order.push_back(PlayerId::White);
        }
        blackStones = black;
        whiteStones = white;
    };
    game.attachAI(PlayerId::Black, std::make_unique<AIEngine>(PlayerId::Black, config, 1));
    game.attachAI(PlayerId::White, std::make_unique<AIEngine>(PlayerId::White, config, 2));
    for (TimeMs t : {0, 500, 1000}) {
        game.tick(t);
    }
    const std::vector<PlayerId> expected{PlayerId::Black, PlayerId::White, PlayerId::White,
                                         PlayerId::Black, PlayerId::Black, PlayerId::White};
    EXPECT_EQ(order, expected);

    game.restart();  // 兩個 AI 自動選好技能，直接進入倒數
    order.clear();
    blackStones = 0;
    whiteStones = 0;
    game.tick(0);
    EXPECT_EQ(order, (std::vector<PlayerId>{PlayerId::Black, PlayerId::White}));  // 新的一局又從黑方先
}

namespace {

// 只在指定的時刻下子，並記錄決策先後
class ScriptedAI : public AIPlayer {
public:
    ScriptedAI(PlayerId self, std::vector<TimeMs> times, std::vector<PlayerId>& order)
        : self(self), times(std::move(times)), order(order) {}
    SkillId chooseSkill() override { return SkillId::Dominate; }
    std::optional<Action> decide(const PlayerView& view) override {
        if (std::find(times.begin(), times.end(), view.now) == times.end()) {
            return std::nullopt;
        }
        order.push_back(self);
        const int row = self == PlayerId::Black ? 0 : 2;
        return PlaceAction{self, Pos{2 * placed++, row}};  // 隔一格下，不會連線
    }
    void newGame() override { placed = 0; }

private:
    PlayerId self;
    std::vector<TimeMs> times;
    std::vector<PlayerId>& order;
    int placed = 0;
};

constexpr PlayerId B = PlayerId::Black;
constexpr PlayerId W = PlayerId::White;

}  // namespace

// T28：雙方每 2000 ms（回能間隔，40 個 tick）各下一子，中間的 tick 都不行動。先後仍要輪流
TEST_F(AIControllerTest, P5_FirstMoveAlternatesAtRegenTimes) {
    const std::vector<TimeMs> times{0, 2000, 4000, 6000};
    std::vector<PlayerId> order;
    GameController game{config};
    game.attachAI(B, std::make_unique<ScriptedAI>(B, times, order));
    game.attachAI(W, std::make_unique<ScriptedAI>(W, times, order));
    for (TimeMs t = 0; t <= 6000; t += kTick) {
        game.tick(t);
    }
    EXPECT_EQ(order, (std::vector<PlayerId>{B, W, W, B, B, W, W, B}));
}

// T28：只有一方行動的 tick 不換先後
TEST_F(AIControllerTest, P5_FirstMoveKeptWhenOnlyOneSideActs) {
    std::vector<PlayerId> order;
    GameController game{config};
    game.attachAI(B, std::make_unique<ScriptedAI>(B, std::vector<TimeMs>{0, 1000, 2000}, order));
    game.attachAI(W, std::make_unique<ScriptedAI>(W, std::vector<TimeMs>{0, 2000}, order));
    for (TimeMs t : {0, 1000, 2000}) {
        game.tick(t);
    }
    EXPECT_EQ(order, (std::vector<PlayerId>{B, W, B, W, B}));
}

TEST_F(AIControllerTest, P5_SetFirstAIAppliesToEveryGame) {
    std::vector<PlayerId> order;
    GameController game{config};
    game.attachAI(B, std::make_unique<ScriptedAI>(B, std::vector<TimeMs>{0}, order));
    game.attachAI(W, std::make_unique<ScriptedAI>(W, std::vector<TimeMs>{0}, order));
    game.setFirstAI(W);
    game.tick(0);
    game.restart();
    game.tick(0);
    EXPECT_EQ(order, (std::vector<PlayerId>{W, B, W, B}));
}

// T28：黑白、seed 與先後一起對調，結果要剛好互換，代表規則與 AI 沒有偏向任何一方
TEST_F(AIControllerTest, P5_SwappingColorsAndOrderMirrorsTheGame) {
    for (MatchMode mode : {MatchMode::TimeLimit, MatchMode::ScoreTarget}) {
        auto play = [&](PlayerId x) {  // x：用 seed 21、先決策的一方
            MatchConfig match;
            match.mode = mode;
            match.timeLimit = 60000;
            GameController game{match};
            game.attachAI(x, std::make_unique<AIEngine>(x, match, 21));
            game.attachAI(opponent(x), std::make_unique<AIEngine>(opponent(x), match, 22));
            game.setFirstAI(x);
            for (TimeMs t = -match.countdown; !finished(game.viewFor(x).status) && t <= kMatchLimit; t += kTick) {
                game.tick(t);
            }
            return game.viewFor(x);
        };
        const PlayerView black = play(B);
        const PlayerView white = play(W);
        ASSERT_TRUE(finished(black.status));
        EXPECT_EQ(black.now, white.now);
        EXPECT_EQ(black.scores[0], white.scores[1]);
        EXPECT_EQ(black.scores[1], white.scores[0]);
        for (int y = 0; y < Board::kSize; ++y) {
            for (int x = 0; x < Board::kSize; ++x) {
                const Cell c = black.board.at({x, y});
                const Cell swapped = c == Cell::Black ? Cell::White : c == Cell::White ? Cell::Black : c;
                ASSERT_EQ(swapped, white.board.at({x, y})) << x << "," << y;
            }
        }
    }
}

TEST_F(AIControllerTest, G4_AIChoosesAgainAfterRestart) {
    RecordingEvents events;
    GameController game{config, &events};
    game.attachAI(PlayerId::White, whiteAI());
    humanConfirms(game);
    TimeMs t = 0;
    while (!finished(game.viewFor(PlayerId::Black).status) && t < kMatchLimit) {
        game.tick(t);  // 黑方不下子，白方 AI 自己連五
        t += kTick;
    }
    ASSERT_EQ(game.viewFor(PlayerId::Black).status, GameStatus::WhiteWon);

    events.confirmed.clear();  // 只看重開之後的確定
    const std::vector<PlayerId>& confirmed = events.confirmed;
    game.restart();
    ASSERT_EQ(confirmed.size(), 1u);
    EXPECT_EQ(confirmed[0], PlayerId::White);

    humanConfirms(game);
    game.tick(0);
    EXPECT_EQ(game.viewFor(PlayerId::Black).board.at({7, 7}), Cell::White);  // 新的一局從 0 重新計時
}

TEST_F(AIControllerTest, U7_LocalSessionReportsAIReady) {
    ManualClock clock;
    LocalSession session(config, PlayerId::Black, clock);
    int ready = 0;
    QObject::connect(&session, &GameSession::opponentReady, [&] { ++ready; });
    session.attachAI(PlayerId::White, 7);
    EXPECT_EQ(ready, 1);
}

// spec §11：AI 對 AI，每種比賽模式跑 50 場（不同 seed），分成 5 段讓 ctest 平行跑。每場都要在 30 分鐘內結束，
// 除了被拒絕之外不能有其他錯誤（例外）
namespace {

constexpr std::uint32_t kGamesPerPart = 10;
constexpr std::uint32_t kParts = 5;

void runSmokeGames(MatchMode mode, std::uint32_t part) {
    for (std::uint32_t game = part * kGamesPerPart; game < (part + 1) * kGamesPerPart; ++game) {
        MatchConfig match;
        match.mode = mode;

        GameController controller{match};
        controller.attachAI(PlayerId::Black, std::make_unique<AIEngine>(PlayerId::Black, match, game * 2 + 1));
        controller.attachAI(PlayerId::White, std::make_unique<AIEngine>(PlayerId::White, match, game * 2 + 2));
        ASSERT_EQ(controller.viewFor(PlayerId::Black).status, GameStatus::Countdown) << "game " << game;

        TimeMs t = -match.countdown;
        while (!finished(controller.viewFor(PlayerId::Black).status) && t <= kMatchLimit) {
            ASSERT_NO_THROW(controller.tick(t)) << "game " << game << " t=" << t;
            t += kTick;
        }
        const PlayerView view = controller.viewFor(PlayerId::Black);
        ASSERT_TRUE(finished(view.status)) << "game " << game << " 沒有在 30 分鐘內結束";
        if (mode == MatchMode::TimeLimit) {
            EXPECT_LE(t - kTick, match.timeLimit + match.overtime) << "game " << game;  // W7、W10：時間到就結束
        } else {
            const bool reachedTarget = view.scores[0] >= match.targetScore || view.scores[1] >= match.targetScore;
            const bool boardFull = countStones(view.board, Cell::Empty) == 0;
            EXPECT_TRUE(reachedTarget || boardFull) << "game " << game;  // W8、W4
        }
    }
}

}  // namespace

class AISmokeTest : public ::testing::TestWithParam<std::uint32_t> {};

TEST_P(AISmokeTest, A1_AIVersusAITimeLimit10Games) {
    runSmokeGames(MatchMode::TimeLimit, GetParam());
}

TEST_P(AISmokeTest, A1_AIVersusAITargetScore10Games) {
    runSmokeGames(MatchMode::ScoreTarget, GetParam());
}

INSTANTIATE_TEST_SUITE_P(FiftyGames, AISmokeTest, ::testing::Range(0u, kParts));
