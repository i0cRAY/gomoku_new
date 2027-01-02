

> 一次只做一項，由上往下做。每項做完：測試全部通過 → 在這裡打勾 → commit。 「規格」欄對應 `docs/spec.md` 的條目，「完成條件」沒有全部達成就不算完成。
>
> **⏸** 表示暫停（炸彈暫停使用，S1b）。**🔄** 表示原本已完成、但因規格變更（計分制、霸道、摧毀、對局中按鈕、取消 AI 難度；之後又改成技能耗 3 格能量、下子間隔 0.5 秒）需要修改的任務，已取消打勾。加速技能已刪除，任務與測試裡提到加速的部分一併移除。做 🔄 任務時只需處理「🔄 變更」列出的部分，原本的內容保留作為回歸測試。

---

## Phase 0　骨架

- [x] **T01 CMake 專案骨架**

    - 建立 `docs/design.md` §6 的目錄結構，以及 `gomoku_core`、`gomoku_net`、`gomoku_app` 三個函式庫和主程式
    - 用 `FetchContent` 引入 GoogleTest，`tests/core` 先放一個會通過的測試
    - 完成條件：`cmake -B build && cmake --build build && ctest --test-dir build` 成功；主程式能開出一個空視窗
- [x] **T02 GitHub Actions CI**

    - push 和 PR 時在 ubuntu-latest 上安裝 Qt 6、建置並執行 ctest
    - 完成條件：CI 綠燈

---

## Phase 1　核心邏輯（`src/core`，不得 include Qt）

- [x] 🔄 **T03 核心型別** `types.h`

    - 依 design §3 定義型別
    - 完成條件：能編譯；`opponent()` 有測試
    - 🔄 變更：`Cell::Destroyed`、`SkillId::Dominate / Destroy`、`RejectReason` 新增 `DestroyedCell`、`RestrictedZone`、`SkillUsedUp`；新增 `MatchMode`、`ClearedLine`、`ZoneCell`；`config.h` 移除 `Difficulty`，改成單一 `reactionTime`，新增比賽模式、霸道、摧毀、`showAiInfo` 等設定（design §3.1）
    - 🔄 變更（技能耗能量）：`RejectReason` 移除 `SkillCooldown`；`SkillId` 移除 `Accelerate`；`SkillConfig` 移除所有冷卻與加速欄位，新增 `energyCost = 3`；`placeCooldown` 改成 500（design §3.1）
- [x] 🔄 **T04 Board**　規格：B1–B4

    - 測試：四個角、越界（−1、15）、`isFull`、`clear`
    - 另外寫一個測試輔助函式，可以用字串建立棋盤（例如 `"..XX.O"`），之後 AI 測試會用到
    - 🔄 變更：`Destroyed` 狀態（B2、B4）；`isEmpty` 對 Destroyed 回傳 false；`isFull` 不把 Destroyed 當空格；`clear` 會清掉 Destroyed；字串輔助函式支援 `#` 表示已摧毀
- [x] 🔄 **T05 RuleChecker**　規格：W1、W2、W6、B4

    - 測試：橫、直、兩條斜線各一個連五；剛好在邊界的連五；四子不算；長連算贏；回傳的座標正確
    - 🔄 變更：`findFive` 改成 `findLines`，每個方向各回傳一條；測試交叉成五回傳兩條線（W6）、長連整條回傳（W2）、Destroyed 會截斷連線（B4）
- [x] 🔄 **T06 EnergyManager**　規格：E1–E4、E6

    - 測試：正常回能；`E3` 一次經過 10 秒能補到上限；`E4` 滿格時進度歸零；`consume` 之後從 0 開始累積
    - `nextEnergyRatio`（E6）：進度 1000 / T 2000 時為 0.5；滿格時為 0
    - 🔄 變更（技能耗能量、刪除加速）：`advance` 拿掉加速倍率的處理（E2）；`canConsume` / `consume` 加上格數參數（預設 1）；測試一次扣 3 格、能量滿時扣 3 格後回能進度從 0 開始（S2、E4）
- [x] 🔄 **T07 SkillSystem：冷卻框架 + 加速**　規格：S1–S5、S1a

    - EnergyManager 的 `advance` 要處理加速在區間中途開始或結束的情況
    - 測試：開局技能在冷卻中（S4）；冷卻中被拒；使用沒選的技能被拒（`SKILL_NOT_OWNED`）；加速期間回能 2 倍；加速剛好在 `advance` 區間中間結束時，前後兩段分開計算
    - 🔄 變更（技能耗能量、刪除加速）：移除冷卻（S3、S4、S6 取消）與 `skillReadyAt`、`remainingCooldown`；刪除加速技能與 `accelerateUntil`（§7.2）；`check` 改成能量 < 3 回傳 `NO_ENERGY`（S3）；開局就能用，只要能量夠；原本以加速為例的測試改用其他技能
- [x] 🔄 **T08 SkillSystem：炸彈**　規格：SB1–SB4

    - 測試：炸對手成功、目標變空；炸空格、炸自己的子都被拒（`INVALID_TARGET`）；SB4 檢查順序
    - 🔄 變更（技能耗能量）：SB4 順序的 `SKILL_COOLDOWN` 改成 `NO_ENERGY`；炸彈不再有冷卻，能量夠就能連續使用
- [x] 🔄 **T08a SkillSystem：霸道與 ZoneMap**　規格：SZ1–SZ5

    - 實作 `ZoneMap`（design §4.5a）與 `SkillSystem::onPlaced`
    - 測試：使用後次數為 3；每次 `onPlaced` 扣 1 並產生十字形禁區（邊角時截掉棋盤外的格子）；次數 0 時不產生禁區；次數未用完時再使用重設為 3（SZ1）；禁區只限制對手、不限制自己（SZ3）；剛好到期那一刻不再是禁區；重疊禁區各自計時；SZ5 檢查順序
    - 🔄 變更（技能耗能量）：SZ5 順序的 `SKILL_COOLDOWN` 改成 `NO_ENERGY`；次數未用完時再使用照樣扣 3 格並重設為 3
    - 🔄 變更（3×3 禁區）：`onPlaced` 依 `zoneRadius` 產生周圍 8 格的禁區（含斜角、不含中心）；測試改成驗 8 格，角落 (0,0) 截掉後剩 3 格
    - 🔄 變更（霸道疊加）：次數未用完時再使用改成次數 +3（疊加、沒有上限），不再重設；測試改成剩 2 次再用變 5 次
- [x] 🔄 **T08b SkillSystem：摧毀**　規格：SX1–SX5、B4、SB2

    - 測試：中央摧毀 9×9 共 81 格變 Destroyed，雙方棋子都清掉；邊角目標截掉棋盤外的部分；範圍內禁區一併移除；第二次使用被拒（`SKILL_USED_UP`）；初始冷卻 30000 ms（S4）；SX4 檢查順序；沒有目標時 `INVALID_TARGET`（SX5）；炸彈炸 Destroyed 格被拒（SB2）
    - 🔄 變更（技能耗能量）：拿掉初始冷卻的測試；SX4 順序改成 … → `SKILL_USED_UP` → `NO_ENERGY`
    - 🔄 變更（範圍縮小）：摧毀範圍從 9×9 改成 5×5（中心 ±2），中央摧毀 25 格

---

## Phase 2　控制層（`src/app`）

