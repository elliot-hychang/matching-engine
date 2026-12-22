#include <gtest/gtest.h>

#include <optional>

#include "me/order_book.hpp"

using namespace me;

// ---- Empty book --------------------------------------------------------------

TEST(OrderBook, EmptyBookHasNoBestPrices) {
    OrderBook book;
    EXPECT_EQ(book.bestBid(), std::nullopt);
    EXPECT_EQ(book.bestAsk(), std::nullopt);
}

// ---- addOrder: accepted orders -----------------------------------------------

TEST(OrderBook, AddBidSetsBestBidOnly) {
    OrderBook book;
    EXPECT_TRUE(book.addOrder(1, Side::Buy, 100, 10));
    EXPECT_EQ(book.bestBid(), 100);
    EXPECT_EQ(book.bestAsk(), std::nullopt);
}

TEST(OrderBook, AddAskSetsBestAskOnly) {
    OrderBook book;
    EXPECT_TRUE(book.addOrder(1, Side::Sell, 101, 10));
    EXPECT_EQ(book.bestAsk(), 101);
    EXPECT_EQ(book.bestBid(), std::nullopt);
}

TEST(OrderBook, BestBidIsHighestPrice) {
    OrderBook book;
    book.addOrder(1, Side::Buy, 100, 10);
    book.addOrder(2, Side::Buy, 102, 10);
    book.addOrder(3, Side::Buy, 99, 10);
    EXPECT_EQ(book.bestBid(), 102);
}

TEST(OrderBook, BestAskIsLowestPrice) {
    OrderBook book;
    book.addOrder(1, Side::Sell, 105, 10);
    book.addOrder(2, Side::Sell, 103, 10);
    book.addOrder(3, Side::Sell, 108, 10);
    EXPECT_EQ(book.bestAsk(), 103);
}

TEST(OrderBook, SamePriceOrdersAreAllKept) {
    OrderBook book;
    EXPECT_TRUE(book.addOrder(1, Side::Buy, 100, 10));
    EXPECT_TRUE(book.addOrder(2, Side::Buy, 100, 10));
    // Cancelling one must leave the other at the same price.
    EXPECT_TRUE(book.cancelOrder(1));
    EXPECT_EQ(book.bestBid(), 100);
    EXPECT_TRUE(book.cancelOrder(2));
    EXPECT_EQ(book.bestBid(), std::nullopt);
}

// ---- addOrder: rejected orders -----------------------------------------------

TEST(OrderBook, RejectsNonPositiveQuantity) {
    OrderBook book;
    EXPECT_FALSE(book.addOrder(1, Side::Buy, 100, 0));
    EXPECT_FALSE(book.addOrder(2, Side::Sell, 100, -5));
    EXPECT_EQ(book.bestBid(), std::nullopt);
    EXPECT_EQ(book.bestAsk(), std::nullopt);
}

TEST(OrderBook, RejectsNonPositivePrice) {
    OrderBook book;
    EXPECT_FALSE(book.addOrder(1, Side::Buy, 0, 10));
    EXPECT_FALSE(book.addOrder(2, Side::Sell, -1, 10));
    EXPECT_EQ(book.bestBid(), std::nullopt);
    EXPECT_EQ(book.bestAsk(), std::nullopt);
}

TEST(OrderBook, RejectsDuplicateIdOnSameSide) {
    OrderBook book;
    EXPECT_TRUE(book.addOrder(1, Side::Buy, 100, 10));
    EXPECT_FALSE(book.addOrder(1, Side::Buy, 105, 10));
    EXPECT_EQ(book.bestBid(), 100);  // the rejected order did not enter the book
}

TEST(OrderBook, RejectsDuplicateIdAcrossSides) {
    OrderBook book;
    EXPECT_TRUE(book.addOrder(1, Side::Buy, 100, 10));
    EXPECT_FALSE(book.addOrder(1, Side::Sell, 101, 10));
    EXPECT_EQ(book.bestAsk(), std::nullopt);
}

