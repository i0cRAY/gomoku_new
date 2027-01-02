

> 本文件說明「怎麼做」：架構、類別介面、資料流。規則細節以 `docs/spec.md` 為準。

---

## 1. 技術選型

|項目|選擇|
|---|---|
|語言|C++17|
|GUI / 網路|Qt 6（Core、Widgets、Network）|
|建置|CMake ≥ 3.21|
|測試|GoogleTest（用 CMake `FetchContent` 取得）|
|版本控制 / CI|Git、GitHub Actions|

---

## 2. 架構

```mermaid
%%{init: {"flowchart": {"useMaxWidth": true}}}%%
flowchart TD
    subgraph UI[介面層 src/ui]
        direction LR
        View[棋盤顯示<br/>BoardView]
        HUD[能量條／技能列<br/>HudView]
    end
    subgraph CTRL[控制層 src/app]
        direction LR
        Clock[計時器<br/>GameClock]
        GC[遊戲流程<br/>GameController]
    end
    subgraph LOGIC[邏輯層 src/core]
        Rule[規則判斷<br/>RuleChecker]
        Energy[能量管理<br/>EnergyManager]
        Skill[技能系統<br/>SkillSystem]
        AI[AI 引擎<br/>AIEngine]
    end
    subgraph NET[網路 src/net]
        Net[網路連線<br/>NetworkManager]
    end
    subgraph DATA[資料層 src/core]
        Board[棋盤狀態<br/>Board 15×15<br/>含已摧毀的格子、禁區]
        PS[玩家狀態<br/>PlayerState]
    end

    View -->|"下子請求 (x, y)"| GC
    HUD -->|使用技能| GC
    GC -.->|"signal：狀態更新"| UI
    Clock -.->|tick| GC
    GC --> Rule
    GC --> Energy
    GC --> Skill
    GC --> AI
    GC -->|送出行動| Net
    Net -.->|對手行動| GC
    Rule --> Board
    Skill -->|炸彈／摧毀／禁區| Board
    AI --> Board
    AI --> PS
    Energy --> PS
```

實線：呼叫（上層依賴下層）　虛線：signal 通知

### 2.1 分層規則（必須遵守）

|層|目錄|可以依賴|不可以依賴|
|---|---|---|---|
|邏輯層 + 資料層|`src/core`|C++ 標準函式庫|**任何 Qt**、系統時間、亂數裝置|
|網路|`src/net`|`src/core`、QtCore、QtNetwork|QtWidgets|
|控制層|`src/app`|`src/core`、`src/net`、QtCore|QtWidgets|
|平台|`src/platform`|`src/core`、QtCore|`src/app`、`src/net`、`src/ui`、QtWidgets|
|組裝|`src/compose`|`src/core`、`src/app`、`src/net`、`src/platform`、QtCore、QtNetwork|`src/ui`、QtWidgets|
|介面層|`src/ui`|以上全部、QtWidgets|—|

原本的架構圖把 NetworkManager 畫在邏輯層。因為它需要 QtNetwork，實作上獨立放在 `src/net`，好讓 `src/core` 維持完全不依賴 Qt。

這樣分層的好處：`src/core` 是純 C++，時間和亂數都從外部傳入，所以測試完全可以重現，也不需要開視窗。

`src/platform`（`gomoku_platform`）放 core 介面的 Qt 實作，例如 `QtClock`（§4.7）；正式程式由組裝根建立，測試可以單獨連結它而不必帶進 QtWidgets。

`src/compose`（`gomoku_compose`）放 `SessionFactory`（§4.11）：建立 Session、NetworkManager，注入時鐘與 AI seed。組裝根是 `src/main.cpp`：依序建立 `QtClock`、`SessionFactory`、`MainWindow`，宣告順序保證時鐘比 Session 活得久。

QtWidgets 的限制由連結設定保證：`gomoku_app`、`gomoku_net`、`gomoku_platform`、`gomoku_compose` 沒有連結 `Qt6::Widgets`，include 了也編譯不過。

### 2.2 Clean Architecture 對照與已知違規

同心圓由內到外，依賴只能由外往內：

|圈|類別|目錄|
|---|---|---|
|Entities|Board、RuleChecker、EnergyManager、SkillSystem、ZoneMap、AIEngine、PlayerState、PlayerView、設定|`src/core`|
|Use Cases|GameController（輸出埠 `GameEvents`）|`src/app`|
|Interface Adapters|LocalSession、HostSession、RemoteSession、protocol、HudModel、MenuModel、BoardInput、BoardGeometry|`src/app`、`src/net`、`src/ui`|
|Frameworks & Drivers|Qt 畫面元件、NetworkManager、QtClock、SessionFactory|`src/ui`、`src/net`、`src/platform`、`src/compose`|

§2.1 只禁止 `src/app` 依賴 QtWidgets。依 Clean Architecture，`src/app`（Use Cases 與 Adapters）也不該直接依賴 Qt 和具體的網路實作，這一條是目標，現有的違規列在白名單裡，由 Phase 8 逐項移除。

**架構守門測試**（`tests/arch/`，在 ctest 裡跑）逐檔掃描 `src/` 的 `#include` 與程式碼：

|編號|規則|
|---|---|
|AR1|`src/core` 不得 include Qt（`<Q…>`）、`app/`、`net/`、`ui/`|
|AR2|`src/core` 不得使用 `std::random_device`、`system_clock`、`steady_clock`、`high_resolution_clock`（註解與字串不算）|
|AR3|`src/net` 不得 include `app/`、`ui/`|
|AR4|`src/app` 不得 include `ui/`|
|AR5|`src/app` 不得 include Qt（`<Q…>`）或 `net/`（Clean Architecture 目標）|
|AR7|`src/platform` 不得 include `app/`、`net/`、`ui/`|
|AR8|`src/compose` 不得 include `ui/`|
|AR9|`src/ui` 不得 include `net/`、`platform/`、`app/local_session.h`、`app/host_session.h`、`app/remote_session.h`（組裝交給 `src/compose`）|
|AR10|`src/core/player_view.h` 不得 include `core/player_state.h`（E5：自己的狀態只用 `SelfView` 穿過邊界）|
|AR6|違規必須和白名單 `tests/arch/architecture_allowlist.txt` 完全一致：白名單以外的違規失敗；白名單裡已經不存在的違規也失敗，要把那一行刪掉|

白名單每行一項：檔案、被 include 的標頭、預計由哪一項修掉（`R2`–`R5`）或 `接受`。違規數 = 白名單中不是 `接受` 的行數，只能減少。

目前的違規（2026-12，R5 之後共 0 項，另有 1 項接受）：

|檔案|include|原因|預計|
|---|---|---|---|
|`app/game_session.h`|`QObject`|UI 用 Qt signal 接收 Session 的通知|接受|

不靠 include 檢查、另外追蹤的缺口：


接受的取捨：`GameSession` 是 `QObject`（UI 用 signal 接收通知最自然）；`protocol` 用 `QJson`（`src/net` 本來就屬於外圈）；`PlayerView` 直接帶 `Board`（只有公開資訊的值物件，AI 需要它的方法來模擬下子）。

`PlayerView` 不帶 `PlayerState`，自己的狀態改用邊界專用的 `SelfView`（R6），由 `viewFor` 逐欄填入；守門測試 AR10 確保 `player_view.h` 不 include `player_state.h`。

---

## 3. 核心型別（`src/core/types.h`）