- [x] 🔄 **T09 GameController：下子與勝負**　規格：G2、G3、P1–P5、W1–W4、E5

    - 用 GoogleTest + `QCoreApplication`，手動指定時間
    - 測試：P1 每一種拒絕原因各一個；P3 被拒不扣能量；P4 第一子不受間隔限制；成五後 `gameOver` 帶著正確的連線；和局；結束後請求被拒
    - `viewFor(Black)` 的 `self` 是黑方的狀態、`nextEnergyRatio` 正確（E5、E6）
    - 🔄 變更：P1 改成 7 步（新增 `DESTROYED_CELL`、`RESTRICTED_ZONE`），每一步都要有測試並確認順序；成五不再結束對局，改由 T09a 處理，原本「成五後 gameOver」的測試改寫成「成五後對局繼續、連線被移除」；W4 改成「沒有空格就結束、依分數判定」；`gameOver` 的參數改成雙方分數
    - 🔄 變更（下子間隔 0.5 秒）：P1-6 的間隔改成 500 ms，`PLACE_COOLDOWN` 的邊界測試改成 499 / 500
- [x] **T09a 計分制與比賽模式**　規格：W1–W4、W6–W9、G1b

    - 測試：連五消除並得 5 分、長連 6 子得 6 分（W2）；交叉成五兩條線各自計分（W6）；被消除的格子可以再下；炸彈不計分（W3）；`linesCleared` 帶著正確的連線
    - 限時模式：時限那一刻的請求被拒，對局結束；`tick` 跨過時限也會結束（W7）；分數高者勝、同分和局（W9）
    - 達分模式：計分後達到目標立即獲勝（W8）
    - `viewFor` 帶有雙方分數、剩餘時間或目標分數（E5 公開資訊）
- [x] 🔄 **T10 GameController：技能選擇與使用**　規格：G1a、G3、S1、S1a、S2–S5、SB*

    - 測試：選擇階段可以改選，按確定後不能改；雙方都確定後才進入倒數；選擇階段下子被拒； 兩人選同一技能也可以；透過 `submit` 使用自己的技能；W3 炸彈不觸發勝負；`viewFor` 看不到對手選了什麼
    - 🔄 變更（技能耗能量、刪除加速）：透過 `submit` 使用技能會扣 3 格能量（S2）；能量 < 3 被拒 `NO_ENERGY` 且不扣能量（S3、P3）；拿掉冷卻與加速相關的測試；`viewFor` 拿掉 `accelerating`
- [x] 🔄 **T10a GameController：霸道與摧毀**　規格：SZ1–SZ5、SX1–SX5、P1、P2、E5

    - 透過 `submit` 使用霸道與摧毀；下子後呼叫 `onPlaced` 產生禁區（P2）
    - 測試：對手下在禁區被拒（`RESTRICTED_ZONE`）、禁區到期後可以下；下在 Destroyed 被拒（`DESTROYED_CELL`）；造成消除的那一子也會產生禁區；`viewFor` 雙方都看得到禁區，但看不到對方的霸道次數（E5、SZ4）；摧毀不計分（W3）
    - 🔄 變更（技能耗能量）：測試改用能量而不是冷卻時間來控制何時能用霸道、摧毀
- [x] **T11 GameClock 與倒數**　規格：G2、G4

    - GameClock 每 50 ms tick；倒數 3 秒後狀態變成 Running；`restart()` 重置所有狀態
    - 實作 `GameSession` 介面與 `LocalSession`（design §4.6）
    - 完成條件：倒數與重置的邏輯有測試（不依賴真實時間）
- [x] **T11a 中途重開與中止**　規格：G4、G4a、G4b、W5

    - `restart()` 在技能選擇、倒數、進行中、結束後都能呼叫，並清掉棋盤、Destroyed、禁區、分數，回到技能選擇且預設上一局技能
    - 新增 `abort()`，狀態變成 Aborted、不計勝負
    - `GameSession` 新增 `answerRematch`、`leave` 與相關 signals（design §4.6）；`LocalSession` 實作本機版本
    - 測試：倒數中與進行中 `restart` 都能回到技能選擇且狀態全部重置；`abort` 後請求被拒

---

## Phase 3　介面（本機可玩）

- [x] 🔄 **T12 BoardView**　規格：U1、U5、U6、P6

    - 畫棋盤與棋子；點擊轉成座標；被拒的格子閃紅色；結束時標出勝利連線
    - 🔄 變更：拿掉「結束時標出勝利連線」；新增畫已摧毀的格子與禁區（U9）；消除時連線閃約 500 ms 並顯示「+N」（U11）；摧毀選目標時預覽 5×5 範圍（U3）
- [x] 🔄 **T13 HudView**　規格：U2、U3、U4、U8、U10、E5、E6

    - 只顯示自己的能量條：10 格分段，已有能量的格子填滿，下一格依比例部分填滿；下子時少一格；滿格時全滿；只顯示自己所選技能的按鈕與冷卻倒數；選炸彈時有選目標模式（右鍵或 Esc 取消）；快捷鍵 `Q`
    - 🔄 變更：霸道顯示剩餘次數、摧毀顯示是否已用、摧毀也有選目標模式（U2、U3）；新增 `ScoreBoard` 顯示雙方分數與剩餘時間或目標分數（U8）；HudView 支援唯讀模式（給 T18a 用）
    - 🔄 變更：摧毀用過後技能按鈕變灰（U2）
    - 🔄 變更（技能耗能量、刪除加速）：HUD 拿掉冷卻秒數，改成顯示「能量足夠／能量不足（需要 3 格）」（U2）；`skillCooldownSeconds` 移除；拿掉加速剩餘時間與能量條的加速顏色
- [x] 🔄 **T14 MainWindow 與開發用本機模式**　規格：M3、G1、G1a、G1b、G4、U6、U7

    - 主選單、設定回能間隔、技能選擇畫面、結束畫面、再來一局（回到技能選擇，預設上一局的技能）
    - M3：左鍵下黑、右鍵下白，用來手動測試
    - 完成條件：通過下方「手動測試 A」
    - 🔄 變更：設定加入比賽模式（限時 5／3／1 分鐘、達分自訂 5–100）；技能選擇畫面顯示三項技能；結束畫面改成顯示勝負與雙方分數（U6）
    - 🔄 變更（技能耗能量）：技能說明改成顯示「消耗 3 格能量」，不再顯示冷卻（U7）
    - 🔄 變更（3×3 禁區）：霸道的技能說明從「上下左右」改成「周圍 3×3」（U7）
    - 🔄 變更（3 秒限時）：限時選項加入 3 秒（展示延長賽用，G1b），不滿一分鐘的時限顯示為「N 秒」
- [x] **T14a 對局中按鈕與回主選單**　規格：G4a、G4b、U7、U12

    - 倒數與進行中一直顯示「再來一局」與「回主選單」，按下後跳確認視窗；技能選擇畫面有「回主選單」
    - 完成條件：通過「手動測試 A」中 T14a 的項目

---

## Phase 4　AI

- [x] 🔄 **T15 棋型辨識** `AIEngine::patternAt`　規格：A10 的棋型定義（spec §8.2）、A13

    - 每種棋型都要有測試，包含跳三 `_●●_●_`、`●●_●●` 衝四、被對手擋住或碰到邊界的情況
    - 🔄 變更：已摧毀的格子視同邊界（A13），例如 `#●●●●_` 是衝四、`_●●●#` 不是活三；禁區格視為空格
- [x] **T16 評分**　規格：A10–A12

    - 測試：評分表數值；雙活三加成；空盤下中央；固定 seed 時同分挑選結果可重現
