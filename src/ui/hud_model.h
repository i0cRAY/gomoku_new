#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/config.h"
#include "core/player_view.h"
#include "core/types.h"

// HUD 要顯示的數值與文字（純計算，不依賴 Qt，方便測試）。只使用自己的 PlayerView（spec E5）。

// E6：每格的填滿比例 0.0–1.0。前 energy 格填滿，下一格依回能比例部分填滿；滿格時全部填滿
std::vector<double> energySegments(const PlayerView&, int maxEnergy);
// U2：下子間隔是否已過
bool isPlaceReady(const PlayerView&);

// U2、S3：技能是否可以使用（能量 ≥ 該技能的消耗；摧毀還沒用過）
bool isSkillAvailable(const PlayerView&, const SkillConfig&);
// U2：「可使用（消耗 N 格）」或「能量不足（需要 N 格）」；摧毀已用過時為空字串
std::string skillStatusText(const PlayerView&, const SkillConfig&);
// U2：霸道剩餘次數、摧毀是否已用；其他技能為空字串
std::string skillDetailText(const PlayerView&);
// U2：技能按鈕能不能按。摧毀用過後變灰；能量不足時仍可按，由 GameController 拒絕並提示（U5）
bool isSkillButtonEnabled(const PlayerView&);
// U3：選目標模式的提示文字（炸彈、摧毀的範圍取自設定）
std::string targetingPrompt(SkillId, const SkillConfig&);

// 資訊欄最上方的標題：caption 是小字說明，value 是大字，detail 沒有時為空字串
struct PanelHeadline {
    std::string caption;
    std::string value;
    std::string detail;
};
// U8：進行中顯示剩餘時間（m:ss，無條件進位到秒；延長賽標示「延長賽」，W10）或目標分數
// G2：倒數中顯示 3、2、1；U6：結束後顯示勝負，用盤面分決勝時（W11）附上雙方盤面分
// N6、N8：notice 是「對手已離開」或「連線中斷」，沒有時傳空字串
PanelHeadline panelHeadline(const PlayerView&, const std::string& notice);
// U2、U8：「黑方（你）」、「白方（AI）」、「白方（對手）」；雙方都在本機時（M3）只有「黑方」、「白方」
std::string sideLabel(PlayerId side, const std::vector<PlayerId>& localPlayers, std::optional<PlayerId> aiPlayer);

std::string rejectReasonText(RejectReason);  // U5
std::string skillName(SkillId);
