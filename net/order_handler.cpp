#include "me/order_handler.hpp"

namespace me{
    std::string handleCommand(const Command& command, OrderBook& book, TradeStore& store){
        if(command.type == CommandType::Cancel){
            if(book.cancelOrder(command.id)){ return "OK\n"; }              // 取消這張單
            return "REJECT unknown order id\n";
        }

        const Side side = command.type == CommandType::Buy ? Side::Buy : Side::Sell;
        const auto trades = book.addOrder(command.id, side, command.price, command.quantity);  
        if(!trades){ return "REJECT duplicate order id\n"; }         // 價格和數量 parseCommand 檢查過了，只剩編號重複

        if(!trades->empty()){                                         // 有成交才需要存
            store.saveAll(*trades);                                     // 整批一起存，存好才往下走
        }

        std::string reply;
        for(const Trade& trade : *trades){                             // 一筆一筆成交
            reply += "TRADE " + std::to_string(trade.price)
                   + " " + std::to_string(trade.quantity)
                   + " " + std::to_string(trade.orderIdBuy)                // 買單編號
                   + " " + std::to_string(trade.orderIdSell) + "\n";        // 賣單編號
        }
        return reply + "OK\n";                                       // 最後一行固定是 OK
    }
}