- [x] 🔄 **T17 決策流程**　規格：A1–A9、A2、A2a、A3、E5

    - A4–A9 每條優先順序各一個測試盤面，確認 AI 選了正確的動作
    - A5：對手雙四時，選炸彈的 AI 會炸；選霸道的 AI 會擋其中一點，不會不行動
    - `decide` 只接收 `PlayerView`，讀不到對手的能量（A3、E5）
    - 每種技能的 AI 不會使用其他技能；`chooseSkill` 在固定 seed 下結果可重現
    - 反應時間：同一個反應時間內只決策一次
    - AI 對 AI 煙霧測試：100 場（不同 seed），每場都要結束，而且除了被拒絕之外沒有其他錯誤
    - 🔄 變更：取消難度，反應時間固定 350 ms（A2）；炸彈的條件從「冷卻已好」改成「能量 ≥ 3」（A5）；刪除加速與 A8；`chooseSkill` 從三項技能中選（A2a）；AIEngine 建構子改收 `AIConfig`、`SkillConfig`；煙霧測試改成限時、達分各 50 場（spec §11）。新技能的決策放在 T17a
- [x] **T17a AI：霸道、摧毀與禁區**　規格：A5、A5a、A5b、A8a、A12、A13

    - 測試：成五點在對手禁區內時視為不能擋，改走炸彈／摧毀或不行動（A5、A5a）；A9 不會選禁區格；中央是禁區或已摧毀時空盤不下中央（A12）
    - 選摧毀的 AI：對手雙四時使用摧毀，目標涵蓋威脅棋子且「對手子 − 己方子」最大（A5b）；用過後不再嘗試；非 A5 情況不使用
    - 選霸道的 AI：次數為 0 且能量 ≥ 4 時使用（A8a），次數未用完時不使用
    - 每種技能的 AI 不會使用其他技能
- [x] **T17b 炸彈改為 2×2**　規格：S2、S3、SB1–SB5、U2、U3、A5、A5c

    - `SkillConfig` 的 `energyCost` 拆成各技能的消耗與 `costOf`；炸彈 2 格、霸道與摧毀 3 格
    - 測試：任何棋盤內格子都能當目標；2×2 範圍內雙方棋子清空、已摧毀格與禁區不變；超出棋盤的部分截掉；範圍內沒有棋子也成功並扣 2 格；檢查順序（SB4）
    - HUD 依技能顯示消耗；選目標時預覽炸彈 2×2
    - AI：炸彈條件改為能量 ≥ 2，目標依 A5c 選擇
- [x] **T17c AI 保留能量與主動使用技能**　規格：A5、A7、A8a、A8b、A9a

    - 測試：A9 下子後能量會低於技能消耗時不下；摧毀用過後不保留（A9a）
    - 測試：對手衝四（只有 1 個成五點且擋得到）與活三一律擋，不用炸彈（A5、A7）
    - 測試：霸道只在自己有活三以上、能量 ≥ 3 時使用，且排在 A6 之前（A8a）
    - 測試：最佳差值 ≥ 3 時主動摧毀，差值 2 時不用（A8b）
    - 用 AI 對 AI 統計比較修改前後的技能使用次數
- [x] **T17d 停用炸彈、技能消耗改為 1**　規格：S1、S1b、S2、SZ1、A2a、A5、A8a、A8b、A9a、U3、U7

    - 技能選擇畫面與 AI 只提供霸道、摧毀；炸彈的規則程式與測試保留（S1b）
    - `SkillConfig` 三項消耗改為 1；寫死消耗數字的測試改成新數值或從設定讀取
    - 用 AI 對 AI 統計（400 場）比較修改前後的勝率與技能使用次數
- [x] **T17e AI 對 AI 輪流先手**　規格：A1、P5、design §4.8

    - 兩方都是 AI 時，同一次 tick 裡的決策先後每次輪流；開局（含再來一局）第一次 tick 由黑方先
    - 用 AI 對 AI 統計確認黑白勝率接近
- [x] **T17f 開局能量改為 3**　規格：§4、S4
    - `MatchConfig::startEnergy` 預設改為 3
    - 測試：預設值為 3；開局（時間 0）能量為 3；再來一局後也回到 3
    - 原本假設開局 1 格的測試（註解寫「開局能量 1」的那幾個），改成在測試裡明確設定 `startEnergy = 1`，維持原本要測的內容
- [x] 🔄 **T17g 盤面分計算** `RuleChecker::boardScore`　規格：W11
    - `config.h` 新增 `BoardScoreConfig`（design §3.1）
    - 測試：活四、衝四、活三各自的分數；兩端是空格、邊界、已摧毀、對手棋子時的判定；禁區算空格（Board 裡沒有禁區，測試註明即可）；四個方向都要測；跳形（`●●_●●`、`_●●_●_`）不算；兩端都擋住的四、眠三不算；一顆子在兩個方向各自算分；空盤為 0
    - 🔄 變更（W11 改為不看兩端）：`BoardScoreConfig` 改成 `four = 2`、`three = 1`；原本「兩端都擋住的四、眠三不算分」的測試改成「也算分」；活四、衝四、活三的測試改成連四 2 分、連三 1 分；新增「棋盤下滿時仍能算出盤面分」的測試。T17h 的 `W11_WhiteWinsByBoardScore` 預期值從 `{0, 3}` 改成 `{0, 2}`
- [x] **T17h 延長賽與決勝**　規格：W4、W7、W9、W10、W11
    - `MatchConfig` 新增 `overtime`、`boardScore`；`PlayerView` 新增 `overtime`、`boardScores`；`gameOver` 多帶 `boardScores`（design §4.6）
    - 測試：時限到時不同分 → 結束，`boardScores` 沒有值；同分 → 不結束、`overtime` 為 true、`timeRemaining` 從 60000 開始倒數；延長賽中可以照常下子、計分；延長時間到時分數高者勝；仍同分時盤面分高者勝、盤面分相同為和局，`boardScores` 有值；延長賽結束那一刻之後的請求以 `GAME_NOT_RUNNING` 拒絕；`tick` 跨過時限與延長時間都會正確處理；棋盤下滿且同分時不進延長賽、直接比盤面分（包括延長賽中棋盤下滿）；達分模式不受影響；再來一局後 `overtime` 重置
- [x] **T17i 延長賽與盤面分的介面**　規格：U6、U8
    - 計分板在延長賽中標示「延長賽」與剩餘時間；結束畫面在用盤面分決勝時顯示雙方盤面分
    - 完成條件：通過「手動測試 A」中 T17i 的項目
- [x] **T17j 摧毀的爆炸動畫與音效**　規格：U13
    - 綠幕素材去背成 PNG 序列（`resources/explosion/`），聲音切成 `resources/explosion.wav`，以 Qt 資源檔編進 `gomoku_ui`
    - `board_overlay` 加純計算：找出新變成已摧毀的格子、依經過時間選影格；`BoardView` 偵測到新的已摧毀格子時，在整個棋盤上播放動畫並播放音效（`QSoundEffect`）
    - 完成條件：通過「手動測試 A」中 T17j 的項目
- [x] **T17k 霸道禁區的大笑動畫與音效**　規格：U14、U9
    - 奶龍大笑素材取一個完整週期，去背成 PNG 序列（`resources/laugh/`）與 `resources/laugh.wav`，以 `resources/laugh.qrc` 編進 `gomoku_ui`
    - `board_overlay` 加純計算：依經過時間選循環影格；`BoardView` 在禁區格子上疊畫動畫、禁區不再顯示秒數（移除 `zoneRemainingSeconds`），有禁區時循環播放笑聲、全部到期後停止
    - 完成條件：通過「手動測試 A」中 T17k 的項目
