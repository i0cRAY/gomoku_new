#include "arena.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <ctime>
#include <memory>
#include <random>
#include <thread>
#include <utility>
#include <variant>

#include "app/game_clock.h"
#include "app/game_controller.h"
#include "app/game_events.h"
#include "baseline_ai.h"
#include "core/ai_engine.h"
#include "core/config.h"
#include "t25/t25_ai.h"
#include "t26/t26_ai.h"
#include "t27/t27_ai.h"
#include "t30/t30_ai.h"
#include "t31/t31_ai.h"
#include "t32/t32_ai.h"
#include "t33/t33_ai.h"

namespace {

// 統計雙方被拒絕的原因（design §4.6 的輸出埠）
class RejectionCounter : public GameEvents {
public:
    RejectionCounter(PlayerId a, ArenaResult& result) : a(a), result(result) {}
    void actionRejected(PlayerId player, RejectReason reason, std::optional<Pos>) override {
        ++(player == a ? result.a : result.b).rejections[reason];
    }

private:
    PlayerId a;
    ArenaResult& result;
};

constexpr int kGamesPerOpening = 4;  // 每個開局：A 方的顏色 × 誰先決策（design §4.8）
constexpr TimeMs kTick = GameClock::kTickInterval;  // 和正式程式相同（design §4.7）
constexpr TimeMs kMatchLimit = 30 * 60 * 1000;  // spec §11：每場模擬時間上限 30 分鐘
constexpr double kZ95 = 1.96;
constexpr double kDecidePercentile = 0.9999;  // spec §11：decide 時間的門檻看 99.99 百分位數

double wallNowMs() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 目前執行緒用掉的 CPU 時間，不計被系統切走的時間；平台不支援時以實際時間代替（design §4.8）
#ifdef CLOCK_THREAD_CPUTIME_ID
constexpr const char* kCpuTimeLabel = "CPU 時間";
double cpuNowMs() {
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return static_cast<double>(t.tv_sec) * 1e3 + static_cast<double>(t.tv_nsec) / 1e6;
}
#else
constexpr const char* kCpuTimeLabel = "CPU 時間（此平台不支援，以實際時間代替）";
double cpuNowMs() { return wallNowMs(); }
#endif

// 包住要測的 AI：量 decide 的計算時間、統計成功使用技能的次數，必要時指定技能
class MeasuredAI : public AIPlayer {
public:
    MeasuredAI(std::unique_ptr<AIPlayer> inner, std::optional<SkillId> forcedSkill, SideStats& stats)
        : inner(std::move(inner)), forcedSkill(forcedSkill), stats(stats) {}

    SkillId chooseSkill() override {
        const SkillId chosen = inner->chooseSkill();  // 照樣呼叫，亂數序列和實際遊戲相同
        return forcedSkill.value_or(chosen);
    }

    std::optional<Action> decide(const PlayerView& view) override {
        countSkillUse(view);
        const double wallStart = wallNowMs();
        const double cpuStart = cpuNowMs();
        std::optional<Action> action = inner->decide(view);
        const double cpuMs = cpuNowMs() - cpuStart;
        const double ms = wallNowMs() - wallStart;
        stats.cpuMs.push_back(static_cast<float>(cpuMs));
        ++stats.decisions;
        stats.totalDecideMs += ms;
        stats.maxDecideMs = std::max(stats.maxDecideMs, ms);
        return action;
    }

    void newGame() override {
        inner->newGame();
        lastCharges = 0;
        lastDestroyUsed = false;
    }

    // 對局結束後呼叫，補算最後一次決策之後才生效的技能
    void finish(const PlayerView& view) { countSkillUse(view); }

private:
    // 霸道次數增加（SZ1）或摧毀變成已用過（SX3）就是成功用了一次技能
    void countSkillUse(const PlayerView& view) {
        if (view.self.dominateCharges > lastCharges || (view.self.destroyUsed && !lastDestroyUsed)) {
            ++stats.skillUses;
        }
        lastCharges = view.self.dominateCharges;
        lastDestroyUsed = view.self.destroyUsed;
    }