```cpp
using TimeMs = std::int64_t;              // 對局時間（毫秒），由呼叫端傳入

enum class PlayerId : std::uint8_t { Black = 0, White = 1 };
inline PlayerId opponent(PlayerId p);

enum class Cell : std::uint8_t { Empty, Black, White, Destroyed };   // spec B2、B4

struct Pos { int x; int y; };             // 0–14

enum class SkillId : std::uint8_t { Bomb, Dominate, Destroy };   // spec S1（加速已刪除）

enum class RejectReason : std::uint8_t {
    GameNotRunning, OutOfBoard, DestroyedCell, Occupied, RestrictedZone,
    PlaceCooldown, NoEnergy, SkillNotOwned, SkillUsedUp, InvalidTarget   // 技能沒有冷卻，能量不足一律 NoEnergy（spec S3）
};

// 玩家送出的請求
struct PlaceAction { PlayerId player; Pos pos; };
struct SkillAction { PlayerId player; SkillId skill; std::optional<Pos> target; };
using Action = std::variant<PlaceAction, SkillAction>;

// 請求的結果
struct ActionResult {
    bool accepted;
    std::optional<RejectReason> reason;   // accepted == false 時才有值
};

// Aborted：斷線（W5）或中途中止（G4a、G4b），不計勝負
enum class GameStatus : std::uint8_t { SkillSelect, Countdown, Running, BlackWon, WhiteWon, Draw, Aborted };

enum class MatchMode : std::uint8_t { TimeLimit, ScoreTarget };   // spec G1b

// 一條被消除的連線（spec W1、W6、U11）
struct ClearedLine {
    PlayerId owner;
    std::vector<Pos> stones;   // 長度即得分（W2）
};

// 霸道產生的禁區格（spec SZ2–SZ4），公開資訊
struct ZoneCell {
    Pos pos;
    PlayerId owner;            // 產生禁區的玩家；限制的是對手
    TimeMs expiresAt;          // 對局時間 ≥ expiresAt 時失效
};
```

### 3.1 設定（`src/core/config.h`）

所有數值集中在這裡，程式其他地方不寫魔術數字。

```cpp
struct SkillConfig {
    int bombCost = 1;                    // spec S2：各技能的能量消耗，沒有冷卻（目前三項都是 1）
    int dominateCost = 1;
    int destroyCost = 1;
    int bombSize = 2;                    // spec SB3：以目標為左上角的 2×2
    int dominateStones = 3;              // spec SZ1
    TimeMs zoneDuration = 3000;          // spec SZ2
    int zoneRadius = 1;                  // spec SZ2：中心 ±1 的 3×3，不含中心
    int destroyRadius = 2;               // spec SX2：5×5 = 中心 ±2
    int costOf(SkillId) const;           // spec S2：規則檢查、HUD、AI 共用
};

struct AIConfig {
    TimeMs reactionTime = 350;           // spec A2，不分難度
    double defenseWeight = 0.8;          // spec A10
    double leadingDefenseWeight = 1.2;   // spec A21：限時模式領先 scoreGap 分以上
    double trailingDefenseWeight = 0.5;  // spec A21：限時模式落後 scoreGap 分以上
    int scoreGap = 5;                    // spec A21
    TimeMs boardScoreWindow = 3000;      // spec A22：延長賽剩多久以內搶盤面分
    int destroyMinGain = 6;              // spec A8b：主動摧毀的最低「對手子 − 己方子」
    bool useSkills = true;               // spec §11：false 只給 ai_arena 的無技能跑分
    int reserveLead = 0;                 // spec A15：R = 推算的對手能量 + reserveLead
    int reserveEnergy = 1;               // spec A15：R 的下限
    int reserveMax = 6;                  // spec A15：R 的上限
    bool countOpponentDestroy = true;    // spec A14a：對手可能還能用摧毀時視為能應對
    int vcfMaxDepth = 8;                 // spec §8.7：連續衝四最多幾子
    int vcfNodeLimit = 1000;             // spec §8.7：每次決策最多檢查幾個盤面
    int vcfDefenseMargin = 1;            // spec A20：對手推算能量 ≥ L₀ − margin 時才擋
};

// spec W11：盤面分，只用來決勝 ⚠️待確認
struct BoardScoreConfig {
    int four = 2;   // 剛好連續 4 子
    int three = 1;  // 剛好連續 3 子
};

struct MatchConfig {
    TimeMs regenInterval = 2000;         // spec §4：500–10000 且為 500 的倍數，不合法時 assert（UI 只提供合法值）
    int maxEnergy = 10;
    int startEnergy = 3;                 // spec §4
    TimeMs placeCooldown = 500;          // spec §5
    TimeMs countdown = 3000;             // spec G2
    int minLineLength = 5;               // spec W1
    MatchMode mode = MatchMode::TimeLimit;   // spec G1b ⚠️待確認
    TimeMs timeLimit = 180000;           // 限時模式：60000／180000／300000，以及展示延長賽用的 3000
    int targetScore = 20;                // 達分模式：5–100 ⚠️待確認
    TimeMs overtime = 60000;             // spec W10：限時模式同分時的延長賽長度 ⚠️待確認
    BoardScoreConfig boardScore;         // spec W11
    bool showAiInfo = false;             // spec M1a，僅 M1 使用，只影響 UI
    SkillConfig skill;
    AIConfig ai;                         // 僅 M1 使用
};
```

---

## 4. 各類別職責與介面

### 4.1 Board（`src/core/board.h`）— spec B1–B3

```cpp
class Board {
public:
    static constexpr int kSize = 15;
    Cell at(Pos p) const;
    bool inBounds(Pos p) const;
    bool isEmpty(Pos p) const;
    void set(Pos p, Cell c);      // 不做規則檢查，由呼叫端負責
    bool isFull() const;          // 沒有任何 Empty 格（Destroyed 不算空格，spec W4）
    void clear();                 // 包括 Destroyed 也清掉（G4 再來一局）
};
```

`Cell::Destroyed` 對 `isEmpty` 回傳 false。

### 4.2 RuleChecker（`src/core/rule_checker.h`）— spec W1、W2、W6、B4

```cpp
class RuleChecker {
public:
    // 回傳剛下在 last 的那顆子在每個方向形成的連線（≥ minLength 顆），每個方向各一條；沒有則回傳空 vector
    // 交叉時 last 會同時出現在多條線裡（W6）
    static std::vector<std::vector<Pos>> findLines(const Board&, Pos last, int minLength);
    // spec W11：player 在盤面上的棋型分數（連四、連三），掃描整個棋盤的四個方向
    // 只算剛好連續 3、4 子的段，不看兩端；Destroyed 與對手棋子會截斷連續
    static int boardScore(const Board&, PlayerId, const BoardScoreConfig&);
};
```

只檢查 `last` 所在的四條線，不掃描整個棋盤。`Destroyed` 格與對手棋子一樣會截斷連線（B4）。

### 4.3 PlayerState（`src/core/player_state.h`）

```cpp
struct PlayerState {
    int energy;
    TimeMs regenProgress;                 // E2–E4
    std::optional<TimeMs> lastPlaceTime;  // P1-4、P4
    SkillId skill;                        // 開局前選的技能，S1
    int dominateCharges;                  // 霸道剩餘次數，SZ1–SZ2（不公開）
    bool destroyUsed;                     // 摧毀已用過，SX3
    int score;                            // W1、W2（公開，也會複製到 PlayerView::scores）
};
```

### 4.4 EnergyManager（`src/core/energy_manager.h`）— spec E1–E4

```cpp
class EnergyManager {
public:
    explicit EnergyManager(const MatchConfig&);   // 使用 regenInterval、maxEnergy
    // 把 state 從 from 推進到 to，套用回能規則
    void advance(PlayerState&, TimeMs from, TimeMs to) const;
    bool canConsume(const PlayerState&, int amount = 1) const;   // 下子 1 格、技能依 costOf（spec S2）
    void consume(PlayerState&, int amount = 1) const;
    // 下一格能量的累積比例 0.0–1.0（= regenProgress / T）；能量已滿回傳 0（spec E6）
    double nextEnergyRatio(const PlayerState&) const;
};
```

**重點：回能採「懶惰計算」**。每次處理請求前，以及每次 tick，都呼叫 `advance(上次時間, 現在)`。因此回能的正確性不受 tick 頻率影響（spec E3）。