- [x] 🔄 **T18 接上人機模式**　規格：M1

    - 主選單可以選難度；GameController 在 tick 時呼叫 AI
    - 完成條件：通過「手動測試 B」
    - 🔄 變更：移除主選單的難度選擇，AI 一律用 `AIConfig::reactionTime`
- [x] **T18a 顯示 AI 資訊**　規格：M1a、U10、E5、A3

    - 人機設定加入「顯示 AI 資訊」開關；開啟時 UI 另外呼叫 `viewFor(AI)` 畫唯讀 HUD；AI 的技能在倒數開始時才顯示
    - 測試：開關開啟與否，AIEngine 拿到的都只有 `viewFor(AI 自己)`（A3）
    - 完成條件：通過「手動測試 B」中 T18a 的項目

---

## Phase 5　區網連線

- [x] **T19 協定編解碼** `src/net/protocol`　規格：design §4.9、N4、N5、N8、N9

    - 每種訊息都有「編碼 → 解碼 → 內容相同」的測試（包括 `rematch_request`、`rematch_reply`、`leave`、`linesCleared`）；壞掉的 JSON 不會讓程式崩潰
    - `snapshot` 帶有 Destroyed 格、禁區、雙方分數、模式與剩餘時間或目標分數、是否在延長賽中、盤面分（有決勝時）、最近消除的連線
    - `snapshot` 編碼後的 JSON 裡沒有主機方的能量、霸道次數與所選技能（N4、E5、S1）
    - `welcome` 的 config 帶有全部對局規則（不含 `showAiInfo`、`ai`）；`kProtocolVersion` 為 1
- [x] **T20 主機端**　規格：M2、N1、N2、N4、N5、N7

    - QTcpServer 只接受一位對手；處理 `select_skill`／`confirm_skill`，雙方確定後開始倒數；遠端請求進 `submit`；每次狀態變化和每 200 ms 送 `viewFor(加入方)`；消除時送 `linesCleared`
- [x] **T21 加入方**　規格：N3

    - 實作 `RemoteSession`（design §4.6）
    - 輸入 IP 連線；操作轉成 request；依快照重畫；收到 reject 時顯示提示
- [x] **T22 心跳、斷線、再來一局**　規格：N6、N8、N9、W5、G4、G4a、G4b

    - 用 localhost 寫整合測試：斷開 socket 後 5 秒內雙方都進入 Aborted
    - 整合測試：一方送 `leave` 後另一方收到 `opponentLeft`（不是 `disconnected`）；對局中送 `rematch_request`，同意後雙方回到技能選擇、拒絕後對局繼續
    - 完成條件：通過「手動測試 C」

---

## Phase 6　收尾

- [x] **T23 README 與規格對照**
    - README：建置方式、操作說明、截圖
    - 檢查 spec 每條規則都有對應的測試或手動測試項目

---

## Phase 7　AI 強化

> 每項做完都要用 `ai_arena` 跑分（T29 起和凍結的前一版直接對打），達到 spec §11 的門檻，結果記在 `docs/ai_benchmark.md`。T25 之後各項的規則條文，做到時再提案修改 spec。

- [x] **T24 AI 對戰工具與基準 AI**　規格：§11、A1、A2a、design §4.8
    - 新增介面 `AIPlayer`（`src/core/ai_player.h`）：`chooseSkill`、`decide`、`newGame`；`AIEngine` 實作它；`GameController::attachAI` 改收 `std::unique_ptr<AIPlayer>`，`LocalSession::attachAI` 跟著改
    - `AIConfig` 新增 `useSkills`（預設 `true`）：`false` 時不使用技能、不套用 A9a
    - 以上完成後，把 AIEngine 原樣複製成 `BaselineAI`（`tools/ai_arena/baseline_ai.*`），之後不修改
    - 新增 `tools/ai_arena`（命令列程式，連結 gomoku_app）：
        - 用 GameController + `attachAI` 跑對局（tick 50 ms、兩方輪流先決策，design §4.8）；A 方每場輪流執黑、執白
        - 參數：`--games N`（預設 400）、`--mode time|score|both`（預設 both）、`--seed S`、`--skill none|random|dominate|destroy`（預設 none）、`--a new|baseline`、`--b new|baseline`（預設 A 為 new、B 為 baseline）
        - 輸出：A 方勝、負、和與勝率（含 95% 信賴區間）、執黑與執白各自的勝率、雙方平均分數、平均技能使用次數、被拒絕的請求依原因統計、超過 30 分鐘沒結束的場數、`decide` 的平均與最長計算時間
    - 測試：
        - `useSkills = false` 時：該用摧毀、霸道的盤面改成下子；A9a 不保留能量（A5、A8a、A8b、A9a）
        - 信賴區間計算（固定輸入，比對數值）
        - 同樣的參數跑兩次，結果完全相同
        - ctest 跑 `ai_arena --games 4` 能正常結束
        - 原本的 AI 測試全部通過
    - 新增 `docs/ai_benchmark.md`，記錄 new 對 baseline 無技能、有技能各一筆（這時兩邊是同一份程式，勝率應接近 50%，順便確認工具沒有偏差）
    - README 加上對戰工具的用法
- [x] **T25 能量管理與推算對手能量**　規格：A3、E5、M1a、A6、A9a、A14、A14a、A15–A18、§11
    - 排在連續衝四之前：實驗顯示雙方 AI 都是一回能就下子，能量是目前最大的瓶頸；連續衝四也要先能「存夠能量再出手」才能發揮
    - `AIEngine` 建構子改收 `MatchConfig`（design §4.8）；呼叫的地方與測試跟著改。`AIConfig` 新增 `reserveEnergy`、`countOpponentDestroy`
    - 新增 `OpponentModel`（`src/core/opponent_model.h`），測試（A14、A14a）：
        - 開局能量、依時間回能、滿格不累積、從滿格扣掉後重新累積（E2–E4）
        - 觀察到對手下子扣 1、下子間隔從那一刻起算；開局第一子沒有間隔（P4）
        - 當場連成五被消除的子也算一次下子；同一批消除不重複算
        - 摧毀、第一次揭露霸道各算一次；霸道次數推算為 0 時又產生禁區，再算一次
        - 自己的棋子、自己的技能不影響推算；`reset` 後回到開局狀態
        - `placementsWithin`：能量不夠、下子間隔未到、回能剛好在時限內各一個例子
        - `mayDestroy`：未揭露、揭露摧毀未用、已用過、揭露霸道四種情況
    - AIEngine 測試：
        - A15：不緊急的棋下完後能量 < R 時不下；R 取自設定；技能還能用時至少保留技能消耗；緊急的棋不受限制；原本 A9a 的測試改成 A15
        - A16：能量 ≥ 2 時做活四；能量 1 時，對手來得及下兩子就不做、來不及就做
        - A17：三個條件都成立時做活三；能量 2、對手能應對、候選格在禁區內時都不做；對手有活三時先擋（A7 優先）
        - A18：條件成立時做衝四，下一次決策成五；對手能應對時不做
        - A14a：對手可能還能用摧毀時視為能應對；`countOpponentDestroy = false` 時忽略
        - `decide` 在反應時間未到時也會觀察（A14）
    - 跑分：
        - 用 `ai_arena` 比較 R = 1、2、3，以及 `countOpponentDestroy` 的兩種設定，選出預設值；比較結果記在 `docs/ai_benchmark.md`
        - 用選定的預設值跑正式紀錄，達到 spec §11 的門檻
