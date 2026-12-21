#pragma once
#include "me/order.hpp"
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
}