### 4.5 SkillSystem（`src/core/skill_system.h`）— spec S1–S5、SB*、SZ*、SX*

```cpp
class SkillSystem {
public:
    explicit SkillSystem(SkillConfig);   // 定義於 config.h
    void initPlayer(PlayerState&) const;   // 開局：清掉霸道次數、摧毀已用
    // 能量檢查（S3）也在這裡：energy < costOf(skill) 時回傳 NoEnergy，位置依各技能的檢查順序
    std::optional<RejectReason> check(const SkillAction&, const PlayerState&, const Board&) const;
    // 呼叫前必須先通過 check。扣能量（S2）由呼叫端透過 EnergyManager 處理，才能套用 E4 的回能規則
    void apply(const SkillAction&, PlayerState&, Board&, ZoneMap&, TimeMs now) const;
    // 霸道：成功下子後由 GameController 呼叫；次數 > 0 時扣 1 並在 zones 加入周圍 8 格（3×3）的禁區（SZ2）
    void onPlaced(PlayerId, PlayerState&, Pos, ZoneMap&, TimeMs now) const;
};
```

`check` 第一步先比對 `action.skill == state.skill`，不同就回傳 `SkillNotOwned`（spec S1a）。各技能的檢查順序見 spec SB4、SZ5、SX4。

`EnergyManager` 的 `canConsume` / `consume` 加上「格數」參數（下子 1 格、技能 `SkillConfig::costOf(skill)` 格），兩者共用同一套扣能量與 E4 處理。

### 4.5a ZoneMap（`src/core/zone_map.h`）— spec SZ2–SZ4、SX2

```cpp
class ZoneMap {
public:
    void add(Pos, PlayerId owner, TimeMs expiresAt);  // 同一格可以有多筆，各自計時
    // pos 對 player 而言是否為禁區（存在 owner != player 且未到期的紀錄）
    bool isRestricted(Pos, PlayerId player, TimeMs now) const;
    void removeExpired(TimeMs now);
    void removeAt(Pos);                               // 摧毀時清掉該格的禁區
    std::vector<ZoneCell> active(TimeMs now) const;   // 給 PlayerView（公開資訊）
    void clear();
};
```

### 4.6 GameController（`src/app/game_controller.h`）— spec G、P、W、SZ、SX

唯一可以修改遊戲狀態的地方。純 C++（R5），事件經由輸出埠 `GameEvents` 通知外層，由 LocalSession 轉成 Qt signal。

```cpp
// src/app/game_events.h：GameController 的輸出埠，每個方法都有空的預設實作
class GameEvents {
public:
    virtual ~GameEvents() = default;
    virtual void stateChanged() {}                    // 收到後呼叫 viewFor(自己) 取資料
    virtual void actionRejected(PlayerId, RejectReason, std::optional<Pos>) {}
    virtual void linesCleared(const std::vector<ClearedLine>&) {}   // W1、U11
    virtual void gameOver(GameStatus, std::array<int, 2> scores,
                          std::optional<std::array<int, 2>> boardScores) {}   // U6；只有用盤面分決勝時才有值（W11）
    virtual void skillConfirmed(PlayerId) {}          // 只告知是誰，不透露選了什麼（S1、U7）
};

class GameController {
public:
    GameController(MatchConfig, GameEvents* events = nullptr);   // 只有一個聽眾；nullptr 表示沒人聽
    void selectSkill(PlayerId, SkillId);              // 技能選擇階段才有效（spec S1、G1a）
    void confirmSkill(PlayerId);                      // 未選技能時忽略；雙方都確定後進入倒數，對局時間從 −3000 起算（spec G2）
    ActionResult submit(const Action&, TimeMs now);   // 依 spec P1 / SB4 / SZ5 / SX4 的順序檢查
    void tick(TimeMs now);                            // 推進能量、處理倒數、時限與延長賽（W7、W10）、禁區到期與 AI
    PlayerView viewFor(PlayerId) const;               // 某位玩家看得到的資訊（spec E5）
    void restart();                                   // G4、G4a：任何狀態都可呼叫，重置後回到技能選擇
    void abort();                                     // G4a、G4b、W5：狀態變成 Aborted，不計勝負
};
```

`submit` 的步驟：

1. 把雙方 PlayerState 推進到 `now`（EnergyManager::advance）；若 `now` ≥ 時限：不同分就結束對局（W7、W9）；同分且還沒進延長賽就切換成延長賽（W10）；若 `now` ≥ 時限 + 延長時間，依分數、再依盤面分結束對局（W10、W11）
2. 依 spec 的順序檢查，失敗就通知 `GameEvents::actionRejected` 並回傳
3. 套用變更：
    - 下子：`Board::set` → `SkillSystem::onPlaced`（霸道禁區）→ `RuleChecker::findLines` → 有連線就移除棋子、加分（W1、W2、W6）、通知 `linesCleared` → 達分模式檢查 W8 → 棋盤沒有空格就結束（W4；同分時直接比盤面分，不進延長賽）
    - 技能：`EnergyManager::consume(state, costOf(skill))`（S2）→ `SkillSystem::apply`（摧毀時一併清掉範圍內的禁區）
4. 通知 `stateChanged`（結束時再通知 `gameOver`）

**資訊隱藏（spec E5）**：雙方完整的 PlayerState 只存在 GameController 內部，不對外公開。外部（UI、AI、網路）一律透過 `viewFor` 取得 `PlayerView`（定義在 `src/core/player_view.h`，因為 `src/net` 也要用，而 net 不能依賴 app）：

```cpp
struct PlayerView {
    PlayerId me;
    Board board;                         // 公開
    GameStatus status;
    TimeMs now;
    SelfView self;                       // 只有自己的狀態，只列出公開給自己的欄位（R6）
    TimeMs placeCooldownRemaining;       // 自己的下子間隔剩餘毫秒，0 表示已過（spec P1-6、P4）
    double nextEnergyRatio;              // spec E6，下一格的累積比例 0.0–1.0
    std::optional<SkillId> opponentSkillRevealed;  // 對手第一次用技能後才有值，只有名稱（spec S1）
    TimeMs countdownRemaining;           // Countdown 狀態時的剩餘毫秒（spec G2）
    // 以下為公開資訊（spec E5）
    std::array<int, 2> scores;           // 以 PlayerId 為索引（U8）
    MatchMode mode;
    TimeMs timeRemaining;                // 限時模式的剩餘毫秒（W7、U8）；延長賽中為延長賽的剩餘毫秒
    bool overtime;                       // 是否在延長賽中（W10、U8）
    std::optional<std::array<int, 2>> boardScores;   // 只有用盤面分決勝時才有值（W11、U6）
    int targetScore;                     // 達分模式的目標分數（W8、U8）
    std::vector<ZoneCell> zones;         // 未到期的禁區（SZ4、U9）
    std::vector<ClearedLine> lastClearedLines;   // 最近一次消除的連線（U11）
};
```

`PlayerView` 裡完全沒有對手的 PlayerState 欄位，所以 UI、AI、網路就算寫錯也拿不到對手的能量。開發用本機模式（M3）可以分別呼叫 `viewFor(Black)` 與 `viewFor(White)` 來同時顯示。人機模式開啟「顯示 AI 資訊」（M1a）時，由 **UI** 另外呼叫 `viewFor(AI 的顏色)` 畫第二個唯讀 HUD；AIEngine 仍然只拿到 `viewFor(AI 自己)`，與此設定無關。

**GameSession（`src/app/game_session.h`）**：UI 不直接依賴 GameController，而是依賴這個抽象介面，讓本機、主機、加入方共用同一套畫面。

