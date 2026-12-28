# matching-engine

[![CI](https://github.com/elliot-hychang/matching-engine/actions/workflows/ci.yml/badge.svg)](https://github.com/elliot-hychang/matching-engine/actions/workflows/ci.yml)

用 C++20 實作的限價單撮合引擎（limit order book）。

它接收買單和賣單，依照**價格優先、時間優先**的規則撮合買賣雙方，並產生成交紀錄。支援：

- 新增限價單：能成交的部分立即撮合，剩下的掛進訂單簿
- 部分成交：一張單可以分多次、和多張對手單成交
- 取消訂單
- 查詢最佳買價與最佳賣價
- 用 SQLite 保存成交紀錄，並查詢最近成交、各價位成交量與 VWAP

## 建置與測試

需要 CMake 3.20 以上、支援 C++20 的編譯器（例如 GCC 13），以及 SQLite 3 的開發套件。Google Test 會在設定時自動下載。

```bash
sudo apt install libsqlite3-dev   # Ubuntu
```

```bash
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

預設會開啟 AddressSanitizer 和 UndefinedBehaviorSanitizer。要關閉的話：

```bash
cmake -B build -DME_ENABLE_ASAN=OFF
```

## 設計

### 價格用整數 tick，不用 `double`

`double` 是二進位浮點數，無法精確表示大部分的十進位小數，例如 `0.1 + 0.2 != 0.3`。撮合的核心是比較價格（買價 ≥ 賣價），一點誤差就可能讓該成交的單沒有成交。

所以價格以**最小跳動單位（tick）的整數倍**表示。例如 1 tick = $0.01 時，$150.25 存成 `15025`，所有比較都是精確的。價格、數量、訂單編號、序號都用 `std::int64_t`，範圍足夠，也避免有號和無號整數混用。

### 買賣兩邊各用一個 `std::set`

```cpp
using BidBook = std::set<Order, BidCompare>;  // 高價優先，同價先到先成交
using AskBook = std::set<Order, AskCompare>;  // 低價優先，同價先到先成交
```

`std::set` 會依照比較器自動排序，所以最佳的單永遠在 `begin()`。兩個比較器先比價格，價格相同再比序號（越小越早到），這就是價格優先、時間優先。序號由訂單簿在收單時遞增產生，不由下單者提供，所以不會重複，也沒辦法插隊。

為什麼不用 `std::priority_queue`？heap 只能取出最上面的元素，但取消訂單時要刪除**中間任意一張**單。`set` 兩件事都做得到。

比較器只使用 `<` 和 `>`：`std::set` 要求嚴格弱序，兩個相等的元素互相比較必須回傳 `false`，否則行為未定義。

### 用 `unordered_map` 記住每張單的位置，讓取消是 O(1)

`set` 是照價格和序號排序的，訂單編號在裡面是亂的。如果只有 `set`，取消一張單就得從頭一張一張找，是 O(n)。

所以每一邊另外用一個 `unordered_map`，記下「訂單編號 → 這張單在 `set` 裡的迭代器」：

```cpp
std::unordered_map<OrderId, BidBook::iterator> bidIndex;
std::unordered_map<OrderId, AskBook::iterator> askIndex;
```

- **新增時**：`set::insert` 會回傳指向新元素的迭代器，把它存進 map。
- **取消時**：用編號在 map 查到迭代器（O(1)），直接 `erase` 那個迭代器，不用在 `set` 裡搜尋；再把 map 裡的那一筆刪掉。

這個做法成立，是因為 `std::set` 在新增或刪除**其他**元素時，既有的迭代器不會失效。

`set` 和 map 必須永遠保持一致：一張單離開 `set`（被取消或完全成交）時，map 裡的那一筆也要一起刪掉。如果忘了刪，map 裡會留下指向已釋放記憶體的迭代器，下一次取消就是 double-free。開發時 AddressSanitizer 實際抓到過這個 bug。

### 剩餘數量用 `mutable`

`std::set` 的元素是唯讀的，因為修改排序用的欄位會破壞 `set` 的結構。但部分成交時必須減少剩餘數量，而數量不參與排序，所以只有這個欄位宣告成 `mutable`，可以在單還在 `set` 裡時直接修改。價格和序號不是 `mutable`，編譯器會擋下對它們的修改。

### 撮合流程

一張新單進來時，先檢查價格和數量必須大於 0、編號不能重複，然後和**對手方**的最佳單撮合。以買單為例，只要以下三個條件都成立就繼續：

1. 新單還有剩餘數量
2. 賣方簿子不是空的
3. 買價 ≥ 最佳賣價

每一圈做四件事：

1. **算成交量**：新單剩餘數量和最佳賣單剩餘數量取較小者
2. **記錄成交**：產生一筆 `Trade`，成交價用**簿子上那張單**的價格（先掛單的人決定價格）
3. **兩邊扣數量**
4. **歸零就刪掉**：最佳賣單數量變成 0 時，從 `set` 和 map 都刪掉，下一圈就會輪到下一張

迴圈結束後，新單若還有剩，就放進自己那一邊的 `set` 排隊。賣單的流程相同，方向相反。

`addOrder` 回傳 `std::optional<std::vector<Trade>>`：被拒絕時回傳 `std::nullopt`，接受時回傳這張單產生的所有成交（可能是空的）。

### 成交紀錄與撮合分開

`OrderBook` 完全不知道資料庫的存在，它只回傳成交；`TradeStore` 負責把成交寫進 SQLite。兩者是不同的函式庫，只有 `trade_store` 連結 SQLite。

這樣引擎可以單獨測試，撮合的過程也不必等磁碟：引擎每秒能處理上百萬張單，而每筆各自 commit 每秒只能寫入幾十筆（見「效能」）。

`TradeStore` 直接使用 SQLite 的 C API：

- **RAII**：建構子打開資料庫，解構子關閉，中途丟出例外也會釋放。禁止複製，避免同一個資料庫被關閉兩次。查詢用的 statement 也用同樣的方式管理。
- **prepared statement**：`INSERT` 只解析一次，之後每筆只換參數；參數只會被當成值，不會被當成 SQL 執行。
- **transaction**：`saveAll` 把一批成交包在同一個 transaction，中途失敗就全部 `ROLLBACK`，不會只存到一半。
- **主鍵用自動編號**：一張單可能分多次成交，訂單編號也可以重複使用，所以不能當主鍵。

## 時間複雜度

n 為簿子上的訂單數，k 為這次撮合中被完全成交的對手單數量。

| 操作 | 複雜度 | 說明 |
|---|---|---|
| 查詢最佳買價 / 賣價 | O(1) | `set::begin()` |
| 新增訂單（不成交） | O(log n) | `set::insert` |
| 新增訂單（有成交） | O(k + log n) | 每刪一張對手單是平均 O(1)，剩餘數量掛單是 O(log n) |
| 取消訂單 | 平均 O(1) | map 查迭代器，再 `erase` 該迭代器 |

## 效能

| 操作 | 每秒處理量 |
|---|---|
| 新增＋撮合 | 約 240 萬張 |
| 只新增（全部買單，不成交） | 約 120 萬張 |
| 取消（隨機順序） | 約 120 萬張 |

`addOrder`（新增＋撮合）的延遲：p50 約 330 ns，p99 約 1.5 µs，包含計時器本身約 35～40 ns 的開銷。

- **環境**：VirtualBox 虛擬機（4 vCPU，主機 i5-1240P）、Ubuntu 24.04、GCC 13.3、Release，關閉 sanitizer。虛擬機會受其他程式干擾，每次結果有明顯波動，p99 尤其明顯（三次為 1.3～2.0 µs）。
- **訂單流**：100 萬張隨機限價單，種子固定；買賣各約一半，價格 9900～10100 tick，數量 1～100，皆為均勻分布。
- **方法**：單執行緒，產生訂單的時間不計入。處理量每次執行各跑 11 輪取中位數，整個程式執行 3 次，表中為 3 次的中間值；延遲每次執行只量一輪，同樣取 3 次的中間值。取消採隨機順序，因為照新增順序取消會受惠於快取，數字偏高。

```bash
cmake -B build-release -DCMAKE_BUILD_TYPE=Release -DME_ENABLE_ASAN=OFF
cmake --build build-release --target me_bench
./build-release/me_bench
```

### 寫入成交紀錄

| 寫法 | 每秒寫入 |
|---|---|
| 每筆各自 commit | 約 35 筆 |
| 一個 transaction，1,000 筆 | 約 2.5 萬筆 |
| 一個 transaction，100,000 筆 | 約 25 萬筆 |

差別在於每次 commit 都要等資料寫進磁碟（這個環境約 30 ms），包成一個 transaction 就只等一次。

- **環境**：同上，SQLite 3.45.1，預設設定（`journal_mode=DELETE`、`synchronous=FULL`），資料庫檔案在虛擬機的 ext4 磁碟上，不是 `:memory:`。結果取決於磁碟，換一台機器會差很多。
- **方法**：每輪都用新的檔案，開檔與建表的時間不計入。三種寫法分別量了 4、7、6 次，表中為中位數附近的值；實際範圍依序為 32～37、1.6 萬～3 萬、18 萬～27 萬筆。

```bash
cmake --build build-release --target me_store_bench
./build-release/me_store_bench
```

## 簡化與限制

這是學習用的實作，和真實交易所相比做了以下簡化：

- **只有一種訂單編號**：由下單者提供。真實系統通常同時有客戶自己的編號（FIX 協定的 `ClOrdID`）和交易所產生的編號（`OrderID`）。
- **只支援限價單**：沒有市價單、IOC、FOK 等其他類型。
- **單執行緒、單一商品**：沒有網路層，也沒有處理多執行緒同時下單。
- **取消只能整張取消**：不支援減量或改價。
- **簿子變大時會變慢**：`std::set` 的節點分散在記憶體各處，訂單一多，CPU 快取裝不下，推測是變慢的主因（尚未用 `perf` 驗證）。
- **寫入成交是同步的**：每次撮合後立刻呼叫 `saveAll`，仍然要等磁碟。累積成大批次可以更快，但當機時會遺失還沒 commit 的部分。
- **記憶體和資料庫可能不一致**：撮合完成後才寫入，如果寫入失敗，訂單簿不會復原。
- **只保存成交**：未成交的掛單不會存檔，重開程式後訂單簿是空的。
- **成交時間**：由資料庫在寫入時產生，是 UTC 時間，只精確到秒，所以排序用 `id`。

## 測試

使用 Google Test，共 54 個測試：

- `tests/comparator_test.cpp`：兩個比較器的價格優先、時間優先，以及在 `std::set` 中的行為
- `tests/order_book_test.cpp`：新增、拒絕、取消、查詢最佳價格
- `tests/matching_test.cpp`：完全成交、部分成交、連續吃多檔、同價格依到達順序成交、成交後索引是否一致
- `tests/trade_store_test.cpp`：寫入與讀回、各價位成交量、VWAP、失敗時整批取消、關閉重開後資料仍在

## 專案結構

```
include/me/
  types.hpp        價格、數量、編號、序號、買賣方向
  order.hpp        Order
  trade.hpp        Trade
  order_book.hpp   比較器與 OrderBook 宣告
  trade_store.hpp  TradeStore 宣告
src/
  order_book.cpp   新增（含撮合）、取消、查詢
store/
  trade_store.cpp  用 SQLite 保存與查詢成交紀錄
tests/             Google Test 單元測試
bench/             效能測試
```