- [x] **T26 連續衝四搜尋**　規格：§8.7、A15、A19、A19a、A20、§11
    - 新增 `src/core/threat_search.h`（design §4.8）：`fivePointsOf`、`findVcf`
    - `AIConfig` 新增 `vcfMaxDepth`、`vcfNodeLimit`、`vcfDefenseMargin`；`ai_arena` 新增 `--vcf-margin N`（只影響 new）
    - 測試（threat_search）：
        - `fivePointsOf`：連四兩端、跳四中間、被對手子或已摧毀格擋住、長連也算
        - `findVcf`：一步雙四、衝四後四三（衝四 → 擋 → 活四）、需要三子以上的路線、L 的計算
        - 對手被迫擋的那一子會形成對手成五點的路線被排除
        - 避開 excluded（禁區）與已摧毀格；超過 `maxDepth` 找不到；`nodeBudget` 用完立刻停止
        - 有多條時回傳 L 最短的
    - 測試（AIEngine）：
        - A19：能量 ≥ L 時下第一子；能量 < L 時不下第一子，A9 也不下（A19a），但緊急的棋照常下
        - A19：多條路線時選 L 最短的；對手擋完後下一次決策接著下一步
        - A20：對手推算能量 ≥ L₀ − 1 時擋，且擋完後對手沒有連續衝四；能量不夠時不擋；都擋不住時繼續往下檢查
        - 決策順序：A6 優先於 A19；A19 優先於 A20；A20 優先於 A7
    - 跑分：
        - 比較 `vcfDefenseMargin` = 1 與「一律擋」（例如 10），結果記在 `docs/ai_benchmark.md`
        - 無技能兩種模式不低於 T25 的紀錄（信賴區間和 T25 的 61.8%、77.2% 重疊）；有技能的下限 ≥ 45%；`decide` 最長 ≤ 10 ms
        - （原門檻「無技能下限高於 T25」沒達到：連續衝四受能量限制，能付得起的機會太少，見 `docs/ai_benchmark.md` 的 T26 補充；改善留給 T27、T30）
- [x] **T26a 凍結 T25 並直接對打**　規格：§11
    - 從 T25 的 commit（`0b18323`）複製 AIEngine、OpponentModel 到 `tools/ai_arena/t25/`（design §4.8），放在 `namespace t25`，類別改名為 `T25AI`；設定凍結為 T25 的預設值
    - `ai_arena` 的 `--a`、`--b` 新增 `t25`
    - 測試：
        - 解析 `--a t25`、`--b t25`；不合法的值仍被拒絕
        - `t25` 對 `t25` 時雙方對稱（比照 baseline）
        - `--reserve`、`--vcf-margin` 只影響 `new`，不影響 `t25`
        - 無技能時 `t25` 不用技能
    - 跑分：`new`（T26）對 `t25`，無技能、隨機技能各 400 場（兩種模式），記在 `docs/ai_benchmark.md`；只做紀錄、不設門檻
    - README 的 `--a`、`--b` 說明加上 `t25`
- [x] **T26b 修正：摧毀填滿棋盤、主機驗證技能選擇**　規格：W4、S1b、N2
    - 來源：Code Review 對照 spec 時發現（簡報「業務核心 · 全部發現」第 1、2 項）
    - W4：`submitSkill` 成功後也要檢查棋盤是否已無空格；目前只有 `submitPlace` 檢查，摧毀把最後的空格變成已摧毀時對局不會結束（達分模式永遠不結束）
    - S1b：開放技能清單集中成一份（`core/config.h` 的 `kOpenSkills`），技能選擇畫面、AI（A2a）與主機共用；主機收到加入方選擇未開放的技能時忽略
    - 測試：
        - W4：摧毀把最後的空格變成已摧毀時，對局立即結束、不進延長賽，同分時依 W11 判定
        - S1b：主機忽略加入方選炸彈，加入方的技能維持原本的選擇；選開放的技能照常生效

---

## Phase 8　架構優化（先於 T27 做）

> 依 design §2.2 逐項移除 Clean Architecture 的違規。每項做完：白名單刪掉修好的行、更新 design §2.2 的違規表、打 git tag `arch-rN`（開始前的狀態打 `arch-r0`），留下改前／改後當報告素材。不改變任何遊戲行為，原有測試全部要繼續通過。

- [x] **R1 架構守門測試**　規格：design §2.2 AR1–AR6
    - 新增 `tests/arch/`：掃描 `src/core`、`src/net`、`src/app`、`src/ui` 每個檔案的 `#include` 與程式碼，依 AR1–AR5 找出違規
    - 白名單 `tests/arch/architecture_allowlist.txt`：列出目前的 9 項違規與 1 項接受，標註預計由 R2–R5 哪一項修掉
    - 測試：
        - AR1–AR5 各自用假的檔案內容測：違規抓得到、合法的 include 不誤報；AR2 忽略註解與字串
        - AR6：白名單內的違規通過；白名單外的新違規失敗；白名單裡已不存在的違規失敗
        - 真實的 `src/` 和白名單完全一致
    - 驗收：在 `src/app/game_controller.cpp` 暫時加一行 `#include <QTimer>`，ctest 要失敗，訊息指出檔案與規則
- [x] **R2 Transport 介面**　規格：design §2.2、§4.9、N1–N9
    - 訊息型別（14 種與 `Message`、`kProtocolVersion`）原封搬到 `src/core/messages.h`，`net/protocol.h` 只留編解碼
    - `src/core/transport.h`：純 C++ 抽象類（`send`、`sendLeave`，收訊息、對手離開、斷線用 callback）；`NetworkManager` 實作它，原本的 signal 保留給握手階段
    - HostSession、RemoteSession 改收 `std::unique_ptr<Transport>`，不再 include `net/network_manager.h`；快照間隔改由 HostSession 建構子傳入
    - 測試：
        - HostSession、RemoteSession 改用 `FakeTransport`，不開 socket；斷線、對手離開改由 FakeTransport 觸發（N6、N8、W5）
        - 刪除 `NetworkManager` 的測試用方法 `simulateConnectionLoss`、`stopHeartbeat`；它的 N6 測試改用手動操作的原始 socket 當對手（真的斷線、真的沒有回應）
        - LanMatchTest 保留真實連線當端對端測試
    - 白名單刪掉 2 行；記錄 Session 測試改前改後的執行時間
- [x] **R3 時間來源注入**　規格：design §2.1、§2.2、§4.7、G2、N4、E6
    - `src/core/clock.h`：純 C++ 的 `Clock`（`now`、`createTimer`）與 `Timer`（`start`、`stop`、`isActive`）
    - 新增 `src/platform`（`gomoku_platform`，只連結 QtCore）：`QtClock` 用 `QElapsedTimer`、`QTimer` 實作 `Clock`；守門測試新增 AR7
    - `GameClock` 留在 `src/app`，改成純 C++：用注入的 `Clock`，`tick` signal 改成 `onTick` callback
    - LocalSession、HostSession、RemoteSession 的建構子收 `Clock&`；`snapshotTimer`、`refreshTimer`、`sinceSnapshot` 都改用 `Clock`；MainWindow 擁有一個 `QtClock`
    - `ai_arena` 的 `kTick` 改用 `GameClock::kTickInterval`
    - 測試：
        - `ManualClock`（`tests/app/manual_clock.h`）：`advance` 依時間順序同步觸發到期的 Timer
        - GameClock：起點與每 50 ms 的 tick 是精確值（G2）
        - LocalSession：倒數結束進入對局、AI 依 tick 行動、時間到結束並停止時鐘（G2、A1、W7）
        - HostSession：定時快照的張數是精確值、tick 造成的狀態改變馬上送出（N4）
        - RemoteSession：兩次快照之間依 Clock 推算能量條、對局中定時刷新、結束後停止（E6、§4.9）
        - AR7；QtClock 用真的時間跑一個簡單測試
    - 白名單刪掉 6 行，只剩「接受」
