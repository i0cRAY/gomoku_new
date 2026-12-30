#pragma once

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "app/game_events.h"
#include "core/ai_player.h"
#include "core/board.h"
#include "core/config.h"
#include "core/energy_manager.h"
#include "core/player_state.h"
#include "core/player_view.h"
#include "core/skill_system.h"
#include "core/types.h"
#include "core/zone_map.h"

// 唯一可以修改遊戲狀態的地方（spec G、P、W、SZ、SX）。雙方完整的 PlayerState 不對外公開，
// 外部一律透過 viewFor 取得 PlayerView（spec E5）。
// 純 C++：事件經由輸出埠 GameEvents 通知外層（design §2.2、§4.6）。
class GameController {
public:
    // events：唯一的聽眾，nullptr 表示沒人聽；必須比 GameController 活得久
    explicit GameController(MatchConfig, GameEvents* events = nullptr);

    void selectSkill(PlayerId, SkillId);             // 技能選擇階段、尚未確定時才有效（spec S1、G1a）
    void confirmSkill(PlayerId);                     // 未選技能時忽略；雙方都確定後進入倒數，對局時間從 −3000 起算（spec G2）
    ActionResult submit(const Action&, TimeMs now);  // 依 spec P1 / SB4 / SZ5 / SX4 的順序檢查
    void tick(TimeMs now);                           // 推進倒數、能量、時限與延長賽（W7、W10）、禁區到期與 AI
    PlayerView viewFor(PlayerId) const;
    // G4、G4a：任何狀態都可呼叫。保留設定與上一局的技能選擇，其餘全部重置並回到技能選擇
    void restart();
    void abort();  // G4a、G4b、W5：狀態變成 Aborted，不計勝負；已結束時忽略
    // M1：由 AI 操作這一方。技能選擇階段自動選技能並確定（A2a）；對局中每次 tick 決策，
    // 動作一律經過 submit（A1），AI 只拿得到 viewFor(這一方)（A3、E5）
    void attachAI(PlayerId, std::unique_ptr<AIPlayer>);
    // 兩方都是 AI 時，每局一開始先決策的一方，預設黑方；開局前呼叫（design §4.8）
    void setFirstAI(PlayerId);

private:
    void advanceTo(TimeMs now);
    void startMatch();
    void initPlayers();  // 開局能量、所選技能、S4 冷卻（對局時間 0 起算）
    void letAIChooseSkill(PlayerId);
    void runAIs(TimeMs now);
    ActionResult submitPlace(const PlaceAction&, TimeMs now);
    ActionResult submitSkill(const SkillAction&, TimeMs now);
    ActionResult reject(PlayerId, RejectReason, std::optional<Pos>);
    void clearLines(PlayerId, Pos last);  // W1、W2、W6
    void finish(GameStatus);
    void finishByScore();  // W4、W7、W9、W11
    TimeMs matchEnd() const { return config.timeLimit + (overtime ? config.overtime : 0); }  // W7、W10
    bool isTimeLimited() const { return config.mode == MatchMode::TimeLimit; }
    std::array<int, 2> scores() const { return {players[0].score, players[1].score}; }

    static std::size_t indexOf(PlayerId p) { return static_cast<std::size_t>(p); }
    PlayerState& state(PlayerId p) { return players[indexOf(p)]; }
    const PlayerState& state(PlayerId p) const { return players[indexOf(p)]; }

    GameEvents& events;  // 建構時傳 nullptr 時是一個什麼都不做的實作
    MatchConfig config;
    EnergyManager energy;
    SkillSystem skills;
    Board board;
    ZoneMap zones;
    GameStatus status = GameStatus::SkillSelect;
    std::array<PlayerState, 2> players{};
    std::array<std::optional<SkillId>, 2> selectedSkill{};
    std::array<bool, 2> confirmed{};
    std::array<bool, 2> skillRevealed{};  // 是否已經用過技能（S1：用過後對手才知道）
    TimeMs lastTime = 0;  // 最後一次推進到的對局時間
    std::vector<ClearedLine> lastClearedLines;
    bool overtime = false;                          // W10
    std::optional<std::array<int, 2>> boardScores;  // W11：用盤面分決勝時才有值
    std::array<std::unique_ptr<AIPlayer>, 2> ais{};
    PlayerId openingAI = PlayerId::Black;  // 每局一開始先決策的一方
    PlayerId firstAI = PlayerId::Black;    // 兩方都是 AI 時，這次 tick 先決策的一方（design §4.8）
};