```cpp
class GameSession : public QObject {
    Q_OBJECT
public:
    virtual void selectSkill(PlayerId, SkillId) = 0;
    virtual void confirmSkill(PlayerId) = 0;
    virtual void request(const Action&) = 0;          // 時間由實作自己取；結果經由 signals 回報
    virtual PlayerView viewFor(PlayerId) const = 0;
    virtual void requestRematch() = 0;                // spec G4、G4a（區網對局中為送出邀請，N9）
    virtual void answerRematch(bool accept) = 0;      // spec N9，只有區網會用到
    virtual void leave() = 0;                         // spec G4、G4a、G4b：回主選單（區網送出 leave，N8）
signals:
    void stateChanged();
    void actionRejected(PlayerId, RejectReason, std::optional<Pos>);
    void linesCleared(std::vector<ClearedLine>);
    void gameOver(GameStatus, std::array<int, 2> scores, std::optional<std::array<int, 2>> boardScores);
    void opponentReady();                             // 只告知對手已確定技能（spec S1、U7）
    void rematchRequested();                          // 對手在對局中提出重開（N9）
    void rematchDeclined();                           // 對手拒絕了我的邀請（N9）
    void opponentLeft();                              // N8
    void connectionLost();                            // N6：心跳逾時或連線斷開，畫面顯示「連線中斷」
};
```

- `LocalSession`：持有 GameController 與 GameClock（人機模式時 GameController 內含 AI）。M1、M3 用它。GameController 的事件經由內部轉接器 `ControllerEvents : GameEvents` 交給 protected virtual 的 `onStateChanged`、`onActionRejected`、`onLinesCleared`、`onGameOver`、`onSkillConfirmed`，預設轉成 GameSession 的 Qt signal（GameSession 的 signal 和 GameEvents 同名，所以不直接繼承）；HostSession 覆寫它們，先呼叫基底再送快照、通知對手準備、清除重開旗標。本機（M1、M3）的 `requestRematch` 直接呼叫 `GameController::restart()`。
- `HostSession`（`src/app/host_session.h`）：區網主機端，繼承 `LocalSession`，另外持有握手完成的 NetworkManager。主機為黑方、加入方為白方。加入方的 `select_skill`／`confirm_skill`／`request` 都進同一個 GameController（`request` 的 `player` 一律改成白方，N2），被拒絕時回 `reject`（帶原本的 `seq`）。快照：GameController 發 `stateChanged` 時送出 `viewFor(白方)`，但 tick 造成的 `stateChanged` 不送，改由每 `NetConfig::snapshotInterval`（200 ms）的定時快照負責；tick 中對局狀態改變（倒數結束、時間到）時立刻送（N4）。`linesCleared` 照轉；主機確定技能時送 `opponent_ready`。再來一局：結束後雙方都送出 `rematch` 才重開（G4）；對局中的邀請同一時間只有一個，雙方同時邀請視為彼此同意（N9）。收到 `leave` 或斷線時中止本局，發 `opponentLeft` 或 `connectionLost`。
- `RemoteSession`（`src/app/remote_session.h`）：區網加入方用。只保存最近一次快照的 PlayerView，`request` 轉成網路訊息（附遞增的 `seq`，並記住目標格，收到 `reject` 時用來給 P6 提示），不做任何判定。`viewFor` 只能取自己的顏色，所以不支援 M1a。兩次快照之間由 `extrapolate` 依本機經過的時間往前推（見 §4.9）。

### 4.7 時間來源：Clock 與 GameClock（R3）

```cpp
// src/core/clock.h：純 C++。Session 只依賴它，正式程式用 QtClock（src/platform），測試用 ManualClock
class Timer {
public:
    virtual ~Timer() = default;
    virtual void start() = 0;           // 從現在起每 interval 呼叫一次 callback
    virtual void stop() = 0;
    virtual bool isActive() const = 0;
};

class Clock {
public:
    virtual ~Clock() = default;
    virtual TimeMs now() const = 0;     // 單調遞增的毫秒數，起點不重要，只拿來算差值
    virtual std::unique_ptr<Timer> createTimer(TimeMs interval, std::function<void()> callback) = 0;
};

// src/app/game_clock.h：純 C++，把 Clock 的時間換成對局時間
class GameClock {
public:
    static constexpr TimeMs kTickInterval = 50;
    explicit GameClock(Clock&);
    void start(TimeMs startAt);   // 從 startAt 起算（倒數開始時傳 −3000，spec G2），之後每 50 ms 呼叫 onTick
    void stop();
    bool isRunning() const;
    TimeMs now() const;
    std::function<void(TimeMs now)> onTick;
};
```

- **QtClock**（`src/platform/qt_clock.h`）：`now()` 用 `QElapsedTimer`，`createTimer` 包一個 `QTimer`。整個程式共用一個，由 MainWindow 擁有。
- **Session**：LocalSession、HostSession、RemoteSession 的建構子收 `Clock&`（必須比 Session 活得久）。LocalSession 用它建立 GameClock；HostSession 用它建立定時快照的 Timer（N4）；RemoteSession 用 `now()` 記錄收到快照的時間、用 Timer 定時刷新畫面（§4.9 的推算）。
- **測試**：Session 的測試用 `tests/app/manual_clock.h`：`advance(ms)` 依時間順序同步觸發這段時間內所有到期的 Timer，不必等待，結果是精確值。GameController 的測試照舊直接以指定的時間呼叫 `tick(t)` 和 `submit(a, t)`。`ai_arena` 不用 Clock，自己以 `GameClock::kTickInterval` 推進時間。

### 4.8 AIEngine（`src/core/ai_engine.h`）— spec A1–A22

```cpp
enum class Pattern { Five, OpenFour, Four, OpenThree, Three, OpenTwo, Two, None };

class AIEngine {
public:
    // AIConfig、SkillConfig 與推算對手需要的回能間隔、開局能量、能量上限、下子間隔都取自 MatchConfig（spec A14）
    AIEngine(PlayerId self, const MatchConfig&, std::uint32_t seed);
    SkillId chooseSkill();   // 技能選擇階段呼叫，用同一個 seed 的亂數從開放的技能（霸道、摧毀）中隨機選（spec A2a、S1b）
    // 反應時間未到，或判斷本次不行動時，回傳 nullopt
    // 只拿得到自己的 PlayerView，讀不到對手的不公開資訊（spec A3、E5），對手的能量只能用 OpponentModel 推算；禁區從 view.zones 讀
    // 下子間隔是否已過從 view.placeCooldownRemaining 判斷
    std::optional<Action> decide(const PlayerView&);
    // 以下公開，方便單元測試
    // pos 必須是空格：回傳假設 player 下在 pos 後，dirIndex 方向最強的棋型；邊界、Destroyed 與對手棋子視為擋住（A13）
    static Pattern patternAt(const Board&, Pos, PlayerId, int dirIndex);
    double score(const Board&, Pos) const;
};
```

AIEngine 只回傳「想做的動作」，由 GameController 的 `tick` 呼叫它，再把結果丟進 `submit`。所以 AI 一定會通過和玩家相同的規則檢查（spec A1）。兩方都是 AI 時（AI 對 AI 測試），同一次 `tick` 裡兩個 AI 依序決策，後決策的一方看得到先決策的一方剛下的子。**只有兩方在同一次 `tick` 都送出動作（不論有沒有被拒絕）時，下一次 `tick` 才換對方先決策**；否則先後不變。不能改成每次 `tick` 都換：回能間隔、下子間隔都是偶數個 `tick`，每到這些時刻會永遠是同一方先（T28）。對局開始（含再來一局）由 `setFirstAI` 指定的一方先，預設黑方。亂數使用 `std::mt19937`，以建構時傳入的 seed 初始化（spec A11）。

所有「下在某格」的候選都先排除對手的禁區（spec A5a），流程圖不另外畫出。

#### OpponentModel（`src/core/opponent_model.h`）— spec A14、A14a