- [x] **R4 組裝層抽出**　規格：design §2.1、§2.2、§4.11、M1、M2、M3、N1、N5、N7
    - `SessionFactory` 負責建立 Local／Host／Remote Session，注入 Transport、時鐘與 AI seed；`MainWindow` 只管畫面
    - 新增 `src/compose`（`gomoku_compose`，不連結 Widgets）；`src/main.cpp` 是組裝根，建立 `QtClock`、`SessionFactory`、`MainWindow`
    - MainWindow 不再 include `net/`、`platform/`、具體 Session，不再用 `QRandomGenerator`、`QNetworkInterface`、`QHostAddress`；握手（`pendingNetwork`）移到 Factory
    - 守門測試新增 AR8（compose 不得 include `ui/`）、AR9（ui 不得 include `net/`、`platform/`、具體 Session）
    - 測試（`tests/compose/`，ManualClock、網路用 port 0）：
        - M3 兩方都在本機、沒有 AI；M1 handler 裡接上的 `opponentReady` 收得到、AI 是白方
        - M1 seed 只取一次，和直接 `attachAI` 同一個 seed 的結果相同
        - N1 開房與加入握手成功、加入方拿到主機設定（N7）；埠被占用、IP 錯誤回傳 false；連不上發出 `connectFailed`；取消後不再交出 Session
        - N5 主機版本不同時發出 `versionMismatch`
        - AR8、AR9 用假的檔案內容測
    - 白名單不變；手動跑人機、本機、開房／加入確認行為不變；打 tag `arch-r4`
- [x] **R5 GameController 輸出埠**　規格：design §2.2、§4.6
    - 純 C++ 的 `GameEvents` 介面取代 GameController 的 signals，由 LocalSession 轉成 Qt signal；`game_controller.h` 不再 include Qt
    - `src/app/game_events.h`：純 C++ 介面，五個事件（stateChanged、actionRejected、linesCleared、gameOver、skillConfirmed），每個都有空的預設實作
    - GameController 不再是 QObject，建構子收 `GameEvents*`（只有一個聽眾，nullptr 表示沒人聽），呼叫時機與順序不變
    - LocalSession 用內部的轉接器 `ControllerEvents : GameEvents`（GameSession 的 signal 和 GameEvents 同名，不能直接繼承）轉給 protected virtual 的 `onStateChanged`、`onActionRejected`、`onLinesCleared`、`onGameOver`、`onSkillConfirmed`，預設轉成 Qt signal；HostSession 覆寫它們取代原本的 connect
    - ai_arena 改用小的 GameEvents 實作；凍結版本不必改
    - 測試：
        - `tests/app/recording_events.h` 記錄事件；原本 connect 到 GameController 的測試改用它，斷言不變
        - 沒有聽眾時 submit、tick、restart 正常；結束時先 stateChanged 再 gameOver（§4.6）
        - LocalSession 把五種事件轉成 signal，只有對手的 skillConfirmed 變成 opponentReady
    - 白名單刪掉 1 行，只剩「接受」；更新 design §2.2、§4.6；打 tag `arch-r5`
- [x] **R6 邊界 DTO**　規格：design §2.2、§4.6、§4.9、E5、N4、N5
    - `PlayerView::self` 從 `PlayerState` 改成 `SelfView`（energy、regenProgress、skill、dominateCharges、destroyUsed），由 `viewFor` 逐欄填入；拿掉 `lastPlaceTime`（改用 `placeCooldownRemaining`）與 `score`（與 `scores` 重複）。`Board` 保留（只有公開資訊的值物件，接受）
    - `isPlaceReady(view)` 改看 `placeCooldownRemaining`
    - 快照的 `self` 只有上面五個欄位；`kProtocolVersion` 改為 2（spec N5）
    - 守門測試新增 AR10：`core/player_view.h` 不得 include `core/player_state.h`
    - 測試：
        - 原本斷言 `self.lastPlaceTime` 的測試改斷言 `placeCooldownRemaining`
        - viewFor 填入 SelfView 五個欄位、技能選擇階段顯示自己的選擇（E5、S1）
        - 快照 JSON 的 `self` 剛好只有五個 key（N4、E5）；版本號是 2（N5）
        - AR10 用假的檔案內容測
    - 打 tag `arch-r6`

---

## Phase 7（續）　AI 強化

- [x] **T27 決策時機：連續下子的間隔**　規格：A2、A16–A18、§11
    - 問題：A2「不行動也算一次決策」。下子後 350 ms 那次決策因下子間隔未過而不行動，要到 700 ms 才能再下，連續下子的間隔是 700 ms 而不是 500 ms；能量不足時也一樣，要等到下一個 350 ms 的決策點
    - 先把 T26 的 AIEngine、OpponentModel、threat_search 凍結到 `tools/ai_arena/t26/`（比照 T26a），`--a`、`--b` 新增 `t26`
    - `AIConfig` 新增 `decisionTiming`（fixed／cooldown／ready），預設 fixed（現狀）；`ai_arena` 新增 `--reaction N`、`--timing`（只影響 new）
    - A17、A18 的時間窗改為「自己下一子實際能下的時間」：fixed 為反應時間的倍數中第一個 ≥ 下子間隔的值（350 時 700 ms），cooldown／ready 為下子間隔
    - 測試：A2 三種時機（下子間隔、能量不足、不想下子時照常）；fixed 與現在相同；A17、A18 的時間窗；--reaction、--timing、t26 的解析與只影響 new
    - 跑分：A（fixed 350）、B（fixed 250）、C1（cooldown 350）、C2（ready 350）各對 `baseline` 與 `t26`，無技能、隨機技能，全部記在 `docs/ai_benchmark.md`
    - 依結果提案修改 spec A2、A17、A18 與預設值，同意後才改；選定後單獨跑一次確認 `decide` 最長 ≤ 10 ms
    - 結果：選定 C2（ready 350），`decisionTiming` 預設改為 `ready`；A17、A18 時間窗 500 ms。對 `baseline` 82–86%、對 `t26` 68–80%。無技能限時的 `decide` 最長 21.75 ms，`baseline` 同組也到 29.91 ms，判定為雜訊（使用者確認）
- [x] **T27a decide 時間改報百分位數**　規格：§11
    - 單次最長值受系統排程影響很大（T26、T27 都出現過 `baseline` 也跑到 17–30 ms），`ai_arena` 另外報 99.9 百分位數之類比較穩定的指標，要先提案修改 spec §11 的門檻
    - 門檻改為 `new` 的 CPU 時間 99.99 百分位數 ≤ 10 ms（母體是全部呼叫）；單次最長的 CPU 時間與實際時間只做紀錄
    - 測試：百分位數計算（nearest-rank、離群值、資料很少或沒有）、每次呼叫都有記錄、輸出格式
    - 結果：對 `baseline` 3.00–3.14 ms、對 `t26` 3.26–3.59 ms，通過；勝負和 T27 完全相同（AI 沒有改）
