#pragma once
#include <set>
#include <unordered_map>
#include <optional>
#include <vector>
#include "me/order.hpp"
#include "me/trade.hpp"
namespace me{
    struct BidCompare{
        bool operator()(const Order& order1,const Order& order2)const{
            if(order1.price != order2.price){
                return order1.price > order2.price;
            }
            
            return order1.seqNum < order2.seqNum;
            
        }
    };

    struct AskCompare{
        bool operator()(const Order& order1,const Order& order2)const{
            if(order1.price != order2.price){
                return order1.price < order2.price;
            }
            
            return order1.seqNum < order2.seqNum;
            
        }
    };

    using BidBook = std::set<Order, BidCompare>;
    using AskBook = std::set<Order, AskCompare>;
    class OrderBook{
    private:
        BidBook bids;                                          // 買方的單（高價優先）
        AskBook asks;                                          // 賣方的單（低價優先）
        std::unordered_map<OrderId, BidBook::iterator> bidIndex;  // 買單編號 → 在 bids 裡的位置
        std::unordered_map<OrderId, AskBook::iterator> askIndex;  // 賣單編號 → 在 asks 裡的位置
        SeqNum nextSeq = 0;                                    // 下一張單的序號

    public:
        std::optional<std::vector<Trade>> addOrder(OrderId id, Side side, Price price, Quantity qty);
        bool cancelOrder(OrderId id);

        std::optional<Price> bestBid() const;
        std::optional<Price> bestAsk() const;
    };
}