```cpp
class OpponentModel {
public:
    OpponentModel(PlayerId self, const MatchConfig&);
    void observe(const PlayerView&);  // A14：比對上一次的 view，記錄對手的下子、摧毀、霸道
    void reset();                     // 新的一局
    int energy() const;               // 推算的目前能量（E2–E4）
    // A14a：從最後一次 observe 起 within 毫秒內，對手最多能下幾子（反應時間當作 0）
    int placementsWithin(TimeMs within) const;
    bool mayDestroy() const;          // 對手還沒揭露技能，或揭露的是摧毀但還沒用過
    // A14a：within 內能下至少一子，或（countDestroy 時）可能還能用摧毀且能量夠
    bool canRespondWithin(TimeMs within, bool countDestroy) const;
};
```

- AIEngine 持有一個 OpponentModel。`decide` 一開始（檢查反應時間之前）先呼叫 `observe`，所以每次 tick 都會觀察（spec A14）；`newGame` 時 `reset`。
- 只用 `PlayerView` 裡的公開資訊（棋盤、`lastClearedLines`、`zones`、`opponentSkillRevealed`、`now`），型別上仍然拿不到對手的 PlayerState（spec E5）。
- 「當場連成五被消除」的子：`lastClearedLines` 和上一次觀察到的不同，且屬於對手、含有上一次是空格的格子，就算一次下子；同一批消除只算一次。
- 純 C++，可以單獨寫單元測試：直接餵一連串手寫的 PlayerView。

#### 連續衝四搜尋（`src/core/threat_search.h`）— spec §8.7、A19、A20

```cpp
struct VcfLimits {
    int maxDepth;   // 自己最多幾子
    int nodeBudget; // 還能檢查幾個盤面；搜尋時遞減，同一次決策的多次搜尋共用
};
struct VcfLine {
    std::vector<Pos> moves;       // 自己的下子（最後一子之後就能成五）
    std::vector<Pos> fivePoints;  // 每一子之後的成五點（對手被迫擋的位置；最後一項是 ≥ 2 個成五點之一）
    int length;                   // spec 的 L：自己需要的子數，含最後成五那一子
};
// 所有 L 最短的路線的第一子都要能比較，所以回傳 L 最短的全部路線（每個第一子一條）
std::vector<VcfLine> findVcf(const Board&, PlayerId, const std::vector<Pos>& excluded, VcfLimits&);
std::vector<Pos> fivePointsOf(const Board&, PlayerId);  // 五格窗口內 4 子 + 1 空格的那一格
```

- 成五點用「五格窗口」計算：枚舉所有橫、直、兩條斜線的連續五格，裡面剛好 4 顆 player 的子、1 個空格（不含對手子與已摧毀格）時，該空格就是成五點。和 `patternAt` 判斷成五的結果相同，但一個盤面只要幾 µs。
- 候選下子：能讓自己剛好有 1 個或 ≥ 2 個成五點、或直接成五的空格（同樣用窗口找：窗口內 3 子 + 2 空格時，兩個空格都是候選）。
- 深度優先搜尋，先找短的路線；`nodeBudget` 用完立刻回傳目前找到的結果。純 C++，用盤面字串直接測試。
- AIEngine 每次決策建立一個 `VcfLimits{vcfMaxDepth, vcfNodeLimit}`，A19、A19a、A20（含檢查每個候選擋點）共用同一份 budget。

#### AIPlayer 介面與基準 AI（spec §11 的 AI 強化跑分）

GameController 不直接持有 AIEngine，而是持有介面，讓對戰工具可以換成基準 AI：

```cpp
// src/core/ai_player.h
class AIPlayer {
public:
    virtual ~AIPlayer() = default;
    virtual SkillId chooseSkill() = 0;
    virtual std::optional<Action> decide(const PlayerView&) = 0;
    virtual void newGame() = 0;
};

class AIEngine : public AIPlayer { ... };  // 遊戲本體使用的 AI

// GameController
void attachAI(PlayerId, std::unique_ptr<AIPlayer>);
void setFirstAI(PlayerId);  // 兩方都是 AI 時，每局一開始先決策的一方，預設黑方；開局前呼叫
std::array<std::unique_ptr<AIPlayer>, 2> ais;
```

- `AIConfig::useSkills`（預設 `true`）：`false` 時 AI 不使用技能，`A15` 的保留能量也不考慮技能消耗，只給對戰工具的「無技能」跑分使用，遊戲本體一律是 `true`。
- `A10` 的連線潛力由 `AIEngine::potential` 計算，分數放在 `PatternScores::potential`（以五格內已有的該方棋子數為索引），由 `sideScore` 和棋型分數加在一起，所以所有依 `A10` 選點的規則都會受影響。
- `A21` 的 `w` 在每次決策開始時依 `PlayerView` 的模式與分數選定，這次決策裡所有依 `A10` 評分的規則都用同一個值。
- `A22` 用 `RuleChecker::boardScore` 計算盤面分，分數取自 `MatchConfig::boardScore`。自己下子不會改變對手的盤面分，所以只比較自己的增加量。
- `A15` 的 `R` = `clamp(OpponentModel::energy() + reserveLead, reserveEnergy, reserveMax)`，技能還能用時再和技能消耗取大的。T30 以前 `R` 固定等於 `reserveEnergy`；凍結的 `T25AI`–`T27AI` 仍照舊讀這個欄位，所以沿用名稱。對戰工具的 `--reserve R` 把上下限都設成 R，也就是固定的保留能量。
- `BaselineAI`：T24 開始時把 AIEngine（含 `useSkills`，當時的保留能量規則是已刪除的 A9a）原樣複製一份，放在 `tools/ai_arena/baseline_ai.*`，之後不修改，只有對戰工具會用到。它只依賴 `gomoku_core`，同樣遵守 core 的限制（不用 Qt、不讀系統時間）。
- `T25AI`：T25 完成時（commit `0b18323`）的 AIEngine 與 OpponentModel 原樣複製到 `tools/ai_arena/t25/`，放在 `namespace t25`，之後不修改，只有對戰工具會用到。AI 設定用 `t25::frozenConfig(useSkills)` 固定為 T25 當時的預設值（反應時間、`w`、棋型分數、`reserveEnergy = 2`、`countOpponentDestroy = true`），比賽規則（回能間隔、技能耗能等）仍取自 MatchConfig。`--reserve`、`--vcf-margin` 只影響 `new`。依賴與限制同 `BaselineAI`。
- `T26AI`、`T27AI`、`T30AI`、`T31AI`、`T32AI`、`T33AI`：做法和 `T25AI` 相同，分別是 T26（commit `f4f5094`）、T27（commit `517f8f2`）、T30（commit `0199ec7`）、T31（commit `b54f0c9`）、T32（commit `5dea50c`）、T33（commit `2f1468c`）完成時的 AIEngine、OpponentModel、threat_search，放在 `tools/ai_arena/t26/`、`t27/`、`t30/`、`t31/`、`t32/`、`t33/`。`T27AI` 的設定另外固定 `decisionTiming = Ready`；`T30AI` 再固定 `reserveLead = 1`、`reserveEnergy = 1`、`reserveMax = 6`；`T31AI` 再固定 `destroyMinGain = 6`；`T32AI` 再固定 `scores.potential`；`T33AI` 再固定 `leadingDefenseWeight = 1.2`、`trailingDefenseWeight = 0.5`、`scoreGap = 5`、`boardScoreWindow = 3000`（`reserveLead` 仍是 1）。每項 AI 任務開始前，先凍結當時的 AI 作為這項任務的對手（spec §11）。
- `tools/ai_arena`：命令列程式，連結 `gomoku_app`。每場用 GameController 加上 `attachAI` 跑，和人機模式走同一條路（tick 50 ms、兩方輪流先決策）；A 方每場輪流執黑、執白，開局先決策的一方每兩場換一次（黑、黑、白、白），所以每 4 場涵蓋所有組合，第 g 場的 seed 由 `--seed` 與 g 決定，同樣的參數一定得到同樣的結果。隨機開局（spec §11）由包在 AI 外面的 `withRandomOpening` 處理：內層 AI 決定下子時，前 `--opening N` 子（預設 2，0 為不改）換成中央 7×7 內隨機的可下空格，仍經過 `GameController::submit`；亂數 seed 由 `--seed`、⌊g ÷ 4⌋ 與棋子顏色決定，所以同一開局的 4 場一樣。95% 信賴區間以開局為單位（cluster）：`rate ± 1.96 × √(B ÷ (B − 1) × Σ(Sᵢ − rate × nᵢ)²) ÷ N`，B 是開局數，Sᵢ、nᵢ 是第 i 個開局的得分與場數；不到 2 個開局時退回以場為單位的算法。`--jobs J` 用 J 個執行緒同時跑不同的場次：所有 seed 開跑前先取好，每場各自有 GameController、AI 與統計，全部跑完後依場次順序合併，所以勝負與分數和 J 無關，只有量到的時間會受影響。每次呼叫 `decide` 都量兩種時間：CPU 時間用 POSIX 的 `clock_gettime(CLOCK_THREAD_CPUTIME_ID)`，不計程式被系統切走的時間，報 99.99 百分位數（nearest-rank，spec §11 的門檻）與最長；實際經過時間用 `std::chrono::steady_clock`，報平均與最長。沒有 `CLOCK_THREAD_CPUTIME_ID` 的平台（Windows）以實際時間代替，並在輸出標明。兩者都只在工具裡使用，不進 core。

