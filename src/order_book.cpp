#include "me/order_book.hpp"
namespace me{
    bool OrderBook::addOrder(OrderId id, Side side, Price price, Quantity qty){
        if(price<=0 || qty<=0 ){
            return false;
        }
        if(bidIndex.contains(id)||askIndex.contains(id)){
            return false;
        }

        SeqNum seq=nextSeq++;

        Order order={.price = price, .quantity = qty, .orderId = id, .seqNum = seq, .side = side};

        if(order.side==Side::Buy){
            auto result=bids.insert(order);
            bidIndex[id]=result.first;
        }
        else{
            auto result=asks.insert(order);
            askIndex[id]=result.first;
        }
        return true;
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