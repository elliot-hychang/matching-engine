#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

#include "me/order_handler.hpp"

using namespace me;

namespace {

class OrderHandler : public ::testing::Test {
protected:
    OrderBook book;
    TradeStore store{":memory:"};

    std::string buy(OrderId id, Price price, Quantity qty) {
        return handleCommand(Command{CommandType::Buy, id, price, qty}, book, store);
    }
    std::string sell(OrderId id, Price price, Quantity qty) {
        return handleCommand(Command{CommandType::Sell, id, price, qty}, book, store);
    }
    std::string cancel(OrderId id) {
        return handleCommand(Command{CommandType::Cancel, id}, book, store);
    }
};

}  // namespace

TEST_F(OrderHandler, RestingOrderRepliesOkAndSavesNothing) {
    EXPECT_EQ(buy(1, 100, 5), "OK\n");
    EXPECT_EQ(book.bestBid(), 100);
    EXPECT_TRUE(store.recentTrades(10).empty());
}

TEST_F(OrderHandler, ReportsPriceQuantityBuyIdSellId) {
    sell(1, 100, 5);
    EXPECT_EQ(buy(2, 101, 3), "TRADE 100 3 2 1\nOK\n");
}

TEST_F(OrderHandler, IncomingSellReportsIdsInTheSameOrder) {
    buy(1, 100, 5);
    EXPECT_EQ(sell(2, 99, 5), "TRADE 100 5 1 2\nOK\n");
}

TEST_F(OrderHandler, ReportsEveryTradeAndOkLast) {
    sell(1, 101, 5);
    sell(2, 102, 5);
    EXPECT_EQ(buy(3, 102, 8), "TRADE 101 5 3 1\nTRADE 102 3 3 2\nOK\n");
}

TEST_F(OrderHandler, SavesTrades) {
    sell(1, 101, 5);
    sell(2, 102, 5);
    buy(3, 102, 8);

    const auto trades = store.recentTrades(10);  // newest first
    ASSERT_EQ(trades.size(), 2U);
    EXPECT_EQ(trades[0].price, 102);
    EXPECT_EQ(trades[0].quantity, 3);
    EXPECT_EQ(trades[0].orderIdBuy, 3);
    EXPECT_EQ(trades[0].orderIdSell, 2);
    EXPECT_EQ(trades[1].price, 101);
    EXPECT_EQ(trades[1].quantity, 5);
}

TEST_F(OrderHandler, RejectsDuplicateId) {
    buy(1, 100, 5);
    EXPECT_EQ(buy(1, 99, 5), "REJECT duplicate order id\n");
}

TEST_F(OrderHandler, CancelsOnce) {
    buy(1, 100, 5);
    EXPECT_EQ(cancel(1), "OK\n");
    EXPECT_EQ(cancel(1), "REJECT unknown order id\n");
}
