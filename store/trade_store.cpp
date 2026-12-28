#include "me/trade_store.hpp"
#include <stdexcept>

namespace me{
    TradeStore::TradeStore(const std::string& path){
        int rc = sqlite3_open(path.c_str(), &db);     
        if(rc !=SQLITE_OK){                                
            std::string message = sqlite3_errmsg(db);  
            sqlite3_close(db);                       
            throw std::runtime_error(message);         
        }

                const char* sql = R"(
            CREATE TABLE IF NOT EXISTS trades (
    id            INTEGER PRIMARY KEY,
    buy_order_id  INTEGER NOT NULL,
    sell_order_id   INTEGER  NOT NULL,
    price         INTEGER  NOT NULL,
    quantity      INTEGER  NOT NULL,
    created_at    TEXT    NOT NULL DEFAULT CURRENT_TIMESTAMP
);
        )";
        rc = sqlite3_exec(db, sql, nullptr, nullptr, nullptr);
        if(rc != SQLITE_OK){
            std::string message = sqlite3_errmsg(db);
            sqlite3_close(db);
            throw std::runtime_error(message);
        }
    }

    TradeStore::~TradeStore(){
        sqlite3_close(db);                                    
    }
}