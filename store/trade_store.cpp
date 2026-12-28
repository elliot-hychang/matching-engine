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

                const char* insertSql = R"(
            INSERT INTO trades ( buy_order_id, sell_order_id, price,quantity)
            VALUES (?, ?, ?, ?);
        )";
        rc = sqlite3_prepare_v2(db, insertSql, -1, &insertStmt, nullptr);
        if(rc != SQLITE_OK){
            std::string message = sqlite3_errmsg(db);
            sqlite3_close(db);
            throw std::runtime_error(message);
        }
    }

    TradeStore::~TradeStore(){
        sqlite3_finalize(insertStmt);
        sqlite3_close(db);                                    
    }
    void TradeStore::save(const Trade& trade){
        
        sqlite3_bind_int64(insertStmt, 1, trade.orderIdBuy);
        sqlite3_bind_int64(insertStmt, 2, trade.orderIdSell);
        sqlite3_bind_int64(insertStmt, 3, trade.price);
        sqlite3_bind_int64(insertStmt, 4, trade.quantity);

        int rc = sqlite3_step(insertStmt);

        sqlite3_reset(insertStmt);

        if(rc != SQLITE_DONE){
            throw std::runtime_error(sqlite3_errmsg(db));
        }
    }

    void TradeStore::exec(const char* sql){
        int rc = sqlite3_exec(db, sql, nullptr, nullptr, nullptr);
        if(rc != SQLITE_OK){
            throw std::runtime_error(sqlite3_errmsg(db));
        }
    }

        void TradeStore::saveAll(const std::vector<Trade>& trades){
        exec("BEGIN");                      
        try{
            for(const Trade& trade : trades){
                save(trade);                      
            }
            exec("COMMIT");                  
        }
        catch(...){
            sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);   
            throw;                        
        }
    }
}