#include <gtest/gtest.h>

#include <optional>
#include <vector>

#include "me/order_book.hpp"

using namespace me;

namespace {

// Adds an order that must be accepted, and returns the trades it produced.
std::vector<Trade> add(OrderBook& book, OrderId id, Side side, Price price, Quantity qty) {
    auto result = book.addOrder(id, side, price, qty);
    EXPECT_TRUE(result.has_value()) << "order " << id << " was rejected";
    return result.value_or(std::vector<Trade>{});
}

void expectTrade(const Trade& t, OrderId buyId, OrderId sellId, Price price, Quantity qty) {
    EXPECT_EQ(t.orderIdBuy, buyId);
    EXPECT_EQ(t.orderIdSell, sellId);
    EXPECT_EQ(t.price, price);
    EXPECT_EQ(t.quantity, qty);
}

}  // namespace

// ---- Return value -----------------------------------------------------------

TEST(Matching, RejectedOrderReturnsNullopt) {
    OrderBook book;
    EXPECT_EQ(book.addOrder(1, Side::Buy, 100, 0), std::nullopt);
}

TEST(Matching, NonCrossingOrderReturnsNoTradesAndRests) {
    OrderBook book;
    EXPECT_TRUE(add(book, 1, Side::Sell, 101, 10).empty());
    EXPECT_TRUE(add(book, 2, Side::Buy, 100, 10).empty());
    EXPECT_EQ(book.bestBid(), 100);
    EXPECT_EQ(book.bestAsk(), 101);
}

// ---- Full fill, exact quantity ----------------------------------------------

TEST(Matching, BuyFullyFillsRestingAsk) {
    OrderBook book;
    add(book, 1, Side::Sell, 100, 10);
    auto trades = add(book, 2, Side::Buy, 100, 10);
    ASSERT_EQ(trades.size(), 1u);
    expectTrade(trades[0], 2, 1, 100, 10);
    EXPECT_EQ(book.bestBid(), std::nullopt);  // incoming fully filled, does not rest
    EXPECT_EQ(book.bestAsk(), std::nullopt);  // resting fully filled, removed
}

TEST(Matching, SellFullyFillsRestingBid) {
    OrderBook book;
    add(book, 1, Side::Buy, 100, 10);
    auto trades = add(book, 2, Side::Sell, 100, 10);
    ASSERT_EQ(trades.size(), 1u);
    expectTrade(trades[0], 1, 2, 100, 10);
    EXPECT_EQ(book.bestBid(), std::nullopt);
    EXPECT_EQ(book.bestAsk(), std::nullopt);
}

// ---- Trade price is the resting order's price -------------------------------

TEST(Matching, BuyTradesAtRestingAskPrice) {
    OrderBook book;
    add(book, 1, Side::Sell, 100, 10);
    auto trades = add(book, 2, Side::Buy, 102, 10);
    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].price, 100);
}

TEST(Matching, SellTradesAtRestingBidPrice) {
    OrderBook book;
    add(book, 1, Side::Buy, 102, 10);
    auto trades = add(book, 2, Side::Sell, 100, 10);
    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].price, 102);
}

// ---- Partial fills ----------------------------------------------------------

TEST(Matching, IncomingPartiallyFilledRestsRemainder) {
    OrderBook book;
    add(book, 1, Side::Sell, 100, 3);
    auto trades = add(book, 2, Side::Buy, 100, 10);
    ASSERT_EQ(trades.size(), 1u);
    expectTrade(trades[0], 2, 1, 100, 3);
    EXPECT_EQ(book.bestAsk(), std::nullopt);
    EXPECT_EQ(book.bestBid(), 100);  // 7 left resting

    // The remainder is exactly 7: a sell of 7 clears it, nothing more.
    auto more = add(book, 3, Side::Sell, 100, 7);
    ASSERT_EQ(more.size(), 1u);
    expectTrade(more[0], 2, 3, 100, 7);
    EXPECT_EQ(book.bestBid(), std::nullopt);
}

TEST(Matching, RestingPartiallyFilledKeepsRemainder) {
    OrderBook book;
    add(book, 1, Side::Buy, 100, 10);
    auto trades = add(book, 2, Side::Sell, 100, 4);
    ASSERT_EQ(trades.size(), 1u);
    expectTrade(trades[0], 1, 2, 100, 4);
    EXPECT_EQ(book.bestBid(), 100);  // resting bid still has 6
    EXPECT_EQ(book.bestAsk(), std::nullopt);

    auto more = add(book, 3, Side::Sell, 100, 6);
    ASSERT_EQ(more.size(), 1u);
    expectTrade(more[0], 1, 3, 100, 6);
    EXPECT_EQ(book.bestBid(), std::nullopt);
}