AI 決策流程（對應 spec A4–A22，順序 A4 → A5 → A6（含 A16）→ A19 → A22 → A20 → A7 → A17 → A18 → A8b → A9（含 A15、A19a））：

```mermaid
%%{init: {"flowchart": {"useMaxWidth": true}, "themeVariables": {"fontSize": "12px"}}}%%
flowchart TD
Place{"能量 ≥ 1 且<br/>下子間隔已過？"}
Start([GameController tick]) --> Observe["A14 OpponentModel<br/>觀察這次的 view"]
Observe --> Ready{"反應時間到了？"}
Ready -->|否| End([本次不行動])
Ready -->|是| Win{"A4 自己<br/>一步成五？"}
Win -->|是| Place
Win -->|否| Threat{"A5 對手有<br/>成五點？"}
Threat -->|"1 個且能下子"| Place
Threat -->|"擋不完或不能下子"| Bomb{"選了炸彈且<br/>能量 ≥ 1？<br/>（炸彈暫停使用）"}
Bomb -->|是| UseBomb["A5c 炸彈<br/>（2×2 涵蓋威脅棋子）"]
Bomb -->|否| Destroy{"選了摧毀、能量 ≥ 1<br/>且還沒用過？"}
Destroy -->|是| UseDestroy["A5b／A8b 摧毀<br/>（對手子 − 己方子 最多）"]
Destroy -->|"否，擋不完"| BlockOne["擋威脅分降最多的<br/>那個成五點"]
Destroy -->|"否，不能下子"| End
BlockOne --> Place
Threat -->|否| Four{"A6 自己能做活四，<br/>且 A16 能接著成五？"}
Four -->|是| Place
Four -->|否| Vcf{"A19 自己有連續衝四<br/>且能量 ≥ L？"}
Vcf -->|是| Place
Vcf -->|否| Tail{"A22 延長賽剩 3 秒內、同分，<br/>且能增加盤面分？"}
Tail -->|是| Place
Tail -->|否| OppVcf{"A20 對手有連續衝四、<br/>推算能量 ≥ L₀ − 1 且擋得住？"}
OppVcf -->|是| Place
OppVcf -->|否| Three{"A7 對手<br/>有活三？"}
Three -->|是| Place
Three -->|否| Rush{"A17 能量 ≥ 3、對手 500 ms 內<br/>不能應對、能做活三？"}
Rush -->|是| Place
Rush -->|否| Snipe{"A18 能量 ≥ 2、對手 500 ms 內<br/>不能應對、能做衝四？"}
Snipe -->|是| Place
Snipe -->|否| Gain{"A8b 選了摧毀、沒用過、能量 ≥ 2<br/>且最佳差值 ≥ 6？"}
Gain -->|是| UseDestroy
Gain -->|否| Reserve{"A15 下子後能量 ≥ R（推算的對手能量，<br/>限制在 1–6），且沒有 A19a 要存的能量？"}
Reserve -->|否| End
Reserve -->|是| Eval["A9 / A10 全盤評分<br/>選最高分"]
Eval --> Place
Place -->|是| Send["回傳 Action<br/>交給 GameController::submit"]
Place -->|否| End
UseBomb --> Send
UseDestroy --> Send
Send --> End
```

### 4.9 NetworkManager（`src/net/`）— spec N1–N9

```cpp
inline constexpr quint16 kDefaultPort = 50505;   // spec N1

struct NetConfig {                  // 時間設定集中在這裡，測試可以縮短
    int heartbeatInterval = 1000;   // N6
    int timeout = 5000;             // N6
    int timeoutCheckInterval = 100;
    int snapshotInterval = 200;     // N4：主機對局中定時送快照的間隔
    int leaveGracePeriod = 1000;    // N8：送出 leave 後等對方關閉連線的最長時間
};

// src/core/transport.h：一條已經握手完成的連線（R2）。純 C++，Session 只依賴它
class Transport {
public:
    virtual ~Transport() = default;
    virtual void send(const Message&) = 0;
    virtual void sendLeave() = 0;                       // N8
    std::function<void(const Message&)> onMessage;      // hello、welcome、ping、leave 以外的訊息
    std::function<void()> onOpponentLeft;               // N8：收到 leave
    std::function<void()> onDisconnected;               // N6：心跳逾時或 socket 斷開
};

class NetworkManager : public QObject, public Transport {
    Q_OBJECT
public:
    explicit NetworkManager(NetConfig = {}, QObject* parent = nullptr);
    bool host(const MatchConfig&, quint16 port);   // QTcpServer；config 在握手時以 welcome 傳給加入方（N7）
    void join(const QHostAddress&, quint16 port);  // QTcpSocket；連上後送 hello
    bool isConnected() const;                      // 握手完成且尚未斷線
    void send(const Message&) override;            // 任何協定訊息（core/messages.h），握手完成後才送
    void sendLeave() override;                     // N8：送出 leave 後斷線，不再發 signal、不再呼叫 callback
    void close();                                  // 不通知對方、不發 signal
signals:
    void connected(MatchConfig, PlayerId yourColor);   // 握手完成
    void versionMismatch(int remoteVersion);           // N5：加入方收到版本不同的 welcome
    void messageReceived(const Message&);              // hello、welcome、ping、leave 以外的訊息
    void opponentLeft();                               // 收到 leave（N8）
    void disconnected();                               // 心跳逾時或 socket 斷開（N6）；加入方連不上主機時也會發出
};
```

`messageReceived`、`opponentLeft`、`disconnected` 發出時，同時呼叫對應的 Transport callback（有設定的話）。握手階段（`connected`、`versionMismatch`）只有 MainWindow 用 signal 接；握手完成後 NetworkManager 以 `std::unique_ptr<Transport>` 交給 HostSession／RemoteSession，Session 只認得 `Transport`，不 include `net/`（design §2.2 AR5）。

`Transport` 和訊息型別放在 `src/core`，因為 `src/app`（使用它）與 `src/net`（實作它）都只能依賴 core（比照 `core/ai_player.h`）。Session 的測試用 `tests/app/fake_transport.h`：記錄送出的訊息，直接呼叫 callback 模擬收到訊息、對手離開與斷線，不開 socket。NetworkManager 沒有測試專用的方法；它的測試用手動操作的 `QTcpSocket`／`QTcpServer` 當對手，製造真的斷線與真的沒有回應（N6）。

HostSession 的快照間隔（N4）由建構子傳入，SessionFactory 從 `NetConfig::snapshotInterval` 取值（§4.11）。