    std::unique_ptr<AIPlayer> inner;
    std::optional<SkillId> forcedSkill;
    SideStats& stats;
    int lastCharges = 0;
    bool lastDestroyUsed = false;
};

// 隨機開局（spec §11）：只換位置，何時下由 inner 決定
class RandomOpeningAI : public AIPlayer {
public:
    RandomOpeningAI(std::unique_ptr<AIPlayer> inner, int stones, std::uint32_t seed)
        : inner(std::move(inner)), stones(stones), rng(seed) {}

    SkillId chooseSkill() override { return inner->chooseSkill(); }
    void newGame() override { inner->newGame(); }

    std::optional<Action> decide(const PlayerView& view) override {
        std::optional<Action> action = inner->decide(view);
        if (stones <= 0 || !action || !std::holds_alternative<PlaceAction>(*action)) {
            return action;
        }
        --stones;
        if (const std::vector<Pos> cells = openCells(view); !cells.empty()) {
            std::uniform_int_distribution<std::size_t> pick(0, cells.size() - 1);
            action = PlaceAction{view.me, cells[pick(rng)]};
        }
        return action;
    }

private:
    static constexpr int kRadius = 3;  // 中央 7×7

    static std::vector<Pos> openCells(const PlayerView& view) {
        constexpr int kCenter = Board::kSize / 2;
        std::vector<Pos> cells;
        for (int y = kCenter - kRadius; y <= kCenter + kRadius; ++y) {
            for (int x = kCenter - kRadius; x <= kCenter + kRadius; ++x) {
                const Pos p{x, y};
                const bool forbidden = std::any_of(view.zones.begin(), view.zones.end(), [&](const ZoneCell& zone) {
                    return zone.owner != view.me && view.now < zone.expiresAt && zone.pos == p;
                });
                if (view.board.isEmpty(p) && !forbidden) {
                    cells.push_back(p);
                }
            }
        }
        return cells;
    }