TEST(OrderBook, RejectedOrderDoesNotBlockItsId) {
    OrderBook book;
    EXPECT_FALSE(book.addOrder(1, Side::Buy, 100, 0));  // rejected: bad quantity
    EXPECT_TRUE(book.addOrder(1, Side::Buy, 100, 10));  // same id is still free
}

// ---- cancelOrder -------------------------------------------------------------

TEST(OrderBook, CancelBestBidMovesToNextLevel) {
    OrderBook book;
    book.addOrder(1, Side::Buy, 100, 10);
    book.addOrder(2, Side::Buy, 102, 10);
    EXPECT_TRUE(book.cancelOrder(2));
    EXPECT_EQ(book.bestBid(), 100);
}

TEST(OrderBook, CancelBestAskMovesToNextLevel) {
    OrderBook book;
    book.addOrder(1, Side::Sell, 105, 10);
    book.addOrder(2, Side::Sell, 103, 10);
    EXPECT_TRUE(book.cancelOrder(2));
    EXPECT_EQ(book.bestAsk(), 105);
}

TEST(OrderBook, CancelNonBestKeepsBest) {
    OrderBook book;
    book.addOrder(1, Side::Buy, 100, 10);
    book.addOrder(2, Side::Buy, 102, 10);
    EXPECT_TRUE(book.cancelOrder(1));
    EXPECT_EQ(book.bestBid(), 102);
}

TEST(OrderBook, CancelLastOrderEmptiesSide) {
    OrderBook book;
    book.addOrder(1, Side::Sell, 105, 10);
    EXPECT_TRUE(book.cancelOrder(1));
    EXPECT_EQ(book.bestAsk(), std::nullopt);
}

TEST(OrderBook, CancelUnknownIdFails) {
    OrderBook book;
    EXPECT_FALSE(book.cancelOrder(99));
    book.addOrder(1, Side::Buy, 100, 10);
    EXPECT_FALSE(book.cancelOrder(99));
    EXPECT_EQ(book.bestBid(), 100);
}

TEST(OrderBook, CancelTwiceFailsSecondTime) {
    OrderBook book;
    book.addOrder(1, Side::Buy, 100, 10);
    book.addOrder(2, Side::Buy, 101, 10);
    EXPECT_TRUE(book.cancelOrder(1));
    EXPECT_FALSE(book.cancelOrder(1));  // index entry must be gone (no double-free)
    EXPECT_EQ(book.bestBid(), 101);
}

TEST(OrderBook, IdCanBeReusedAfterCancel) {
    OrderBook book;
    book.addOrder(1, Side::Buy, 100, 10);
    EXPECT_TRUE(book.cancelOrder(1));
    EXPECT_TRUE(book.addOrder(1, Side::Sell, 105, 5));  // now on the other side
    EXPECT_EQ(book.bestBid(), std::nullopt);
    EXPECT_EQ(book.bestAsk(), 105);
    EXPECT_TRUE(book.cancelOrder(1));
    EXPECT_EQ(book.bestAsk(), std::nullopt);
}

// ---- Both sides together -----------------------------------------------------

TEST(OrderBook, SidesAreIndependent) {
    OrderBook book;
    book.addOrder(1, Side::Buy, 100, 10);
    book.addOrder(2, Side::Buy, 102, 10);
    book.addOrder(3, Side::Sell, 105, 10);
    book.addOrder(4, Side::Sell, 103, 10);
    EXPECT_EQ(book.bestBid(), 102);
    EXPECT_EQ(book.bestAsk(), 103);

    EXPECT_TRUE(book.cancelOrder(2));  // bid side only
    EXPECT_EQ(book.bestBid(), 100);
    EXPECT_EQ(book.bestAsk(), 103);

    EXPECT_TRUE(book.cancelOrder(4));  // ask side only
    EXPECT_EQ(book.bestBid(), 100);
    EXPECT_EQ(book.bestAsk(), 105);
}