- [x] **T28 追查先後手差異**　規格：P5、§11、design §4.8
    - 無技能的限時模式兩次都是執白明顯有利（T24：執黑 42.5%、執白 61.0%；T25：49.5%、74.0%），其他模式沒有
    - 檢查兩方輪流先決策（design §4.8）、開局、時限與延長賽的判定有沒有偏向某一方；是 bug 就修，不是就把原因記在 `docs/ai_benchmark.md`
    - T27 線索：決策時機改成 `ready` 後，對 `baseline` 的無技能限時變成執黑 80.5%、執白 84.0%（fixed 時 49.0%、74.0%），差異可能和反應時間的決策點有關
    - 原因：每次 tick 換先後，但回能、下子間隔都是偶數個 tick，這些時刻永遠是同一方先決策；鏡像檢查 144 場證明規則與 AI 沒有偏差
    - 修正：雙方同一次 tick 都送出動作後才換先（design §4.8），新增 `GameController::setFirstAI`，`ai_arena` 開局先決策的一方每兩場換一次
    - 測試：回能時刻先後輪流、只有一方行動時不換、`setFirstAI` 每局有效、黑白與先後對調後結果互換、每 4 場涵蓋所有組合
    - 結果：黑白差距縮小到誤差內；舊規則把有技能時對 `baseline` 的勝率高估約 4 個百分點，之後的跑分以 T28 的新數字為準
- [x] **T29 對戰工具：凍結版本與直接對打**　規格：§11、design §4.8
    - baseline 越來越弱，之後的進步會看不出來：spec §11 的門檻改成和凍結的前一版直接對打，各 1000 場。無技能下限 > 50%、有技能下限 ≥ 45%；技能類任務對調。對 `baseline` 只做紀錄
    - 凍結 T27 的 AI 到 `tools/ai_arena/t27/`，`--a`、`--b` 新增 `t27`，作為 T30 的對手
    - `ai_arena` 新增 `--jobs J` 平行執行，勝負與分數和 J 無關
    - 測試：`t27`、`--jobs` 的解析；`t27` 不受 `new` 的參數影響；1 個與 8 個執行緒的結果相同
    - 驗證：`t27` 對 `baseline` 四組各 400 場（`--jobs 8`），勝負、執黑執白、分數、技能次數和 T28 的紀錄完全相同
- [x] **T30 相對保留能量**　規格：A14、A15、§11
    - 原名「能量差威脅搜尋」：原型實測威脅搜尋（含連續活三）只多 0.3–1.5 個百分點、在誤差內，不採用；改成保留能量依對手能量調整（數據見 `docs/ai_benchmark.md` 的 T30）
    - `AIConfig`：`reserveEnergy` 改為 `R` 的下限（1），新增 `reserveLead`（1）、`reserveMax`（6）；`ai_arena --reserve R` 改為固定的保留能量（上下限都設成 R）
    - 測試：
        - A15：`R` = 推算的對手能量 + 1；對手能量變少時跟著變小；下限、上限各一個例子；三個數值都取自設定
        - A15：技能還能用時至少保留技能消耗、緊急的棋不受限制（原有測試）
        - `--reserve 2` 的 `new` 和 `t27` 行為相同（兩邊都不受這次修改以外的影響）
    - 跑分：對 `t27` 無技能、隨機技能各 1000 場，達到 spec §11 一般任務的門檻；另外對 `baseline` 記錄；兩邊都用新規則時每場都能正常結束
- [x] **T31 技能強化**　規格：A8a、A8b、§11
    - 凍結 T30 的 AI 到 `tools/ai_arena/t30/`，`--a`、`--b` 新增 `t30`，作為這項任務的對手
    - 刪除 A8a：AI 不使用霸道（原型比較過「不使用」與「用禁區連續搶攻」，前者較強，使用者選定）
    - A8b：主動摧毀的門檻從 3 改為 6
    - 原本構想的處理：用摧毀打斷對手的連續衝四試過、沒有幫助，不做；「禁區放在對手的關鍵點」「防自己的威脅被摧毀拆掉」沒有測，先不做
    - AI 對 AI 各 50 場的測試拆成每段 10 場（場次與 seed 不變），讓 ctest 可以平行跑
    - 測試：
        - A8a：能量充足、自己有活三、還沒有霸道次數時不開霸道，直接做活四；不能下子時不行動
        - A8b：差值 6 時使用、5 時不用；門檻取自設定
        - `t30` 的解析，且不受 `new` 的參數影響
    - 跑分：對 `t30` 無技能、隨機技能各 1000 場，達到 spec §11 技能類任務的門檻；另外對 `baseline` 記錄
- [x] **T32 評分加入連線潛力**　規格：A10、§11
    - 原名「評分考慮消除計分」：選得分最多的成五點、先多下一子多拿分、比較消除後的盤面，原型都看不出效果（長連與一子連成多條在實際對局很少出現），不採用；改成評分加入連線潛力（數據見 `docs/ai_benchmark.md` 的 T32）
    - 凍結 T31 的 AI 到 `tools/ai_arena/t31/`，`--a`、`--b` 新增 `t31`，作為這項任務的對手
    - `PatternScores` 新增 `potential`（0、4、16、48、48）
    - 測試（A10）：
        - 五格內已有 1、2、3 子的加分；對手棋子、已摧毀的格子、棋盤邊界會讓那組不算
        - 四個方向相加；防守那份乘以 `w`；數值取自設定
        - `t31` 的解析，且不受 `new` 的參數影響
        - 刪除 T30 的「`--reserve 2` 和 `t27` 相同」：評分改變後前提不再成立
    - 跑分：對 `t31` 無技能、隨機技能各 1000 場，達到 spec §11 一般任務的門檻；另外對 `baseline` 記錄
- [x] **T33 比分與剩餘時間**　規格：§8.2、A21、A22、§11
    - 凍結 T32 的 AI 到 `tools/ai_arena/t32/`，`--a`、`--b` 新增 `t32`，作為這項任務的對手
    - A21：限時模式領先 5 分以上 `w` 用 1.2，落後 5 分以上用 0.5
    - A22：延長賽剩 3 秒內且同分時搶盤面分
    - 達分模式的下法不變；spec §11 新增「沒有改到的模式」的門檻
    - 測試：
        - A21：差 5 分時改變、差 4 分時不變；延長賽也適用；達分模式不適用；比分拉近後恢復；數值取自設定
        - A22：剩 3 秒時下、超過時不下；不是延長賽、分數不同、達分模式都不成立；選增加最多的格子，同分依 A10；排除對手禁區；順序在 A4、A5、A19 之後、A20、A7 之前；沒有能增加的格子時往下檢查；數值取自設定
        - `t32` 的解析，且不受 `new` 的參數影響
    - 跑分：對 `t32` 無技能、隨機技能各 1000 場；限時模式達到 spec §11 一般任務的門檻，達分模式下限 ≥ 45%；另外對 `baseline` 記錄
- [x] **T33a 跑分改用隨機開局**　規格：§11
    - 原因：AI 只有同分時才用亂數，從空盤開始時很多場幾乎相同（T33 自我對戰的達分模式 140 場，「比分＋結束時間」只有 29 種），以場為單位算的信賴區間低估了誤差
    - `ai_arena`：雙方各自的前 2 子隨機下在中央 7×7 內，同一開局用 4 種組合各打一場；信賴區間以開局為單位；新增 `--opening N`（預設 2）。遊戲本體與 AI 的下法不變
    - 測試：
        - 只換前 N 子的位置：在 7×7 內、是空格、不在對手禁區；不下子與使用技能的決策不變；N = 0 時完全不變
        - 開局 seed：同一組 4 場相同，不同組、不同顏色不同
        - 信賴區間以開局為單位；不到 2 個開局時退回舊算法
        - `--opening` 的解析與預設值；同一組 4 場以外的開局不同
    - 跑分：重跑 T32 對 `t31`、T33 對 `t32`（無技能、隨機技能各 1000 場），補進 `docs/ai_benchmark.md` 並註明舊紀錄的信賴區間被低估；T32 就算無法確定有進步也先保留