    std::unique_ptr<AIPlayer> inner;
    int stones;  // 還要換幾子
    std::mt19937 rng;
};

std::unique_ptr<AIPlayer> makeEngine(ArenaEngine engine, PlayerId player, const MatchConfig& match,
                                     const ArenaOptions& options, std::uint32_t seed) {
    const bool useSkills = options.skill != ArenaSkill::None;
    if (engine == ArenaEngine::Baseline) {
        return std::make_unique<baseline::BaselineAI>(player, baseline::frozenConfig(useSkills), match.skill, seed);
    }
    if (engine == ArenaEngine::T25) {
        MatchConfig config = match;
        config.ai = t25::frozenConfig(useSkills);
        return std::make_unique<t25::T25AI>(player, config, seed);
    }
    if (engine == ArenaEngine::T26) {
        MatchConfig config = match;
        config.ai = t26::frozenConfig(useSkills);
        return std::make_unique<t26::T26AI>(player, config, seed);
    }
    if (engine == ArenaEngine::T27) {
        MatchConfig config = match;
        config.ai = t27::frozenConfig(useSkills);
        return std::make_unique<t27::T27AI>(player, config, seed);
    }
    if (engine == ArenaEngine::T30) {
        MatchConfig config = match;
        config.ai = t30::frozenConfig(useSkills);
        return std::make_unique<t30::T30AI>(player, config, seed);
    }
    if (engine == ArenaEngine::T31) {
        MatchConfig config = match;
        config.ai = t31::frozenConfig(useSkills);
        return std::make_unique<t31::T31AI>(player, config, seed);
    }
    if (engine == ArenaEngine::T32) {
        MatchConfig config = match;
        config.ai = t32::frozenConfig(useSkills);
        return std::make_unique<t32::T32AI>(player, config, seed);
    }
    if (engine == ArenaEngine::T33) {
        MatchConfig config = match;
        config.ai = t33::frozenConfig(useSkills);
        return std::make_unique<t33::T33AI>(player, config, seed);
    }
    MatchConfig config = match;
    config.ai.useSkills = useSkills;
    if (options.reserve) {
        config.ai.reserveEnergy = *options.reserve;  // 上下限相同：固定的保留能量
        config.ai.reserveMax = *options.reserve;
    }
    if (options.vcfMargin) {
        config.ai.vcfDefenseMargin = *options.vcfMargin;
    }
    if (options.reaction) {
        config.ai.reactionTime = *options.reaction;
    }
    if (options.timing) {
        config.ai.decisionTiming = *options.timing;
    }
    return std::make_unique<AIEngine>(player, config, seed);
}

std::optional<SkillId> forcedSkillOf(ArenaSkill skill) {
    switch (skill) {
        case ArenaSkill::Dominate: return SkillId::Dominate;
        case ArenaSkill::Destroy: return SkillId::Destroy;
        case ArenaSkill::None:
        case ArenaSkill::Random: break;
    }
    return std::nullopt;  // none 照樣隨機選，只是不會用
}

bool finished(GameStatus s) {
    return s == GameStatus::BlackWon || s == GameStatus::WhiteWon || s == GameStatus::Draw ||
           s == GameStatus::Aborted;
}

const char* modeName(MatchMode mode) { return mode == MatchMode::TimeLimit ? "限時" : "達分"; }
constexpr std::pair<const char*, ArenaEngine> kEngineNames[] = {
    {"new", ArenaEngine::New}, {"baseline", ArenaEngine::Baseline}, {"t25", ArenaEngine::T25},
    {"t26", ArenaEngine::T26}, {"t27", ArenaEngine::T27},
    {"t30", ArenaEngine::T30}, {"t31", ArenaEngine::T31},
    {"t32", ArenaEngine::T32}, {"t33", ArenaEngine::T33}};

const char* engineName(ArenaEngine engine) {
    for (const auto& [name, e] : kEngineNames) {
        if (e == engine) {
            return name;
        }
    }
    return "?";
}

constexpr std::pair<const char*, DecisionTiming> kTimingNames[] = {
    {"fixed", DecisionTiming::Fixed}, {"cooldown", DecisionTiming::Cooldown}, {"ready", DecisionTiming::Ready}};

const char* timingName(DecisionTiming timing) {
    for (const auto& [name, t] : kTimingNames) {
        if (t == timing) {
            return name;
        }
    }
    return "?";
}

const char* skillName(ArenaSkill skill) {
    switch (skill) {
        case ArenaSkill::None: return "none";
        case ArenaSkill::Random: return "random";
        case ArenaSkill::Dominate: return "dominate";
        case ArenaSkill::Destroy: return "destroy";
    }
    return "";
}

const char* reasonName(RejectReason reason) {
    switch (reason) {
        case RejectReason::GameNotRunning: return "對局未進行";
        case RejectReason::OutOfBoard: return "超出棋盤";
        case RejectReason::DestroyedCell: return "已摧毀";
        case RejectReason::Occupied: return "已有棋子";
        case RejectReason::RestrictedZone: return "禁區";
        case RejectReason::PlaceCooldown: return "下子間隔";
        case RejectReason::NoEnergy: return "能量不足";
        case RejectReason::SkillNotOwned: return "沒有這項技能";
        case RejectReason::SkillUsedUp: return "技能已用完";
        case RejectReason::InvalidTarget: return "目標不合法";
    }
    return "?";
}

std::optional<int> parsePositive(const std::string& text) {
    if (text.empty() || text.size() > 9 || !std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        return std::nullopt;
    }
    return std::stoi(text);
}

std::string percent(double rate) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.1f%%", rate * 100.0);
    return buffer;
}

