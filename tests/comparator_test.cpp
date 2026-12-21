#include <gtest/gtest.h>

#include <set>
#include <vector>

#include "me/order_book.hpp"

using namespace me;

namespace {

Order makeOrder(Side side, Price price, SeqNum seq) {
    return Order{.price = price, .quantity = 10, .orderId = seq, .seqNum = seq, .side = side};
}

}  // namespace

// ---- BidCompare: higher price first, then lower sequence --------------------

TEST(BidCompare, HigherPriceFirst) {
    BidCompare cmp;
    const Order high = makeOrder(Side::Buy, 101, 2);
    const Order low = makeOrder(Side::Buy, 100, 1);  // earlier, but lower price
    EXPECT_TRUE(cmp(high, low));
    EXPECT_FALSE(cmp(low, high));
}

TEST(BidCompare, SamePriceEarlierFirst) {
    BidCompare cmp;
    const Order first = makeOrder(Side::Buy, 100, 1);
    const Order second = makeOrder(Side::Buy, 100, 2);
    EXPECT_TRUE(cmp(first, second));
    EXPECT_FALSE(cmp(second, first));
}

// ---- AskCompare: lower price first, then lower sequence ---------------------

TEST(AskCompare, LowerPriceFirst) {
    AskCompare cmp;
    const Order low = makeOrder(Side::Sell, 100, 2);
    const Order high = makeOrder(Side::Sell, 101, 1);  // earlier, but higher price
    EXPECT_TRUE(cmp(low, high));
    EXPECT_FALSE(cmp(high, low));
}

TEST(AskCompare, SamePriceEarlierFirst) {
    AskCompare cmp;
    const Order first = makeOrder(Side::Sell, 100, 1);
    const Order second = makeOrder(Side::Sell, 100, 2);
    EXPECT_TRUE(cmp(first, second));
    EXPECT_FALSE(cmp(second, first));
}

// ---- Strict weak ordering: an element never precedes itself -----------------

TEST(Comparators, SelfCompareIsFalse) {
    const Order o = makeOrder(Side::Buy, 100, 1);
    EXPECT_FALSE(BidCompare{}(o, o));
    EXPECT_FALSE(AskCompare{}(o, o));
}

// ---- Behaviour inside std::set ----------------------------------------------

TEST(Comparators, SetKeepsSamePriceOrders) {
    std::set<Order, BidCompare> bids;
    std::set<Order, AskCompare> asks;
    for (SeqNum seq = 1; seq <= 3; ++seq) {
        bids.insert(makeOrder(Side::Buy, 100, seq));
        asks.insert(makeOrder(Side::Sell, 100, seq));
    }
    EXPECT_EQ(bids.size(), 3u);
    EXPECT_EQ(asks.size(), 3u);
}

TEST(Comparators, SetBeginIsBestBid) {
    std::set<Order, BidCompare> bids;
    bids.insert(makeOrder(Side::Buy, 99, 1));
    bids.insert(makeOrder(Side::Buy, 101, 2));
    bids.insert(makeOrder(Side::Buy, 100, 3));
    bids.insert(makeOrder(Side::Buy, 101, 4));  // same best price, arrived later
    EXPECT_EQ(bids.begin()->price, 101);
    EXPECT_EQ(bids.begin()->seqNum, 2);
}

TEST(Comparators, SetBeginIsBestAsk) {
    std::set<Order, AskCompare> asks;
    asks.insert(makeOrder(Side::Sell, 101, 1));
    asks.insert(makeOrder(Side::Sell, 99, 2));
    asks.insert(makeOrder(Side::Sell, 100, 3));
    asks.insert(makeOrder(Side::Sell, 99, 4));  // same best price, arrived later
    EXPECT_EQ(asks.begin()->price, 99);
    EXPECT_EQ(asks.begin()->seqNum, 2);
}

TEST(Comparators, SetIteratesInPriceTimeOrder) {
    std::set<Order, BidCompare> bids;
    bids.insert(makeOrder(Side::Buy, 100, 1));
    bids.insert(makeOrder(Side::Buy, 102, 2));
    bids.insert(makeOrder(Side::Buy, 100, 3));
    bids.insert(makeOrder(Side::Buy, 99, 4));

    std::vector<SeqNum> order;
    for (const Order& o : bids) order.push_back(o.seqNum);
    EXPECT_EQ(order, (std::vector<SeqNum>{2, 1, 3, 4}));
}

// ---- mutable remaining quantity can change while the order sits in a set ----

TEST(Comparators, QuantityMutableInsideSet) {
    std::set<Order, BidCompare> bids;
    bids.insert(makeOrder(Side::Buy, 100, 1));
    bids.begin()->quantity -= 3;  // allowed: quantity is mutable, not a sort key
    EXPECT_EQ(bids.begin()->quantity, 7);
    EXPECT_EQ(bids.size(), 1u);
}
