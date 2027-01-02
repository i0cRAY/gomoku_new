#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/board.h"
#include "core/config.h"
#include "core/types.h"

// 主選單、技能選擇與結果畫面的文字與選項（純計算，不依賴 Qt，方便測試）

std::vector<TimeMs> regenIntervalOptions();     // G1：500–10000 ms，500 的倍數
std::size_t defaultRegenIntervalIndex();        // 預設值（MatchConfig 的 regenInterval）在選項中的位置
std::string regenIntervalLabel(TimeMs interval);
constexpr int kMinTargetScore = 5;    // G1b：達分模式的目標分數範圍 ⚠️待確認
constexpr int kMaxTargetScore = 100;
std::vector<TimeMs> timeLimitOptions();         // G1b：5、3、1 分鐘與 3 秒（展示延長賽用）
std::size_t defaultTimeLimitIndex();
std::string timeLimitLabel(TimeMs);
std::string matchModeLabel(MatchMode);
std::vector<SkillId> skillOptions();            // U7：開放的技能，依顯示順序（炸彈暫停使用，S1b）
std::string skillDescription(SkillId, const SkillConfig&);  // U7：效果說明與冷卻時間
// U7：效果示意圖。用 board 左上角的 size × size 格，zone 是黑方禁區；各技能的 size 相同
struct SkillDiagram {
    int size = 0;
    Board board;
    std::vector<Pos> zone;
};
SkillDiagram skillDiagram(SkillId, const SkillConfig&);
std::string countdownText(TimeMs remaining);    // G2：3、2、1
std::string resultText(GameStatus);             // U6：勝方或和局；未結束時為空字串
bool isFinished(GameStatus);