std::string rejectionText(const SideStats& side) {
    if (side.rejections.empty()) {
        return "無";
    }
    std::string text;
    for (const auto& [reason, count] : side.rejections) {
        text += (text.empty() ? "" : "、") + std::string(reasonName(reason)) + " " + std::to_string(count);
    }
    return text;
}

}  // namespace

std::optional<ArenaOptions> parseArenaArgs(const std::vector<std::string>& args, std::string& error) {
    ArenaOptions options;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& flag = args[i];
        if (i + 1 >= args.size()) {
            error = flag + " 需要一個值";
            return std::nullopt;
        }
        const std::string& value = args[++i];
        if (flag == "--games") {
            const auto n = parsePositive(value);
            if (!n || *n == 0) {
                error = "--games 必須是正整數";
                return std::nullopt;
            }
            options.games = *n;
        } else if (flag == "--jobs") {
            const auto n = parsePositive(value);
            if (!n || *n == 0) {
                error = "--jobs 必須是正整數";
                return std::nullopt;
            }
            options.jobs = *n;
        } else if (flag == "--opening") {
            const auto n = parsePositive(value);
            if (!n) {
                error = "--opening 必須是非負整數";
                return std::nullopt;
            }
            options.opening = *n;
        } else if (flag == "--seed") {
            const auto n = parsePositive(value);
            if (!n) {
                error = "--seed 必須是非負整數";
                return std::nullopt;
            }
            options.seed = static_cast<std::uint32_t>(*n);
        } else if (flag == "--reserve") {
            const auto n = parsePositive(value);
            if (!n) {
                error = "--reserve 必須是非負整數";
                return std::nullopt;
            }
            options.reserve = *n;
        } else if (flag == "--reaction") {
            const auto n = parsePositive(value);
            if (!n || *n == 0) {
                error = "--reaction 必須是正整數（毫秒）";
                return std::nullopt;
            }
            options.reaction = *n;
        } else if (flag == "--timing") {
            const auto found = std::find_if(std::begin(kTimingNames), std::end(kTimingNames),
                                            [&](auto& e) { return value == e.first; });
            if (found == std::end(kTimingNames)) {
                error = "--timing 只能是 fixed、cooldown 或 ready";
                return std::nullopt;
            }
            options.timing = found->second;
        } else if (flag == "--vcf-margin") {
            const auto n = parsePositive(value);
            if (!n) {
                error = "--vcf-margin 必須是非負整數";
                return std::nullopt;
            }
            options.vcfMargin = *n;
        } else if (flag == "--mode") {
            if (value == "time") {
                options.modes = {MatchMode::TimeLimit};
            } else if (value == "score") {
                options.modes = {MatchMode::ScoreTarget};
            } else if (value == "both") {
                options.modes = {MatchMode::TimeLimit, MatchMode::ScoreTarget};
            } else {
                error = "--mode 只能是 time、score 或 both";
                return std::nullopt;
            }
        } else if (flag == "--skill") {
            const std::pair<const char*, ArenaSkill> table[] = {{"none", ArenaSkill::None},
                                                                {"random", ArenaSkill::Random},
                                                                {"dominate", ArenaSkill::Dominate},
                                                                {"destroy", ArenaSkill::Destroy}};
            const auto found = std::find_if(std::begin(table), std::end(table), [&](auto& e) { return value == e.first; });
            if (found == std::end(table)) {
                error = "--skill 只能是 none、random、dominate 或 destroy";
                return std::nullopt;
            }
            options.skill = found->second;
        } else if (flag == "--a" || flag == "--b") {
            const auto found = std::find_if(std::begin(kEngineNames), std::end(kEngineNames),
                                            [&](auto& e) { return value == e.first; });
            if (found == std::end(kEngineNames)) {
                error = flag + " 只能是 new、baseline、t25、t26、t27、t30、t31、t32 或 t33";
                return std::nullopt;
            }
            (flag == "--a" ? options.a : options.b) = found->second;
        } else {
            error = "不認得的參數：" + flag;
            return std::nullopt;
        }
    }
    return options;
}

