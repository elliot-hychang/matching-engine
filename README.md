# matching-engine

[![CI](https://github.com/elliot-hychang/matching-engine/actions/workflows/ci.yml/badge.svg)](https://github.com/elliot-hychang/matching-engine/actions/workflows/ci.yml)

用 C++20 實作的限價單撮合引擎（limit order book）。

它接收買單和賣單，依照**價格優先、時間優先**的規則撮合買賣雙方，並產生成交紀錄。支援：

- 新增限價單：能成交的部分立即撮合，剩下的掛進訂單簿
- 部分成交：一張單可以分多次、和多張對手單成交
- 取消訂單
- 查詢最佳買價與最佳賣價
- 用 SQLite 保存成交紀錄，並查詢最近成交、各價位成交量與 VWAP
- 透過 TCP 下單：單執行緒加 epoll，同時服務多個客戶端

## 建置與測試

需要 Linux（伺服器使用 epoll）、CMake 3.20 以上、支援 C++20 的編譯器（例如 GCC 13），以及 SQLite 3 的開發套件。Google Test 會在設定時自動下載。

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

## 執行伺服器

```bash
./build/me_server
```

伺服器監聽 `127.0.0.1:9000`，成交存在目前資料夾的 `trades.db`，按 `Ctrl+C` 正常結束。用 `nc` 就可以下單，開兩個終端機：

```
$ nc 127.0.0.1 9000          $ nc 127.0.0.1 9000
SELL 1 100 5                 BUY 2 101 3
OK                           TRADE 100 3 2 1
                             OK
```

### 協定

純文字，一行一個指令，以 `\n` 結尾，一行最多 256 個字元。

| 指令 | 意思 |
|---|---|
| `BUY <id> <price> <qty>` | 限價買單 |
| `SELL <id> <price> <qty>` | 限價賣單 |
| `CANCEL <id>` | 取消訂單 |

| 回覆 | 意思 |
|---|---|
| `TRADE <價格> <數量> <買單編號> <賣單編號>` | 一筆成交，可能有很多行 |
| `OK` | 指令已接受 |
| `REJECT <原因>` | 指令被拒絕 |

每個指令的回覆**最後一行一定是 `OK` 或 `REJECT`**，`TRADE` 排在 `OK` 之前，客戶端才知道回覆什麼時候結束。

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

這樣引擎可以單獨測試，撮合的過程也不必等磁碟：引擎每秒能處理上百萬張單，而每筆各自 commit 每秒只能寫入幾十到一百多筆（見「效能」）。

`TradeStore` 直接使用 SQLite 的 C API：

- **RAII**：建構子打開資料庫，解構子關閉，中途丟出例外也會釋放。禁止複製，避免同一個資料庫被關閉兩次。查詢用的 statement 也用同樣的方式管理。
- **prepared statement**：`INSERT` 只解析一次，之後每筆只換參數；參數只會被當成值，不會被當成 SQL 執行。
- **transaction**：`saveAll` 把一批成交包在同一個 transaction，中途失敗就全部 `ROLLBACK`，不會只存到一半。
- **主鍵用自動編號**：一張單可能分多次成交，訂單編號也可以重複使用，所以不能當主鍵。

### TCP 伺服器

```
recv → LineBuffer → parseCommand → handleCommand → 待送緩衝區 → send
        切出一行       解析指令     撮合，再存成交
```

`OrderBook` 和 `TradeStore` 都不知道網路存在。`handleCommand` 執行一個指令、回傳回覆的文字，不碰 socket，所以可以單獨測試。

**單執行緒加 epoll。** 整個伺服器只有 `epoll_wait` 一個地方會等待，哪個 socket 有動靜才處理哪個，所以閒置的客戶端不會擋住別人。所有指令依序執行，訂單簿不需要加鎖。使用 level-triggered：資料沒讀完就會再通知一次，所以每次通知只需要讀一次。

**所有客戶端 socket 都是 non-blocking。** 只有一個執行緒，在任何一個客戶端上停住，其他人就全部停住。

**自己切訊息。** TCP 是位元組流，不保留訊息邊界：送一次可能分兩次收到，送兩次也可能一次收到。`BUY 1 100 50` 如果只收到 `BUY 1 100 5` 就處理，會下錯數量而且不會報錯。所以每個連線有自己的 `LineBuffer`，收到換行才切出一行，剩下的留著等下一次。一行有長度上限，不送換行的客戶端不會把記憶體用完。

**送不完的先留著。** `send` 可能只送出一部分，或因為緩衝區滿了回傳 `EAGAIN`。沒送完的回覆留在該連線的待送緩衝區，改等 `EPOLLOUT`，送完再換回 `EPOLLIN`。等待期間不讀這個客戶端的新資料，所以不讀回覆的客戶端只會拖慢自己，記憶體也不會一直增加。

**關閉 Nagle 演算法。** 第一次量測時，一次送 100 張單，每批要約 45 ms。原因是 Nagle 演算法把第二個小封包留著，等前一個被確認；而客戶端的延遲確認約 40 ms 才送出。客戶端 socket 設定 `TCP_NODELAY` 後，每批約 1 ms。

**一個客戶端出錯，只關閉那一個。** 讀寫錯誤只會移除該連線。`send` 使用 `MSG_NOSIGNAL`，否則對已關閉的連線寫入會觸發 `SIGPIPE`，預設直接結束整個程式。

**先存成交，再回覆。** 客戶端收到 `TRADE` 時，該筆成交已經 commit。資料庫寫入失敗時，伺服器會印出原因並停止，不會回覆 `OK`。

**fd 用 RAII 管理。** `Socket` 解構時關閉 fd，禁止複製、可以 move。監聽 socket、客戶端、epoll、signalfd 都由它管理。`Ctrl+C` 和 `SIGTERM` 透過 `signalfd` 變成 epoll 的一個事件，主迴圈正常離開，解構子關閉所有連線和資料庫。

## 時間複雜度

n 為簿子上的訂單數，k 為這次撮合中被完全成交的對手單數量。

| 操作 | 複雜度 | 說明 |
|---|---|---|
| 查詢最佳買價 / 賣價 | O(1) | `set::begin()` |
| 新增訂單（不成交） | O(log n) | `set::insert` |
| 新增訂單（有成交） | O(k + log n) | 每刪一張對手單是平均 O(1)，剩餘數量掛單是 O(log n) |
| 取消訂單 | 平均 O(1) | map 查迭代器，再 `erase` 該迭代器 |

## 效能

下表是直接呼叫函式的結果，不經過網路。經過 TCP 的數字見「TCP 伺服器」。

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

- **環境**：同上，SQLite 3.45.1，預設設定（`journal_mode=DELETE`、`synchronous=FULL`），資料庫檔案在虛擬機的 ext4 磁碟上，不是 `:memory:`。結果取決於磁碟，換一台機器會差很多。同一台機器也會變：表中是 2026-12-28 的結果，2026-12-31 重跑 4 次，每筆各自 commit 為 105～118 筆/秒，約快三倍。
- **方法**：每輪都用新的檔案，開檔與建表的時間不計入。三種寫法分別量了 4、7、6 次，表中為中位數附近的值；實際範圍依序為 32～37、1.6 萬～3 萬、18 萬～27 萬筆。

```bash
cmake --build build-release --target me_store_bench
./build-release/me_store_bench
```

### TCP 伺服器

| 量測 | 成交存在記憶體 | 成交存在磁碟 |
|---|---|---|
| 掛單來回（不成交），p50 | 約 16 µs | — |
| 掛單來回（不成交），p99 | 約 0.9 ms | — |
| 成交一筆的來回，p50 | 約 25 µs | 約 8.6 ms |
| 成交一筆的來回，p99 | 約 0.5 ms | 約 17 ms |
| 每秒處理訂單（買賣混合） | 約 16 萬張 | 約 260 張 |

存到磁碟後慢了幾百倍，時間幾乎都花在等每張單的 commit。伺服器只有一個執行緒，等待期間所有客戶端都停住，這是目前最大的瓶頸。

- **環境**：同上，2026-12-31 量測。客戶端和伺服器是同一台虛擬機上的兩個行程，透過 `127.0.0.1` 連線，不包含真實網路的延遲。「存在記憶體」使用 SQLite 的 `:memory:`，仍會執行 SQL，只是不寫磁碟。
- **來回延遲**：一個客戶端，送一張單、收到完整回覆後再送下一張。記憶體每輪 20,000 張、11 輪；磁碟每輪 100 張、3 輪，樣本少，p99 只能參考。
- **每秒處理量**：一個客戶端，每次送 100 張，收完回覆再送下一批。訂單流和前面相同（種子固定，價格 9900～10100，數量 1～100），記憶體 100,000 張，磁碟 300 張。
- **方法**：每輪取一個值，整輪取中位數；整個程式執行 3 次，表中是 3 次的中間值。
- **波動很大**：虛擬機的排程會影響結果。記憶體版掛單 p50 單輪最低 6 µs、最高 241 µs；每秒處理量單輪為 8.4 萬～37 萬張。

```bash
cmake --build build-release --target me_net_bench
./build-release/me_net_bench
```

## 簡化與限制

這是學習用的實作，和真實交易所相比做了以下簡化：

- **只有一種訂單編號**：由下單者提供。真實系統通常同時有客戶自己的編號（FIX 協定的 `ClOrdID`）和交易所產生的編號（`OrderID`）。
- **只支援限價單**：沒有市價單、IOC、FOK 等其他類型。
- **單執行緒、單一商品**：沒有使用多執行緒。
- **取消只能整張取消**：不支援減量或改價。
- **簿子變大時會變慢**：`std::set` 的節點分散在記憶體各處，訂單一多，CPU 快取裝不下，推測是變慢的主因（尚未用 `perf` 驗證）。
- **寫入成交是同步的，會擋住所有客戶端**：每張有成交的單都要等一次 commit（這個環境約 8～30 ms，視磁碟狀況），伺服器只有一個執行緒，這段時間其他客戶端都要等。可以累積成批次，或交給另一個執行緒寫，但當機時可能遺失還沒 commit 的部分。
- **只有下單的一方收到成交**：先掛單的客戶端不會收到通知。
- **訂單編號由所有客戶端共用**：不能重複，而且任何人都能取消別人的單。
- **客戶端斷線後，掛單仍留在簿子上**，不會自動取消。
- **fd 用完時 CPU 會很高**：無法接受新連線，但監聽 socket 會一直通知，直到有客戶端離開。原有的客戶端仍可使用。
- **伺服器只綁 `127.0.0.1`，沒有登入和加密**，也沒有 FIX、二進位協定、斷線重連和行情廣播。
- **記憶體和資料庫可能不一致**：撮合完成後才寫入，如果寫入失敗，訂單簿不會復原。
- **只保存成交**：未成交的掛單不會存檔，重開程式後訂單簿是空的。
- **成交時間**：由資料庫在寫入時產生，是 UTC 時間，只精確到秒，所以排序用 `id`。

## 測試

使用 Google Test，共 93 個測試：

- `tests/comparator_test.cpp`：兩個比較器的價格優先、時間優先，以及在 `std::set` 中的行為
- `tests/order_book_test.cpp`：新增、拒絕、取消、查詢最佳價格
- `tests/matching_test.cpp`：完全成交、部分成交、連續吃多檔、同價格依到達順序成交、成交後索引是否一致
- `tests/trade_store_test.cpp`：寫入與讀回、各價位成交量、VWAP、失敗時整批取消、關閉重開後資料仍在
- `tests/protocol_test.cpp`：指令解析，以及格式錯誤、非數字、溢位的拒絕
- `tests/line_buffer_test.cpp`：半行、一次多行、逐位元組、長度上限
- `tests/socket_test.cpp`：fd 的關閉與 move
- `tests/order_handler_test.cpp`：回覆的內容與順序、成交有存檔
- `tests/server_test.cpp`：啟動真正的伺服器並用 socket 連線，測試兩個客戶端成交、閒置與 100 個客戶端、突然斷線、不讀回覆的客戶端、正常結束

## 專案結構

```
include/me/
  types.hpp        價格、數量、編號、序號、買賣方向
  order.hpp        Order
  trade.hpp        Trade
  order_book.hpp   比較器與 OrderBook 宣告
  trade_store.hpp  TradeStore 宣告
  protocol.hpp     指令與解析結果
  line_buffer.hpp  LineBuffer 宣告
  socket.hpp       Socket 宣告
  order_handler.hpp  執行指令、產生回覆
  server.hpp       伺服器宣告
src/
  order_book.cpp   新增（含撮合）、取消、查詢
store/
  trade_store.cpp  用 SQLite 保存與查詢成交紀錄
net/
  protocol.cpp       解析指令
  line_buffer.cpp    從位元組流切出一行
  socket.cpp         用 RAII 管理 fd
  order_handler.cpp  撮合、存成交、組成回覆
  server.cpp         監聽、epoll 主迴圈、收送資料
app/
  server_main.cpp  伺服器程式
tests/             Google Test 測試
bench/             效能測試
```
