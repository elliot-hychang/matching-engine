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
    }

    TradeStore::~TradeStore(){
        sqlite3_close(db);                                    
    }
}