std::string arenaUsage() {
    return "用法：ai_arena [--games N] [--mode time|score|both] [--seed S]\n"
           "               [--skill none|random|dominate|destroy] [--a E] [--b E]（E：new、baseline、t25、t26、t27、t30、t31、t32、t33）\n"
           "               [--jobs J]（同時跑幾場，不影響勝負）[--opening N]（雙方前 N 子隨機，spec §11）\n"
           "               [--reserve R]（new 改用固定的保留能量，spec A15）[--vcf-margin M]（new 的 A20 門檻）\n"
           "               [--reaction N]（new 的反應時間 ms，spec A2）[--timing fixed|cooldown|ready]（new 的決策時機）\n"
           "預設：400 場、兩種模式、seed 1、前 2 子隨機、不用技能、A 為 new、B 為 baseline\n";
}

PlayerId arenaColorOfA(int game) { return game % 2 == 0 ? PlayerId::Black : PlayerId::White; }
PlayerId arenaFirstAI(int game) { return game / 2 % 2 == 0 ? PlayerId::Black : PlayerId::White; }

namespace {

// 第 g 場，seeds 依序是 A、B 的 seed；不使用任何共用狀態，可以在不同執行緒同時跑
ArenaResult playGame(const ArenaOptions& options, MatchMode mode, int g, const std::array<std::uint32_t, 2>& seeds) {
    ArenaResult result;
    const std::optional<SkillId> forced = forcedSkillOf(options.skill);
    MatchConfig match;
    match.mode = mode;
    const PlayerId a = arenaColorOfA(g);
    const PlayerId b = opponent(a);

    RejectionCounter rejections{a, result};
    GameController controller{match, &rejections};
    auto aiA = std::make_unique<MeasuredAI>(makeEngine(options.a, a, match, options, seeds[0]), forced, result.a);
    auto aiB = std::make_unique<MeasuredAI>(makeEngine(options.b, b, match, options, seeds[1]), forced, result.b);
    MeasuredAI& watchA = *aiA;
    MeasuredAI& watchB = *aiB;
    auto attach = [&](PlayerId player, std::unique_ptr<AIPlayer> ai) {
        controller.attachAI(player, withRandomOpening(std::move(ai), options.opening,
                                                      arenaOpeningSeed(options.seed, g, player)));
    };
    attach(a, std::move(aiA));  // 和人機模式同一條路：A2a 選技能、每次 tick 決策（design §4.8）
    attach(b, std::move(aiB));
    controller.setFirstAI(arenaFirstAI(g));

    for (TimeMs now = -match.countdown; now <= kMatchLimit && !finished(controller.viewFor(a).status);
         now += kTick) {
        controller.tick(now);
    }
    const PlayerView view = controller.viewFor(a);
    watchA.finish(view);
    watchB.finish(controller.viewFor(b));

    const GameStatus aWon = a == PlayerId::Black ? GameStatus::BlackWon : GameStatus::WhiteWon;
    const GameStatus bWon = a == PlayerId::Black ? GameStatus::WhiteWon : GameStatus::BlackWon;
    double points = 0.5;
    if (view.status == aWon) {
        ++result.wins;
        points = 1.0;
    } else if (view.status == bWon) {
        ++result.losses;
        points = 0.0;
    } else {
        ++result.draws;
        if (!finished(view.status)) {
            ++result.unfinished;
        }
    }
    ++result.games;
    if (a == PlayerId::Black) {
        ++result.blackGames;
        result.blackPoints += points;
    } else {
        ++result.whiteGames;
        result.whitePoints += points;
    }
    result.a.score += view.scores[static_cast<std::size_t>(a)];
    result.b.score += view.scores[static_cast<std::size_t>(b)];
    return result;
}

void addSide(SideStats& total, const SideStats& game) {
    total.score += game.score;
    total.skillUses += game.skillUses;
    for (const auto& [reason, count] : game.rejections) {
        total.rejections[reason] += count;
    }
    total.decisions += game.decisions;
    total.totalDecideMs += game.totalDecideMs;
    total.maxDecideMs = std::max(total.maxDecideMs, game.maxDecideMs);
    total.cpuMs.insert(total.cpuMs.end(), game.cpuMs.begin(), game.cpuMs.end());
}

void addGame(ArenaResult& total, const ArenaResult& game) {
    total.games += game.games;
    total.wins += game.wins;
    total.losses += game.losses;
    total.draws += game.draws;
    total.unfinished += game.unfinished;
    total.blackGames += game.blackGames;
    total.blackPoints += game.blackPoints;
    total.whiteGames += game.whiteGames;
    total.whitePoints += game.whitePoints;
    addSide(total.a, game.a);
    addSide(total.b, game.b);
}

}  // namespace

