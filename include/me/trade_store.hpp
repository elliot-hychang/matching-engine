#pragma once
#include <string>
#include <sqlite3.h>
#include <vector>
#include <map>
#include <optional>
#include "me/trade.hpp"
namespace me{
    class TradeStore {
    public:
        explicit TradeStore(const std::string& path);   
        ~TradeStore();                                  

        TradeStore(const TradeStore&) = delete;         
        TradeStore& operator=(const TradeStore&) = delete;

        void save(const Trade& trade);
        void saveAll(const std::vector<Trade>& trades);
        std::vector<Trade> recentTrades(int limit);
        std::map<Price, Quantity> volumeByPrice();
        std::optional<double> vwap();

    private:
        sqlite3* db = nullptr;
        sqlite3_stmt* insertStmt = nullptr;
        void exec(const char* sql);
    };
}