#include <gtest/gtest.h>
#include <sqlite3.h>
#include <unistd.h>

#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "me/order_book.hpp"
#include "me/trade_store.hpp"

using namespace me;

namespace {

Trade makeTrade(Price price, Quantity qty, OrderId buyId, OrderId sellId) {
    return Trade{.price = price, .quantity = qty, .orderIdBuy = buyId, .orderIdSell = sellId};
}

void expectTrade(const Trade& t, Price price, Quantity qty, OrderId buyId, OrderId sellId) {
    EXPECT_EQ(t.price, price);
    EXPECT_EQ(t.quantity, qty);
    EXPECT_EQ(t.orderIdBuy, buyId);
    EXPECT_EQ(t.orderIdSell, sellId);
}

// A database file path that is unique to this process and removed afterwards.
class TempDbFile {
public:
    TempDbFile()
        : path_(std::filesystem::temp_directory_path() /
                ("me_trade_store_" + std::to_string(::getpid()) + ".db")) {
        std::filesystem::remove(path_);
    }
    ~TempDbFile() {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }
    TempDbFile(const TempDbFile&) = delete;
    TempDbFile& operator=(const TempDbFile&) = delete;

    std::string str() const { return path_.string(); }

private:
    std::filesystem::path path_;
};

// Makes any insert with this price fail, using a separate connection.
void rejectPrice(const std::string& path, Price price) {
    sqlite3* db = nullptr;
    ASSERT_EQ(sqlite3_open(path.c_str(), &db), SQLITE_OK);
    const std::string sql = "CREATE TRIGGER reject_price BEFORE INSERT ON trades WHEN NEW.price = " +
                            std::to_string(price) + " BEGIN SELECT RAISE(ABORT, 'rejected'); END;";
    EXPECT_EQ(sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr), SQLITE_OK);
    sqlite3_close(db);
}

}  // namespace

// ---- Opening ----------------------------------------------------------------

TEST(TradeStore, OpenFailureThrows) {
    EXPECT_THROW(TradeStore("/no/such/directory/trades.db"), std::runtime_error);
}

// ---- Empty store ------------------------------------------------------------

TEST(TradeStore, EmptyStoreHasNoResults) {
    TradeStore store(":memory:");
    EXPECT_TRUE(store.recentTrades(10).empty());
    EXPECT_TRUE(store.volumeByPrice().empty());
    EXPECT_EQ(store.vwap(), std::nullopt);  // not 0: there is no average price
}

// ---- Saving and reading back ------------------------------------------------

TEST(TradeStore, SavedTradeCanBeReadBack) {
    TradeStore store(":memory:");
    store.save(makeTrade(100, 7, 22, 11));
    const auto trades = store.recentTrades(10);
    ASSERT_EQ(trades.size(), 1u);
    expectTrade(trades[0], 100, 7, 22, 11);  // all four values differ, so swaps are caught
}

TEST(TradeStore, RecentTradesAreNewestFirstAndLimited) {
    TradeStore store(":memory:");
    store.saveAll({makeTrade(200, 3, 2, 1), makeTrade(100, 1, 4, 3), makeTrade(150, 2, 6, 5)});
    const auto trades = store.recentTrades(2);
    ASSERT_EQ(trades.size(), 2u);
    expectTrade(trades[0], 150, 2, 6, 5);
    expectTrade(trades[1], 100, 1, 4, 3);
}

TEST(TradeStore, SavesTradesProducedByOrderBook) {
    OrderBook book;
    book.addOrder(1, Side::Sell, 100, 3);
    book.addOrder(2, Side::Sell, 101, 5);
    const auto result = book.addOrder(3, Side::Buy, 102, 10);
    ASSERT_TRUE(result.has_value());

    TradeStore store(":memory:");
    store.saveAll(*result);
    const auto trades = store.recentTrades(10);
    ASSERT_EQ(trades.size(), 2u);
    expectTrade(trades[0], 101, 5, 3, 2);
    expectTrade(trades[1], 100, 3, 3, 1);
}

// ---- Aggregates -------------------------------------------------------------

TEST(TradeStore, VolumeIsSummedPerPrice) {
    TradeStore store(":memory:");
    store.saveAll({makeTrade(200, 3, 2, 1), makeTrade(100, 1, 4, 3), makeTrade(100, 4, 6, 5)});
    EXPECT_EQ(store.volumeByPrice(), (std::map<Price, Quantity>{{100, 5}, {200, 3}}));
}

TEST(TradeStore, VwapIsWeightedByQuantityAndKeepsFraction) {
    TradeStore store(":memory:");
    store.saveAll({makeTrade(100, 1, 2, 1), makeTrade(200, 3, 4, 3), makeTrade(101, 1, 6, 5)});
    const auto vwap = store.vwap();
    ASSERT_TRUE(vwap.has_value());
    EXPECT_DOUBLE_EQ(*vwap, 160.2);  // (100*1 + 200*3 + 101*1) / 5
}

// ---- Transactions -----------------------------------------------------------

TEST(TradeStore, FailedBatchIsRolledBackAndStoreStaysUsable) {
    TempDbFile file;
    TradeStore store(file.str());
    store.save(makeTrade(100, 1, 2, 1));
    rejectPrice(file.str(), 666);

    // The first trade of the batch succeeds, the second fails: neither may remain.
    EXPECT_THROW(store.saveAll({makeTrade(101, 1, 4, 3), makeTrade(666, 1, 6, 5)}),
                 std::runtime_error);
    EXPECT_EQ(store.recentTrades(10).size(), 1u);

    store.saveAll({makeTrade(102, 1, 8, 7)});
    EXPECT_EQ(store.recentTrades(10).size(), 2u);
}

// ---- Persistence ------------------------------------------------------------

TEST(TradeStore, DataSurvivesClosingAndReopening) {
    TempDbFile file;
    {
        TradeStore store(file.str());
        store.saveAll({makeTrade(100, 7, 22, 11)});
    }  // closed here
    TradeStore reopened(file.str());
    const auto trades = reopened.recentTrades(10);
    ASSERT_EQ(trades.size(), 1u);
    expectTrade(trades[0], 100, 7, 22, 11);
}