std::unique_ptr<AIPlayer> withRandomOpening(std::unique_ptr<AIPlayer> inner, int stones, std::uint32_t seed) {
    return std::make_unique<RandomOpeningAI>(std::move(inner), stones, seed);
}

std::uint32_t arenaOpeningSeed(std::uint32_t seed, int game, PlayerId player) {
    std::seed_seq sequence{seed, static_cast<std::uint32_t>(game / kGamesPerOpening),
                           static_cast<std::uint32_t>(player)};
    std::array<std::uint32_t, 1> out{};
    sequence.generate(out.begin(), out.end());
    return out[0];
}

ArenaResult runArena(const ArenaOptions& options, MatchMode mode) {
    const auto count = static_cast<std::size_t>(std::max(options.games, 0));
    std::mt19937 rng(options.seed);  // 第 g 場的 seed 由 --seed 與 g 決定，開跑前先全部取好
    std::vector<std::array<std::uint32_t, 2>> seeds(count);
    for (auto& [seedA, seedB] : seeds) {
        seedA = rng();
        seedB = rng();
    }

    std::vector<ArenaResult> games(count);
    std::atomic<std::size_t> next{0};
    auto work = [&] {
        for (std::size_t g = next++; g < count; g = next++) {
            games[g] = playGame(options, mode, static_cast<int>(g), seeds[g]);
        }
    };
    std::vector<std::thread> helpers;
    for (std::size_t i = 1; i < std::min(static_cast<std::size_t>(std::max(options.jobs, 1)), count); ++i) {
        helpers.emplace_back(work);
    }
    work();
    for (std::thread& helper : helpers) {
        helper.join();
    }

    ArenaResult result;
    result.openingPoints.resize((count + kGamesPerOpening - 1) / kGamesPerOpening);
    for (std::size_t g = 0; g < count; ++g) {
        addGame(result, games[g]);  // 依場次順序合併，結果和 jobs 無關
        result.openingPoints[g / kGamesPerOpening] += games[g].points();
    }
    return result;
}

RateInterval winRate(double points, int games) {
    if (games <= 0) {
        return {0.0, 0.0, 0.0};
    }
    const double rate = points / games;
    const double margin = kZ95 * std::sqrt(rate * (1.0 - rate) / games);
    return {rate, std::max(0.0, rate - margin), std::min(1.0, rate + margin)};
}

RateInterval openingWinRate(const std::vector<double>& openingPoints, int games) {
    double points = 0.0;
    for (double p : openingPoints) {
        points += p;
    }
    if (openingPoints.size() < 2) {
        return winRate(points, games);
    }
    const double rate = points / games;
    double squares = 0.0;
    int left = games;
    for (double p : openingPoints) {
        const int size = std::min(left, kGamesPerOpening);  // 最後一個開局可以不滿
        left -= size;
        const double deviation = p - rate * size;
        squares += deviation * deviation;
    }
    const double count = static_cast<double>(openingPoints.size());
    const double margin = kZ95 * std::sqrt(count / (count - 1.0) * squares) / games;
    return {rate, std::max(0.0, rate - margin), std::min(1.0, rate + margin)};
}