- [x] **T34 用對戰工具調參數**　規格：A15、§11
    - 凍結 T33 的 AI 到 `tools/ai_arena/t33/`，`--a`、`--b` 新增 `t33`，作為這項任務的對手
    - 用對戰工具比較 `w`、棋型分數、連線潛力、保留能量、擋連續衝四的餘裕等 40 種設定，分三輪、每輪換 seed：粗篩 → 確認 → 驗證（過程見 `docs/ai_benchmark.md`）
    - A15：`reserveLead` 從 1 改成 0，`R` = 推算的對手能量，仍限制在 1 到 6；其他參數維持原值
    - 不做自動搜尋（爬山法）：大多數設定的差距比誤差小，自動搜尋容易選到運氣好的設定
    - 測試：
        - A15：`R` 等於推算的對手能量；下限（對手 0、1 格）與上限（對手 6 格以上）；對手能量變少時跟著變小；比對手多留幾格仍取自設定
        - `t33` 的解析，且不受 `new` 的參數影響
    - 跑分：對 `t33` 無技能、隨機技能各 1000 場，達到 spec §11 一般任務的門檻；另外對 `baseline` 記錄

---

## Phase 9　介面

樣式見 design §4.10。規則、操作方式、奶龍與爆炸的動畫和音效都不變。

- [x] **T35 共用樣式與棋盤**　規格：U1、U3、U9、U11、P6
    - 新增 `ui/style.h`（顏色與比例）與 `ui/board_painter`（木紋、格線、棋子、已摧毀格子、禁區底色）
    - `BoardView`：木紋、座標、有厚度的棋子、最後一手的紅點；已摧毀格子與禁區改用新配色
    - 測試：
        - 座標文字：A–O、15–1，和 B1 的方向一致
        - 最後一手：新增一子、同時新增兩子；沒有新增時保留；棋子消失後清掉；下子就連成五子而立刻消除時不標新的
        - 木紋同樣大小每次畫都相同
    - 完成條件：通過下方「手動測試 D」中 T35 的項目
- [ ] **T36 對局右側資訊欄**　規格：U2、U5、U6、U8、U10、U12
    - 剩餘時間或目標分數、雙方分數兩列、能量、技能、提示、再來一局與回主選單；標出自己執哪一色
    - 倒數與結束的顯示；M3 與「顯示 AI 資訊」時兩個 HUD 都放得下
- [ ] **T37 主選單、技能選擇與其他畫面**　規格：G1、G1b、G4b、M1a、U7、N9
    - 主選單左側是棋盤一角，右側是選單；「本機雙人（開發用）」放在不顯眼處
    - 技能選擇附示意圖；等待畫面與對話框套用同樣的樣式
    - 更新 README 的三張截圖

---

## 手動測試清單

### A　本機（T14、T14a）

- [x] 🔄 開局前出現技能選擇畫面（霸道、摧毀兩項，沒有炸彈），選好按確定後才開始倒數（T17d）
- [x] 倒數 3 秒後才能下子
- [x] 能量條回能速度與設定的間隔相符
- [x] 能量條累積中的那一格平順往右長，長滿時變成完整一格
- [x] 下子後少一格，正在累積的格子進度沒有被清掉
- [x] 🔄 滿格時 10 格全滿
- [x] 🔄 0.5 秒內連點兩次，第二次閃紅且不扣能量
- [x] 能量 0 時點擊被拒並有提示
- [ ] ⏸ 選炸彈：HUD 只有炸彈按鈕；選目標模式預覽 2×2、點任一格成功並扣能量、範圍內雙方棋子都被清掉、Esc 取消（T17b；炸彈暫停使用，S1b）
- [x] 再來一局回到技能選擇，預設選中上一局的技能
- [x] 🔄 連五後該線閃一下並消失、計分板加分、對局繼續；對局結束時顯示勝負與雙方分數，再來一局後全部重置（含分數、已摧毀的格子、禁區）
- [x] 🔄 選霸道：使用時扣 1 格能量，HUD 顯示剩餘次數；接下來 3 子周圍出現對手禁區，對手下在禁區被拒，3 秒後可以下
- [x] 🔄 能量 0 格時使用技能被拒，HUD 顯示「能量不足」且不扣能量（T17d）
- [x] 🔄 選摧毀：使用時扣 1 格能量；選目標時預覽 5×5；摧毀後範圍內變成不能下的格子；用過一次後按鈕不能再用
- [x] 摧毀成功時，整個棋盤播放火焰爆炸動畫（約 1.5 秒）並聽得到爆炸音效，之後露出已摧毀的格子；對手（AI）摧毀時也看得到、聽得到（T17j）
- [x] 霸道產生禁區時，每個禁區格子上都有奶龍大笑的動畫（底下仍看得出是哪一方的禁區顏色）並聽得到笑聲；禁區全部到期後動畫消失、笑聲停止（T17k）
- [x] 限時模式：剩餘時間倒數，時間到依分數判定勝負
- [x] 限時模式同分時進入延長賽：計分板標示「延長賽」並倒數 60 秒；延長賽結束仍同分時，結束畫面顯示雙方盤面分（T17i）
- [x] 達分模式：分數達到目標時立即結束
- [x] 倒數與進行中都看得到「再來一局」與「回主選單」，按下後有確認視窗，確認後正確執行（T14a）
- [x] 技能選擇畫面按「回主選單」回到主選單（T14a）

### B　人機（T18、T18a）

- [x] 🔄 主選單沒有難度選項，AI 出手速度固定
- [x] 做出活四時 AI 會擋
- [ ] ⏸ AI 選炸彈時會用炸彈解圍（炸彈暫停使用，S1b）
- [x] AI 不會違反下子間隔或能量限制
- [x] AI 不會下在玩家的禁區內；AI 選摧毀、霸道時會在合理時機使用
- [x] 開啟「顯示 AI 資訊」時看得到 AI 的能量條與技能；關閉時看不到（T18a）

### C　區網（T22）

- [x] 兩台電腦能連線，加入方看到主機設定的回能間隔與比賽模式
- [x] 雙方畫面都只看得到自己的能量與霸道次數，看不到對方的
- [x] 雙方都看得到已摧毀的格子、禁區、雙方分數與剩餘時間
- [x] 技能選擇時，一方確定後另一方顯示「對手已準備」，但看不到對手選了什麼
- [x] 雙方同時搶同一格，只有一方成功
- [x] 拔掉網路線（或關掉一方程式），5 秒內雙方都顯示連線中斷
- [x] 一方在技能選擇或對局中按「回主選單」，另一方顯示「對手已離開」
- [x] 對局中一方按「再來一局」，另一方出現邀請；同意後雙方回到技能選擇，拒絕後對局繼續
- [x] 版本號不同時拒絕連線

### D　介面（T35–T37）

- [x] 棋盤有木紋、座標與有厚度的棋子；最後一手有紅點（T35）
- [x] 已摧毀的格子、黑白雙方的禁區、摧毀預覽、拒絕閃紅、消除閃爍都看得清楚（T35）
- [x] 縮放視窗時棋盤與座標跟著縮放，點擊位置正確（T35）
