#pragma once
#include <string>
#include <sqlite3.h>
#include "me/trade.hpp"
namespace me{
    class TradeStore {
    public:
        explicit TradeStore(const std::string& path);   
        ~TradeStore();                                  

        TradeStore(const TradeStore&) = delete;         
        TradeStore& operator=(const TradeStore&) = delete;

        void save(const Trade& trade);

    private:
        sqlite3* db = nullptr;

        sqlite3_stmt* insertStmt = nullptr;
    };
}