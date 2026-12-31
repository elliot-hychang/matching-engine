#include <exception>
#include <iostream>
#include "me/server.hpp"
#include "me/trade_store.hpp"

int main(){
    try{
        me::TradeStore store("trades.db");                  // 成交存在這個檔案
        std::cout << "listening on 127.0.0.1:9000" << std::endl;
        me::runServer(9000, store);
        std::cout << "server stopped" << std::endl;
    }catch(const std::exception& e){                        // 例如 port 被佔用、資料庫寫不進去
        std::cerr << "error: " << e.what() << std::endl;
        return 1;
    }
}
