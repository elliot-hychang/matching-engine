#pragma once
#include <string>
#include <sqlite3.h>

namespace me{
    class TradeStore {
    public:
        explicit TradeStore(const std::string& path);   
        ~TradeStore();                                  

        TradeStore(const TradeStore&) = delete;         
        TradeStore& operator=(const TradeStore&) = delete;

    private:
        sqlite3* db = nullptr;
    };
}