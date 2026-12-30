# 即時制五子棋 — 專案選題報告

> 預計 10 分鐘：選題（1）→ 架構規劃（3）→ 技術選型（2）→ 設計權衡（3）→ 進度與展望（1）

---

## 1. 選題：把五子棋改成「即時制」

傳統五子棋是回合制，先手優勢明顯、節奏慢。本專案改成**雙方同時下子**，用「能量」限制下子速度，讓勝負除了棋力，還取決於**節奏與資源管理**。

|規則|內容|
|---|---|
|能量|上限 10 格、開局 3 格，每 2 秒回 1 格（可設定 0.5–10 秒）；每下一子耗 1 格|
|下子間隔|同一位玩家兩次下子至少相隔 0.5 秒|
|連五消除|連成五子以上就把那條線消掉並計分（5 子 5 分），對局繼續|
|勝負|限時模式（1／3／5 分鐘）或達分模式；限時同分時進延長賽，再同分比盤面分|
|技能（開局二選一）|**霸道**：接下來 3 子周圍產生對手 3 秒內不能下的禁區<br>**摧毀**：把 5×5 範圍變成整局都不能下的格子（每局一次）|
|資訊隱藏|看不到對手的能量與霸道次數，保留心理戰|

遊戲模式：**人機對戰**、**區網對戰**（一方開房、一方加入），以及開發用的本機雙人模式。

**為什麼選這個題目**

- 規則簡單、容易理解，但「即時 + 資源 + 技能」讓玩法有變化。
- 涵蓋的技術面完整：遊戲邏輯、GUI、AI、網路同步、自動化測試，適合練習分層架構。
- 範圍可控：v1 明確不做網際網路連線、排行榜、重播、AI 難度。

---

## 2. 架構規劃

### 2.1 分層架構

```mermaid
flowchart TD
    subgraph UI["介面層 src/ui（QtWidgets）"]
        direction LR
        View["棋盤 BoardView"]
        HUD["能量條／技能 HudView"]
        Score["計分板 ScoreBoard"]
        Menu["主選單 MainWindow"]
    end
    subgraph APP["控制層 src/app（QtCore）"]
        direction LR
        Session["GameSession<br/>本機 / 遠端"]
        GC["GameController<br/>唯一能改遊戲狀態"]
        Clock["GameClock<br/>每 50 ms tick"]
    end
    subgraph NET["網路 src/net（QtNetwork）"]
        Net["NetworkManager<br/>TCP、主機權威"]
    end
    subgraph CORE["邏輯層＋資料層 src/core（純 C++，不依賴 Qt）"]
        direction LR
        Rule["RuleChecker<br/>連線、盤面分"]
        Energy["EnergyManager<br/>回能"]
        Skill["SkillSystem<br/>霸道、摧毀、禁區"]
        AI["AIEngine"]
        Board["Board 15×15"]
        PS["PlayerState"]
    end

    UI -->|"下子／技能請求"| Session
    Session --> GC
    GC -.->|"stateChanged"| UI
    Clock -.->|"tick(now)"| GC
    GC --> Rule
    GC --> Energy
    GC --> Skill
    GC -->|"viewFor(AI)"| AI
    AI -->|"回傳 Action"| GC
    GC <-->|"請求／快照"| Net
    Rule --> Board
    Skill --> Board
    Energy --> PS
```

實線：呼叫（只能上層呼叫下層）　虛線：signal 通知

|層|負責|可以依賴|
|---|---|---|
|`src/core`|規則、能量、技能、AI、棋盤資料|只有 C++ 標準函式庫|
|`src/net`|協定編解碼、TCP 連線|core、QtCore、QtNetwork|
|`src/app`|遊戲流程、計時、Session|core、net、QtCore|
|`src/ui`|畫面與輸入|以上全部、QtWidgets|

### 2.2 各部分如何互動

**三條核心規則**

1. **只有 `GameController` 能改遊戲狀態**。玩家點擊、AI 決策、網路傳來的請求，全部走同一個 `submit(action, now)`，用同一套規則檢查。
2. **UI 不存狀態**。收到 `stateChanged` 後呼叫 `viewFor(自己)` 拿到 `PlayerView` 再重畫。
3. **資訊隱藏寫在型別裡**。`PlayerView` 裡根本沒有對手能量的欄位，所以 UI、AI、網路就算寫錯也拿不到對手的不公開資訊。

**玩家下子的流程**

