#include <algorithm>
#include "me/order_book.hpp"

namespace me{
    std::optional<std::vector<Trade>> OrderBook::addOrder(OrderId id, Side side, Price price, Quantity qty){
        if(price<=0 || qty<=0 ){
            return std::nullopt;
        }
        if(bidIndex.contains(id)||askIndex.contains(id)){
            return std::nullopt;
        }

        SeqNum seq=nextSeq++;

        Order order={.price = price, .quantity = qty, .orderId = id, .seqNum = seq, .side = side};

        std::vector<Trade> trades;
        if(order.side==Side::Buy){
            while(order.quantity>0 && !asks.empty() && asks.begin()->price <= order.price){
                Quantity fillqty = std::min(order.quantity,asks.begin()->quantity);
                trades.push_back(Trade{.price=asks.begin()->price, .quantity=fillqty, .orderIdBuy=id, .orderIdSell=asks.begin()->orderId});
                order.quantity=order.quantity-fillqty;
                asks.begin()->quantity=asks.begin()->quantity-fillqty;
                if(asks.begin()->quantity==0){
                    askIndex.erase(asks.begin()->orderId);
                    asks.erase(asks.begin());
                    
                }
            }
            if(order.quantity>0){
                auto result=bids.insert(order);
                bidIndex[id]=result.first;
            }
            
        }
        else{
            while(order.quantity>0 && !bids.empty() && bids.begin()->price >= order.price){
                Quantity fillqty = std::min(order.quantity,bids.begin()->quantity);
                trades.push_back(Trade{.price=bids.begin()->price, .quantity=fillqty, .orderIdBuy=bids.begin()->orderId, .orderIdSell=id});
                order.quantity=order.quantity-fillqty;
                bids.begin()->quantity=bids.begin()->quantity-fillqty;
                if(bids.begin()->quantity==0){
                    bidIndex.erase(bids.begin()->orderId);
                    bids.erase(bids.begin());
                    
                }
            }
            if(order.quantity>0){
                auto result=asks.insert(order);
                askIndex[id]=result.first;
            }
        }
        return trades;
    }

    bool OrderBook::cancelOrder(OrderId id){
        if(!bidIndex.contains(id)&&!askIndex.contains(id)){
            return false;
        }
        
        if(bidIndex.contains(id)){
            bids.erase(bidIndex[id]);
            bidIndex.erase(id);
        }
        else{
            asks.erase(askIndex[id]);
            askIndex.erase(id);
        }
        return true;
    }

    std::optional<Price> OrderBook::bestBid() const{
        if(bids.empty()){
            return std::nullopt;
        }
        return bids.begin()->price;
    }

    std::optional<Price> OrderBook::bestAsk() const{
        if(asks.empty()){
            return std::nullopt;
        }
        return asks.begin()->price;
    }
}