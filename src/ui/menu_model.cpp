#include "ui/menu_model.h"

#include <algorithm>

#include "ui/board_overlay.h"

namespace {

constexpr TimeMs kMinRegenInterval = 500;   // spec §4
constexpr TimeMs kMaxRegenInterval = 10000;
constexpr TimeMs kRegenIntervalStep = 500;
constexpr TimeMs kMsPerSecond = 1000;
constexpr TimeMs kMsPerTenth = 100;
constexpr TimeMs kMsPerMinute = 60000;
constexpr TimeMs kOvertimeDemoLimit = 3000;  // G1b：展示延長賽用的 3 秒

// 1500 → "1.5 秒"、2000 → "2 秒"
std::string secondsText(TimeMs ms) {
    std::string text = std::to_string(ms / kMsPerSecond);
    const TimeMs tenths = (ms % kMsPerSecond) / kMsPerTenth;
    if (tenths != 0) {
        text += "." + std::to_string(tenths);
    }
    return text + " 秒";
}

}  // namespace

std::vector<TimeMs> regenIntervalOptions() {
    std::vector<TimeMs> options;
    for (TimeMs t = kMinRegenInterval; t <= kMaxRegenInterval; t += kRegenIntervalStep) {
        options.push_back(t);
    }
    return options;
}

std::size_t defaultRegenIntervalIndex() {
    const auto options = regenIntervalOptions();
    const auto it = std::find(options.begin(), options.end(), MatchConfig{}.regenInterval);
    return static_cast<std::size_t>(it - options.begin());
}

std::string regenIntervalLabel(TimeMs interval) {
    return secondsText(interval);
}

std::vector<TimeMs> timeLimitOptions() {
    return {5 * kMsPerMinute, 3 * kMsPerMinute, 1 * kMsPerMinute, kOvertimeDemoLimit};
}

std::size_t defaultTimeLimitIndex() {
    const auto options = timeLimitOptions();
    const auto it = std::find(options.begin(), options.end(), MatchConfig{}.timeLimit);
    return static_cast<std::size_t>(it - options.begin());
}

std::string timeLimitLabel(TimeMs limit) {
    if (limit < kMsPerMinute) {
        return secondsText(limit);
    }
    return std::to_string(limit / kMsPerMinute) + " 分鐘";
}

std::string matchModeLabel(MatchMode mode) {
    return mode == MatchMode::TimeLimit ? "限時" : "達分";
}

std::vector<SkillId> skillOptions() {
    return {kOpenSkills.begin(), kOpenSkills.end()};  // S1b：炸彈暫停使用
}

std::string skillDescription(SkillId skill, const SkillConfig& config) {
    const std::string cost = "消耗 " + std::to_string(config.costOf(skill)) + " 格能量";  // U7、S2
    switch (skill) {
        case SkillId::Bomb: {
            const std::string side = std::to_string(config.bombSize);
            return "清掉以目標為左上角 " + side + "×" + side + " 範圍內\n雙方的棋子\n" + cost;
        }
        case SkillId::Dominate: {
            const std::string side = std::to_string(config.zoneRadius * 2 + 1);
            return "接下來 " + std::to_string(config.dominateStones) + " 顆棋子的周圍 " + side + "×" + side +
                   "\n對手 " + secondsText(config.zoneDuration) + "內不能下\n" + cost;
        }
        case SkillId::Destroy: {
            const int side = config.destroyRadius * 2 + 1;
            return "清空 " + std::to_string(side) + "×" + std::to_string(side) +
                   " 區域，被清空的格子整局不能再下\n每局一次，" + cost;
        }
    }
    return {};
}

SkillDiagram skillDiagram(SkillId skill, const SkillConfig& config) {
    SkillDiagram diagram;
    const int half = std::max(config.zoneRadius, config.destroyRadius) + 1;  // 範圍外留一圈
    diagram.size = half * 2 + 1;
    const Pos center{half, half};
    // 範圍外的兩顆棋子，表示不受影響
    diagram.board.set({0, 1}, Cell::White);
    diagram.board.set({diagram.size - 1, diagram.size - 2}, Cell::Black);

    const auto area = [&](int radius) { return areaCells(center, SkillArea{radius, radius}); };
    if (skill == SkillId::Dominate) {
        diagram.board.set(center, Cell::Black);
        for (Pos p : area(config.zoneRadius)) {
            if (p != center) {  // SZ2：不含中心
                diagram.zone.push_back(p);
            }
        }
    } else if (skill == SkillId::Destroy) {
        for (Pos p : area(config.destroyRadius)) {
            diagram.board.set(p, Cell::Destroyed);
        }
    }
    return diagram;
}

std::string countdownText(TimeMs remaining) {
    return std::to_string((std::max<TimeMs>(remaining, 0) + kMsPerSecond - 1) / kMsPerSecond);
}

std::string resultText(GameStatus status) {
    switch (status) {
        case GameStatus::BlackWon: return "黑方獲勝";
        case GameStatus::WhiteWon: return "白方獲勝";
        case GameStatus::Draw: return "和局";
        case GameStatus::Aborted: return "連線中斷";
        default: return {};
    }
}

bool isFinished(GameStatus status) {
    return status == GameStatus::BlackWon || status == GameStatus::WhiteWon || status == GameStatus::Draw ||
           status == GameStatus::Aborted;
}