float percentile(std::vector<float> values, double p) {
    if (values.empty()) {
        return 0.0f;
    }
    const double count = static_cast<double>(values.size());
    const double rank = std::clamp(std::ceil(p * count - 1e-6), 1.0, count);  // 減 1e-6 抵銷浮點誤差
    const auto nth = values.begin() + static_cast<std::ptrdiff_t>(rank) - 1;
    std::nth_element(values.begin(), nth, values.end());
    return *nth;
}

std::string formatResult(const ArenaOptions& options, MatchMode mode, const ArenaResult& r) {
    const RateInterval total =
        r.openingPoints.empty() ? winRate(r.points(), r.games) : openingWinRate(r.openingPoints, r.games);
    const double games = std::max(r.games, 1);
    char buffer[512];
    std::string text;

    std::snprintf(buffer, sizeof buffer, "== %s | A=%s 對 B=%s | 技能 %s | %d 場 | seed %u | 開局 %d 子隨機%s ==\n", modeName(mode),
                  engineName(options.a), engineName(options.b), skillName(options.skill), r.games, options.seed, options.opening,
                  ((options.reserve ? " | R " + std::to_string(*options.reserve) : std::string()) +
                   (options.vcfMargin ? " | vcf-margin " + std::to_string(*options.vcfMargin) : std::string()) +
                   (options.reaction ? " | reaction " + std::to_string(*options.reaction) : std::string()) +
                   (options.jobs > 1 ? " | jobs " + std::to_string(options.jobs) : std::string()) +
                   (options.timing ? std::string(" | timing ") + timingName(*options.timing) : std::string()))
                      .c_str());
    text += buffer;
    std::snprintf(buffer, sizeof buffer, "A 方：勝 %d 負 %d 和 %d  勝率 %s（95%% 信賴區間 %s–%s，和局算半場）\n", r.wins,
                  r.losses, r.draws, percent(total.rate).c_str(), percent(total.low).c_str(),
                  percent(total.high).c_str());
    text += buffer;
    std::snprintf(buffer, sizeof buffer, "  執黑 %s（%d 場）  執白 %s（%d 場）\n",
                  percent(winRate(r.blackPoints, r.blackGames).rate).c_str(), r.blackGames,
                  percent(winRate(r.whitePoints, r.whiteGames).rate).c_str(), r.whiteGames);
    text += buffer;
    std::snprintf(buffer, sizeof buffer, "  平均分 A %.1f : B %.1f  平均技能次數 A %.2f : B %.2f\n", r.a.score / games,
                  r.b.score / games, r.a.skillUses / games, r.b.skillUses / games);
    text += buffer;
    text += "  被拒絕的請求：A " + rejectionText(r.a) + "；B " + rejectionText(r.b) + "\n";
    std::snprintf(buffer, sizeof buffer, "  沒有結束的場數：%d\n", r.unfinished);
    text += buffer;
    std::snprintf(buffer, sizeof buffer, "  decide %s：A 99.99 百分位 %.2f ms 最長 %.2f ms；B 99.99 百分位 %.2f ms 最長 %.2f ms\n",
                  kCpuTimeLabel, percentile(r.a.cpuMs, kDecidePercentile), percentile(r.a.cpuMs, 1.0),
                  percentile(r.b.cpuMs, kDecidePercentile), percentile(r.b.cpuMs, 1.0));
    text += buffer;
    std::snprintf(buffer, sizeof buffer, "  decide 實際時間：A 平均 %.3f ms 最長 %.2f ms；B 平均 %.3f ms 最長 %.2f ms\n",
                  r.a.decisions ? r.a.totalDecideMs / r.a.decisions : 0.0, r.a.maxDecideMs,
                  r.b.decisions ? r.b.totalDecideMs / r.b.decisions : 0.0, r.b.maxDecideMs);
    text += buffer;
    return text;
}