// ---- Sweeping several levels ------------------------------------------------

TEST(Matching, BuySweepsMultipleLevelsAndStopsAtLimit) {
    OrderBook book;
    add(book, 1, Side::Sell, 100, 3);
    add(book, 2, Side::Sell, 101, 5);
    add(book, 3, Side::Sell, 105, 8);
    auto trades = add(book, 10, Side::Buy, 102, 10);
    ASSERT_EQ(trades.size(), 2u);
    expectTrade(trades[0], 10, 1, 100, 3);
    expectTrade(trades[1], 10, 2, 101, 5);
    EXPECT_EQ(book.bestBid(), 102);  // 2 left resting at the limit
    EXPECT_EQ(book.bestAsk(), 105);  // 105 was beyond the limit, untouched
}

TEST(Matching, SellSweepsMultipleLevelsAndStopsAtLimit) {
    OrderBook book;
    add(book, 1, Side::Buy, 102, 3);
    add(book, 2, Side::Buy, 101, 5);
    add(book, 3, Side::Buy, 98, 8);
    auto trades = add(book, 10, Side::Sell, 100, 10);
    ASSERT_EQ(trades.size(), 2u);
    expectTrade(trades[0], 1, 10, 102, 3);
    expectTrade(trades[1], 2, 10, 101, 5);
    EXPECT_EQ(book.bestAsk(), 100);
    EXPECT_EQ(book.bestBid(), 98);
}

TEST(Matching, SweepEntireSideThenRest) {
    OrderBook book;
    add(book, 1, Side::Sell, 100, 2);
    add(book, 2, Side::Sell, 101, 2);
    auto trades = add(book, 3, Side::Buy, 200, 10);
    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(book.bestAsk(), std::nullopt);
    EXPECT_EQ(book.bestBid(), 200);
}

// ---- Time priority at the same price ----------------------------------------

TEST(Matching, SamePriceFillsInArrivalOrder) {
    OrderBook book;
    add(book, 1, Side::Sell, 100, 5);
    add(book, 2, Side::Sell, 100, 5);
    add(book, 3, Side::Sell, 100, 5);
    auto trades = add(book, 10, Side::Buy, 100, 8);
    ASSERT_EQ(trades.size(), 2u);
    expectTrade(trades[0], 10, 1, 100, 5);
    expectTrade(trades[1], 10, 2, 100, 3);

    // Order 2 has 2 left and is still ahead of order 3.
    auto more = add(book, 11, Side::Buy, 100, 3);
    ASSERT_EQ(more.size(), 2u);
    expectTrade(more[0], 11, 2, 100, 2);
    expectTrade(more[1], 11, 3, 100, 1);
}

TEST(Matching, PricePriorityBeatsTimePriority) {
    OrderBook book;
    add(book, 1, Side::Buy, 100, 5);  // earlier but lower
    add(book, 2, Side::Buy, 101, 5);  // later but higher
    auto trades = add(book, 3, Side::Sell, 100, 5);
    ASSERT_EQ(trades.size(), 1u);
    expectTrade(trades[0], 2, 3, 101, 5);
}

// ---- Index stays consistent after fills -------------------------------------

TEST(Matching, FilledRestingOrderCannotBeCancelled) {
    OrderBook book;
    add(book, 1, Side::Sell, 100, 5);
    add(book, 2, Side::Buy, 100, 5);
    EXPECT_FALSE(book.cancelOrder(1));  // removed from askIndex when filled
    EXPECT_FALSE(book.cancelOrder(2));  // never rested
}

TEST(Matching, PartiallyFilledOrdersCanBeCancelled) {
    OrderBook book;
    add(book, 1, Side::Sell, 100, 10);
    add(book, 2, Side::Buy, 100, 4);   // resting ask 1 has 6 left
    EXPECT_TRUE(book.cancelOrder(1));
    EXPECT_EQ(book.bestAsk(), std::nullopt);

    add(book, 3, Side::Sell, 100, 4);
    add(book, 4, Side::Buy, 100, 10);  // incoming bid 4 rests with 6
    EXPECT_TRUE(book.cancelOrder(4));
    EXPECT_EQ(book.bestBid(), std::nullopt);
}

TEST(Matching, FilledIdsCanBeReused) {
    OrderBook book;
    add(book, 1, Side::Sell, 100, 5);
    add(book, 2, Side::Buy, 100, 5);
    EXPECT_TRUE(book.addOrder(1, Side::Buy, 90, 1).has_value());
    EXPECT_TRUE(book.addOrder(2, Side::Sell, 110, 1).has_value());
}