```mermaid
sequenceDiagram
    participant U as BoardView
    participant G as GameController
    participant C as core（規則／能量／技能）
    U->>G: submit(PlaceAction, now)
    G->>C: 補算能量 → 檢查格子、禁區、間隔、能量
    alt 合法
        G->>C: 放子 → 霸道禁區 → 找連五並消除計分
        G-->>U: stateChanged、linesCleared
        U->>G: viewFor(自己)
    else 不合法
        G-->>U: actionRejected(原因) → 該格閃紅
    end
```

**區網對戰**：主機跑完整的 `GameController`，加入方只負責「送出請求、顯示快照」，自己不做任何判定。

```mermaid
sequenceDiagram
    participant J as 加入方
    participant H as 主機 GameController
    J->>H: request(seq, action)
    H->>H: submit(action, 主機時間)
    alt 成功
        H-->>J: snapshot（viewFor(加入方)）
    else 失敗
        H-->>J: reject(seq, 原因)
    end
```

### 2.3 AI 決策流程

AI 和玩家走同一條路：`tick` 時拿到 `viewFor(AI)`，回傳想做的 `Action`，再交給 `submit` 檢查。做法是**用優先順序規則決定「做什麼」，用棋型評分決定「下哪裡」**。

```mermaid
flowchart TD
    Start(["GameController tick"]) --> Ready{"距上次決策<br/>≥ 350 ms？"}
    Ready -->|否| Idle(["本次不行動"])
    Ready -->|是| Win{"A4 自己能<br/>一步成五？"}
    Win -->|是| Place
    Win -->|否| Threat{"A5 對手有<br/>成五點？"}
    Threat -->|"只有 1 個，擋得到"| Place
    Threat -->|"擋不完／不能下子"| Destroy{"選了摧毀<br/>且可用？"}
    Destroy -->|是| UseDestroy["摧毀威脅棋子<br/>（對手子 − 己方子 最多）"]
    Destroy -->|"否，能下子"| BlockOne["擋讓威脅降最多的點"]
    Destroy -->|"否，不能下子"| Idle
    BlockOne --> Place
    Threat -->|否| Dom{"A8a 選了霸道、次數 0、<br/>能量夠，且能做活四？"}
    Dom -->|是| UseDom["開霸道"]
    Dom -->|否| Four{"A6 自己能<br/>做活四？"}
    Four -->|是| Place
    Four -->|否| Three{"A7 對手<br/>有活三？"}
    Three -->|是| Place
    Three -->|否| Gain{"A8b 摧毀可用、能量有餘<br/>且差值 ≥ 3？"}
    Gain -->|是| UseDestroy
    Gain -->|否| Reserve{"A9a 下完後能量<br/>還夠放技能？"}
    Reserve -->|否| Idle
    Reserve -->|是| Eval["A9 全盤評分<br/>自己分 + 對手分 × 0.8<br/>同分用亂數挑"]
    Eval --> Place{"能量 ≥ 1 且<br/>下子間隔已過？"}
    Place -->|是| Send["回傳 Action<br/>→ GameController::submit"]
    Place -->|否| Idle
    UseDestroy --> Send
    UseDom --> Send
```

- **棋型辨識**：判斷某格在四個方向會形成成五、活四、眠四、活三……邊界、被摧毀的格子和對手棋子都算擋住。
- **評分**：四個方向的棋型分加總；兩個以上方向達到活三以上時，再加雙活三分。
- **候選限制**：所有落點都會先排除對手的禁區。
- **可重現**：亂數用外部指定 seed 的 `std::mt19937`，同一個 seed 每次的決策都一樣，方便測試。

---

## 3. 技術選型

|項目|選擇|為什麼|
|---|---|---|
|語言|**C++17**|效能足夠做即時判定與 AI 評分；`std::optional`、`std::variant`、`enum class` 能把「請求一定有結果」「被拒一定有原因」寫進型別|
|GUI|**Qt 6 Widgets**|跨平台、成熟；棋盤與能量條用 `paintEvent` 自己畫，控制度高|
|網路|**Qt Network（TCP）**|與 Qt 事件迴圈整合，signal/slot 直接接到控制層；區網用 TCP 可靠又夠快|
|建置|**CMake ≥ 3.21**|C++ 的標準建置工具，CLion 原生支援；每一層各自編成函式庫，依賴關係由 CMake 強制|
|測試|**GoogleTest**（`FetchContent` 取得）|C++ 最常用的測試框架；不用另外安裝|
|CI|**Git + GitHub Actions**|每次 push 自動建置並跑全部測試，Qt 用 offscreen 模式，不需要螢幕|

**開發方式：規格先行 + 測試驅動**

- `docs/spec.md` 定義規則，每條都有編號（例如 `E3`、`A5`）。`design.md` 寫架構，`tasks.md` 是由上往下做的任務清單。
- 每個任務先依規格編號寫測試、確認失敗，再寫實作。測試名稱帶規格編號（`TEST(EnergyTest, E3_CatchUpAfterLongGap)`），規格和測試可以互相對照。
- 目前共有 405 個測試。