NetworkManager 只負責連線本身：主機只接受一位對手（握手完成後停止監聽，握手前多出來的連線直接關閉，N1）、握手比對版本（主機收到版本不同的 `hello` 時仍回 `welcome` 告知自己的版本，然後斷線並繼續等下一位；加入方看到版本不同就發 `versionMismatch`，N5）、心跳與逾時（N6）、`leave`（N8）。遊戲內容的訊息一律經 `send`／`messageReceived` 交給 HostSession、RemoteSession 處理。

**協定**：每則訊息是一行 JSON（以 `\n` 結尾），訊息型別定義在 `src/core/messages.h`（純 C++），編碼與解碼放在 `src/net/protocol.h/.cpp`，函式寫成純函式，方便單元測試。

|type|方向|內容|
|---|---|---|
|`hello`|加入方 → 主機|`version`（`kProtocolVersion`，整數常數，定義於 `core/messages.h`；不同就拒絕，spec N5）|
|`welcome`|主機 → 加入方|`version`、`config`（MatchConfig 中 `showAiInfo`、`ai` 以外的全部對局規則，spec N7）、`yourColor`|
|`select_skill`|加入方 → 主機|`skill`（選擇階段可多次送出，以最後一次為準）|
|`confirm_skill`|加入方 → 主機|—|
|`opponent_ready`|主機 → 加入方|—（只告知對手已確定，不透露選了什麼，spec S1）|
|`request`|加入方 → 主機|`seq`、`action`|
|`reject`|主機 → 加入方|`seq`、`reason`|
|`snapshot`|主機 → 加入方|加入方的 PlayerView：棋盤（含 Destroyed）、禁區、雙方分數、模式與剩餘時間或目標分數、是否在延長賽中、盤面分（有決勝時）、最近消除的連線、加入方自己的狀態（`self`：SelfView 的 energy、regenProgress、skill、dominateCharges、destroyUsed；不含主機方的能量與霸道次數，spec N4）|
|`linesCleared`|主機 → 加入方|被消除的連線（給 U11 動畫用；快照也會帶，這則只是讓動畫即時）|
|`ping`|雙向|—|
|`rematch`|雙向|—（對局結束後：雙方都送出後才回到技能選擇，spec G4）|
|`rematch_request`|雙向|—（倒數或進行中提出重開，spec N9）|
|`rematch_reply`|雙向|`accept`（true 時雙方回到技能選擇，false 時本局繼續）|
|`leave`|雙向|—（回主選單；送出後斷線，另一方顯示「對手已離開」，spec N8）|

`kProtocolVersion` 目前為 2（R6：快照的 `self` 拿掉 `lastPlaceTime`、`score`），之後每次規則或封包格式變更就加 1（spec N5）。

**主機端**：網路收到的 `request` 和本機玩家的操作，都進同一個 `GameController::submit`，時間一律用主機的 GameClock。 **加入方**：不執行任何規則，只把操作轉成 `request` 送出，再依收到的 `snapshot` 更新畫面。加入方使用 `RemoteSession`（見 §4.6）：只保存收到的 PlayerView，不自己判定。加入方的能量條使用快照裡的 `nextEnergyRatio`；兩次快照之間（200 ms）由本機時鐘依回能速度往上補，讓動畫連續，收到新快照時再校正。

### 4.10 介面層（`src/ui/`）

- `BoardView`（QWidget，覆寫 `paintEvent`）：畫格線、棋子、已摧毀的格子、禁區（U9）、被拒絕時的紅色閃爍、炸彈／摧毀選目標模式（預覽炸彈 2×2、摧毀 5×5）、消除連線的閃爍與「+N」（U11）。摧毀的爆炸動畫與音效（U13）：比對前後兩次 `PlayerView` 的棋盤，出現新變成 `Destroyed` 的格子時，把爆炸影格蓋在整個棋盤（含四周邊距）上播放，同時用 `QSoundEffect` 播放音效；不新增 signal、不改網路封包，本機與區網共用。影格是從綠幕素材去背得到的 PNG 序列（`resources/explosion/`），音效是同一段素材的聲音（`resources/explosion.wav`），以 Qt 資源檔編進程式；產生方式見 `scripts/make_explosion_frames.sh`。霸道禁區的大笑動畫與音效（U14）：每個禁區格子先畫該方的漸淡顏色（U9，不再顯示剩餘秒數），再疊上奶龍大笑的循環影格，所有格子共用同一個時鐘；`setView` 時 `view.zones` 從空變成非空就以 `QSoundEffect` 無限循環播放笑聲，變回空就停止。影格與音效取素材中一個完整的大笑週期（`resources/laugh/`、`resources/laugh.wav`），以另一個資源檔 `resources/laugh.qrc` 編進程式，產生方式見 `scripts/make_laugh_frames.sh`。倒數與對局進行中另外以 `QSoundEffect` 無限循環播放一段無聲的 `resources/silence.wav`，讓輸出裝置保持喚醒，避免藍牙等裝置閒置暫停後吃掉音效開頭；回到技能選擇或主選單時，`MainWindow` 也要把畫面交給 `BoardView`（主選單時給空的 `PlayerView`），讓所有音效都停止。因此 `gomoku_ui` 另外連結 `Qt6::Multimedia`（只有介面層用到）。
- `HudView`（QWidget）：自己的能量條（10 格，最後一格依比例部分填滿）、自己所選技能的按鈕與能量是否足夠（≥ 3）、霸道次數或摧毀已用（用過後按鈕變灰）。能量條用 `paintEvent` 自己畫，不用 `QProgressBar`，才能畫出 10 格分段加部分填滿的樣子。可設為唯讀模式，給 M1a 的 AI HUD 使用（U10）。
- `ScoreBoard`（QWidget）：雙方分數與剩餘時間或目標分數；延長賽中標示「延長賽」與延長賽剩餘時間（U8）。倒數、勝負與盤面分也顯示在同一處（G2、U6）。
- `MainWindow`：主選單（人機 / 開房 / 加入）、設定（回能間隔、比賽模式、顯示 AI 資訊）、技能選擇畫面（spec U7，含回主選單）、對局中的「再來一局」／「回主選單」按鈕與確認視窗（U12）、重開邀請對話框（N9）、結束畫面。
- 樣式：木頭色只用在棋盤，其餘是墨黑與米白；朱紅只用來標示重點（最後一手、選中的技能、拒絕與消除的提示、摧毀的預覽）。顏色與棋子、格線等比例集中在 `ui/style.h`，元件不自己寫色碼。不用漸層背景、發光與大圓角。
- `board_painter`（`src/ui/board_painter.h`）：木紋、格線、棋子、已摧毀格子與禁區底色的畫法，`BoardView` 和技能選擇的示意圖共用。木紋由固定 seed 的亂數產生，同樣大小每次都一樣；`BoardView` 只在大小改變時重畫木紋並存成 `QPixmap`，動畫播放時不重算。
- 最後一手（U1）由 `board_overlay` 的 `updateLastPlaced` 比對前後兩次 `PlayerView` 的棋盤得到，不新增 signal、不改網路封包。
- UI 收到 `stateChanged` 後呼叫 `viewFor(自己)` 重畫，不自己保存遊戲狀態。
- `MainWindow` 只管畫面：透過 `SessionFactory`（§4.11）開始一局，只依賴 `GameSession` 介面。

### 4.11 SessionFactory（`src/compose/session_factory.h`）— spec M1、M2、M3、N1、N5、N7（R4）

