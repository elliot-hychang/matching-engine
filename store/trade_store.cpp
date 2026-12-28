#include "me/trade_store.hpp"
#include <stdexcept>

namespace me{
    namespace {
        class Statement {
        public:
            Statement(sqlite3* db, const char* sql){
                if(sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK){
                    throw std::runtime_error(sqlite3_errmsg(db));
                }
            }
            ~Statement(){ sqlite3_finalize(stmt); }

            Statement(const Statement&) = delete;
            Statement& operator=(const Statement&) = delete;

            sqlite3_stmt* get() const { return stmt; }

        private:
            sqlite3_stmt* stmt = nullptr;
        };
    }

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

        std::vector<Trade> TradeStore::recentTrades(int limit){
        Statement query(db, R"(
            SELECT buy_order_id, sell_order_id, price, quantity
            FROM trades
            ORDER BY id DESC
            LIMIT ?;
        )");
        sqlite3_bind_int(query.get(), 1, limit);    

        std::vector<Trade> trades;
        int rc = sqlite3_step(query.get());
        while(rc == SQLITE_ROW){                            
            Trade trade{};
            trade.orderIdBuy  = sqlite3_column_int64(query.get(), 0);
            trade.orderIdSell = sqlite3_column_int64(query.get(), 1);
            trade.price       = sqlite3_column_int64(query.get(), 2);
            trade.quantity    = sqlite3_column_int64(query.get(), 3);
            trades.push_back(trade);
            rc = sqlite3_step(query.get());           // 下一列
        }
        if(rc != SQLITE_DONE){                        // 不是正常結束
            throw std::runtime_error(sqlite3_errmsg(db));
        }
        return trades;
    }

        std::map<Price, Quantity> TradeStore::volumeByPrice(){
        Statement query(db, R"(
            SELECT price, SUM(quantity)
            FROM trades
            GROUP BY price
            ORDER BY price;
        )");

        std::map<Price, Quantity> volumes;
        int rc = sqlite3_step(query.get());
        while(rc == SQLITE_ROW){
            Price price = sqlite3_column_int64(query.get(), 0);
            volumes[price] = sqlite3_column_int64(query.get(), 1);
            rc = sqlite3_step(query.get());
        }
        if(rc != SQLITE_DONE){
            throw std::runtime_error(sqlite3_errmsg(db));
        }
        return volumes;
        }
            std::optional<double> TradeStore::vwap(){
        Statement query(db, R"(
            SELECT SUM(price * quantity) * 1.0 / SUM(quantity)
            FROM trades;
        )");

        if(sqlite3_step(query.get()) != SQLITE_ROW){
            throw std::runtime_error(sqlite3_errmsg(db));
        }
        if(sqlite3_column_type(query.get(), 0) == SQLITE_NULL){
            return std::nullopt;
        }
        return sqlite3_column_double(query.get(), 0);
    }

}