---

## 4. 設計權衡

### 4.1 架構面

|問題|考慮過的做法|選擇|理由|
|---|---|---|---|
|核心邏輯要不要用 Qt？|直接用 `QTimer`、`QDateTime` 寫在邏輯裡|**core 完全不依賴 Qt，時間由參數傳入**|測試可以直接指定時間（`advance(s, 0, 4500)`），結果完全可重現，也不用開視窗|
|回能怎麼算？|每個 tick 加一點|**懶惰計算 `advance(from, to)`**|結果和 tick 頻率無關；就算畫面卡住一秒，回來也會一次補足|
|誰可以改狀態？|UI、AI、網路各自改|**只有 GameController**|三種來源走同一套檢查，不會出現「AI 可以違規」或「兩邊狀態不同步」|
|資訊隱藏怎麼做？|在 UI 端不顯示對手能量|**用 `PlayerView` 型別直接拿不到**|靠紀律容易漏，靠型別寫錯就編譯不過|

### 4.2 網路面

|問題|考慮過的做法|選擇|理由|
|---|---|---|---|
|連線架構？|P2P，雙方各自判定|**Client–server，主機權威**|兩人同時搶同一格時，以主機先收到的為準，不會出現雙方各自認為自己成功|
|同步什麼？|只傳事件（誰下了哪格）|**完整快照**|狀態很小（225 格 + 自己的狀態），快照最簡單，不會累積誤差，掉一包也會被下一包修正|
|加入方要不要先預測畫面？|客戶端預測 + 回滾|**不預測，等主機快照**|區網延遲很低，預測帶來的回滾問題比延遲更麻煩|

### 4.3 遊戲規則面

|問題|考慮過的做法|選擇|理由|
|---|---|---|---|
|能量設計？|上限低（例如 3 格）|**上限 10 格 + 0.5 秒下子間隔**|保留「存能量再連續進攻」的策略，又不會一瞬間連下五子|
|連五之後？|連五直接獲勝|**消除並計分，對局繼續**|即時制一條連五就結束太快；消除後棋盤會空出來，可以持續對戰|
|技能限制？|冷卻時間|**消耗能量，沒有冷卻**|技能和下子搶同一份資源，要在「多下幾子」和「放技能」之間取捨，也少一套計時|
|禁手？|沿用連珠禁手|**不設禁手**|即時制沒有先手優勢|

### 4.4 AI 面

|問題|考慮過的做法|選擇|理由|
|---|---|---|---|
|演算法？|minimax + α-β 剪枝|**規則優先 + 棋型評分**|見下方說明|
|難度？|多種難度（調反應時間）|**單一強度，反應時間 350 ms**|難度原本只影響反應時間，統一後少一個設定、少一組測試|
|能讀對手資訊嗎？|AI 作弊讀全部狀態|**只拿 `viewFor(AI)`**|和玩家公平，也符合資訊隱藏規則|

**為什麼不用 minimax？**

1. **它假設雙方輪流下，這個遊戲不是。** 對手可能連下好幾子，也可能存能量不下，「我一步、你一步」的模型和實際情況對不上。
2. **AI 看不到對手的能量**，不知道對手接下來能下幾子，對手那層的展開只能用猜的。
3. **技能讓分支暴增**：摧毀的位置、霸道的禁區、禁區的期限都要算進去。
4. **時間有限**：決策在遊戲 tick 裡同步執行，搜尋太久畫面會卡。

未來可以考慮只搜尋強制步的 **VCF（連續衝四求勝）**：每層只有 1–3 個分支，可以算得很深，而且不需要猜對手的能量。

---

## 5. 目前進度與後續

|階段|內容|狀態|
|---|---|---|
|Phase 0|CMake 骨架、CI|✅|
|Phase 1|核心邏輯：棋盤、規則、能量、技能|✅|
|Phase 2|控制層：GameController、計時、倒數、重開|✅|
|Phase 3|介面：棋盤、HUD、選單，本機可玩|✅|
|Phase 4|AI：棋型、評分、決策、技能使用、人機模式|✅|
|Phase 5|區網連線：協定、主機端、加入方、斷線處理|⬜ 未開始|
|Phase 6|README 與規格對照|⬜|

**後續可以做的事**

- 完成區網對戰（Phase 5）。
- AI 加入 VCF 搜尋。
- 調整標示「待確認」的數值（例如摧毀門檻、延長賽長度），以及重新評估是否恢復暫停中的炸彈技能。