```cpp
struct SessionSetup {                       // 交給 UI 的一局
    std::unique_ptr<GameSession> session;
    MatchConfig config;                     // 加入方是主機的設定（N7）
    std::vector<PlayerId> localPlayers;     // M3 兩方；其他模式只有自己
    std::optional<PlayerId> aiPlayer;       // M1 才有值
    bool networked = false;                 // M2
};

class SessionFactory : public QObject {
public:
    using SeedSource = std::function<std::uint32_t()>;
    using ReadyHandler = std::function<void(SessionSetup)>;
    SessionFactory(Clock&, SeedSource, NetConfig = {}, quint16 port = kDefaultPort, QObject* parent = nullptr);

    void setReadyHandler(ReadyHandler);       // UI 收下 Session、接好 signal
    void startLocalDev(const MatchConfig&);   // M3：馬上呼叫 handler
    void startVsAI(const MatchConfig&);       // M1：先呼叫 handler，回來後才 attachAI(White, nextSeed())
    bool startHost(const MatchConfig&);       // M2、N1：埠被占用時回傳 false；握手完成時呼叫 handler
    bool startJoin(const QString& address);   // M2、N1：IP 格式錯誤時回傳 false
    void cancelPending();                     // 取消開房或連線中的等待
    bool isPending() const;
    quint16 hostPort() const;                 // 等待畫面要顯示的埠（實際在聽的埠）
    quint16 port() const;                     // 設定的埠：開房失敗時顯示
    static QString localAddresses();          // 開房時顯示的本機 IPv4 位址
signals:
    void versionMismatch(int hostVersion);    // N5
    void connectFailed();                     // 加入時連不上主機
};
```

- 人機模式先把 Session 交給 UI、handler 回來後才 `attachAI`：AI 在 `attachAI` 裡同步確定技能，UI 必須先接好 `opponentReady`。
- 握手期間的 `NetworkManager` 由 Factory 持有；握手完成後交給 HostSession／RemoteSession。由 NetworkManager 的 signal 觸發取消時不能馬上刪除它，用 `deleteLater`。
- 時鐘與 seed 由組裝根注入，測試用 `ManualClock` 與固定 seed。

---

## 5. 主要資料流

**本機玩家下子（人機模式或主機端）**

```
BoardView 點擊 (x,y)
 → GameController::submit(PlaceAction, clock.now())
 → EnergyManager::advance → 依 P1 檢查 → Board::set → SkillSystem::onPlaced（霸道禁區）
 → RuleChecker::findLines → 移除連線、加分、emit linesCleared → 檢查 W8 / W4
 → emit stateChanged → BoardView / HudView / ScoreBoard 用 viewFor(自己) 重畫
   （主機端 HostSession 另外 send(snapshot: viewFor(加入方))）
```

**加入方下子**

```
BoardView 點擊 → RemoteSession::request → NetworkManager::send(request: seq, action)
 → 主機 messageReceived → HostSession → GameController::submit(主機的時間)
 → 成功：send(snapshot)；失敗：send(reject: seq, reason)
 → 加入方 messageReceived → RemoteSession 更新快照或發 actionRejected → 更新畫面或顯示提示
```

---

## 6. 目錄結構

```
gomoku-rt/
├─ CMakeLists.txt
├─ CLAUDE.md
├─ docs/
│  ├─ spec.md
│  ├─ design.md
│  └─ tasks.md
├─ src/
│  ├─ core/        # 純 C++，編成 gomoku_core 靜態函式庫
│  ├─ net/         # QtNetwork，編成 gomoku_net
│  ├─ app/         # QtCore，編成 gomoku_app
│  ├─ platform/    # core 介面的 Qt 實作（QtClock），編成 gomoku_platform
│  ├─ compose/     # 組裝層（SessionFactory），編成 gomoku_compose
│  ├─ ui/          # QtWidgets
│  └─ main.cpp
├─ tests/
│  ├─ core/        # 只連結 gomoku_core
│  ├─ net/
│  ├─ app/
│  ├─ compose/
│  └─ arch/        # 架構守門測試與白名單（§2.2）
├─ tools/
│  └─ ai_arena/    # AI 對戰跑分工具與凍結的基準 AI（不屬於遊戲本體）
└─ .github/workflows/ci.yml
```

---

## 7. 測試策略

|層|怎麼測|
|---|---|
|core|GoogleTest。時間直接給數字，例如 `advance(s, 0, 4500)`|
|app|GoogleTest + QtCore（`QCoreApplication`，不開視窗）。不用 GameClock，手動指定時間呼叫 `submit` / `tick`|
|net|protocol 編解碼用單元測試；連線行為用 localhost 的整合測試|
|ui|位置、文字、動畫影格等純計算與木紋用單元測試；畫面手動測試，清單在 `tasks.md`|
|架構|`tests/arch` 掃描 `src/` 的 include，對照白名單（§2.2 AR1–AR6）|
|AI|棋型與評分用單元測試（用小盤面字串建立棋盤，`#` 表示已摧毀的格子）；外加 AI 對 AI 的煙霧測試（限時、達分各 50 場）。AI 強化（Phase 7）另外用 `ai_arena` 和凍結的前一版對打（spec §11），不放進 ctest；ctest 只跑 4 場確認工具能正常結束|

測試名稱要包含規則編號，例如 `TEST(EnergyTest, E3_CatchUpAfterLongGap)`。

---

## 8. 設計權衡

|問題|決定|理由|
|---|---|---|
|能量上限低，還是上限高再加下子間隔？|上限 10 格，每子間隔 0.5 秒|保留「存能量再連續進攻」的策略，又不會讓人一瞬間連下五子直接獲勝|
|連線架構用 client-server 還是 P2P？|client-server，主機權威|只有主機的 GameController 能判定，兩人同時下同一格時以主機先收到的為準，不會出現雙方狀態不一致|
|AI 用單純評分還是 minimax + α-β 剪枝？|規則優先 + 評分|即時制沒有太多時間慢慢搜尋|
|AI 要不要分難度？|不分，固定反應時間 350 ms|原本難度只影響反應時間，統一成最強的一種，少一個設定也少一組測試|
|AI 反應時間要不要縮短？|維持 350 ms|AI 對 AI 實驗（各 400 場）：100 ms、200 ms 對 350 ms 的勝率都在 44%–48%，沒有變強；反應時間只要短於回能間隔就幾乎不影響勝負，瓶頸在能量|
|想下子但不能下時，要不要等滿反應時間？|不等：提早到下子間隔結束與能量回來的時刻（spec A2 的例外，`DecisionTiming::Ready`）|T27 跑分（各 400 場）：對 `baseline` 82–86%、對凍結的 T26 68–80%，四種做法中最好；只縮短反應時間到 250 ms 時，有技能的對局反而變差（見 `docs/ai_benchmark.md`）|
|AI 強化怎麼跑分？|以無技能對戰為準，有技能只確認不退步|同樣的棋力差距，有技能時量到的勝率比無技能低 5–7 個百分點（技能組合的勝負蓋過下子的差異）|
|連五後結束，還是消除並計分？|消除並計分|即時制下一條連五就結束太快；消除後棋盤會空出來，對局可以持續，搭配限時或達分決定勝負|
|技能用冷卻還是耗能量？|耗能量（目前三項都是 1 格；炸彈暫停使用），沒有冷卻|技能和下子搶同一份資源，要在「多下幾子」和「放技能」之間取捨；也少了一套冷卻計時|
|禁區要不要公開？|公開|禁區直接影響對手能不能下，看不到只會讓對手一直被拒絕；霸道剩餘次數則不公開，保留心理戰|
|回能用固定 tick 加總還是懶惰計算？|懶惰計算（每次 `advance(from, to)`）|結果與 tick 頻率無關，測試可以精確重現|
|加入方要不要先預測畫面？|不預測，等主機快照|區網延遲很低，預測帶來的同步問題比延遲更麻煩|
|網路同步用事件還是完整快照？|完整快照|狀態很小（225 格 + 自己的狀態），快照最簡單，也不會累積誤差|
|對手的能量要不要公開？|不公開，只看得到自己的|增加心理戰，看不到對手存了多少能量、夠不夠放技能；用 `PlayerView` 從型別上就拿不到對手資料，避免不小心洩漏|
